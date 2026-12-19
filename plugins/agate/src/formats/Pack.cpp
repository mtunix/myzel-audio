#include "formats/Pack.h"

#include "dsp/engine/InstrumentModel.h"
#include "formats/Fingerprint.h"
#include "formats/Json.h"
#include "formats/PackReport.h"
#include "formats/PackZip.h"

#include <map>
#include <memory>
#include <set>

namespace agate::formats::pack
{

using Severity = ReportItem::Severity;

namespace
{
    Contents refuse (Contents c, const juce::String& why)
    {
        c.result = juce::Result::fail (why);
        c.instruments.clear();
        return c;
    }

    /** The manifest's `format`, `version` and `instruments`; other members are kept out of the way (a newer pack may add some). */
    Contents parseManifest (const juce::MemoryBlock& bytes, const zip::Directory& directory)
    {
        Contents c;
        c.report.format = "agatepack";
        ReportBuilder report (c.report.items);

        json::Reader in (static_cast<const char*> (bytes.getData()), bytes.getSize());
        if (! in.enterObject())
            return refuse (std::move (c), "manifest.json is not a JSON object");

        juce::String key, format;
        bool hasVersion = false;
        while (in.nextMember (key))
        {
            if (key == "format" && in.peek() == json::Type::string)
                in.readString (format);
            else if (key == "version" && in.peek() == json::Type::number)
            {
                std::string_view token;
                std::int64_t v = 0;
                in.readNumber (token);
                json::parseInt (token, v);
                c.version = (int) std::clamp<std::int64_t> (v, 0, 1 << 20);
                hasVersion = true;
            }
            else if (key == "instruments" && in.peek() == json::Type::array)
            {
                in.enterArray();
                while (in.nextItem())
                {
                    juce::String name;
                    if (in.peek() == json::Type::string && in.readString (name))
                        c.instruments.add (name);
                    else
                        in.skip();
                }
            }
            else
            {
                if (key != "generator")
                    report.add (Severity::info, "unknownKey", key, "manifest.json", "not known to this version of Agate; ignored");
                in.skip();
            }
        }

        if (in.failed() || ! in.atEnd())
            return refuse (std::move (c), "manifest.json is not valid JSON: " + in.error());
        if (format != "agatepack")
            return refuse (std::move (c), "not an Agate pack: the manifest's format is not \"agatepack\"");
        if (! hasVersion)
            c.version = 1;
        if (c.version > manifestVersion)
            report.add (Severity::info, "newerVersion", "version", "manifest.json", "made with a newer Agate; the documents it lists are read");

        for (int i = c.instruments.size(); --i >= 0;)
        {
            const auto* e = directory.find (c.instruments[i]);
            if (e == nullptr || e->isDirectory())
            {
                report.add (Severity::error, "missingDocument", "instruments", c.instruments[i], "listed in the manifest, not in the pack");
                c.instruments.remove (i);
            }
        }

        if (c.instruments.isEmpty())
            return refuse (std::move (c), "the pack holds no instrument");
        return c;
    }

    juce::String uniqueName (const juce::String& folder, const juce::String& wanted, std::set<juce::String>& taken)
    {
        auto name = zip::safeComponent (wanted, "sample");
        const auto stem = name.containsChar ('.') ? name.upToLastOccurrenceOf (".", false, false) : name;
        const auto extension = name.containsChar ('.') ? "." + name.fromLastOccurrenceOf (".", false, false) : juce::String();
        for (int n = 2; taken.count ((folder + name).toLowerCase()) > 0; ++n)
            name = stem + " (" + juce::String (n) + ")" + extension;
        taken.insert ((folder + name).toLowerCase());
        return folder + name;
    }

    juce::String safeFileName (const juce::String& name) { return zip::safeComponent (name, "Untitled"); }
} // namespace

Contents readContents (juce::InputStream& in)
{
    const auto directory = zip::readDirectory (in);
    if (directory.result.failed())
        return refuse ({}, "not an Agate pack: " + directory.result.getErrorMessage());

    const auto* manifest = directory.find (manifestEntry);
    if (manifest == nullptr)
        return refuse ({}, "not an Agate pack: no manifest.json");

    juce::MemoryBlock bytes;
    if (const auto r = zip::readEntry (in, *manifest, bytes, 1 << 20); r.failed())
        return refuse ({}, "manifest.json: " + r.getErrorMessage());

    return parseManifest (bytes, directory);
}

Contents readContents (const juce::File& pack)
{
    auto in = pack.createInputStream();
    if (in == nullptr)
        return refuse ({}, "could not open " + pack.getFullPathName());
    auto c = readContents (*in);
    c.report.file = pack.getFullPathName();
    return c;
}

DocumentRead readInstrument (juce::InputStream& in, const juce::File& pack, const juce::String& documentEntry)
{
    DocumentRead read;
    read.report.format = "agatepack";
    read.report.file = pack.getFullPathName() + "/" + documentEntry;

    const auto directory = zip::readDirectory (in);
    if (directory.result.failed())
    {
        read.result = juce::Result::fail ("not an Agate pack: " + directory.result.getErrorMessage());
        return read;
    }

    const auto* entry = directory.find (documentEntry);
    if (entry == nullptr)
    {
        read.result = juce::Result::fail ("the pack has no " + documentEntry.quoted());
        return read;
    }

    juce::MemoryBlock bytes;
    if (const auto r = zip::readEntry (in, *entry, bytes, (std::int64_t) maxDocumentBytes); r.failed())
    {
        read.result = juce::Result::fail (documentEntry + ": " + r.getErrorMessage());
        return read;
    }

    read = readDocument (bytes.getData(), bytes.getSize());
    read.report.file = pack.getFullPathName() + "/" + documentEntry;
    if (read.result.failed())
        return read;

    const auto fingerprint = fingerprintOf (in);
    if (! fingerprint.has_value())
    {
        read.result = juce::Result::fail ("could not read " + pack.getFullPathName());
        return read;
    }

    ReportBuilder report (read.report.items);
    const auto base = documentEntry.containsChar ('/') ? documentEntry.upToLastOccurrenceOf ("/", true, false) : juce::String();

    for (auto& s : read.instrument.samples)
    {
        if (s.container.type == engine::SampleContainer::Type::zip)
            continue;           // already a reference into another archive

        const auto name = base + s.path;
        const auto* member = zip::isSafeName (name) ? directory.find (name) : nullptr;
        if (member == nullptr || member->isDirectory())
        {
            report.add (Severity::error, "missingSample", "samples.path", s.path, "not in the pack; looked for where the document says");
            continue;
        }

        if (s.container.type == engine::SampleContainer::Type::sf2)
        {
            const auto extracted = zip::extractedFolder().getChildFile (toHex (fingerprint->xxh64)).getChildFile (name);
            if (! extracted.existsAsFile() || extracted.getSize() != member->size)
                if (const auto r = zip::extractEntry (in, *member, extracted); r.failed())
                {
                    report.add (Severity::error, "missingSample", "samples.path", s.path, r.getErrorMessage());
                    continue;
                }

            s.path = extracted.getFullPathName();
            s.absolutePath = extracted.getFullPathName();
            s.fingerprint = fingerprintOf (extracted).value_or (s.fingerprint);
            continue;
        }

        s.container = {};
        s.container.type = engine::SampleContainer::Type::zip;
        s.container.entry = name;
        s.path = pack.getFileName();
        s.absolutePath = pack.getFullPathName();
        s.fingerprint = *fingerprint;
    }

    return read;
}

DocumentRead readInstrument (const juce::File& pack, const juce::String& documentEntry)
{
    auto in = pack.createInputStream();
    if (in == nullptr)
    {
        DocumentRead read;
        read.result = juce::Result::fail ("could not open " + pack.getFullPathName());
        return read;
    }
    return readInstrument (*in, pack, documentEntry);
}

//==============================================================================
Written write (const std::vector<Member>& members, const juce::File& destination, const juce::Array<juce::File>& licences)
{
    Written written;
    ReportBuilder report (written.items);

    struct Packed
    {
        juce::String entry;
        engine::Fingerprint fingerprint;
        bool keepContainer = false;         // a SoundFont stays one, packed whole
    };

    std::map<juce::String, Packed> packed;          // by source: file path, or archive path and entry
    std::vector<std::unique_ptr<juce::MemoryBlock>> held;
    std::vector<zip::Source> samples;
    std::set<juce::String> taken { juce::String (manifestEntry).toLowerCase() };
    std::vector<std::string> documents;
    juce::StringArray documentNames;

    for (const auto& member : members)
    {
        auto instrument = member.instrument;
        engine::clearRunTimeFields (instrument);
        stampGenerator (instrument);

        for (auto& s : instrument.samples)
        {
            const auto found = exportLocationOf (s, member.locations);
            if (found.status == SampleStatus::changed)
            {
                report.add (Severity::error, "changedSample", "sample", s.name,
                            "the file at its path is another recording: left out of the pack, its reference kept");
                continue;
            }
            if (found.status != SampleStatus::found)
            {
                report.add (Severity::error, "missingSample", "sample", s.name,
                            "not found: left out of the pack, its reference kept (zones load silent and marked)");
                continue;
            }

            const auto* location = &found;
            const auto file = found.file;

            const auto isZip = s.container.type == engine::SampleContainer::Type::zip;
            const auto key = file.getFullPathName() + (isZip ? "|" + s.container.entry : juce::String());

            if (packed.find (key) == packed.end())
            {
                Packed p;
                if (isZip)
                {
                    auto stream = zip::openArchiveEntry (file, s.container.entry);
                    auto bytes = std::make_unique<juce::MemoryBlock>();
                    if (stream == nullptr || ! zip::readWhole (*stream, *bytes, zip::maxArchiveBytes))
                    {
                        report.add (Severity::error, "missingSample", "sample", s.name, "could not be read from its archive: left out");
                        continue;
                    }

                    juce::MemoryInputStream bytesIn (*bytes, false);
                    p.fingerprint = fingerprintOf (bytesIn).value_or (engine::Fingerprint {});
                    p.entry = uniqueName (samplesFolder, s.container.entry.fromLastOccurrenceOf ("/", false, false), taken);
                    samples.push_back (zip::Source::ofData (p.entry, bytes->getData(), (std::int64_t) bytes->getSize()));
                    held.push_back (std::move (bytes));
                }
                else
                {
                    const auto fingerprint = location->fingerprint.known() ? std::optional<engine::Fingerprint> (location->fingerprint) : fingerprintOf (file);
                    if (! fingerprint.has_value() || ! fingerprint->known())
                    {
                        report.add (Severity::error, "missingSample", "sample", s.name, "could not be read: left out");
                        continue;
                    }
                    p.fingerprint = *fingerprint;
                    p.keepContainer = s.container.type == engine::SampleContainer::Type::sf2;
                    p.entry = uniqueName (samplesFolder, file.getFileName(), taken);
                    samples.push_back (zip::Source::ofFile (p.entry, file));
                }

                if (p.entry.fromLastOccurrenceOf ("/", false, false) != (isZip ? s.container.entry.fromLastOccurrenceOf ("/", false, false) : file.getFileName()))
                    report.add (Severity::info, "renamed", "sample", s.name, "another file of the pack has its name: stored as " + p.entry.quoted());

                packed.emplace (key, p);
            }

            const auto& p = packed.at (key);
            s.path = p.entry;
            s.absolutePath = {};
            s.fingerprint = p.fingerprint;
            if (! p.keepContainer)
                s.container = {};
        }

        documents.push_back (writeDocumentUtf8 (instrument));
        documentNames.add (uniqueName ({}, safeFileName (instrument.meta.name) + ".agate", taken));
    }

    auto manifest = json::Node::object();
    manifest.add ("format", json::Node::string ("agatepack"));
    manifest.add ("version", json::Node::integer (manifestVersion));
    auto list = json::Node::array();
    for (const auto& n : documentNames)
        list.push (json::Node::string (n));
    manifest.add ("instruments", std::move (list));
    auto generator = json::Node::object();
    generator.add ("name", json::Node::string ("Agate"));
    generator.add ("version", json::Node::string (AGATE_VERSION_STRING));
    manifest.add ("generator", std::move (generator));
    const auto manifestText = json::print (manifest);

    std::vector<zip::Source> entries;
    entries.push_back (zip::Source::ofData (manifestEntry, manifestText.data(), (std::int64_t) manifestText.size()));
    for (size_t i = 0; i < documents.size(); ++i)
        entries.push_back (zip::Source::ofData (documentNames[(int) i], documents[i].data(), (std::int64_t) documents[i].size()));
    entries.insert (entries.end(), samples.begin(), samples.end());
    for (const auto& l : licences)
        entries.push_back (zip::Source::ofFile (uniqueName (licencesFolder, l.getFileName(), taken), l));

    written.result = zip::writeFile (destination, entries);
    return written;
}

juce::Result unpack (const juce::File& pack, const juce::File& folder)
{
    auto in = pack.createInputStream();
    if (in == nullptr)
        return juce::Result::fail ("could not open " + pack.getFullPathName());

    const auto directory = zip::readDirectory (*in);
    if (directory.result.failed())
        return directory.result;

    for (const auto& e : directory.entries)
    {
        // Names were checked when the directory was read: none leaves the folder.
        const auto target = folder.getChildFile (e.name);
        if (e.isDirectory())
        {
            if (! target.createDirectory())
                return juce::Result::fail ("could not create " + target.getFullPathName());
            continue;
        }

        if (const auto r = zip::extractEntry (*in, e, target); r.failed())
            return r;
    }

    return juce::Result::ok();
}

} // namespace agate::formats::pack
