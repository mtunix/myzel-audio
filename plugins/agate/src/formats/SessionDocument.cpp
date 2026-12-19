#include "formats/SessionDocument.h"

#include "formats/Fingerprint.h"
#include "formats/Json.h"
#include "formats/PackReport.h"
#include "formats/PackZip.h"

#include <set>

namespace agate::formats::session
{

Stored store (const engine::Instrument& instrument, const juce::File& documentFile)
{
    return { writeDocument (instrument), documentFile == juce::File() ? juce::String() : documentFile.getFullPathName() };
}

Restored restore (const juce::String& document, const juce::String& documentPath)
{
    Restored restored;

    if (document.isEmpty())
        return restored;

    restored.empty = false;
    restored.read = readDocument (document);

    if (juce::File::isAbsolutePath (documentPath))
        restored.documentFile = juce::File (documentPath);

    restored.read.report.file = documentPath;
    return restored;
}

} // namespace agate::formats::session


namespace agate::formats::session
{

using Severity = ReportItem::Severity;

namespace
{
    juce::String entryNameOf (const EmbeddedSample& s)
    {
        // A sample playing from the embedded cache carries its fingerprint in its name already.
        const auto prefix = toHex (s.fingerprint.xxh64) + "-";
        auto name = s.file.getFileName();
        if (name.startsWithIgnoreCase (prefix) && s.file.isAChildOf (embeddedFolder()))
            name = name.substring (prefix.length());
        for (auto c : { '/', '\\', ':' })
            name = name.replaceCharacter (c, '_');
        if (name.isEmpty() || name == "." || name == "..")
            name = "sample";
        return "samples/" + prefix + name;
    }

    StateRead refuse (const juce::String& why)
    {
        StateRead r;
        r.result = juce::Result::fail ("the session state is damaged: " + why);
        return r;
    }
} // namespace

juce::File embeddedFolder() { return zip::cacheRoot().getChildFile ("embedded"); }

bool isEmbeddedState (const void* data, std::size_t size) noexcept
{
    const auto* b = static_cast<const unsigned char*> (data);
    return size >= 4 && b[0] == 'P' && b[1] == 'K' && b[2] == 3 && b[3] == 4;
}

bool wantsEmbedding (const juce::String& document)
{
    // A scan for the key set to true in any spacing keeps the parse off every save that does not embed; the parse settles it.
    static const juce::String key ("\"embedSamplesInSession\"");
    bool candidate = false;
    for (int at = document.indexOf (key); at >= 0 && ! candidate; at = document.indexOf (at + 1, key))
    {
        auto p = document.getCharPointer() + (at + key.length());
        p.incrementToEndOfWhitespace();
        if (*p != ':')
            continue;
        ++p;
        p.incrementToEndOfWhitespace();
        candidate = juce::CharacterFunctions::compareUpTo (p, juce::CharPointer_ASCII ("true"), 4) == 0;
    }

    if (! candidate)
        return false;
    const auto read = readDocument (document);
    return read.result.wasOk() && read.instrument.embedSamplesInSession;
}

std::vector<EmbeddedSample> embeddedSamplesOf (const std::vector<SampleLocation>& locations, std::vector<ReportItem>* items)
{
    std::vector<EmbeddedSample> samples;
    for (const auto& l : locations)
    {
        if (l.status == SampleStatus::found && l.fingerprint.known())
            samples.push_back ({ l.sampleId, l.file, l.fingerprint });
        else if (items != nullptr)
            ReportBuilder (*items).add (ReportItem::Severity::error, "notEmbedded", "sample", l.sampleId,
                                        l.status == SampleStatus::changed ? "the file at its path is another recording; not embedded"
                                                                          : "not found; not embedded");
    }
    return samples;
}

juce::Result Embedder::write (const juce::MemoryBlock& stateXml, const std::vector<EmbeddedSample>& samples, juce::MemoryBlock& destination,
                              std::vector<ReportItem>& items)
{
    ReportBuilder report (items);
    const std::lock_guard<std::mutex> l (lock);

    std::map<juce::String, Held> next;
    auto manifest = json::Node::object();
    manifest.add ("format", json::Node::string ("agate-session"));
    manifest.add ("version", json::Node::integer (stateManifestVersion));
    auto list = json::Node::array();

    for (const auto& s : samples)
    {
        const auto entry = entryNameOf (s);
        if (next.find (entry) == next.end())
        {
            const auto size = s.file.getSize();
            const auto modified = s.file.getLastModificationTime();
            auto it = held.find (entry);

            if (it != held.end() && it->second.size == size && it->second.modified == modified)
                next[entry] = it->second;
            else
            {
                auto bytes = std::make_shared<juce::MemoryBlock>();
                auto in = s.file.createInputStream();
                if (in == nullptr || ! zip::readWhole (*in, *bytes, zip::maxArchiveBytes))
                {
                    report.add (Severity::error, "notEmbedded", "sample", s.file.getFullPathName(), "could not be read; not embedded");
                    continue;
                }

                juce::MemoryInputStream check (*bytes, false);
                if (fingerprintOf (check) != std::optional<engine::Fingerprint> (s.fingerprint))
                {
                    report.add (Severity::error, "notEmbedded", "sample", s.file.getFullPathName(),
                                "changed on disk since it was found; not embedded");
                    continue;
                }

                next[entry] = { bytes, zip::crc32 (0, bytes->getData(), bytes->getSize()), size, modified };
            }
        }

        auto item = json::Node::object();
        item.add ("entry", json::Node::string (entry));
        item.add ("id", json::Node::string (s.id));
        item.add ("xxh64", json::Node::string (toHex (s.fingerprint.xxh64)));
        list.push (std::move (item));
    }

    manifest.add ("samples", std::move (list));
    const auto manifestText = json::print (manifest);

    std::vector<zip::Source> entries;
    entries.push_back (zip::Source::ofData (stateXmlEntry, stateXml.getData(), (std::int64_t) stateXml.getSize()));
    entries.push_back (zip::Source::ofData (stateManifestEntry, manifestText.data(), (std::int64_t) manifestText.size()));
    for (const auto& [name, h] : next)
        entries.push_back (zip::Source::ofData (name, h.bytes->getData(), (std::int64_t) h.bytes->getSize(), h.crc));

    held = std::move (next);

    const auto total = zip::archiveSizeOf (entries);
    destination.reset();
    juce::MemoryOutputStream out (destination, false);
    if (total.has_value())
        out.preallocate ((size_t) *total);

    const auto r = zip::write (out, entries);
    out.flush();
    if (r.failed())
        destination.reset();
    return r;
}

std::int64_t Embedder::heldBytes() const
{
    const std::lock_guard<std::mutex> l (lock);
    std::int64_t total = 0;
    for (const auto& [name, h] : held)
        total += (std::int64_t) h.bytes->getSize();
    return total;
}

void Embedder::clear()
{
    const std::lock_guard<std::mutex> l (lock);
    held.clear();
}

StateRead readEmbedded (const void* data, std::size_t size)
{
    juce::MemoryInputStream in (data, size, false);
    const auto directory = zip::readDirectory (in);
    if (directory.result.failed())
        return refuse (directory.result.getErrorMessage());

    const auto* xml = directory.find (stateXmlEntry);
    const auto* manifest = directory.find (stateManifestEntry);
    if (xml == nullptr || manifest == nullptr)
        return refuse ("session.xml or manifest.json is missing");

    StateRead read;
    if (const auto r = zip::readEntry (in, *xml, read.stateXml, (std::int64_t) size); r.failed())
        return refuse (r.getErrorMessage());

    juce::MemoryBlock manifestBytes;
    if (const auto r = zip::readEntry (in, *manifest, manifestBytes, 64 * 1024 * 1024); r.failed())
        return refuse (r.getErrorMessage());

    struct Listed
    {
        juce::String entry, id, xxh64;
    };

    std::vector<Listed> listed;
    juce::String format;
    std::int64_t version = 0;
    {
        json::Reader j (static_cast<const char*> (manifestBytes.getData()), manifestBytes.getSize());
        juce::String key;
        if (! j.enterObject())
            return refuse ("manifest.json is not a JSON object");

        while (j.nextMember (key))
        {
            if (key == "format" && j.peek() == json::Type::string)
                j.readString (format);
            else if (key == "version" && j.peek() == json::Type::number)
            {
                std::string_view token;
                j.readNumber (token);
                json::parseInt (token, version);
            }
            else if (key == "samples" && j.peek() == json::Type::array)
            {
                j.enterArray();
                while (j.nextItem())
                {
                    if (j.peek() != json::Type::object)
                    {
                        j.skip();
                        continue;
                    }

                    Listed item;
                    juce::String k;
                    j.enterObject();
                    while (j.nextMember (k))
                    {
                        if (k == "entry" && j.peek() == json::Type::string)
                            j.readString (item.entry);
                        else if (k == "id" && j.peek() == json::Type::string)
                            j.readString (item.id);
                        else if (k == "xxh64" && j.peek() == json::Type::string)
                            j.readString (item.xxh64);
                        else
                            j.skip();
                    }
                    listed.push_back (item);
                }
            }
            else
                j.skip();
        }

        if (j.failed() || ! j.atEnd())
            return refuse ("manifest.json is not valid JSON");
    }

    if (format != "agate-session")
        return refuse ("manifest.json is not an Agate session's");

    ReportBuilder report (read.items);
    if (version > stateManifestVersion)
        report.add (Severity::info, "newerVersion", "manifest.json", "version", "made with a newer Agate; the samples it lists are restored");

    std::set<juce::String> done;
    for (const auto& item : listed)
    {
        if (! done.insert (item.entry).second)
            continue;

        const auto* entry = directory.find (item.entry);
        const auto hash = fromHex (item.xxh64);
        const auto name = item.entry.fromFirstOccurrenceOf ("samples/", false, false);
        if (entry == nullptr || ! hash.has_value() || ! item.entry.startsWith ("samples/") || name.containsChar ('/') || name.isEmpty())
        {
            report.add (Severity::error, "notRestored", "sample", item.entry, "listed in the manifest, not in the session state");
            continue;
        }

        const auto target = embeddedFolder().getChildFile (name);
        if (target.existsAsFile() && target.getSize() == entry->size)
            if (const auto f = fingerprintOf (target); f.has_value() && f->xxh64 == *hash)
            {
                ++read.samplesRestored;
                continue;
            }

        if (const auto r = zip::extractEntry (in, *entry, target); r.failed())
        {
            report.add (Severity::error, "notRestored", "sample", item.entry, r.getErrorMessage());
            continue;
        }

        if (const auto f = fingerprintOf (target); ! f.has_value() || f->xxh64 != *hash)
        {
            target.deleteFile();
            report.add (Severity::error, "notRestored", "sample", item.entry, "its content does not match its fingerprint");
            continue;
        }

        ++read.samplesRestored;
    }

    return read;
}

} // namespace agate::formats::session
