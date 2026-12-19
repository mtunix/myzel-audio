#pragma once

#include "dsp/engine/Engine.h"
#include "dsp/stream/Store.h"
#include "formats/AgateDocument.h"
#include "formats/SampleFiles.h"

#include <juce_events/juce_events.h>

#include <atomic>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <vector>

namespace agate
{

/**
    The instrument behind the processor (NOTES.md, Instrument): the data the message thread edits,
    the samples it plays, and the engine snapshots built from them, never on the audio thread.

    A document from the session or a file, or an edit, goes to a worker thread that parses it,
    finds every sample on disk and reads its header; the message thread then plans what stays
    resident, asks the process-wide store for each sample, builds the snapshot and publishes it. A
    sample still loading plays nothing until the store reports it ready and the snapshot is built
    again. The timer services all of this on the message thread; tests call service() themselves.
    An offline render calls settle() from its own thread, so a bounce never depends on when the
    message thread last ran (NOTES.md, Built in M1); the host's lock serialises the two.
*/
class InstrumentHost : private juce::Timer
{
public:
    enum class Source
    {
        session,            // setStateInformation: the parameters keep the session's values
        file,               // a document opened by the user: its globals set the parameters
        edit
    };

    /** Message thread, after a document was read and applied (or refused, result failed). */
    struct Listener
    {
        virtual ~Listener() = default;
        virtual void instrumentApplied (Source, const juce::Result&) = 0;
    };

    InstrumentHost (engine::Engine&, std::mutex& engineLock, Listener&);
    ~InstrumentHost() override;

    /** Any thread: the session's Instrument child, read on the worker; an empty document clears the instrument. Returns its data revision. */
    std::uint64_t loadSessionDocument (const juce::String& document, const juce::String& documentPath);

    /** Message thread: reads an instrument file of any format on the worker (formats::importInstrument); `item` picks one of several. */
    void loadFile (const juce::File&, const juce::String& item = {});

    /** Message thread: an edit; the whole value, so undo keeps values and calls this again. Returns its data revision. */
    std::uint64_t setInstrument (engine::Instrument, const juce::File& documentFile);

    /**
        Message thread: an edit as it applies. An edit never moves the latched key switch: it carries
        the one the engine plays, or none when it changes the key-switch keys (the engine then takes
        the new default).
    */
    engine::Instrument asEdit (engine::Instrument) const;

    /** Message thread: the user's streaming settings (UserSettings); rebuilds what is loaded. */
    void setStreamSettings (const stream::StreamSettings&);

    /** Message thread: completes loads, rebuilds snapshots whose samples became ready, frees retired ones. */
    void service();

    /**
        The thread of an offline render, between blocks (never in real time): services until settled,
        in timed waits of 1 ms, however long the loads take. The listener hears of what it applied at
        the next service() on the message thread.
    */
    void settle();

    /** Any thread: nothing pending, every sample ready, failed or missing, the latest snapshot published. */
    bool isSettled() const;

    /** Message thread; copies, taken under the host's lock. */
    engine::Instrument instrument() const;
    juce::File documentFile() const;

    /**
        Message thread: the newest edit posted while its samples are still being located, else
        instrument(). An edit applies once its new samples are found, so an operation building on the
        data right after another's commit must start from this, not from instrument().
    */
    engine::Instrument latestInstrument() const;
    juce::File latestDocumentFile() const;

    /** Message thread: the newest posted edit while its samples are still being located; none once it applied or a load came after it. */
    std::optional<engine::Instrument> pendingEdit() const;

    /** Any thread: a session or file document is posted and has not applied yet; an edit posted now would replace it. */
    bool isLoading() const;

    /** Any thread: advances each time a session or file document applies (OPERATIONS.md, Loads). */
    std::uint64_t loadGeneration() const noexcept { return appliedLoad.load(); }
    formats::LoadReport loadReport() const;
    std::vector<formats::SampleLocation> sampleLocations() const;
    std::uint64_t revision() const;

    /** The current instrument with its key switch latched as the engine plays it (NOTES.md, Key-switch latch). */
    struct Played
    {
        engine::Instrument instrument;
        juce::File documentFile;
        std::uint64_t dataRevision = 0;     // the post whose data it is; a rebuild of the same data keeps it
        bool latchMoved = false;            // the engine plays another key switch than the data says
    };

    /** Any thread but the audio thread; one lock. */
    Played instrumentAsPlayed() const;

    /** Any thread but the audio thread, without copying the instrument: instrumentAsPlayed().latchMoved when dataRevision is current. */
    bool latchMoved (std::uint64_t dataRevision) const;

    /** Any thread: the current instrument's voice cap and the longest ENV 1 release it can add to Amp Release (s). */
    int polyphony() const noexcept { return voiceCap.load (std::memory_order_relaxed); }
    float longestReleaseOffset() const noexcept { return releaseOffset.load (std::memory_order_relaxed); }

private:
    struct Job
    {
        std::uint64_t revision = 0;
        std::uint64_t dataRevision = 0;
        Source source = Source::session;
        juce::String document, documentPath;
        juce::File file;
        juce::String item;
        std::optional<engine::Instrument> instrument;
        juce::File documentFile;
    };

    struct Prepared
    {
        std::uint64_t revision = 0;
        std::uint64_t dataRevision = 0;
        Source source = Source::session;
        juce::Result result = juce::Result::ok();
        engine::Instrument instrument;
        juce::File documentFile;
        formats::LoadReport report;
        std::vector<formats::SampleLocation> locations;
    };

    /** What the worker learnt about one sample reference: where it is and its header. */
    struct Located
    {
        formats::SampleLocation location;
        std::optional<engine::SampleInfo> info;
    };

    class Worker;

    struct Notice
    {
        Source source = Source::session;
        juce::Result result = juce::Result::ok();
    };

    void timerCallback() override { service(); }

    void post (Job);
    std::uint64_t postEdit (engine::Instrument, const juce::File& documentFile, std::uint64_t dataRevision);
    Prepared prepare (Job);                 // worker thread, or the message thread for an edit whose samples are known
    std::optional<std::vector<Located>> cached (const engine::Instrument&, const juce::File&) const;
    void locate (Prepared&);

    // Under hostLock.
    void serviceLocked();
    bool settledLocked() const;
    void apply (Prepared);
    void rebuild();
    void forgetOtherSamples();              // the sample cache keeps the current instrument's references only
    bool allSamplesSettled() const;
    int playedKeySwitch() const;            // −1 without key switches

    /** Message thread, outside hostLock: tells the listener what was applied. */
    void deliverNotices();

    static juce::String keyOf (const engine::SampleRef&, const juce::File& documentFile);

    engine::Engine& engine;
    std::mutex& engineLock;
    Listener& listener;
    std::shared_ptr<stream::Store> store;
    std::unique_ptr<Worker> worker;

    mutable std::mutex jobLock;
    std::optional<Job> pendingJob;
    std::vector<Prepared> finished;
    std::atomic<std::uint64_t> postedRevision { 0 };
    std::atomic<std::uint64_t> postedLoad { 0 };        // the newest session or file document's revision
    std::atomic<std::uint64_t> appliedLoad { 0 };       // the last one that applied
    bool busy = false;                      // under jobLock: the worker holds a job

    mutable std::mutex editLock;            // the newest posted edit; never held with another lock
    std::uint64_t newestEditRevision = 0;
    engine::Instrument newestEdit;
    juce::File newestEditDocument;

    mutable std::mutex cacheLock;
    std::map<juce::String, Located> sampleCache;   // the current instrument's samples, and any an edit added since

    mutable std::mutex hostLock;            // what follows; taken before engineLock and the store's
    engine::Instrument current;
    juce::File currentDocumentFile;
    formats::LoadReport report;
    std::vector<formats::SampleLocation> locations;
    std::vector<engine::ResolvedSample> resolved;
    stream::StreamSettings streamSettings;
    std::uint64_t appliedRevision = 0;
    std::uint64_t currentDataRevision = 0;
    std::uint32_t keySwitchEpoch = 0;       // stamped on each snapshot: bumped by a load and a key-switch edit
    std::uint32_t loadEpoch = 0;            // stamped on each snapshot: bumped by a load only, which sends initialCcs
    std::vector<std::pair<std::uint8_t, std::uint8_t>> initialCcs;
    bool snapshotComplete = true;           // the last snapshot was built with every sample ready, failed or missing (none at first)
    std::vector<Notice> notices;

    std::atomic<int> voiceCap { 64 };
    std::atomic<float> releaseOffset { 0.0f };

    /** Set by the store's callbacks, which may outlive this host and run on any thread that delivers. */
    std::shared_ptr<std::atomic<bool>> samplesArrived = std::make_shared<std::atomic<bool>> (false);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (InstrumentHost)
};

} // namespace agate
