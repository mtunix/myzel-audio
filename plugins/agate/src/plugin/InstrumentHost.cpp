#include "plugin/InstrumentHost.h"

#include "dsp/stream/FrameReader.h"
#include "formats/Import.h"
#include "formats/SfzImport.h"
#include "formats/SessionDocument.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <set>
#include <thread>
#include <unordered_map>

namespace agate
{

namespace
{
    constexpr int serviceIntervalMs = 25;

    /** The header the planner needs (../dsp/stream/NOTES.md, Resident regions); nullopt when the file does not open. */
    std::optional<engine::SampleInfo> readHeader (stream::ReaderSource& readers, const juce::File& file, const engine::SampleContainer& container)
    {
        stream::SampleSource source;
        source.file = file;
        source.container = container;

        const auto reader = readers.open (source);
        if (reader == nullptr || reader->lengthInFrames <= 0 || reader->sampleRate <= 0.0)
            return std::nullopt;

        engine::SampleInfo info;
        info.frames = reader->lengthInFrames;
        info.rate = reader->sampleRate;
        info.channels = reader->numChannels;
        info.bits = reader->bitsPerSample;
        info.format = file.getFileExtension().trimCharactersAtStart (".").toLowerCase();
        return info;
    }

    /** The largest ENV 1 release a group's and a zone's offsets add, for the tail (s, ≥ 0). */
    float longestAmpReleaseOffset (const engine::Instrument& instrument)
    {
        constexpr size_t release = 4;
        auto longest = 0.0f;
        for (const auto& g : instrument.groups)
            for (const auto& z : g.zones)
                longest = std::max (longest, g.offsets.envTime[0][release] + z.offsets.envTime[0][release]);
        return longest;
    }

    bool sameKeySwitchKeys (const std::optional<engine::KeySwitchRange>& a, const std::optional<engine::KeySwitchRange>& b)
    {
        return a.has_value() == b.has_value() && (! a.has_value() || a->sameKeys (*b));
    }

    /** Records `key` as latched, unless it is already the one in force after loading. */
    void setLatch (engine::KeySwitchRange& ks, int key)
    {
        if (key != ks.loadedKey())
            ks.latched = key == ks.defaultKey ? std::nullopt : std::optional<int> (key);
    }
} // namespace

//==============================================================================
class InstrumentHost::Worker final : public juce::Thread
{
public:
    explicit Worker (InstrumentHost& h) : juce::Thread ("Agate instrument"), host (h) {}

    ~Worker() override
    {
        signalThreadShouldExit();
        wake.signal();
        stopThread (10000);
    }

    void notify() { wake.signal(); }

    void run() override
    {
        while (! threadShouldExit())
        {
            std::optional<Job> job;
            {
                const std::lock_guard<std::mutex> guard (host.jobLock);
                if (host.pendingJob.has_value())
                {
                    job = std::move (host.pendingJob);
                    host.pendingJob.reset();
                    host.busy = true;
                }
            }

            if (! job.has_value())
            {
                wake.wait (-1);
                continue;
            }

            auto prepared = host.prepare (std::move (*job));

            const std::lock_guard<std::mutex> guard (host.jobLock);
            host.finished.push_back (std::move (prepared));
            host.busy = false;
        }
    }

private:
    InstrumentHost& host;
    juce::WaitableEvent wake;
};

//==============================================================================
InstrumentHost::InstrumentHost (engine::Engine& e, std::mutex& lock, Listener& l)
    : engine (e), engineLock (lock), listener (l), store (stream::sharedStore())
{
    worker = std::make_unique<Worker> (*this);
    worker->startThread (juce::Thread::Priority::low);
    startTimer (serviceIntervalMs);
}

InstrumentHost::~InstrumentHost()
{
    stopTimer();
    worker.reset();
}

//==============================================================================
void InstrumentHost::post (Job job)
{
    {
        const std::lock_guard<std::mutex> guard (jobLock);
        pendingJob = std::move (job);
    }
    worker->notify();
}

std::uint64_t InstrumentHost::loadSessionDocument (const juce::String& document, const juce::String& documentPath)
{
    Job job;
    job.revision = job.dataRevision = ++postedRevision;
    job.source = Source::session;
    job.document = document;
    job.documentPath = documentPath;
    const auto revision = job.revision;
    postedLoad.store (revision);
    post (std::move (job));
    return revision;
}

void InstrumentHost::loadFile (const juce::File& file, const juce::String& item)
{
    Job job;
    job.revision = job.dataRevision = ++postedRevision;
    job.source = Source::file;
    job.file = file;
    job.item = item;
    postedLoad.store (job.revision);
    post (std::move (job));
}

std::uint64_t InstrumentHost::setInstrument (engine::Instrument instrument, const juce::File& documentFile)
{
    return postEdit (std::move (instrument), documentFile, 0);
}

engine::Instrument InstrumentHost::asEdit (engine::Instrument edit) const
{
    const std::lock_guard<std::mutex> guard (hostLock);
    if (auto& ks = edit.voice.keySwitch)
    {
        if (sameKeySwitchKeys (ks, current.voice.keySwitch))
            setLatch (*ks, playedKeySwitch());
        else
            ks->latched.reset();
    }
    return edit;
}

std::uint64_t InstrumentHost::postEdit (engine::Instrument instrument, const juce::File& documentFile, std::uint64_t dataRevision)
{
    Job job;
    job.revision = ++postedRevision;
    job.dataRevision = dataRevision != 0 ? dataRevision : job.revision;
    job.source = Source::edit;
    job.documentFile = documentFile;
    const auto result = job.dataRevision;
    {
        const std::lock_guard<std::mutex> guard (editLock);
        newestEditRevision = job.revision;
        newestEdit = instrument;
        newestEditDocument = documentFile;
    }

    // An edit whose samples are all known is applied at once; a new sample is found on the worker.
    if (cached (instrument, documentFile).has_value())
    {
        job.instrument = std::move (instrument);
        auto prepared = prepare (std::move (job));
        {
            const std::lock_guard<std::mutex> guard (hostLock);
            apply (std::move (prepared));
        }
        deliverNotices();
        return result;
    }

    job.instrument = std::move (instrument);
    post (std::move (job));
    return result;
}

void InstrumentHost::setStreamSettings (const stream::StreamSettings& settings)
{
    std::optional<engine::Instrument> again;
    juce::File file;
    std::uint64_t dataRevision = 0;
    {
        const std::lock_guard<std::mutex> guard (hostLock);
        streamSettings = settings;
        if (appliedRevision > 0)
        {
            again = current;
            file = currentDocumentFile;
            dataRevision = currentDataRevision;
        }
    }

    // The same data, rebuilt: the session's document still describes it.
    if (again.has_value())
        postEdit (std::move (*again), file, dataRevision);
}

engine::Instrument InstrumentHost::instrument() const
{
    const std::lock_guard<std::mutex> guard (hostLock);
    return current;
}

juce::File InstrumentHost::documentFile() const
{
    const std::lock_guard<std::mutex> guard (hostLock);
    return currentDocumentFile;
}

std::optional<engine::Instrument> InstrumentHost::pendingEdit() const
{
    std::optional<std::pair<std::uint64_t, engine::Instrument>> posted;
    {
        const std::lock_guard<std::mutex> guard (editLock);
        // A load posted after the edit makes the edit stale; what it brings is known once it applies.
        if (newestEditRevision != 0 && newestEditRevision == postedRevision.load())
            posted.emplace (newestEditRevision, newestEdit);
    }
    const std::lock_guard<std::mutex> guard (hostLock);
    if (posted.has_value() && appliedRevision < posted->first)
        return std::move (posted->second);
    return std::nullopt;
}

engine::Instrument InstrumentHost::latestInstrument() const
{
    if (auto pending = pendingEdit())
        return std::move (*pending);
    return instrument();
}

bool InstrumentHost::isLoading() const
{
    const std::lock_guard<std::mutex> guard (hostLock);
    return postedLoad.load() > appliedRevision;
}

juce::File InstrumentHost::latestDocumentFile() const
{
    std::optional<std::pair<std::uint64_t, juce::File>> posted;
    {
        const std::lock_guard<std::mutex> guard (editLock);
        if (newestEditRevision != 0 && newestEditRevision == postedRevision.load())
            posted.emplace (newestEditRevision, newestEditDocument);
    }
    const std::lock_guard<std::mutex> guard (hostLock);
    if (posted.has_value() && appliedRevision < posted->first)
        return posted->second;
    return currentDocumentFile;
}

formats::LoadReport InstrumentHost::loadReport() const
{
    const std::lock_guard<std::mutex> guard (hostLock);
    return report;
}

std::vector<formats::SampleLocation> InstrumentHost::sampleLocations() const
{
    const std::lock_guard<std::mutex> guard (hostLock);
    return locations;
}

std::uint64_t InstrumentHost::revision() const
{
    const std::lock_guard<std::mutex> guard (hostLock);
    return appliedRevision;
}

InstrumentHost::Played InstrumentHost::instrumentAsPlayed() const
{
    const std::lock_guard<std::mutex> guard (hostLock);
    Played p { current, currentDocumentFile, currentDataRevision, false };
    if (auto& ks = p.instrument.voice.keySwitch)
    {
        const auto key = playedKeySwitch();
        p.latchMoved = key != ks->loadedKey();
        setLatch (*ks, key);
    }
    return p;
}

bool InstrumentHost::latchMoved (std::uint64_t dataRevision) const
{
    const std::lock_guard<std::mutex> guard (hostLock);
    return dataRevision == currentDataRevision && current.voice.keySwitch.has_value()
        && playedKeySwitch() != current.voice.keySwitch->loadedKey();
}

int InstrumentHost::playedKeySwitch() const
{
    if (! current.voice.keySwitch.has_value())
        return -1;

    const auto& ks = *current.voice.keySwitch;
    const auto packed = engine.telemetry().keySwitch.load (std::memory_order_relaxed);
    const auto key = engine::EngineTelemetry::keyOf (packed);

    // Until the engine takes a snapshot of this epoch, the key it will latch then.
    if (engine::EngineTelemetry::epochOf (packed) != keySwitchEpoch || key < ks.lo || key > ks.hi)
        return ks.loadedKey();

    return key;
}

//==============================================================================
juce::String InstrumentHost::keyOf (const engine::SampleRef& s, const juce::File& documentFile)
{
    return s.id + "|" + s.path + "|" + s.absolutePath + "|" + juce::String (s.fingerprint.size) + "|"
         + juce::String::toHexString ((juce::int64) s.fingerprint.xxh64) + "|" + juce::String ((int) s.container.type) + "|"
         + s.container.entry + "|" + juce::String (s.container.index) + "|" + documentFile.getFullPathName();
}

std::optional<std::vector<InstrumentHost::Located>> InstrumentHost::cached (const engine::Instrument& instrument,
                                                                          const juce::File& documentFile) const
{
    std::vector<Located> out;
    const std::lock_guard<std::mutex> guard (cacheLock);
    for (const auto& s : instrument.samples)
    {
        const auto it = sampleCache.find (keyOf (s, documentFile));
        if (it == sampleCache.end())
            return std::nullopt;
        out.push_back (it->second);
    }
    return out;
}

void InstrumentHost::locate (Prepared& p)
{
    // Edits reuse what is known; a session or a file looks again, since files may have moved since.
    std::optional<std::vector<Located>> known;
    if (p.source == Source::edit)
        known = cached (p.instrument, p.documentFile);

    if (! known.has_value())
    {
        const auto readers = stream::makeFileReaderSource();
        const auto found = formats::locateSamples (p.instrument, p.documentFile);
        known.emplace();

        for (size_t i = 0; i < found.size(); ++i)
        {
            // The host is closing: what this job finds is never applied.
            if (juce::Thread::currentThreadShouldExit())
                break;

            Located l;
            l.location = found[i];
            if (l.location.status == formats::SampleStatus::found)
                l.info = readHeader (*readers, l.location.file, p.instrument.samples[i].container);

            // A file that is there but does not decode plays nothing, as a missing one.
            if (l.location.status == formats::SampleStatus::found && ! l.info.has_value())
                l.location.status = formats::SampleStatus::missing;

            known->push_back (l);
        }

        const std::lock_guard<std::mutex> guard (cacheLock);
        for (size_t i = 0; i < known->size(); ++i)
            sampleCache[keyOf (p.instrument.samples[i], p.documentFile)] = (*known)[i];
    }

    p.locations.clear();
    for (size_t i = 0; i < known->size(); ++i)
    {
        p.locations.push_back ((*known)[i].location);

        // The planner reads the header from the reference; the session's text is left as it was.
        if ((*known)[i].info.has_value())
            p.instrument.samples[i].info = (*known)[i].info;
    }

    formats::markMissingZones (p.instrument, p.locations);
}

InstrumentHost::Prepared InstrumentHost::prepare (Job job)
{
    Prepared p;
    p.revision = job.revision;
    p.dataRevision = job.dataRevision;
    p.source = job.source;

    switch (job.source)
    {
        case Source::session:
        {
            auto restored = formats::session::restore (job.document, job.documentPath);
            if (restored.empty)
            {
                p.instrument = {};
                return p;
            }

            p.result = restored.read.result;
            p.report = std::move (restored.read.report);
            p.instrument = std::move (restored.read.instrument);
            p.documentFile = restored.documentFile;
            break;
        }

        case Source::file:
        {
            auto read = formats::importInstrument (job.file, job.item);
            p.result = read.result;
            p.report = std::move (read.report);
            p.instrument = std::move (read.instrument);
            p.documentFile = job.file;
            break;
        }

        case Source::edit:
            p.instrument = std::move (*job.instrument);
            p.documentFile = job.documentFile;
            break;
    }

    if (p.result.wasOk())
        locate (p);

    return p;
}

//==============================================================================
void InstrumentHost::service()
{
    {
        const std::lock_guard<std::mutex> guard (hostLock);
        serviceLocked();
    }

    deliverNotices();
}

void InstrumentHost::settle()
{
    const auto messageThread = juce::MessageManager::existsAndIsCurrentThread();

    for (;;)
    {
        {
            const std::lock_guard<std::mutex> guard (hostLock);
            serviceLocked();
            if (settledLocked())
                break;
        }

        if (messageThread)
            deliverNotices();

        std::this_thread::sleep_for (std::chrono::milliseconds (1));
    }

    if (messageThread)
        deliverNotices();
}

void InstrumentHost::serviceLocked()
{
    std::vector<Prepared> ready;
    {
        const std::lock_guard<std::mutex> guard (jobLock);
        ready.swap (finished);
    }

    for (auto& p : ready)
        apply (std::move (p));

    store->deliver();

    if (samplesArrived->exchange (false))
        rebuild();

    const std::lock_guard<std::mutex> guard (engineLock);
    engine.collectGarbage();
}

void InstrumentHost::deliverNotices()
{
    std::vector<Notice> pending;
    {
        const std::lock_guard<std::mutex> guard (hostLock);
        pending.swap (notices);
    }

    for (const auto& n : pending)
        listener.instrumentApplied (n.source, n.result);
}

void InstrumentHost::apply (Prepared p)
{
    // A newer document or edit was posted since: this one never sounds.
    if (p.revision != postedRevision.load())
        return;

    appliedRevision = p.revision;

    if (p.result.failed())
    {
        report = std::move (p.report);
        notices.push_back ({ p.source, p.result });
        return;
    }

    if (p.source != Source::edit)
    {
        appliedLoad.store (p.revision);

        // The CCs an imported file asks to start from (SFZ set_ccN), sent once at the load's swap.
        ++loadEpoch;
        initialCcs.clear();
        for (const auto& [number, value] : formats::sfzInitialCcValues (p.instrument))
            initialCcs.emplace_back ((std::uint8_t) number, (std::uint8_t) std::lround (value * 127.0f));
    }

    // A load restores its saved latch; an edit keeps the engine's, unless it changes the keys.
    const auto newKeys = ! sameKeySwitchKeys (p.instrument.voice.keySwitch, current.voice.keySwitch);
    if (p.source != Source::edit || newKeys)
        ++keySwitchEpoch;
    if (p.source == Source::edit && newKeys && p.instrument.voice.keySwitch.has_value())
        p.instrument.voice.keySwitch->latched.reset();

    current = std::move (p.instrument);
    currentDocumentFile = p.documentFile;
    currentDataRevision = p.dataRevision;
    report = std::move (p.report);
    locations = std::move (p.locations);

    // Cleared before the requests: a version that finishes from here on asks for a rebuild.
    samplesArrived->store (false);

    // Requested before the old versions are dropped, so a sample both use is not loaded twice.
    std::vector<engine::ResolvedSample> next;
    const auto plans = stream::planResidency (current, streamSettings);
    std::unordered_map<juce::String, const stream::SamplePlan*> planOf;
    for (const auto& plan : plans)
        planOf.emplace (plan.sampleId, &plan);

    for (size_t i = 0; i < current.samples.size(); ++i)
    {
        const auto& ref = current.samples[i];
        engine::ResolvedSample r;
        r.id = ref.id;

        const auto plan = planOf.find (ref.id);
        if (i < locations.size() && locations[i].status == formats::SampleStatus::found && plan != planOf.end())
        {
            const stream::SampleSource source { locations[i].file, ref.container, locations[i].fingerprint };
            r.data = store->request (source, *plan->second, [arrived = samplesArrived] { arrived->store (true); });
        }

        next.push_back (std::move (r));
    }

    resolved = std::move (next);
    rebuild();
    forgetOtherSamples();

    notices.push_back ({ p.source, juce::Result::ok() });
}

void InstrumentHost::forgetOtherSamples()
{
    std::set<juce::String> keep;
    for (const auto& s : current.samples)
        keep.insert (keyOf (s, currentDocumentFile));

    const std::lock_guard<std::mutex> guard (cacheLock);
    std::erase_if (sampleCache, [&keep] (const auto& entry) { return keep.count (entry.first) == 0; });
}

bool InstrumentHost::allSamplesSettled() const
{
    return std::all_of (resolved.begin(), resolved.end(), [this] (const engine::ResolvedSample& r)
                        { return r.data == nullptr || r.data->isReady() || store->errorOf (*r.data).isNotEmpty(); });
}

void InstrumentHost::rebuild()
{
    // Judged before the build: a version may turn ready during it, and its onReady then builds again.
    snapshotComplete = allSamplesSettled();

    const std::lock_guard<std::mutex> guard (engineLock);
    auto snapshot = engine.buildSnapshot (current, resolved);
    snapshot->keySwitchEpoch = keySwitchEpoch;
    snapshot->loadEpoch = loadEpoch;
    snapshot->initialCcs = initialCcs;
    engine.publish (std::move (snapshot));

    voiceCap.store (current.voice.polyphony, std::memory_order_relaxed);
    releaseOffset.store (longestAmpReleaseOffset (current), std::memory_order_relaxed);
}

bool InstrumentHost::isSettled() const
{
    const std::lock_guard<std::mutex> guard (hostLock);
    return settledLocked();
}

bool InstrumentHost::settledLocked() const
{
    {
        const std::lock_guard<std::mutex> guard (jobLock);
        if (busy || pendingJob.has_value() || ! finished.empty())
            return false;
    }

    return appliedRevision == postedRevision.load() && ! samplesArrived->load() && snapshotComplete;
}

} // namespace agate
