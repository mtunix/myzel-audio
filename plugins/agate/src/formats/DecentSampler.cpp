#include "formats/DecentSampler.h"

#include "dsp/engine/InstrumentModel.h"
#include "formats/Fingerprint.h"
#include "formats/PackReport.h"
#include "formats/PackZip.h"
#include "formats/SfzImport.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstring>
#include <map>
#include <set>

namespace agate::formats::decentsampler
{

using Severity = ReportItem::Severity;

namespace
{
    constexpr int maxXmlDepth = 64;
    constexpr double silentDb = -96.0;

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
        const auto t = text.trim().toLowerCase();
        if (t == "true" || t == "1")
            return true;
        if (t == "false" || t == "0")
            return false;
        return std::nullopt;
    }

    /** JUCE's XML reader recurses per level: a hostile nesting is refused before parsing; −1 for a DTD. */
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

    juce::String textOf (const juce::MemoryBlock& bytes, bool& valid)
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

    /** `base/relative` with `.` and `..` resolved; empty when it climbs out of the archive's root or is absolute. */
    juce::String resolveInArchive (const juce::String& baseFolder, const juce::String& relative)
    {
        const auto path = relative.replaceCharacter ('\\', '/');
        if (path.startsWithChar ('/') || (path.length() >= 2 && path[1] == ':'))
            return {};

        juce::StringArray parts;
        parts.addTokens (baseFolder, "/", {});
        parts.removeEmptyStrings();
        juce::StringArray more;
        more.addTokens (path, "/", {});

        for (const auto& p : more)
        {
            if (p.isEmpty() || p == ".")
                continue;
            if (p == "..")
            {
                if (parts.isEmpty())
                    return {};
                parts.remove (parts.size() - 1);
                continue;
            }
            parts.add (p);
        }

        const auto joined = parts.joinIntoString ("/");
        return zip::isSafeName (joined) ? joined : juce::String();
    }

    //==============================================================================
    /** Attributes the importer reads, on any of the three levels (the guide allows most on all three). */
    const std::set<juce::String>& mappedAttributes()
    {
        static const std::set<juce::String> names {
            "path", "name", "rootNote", "loNote", "hiNote", "loVel", "hiVel", "start", "end", "tuning", "volume", "pan",
            "pitchKeyTrack", "tuningIgnoresKeyTrack", "ampVelTrack", "trigger", "releaseTriggerDecay", "loopEnabled",
            "loopStart", "loopEnd", "loopCrossfade", "loopCrossfadeMode", "loopDuringRelease", "attack", "ampEnvAttack",
            "decay", "ampEnvDecay", "sustain", "ampEnvSustain", "release", "ampEnvRelease", "ampEnvDelay", "ampEnvHold",
            "attackCurve", "decayCurve", "releaseCurve", "ampEnvEnabled", "seqMode", "seqLength", "seqPosition", "tags",
            "silencedByTags", "silencingMode", "silencingDecay", "output1Target", "output1Volume", "playbackMode",
            "sampleMode", "beats", "originalTempo", "slices",
            // <groups> and <group> only
            "globalVolume", "globalPan", "globalTuning", "glideTime", "glideMode", "groupVolume", "groupPan",
            "groupTuning", "enabled",
        };
        return names;
    }

    /** Known to the guide, no Agate equivalent: one report line each. */
    const std::map<juce::String, juce::String>& unsupportedAttributes()
    {
        static const std::map<juce::String, juce::String> names {
            { "previousNotes", "no previous-note condition in Agate" },
            { "legatoInterval", "no interval condition in Agate" },
            { "delay", "no delayed note start in Agate" },
            { "delayUnit", "no delayed note start in Agate" },
            { "retriggerEnabled", "no pattern retrigger in Agate" },
            { "retriggerInterval", "no pattern retrigger in Agate" },
            { "retriggerIntervalUnit", "no pattern retrigger in Agate" },
            { "sliceGrid", "Flex follows the tempo without Decent Sampler's slices" },
            { "sliceLoopMode", "Flex follows the tempo without Decent Sampler's slices" },
            { "sliceEnvelope", "Flex follows the tempo without Decent Sampler's slices" },
            { "modVolume", "no per-sample modulation volume" },
        };
        return names;
    }

    bool isCcAttribute (const juce::String& name, const char* prefix)
    {
        if (! name.startsWith (prefix))
            return false;
        const auto digits = name.substring ((int) std::strlen (prefix));
        return digits.isNotEmpty() && digits.containsOnly ("0123456789") && digits.length() <= 3;
    }

    /** A sample's values before they become a zone and its group's rules. */
    struct SampleCalc
    {
        int dsGroup = 0;
        engine::Zone zone;
        double delay = 0, attack = 0, hold = 0, decay = 0, sustain = 1, release = 0.1;
        double attackCurve = -100, decayCurve = 100, releaseCurve = 100;
        double velTrack = 1.0;
        engine::Rules rules;
        juce::StringArray tags, silencedBy;
        float silencingFade = 0.006f;
        bool silencingRelease = false;
        juce::String seqMode { "always" };
        int seqPosition = 1, seqLength = 0;
        bool positionOnSample = false;
        bool continuous = false;
        int output = -1;
    };

    //==============================================================================
    class Importer
    {
    public:
        /** Where the samples are: a folder on disk, or a zip's entries. */
        struct Samples
        {
            juce::File presetFolder;                // on disk
            const zip::Directory* directory = nullptr;
            juce::File archive;
            juce::String archiveFolder;             // the preset entry's folder inside the archive
            engine::Fingerprint archiveFingerprint;
        };

        Importer (DocumentRead& target, const juce::String& source) : out (target), report (target.report.items)
        {
            out.report.format = "dspreset";
            out.report.file = source;
        }

        void refuse (const juce::String& why)
        {
            out.result = juce::Result::fail (why);
            out.instrument = {};
        }

        void run (const juce::String& text, const Samples& where, const juce::String& fallbackName)
        {
            samples = where;
            const auto utf8 = text.toStdString();
            rng.setSeed ((juce::int64) xxh64 (utf8.data(), utf8.size()));

            const auto depth = nestingDepth (text);
            if (depth < 0)
                return refuse ("the preset declares a DTD; refused");
            if (depth > maxXmlDepth)
                return refuse ("the preset is nested deeper than " + juce::String (maxXmlDepth));

            const auto xml = juce::XmlDocument::parse (text);
            if (xml == nullptr)
                return refuse ("not XML");
            if (! xml->hasTagName ("DecentSampler"))
                return refuse ("the root is <" + xml->getTagName() + ">, not <DecentSampler>");

            out.instrument = engine::newInstrument (rng);
            out.instrument.groups.clear();
            out.instrument.meta.name = fallbackName;
            for (const auto kind : { engine::IdKind::sample, engine::IdKind::group, engine::IdKind::zone, engine::IdKind::slot })
                for (const auto& id : engine::idsOf (out.instrument, kind))
                    taken.insert (id);

            for (int i = 0; i < xml->getNumAttributes(); ++i)
                if (xml->getAttributeName (i) != "minVersion")
                    unknownAttribute ("DecentSampler", xml->getAttributeName (i));

            int groupsSeen = 0;
            for (auto* child : xml->getChildIterator())
            {
                if (child->isTextElement())
                    continue;
                const auto tag = child->getTagName();
                if (tag == "groups")
                {
                    if (++groupsSeen == 2)
                        report.add (Severity::approximated, "repeated", "groups", "DecentSampler/groups",
                                    "a preset has one <groups>; the later ones are read as well, their own settings for their groups only");
                    readGroups (*child);
                }
                else if (tag == "ui" || tag == "effects" || tag == "modulators" || tag == "midi" || tag == "tags" || tag == "buses"
                         || tag == "noteSequences" || tag == "arpeggiator")
                    report.add (Severity::unsupported, "unsupportedElement", tag, "DecentSampler/" + tag,
                                tag == "ui" ? "custom interfaces are not Agate's; the controls and their bindings are dropped"
                                            : "no Agate equivalent; dropped");
                else
                    unknownElement ("DecentSampler/" + tag);
            }

            assemble();

            engine::validate (out.instrument, [this] (const engine::ValidationIssue& issue)
            {
                report.add (issue.code == "danglingReference" ? Severity::error : Severity::approximated, issue.code, issue.what, issue.where,
                            issue.message);
            }, rng);
            engine::assignHandles (out.instrument);

            out.report.groups = (int) out.instrument.groups.size();
            out.report.zones = 0;
            for (const auto& g : out.instrument.groups)
                out.report.zones += (int) g.zones.size();
        }

    private:
        DocumentRead& out;
        ReportBuilder report;
        juce::Random rng;
        Samples samples;

        struct DsGroup
        {
            juce::String name;
            bool enabled = true;
            double levelDb = 0, pan = 0;
        };

        std::vector<DsGroup> dsGroups;
        std::vector<SampleCalc> calcs;
        std::map<juce::String, juce::String> sampleIds;     // resolved path → sample ID
        double globalTuning = 0;
        std::optional<double> glideTime;
        juce::String glideMode { "legato" };

        void unknownAttribute (const juce::String& element, const juce::String& name)
        {
            report.add (Severity::unsupported, "unknownAttribute", element + "@" + name, element, "not in the developer guide; ignored");
        }

        void unknownElement (const juce::String& path)
        {
            report.add (Severity::unsupported, "unknownElement", path, path, "not in the developer guide; ignored");
        }

        std::set<juce::String> taken;   // every ID drawn, so a draw does not list the instrument's IDs again

        juce::String drawId (engine::IdKind kind)
        {
            auto id = engine::drawId (kind, rng, [this] (const juce::String& candidate) { return taken.count (candidate) != 0; });
            taken.insert (id);
            return id;
        }

        //==============================================================================
        /** The three levels a sample's attribute is looked up in, most specific first. */
        struct Chain
        {
            const juce::XmlElement* levels[3] {};

            /** The first level that has one of `names` (earlier names win on the same level, the guide's aliases). */
            std::optional<juce::String> find (std::initializer_list<const char*> names) const
            {
                for (const auto* e : levels)
                    if (e != nullptr)
                        for (const auto* n : names)
                            if (e->hasAttribute (n))
                                return e->getStringAttribute (n);
                return std::nullopt;
            }
        };

        std::optional<double> number (const Chain& c, std::initializer_list<const char*> names, const juce::String& what)
        {
            const auto text = c.find (names);
            if (! text.has_value())
                return std::nullopt;
            const auto v = parseNumber (*text);
            if (! v.has_value())
                report.add (Severity::approximated, "invalidValue", what, what, "not a number; the default is used");
            return v;
        }

        std::optional<double> numberOn (const juce::XmlElement& e, const char* name, const juce::String& what)
        {
            if (! e.hasAttribute (name))
                return std::nullopt;
            Chain c;
            c.levels[0] = &e;
            return number (c, { name }, what);
        }

        std::optional<bool> boolean (const Chain& c, std::initializer_list<const char*> names, const juce::String& what)
        {
            const auto text = c.find (names);
            if (! text.has_value())
                return std::nullopt;
            const auto v = parseBool (*text);
            if (! v.has_value())
                report.add (Severity::approximated, "invalidValue", what, what, "not true, false, 1 or 0; the default is used");
            return v;
        }

        /** `volume`: linear 0…1 (and above), or dB with a `dB` suffix (the guide's two spellings). */
        std::optional<double> volumeDb (const juce::String& text, const juce::String& what)
        {
            auto t = text.trim();
            const auto isDb = t.endsWithIgnoreCase ("db");
            if (isDb)
                t = t.dropLastCharacters (2).trim();

            const auto v = parseNumber (t);
            if (! v.has_value())
            {
                report.add (Severity::approximated, "invalidValue", what, what, "not a volume; 0 dB is used");
                return std::nullopt;
            }
            if (isDb)
                return *v;
            if (*v <= 0.0)
            {
                report.add (Severity::approximated, "clamped", what, what, "a linear volume of 0 or below; −96 dB");
                return silentDb;
            }
            return 20.0 * std::log10 (*v);
        }

        int intIn (double v, int lo, int hi, const juce::String& what)
        {
            auto r = std::round (v);
            if (! juce::exactlyEqual (r, v))
                report.add (Severity::approximated, "rounded", what, what, "a fraction where an integer belongs; rounded");
            if (r < lo || r > hi)
            {
                report.add (Severity::approximated, "clamped", what, what, "outside " + juce::String (lo) + " … " + juce::String (hi) + "; clamped");
                r = std::clamp (r, (double) lo, (double) hi);
            }
            return (int) r;
        }

        std::int64_t frameIn (double v, const juce::String& what)
        {
            auto r = std::round (v);
            if (! juce::exactlyEqual (r, v))
                report.add (Severity::approximated, "rounded", what, what, "a fractional frame position; rounded");
            if (r < 0 || r > (double) engine::maxFrame)
            {
                report.add (Severity::approximated, "clamped", what, what, "outside the file; clamped");
                r = std::clamp (r, 0.0, (double) engine::maxFrame);
            }
            return (std::int64_t) r;
        }

        void checkAttributes (const juce::XmlElement& e, const juce::String& element)
        {
            for (int i = 0; i < e.getNumAttributes(); ++i)
            {
                const auto name = e.getAttributeName (i);
                if (mappedAttributes().count (name) != 0 || isCcAttribute (name, "loCC") || isCcAttribute (name, "hiCC"))
                    continue;
                if (isCcAttribute (name, "onLoCC") || isCcAttribute (name, "onHiCC"))
                {
                    report.add (Severity::unsupported, "unsupported", "onLoCC/onHiCC", element,
                                "samples started by a controller message are not Agate's; the zone plays on note-on");
                    continue;
                }
                if (name.startsWith ("output") && name != "output1Target" && name != "output1Volume")
                {
                    if (! (name.endsWith ("Target") && e.getAttributeValue (i) == "NO_OUTPUT"))
                        report.add (Severity::unsupported, "unsupported", "output2…8Target", element,
                                    "a zone plays to one output in Agate; the further outputs are dropped");
                    continue;
                }
                if (const auto it = unsupportedAttributes().find (name); it != unsupportedAttributes().end())
                {
                    report.add (Severity::unsupported, "unsupported", name, element, it->second);
                    continue;
                }
                unknownAttribute (element, name);
            }
        }

        //==============================================================================
        void readGroups (const juce::XmlElement& groups)
        {
            checkAttributes (groups, "groups");

            Chain top;
            top.levels[0] = &groups;
            double levelDb = 0.0;
            if (const auto v = top.find ({ "globalVolume", "volume" }))
                levelDb = volumeDb (*v, "groups@volume").value_or (0.0);
            const auto pan = numberOn (groups, "globalPan", "groups@globalPan").value_or (0.0);
            globalTuning = numberOn (groups, "globalTuning", "groups@globalTuning").value_or (globalTuning);

            glideTime = numberOn (groups, "glideTime", "groups@glideTime");
            glideMode = groups.getStringAttribute ("glideMode", glideMode);

            for (auto* child : groups.getChildIterator())
            {
                if (child->isTextElement())
                    continue;
                if (child->hasTagName ("group"))
                    readGroup (groups, *child, levelDb, pan);
                else
                    unknownElement ("groups/" + child->getTagName());
            }
        }

        void readGroup (const juce::XmlElement& groups, const juce::XmlElement& group, double groupsLevelDb, double globalPan)
        {
            checkAttributes (group, "group");
            for (const auto* a : { "glideTime", "glideMode" })
                if (group.hasAttribute (a))
                    report.add (Severity::unsupported, "unsupported", juce::String ("group@") + a, "group", "glide is the instrument's in Agate; set on <groups>");

            DsGroup g;
            g.name = group.getStringAttribute ("name");
            if (g.name.isEmpty())
                g.name = "Group " + juce::String (dsGroups.size() + 1);

            Chain own;
            own.levels[0] = &group;
            g.enabled = boolean (own, { "enabled" }, "group@enabled").value_or (true);
            g.levelDb = groupsLevelDb;
            if (const auto v = own.find ({ "groupVolume", "volume" }))
                g.levelDb += volumeDb (*v, "group@volume").value_or (0.0);
            g.pan = globalPan + numberOn (group, "groupPan", "group@groupPan").value_or (0.0);
            const auto groupTuning = numberOn (group, "groupTuning", "group@groupTuning").value_or (0.0);

            const auto index = (int) dsGroups.size();
            dsGroups.push_back (g);

            for (auto* child : group.getChildIterator())
            {
                if (child->isTextElement())
                    continue;
                if (child->hasTagName ("sample"))
                    readSample (groups, group, *child, index, groupTuning);
                else if (child->hasTagName ("oscillator"))
                    report.add (Severity::unsupported, "unsupportedElement", "oscillator", "group/oscillator", "Agate plays samples only; dropped");
                else
                    unknownElement ("group/" + child->getTagName());
            }
        }

        juce::String sampleFor (const juce::String& path)
        {
            if (const auto it = sampleIds.find (path); it != sampleIds.end())
                return it->second;

            engine::SampleRef ref;
            ref.name = path.replaceCharacter ('\\', '/').fromLastOccurrenceOf ("/", false, false);

            if (samples.directory != nullptr)
            {
                const auto entryName = resolveInArchive (samples.archiveFolder, path);
                if (entryName.isEmpty())
                {
                    report.add (Severity::error, "unsafePath", "sample@path", path,
                                "a path that leaves the library (absolute, or with ..); the sample is left out");
                    sampleIds[path] = {};
                    return {};
                }

                const auto* entry = samples.directory->find (entryName);
                if (entry == nullptr)
                    for (const auto& e : samples.directory->entries)
                        if (e.name.equalsIgnoreCase (entryName))
                        {
                            entry = &e;
                            report.add (Severity::info, "caseMismatch", "sample@path", path, "found in the library under another case");
                            break;
                        }

                ref.container.type = engine::SampleContainer::Type::zip;
                ref.container.entry = entry != nullptr ? entry->name : entryName;
                ref.path = samples.archive.getFileName();
                ref.absolutePath = samples.archive.getFullPathName();
                ref.fingerprint = samples.archiveFingerprint;

                if (entry == nullptr || entry->isDirectory())
                    report.add (Severity::error, "missingFile", "sample@path", path, "not in the library; its zones load silent and marked");
            }
            else
            {
                const auto normalised = path.replaceCharacter ('\\', '/');
                const auto file = samples.presetFolder.getChildFile (normalised);
                ref.path = juce::File::isAbsolutePath (normalised) ? file.getRelativePathFrom (samples.presetFolder).replaceCharacter ('\\', '/')
                                                                   : normalised;
                ref.absolutePath = file.getFullPathName();
                if (const auto f = file.existsAsFile() ? fingerprintOf (file) : std::nullopt)
                    ref.fingerprint = *f;
                else
                    report.add (Severity::error, "missingFile", "sample@path", path, "not found; its zones load silent and marked");
            }

            ref.id = drawId (engine::IdKind::sample);
            out.instrument.samples.push_back (ref);
            sampleIds[path] = ref.id;
            return ref.id;
        }

        /** The file's own loop (smpl), which the guide uses when loopEnabled has no points. */
        std::optional<std::pair<std::int64_t, std::int64_t>> fileLoop (const juce::String& sampleId)
        {
            for (const auto& s : out.instrument.samples)
                if (s.id == sampleId && s.container.type == engine::SampleContainer::Type::none)
                    if (const auto header = readSfzSampleHeader (juce::File (s.absolutePath)))
                        return header->loop;
            return std::nullopt;
        }

        void readSample (const juce::XmlElement& groups, const juce::XmlElement& group, const juce::XmlElement& e, int dsGroup, double groupTuning)
        {
            checkAttributes (e, "sample");

            Chain c;
            c.levels[0] = &e;
            c.levels[1] = &group;
            c.levels[2] = &groups;

            const auto path = e.getStringAttribute ("path");
            if (path.isEmpty())
            {
                report.add (Severity::error, "missingAttribute", "sample@path", "sample", "a sample without a path; left out");
                return;
            }

            const auto sampleId = sampleFor (path);
            if (sampleId.isEmpty())
                return;

            SampleCalc s;
            s.dsGroup = dsGroup;
            auto& z = s.zone;
            z.id = drawId (engine::IdKind::zone);
            z.sampleId = sampleId;
            z.name = e.getStringAttribute ("name", path.replaceCharacter ('\\', '/').fromLastOccurrenceOf ("/", false, false).upToLastOccurrenceOf (".", false, false));

            if (const auto root = number (c, { "rootNote" }, "sample@rootNote"))
                z.rootKey = intIn (*root, 0, 127, "sample@rootNote");
            else
                report.add (Severity::approximated, "missingAttribute", "sample@rootNote", "sample", "required by the guide; 60 is used");

            z.keyLo = intIn (number (c, { "loNote" }, "sample@loNote").value_or (0.0), 0, 127, "sample@loNote");
            z.keyHi = intIn (number (c, { "hiNote" }, "sample@hiNote").value_or (127.0), 0, 127, "sample@hiNote");
            // Velocity 0 is no note: a range from 0 starts at 1.
            z.velLo = std::max (1, intIn (number (c, { "loVel" }, "sample@loVel").value_or (1.0), 0, 127, "sample@loVel"));
            z.velHi = std::max (1, intIn (number (c, { "hiVel" }, "sample@hiVel").value_or (127.0), 0, 127, "sample@hiVel"));

            if (const auto v = numberOn (e, "start", "sample@start"))
                z.start = frameIn (*v, "sample@start");
            // The anchor and an unused loop follow the start, so validation reports nothing the file never said.
            z.anchor = z.start;
            z.loop.start = z.start;
            // `end` and the loop points are inclusive (the guide's default end is the length − 1).
            if (const auto v = numberOn (e, "end", "sample@end"))
                z.end = frameIn (*v, "sample@end") + 1;

            if (e.hasAttribute ("volume"))
                z.levelDb = (float) volumeDb (e.getStringAttribute ("volume"), "sample@volume").value_or (0.0);
            // `pan` inherits (the most specific wins); groupPan and globalPan add (dsGroups).
            z.pan = (float) (number (c, { "pan" }, "sample@pan").value_or (0.0) / 100.0);

            auto track = number (c, { "pitchKeyTrack" }, "sample@pitchKeyTrack").value_or (1.0);
            if (track < 0.0 || track > 2.0)
            {
                report.add (Severity::approximated, "clamped", "pitchKeyTrack", "sample", "outside 0 … 2; clamped");
                track = std::clamp (track, 0.0, 2.0);
            }
            z.pitchTracking = (float) track;
            const auto ignoresTrack = boolean (c, { "tuningIgnoresKeyTrack" }, "tuningIgnoresKeyTrack").value_or (false);
            const auto tuning = number (c, { "tuning" }, "sample@tuning").value_or (0.0) + groupTuning;
            // Tuning is added to the note before key tracking, so it scales with the track unless told not to.
            applyTuning (z, ignoresTrack ? tuning : tuning * track);
            if (! ignoresTrack && track < 1.0 && ! juce::exactlyEqual (globalTuning, 0.0))
                report.add (Severity::approximated, "globalTuning", "groups@globalTuning", "groups",
                            "Agate's Tune applies in full; Decent Sampler scales it with a pitchKeyTrack below 1");

            readEnvelope (c, s);
            readLoop (c, s);
            readRules (c, s);

            if (const auto v = boolean (c, { "ampEnvEnabled" }, "ampEnvEnabled"))
                z.oneShot = ! *v;

            if (const auto mode = c.find ({ "playbackMode" }); mode.has_value() && *mode != "auto")
                report.add (Severity::info, "ignored", "playbackMode", "sample", "Load into RAM is the user's setting in Agate, not the instrument's");

            if (const auto mode = c.find ({ "sampleMode" }); mode.has_value() && *mode != "normal")
            {
                if (*mode == "slice_stretch")
                {
                    engine::FlexSettings f;
                    f.enabled = true;
                    f.mode = engine::FlexMode::followTempo;
                    if (const auto beats = number (c, { "beats" }, "beats"))
                    {
                        f.tempoSource = engine::TempoSource::loopLength;
                        f.beats = *beats;
                    }
                    else if (const auto tempo = number (c, { "originalTempo" }, "originalTempo"))
                        f.tempo = *tempo;
                    else
                        f.tempoSource = engine::TempoSource::loopLength;
                    z.flex = f;
                    report.add (Severity::approximated, "sliceStretch", "sampleMode", "sample",
                                "slice stretch plays through Flex (Follow tempo) on the whole region; Decent Sampler's slice points are not used");
                }
                else
                    report.add (Severity::unsupported, "unknownValue", "sampleMode", "sample", "\"" + *mode + "\" is not a sample mode; normal is used");
            }

            if (const auto target = c.find ({ "output1Target" }))
            {
                if (target->startsWith ("AUX_STEREO_OUTPUT_"))
                {
                    const auto n = target->fromLastOccurrenceOf ("_", false, false).getIntValue();
                    if (n >= 1 && n <= 8)
                        s.output = n;
                    else
                        report.add (Severity::approximated, "output", "output1Target", "sample", "Agate has outputs 2 … 9; the zone plays to Main");
                }
                else if (*target != "MAIN_OUTPUT")
                    report.add (Severity::unsupported, "output", "output1Target", "sample", "\"" + *target + "\": buses and no-output are not Agate's; the zone plays to Main");
            }
            if (const auto v = c.find ({ "output1Volume" }))
                z.levelDb += (float) volumeDb (*v, "output1Volume").value_or (0.0);

            calcs.push_back (std::move (s));
        }

        /** Tuning in semitones; beyond ±1 the whole part moves the root (exact at a key track of 1). */
        void applyTuning (engine::Zone& z, double semitones)
        {
            const auto cents = semitones * 100.0;
            if (std::abs (cents) <= 100.0)
            {
                z.fineTune = (float) cents;
                return;
            }

            const auto whole = std::round (semitones);
            const auto root = (double) z.rootKey - whole;
            if (juce::exactlyEqual (z.pitchTracking, 1.0f) && root >= 0 && root <= 127)
            {
                z.rootKey = (int) root;
                z.fineTune = (float) ((semitones - whole) * 100.0);
                return;
            }

            z.fineTune = (float) std::clamp (cents, -100.0, 100.0);
            report.add (Severity::approximated, "clamped", "tuning", "sample",
                        "a transposition beyond a semitone with a key track other than 1 or a root off the keyboard; clamped to ±100 cents");
        }

        void readEnvelope (const Chain& c, SampleCalc& s)
        {
            auto seconds = [&] (std::initializer_list<const char*> names, const char* what, double fallback)
            {
                auto v = number (c, names, what).value_or (fallback);
                if (v < 0.0)
                {
                    report.add (Severity::approximated, "clamped", what, "envelope", "a negative time; 0");
                    v = 0.0;
                }
                return v;
            };

            s.delay = seconds ({ "ampEnvDelay" }, "ampEnvDelay", 0.0);
            s.attack = seconds ({ "ampEnvAttack", "attack" }, "attack", s.attack);
            s.hold = seconds ({ "ampEnvHold" }, "ampEnvHold", 0.0);
            s.decay = seconds ({ "ampEnvDecay", "decay" }, "decay", s.decay);
            s.release = seconds ({ "ampEnvRelease", "release" }, "release", s.release);
            s.sustain = std::clamp (number (c, { "ampEnvSustain", "sustain" }, "sustain").value_or (s.sustain), 0.0, 1.0);
            s.attackCurve = std::clamp (number (c, { "attackCurve" }, "attackCurve").value_or (s.attackCurve), -100.0, 100.0);
            s.decayCurve = std::clamp (number (c, { "decayCurve" }, "decayCurve").value_or (s.decayCurve), -100.0, 100.0);
            s.releaseCurve = std::clamp (number (c, { "releaseCurve" }, "releaseCurve").value_or (s.releaseCurve), -100.0, 100.0);
            s.velTrack = std::clamp (number (c, { "ampVelTrack" }, "ampVelTrack").value_or (1.0), 0.0, 1.0);
        }

        void readLoop (const Chain& c, SampleCalc& s)
        {
            auto& z = s.zone;
            const auto start = number (c, { "loopStart" }, "loopStart");
            const auto end = number (c, { "loopEnd" }, "loopEnd");
            // Without loopEnabled, points given mean a loop (inference: the guide gives no default).
            const auto enabled = boolean (c, { "loopEnabled" }, "loopEnabled").value_or (start.has_value() || end.has_value());
            if (! enabled)
                return;

            z.loop.mode = engine::LoopMode::forward;
            if (start.has_value() || end.has_value())
            {
                z.loop.start = start.has_value() ? frameIn (*start, "loopStart") : 0;
                z.loop.end = end.has_value() ? frameIn (*end, "loopEnd") + 1 : engine::endOfSample;
            }
            else if (const auto marked = fileLoop (z.sampleId))
            {
                z.loop.start = marked->first;
                z.loop.end = marked->second;
            }
            else
                report.add (Severity::info, "wholeLoop", "loopEnabled", "sample",
                            "no loop points and none in the file (or the file is inside a library); the whole sample loops");

            if (const auto xf = number (c, { "loopCrossfade" }, "loopCrossfade"); xf.has_value() && *xf > 0.0)
            {
                z.loop.crossfade = frameIn (*xf, "loopCrossfade");
                const auto mode = c.find ({ "loopCrossfadeMode" }).value_or ("equal_power");
                if (mode == "linear")
                    z.loop.crossfadeShape = engine::LoopCrossfadeShape::equalGain;
                else
                {
                    if (mode != "equal_power")
                        report.add (Severity::approximated, "unknownValue", "loopCrossfadeMode", "sample", "\"" + mode + "\": equal power is used");
                    z.loop.crossfadeShape = engine::LoopCrossfadeShape::equalPower;
                }
            }

            if (const auto during = boolean (c, { "loopDuringRelease" }, "loopDuringRelease"))
                z.loop.playToEndOnRelease = ! *during;

        }

        void readRules (const Chain& c, SampleCalc& s)
        {
            const auto trigger = c.find ({ "trigger" }).value_or ("attack");
            if (trigger == "release")
                s.rules.trigger = engine::Trigger::release;
            else if (trigger == "first")
                s.rules.trigger = engine::Trigger::first;
            else if (trigger == "legato")
                s.rules.trigger = engine::Trigger::legato;
            else if (trigger == "continuous")
                s.continuous = true;
            else if (trigger != "attack")
                report.add (Severity::unsupported, "unknownValue", "trigger", "sample", "\"" + trigger + "\" is not a trigger; attack is used");

            if (const auto text = c.find ({ "releaseTriggerDecay" }))
            {
                auto t = text->trim();
                double dbPerSecond = 0.0;
                if (t.endsWithIgnoreCase ("db"))
                    dbPerSecond = std::abs (parseNumber (t.dropLastCharacters (2)).value_or (0.0));
                else if (const auto f = parseNumber (t); f.has_value() && *f > 0.0 && *f < 1.0)
                    dbPerSecond = -20.0 * std::log10 (*f);
                s.rules.releaseDecay = (float) std::clamp (dbPerSecond, 0.0, 96.0);
            }

            // loCCN/hiCCN on any level; the most specific level that names a controller wins for it.
            std::map<int, engine::CcRule> cc;
            for (int level = 2; level >= 0; --level)
            {
                const auto* e = c.levels[level];
                if (e == nullptr)
                    continue;
                for (int i = 0; i < e->getNumAttributes(); ++i)
                {
                    const auto name = e->getAttributeName (i);
                    const auto lo = isCcAttribute (name, "loCC");
                    if (! lo && ! isCcAttribute (name, "hiCC"))
                        continue;
                    const auto number = name.substring (4).getIntValue();
                    const auto v = parseNumber (e->getAttributeValue (i));
                    if (number > 127 || ! v.has_value() || *v < 0.0)
                        continue;   // −1 is the guide's "off"
                    auto& rule = cc[number];
                    rule.cc = number;
                    (lo ? rule.lo : rule.hi) = intIn (*v, 0, 127, name);
                }
            }
            for (const auto& [number, rule] : cc)
            {
                juce::ignoreUnused (number);
                if ((int) s.rules.cc.size() == engine::maxCcRules)
                {
                    report.add (Severity::approximated, "dropped", "loCC/hiCC", "sample", "more than four controller conditions; the rest are dropped");
                    break;
                }
                s.rules.cc.push_back (rule);
            }

            s.seqMode = c.find ({ "seqMode" }).value_or ("always");
            s.seqLength = (int) number (c, { "seqLength" }, "seqLength").value_or (0.0);
            s.seqPosition = (int) number (c, { "seqPosition" }, "seqPosition").value_or (1.0);
            s.positionOnSample = c.levels[0]->hasAttribute ("seqPosition");

            s.tags.addTokens (c.find ({ "tags" }).value_or (""), ",", "\"");
            s.tags.trim();
            s.tags.removeEmptyStrings();
            s.silencedBy.addTokens (c.find ({ "silencedByTags" }).value_or (""), ",", "\"");
            s.silencedBy.trim();
            s.silencedBy.removeEmptyStrings();

            const auto mode = c.find ({ "silencingMode" }).value_or ("fast");
            s.silencingRelease = mode == "normal";
            if (const auto fade = number (c, { "silencingDecay" }, "silencingDecay"); fade.has_value() && *fade > 0.0)
            {
                s.silencingRelease = false;
                s.silencingFade = (float) *fade;
            }
        }

        //==============================================================================
        static double modeOf (const std::vector<double>& values, double fallback)
        {
            std::map<double, int> counts;
            for (auto v : values)
                ++counts[v];
            auto best = fallback;
            auto count = 0;
            for (const auto& [v, n] : counts)
                if (n > count)
                {
                    best = v;
                    count = n;
                }
            return best;
        }

        void assemble()
        {
            auto& ins = out.instrument;

            // Choke classes: one per tag some sample is silenced by, in order of first use.
            std::map<juce::String, int> classes;
            for (const auto& s : calcs)
                for (const auto& t : s.silencedBy)
                    if (classes.count (t) == 0)
                    {
                        if ((int) classes.size() == engine::maxChokeClasses)
                        {
                            report.add (Severity::approximated, "dropped", "silencedByTags", "sample", "more than 32 silencing tags; the rest do not silence");
                            break;
                        }
                        classes.emplace (t, (int) classes.size() + 1);
                    }

            for (const auto& s : calcs)
                if (s.continuous)
                {
                    report.add (Severity::unsupported, "unsupported", "trigger=continuous", "sample",
                                "background sounds that play without a note are not Agate's; the group is muted (it plays on note-on when unmuted)");
                    break;
                }

            assignRoundRobin();

            // One Agate group per Decent Sampler group and combination of group-level settings (Import, Partitioning).
            std::map<std::pair<int, juce::String>, int> agateGroup;
            std::vector<int> partitions (dsGroups.size(), 0);

            for (auto& s : calcs)
            {
                engine::Choke choke;
                for (const auto& t : s.tags)
                    if (const auto it = classes.find (t); it != classes.end())
                    {
                        if (choke.chokeClass == 0)
                            choke.chokeClass = it->second;
                        else
                            report.add (Severity::approximated, "tags", "tags", "sample",
                                        "a sample with two silencing tags; Agate's group has one choke class, the first is used");
                    }
                for (const auto& t : s.silencedBy)
                    if (const auto it = classes.find (t); it != classes.end())
                        choke.chokedBy |= 1u << (it->second - 1);
                if (choke.chokedBy != 0)
                {
                    choke.fade = std::clamp (s.silencingFade, 0.002f, 0.5f);
                    choke.fadeIsRelease = s.silencingRelease;
                }

                const auto key = juce::String (choke.chokeClass) + "|" + juce::String ((juce::int64) choke.chokedBy) + "|" + juce::String (choke.fade)
                               + "|" + juce::String ((int) choke.fadeIsRelease) + "|" + juce::String ((int) s.rules.trigger) + "|"
                               + juce::String (s.rules.releaseDecay) + "|" + ruleKey (s.rules) + "|" + juce::String ((int) s.continuous);

                auto [it, inserted] = agateGroup.try_emplace ({ s.dsGroup, key }, (int) ins.groups.size());
                if (inserted)
                {
                    const auto& ds = dsGroups[(size_t) s.dsGroup];
                    engine::Group g;
                    g.id = drawId (engine::IdKind::group);
                    const auto n = ++partitions[(size_t) s.dsGroup];
                    g.name = n == 1 ? ds.name : ds.name + " · " + juce::String (n);
                    if (n == 2)
                        report.add (Severity::info, "partitioned", "group", ds.name,
                                    "samples of one group differ in a setting that is the group's in Agate; split into groups");
                    g.levelDb = (float) ds.levelDb;
                    g.pan = (float) (ds.pan / 100.0);
                    g.mute = ! ds.enabled || s.continuous;
                    g.rules = s.rules;
                    g.choke = choke;
                    ins.groups.push_back (std::move (g));
                }

                s.zone.output = s.output;
                ins.groups[(size_t) it->second].zones.push_back (std::move (s.zone));
                zoneOf.push_back ({ it->second, (int) ins.groups[(size_t) it->second].zones.size() - 1 });
            }

            applyEnvelopes();

            ins.globals.tune = (float) globalTuning;
            if (glideTime.has_value() && *glideTime > 0.0 && glideMode != "off")
            {
                ins.globals.glide = (float) (*glideTime * 1000.0);
                if (glideMode == "legato")
                    ins.globals.polyMode = engine::VoiceMode::legato;
                else if (glideMode == "always")
                    report.add (Severity::approximated, "glideMode", "groups@glideMode", "groups",
                                "Agate glides in Mono and Legato; \"always\" in a polyphonic instrument glides only between overlapping notes");
            }
        }

        std::vector<std::pair<int, int>> zoneOf;    // per calc: Agate group, zone index

        static juce::String ruleKey (const engine::Rules& r)
        {
            juce::String k;
            for (const auto& c : r.cc)
                k << c.cc << ":" << c.lo << "-" << c.hi << ",";
            if (r.roundRobin.has_value())
                k << "rr" << r.roundRobin->chain << "/" << r.roundRobin->position << "/" << r.roundRobin->length << "/" << (int) r.roundRobin->mode;
            return k;
        }

        /**
            Round robin (NOTES.md): positions given on the group make group chains, one per mode;
            positions that differ inside a group make a zone round robin; true_random draws a random range.
        */
        void assignRoundRobin()
        {
            std::map<juce::String, int> chainLength;
            for (auto& s : calcs)
            {
                if (s.seqMode == "always")
                    continue;
                if (s.seqMode != "round_robin" && s.seqMode != "random" && s.seqMode != "true_random")
                {
                    report.add (Severity::unsupported, "unknownValue", "seqMode", "sample", "\"" + s.seqMode + "\" is not a round-robin mode; always is used");
                    s.seqMode = "always";
                    continue;
                }
                if (s.seqPosition < 1)
                    s.seqPosition = 1;
            }

            // Lengths: seqLength when given, else the highest position among the samples sharing the scope.
            std::map<int, std::set<int>> positionsInGroup;
            for (const auto& s : calcs)
                if (s.seqMode != "always")
                    positionsInGroup[s.dsGroup].insert (s.seqPosition);

            for (auto& s : calcs)
            {
                if (s.seqMode == "always")
                    continue;

                const auto inGroup = positionsInGroup[s.dsGroup].size() > 1;
                auto length = s.seqLength;
                if (length <= 0)
                {
                    // Within a group: its own positions; across groups: those of the other group-level chains of this mode.
                    length = 0;
                    for (const auto& o : calcs)
                        if (o.seqMode == s.seqMode && (inGroup ? o.dsGroup == s.dsGroup : positionsInGroup[o.dsGroup].size() <= 1))
                            length = std::max (length, o.seqPosition);
                }
                if (length > engine::maxRoundRobinLength)
                {
                    report.add (Severity::approximated, "clamped", "seqLength", "sample", "round robin longer than 16; positions beyond wrap");
                    length = engine::maxRoundRobinLength;
                }
                const auto position = (s.seqPosition - 1) % length + 1;

                if (s.seqMode == "true_random")
                {
                    s.zone.randomLo = (float) (position - 1) / (float) length;
                    s.zone.randomHi = (float) position / (float) length;
                }
                else if (inGroup)
                {
                    if (s.seqMode == "round_robin")
                    {
                        s.zone.rrPosition = position;
                        s.zone.rrLength = length;
                    }
                    else
                    {
                        s.zone.randomLo = (float) (position - 1) / (float) length;
                        s.zone.randomHi = (float) position / (float) length;
                        report.add (Severity::approximated, "random", "seqMode=random", "sample",
                                    "random among the samples of one group: a uniform draw that may repeat the last one");
                    }
                }
                else
                {
                    engine::RoundRobinRule rule;
                    rule.chain = s.seqMode;
                    rule.position = position;
                    rule.length = length;
                    rule.mode = s.seqMode == "random" ? engine::RoundRobinMode::random : engine::RoundRobinMode::cycle;
                    s.rules.roundRobin = rule;
                    chainLength[s.seqMode] = std::max (chainLength[s.seqMode], length);
                }
            }

            // A chain's members agree on its length (the engine's rule).
            for (auto& s : calcs)
                if (s.rules.roundRobin.has_value())
                    s.rules.roundRobin->length = chainLength[s.rules.roundRobin->chain];
        }

        /** Instrument values from the most common setting; groups' and zones' differences as zone offsets. */
        void applyEnvelopes()
        {
            if (calcs.empty())
                return;

            auto& ins = out.instrument;
            auto collect = [&] (auto member)
            {
                std::vector<double> v;
                for (const auto& s : calcs)
                    v.push_back (s.*member);
                return v;
            };

            const auto delay = modeOf (collect (&SampleCalc::delay), 0.0);
            const auto attack = modeOf (collect (&SampleCalc::attack), 0.0);
            const auto hold = modeOf (collect (&SampleCalc::hold), 0.0);
            const auto decay = modeOf (collect (&SampleCalc::decay), 0.0);
            const auto sustain = modeOf (collect (&SampleCalc::sustain), 1.0);
            const auto release = modeOf (collect (&SampleCalc::release), 0.1);
            const auto attackCurve = modeOf (collect (&SampleCalc::attackCurve), -100.0);
            const auto decayCurve = modeOf (collect (&SampleCalc::decayCurve), 100.0);
            const auto releaseCurve = modeOf (collect (&SampleCalc::releaseCurve), 100.0);
            const auto velTrack = modeOf (collect (&SampleCalc::velTrack), 1.0);

            ins.globals.ampAttack = (float) (attack * 1000.0);
            ins.globals.ampDecay = (float) (decay * 1000.0);
            ins.globals.ampSustain = (float) (sustain * 100.0);
            ins.globals.ampRelease = (float) (release * 1000.0);

            auto& env = ins.voice.env[0];
            env.delay = (float) delay;
            env.hold = (float) hold;
            // −100 logarithmic … 100 exponential (the guide); a logarithmic attack and an exponential
            // decay both move fast first, Agate's c > 0 (inference: the guide shows no formula).
            env.attackCurve = (float) (-attackCurve / 100.0);
            env.decayCurve = (float) (decayCurve / 100.0);
            env.releaseCurve = (float) (releaseCurve / 100.0);

            if (juce::exactlyEqual (velTrack, 1.0))
                ins.voice.velocityCurve.preset = engine::VelocityPreset::linear;
            else
            {
                // The guide defines t = 1 as gain v/127; t < 1 blends towards 1 (inference).
                ins.voice.velocityCurve.preset = engine::VelocityPreset::linear;
                ins.voice.velocityCurve.points = { { 1.0f, (float) (1.0 - velTrack + velTrack / 127.0) }, { 127.0f, 1.0f } };
            }

            bool curvesDiffer = false, trackDiffers = false;
            for (size_t i = 0; i < calcs.size(); ++i)
            {
                const auto& s = calcs[i];
                auto& z = ins.groups[(size_t) zoneOf[i].first].zones[(size_t) zoneOf[i].second];
                auto& o = z.offsets;
                o.envTime[0] = { (float) (s.delay - delay), (float) (s.attack - attack), (float) (s.hold - hold), (float) (s.decay - decay),
                                 (float) (s.release - release) };
                o.envSustain[0] = (float) (s.sustain - sustain);
                curvesDiffer = curvesDiffer || ! juce::exactlyEqual (s.attackCurve, attackCurve) || ! juce::exactlyEqual (s.decayCurve, decayCurve)
                            || ! juce::exactlyEqual (s.releaseCurve, releaseCurve);
                trackDiffers = trackDiffers || ! juce::exactlyEqual (s.velTrack, velTrack);
            }

            if (curvesDiffer)
                report.add (Severity::approximated, "envelopeCurve", "attackCurve/decayCurve/releaseCurve", "groups",
                            "Agate's envelope curves are the instrument's; the most common curves are used");
            if (trackDiffers)
                report.add (Severity::approximated, "ampVelTrack", "ampVelTrack", "groups",
                            "Agate's velocity curve is the instrument's; the most common ampVelTrack is used");
        }
    };

    void stamp (DocumentRead& r, const juce::File& source, const engine::Fingerprint& fingerprint, const juce::String& format)
    {
        if (r.result.failed())
            return;
        engine::ImportedFrom from;
        from.format = format;
        from.path = source.getFullPathName();
        from.fingerprint = fingerprint;
        from.date = juce::Time::getCurrentTime().toISO8601 (true);
        r.instrument.meta.importedFrom = from;
    }

    const zip::Entry* libraryInfo (const zip::Directory& d)
    {
        const zip::Entry* best = nullptr;
        for (const auto& e : d.entries)
            if (e.name.fromLastOccurrenceOf ("/", false, false).equalsIgnoreCase ("DSLibraryInfo.xml"))
                if (best == nullptr || e.name.length() < best->name.length())
                    best = &e;
        return best;
    }
} // namespace

DocumentRead importPresetText (const juce::String& xml, const juce::File& dspreset)
{
    DocumentRead result;
    Importer importer (result, dspreset.getFullPathName());
    Importer::Samples where;
    where.presetFolder = dspreset.getParentDirectory();
    importer.run (xml, where, dspreset.getFileNameWithoutExtension());
    return result;
}

DocumentRead importPreset (const juce::File& dspreset)
{
    DocumentRead result;
    Importer importer (result, dspreset.getFullPathName());

    if (! dspreset.existsAsFile())
    {
        importer.refuse ("could not open " + dspreset.getFullPathName());
        return result;
    }
    if (dspreset.getSize() > maxPresetBytes)
    {
        importer.refuse ("larger than 16 MiB; treated as damaged");
        return result;
    }

    juce::MemoryBlock bytes;
    bool valid = false;
    const auto text = dspreset.loadFileAsData (bytes) ? textOf (bytes, valid) : juce::String();
    if (! valid)
    {
        importer.refuse ("not UTF-8 text");
        return result;
    }

    result = importPresetText (text, dspreset);
    stamp (result, dspreset, fingerprintOf (dspreset).value_or (engine::Fingerprint {}), "dspreset");
    return result;
}

Library readLibrary (juce::InputStream& stream, const juce::File& dslibrary)
{
    Library library;
    const auto directory = zip::readDirectory (stream);
    if (directory.result.failed())
    {
        library.result = juce::Result::fail ("not a .dslibrary: " + directory.result.getErrorMessage());
        return library;
    }

    library.name = dslibrary.getFileNameWithoutExtension();
    if (const auto* info = libraryInfo (directory))
    {
        juce::MemoryBlock bytes;
        bool valid = false;
        if (zip::readEntry (stream, *info, bytes, 1024 * 1024).wasOk())
        {
            const auto text = textOf (bytes, valid);
            if (valid && nestingDepth (text) >= 0 && nestingDepth (text) <= maxXmlDepth)
                if (const auto xml = juce::XmlDocument::parse (text); xml != nullptr && xml->getStringAttribute ("name").isNotEmpty())
                    library.name = xml->getStringAttribute ("name");
        }
    }

    for (const auto& e : directory.entries)
        if (! e.isDirectory() && e.name.endsWithIgnoreCase (".dspreset") && ! e.name.contains ("__MACOSX/"))
            library.presets.push_back ({ e.name, e.name.fromLastOccurrenceOf ("/", false, false).upToLastOccurrenceOf (".", false, false) });

    std::sort (library.presets.begin(), library.presets.end(), [] (const auto& a, const auto& b) { return a.entry.compareNatural (b.entry) < 0; });
    return library;
}

Library readLibrary (const juce::File& dslibrary)
{
    auto stream = dslibrary.createInputStream();
    if (stream == nullptr)
    {
        Library library;
        library.result = juce::Result::fail ("could not open " + dslibrary.getFullPathName());
        return library;
    }
    return readLibrary (*stream, dslibrary);
}

DocumentRead importLibraryPreset (juce::InputStream& stream, const juce::File& dslibrary, const juce::String& entryName)
{
    DocumentRead result;
    Importer importer (result, dslibrary.getFullPathName() + "/" + entryName);

    const auto directory = zip::readDirectory (stream);
    if (directory.result.failed())
    {
        importer.refuse ("not a .dslibrary: " + directory.result.getErrorMessage());
        return result;
    }

    const auto* entry = directory.find (entryName);
    if (entry == nullptr)
    {
        importer.refuse ("no preset " + entryName + " in the library");
        return result;
    }

    juce::MemoryBlock bytes;
    if (const auto r = zip::readEntry (stream, *entry, bytes, maxPresetBytes); r.failed())
    {
        importer.refuse (entryName + ": " + r.getErrorMessage());
        return result;
    }

    bool valid = false;
    const auto text = textOf (bytes, valid);
    if (! valid)
    {
        importer.refuse (entryName + " is not UTF-8 text");
        return result;
    }

    const auto fingerprint = fingerprintOf (stream);
    if (! fingerprint.has_value())
    {
        importer.refuse ("could not read the library");
        return result;
    }

    Importer::Samples where;
    where.directory = &directory;
    where.archive = dslibrary;
    where.archiveFolder = entryName.containsChar ('/') ? entryName.upToLastOccurrenceOf ("/", false, false) : juce::String();
    where.archiveFingerprint = *fingerprint;
    importer.run (text, where, entryName.fromLastOccurrenceOf ("/", false, false).upToLastOccurrenceOf (".", false, false));
    result.report.format = "dslibrary";
    stamp (result, dslibrary, *fingerprint, "dslibrary");
    return result;
}

DocumentRead importLibraryPreset (const juce::File& dslibrary, const juce::String& entry)
{
    auto stream = dslibrary.createInputStream();
    if (stream == nullptr)
    {
        DocumentRead result;
        result.result = juce::Result::fail ("could not open " + dslibrary.getFullPathName());
        return result;
    }
    return importLibraryPreset (*stream, dslibrary, entry);
}

} // namespace agate::formats::decentsampler
