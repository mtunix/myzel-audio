#pragma once

#include "dsp/engine/Events.h"
#include "dsp/engine/Instrument.h"
#include "dsp/engine/Preview.h"
#include "dsp/flex/Flex.h"
#include "dsp/stream/Store.h"

#include <juce_events/juce_events.h>

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <vector>

namespace agate
{

/** How a preview plays (PLAN.md, Browser). */
struct PreviewOptions
{
    /** At the file's own pitch, or at the key last played (the file's root key then matters). */
    enum class Pitch { original, lastKey };
    Pitch pitch = Pitch::original;

    /** At the host tempo through Flex, when the file has a tempo and the host gives one. */
    bool followTempo = false;

    std::optional<int> rootKey;                     // the file's root (header, name or analysis); 60 when unknown
    std::optional<double> tempo;                    // the file's own tempo, BPM
    std::optional<engine::SampleInfo> info;         // its header, when the browser read it: only the head loads
    std::optional<engine::Fingerprint> fingerprint; // shares the store's version with an instrument using the file
    juce::String item;                              // an instrument file's: one of several (formats::listInstruments); empty, the first
};

/**
    The message-thread side of the preview voice (../formats/NOTES.md, Browser back end): a click asks
    the process-wide sample store for the file's head (an instrument's middle-C zone for an instrument
    file), and once it is ready posts the start to the voice; everything the start points to is kept
    until the voice has let it go. The processor owns one and runs process() after the engine.
*/
class BrowserPreview final : private juce::Timer
{
public:
    /** Reads an instrument file (and `item` of it) for its middle-C zone: formats::importInstrument unless a test sets another. Background thread. */
    using InstrumentReader = std::function<std::optional<engine::Instrument> (const juce::File&, const juce::String& item, juce::String& error)>;

    static constexpr float defaultLevelDb = -12.0f;
    static constexpr int middleC = 60;
    static constexpr int previewVelocity = 100;
    /** A looping zone's preview releases after this long. */
    static constexpr double loopPreviewSeconds = 4.0;

    BrowserPreview();
    ~BrowserPreview() override;

    /** Message thread (prepareToPlay): the voice, its player and its ring pool for this rate; a preview playing stops. */
    void prepare (double hostRate, int maxBlock);

    /** Audio thread, after the engine: adds the preview into Main; notes the last key played and the host's transport. */
    void process (float* left, float* right, int numSamples, std::span<const engine::Event>, const engine::Transport&, bool offline) noexcept;

    //==============================================================================
    /** Message thread: plays an audio file from its start. Returns the preview's serial; a newer one supersedes it. */
    std::uint64_t previewFile (const juce::File&, const PreviewOptions& = {});

    /** Message thread: plays an instrument file's middle-C zone (or the key last played), read in the background. */
    std::uint64_t previewInstrument (const juce::File&, const PreviewOptions& = {});

    /** Message thread: ends the preview with the 2 ms fade; a preview still loading never starts. */
    void stop();

    void setLevelDb (float);
    float getLevelDb() const noexcept { return levelDb; }

    /** The serial sounding now, 0 when silent (any thread). */
    std::uint64_t sounding() const noexcept { return voice.sounding(); }

    /** The newest preview asked for, still loading or reading; 0 when none waits. */
    std::uint64_t waiting() const noexcept { return waitingSerial; }

    /** Why the newest preview did not start, if it failed. */
    juce::String lastError() const { return error; }

    /** The key of the last note-on the processor received, −1 before any (any thread). */
    int lastKeyPlayed() const noexcept { return lastKey.load (std::memory_order_relaxed); }

    void setInstrumentReader (InstrumentReader);

    /** The head the store loads before a preview starts (the user's preload setting). */
    void setPreloadFrames (std::int64_t frames) { preloadFrames = frames; }

    /**
        Message thread: delivers the store's finished loads, starts what became ready, frees what the
        voice let go. The timer calls it; tests and tools where no message loop runs call it themselves.
    */
    void service();

    /** Holders still alive (tests: they all go once the voice is silent and service() ran). */
    int held() const noexcept { return (int) holders.size(); }

private:
    struct Holder
    {
        std::uint64_t serial = 0;
        std::shared_ptr<const stream::SampleData> data;
        std::shared_ptr<stream::RingPool> rings;
        std::shared_ptr<flex::Pool> flex;
    };

    /** One preview on its way: the zone to play and where its sample is. */
    struct Request
    {
        std::uint64_t serial = 0;
        engine::Zone zone;
        float groupLevelDb = 0.0f;
        int key = middleC;
        stream::SampleSource source;
        std::optional<engine::SampleInfo> info;
        PreviewOptions options;
        juce::String error;
    };

    void timerCallback() override { service(); }
    void read (Request);
    void request (Request);
    void start (const Request&, std::shared_ptr<const stream::SampleData>);
    void wake();

    std::shared_ptr<stream::Store> store;
    std::unique_ptr<player::PlayerFactory> players;
    std::unique_ptr<stream::StreamPort> port;
    std::unique_ptr<flex::Factory> flexFactory;
    std::shared_ptr<stream::RingPool> rings;
    std::shared_ptr<flex::Pool> lastFlex;
    std::vector<Holder> holders;

    double hostRate = 0.0;
    std::int64_t preloadFrames = 32768;
    float levelDb = defaultLevelDb;
    std::uint64_t nextSerial = 0, waitingSerial = 0, postedUpTo = 0;
    juce::String error;

    std::mutex readLock;
    std::vector<Request> readDone;              // the worker's results, for the message thread
    InstrumentReader instrumentReader;

    std::atomic<int> lastKey { -1 };
    std::atomic<double> hostTempo { 0.0 };
    bool wasPlaying = false;

    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);
    juce::ThreadPool worker { juce::ThreadPoolOptions {}.withThreadName ("Agate preview").withNumberOfThreads (1) };

    // Last, so it is destroyed first: its ring and Flex slot go back while their pools live.
    engine::PreviewVoice voice;

    JUCE_DECLARE_NON_COPYABLE (BrowserPreview)
};

} // namespace agate
