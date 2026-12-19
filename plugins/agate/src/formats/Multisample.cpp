#include "formats/Multisample.h"

#include "dsp/engine/InstrumentModel.h"
#include "formats/Fingerprint.h"
#include "formats/Json.h"
#include "formats/PackReport.h"
#include "formats/PackZip.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstring>
#include <map>
#include <set>

namespace agate::formats::multisample
{

using Severity = ReportItem::Severity;

namespace
{
    constexpr int maxXmlDepth = 64;

    //==============================================================================
    /** A number as the XSD's xs:double or xs:int spells it; nullopt for anything else (JUCE's own parse reads garbage as 0). */
    std::optional<double> parseNumber (const juce::String& text)
    {
        const auto s = text.trim().toStdString();
        if (s.empty())
            return std::nullopt;

        const char* begin = s.data();
        const char* end = s.data() + s.size();
        if (*begin == '+')
            ++begin;

        double value = 0.0;
        const auto [p, ec] = std::from_chars (begin, end, value);
        if (ec != std::errc() || p != end || ! std::isfinite (value))
            return std::nullopt;
        return value;
    }

    std::optional<bool> parseBool (const juce::String& text)
    {
        const auto t = text.trim();
        if (t == "true" || t == "1")
            return true;
        if (t == "false" || t == "0")
            return false;
        return std::nullopt;
    }

    /**
        The deepest element nesting, without trusting the text: JUCE's XML reader recurses per level,
        so a hostile file is refused before it parses. -1 for a DTD (no entity expansion is wanted).
    */
    int nestingDepth (const juce::String& text)
    {
        int depth = 0, deepest = 0;
        auto p = text.getCharPointer();

        while (! p.isEmpty())
        {
            if (*p != '<')
            {
                ++p;
                continue;
            }

            ++p;
            const auto c = *p;
            if (c == '!')
            {
                if (juce::String (p).startsWith ("!DOCTYPE") || juce::String (p).startsWith ("!ENTITY"))
                    return -1;
                continue;
            }
            if (c == '?')
                continue;

            const bool closing = c == '/';
            juce::juce_wchar quote = 0, previous = 0;

            for (; ! p.isEmpty(); ++p)
            {
                const auto ch = *p;
                if (quote != 0)
                {
                    if (ch == quote)
                        quote = 0;
                }
                else if (ch == '"' || ch == '\'')
                    quote = ch;
                else if (ch == '>')
                    break;
                previous = ch;
            }

            if (closing)
                depth = std::max (0, depth - 1);
            else if (previous != '/')
                deepest = std::max (deepest, ++depth);
        }

        return deepest;
    }

    //==============================================================================
    // The tools lane's categorical set "Stepped" (common/DESIGN.md, Lane palette), Dark: the tints a group can take.
    constexpr std::uint32_t tintColours[] { 0x98dbff, 0x9576dc, 0x70ddb1, 0x6fa7ee, 0xf594c3, 0xcef682 };

    struct OkLab { double l, a, b; };

    OkLab okLab (std::uint32_t rgb)
    {
        auto linear = [] (int c)
        {
            const auto v = c / 255.0;
            return v <= 0.04045 ? v / 12.92 : std::pow ((v + 0.055) / 1.055, 2.4);
        };
        const auto r = linear ((int) (rgb >> 16) & 0xff), g = linear ((int) (rgb >> 8) & 0xff), b = linear ((int) rgb & 0xff);
        const auto l = std::cbrt (0.4122214708 * r + 0.5363325363 * g + 0.0514459929 * b);
        const auto m = std::cbrt (0.2119034982 * r + 0.6806995451 * g + 0.1073969566 * b);
        const auto s = std::cbrt (0.0883024619 * r + 0.2817188376 * g + 0.6299787005 * b);
        return { 0.2104542553 * l + 0.7936177850 * m - 0.0040720468 * s,
                 1.9779984951 * l - 2.4285922050 * m + 0.4505937099 * s,
                 0.0259040371 * l + 0.7827717662 * m - 0.8086757660 * s };
    }

    std::optional<std::uint32_t> parseColour (const juce::String& text)
    {
        auto t = text.trim();
        if (t.startsWithChar ('#'))
            t = t.substring (1);
        if (t.length() != 6 || ! t.containsOnly ("0123456789abcdefABCDEF"))
            return std::nullopt;
        return (std::uint32_t) t.getHexValue32();
    }

    int nearestTint (std::uint32_t rgb)
    {
        const auto c = okLab (rgb);
        int best = 0;
        double bestDistance = 1e9;
        for (int i = 0; i < (int) std::size (tintColours); ++i)
        {
            const auto t = okLab (tintColours[i]);
            const auto d = (c.l - t.l) * (c.l - t.l) + (c.a - t.a) * (c.a - t.a) + (c.b - t.b) * (c.b - t.b);
            if (d < bestDistance)
            {
                bestDistance = d;
                best = i;
            }
        }
        return best;
    }

    juce::String colourText (std::uint32_t rgb) { return juce::String::toHexString ((int) rgb).paddedLeft ('0', 6); }

    //==============================================================================
    /** The `extensions.multisample` object kept in a bag: the `multisample` member of the bag's `extensions` key. */
    std::optional<json::Node> extensionOf (const engine::UnknownProperties& bag, bool topLevel)
    {
        const auto* p = topLevel ? bag.find ("", "multisample") : bag.find ("", "extensions");
        if (p == nullptr)
            return std::nullopt;

        auto node = json::parse (p->json.toStdString());
        if (! node.has_value() || node->kind != json::Node::Kind::object)
            return std::nullopt;

        if (topLevel)
            return node;

        for (auto& m : node->members)
            if (m.key == "multisample" && m.value.kind == json::Node::Kind::object)
                return m.value;
        return std::nullopt;
    }

    const json::Node* memberOf (const json::Node& object, std::string_view key)
    {
        for (const auto& m : object.members)
            if (m.key == key)
                return &m.value;
        return nullptr;
    }

    std::string compact (const json::Node& n)
    {
        // print() lays the tree out over lines; the bag holds compact text.
        std::string out;
        const auto text = json::print (n);
        json::Reader r (text.data(), text.size());
        r.capture (out);
        return out;
    }

    //==============================================================================
    class Importer
    {
    public:
        Importer (Import& target, const juce::String& source) : out (target), report (target.report.items)
        {
            out.report.format = "multisample";
            out.report.file = source;
        }

        /** Where the samples are: a zip's entries, or a folder's files. */
        struct Samples
        {
            const zip::Directory* directory = nullptr;
            juce::InputStream* archiveStream = nullptr;
            juce::File archive;                     // the zip, or the folder
            engine::Fingerprint archiveFingerprint;
        };

        void run (const juce::String& xmlText, const Samples& where, std::uint64_t seed)
        {
            samples = where;
            rng.setSeed ((juce::int64) seed);

            const auto depth = nestingDepth (xmlText);
            if (depth < 0)
                return refuse ("multisample.xml declares a DTD; refused");
            if (depth > maxXmlDepth)
                return refuse ("multisample.xml is nested deeper than " + juce::String (maxXmlDepth));

            const auto xml = juce::XmlDocument::parse (xmlText);
            if (xml == nullptr)
                return refuse ("multisample.xml is not XML");
            if (! xml->hasTagName ("multisample"))
                return refuse ("multisample.xml's root is <" + xml->getTagName() + ">, not <multisample>");

            out.instrument = engine::newInstrument (rng);
            out.instrument.groups.clear();
            auto& meta = out.instrument.meta;

            for (int i = 0; i < xml->getNumAttributes(); ++i)
            {
                const auto name = xml->getAttributeName (i);
                if (name == "name")
                    meta.name = xml->getAttributeValue (i);
                else
                    unknownAttribute ("multisample", name);
            }

            if (meta.name.isEmpty())
                meta.name = samples.archive.getFileNameWithoutExtension();

            juce::String generator;
            std::vector<juce::XmlElement*> sampleElements;

            for (auto* child : xml->getChildIterator())
            {
                const auto tag = child->getTagName();
                if (child->isTextElement())
                    continue;
                if (tag == "generator")
                    generator = child->getAllSubText().trim();
                else if (tag == "category")
                    meta.category = child->getAllSubText().trim();
                else if (tag == "creator")
                    meta.author = child->getAllSubText().trim();
                else if (tag == "description")
                    meta.description = child->getAllSubText().trim();
                else if (tag == "keywords")
                {
                    for (auto* k : child->getChildIterator())
                    {
                        if (k->isTextElement())
                            continue;
                        if (k->hasTagName ("keyword"))
                            meta.keywords.push_back (k->getAllSubText().trim());
                        else
                            unknownElement ("multisample/keywords/" + k->getTagName());
                    }
                }
                else if (tag == "group")
                    readGroup (*child);
                else if (tag == "sample")
                    sampleElements.push_back (child);
                else
                    unknownElement ("multisample/" + tag);
            }

            if (generator.isNotEmpty())
            {
                auto ext = json::Node::object();
                ext.add ("generator", json::Node::string (generator));
                out.instrument.extensions.set ("", "multisample", compact (ext));
            }

            for (auto* s : sampleElements)
                readSample (*s);

            if (ungrouped >= 0)
                bitwigGroups.push_back (ungrouped);

            assignRoundRobin();

            engine::validate (out.instrument, [this] (const engine::ValidationIssue& issue)
            {
                report.add (issue.code == "danglingReference" ? Severity::error : Severity::approximated,
                            issue.code, issue.what, issue.where, issue.message);
            }, rng);
            engine::assignHandles (out.instrument);

            out.report.groups = (int) out.instrument.groups.size();
            out.report.zones = 0;
            for (const auto& g : out.instrument.groups)
                out.report.zones += (int) g.zones.size();
        }

        void refuse (const juce::String& why)
        {
            out.result = juce::Result::fail (why);
            out.instrument = {};
        }

    private:
        Import& out;
        ReportBuilder report;
        juce::Random rng;
        Samples samples;
        std::vector<int> bitwigGroups;          // Agate group index per Bitwig group index
        int ungrouped = -1;                     // the "Ungrouped" group's index, made on first use
        std::map<juce::String, juce::String> sampleIds;    // `file` → sample ID
        std::vector<std::vector<int>> roundRobin;          // per Agate group: its round-robin zones' indices, file order

        void unknownAttribute (const juce::String& element, const juce::String& name)
        {
            if (element == "sample" && name == "round-robin")
                report.add (Severity::info, "ignored", "sample@round-robin", element,
                            "written by the format's README example, not part of its schema; ignored");
            else
                report.add (Severity::unsupported, "unknownAttribute", element + "@" + name, element, "not part of the format; ignored");
        }

        void unknownElement (const juce::String& path)
        {
            report.add (Severity::unsupported, "unknownElement", path, path, "not part of the format; ignored");
        }

        juce::String drawId (engine::IdKind kind)
        {
            auto& instrument = out.instrument;
            return engine::drawId (kind, rng, [&] (const juce::String& id) { return engine::idsOf (instrument, kind).contains (id); });
        }

        int newGroup (const juce::String& name)
        {
            engine::Group g;
            g.id = drawId (engine::IdKind::group);
            g.name = name;
            out.instrument.groups.push_back (std::move (g));
            roundRobin.emplace_back();
            return (int) out.instrument.groups.size() - 1;
        }

        void readGroup (const juce::XmlElement& e)
        {
            const auto index = newGroup (e.getStringAttribute ("name"));
            bitwigGroups.push_back (index);
            auto& g = out.instrument.groups[(size_t) index];

            for (int i = 0; i < e.getNumAttributes(); ++i)
            {
                const auto name = e.getAttributeName (i);
                if (name == "name")
                    continue;
                if (name != "color")
                {
                    unknownAttribute ("group", name);
                    continue;
                }

                const auto colour = parseColour (e.getAttributeValue (i));
                if (! colour.has_value())
                {
                    report.add (Severity::approximated, "invalidValue", "group@color", "group",
                                "not a six-digit hex colour; the group takes the first tint");
                    continue;
                }

                g.tint = nearestTint (*colour);
                auto ext = json::Node::object();
                ext.add ("color", json::Node::string (colourText (*colour)));
                auto wrapper = json::Node::object();
                wrapper.add ("multisample", std::move (ext));
                g.unknown.set ("", "extensions", compact (wrapper));
            }

            for (auto* child : e.getChildIterator())
                if (! child->isTextElement())
                    unknownElement ("multisample/group/" + child->getTagName());
        }

        std::optional<double> numberAttribute (const juce::XmlElement& e, const char* name, const juce::String& what)
        {
            if (! e.hasAttribute (name))
                return std::nullopt;

            const auto v = parseNumber (e.getStringAttribute (name));
            if (! v.has_value())
                report.add (Severity::approximated, "invalidValue", what, what, "not a number; the default is used");
            return v;
        }

        /** An integer attribute: fractions round (reported), values outside [lo, hi] clamp (reported). */
        std::optional<int> intAttribute (const juce::XmlElement& e, const char* name, const juce::String& what, int lo, int hi)
        {
            const auto v = numberAttribute (e, name, what);
            if (! v.has_value())
                return std::nullopt;

            auto r = std::round (*v);
            if (! juce::exactlyEqual (r, *v))
                report.add (Severity::approximated, "rounded", what, what, "a fraction where the format has an integer; rounded");
            if (r < lo || r > hi)
            {
                report.add (Severity::approximated, "clamped", what, what, "outside " + juce::String (lo) + " … " + juce::String (hi) + "; clamped");
                r = std::clamp (r, (double) lo, (double) hi);
            }
            return (int) r;
        }

        /** A position in frames: fractions round (reported), negatives become 0, beyond 2⁴⁰ clamps. */
        std::optional<std::int64_t> frameAttribute (const juce::XmlElement& e, const char* name, const juce::String& what)
        {
            const auto v = numberAttribute (e, name, what);
            if (! v.has_value())
                return std::nullopt;

            auto r = std::round (*v);
            if (! juce::exactlyEqual (r, *v))
                report.add (Severity::approximated, "rounded", what, what, "a fractional frame position; rounded to the nearest frame");
            if (r < 0 || r > (double) engine::maxFrame)
            {
                report.add (Severity::approximated, "clamped", what, what, "outside the file; clamped");
                r = std::clamp (r, 0.0, (double) engine::maxFrame);
            }
            return (std::int64_t) r;
        }

        void checkAttributes (const juce::XmlElement& e, const juce::String& path, std::initializer_list<const char*> known)
        {
            for (int i = 0; i < e.getNumAttributes(); ++i)
            {
                const auto name = e.getAttributeName (i);
                if (std::none_of (known.begin(), known.end(), [&] (const char* k) { return name == k; }))
                    unknownAttribute (path, name);
            }
        }

        struct Range
        {
            int low, high, lowFade = 0, highFade = 0;
        };

        Range readRange (const juce::XmlElement* e, const juce::String& path, int low, int high, int lo, int hi)
        {
            Range r { low, high };
            if (e == nullptr)
                return r;

            r.low = intAttribute (*e, "low", path + "@low", lo, hi).value_or (low);
            r.high = intAttribute (*e, "high", path + "@high", lo, hi).value_or (high);
            r.lowFade = intAttribute (*e, "low-fade", path + "@low-fade", 0, hi).value_or (0);
            r.highFade = intAttribute (*e, "high-fade", path + "@high-fade", 0, hi).value_or (0);
            return r;
        }

        /** The sample table's entry for a `file` attribute, made on first use; empty when the path is refused. */
        juce::String sampleFor (const juce::String& file)
        {
            if (const auto it = sampleIds.find (file); it != sampleIds.end())
                return it->second;

            const auto normalised = file.replaceCharacter ('\\', '/');
            if (! zip::isSafeName (normalised))
            {
                report.add (Severity::error, "unsafePath", "sample@file", file,
                            "a path that leaves the multisample (absolute, or with ..); the sample is left out");
                sampleIds[file] = {};
                return {};
            }

            engine::SampleRef ref;
            ref.id = drawId (engine::IdKind::sample);
            ref.name = normalised.fromLastOccurrenceOf ("/", false, false);

            if (samples.directory != nullptr)
            {
                const auto* entry = samples.directory->find (normalised);
                if (entry == nullptr)
                    for (const auto& e : samples.directory->entries)
                        if (e.name.equalsIgnoreCase (normalised))
                        {
                            entry = &e;
                            report.add (Severity::info, "caseMismatch", "sample@file", file, "found in the archive under another case");
                            break;
                        }

                ref.container.type = engine::SampleContainer::Type::zip;
                ref.container.entry = entry != nullptr ? entry->name : normalised;
                ref.path = samples.archive.getFileName();
                ref.absolutePath = samples.archive.getFullPathName();
                ref.fingerprint = samples.archiveFingerprint;

                if (entry == nullptr || entry->isDirectory())
                    report.add (Severity::error, "missingFile", "sample@file", file, "not in the archive; its zones load silent and marked");
                else if (! entry->isStored())
                    report.add (Severity::info, "compressedEntry", "sample@file", file,
                                "stored compressed: extracted once to the cache to play, not read in place");
            }
            else
            {
                const auto onDisk = samples.archive.getChildFile (normalised);
                ref.path = samples.archive.getFileName() + "/" + normalised;
                ref.absolutePath = onDisk.getFullPathName();
                if (const auto f = onDisk.existsAsFile() ? fingerprintOf (onDisk) : std::nullopt)
                    ref.fingerprint = *f;
                else
                    report.add (Severity::error, "missingFile", "sample@file", file, "not in the folder; its zones load silent and marked");
            }

            out.instrument.samples.push_back (ref);
            sampleIds[file] = ref.id;
            return ref.id;
        }

        /** The sample's length in frames, read from its header; for a loop whose stop is the file's end. */
        std::optional<std::int64_t> framesOf (const juce::String& file)
        {
            std::unique_ptr<juce::InputStream> stream;
            const auto normalised = file.replaceCharacter ('\\', '/');
            if (samples.directory != nullptr)
            {
                const auto* entry = samples.directory->find (normalised);
                if (entry == nullptr || samples.archiveStream == nullptr || ! entry->isStored())
                    return std::nullopt;
                // The reader owns the window; the window leaves the archive stream to its owner.
                juce::WavAudioFormat wav;
                std::unique_ptr<juce::AudioFormatReader> reader (
                    wav.createReaderFor (new juce::SubregionStream (samples.archiveStream, entry->dataOffset, entry->size, false), true));
                if (reader == nullptr)
                    return std::nullopt;
                return reader->lengthInSamples;
            }

            juce::AudioFormatManager formats;
            formats.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (samples.archive.getChildFile (normalised)));
            return reader != nullptr ? std::optional<std::int64_t> (reader->lengthInSamples) : std::nullopt;
        }

        void readSample (const juce::XmlElement& e)
        {
            checkAttributes (e, "sample", { "file", "sample-start", "sample-stop", "gain", "group", "parameter-1", "parameter-2",
                                            "parameter-3", "reverse", "zone-logic" });

            const auto file = e.getStringAttribute ("file");
            if (file.isEmpty())
            {
                report.add (Severity::error, "missingAttribute", "sample@file", "sample", "a sample without a file; left out");
                return;
            }

            const auto sampleId = sampleFor (file);
            if (sampleId.isEmpty())
                return;

            engine::Zone z;
            z.id = drawId (engine::IdKind::zone);
            z.name = file.replaceCharacter ('\\', '/').fromLastOccurrenceOf ("/", false, false).upToLastOccurrenceOf (".", false, false);
            z.sampleId = sampleId;
            z.start = frameAttribute (e, "sample-start", "sample@sample-start").value_or (0);
            z.end = frameAttribute (e, "sample-stop", "sample@sample-stop").value_or (engine::endOfSample);
            // The anchor and an unused loop follow the start, so validation reports nothing the file never said.
            z.anchor = z.start;
            z.loop.start = z.start;
            z.levelDb = (float) numberAttribute (e, "gain", "sample@gain").value_or (0.0);

            if (e.hasAttribute ("reverse"))
            {
                if (const auto b = parseBool (e.getStringAttribute ("reverse")))
                    z.reverse = *b;
                else
                    report.add (Severity::approximated, "invalidValue", "sample@reverse", "sample", "not a boolean; false is used");
            }

            bool isRoundRobin = false;
            if (e.hasAttribute ("zone-logic"))
            {
                const auto logic = e.getStringAttribute ("zone-logic");
                if (logic == "round-robin")
                    isRoundRobin = true;
                else if (logic != "always-play")
                    report.add (Severity::unsupported, "unknownValue", "sample@zone-logic", "sample", "\"" + logic + "\" is not a zone logic; always-play is used");
            }

            auto ext = json::Node::object();
            for (int p = 1; p <= 3; ++p)
            {
                const auto attribute = "parameter-" + juce::String (p);
                const auto v = numberAttribute (e, attribute.toRawUTF8(), "sample@" + attribute);
                if (v.has_value() && ! juce::exactlyEqual (*v, 0.0))
                {
                    ext.add (("parameter" + juce::String (p)).toStdString(), json::Node::number (*v));
                    report.add (Severity::info, "kept", "sample@" + attribute, "sample",
                                "no Agate modulation source; kept for export");
                }
            }

            const juce::XmlElement *key = nullptr, *velocity = nullptr, *select = nullptr, *loop = nullptr;
            for (auto* child : e.getChildIterator())
            {
                if (child->isTextElement())
                    continue;
                const auto tag = child->getTagName();
                if (tag == "key")
                    key = child;
                else if (tag == "velocity")
                    velocity = child;
                else if (tag == "select")
                    select = child;
                else if (tag == "loop")
                    loop = child;
                else
                    unknownElement ("multisample/sample/" + tag);
            }

            if (key != nullptr)
            {
                checkAttributes (*key, "key", { "root", "track", "tune", "low", "high", "low-fade", "high-fade" });
                z.rootKey = intAttribute (*key, "root", "key@root", 0, 127).value_or (60);
                z.pitchTracking = (float) numberAttribute (*key, "track", "key@track").value_or (1.0);
                applyTune (z, numberAttribute (*key, "tune", "key@tune").value_or (0.0));
            }

            const auto keys = readRange (key, "key", 0, 127, 0, 127);
            z.keyLo = keys.low;
            z.keyHi = keys.high;
            z.keyFadeIn = keys.lowFade;
            z.keyFadeOut = keys.highFade;

            if (velocity != nullptr)
                checkAttributes (*velocity, "velocity", { "low", "high", "low-fade", "high-fade" });

            // The README's own example writes low="0"; no note has velocity 0, so 0 and 1 are the same edge.
            const auto velocities = readRange (velocity, "velocity", 1, 127, 0, 127);
            z.velLo = std::max (1, velocities.low);
            z.velHi = std::max (1, velocities.high);
            z.velFadeIn = velocities.lowFade;
            z.velFadeOut = velocities.highFade;

            if (select != nullptr)
            {
                checkAttributes (*select, "select", { "low", "high", "low-fade", "high-fade" });
                const auto s = readRange (select, "select", 1, 127, 0, 127);
                if (s.low > 1 || s.high < 127 || s.lowFade != 0 || s.highFade != 0)
                {
                    auto range = json::Node::object();
                    range.add ("low", json::Node::integer (s.low));
                    range.add ("high", json::Node::integer (s.high));
                    range.add ("lowFade", json::Node::integer (s.lowFade));
                    range.add ("highFade", json::Node::integer (s.highFade));
                    ext.add ("select", std::move (range));
                    report.add (Severity::unsupported, "unsupported", "select", "sample/select",
                                "Agate has no select dimension: the zone plays over the whole range; kept for export");
                }
            }

            if (loop != nullptr)
                readLoop (*loop, z, file);

            if (! ext.isEmpty())
            {
                auto wrapper = json::Node::object();
                wrapper.add ("multisample", std::move (ext));
                z.unknown.set ("", "extensions", compact (wrapper));
            }

            const auto groupIndex = groupOf (e);
            auto& group = out.instrument.groups[(size_t) groupIndex];
            if (isRoundRobin)
                roundRobin[(size_t) groupIndex].push_back ((int) group.zones.size());
            group.zones.push_back (std::move (z));
        }

        /** `tune` in semitones; beyond ±1 semitone the whole part moves the root (exact only at a key track of 1). */
        void applyTune (engine::Zone& z, double tune)
        {
            const auto cents = tune * 100.0;
            if (std::abs (cents) <= 100.0)
            {
                z.fineTune = (float) cents;
                return;
            }

            const auto whole = std::round (tune);
            const auto root = (double) z.rootKey - whole;
            if (juce::exactlyEqual (z.pitchTracking, 1.0f) && root >= 0 && root <= 127)
            {
                z.rootKey = (int) root;
                z.fineTune = (float) ((tune - whole) * 100.0);
                report.add (Severity::info, "transposed", "key@tune", "key", "a transposition beyond a semitone; the root moves instead");
                return;
            }

            z.fineTune = (float) std::clamp (cents, -100.0, 100.0);
            report.add (Severity::approximated, "clamped", "key@tune",
                        "key", "a transposition beyond a semitone with a key track other than 1 or a root off the keyboard; clamped to ±100 cents");
        }

        void readLoop (const juce::XmlElement& e, engine::Zone& z, const juce::String& file)
        {
            checkAttributes (e, "loop", { "mode", "start", "stop", "fade" });

            const auto mode = e.getStringAttribute ("mode", "off");
            if (mode == "off")
                return;

            if (mode == "loop")
                z.loop.mode = engine::LoopMode::forward;
            else if (mode == "ping-pong")
                z.loop.mode = engine::LoopMode::alternate;
            else
            {
                report.add (Severity::unsupported, "unknownValue", "loop@mode", "loop", "\"" + mode + "\" is not a loop mode; the loop is off");
                return;
            }

            z.loop.start = frameAttribute (e, "start", "loop@start").value_or (0);
            const auto stop = frameAttribute (e, "stop", "loop@stop");
            z.loop.end = stop.value_or (engine::endOfSample);

            auto fade = numberAttribute (e, "fade", "loop@fade").value_or (0.0);
            if (fade < 0.0 || fade > 1.0)
            {
                report.add (Severity::approximated, "clamped", "loop@fade", "loop", "outside 0 … 1; clamped");
                fade = std::clamp (fade, 0.0, 1.0);
            }

            if (fade > 0.0)
            {
                // The stop defaults to the file's end: its length is needed to turn the fraction into frames.
                auto end = stop;
                if (! end.has_value())
                    end = framesOf (file);

                if (! end.has_value())
                {
                    report.add (Severity::approximated, "noLength", "loop@fade", "loop",
                                "the loop runs to the file's end and the file's length is unknown; no crossfade");
                    return;
                }

                const auto exact = fade * (double) (*end - z.loop.start);
                z.loop.crossfade = (std::int64_t) std::max (0.0, std::round (exact));
            }
        }

        int groupOf (const juce::XmlElement& e)
        {
            auto index = -1;
            if (e.hasAttribute ("group"))
            {
                const auto v = parseNumber (e.getStringAttribute ("group"));
                if (! v.has_value() || ! juce::exactlyEqual (std::round (*v), *v))
                    report.add (Severity::approximated, "invalidValue", "sample@group", "sample", "not a group index; the sample is ungrouped");
                else if (*v >= (double) bitwigGroups.size() || *v < -1.0)
                    report.add (Severity::approximated, "invalidValue", "sample@group", "sample", "no such group; the sample is ungrouped");
                else
                    index = (int) *v;
            }

            if (index >= 0)
                return bitwigGroups[(size_t) index];

            if (ungrouped < 0)
                ungrouped = newGroup ("Ungrouped");
            return ungrouped;
        }

        /** Round robin among the round-robin zones of a group with the same key and velocity ranges, in file order (NOTES.md). */
        void assignRoundRobin()
        {
            for (size_t g = 0; g < roundRobin.size(); ++g)
            {
                auto& zones = out.instrument.groups[g].zones;
                std::map<std::array<int, 4>, std::vector<int>> sets;
                for (auto i : roundRobin[g])
                {
                    const auto& z = zones[(size_t) i];
                    sets[{ z.keyLo, z.keyHi, z.velLo, z.velHi }].push_back (i);
                }

                for (auto& [range, members] : sets)
                {
                    juce::ignoreUnused (range);
                    if ((int) members.size() > engine::maxRoundRobinLength)
                        report.add (Severity::approximated, "clamped", "sample@zone-logic", "sample",
                                    "more than 16 round-robin zones on one range; the cycle stops at 16 and the rest share positions");

                    const auto length = std::min ((int) members.size(), engine::maxRoundRobinLength);
                    for (size_t k = 0; k < members.size(); ++k)
                    {
                        auto& z = zones[(size_t) members[k]];
                        z.rrLength = length;
                        z.rrPosition = (int) (k % (size_t) length) + 1;
                    }
                }
            }
        }
    };

    juce::String textOfEntry (const juce::MemoryBlock& bytes, bool& valid)
    {
        auto* data = static_cast<const char*> (bytes.getData());
        auto size = (int) bytes.getSize();
        if (size >= 3 && (unsigned char) data[0] == 0xef && (unsigned char) data[1] == 0xbb && (unsigned char) data[2] == 0xbf)
        {
            data += 3;
            size -= 3;
        }

        valid = juce::CharPointer_UTF8::isValidString (data, size) && std::memchr (data, 0, (size_t) size) == nullptr;
        return valid ? juce::String::fromUTF8 (data, size) : juce::String();
    }

    std::uint64_t seedOf (const juce::String& text)
    {
        const auto utf8 = text.toStdString();
        return xxh64 (utf8.data(), utf8.size());
    }

    void stampImport (Import& r, const juce::File& source, const engine::Fingerprint& fingerprint)
    {
        if (r.result.failed())
            return;
        engine::ImportedFrom from;
        from.format = "multisample";
        from.path = source.getFullPathName();
        from.fingerprint = fingerprint;
        from.date = juce::Time::getCurrentTime().toISO8601 (true);
        r.instrument.meta.importedFrom = from;
    }
} // namespace

Import importArchive (juce::InputStream& stream, const juce::File& archiveFile)
{
    Import result;
    Importer importer (result, archiveFile.getFullPathName());

    const auto directory = zip::readDirectory (stream);
    if (directory.result.failed())
    {
        importer.refuse ("not a .multisample archive: " + directory.result.getErrorMessage());
        return result;
    }

    const auto* xml = directory.find (xmlEntry);
    if (xml == nullptr)
    {
        importer.refuse ("not a .multisample archive: no multisample.xml at its root");
        return result;
    }

    juce::MemoryBlock bytes;
    if (const auto r = zip::readEntry (stream, *xml, bytes, maxXmlBytes); r.failed())
    {
        importer.refuse ("multisample.xml: " + r.getErrorMessage());
        return result;
    }

    bool valid = false;
    const auto text = textOfEntry (bytes, valid);
    if (! valid)
    {
        importer.refuse ("multisample.xml is not UTF-8 text");
        return result;
    }

    const auto fingerprint = fingerprintOf (stream);
    if (! fingerprint.has_value())
    {
        importer.refuse ("could not read the archive");
        return result;
    }

    Importer::Samples where;
    where.directory = &directory;
    where.archiveStream = &stream;
    where.archive = archiveFile;
    where.archiveFingerprint = *fingerprint;
    importer.run (text, where, seedOf (text));
    stampImport (result, archiveFile, *fingerprint);
    return result;
}

Import importFile (const juce::File& file)
{
    if (file.isDirectory())
    {
        Import result;
        Importer importer (result, file.getFullPathName());
        const auto xml = file.getChildFile (xmlEntry);

        if (! xml.existsAsFile())
        {
            importer.refuse ("not a .multisample folder: no multisample.xml in it");
            return result;
        }

        if (xml.getSize() > maxXmlBytes)
        {
            importer.refuse ("multisample.xml is larger than 16 MiB; it is treated as damaged");
            return result;
        }

        juce::MemoryBlock bytes;
        bool valid = false;
        const auto text = xml.loadFileAsData (bytes) ? textOfEntry (bytes, valid) : juce::String();
        if (! valid)
        {
            importer.refuse ("multisample.xml is not UTF-8 text");
            return result;
        }

        Importer::Samples where;
        where.archive = file;
        importer.run (text, where, seedOf (text));
        stampImport (result, file, fingerprintOf (xml).value_or (engine::Fingerprint {}));
        return result;
    }

    auto stream = file.createInputStream();
    if (stream == nullptr)
    {
        Import result;
        Importer importer (result, file.getFullPathName());
        importer.refuse ("could not open " + file.getFullPathName());
        return result;
    }

    return importArchive (*stream, file);
}

//==============================================================================
namespace
{
    void lost (ReportBuilder& r, const juce::String& what, const juce::String& where, const juce::String& message)
    {
        r.add (Severity::unsupported, "lost", what, where, message);
    }

    bool isDefault (const engine::Offsets& o) { return o.isZero(); }

    /** The positions each round-robin zone takes on re-import: among same-range round-robin zones, in emitted order. */
    bool roundRobinCarries (const engine::Group& g)
    {
        std::map<std::array<int, 4>, std::vector<const engine::Zone*>> sets;
        for (const auto& z : g.zones)
            if (z.rrLength > 0)
                sets[{ z.keyLo, z.keyHi, z.velLo, z.velHi }].push_back (&z);

        for (const auto& [range, zones] : sets)
        {
            juce::ignoreUnused (range);
            for (size_t k = 0; k < zones.size(); ++k)
                if (zones[k]->rrPosition != (int) k + 1 || zones[k]->rrLength != (int) zones.size())
                    return false;
        }
        return true;
    }
} // namespace

std::vector<ReportItem> exportLosses (const engine::Instrument& instrument)
{
    std::vector<ReportItem> items;
    ReportBuilder r (items);
    const engine::VoiceSettings voiceDefaults;
    const auto& v = instrument.voice;

    if (v.filters != voiceDefaults.filters || v.routing != voiceDefaults.routing || ! juce::exactlyEqual (v.blend, voiceDefaults.blend))
        lost (r, "filters", "voice", "the format leaves filters to the instrument that plays it");
    if (! juce::exactlyEqual (v.drive, 0.0f))
        lost (r, "drive", "voice", "the format leaves drive to the instrument that plays it");
    if (v.env != voiceDefaults.env)
        lost (r, "envelopes", "voice", "the format leaves envelopes to the instrument that plays it");
    if (v.lfo != voiceDefaults.lfo)
        lost (r, "lfos", "voice", "the format leaves LFOs to the instrument that plays it");
    if (v.velocityCurve != voiceDefaults.velocityCurve)
        lost (r, "velocityCurve", "voice", "the format has no velocity curve");
    if (v.keySwitch.has_value())
        lost (r, "keySwitch", "voice", "the format has no key switches");
    if (v.polyphony != voiceDefaults.polyphony || v.glideMode != voiceDefaults.glideMode || v.bendUp != voiceDefaults.bendUp
        || v.bendDown != voiceDefaults.bendDown || v.mpe != voiceDefaults.mpe)
        lost (r, "voiceSettings", "voice", "polyphony, glide, bend and MPE settings stay with the instrument");

    const engine::Globals globalsDefaults;
    if (instrument.globals != globalsDefaults)
        lost (r, "hostParameters", "globals", "volume, pan, tune, glide, filter and amplitude envelope settings stay with the instrument");

    for (const auto& slot : instrument.matrix)
        if (! slot.bypass && (! juce::exactlyEqual (slot.amount, 0.0f) || (slot.via.source != engine::ModSource::none && ! juce::exactlyEqual (slot.amountAtViaMin, 0.0f))))
            lost (r, "matrix", "matrix", "the format has no modulation");

    const engine::Instrument blank;
    if (instrument.macroNames != blank.macroNames)
        lost (r, "macros", "macros", "the format has no macros");
    if (instrument.quick.has_value())
        lost (r, "quick", "quick", "the Quick page is Agate's own");

    for (size_t gi = 0; gi < instrument.groups.size(); ++gi)
    {
        const auto& g = instrument.groups[gi];
        const auto where = "groups[" + juce::String ((int) gi) + "]";
        const engine::Group gd;

        if (g.rules != gd.rules)
            lost (r, "groupRules", where, "key switches, CC ranges, channels, release triggers and round-robin chains across groups have no form in the format");
        if (g.choke != gd.choke)
            lost (r, "choke", where, "the format has no choke");
        if (g.voiceLimit != 0 || g.notePolyphony != 0)
            lost (r, "voiceLimits", where, "the format has no voice limits");
        if (g.output != 0)
            lost (r, "output", where, "the format has one output");
        if (! juce::exactlyEqual (g.pan, 0.0f))
            lost (r, "pan", where, "the format has no pan");
        if (! isDefault (g.offsets))
            lost (r, "offsets", where, "filter and envelope offsets stay with the instrument");
        if (g.crossfadeCurve != gd.crossfadeCurve || g.crossfadeSource != gd.crossfadeSource)
            lost (r, "crossfadeCurve", where, "the format has no crossfade curve or source");
        if (g.mute || g.solo)
            lost (r, "muteSolo", where, "the format has no mute or solo");
        if (! roundRobinCarries (g))
            r.add (Severity::approximated, "approximated", "roundRobin", where,
                   "round robin is written as zone logic; positions follow the zones' order among the same ranges");

        for (size_t zi = 0; zi < g.zones.size(); ++zi)
        {
            const auto& z = g.zones[zi];
            const auto zw = where + ".zones[" + juce::String ((int) zi) + "]";

            if (! juce::exactlyEqual (z.pan, 0.0f))
                lost (r, "pan", zw, "the format has no pan");
            if (! juce::exactlyEqual (z.keyScaleDbPerOct, 0.0f))
                lost (r, "keyLevel", zw, "the format has no key scaling");
            if (z.fadeIn != 0 || z.fadeOut != 0)
                lost (r, "fades", zw, "the format has no fade in or out");
            if (z.anchor != z.start)
                lost (r, "anchor", zw, "the format has no anchor");
            if (z.output >= 0)
                lost (r, "output", zw, "the format has one output");
            if (! isDefault (z.offsets))
                lost (r, "offsets", zw, "filter and envelope offsets stay with the instrument");
            if (z.oneShot)
                lost (r, "oneShot", zw, "the format has no one-shot");
            if (! juce::exactlyEqual (z.randomLo, 0.0f) || ! juce::exactlyEqual (z.randomHi, 1.0f))
                lost (r, "random", zw, "the format has no random range");
            if (z.slice.has_value())
                lost (r, "slice", zw, "the slice index is the Quick page's");
            if (z.loop.playToEndOnRelease)
                lost (r, "playToEndOnRelease", zw, "the format loops through the release");
            if (z.loop.mode != engine::LoopMode::off && z.loop.crossfade > 0 && z.loop.crossfadeShape != engine::LoopCrossfadeShape::equalGain)
                lost (r, "loopCrossfadeShape", zw, "the format's crossfade has no shape");
            if (z.loop.mode == engine::LoopMode::reverse)
                r.add (Severity::approximated, "approximated", "loopReverse", zw, "the format has no reverse loop; written as a forward loop");
            if (z.flex.has_value() && z.flex->enabled)
            {
                if (z.flex->renderedSampleId.isNotEmpty())
                    r.add (Severity::approximated, "approximated", "flex", zw, "the rendered Flex file is exported in place of the original");
                else
                    lost (r, "flex", zw, "Flex is Agate's own; render it first to keep it");
            }
        }
    }

    return items;
}

namespace
{
    struct Exported
    {
        juce::String entry;                 // the name in the archive
        std::int64_t frames = -1;
        bool ok = false;
    };

    /** A WAV in memory from any reader: integer PCM at its own depth (8–32), float sources as 32-bit float. */
    bool convertToWav (juce::AudioFormatReader& reader, juce::MemoryBlock& out)
    {
        const auto bits = reader.usesFloatingPointData ? 32 : std::clamp ((int) reader.bitsPerSample, 8, 32);
        std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::MemoryOutputStream> (out, false);
        const auto options = juce::AudioFormatWriterOptions {}
                                 .withSampleRate (reader.sampleRate)
                                 .withNumChannels ((int) reader.numChannels)
                                 .withBitsPerSample (bits)
                                 .withSampleFormat (reader.usesFloatingPointData ? juce::AudioFormatWriterOptions::SampleFormat::floatingPoint
                                                                                 : juce::AudioFormatWriterOptions::SampleFormat::integral);
        juce::WavAudioFormat wav;
        auto writer = wav.createWriterFor (stream, options);
        if (writer == nullptr)
            return false;

        return writer->writeFromAudioReader (reader, 0, reader.lengthInSamples);
    }

    bool isWav (const void* data, size_t size)
    {
        const auto* b = static_cast<const char*> (data);
        return size >= 12 && std::memcmp (b, "RIFF", 4) == 0 && std::memcmp (b + 8, "WAVE", 4) == 0;
    }

    juce::String safeEntryName (const juce::String& name) { return zip::safeComponent (name, "sample"); }

    juce::String uniqueName (const juce::String& wanted, std::set<juce::String>& taken)
    {
        auto name = wanted;
        for (int n = 2; taken.count (name.toLowerCase()) > 0; ++n)
            name = wanted.upToLastOccurrenceOf (".", false, false) + " (" + juce::String (n) + ")"
                 + (wanted.containsChar ('.') ? "." + wanted.fromLastOccurrenceOf (".", false, false) : juce::String());
        taken.insert (name.toLowerCase());
        return name;
    }

    juce::String number (double v) { return juce::String (json::formatDouble (v)); }
    juce::String number (float v) { return juce::String (json::formatFloat (v)); }
} // namespace

Export exportFile (const engine::Instrument& instrument, const std::vector<SampleLocation>& locations, const juce::File& destination,
                   const SampleDecoder& decoder)
{
    Export result;
    result.items = exportLosses (instrument);
    ReportBuilder report (result.items);

    std::map<juce::String, Exported> exported;     // by sample ID
    std::vector<std::unique_ptr<juce::MemoryBlock>> held;
    std::vector<zip::Source> entries;
    std::set<juce::String> taken { juce::String (xmlEntry).toLowerCase() };

    auto exportSample = [&] (const juce::String& sampleId) -> const Exported&
    {
        if (const auto it = exported.find (sampleId); it != exported.end())
            return it->second;

        auto& e = exported[sampleId];
        const auto* ref = instrument.findSample (sampleId);
        if (ref == nullptr)
        {
            report.add (Severity::error, "missingSample", "zone.sample", sampleId, "a zone without a sample; left out");
            return e;
        }

        const auto location = exportLocationOf (*ref, locations);
        if (location.status == SampleStatus::changed)
        {
            report.add (Severity::error, "changedSample", "sample", ref->name, "the file at its path is another recording; its zones are left out");
            return e;
        }

        if (location.status != SampleStatus::found)
        {
            report.add (Severity::error, "missingSample", "sample", ref->name, "the sample was not found; its zones are left out");
            return e;
        }

        juce::String name = ref->container.type == engine::SampleContainer::Type::zip ? ref->container.entry.fromLastOccurrenceOf ("/", false, false)
                          : ref->container.type == engine::SampleContainer::Type::sf2  ? ref->container.sampleName + ".wav"
                                                                                       : location.file.getFileName();
        name = safeEntryName (name);

        std::unique_ptr<juce::AudioFormatReader> reader;
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();

        if (ref->container.type == engine::SampleContainer::Type::none)
        {
            juce::MemoryBlock head;
            {
                juce::FileInputStream in (location.file);
                head.setSize (12);
                if (in.openedOk() && in.read (head.getData(), 12) == 12 && isWav (head.getData(), 12))
                {
                    juce::WavAudioFormat wav;
                    reader.reset (wav.createReaderFor (location.file.createInputStream().release(), true));
                    if (reader != nullptr)
                    {
                        e.entry = uniqueName (name, taken);
                        e.frames = reader->lengthInSamples;
                        e.ok = true;
                        entries.push_back (zip::Source::ofFile (e.entry, location.file));
                        return e;
                    }
                }
            }
            reader.reset (formats.createReaderFor (location.file));
        }
        else if (ref->container.type == engine::SampleContainer::Type::zip)
        {
            auto stream = zip::openArchiveEntry (location.file, ref->container.entry);
            auto bytes = std::make_unique<juce::MemoryBlock>();
            if (stream != nullptr && zip::readWhole (*stream, *bytes, zip::maxArchiveBytes))
            {
                if (isWav (bytes->getData(), bytes->getSize()))
                {
                    juce::WavAudioFormat wav;
                    std::unique_ptr<juce::AudioFormatReader> header (wav.createReaderFor (new juce::MemoryInputStream (*bytes, false), true));
                    if (header != nullptr)
                    {
                        e.entry = uniqueName (name, taken);
                        e.frames = header->lengthInSamples;
                        e.ok = true;
                        entries.push_back (zip::Source::ofData (e.entry, bytes->getData(), (std::int64_t) bytes->getSize()));
                        held.push_back (std::move (bytes));
                        return e;
                    }
                }
                held.push_back (std::move (bytes));
                reader.reset (formats.createReaderFor (std::make_unique<juce::MemoryInputStream> (*held.back(), false)));
            }
        }

        if (reader == nullptr && decoder)
            reader = decoder (*ref, location);

        if (reader == nullptr)
        {
            report.add (Severity::error, "unreadableSample", "sample", ref->name, "the sample could not be read; its zones are left out");
            return e;
        }

        auto wav = std::make_unique<juce::MemoryBlock>();
        if (! convertToWav (*reader, *wav))
        {
            report.add (Severity::error, "unreadableSample", "sample", ref->name, "the sample could not be converted to WAV; its zones are left out");
            return e;
        }

        report.add (Severity::approximated, "converted", "sample", ref->name,
                    "the format embeds WAV files: converted at the sample's own bit depth (float sources at 32-bit float)");
        e.entry = uniqueName (name.upToLastOccurrenceOf (".", false, false).isEmpty() ? name + ".wav"
                                                                                       : name.upToLastOccurrenceOf (".", false, false) + ".wav",
                              taken);
        e.frames = reader->lengthInSamples;
        e.ok = true;
        entries.push_back (zip::Source::ofData (e.entry, wav->getData(), (std::int64_t) wav->getSize()));
        held.push_back (std::move (wav));
        return e;
    };

    juce::XmlElement root ("multisample");
    root.setAttribute ("name", instrument.meta.name);
    root.createNewChildElement ("generator")->addTextElement ("Agate");
    root.createNewChildElement ("category")->addTextElement (instrument.meta.category);
    root.createNewChildElement ("creator")->addTextElement (instrument.meta.author);
    root.createNewChildElement ("description")->addTextElement (instrument.meta.description);
    auto* keywords = root.createNewChildElement ("keywords");
    for (const auto& k : instrument.meta.keywords)
        keywords->createNewChildElement ("keyword")->addTextElement (k);

    for (const auto& g : instrument.groups)
    {
        auto* group = root.createNewChildElement ("group");
        group->setAttribute ("name", g.name);

        // The imported colour while the tint still matches it; else the tint's own colour, unless the group never had one.
        juce::String colour = g.tint != 0 ? colourText (tintColours[(size_t) (((g.tint % 6) + 6) % 6)]) : juce::String();
        if (const auto ext = extensionOf (g.unknown, false))
            if (const auto* c = memberOf (*ext, "color"); c != nullptr && c->text.size() >= 2)
                if (const auto parsed = parseColour (juce::String (c->text.substr (1, c->text.size() - 2))))
                    if (nearestTint (*parsed) == g.tint)
                        colour = colourText (*parsed);
        if (colour.isNotEmpty())
            group->setAttribute ("color", colour);
    }

    for (size_t gi = 0; gi < instrument.groups.size(); ++gi)
    {
        const auto& g = instrument.groups[gi];
        for (const auto& z : g.zones)
        {
            auto sampleId = z.sampleId;
            if (z.flex.has_value() && z.flex->enabled && z.flex->renderedSampleId.isNotEmpty())
                sampleId = z.flex->renderedSampleId;

            if (sampleId.isEmpty())
            {
                report.add (Severity::error, "missingSample", "zone.sample", z.name, "a zone without a sample; left out");
                continue;
            }

            const auto& s = exportSample (sampleId);
            if (! s.ok)
                continue;

            auto* sample = root.createNewChildElement ("sample");
            sample->setAttribute ("file", s.entry);
            sample->setAttribute ("sample-start", number ((double) z.start));
            if (z.end >= 0)
                sample->setAttribute ("sample-stop", number ((double) z.end));
            sample->setAttribute ("gain", number (z.levelDb + g.levelDb));
            sample->setAttribute ("group", (int) gi);

            const auto ext = extensionOf (z.unknown, false);
            for (int p = 1; p <= 3; ++p)
                if (ext.has_value())
                    if (const auto* v = memberOf (*ext, ("parameter" + juce::String (p)).toStdString()))
                        sample->setAttribute ("parameter-" + juce::String (p), juce::String (v->text));

            sample->setAttribute ("reverse", z.reverse ? "true" : "false");
            sample->setAttribute ("zone-logic", z.rrLength > 0 ? "round-robin" : "always-play");

            auto* key = sample->createNewChildElement ("key");
            key->setAttribute ("root", z.rootKey);
            key->setAttribute ("track", number (z.pitchTracking));
            key->setAttribute ("tune", number ((double) z.fineTune / 100.0));
            key->setAttribute ("low", z.keyLo);
            key->setAttribute ("high", z.keyHi);
            key->setAttribute ("low-fade", z.keyFadeIn);
            key->setAttribute ("high-fade", z.keyFadeOut);

            auto* velocity = sample->createNewChildElement ("velocity");
            velocity->setAttribute ("low", z.velLo);
            velocity->setAttribute ("high", z.velHi);
            velocity->setAttribute ("low-fade", z.velFadeIn);
            velocity->setAttribute ("high-fade", z.velFadeOut);

            auto* select = sample->createNewChildElement ("select");
            if (ext.has_value())
                if (const auto* range = memberOf (*ext, "select"); range != nullptr && range->kind == json::Node::Kind::object)
                    for (const auto& [from, to] : { std::pair { "low", "low" }, { "high", "high" }, { "lowFade", "low-fade" }, { "highFade", "high-fade" } })
                        if (const auto* v = memberOf (*range, from))
                            select->setAttribute (to, juce::String (v->text));

            if (z.loop.mode != engine::LoopMode::off)
            {
                auto* loop = sample->createNewChildElement ("loop");
                loop->setAttribute ("mode", z.loop.mode == engine::LoopMode::alternate ? "ping-pong" : "loop");
                loop->setAttribute ("start", number ((double) z.loop.start));

                // A loop to the file's end with a crossfade needs the length to say the fade as a fraction.
                auto stop = z.loop.end;
                if (stop < 0 && z.loop.crossfade > 0)
                    stop = s.frames;
                if (stop >= 0)
                    loop->setAttribute ("stop", number ((double) stop));

                const auto length = (double) (stop - z.loop.start);
                const auto fade = z.loop.crossfade > 0 && length > 0 ? (double) z.loop.crossfade / length : 0.0;
                loop->setAttribute ("fade", number (fade));
            }
        }
    }

    const auto xml = root.toString (juce::XmlElement::TextFormat().singleLine().withoutHeader());
    const auto text = ("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n" + xml + "\n").toStdString();
    entries.insert (entries.begin(), zip::Source::ofData (xmlEntry, text.data(), (std::int64_t) text.size()));

    result.result = zip::writeFile (destination, entries);
    return result;
}

} // namespace agate::formats::multisample
