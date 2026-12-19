#include "formats/Relink.h"

#include "formats/Fingerprint.h"
#include "formats/Json.h"
#include "formats/PackReport.h"
#include "formats/PackZip.h"
#include "formats/SessionDocument.h"

#include <map>
#include <mutex>
#include <set>

namespace agate::formats::relink
{

using Severity = ReportItem::Severity;

namespace
{
    struct UserMemory
    {
        std::mutex lock;
        juce::File file;                    // empty: the default
        std::optional<Memory> loaded;       // for `loadedFrom`
        juce::File loadedFrom;
    };

    UserMemory& userMemory()
    {
        static UserMemory m;
        return m;
    }

    juce::File defaultMemoryFile()
    {
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
            .getChildFile ("Myzel Audio").getChildFile ("Agate").getChildFile ("Relink.json");
    }

    juce::StringArray componentsOf (const juce::String& path)
    {
        return juce::StringArray::fromTokens (path.replaceCharacter ('\\', '/'), "/", {});
    }

    bool sameComponent (const juce::String& a, const juce::String& b)
    {
       #if JUCE_WINDOWS || JUCE_MAC
        return a.equalsIgnoreCase (b);
       #else
        return a == b;
       #endif
    }

    juce::String withSeparator (const juce::String& folder)
    {
        const auto sep = juce::File::getSeparatorString();
        return folder.endsWith (sep) ? folder : folder + sep;
    }

    /** The name a missing sample is searched by: its file, or the archive or SoundFont that holds it. */
    juce::String searchNameOf (const engine::SampleRef& s)
    {
        const auto path = s.absolutePath.isNotEmpty() ? s.absolutePath : s.path;
        return path.replaceCharacter ('\\', '/').fromLastOccurrenceOf ("/", false, false);
    }

} // namespace

//==============================================================================
void Memory::learn (const PrefixRemap& remap)
{
    remaps.erase (std::remove (remaps.begin(), remaps.end(), remap), remaps.end());
    remaps.insert (remaps.begin(), remap);
    if ((int) remaps.size() > maxRemaps)
        remaps.resize ((size_t) maxRemaps);
}

void Memory::addFolder (const juce::File& folder)
{
   #if JUCE_WINDOWS || JUCE_MAC
    folders.removeString (folder.getFullPathName(), true);
   #else
    folders.removeString (folder.getFullPathName());
   #endif
    folders.insert (0, folder.getFullPathName());
    while (folders.size() > maxFolders)
        folders.remove (folders.size() - 1);
}

std::string Memory::toJson() const
{
    auto root = json::Node::object();
    root.add ("format", json::Node::string ("agate-relink"));
    root.add ("version", json::Node::integer (1));
    auto r = json::Node::array();
    for (const auto& m : remaps)
    {
        auto pair = json::Node::object();
        pair.add ("from", json::Node::string (m.from));
        pair.add ("to", json::Node::string (m.to));
        r.push (std::move (pair));
    }
    root.add ("remaps", std::move (r));
    auto f = json::Node::array();
    for (const auto& folder : folders)
        f.push (json::Node::string (folder));
    root.add ("folders", std::move (f));
    return json::print (root);
}

Memory Memory::fromJson (const std::string& source)
{
    Memory m;
    json::Reader in (source.data(), source.size());
    juce::String key;
    if (! in.enterObject())
        return {};

    while (in.nextMember (key))
    {
        if (key == "remaps" && in.peek() == json::Type::array)
        {
            in.enterArray();
            while (in.nextItem())
            {
                if (in.peek() != json::Type::object)
                {
                    in.skip();
                    continue;
                }
                PrefixRemap remap;
                juce::String k;
                in.enterObject();
                while (in.nextMember (k))
                {
                    if (k == "from" && in.peek() == json::Type::string)
                        in.readString (remap.from);
                    else if (k == "to" && in.peek() == json::Type::string)
                        in.readString (remap.to);
                    else
                        in.skip();
                }
                if (remap.from.isNotEmpty() && remap.to.isNotEmpty() && (int) m.remaps.size() < maxRemaps)
                    m.remaps.push_back (remap);
            }
        }
        else if (key == "folders" && in.peek() == json::Type::array)
        {
            in.enterArray();
            while (in.nextItem())
            {
                juce::String folder;
                if (in.peek() == json::Type::string && in.readString (folder) && juce::File::isAbsolutePath (folder) && m.folders.size() < maxFolders)
                    m.folders.add (folder);
                else if (! in.failed())
                    in.skip();
            }
        }
        else
            in.skip();
    }

    return in.failed() ? Memory {} : m;
}

juce::File memoryFile()
{
    auto& m = userMemory();
    const std::lock_guard<std::mutex> l (m.lock);
    return m.file != juce::File() ? m.file : defaultMemoryFile();
}

void setMemoryFile (const juce::File& file)
{
    auto& m = userMemory();
    const std::lock_guard<std::mutex> l (m.lock);
    m.file = file;
    m.loaded.reset();
}

Memory loadMemory()
{
    const auto file = memoryFile();
    auto& m = userMemory();
    const std::lock_guard<std::mutex> l (m.lock);

    if (m.loaded.has_value() && m.loadedFrom == file)
        return *m.loaded;

    Memory memory;
    if (file.existsAsFile() && file.getSize() < (1 << 20))
        memory = Memory::fromJson (file.loadFileAsString().toStdString());

    m.loaded = memory;
    m.loadedFrom = file;
    return memory;
}

juce::Result saveMemory (const Memory& memory)
{
    const auto file = memoryFile();
    if (! file.getParentDirectory().createDirectory())
        return juce::Result::fail ("could not create " + file.getParentDirectory().getFullPathName());

    const auto json = memory.toJson();
    juce::TemporaryFile temp (file);
    if (! temp.getFile().replaceWithData (json.data(), json.size()) || ! temp.overwriteTargetFileWithTemporary())
        return juce::Result::fail ("could not write " + file.getFullPathName());

    auto& m = userMemory();
    const std::lock_guard<std::mutex> l (m.lock);
    m.loaded = memory;
    m.loadedFrom = file;
    return juce::Result::ok();
}

juce::Result remember (const std::vector<PrefixRemap>& learnt, const juce::Array<juce::File>& searchedFolders)
{
    auto memory = loadMemory();
    for (auto it = learnt.rbegin(); it != learnt.rend(); ++it)
        memory.learn (*it);
    for (const auto& f : searchedFolders)
        memory.addFolder (f);
    return saveMemory (memory);
}

SearchPlaces userPlaces()
{
    const auto memory = loadMemory();
    SearchPlaces places;
    for (const auto& r : memory.remaps)
        places.remaps.emplace_back (r.from, r.to);
    for (const auto& f : memory.folders)
        places.folders.add (juce::File (f));
    places.embedded = session::embeddedFolder();
    return places;
}

//==============================================================================
bool pathStartsWith (const juce::String& path, const juce::String& prefix)
{
   #if JUCE_WINDOWS || JUCE_MAC
    return path.startsWithIgnoreCase (prefix);
   #else
    return path.startsWith (prefix);
   #endif
}

juce::String applyRemap (const juce::String& absolutePath, const PrefixRemap& remap)
{
    if (remap.from.isEmpty() || ! pathStartsWith (absolutePath, remap.from))
        return {};
    return remap.to + absolutePath.substring (remap.from.length());
}

std::optional<PrefixRemap> learnRemap (const juce::String& oldAbsolutePath, const juce::File& found)
{
    if (! juce::File::isAbsolutePath (oldAbsolutePath))
        return std::nullopt;

    const auto oldFolder = juce::File (oldAbsolutePath).getParentDirectory();
    const auto newFolder = found.getParentDirectory();
    if (oldFolder == newFolder)
        return std::nullopt;

    const auto a = componentsOf (oldFolder.getFullPathName());
    const auto b = componentsOf (newFolder.getFullPathName());
    int common = 0;
    while (common < a.size() && common < b.size() && sameComponent (a[a.size() - 1 - common], b[b.size() - 1 - common]))
        ++common;

    // Strip the common trailing folders off each path, keeping the native spelling of what remains.
    auto from = oldFolder, to = newFolder;
    for (int i = 0; i < common; ++i)
    {
        from = from.getParentDirectory();
        to = to.getParentDirectory();
    }

    if (from == to)
        return std::nullopt;

    return PrefixRemap { withSeparator (from.getFullPathName()), withSeparator (to.getFullPathName()) };
}

//==============================================================================
float Progress::fraction() const noexcept
{
    const auto total = toCheck.load (std::memory_order_relaxed);
    if (total <= 0)
        return listed.load (std::memory_order_relaxed) > 0 ? 0.05f : 0.0f;
    return 0.1f + 0.9f * juce::jlimit (0.0f, 1.0f, (float) checked.load (std::memory_order_relaxed) / (float) total);
}

Listing list (const juce::Array<juce::File>& folders, const std::atomic<bool>* cancel, Progress* progress)
{
    Listing listing;
    const auto started = juce::Time::getMillisecondCounterHiRes();
    std::set<juce::String> seen;

    for (const auto& folder : folders)
    {
        if (! folder.isDirectory())
            continue;

        for (const auto& entry : juce::RangedDirectoryIterator (folder, true, "*", juce::File::findFiles | juce::File::ignoreHiddenFiles))
        {
            if (cancel != nullptr && cancel->load (std::memory_order_relaxed))
            {
                listing.cancelled = true;
                listing.seconds = (juce::Time::getMillisecondCounterHiRes() - started) / 1000.0;
                return listing;
            }

            const auto file = entry.getFile();
            if (! seen.insert (file.getFullPathName()).second)
                continue;       // an overlapping folder

            listing.items.push_back ({ file, file.getFileName().toLowerCase(), entry.getFileSize() });
            if (progress != nullptr)
                progress->listed.store ((int) listing.items.size(), std::memory_order_relaxed);
        }
    }

    listing.seconds = (juce::Time::getMillisecondCounterHiRes() - started) / 1000.0;
    return listing;
}

Outcome search (const engine::Instrument& instrument, const std::vector<SampleLocation>& current, const juce::Array<juce::File>& folders,
                const Memory& memory, const std::atomic<bool>* cancel, Progress* progress)
{
    Outcome out;
    out.report.format = "relink";
    ReportBuilder report (out.report.items);
    out.locations = current;

    auto cancelled = [cancel] { return cancel != nullptr && cancel->load (std::memory_order_relaxed); };

    std::vector<size_t> missing;        // indices into the sample table
    for (size_t i = 0; i < instrument.samples.size(); ++i)
    {
        const auto& s = instrument.samples[i];
        auto it = std::find_if (out.locations.begin(), out.locations.end(), [&] (const SampleLocation& l) { return l.sampleId == s.id; });
        if (it == out.locations.end())
        {
            out.locations.push_back ({ s.id, SampleStatus::missing, {}, {} });
            it = out.locations.end() - 1;
        }
        if (it->status != SampleStatus::found)
            missing.push_back (i);
    }

    std::map<juce::String, std::optional<engine::Fingerprint>> hashed;     // each file read once
    auto fingerprintCached = [&] (const juce::File& f)
    {
        const auto key = f.getFullPathName();
        if (const auto it = hashed.find (key); it != hashed.end())
            return it->second;
        return hashed[key] = fingerprintOf (f);
    };

    auto locationOf = [&] (const engine::SampleRef& s) -> SampleLocation&
    {
        return *std::find_if (out.locations.begin(), out.locations.end(), [&] (const SampleLocation& l) { return l.sampleId == s.id; });
    };

    auto accept = [&] (const engine::SampleRef& s, const juce::File& file, const engine::Fingerprint& f)
    {
        locationOf (s) = { s.id, SampleStatus::found, file, f };
        ++out.found;
        if (const auto remap = learnRemap (s.absolutePath, file))
            if (std::find (out.learnt.begin(), out.learnt.end(), *remap) == out.learnt.end())
                out.learnt.push_back (*remap);
    };

    auto matches = [] (const engine::SampleRef& s, const std::optional<engine::Fingerprint>& f)
    {
        return f.has_value() && (! s.fingerprint.known() || *f == s.fingerprint);
    };

    // Remaps first, the learnt ones (newest) before the remembered: one moved folder fixes its siblings without a search.
    auto tryRemaps = [&] (const engine::SampleRef& s)
    {
        std::vector<PrefixRemap> remaps (out.learnt.rbegin(), out.learnt.rend());
        remaps.insert (remaps.end(), memory.remaps.begin(), memory.remaps.end());
        for (const auto& r : remaps)
        {
            const auto path = applyRemap (s.absolutePath, r);
            if (path.isEmpty() || ! juce::File::isAbsolutePath (path))
                continue;
            const juce::File candidate (path);
            if (candidate.existsAsFile() && matches (s, fingerprintCached (candidate)))
            {
                accept (s, candidate, *fingerprintCached (candidate));
                return true;
            }
        }
        return false;
    };

    std::vector<size_t> unresolved;
    for (auto i : missing)
        if (! tryRemaps (instrument.samples[i]))
            unresolved.push_back (i);

    if (! unresolved.empty() && ! folders.isEmpty())
    {
        const auto listing = list (folders, cancel, progress);
        if (progress != nullptr)
            progress->toCheck.store ((int) unresolved.size(), std::memory_order_relaxed);
        out.listingSeconds = listing.seconds;
        out.cancelled = listing.cancelled;

        std::multimap<juce::String, const Listing::Item*> byName;
        std::multimap<std::int64_t, const Listing::Item*> bySize;
        for (const auto& item : listing.items)
        {
            byName.emplace (item.lowerName, &item);
            bySize.emplace (item.size, &item);
        }

        for (auto i : unresolved)
        {
            if (cancelled())
            {
                out.cancelled = true;
                break;
            }

            if (progress != nullptr)
                progress->checked.fetch_add (1, std::memory_order_relaxed);

            const auto& s = instrument.samples[i];
            if (tryRemaps (s))
                continue;

            const auto name = searchNameOf (s).toLowerCase();
            const auto named = byName.equal_range (name);
            bool done = false;

            for (auto it = named.first; it != named.second && ! done; ++it)
                if (! s.fingerprint.known() || it->second->size == s.fingerprint.size)
                    if (const auto f = fingerprintCached (it->second->file); matches (s, f))
                    {
                        accept (s, it->second->file, *f);
                        done = true;
                    }

            if (! done && s.fingerprint.known())
            {
                const auto sized = bySize.equal_range (s.fingerprint.size);
                for (auto it = sized.first; it != sized.second && ! done; ++it)
                    if (const auto f = fingerprintCached (it->second->file); matches (s, f))
                    {
                        accept (s, it->second->file, *f);
                        report.add (Severity::info, "renamed", "sample", s.name,
                                    "found under another name: " + it->second->file.getFullPathName());
                        done = true;
                    }
            }

            if (done)
                continue;

            for (auto it = named.first; it != named.second; ++it)
                if (const auto f = fingerprintCached (it->second->file))
                {
                    out.changed.push_back ({ s.id, it->second->file, *f });
                    report.add (Severity::approximated, "changedFile", "sample", s.name,
                                "a file of the same name differs (re-recorded, trimmed or re-encoded): offered, not used");
                }
        }
    }

    for (const auto& l : out.locations)
        if (l.status != SampleStatus::found)
        {
            ++out.stillMissing;
            const auto* s = instrument.findSample (l.sampleId);
            report.add (Severity::error, "notFound", "sample", s != nullptr ? s->name : l.sampleId, "not found; its zones stay silent and marked");
        }

    return out;
}

void acceptChanged (std::vector<SampleLocation>& locations, const Offer& offer)
{
    for (auto& l : locations)
        if (l.sampleId == offer.sampleId)
        {
            l.status = SampleStatus::found;
            l.file = offer.file;
            l.fingerprint = offer.fingerprint;
            return;
        }

    locations.push_back ({ offer.sampleId, SampleStatus::found, offer.file, offer.fingerprint });
}

//==============================================================================
class Job::Runner final : public juce::Thread
{
public:
    Runner() : juce::Thread ("Agate relink") {}
    ~Runner() override { stopThread (-1); }

    void run() override
    {
        auto outcome = relink::search (instrument, current, folders, memory, &stopFlag, progress.get());
        if (stopFlag.load())
            outcome.cancelled = true;
        if (done)
            done (std::move (outcome));
    }

    engine::Instrument instrument;
    std::vector<SampleLocation> current;
    juce::Array<juce::File> folders;
    Memory memory;
    std::function<void (Outcome)> done;
    std::shared_ptr<Progress> progress;
    std::atomic<bool> stopFlag { false };
};

Job::Job() = default;

Job::~Job() { stop(); }

void Job::start (engine::Instrument instrument, std::vector<SampleLocation> current, juce::Array<juce::File> folders, Memory memory,
                 std::function<void (Outcome)> done, std::shared_ptr<Progress> progress)
{
    stop();
    runner = std::make_unique<Runner>();
    runner->instrument = std::move (instrument);
    runner->current = std::move (current);
    runner->folders = std::move (folders);
    runner->memory = std::move (memory);
    runner->done = std::move (done);
    runner->progress = std::move (progress);
    runner->startThread (juce::Thread::Priority::background);
}

void Job::cancel()
{
    if (runner != nullptr)
        runner->stopFlag.store (true);
}

void Job::stop()
{
    if (runner == nullptr)
        return;
    runner->stopFlag.store (true);
    runner->stopThread (-1);
    runner.reset();
}

bool Job::isRunning() const { return runner != nullptr && runner->isThreadRunning(); }

} // namespace agate::formats::relink
