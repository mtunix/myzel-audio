#pragma once

#include "dsp/engine/Instrument.h"

#include <juce_core/juce_core.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <vector>

// The analysis job API (NOTES.md, Threading, jobs and the cache). Jobs run on the service's worker
// threads, never on the audio thread; results reach the message thread through a Client, which an
// instance owns and which drops every delivery once it is destroyed.

namespace agate::stream
{
class FrameReader;
}

namespace agate::analysis
{

/** The NOTES' version of every constant: bumped whenever one changes, so cached results go stale. */
inline constexpr std::uint16_t analysisVersion = 1;

enum JobKind : std::uint32_t
{
    pitch = 1,
    loudness = 2,
    onsets = 4,
    loop = 8,
    crop = 16
};

enum class RootSource { header, name, analysis };
enum class LayerSource { header, name, loudness };
enum class MiddleC { c3, c4 };                          // which name is key 60 (NOTES.md, Conventions)
enum class LayerRanges { even, loudnessProportional };

struct Options
{
    std::array<RootSource, 3> rootOrder { RootSource::header, RootSource::name, RootSource::analysis };
    std::array<LayerSource, 3> layerOrder { LayerSource::header, LayerSource::name, LayerSource::loudness };
    MiddleC middleC = MiddleC::c3;
    LayerRanges ranges = LayerRanges::even;
    float sensitivity = 50.0f;                          // %, onsets (NOTES.md, Peak picking)
    float cropThresholdDb = -60.0f;                     // re the file's peak, −90…−30
    float targetLufs = -12.0f;                          // normalise, −36…0
};

//==============================================================================
/** The decoded file a job works on: every channel at the file's rate, plus the mono mix. */
struct Audio
{
    double rate = 0.0;
    std::vector<std::vector<float>> channels;
    std::vector<float> mono;                            // mean of the channels
    std::int64_t offset = 0;                            // file frame of index 0 (a region's start)

    std::int64_t frames() const noexcept { return (std::int64_t) mono.size(); }
};

/** The header fields analysis reads (NOTES.md, Where the root key comes from). */
struct HeaderData
{
    std::optional<int> unityNote;                       // 1…127; 0 is read as unset
    float fineTune = 0.0f;                              // cents for the zone (smpl fraction or inst Detune)
    std::optional<engine::LoopSettings> loop;           // smpl loop 0 unless it spans the whole file
    std::optional<engine::IntRange> velocity;           // inst LowVelocity…HighVelocity
    std::optional<engine::IntRange> keys;               // inst LowNote…HighNote
    std::optional<double> tempo;                        // acid tempo, BPM
    std::optional<double> beats;                        // acid beats
    bool oneShot = false;                               // acid one shot
};

/** Root key and fine tune from the tracker (NOTES.md, Root key and fine tune). */
struct PitchResult
{
    bool voiced = false;                                // a stable part was found (tracker or MPM)
    bool confident = false;                             // NOTES.md, Confidence
    bool fromMpm = false;
    double f0 = 0.0;                                    // Hz, after the octave check and fine tune
    double trackerF0 = 0.0;                             // Hz, the stable part's median before the octave check
    double octaveFactor = 1.0;                          // 0.25, 0.5, 1, 2 or 3
    int rootKey = 60;
    float cents = 0.0f;                                 // the sample's pitch above rootKey, −50…+50
    float fineTune = 0.0f;                              // −cents, rounded to 0.1
    std::int64_t stableStart = 0, stableEnd = 0;        // [start, end), file frames
    double stableSeconds = 0.0;
    double meanDPrime = 1.0;                            // mean d′ at the period over the stable frames
};

/** BS.1770 loudness and the layer-order fallback (NOTES.md, Velocity layers). */
struct LoudnessResult
{
    double integrated = -std::numeric_limits<double>::infinity();   // LUFS
    double attack = -std::numeric_limits<double>::infinity();       // LUFS, the attack-weighted sort key
    double peakDb = -std::numeric_limits<double>::infinity();       // dBFS, sample peak
    double centroid = 0.0;                                          // Hz, first 0.5 s after the onset
    std::vector<float> blockPowers;                                 // K-weighted power per 400 ms block, 100 ms steps: normalise solves on these
};

/** One stored ODF peak: an onset at sensitivity δ when height ≥ δ (NOTES.md, The cache). */
struct OnsetPeak
{
    std::int64_t frame = 0;                             // file frame of the slice start
    float height = 0.0f;                                // above the moving mean
};

struct OnsetResult
{
    std::vector<OnsetPeak> peaks;
};

/** One auto-loop candidate (NOTES.md, Auto-loop). */
struct LoopCandidate
{
    std::int64_t start = 0, end = 0;                    // [start, end), file frames
    float ncc = 0.0f;
    float r = 1.0f;                                     // the correlated crossfade's r
    std::int64_t crossfade = 0;                         // frames
};

struct LoopResult
{
    std::vector<LoopCandidate> candidates;              // ranked, at most 8
};

/** Crop's new ends and fades (NOTES.md, Crop and fades). */
struct CropResult
{
    std::int64_t start = 0, end = 0;                    // [start, end), file frames
    std::int64_t fadeIn = 0, fadeOut = 0;               // frames
    bool silent = false;                                // nothing above the threshold: no crop
};

//==============================================================================
using JobId = std::uint64_t;

/** One file or region and what to measure on it. */
struct JobRequest
{
    engine::SampleRef sample;                           // absolutePath (else path) and the fingerprint
    std::uint32_t kinds = 0;                            // JobKind bits
    Options options;
    std::int64_t start = 0, end = engine::endOfSample;  // a region; −1: the file's end
    bool urgent = false;                                // the browser's selected file: jumps the queue
};

struct JobResult
{
    enum class Status { done, cancelled, failed };

    JobId id = 0;
    Status status = Status::failed;
    juce::String why;                                   // failed: the reason, for the user
    std::uint32_t kinds = 0;                            // the kinds that ran

    double rate = 0.0;
    int channels = 0;
    std::int64_t frames = 0;                            // the file's length
    HeaderData header;
    std::optional<PitchResult> pitch;
    std::optional<LoudnessResult> loudness;
    std::optional<OnsetResult> onsets;
    std::optional<LoopResult> loop;
    std::optional<CropResult> crop;
};

/** Set by cancel(); stages poll it between stages and inside their loops (every 8 frames for pitch, 64 for onsets). */
struct CancelToken
{
    const std::atomic<bool>* flag = nullptr;
    bool cancelled() const noexcept { return flag != nullptr && flag->load (std::memory_order_relaxed); }
};

/** What a stage sees: the decoded audio, the request, and the results of the stages before it. */
struct StageContext
{
    const Audio& audio;
    const JobRequest& request;
    JobResult& result;
    CancelToken cancel;
    std::atomic<float>* progress = nullptr;             // the stage writes its own share, 0…1
};

using Stage = std::function<void (StageContext&)>;

/**
    The stage functions, one per kind, run in this order: pitch, loudness, crop, onsets, loop (the loop
    search needs pitch's stable part). addPitchStages (below) sets pitch, loudness and crop; the time
    side sets onsets and loop. A kind with no stage fails the job with a reason.
*/
struct Stages
{
    Stage pitch, loudness, crop, onsets, loop;
};

/** Sets the pitch, loudness and crop stages (Pitch.h, Loudness.h, Crop.h). */
void addPitchStages (Stages&);

//==============================================================================
class ResultCache;

/** Opens the samples that sit inside a container, for the service: this area links neither the stream nor the formats. Worker threads. */
class ContainerSamples
{
public:
    virtual ~ContainerSamples() = default;

    /** Nullptr when the container or the sample in it cannot be opened. */
    virtual std::unique_ptr<stream::FrameReader> open (const engine::SampleRef&) = 0;

    /** A zip entry's bytes, for its header chunks; nullptr for a SoundFont's sample, which has none. */
    virtual std::unique_ptr<juce::InputStream> bytes (const engine::SampleRef&) = 0;
};

/** The worker pool (NOTES.md, Jobs). Thread-safe; normally one per process, shared by every instance. */
class Service
{
public:
    /**
        threads ≤ 0: clamp (hardware_concurrency − 2, 1, 4). A cache, when given, serves and keeps the option-independent kinds.
        Without `containers` a job on a sample inside a container fails.
    */
    explicit Service (Stages, int threads = 0, std::shared_ptr<ResultCache> cache = nullptr, std::shared_ptr<ContainerSamples> containers = nullptr);
    ~Service();                                         // cancels everything and joins the workers

    /** Any thread. onDone runs on a worker thread; Client posts it to the message thread. */
    JobId submit (JobRequest, std::function<void (JobResult)> onDone);
    void cancel (JobId);
    float progress (JobId) const;                       // 0…1; 1 once finished or unknown
    int threads() const noexcept;

    Service (const Service&) = delete;
    Service& operator= (const Service&) = delete;

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

/**
    One instance's view of the service (message thread). onDone runs on the message thread through
    MessageManager::callAsync, once per job, with status cancelled after cancel(). Destroying the
    Client cancels its jobs and drops every result still to come, so an instance closed during a job
    is safe.
*/
class Client
{
public:
    explicit Client (std::shared_ptr<Service>);
    ~Client();

    JobId submit (JobRequest, std::function<void (const JobResult&)> onDone);
    void cancel (JobId);
    void cancelAll();
    float progress (JobId) const;
    bool pending (JobId) const;

    /** Runs the callbacks of the results that have arrived; posted to the message thread, callable directly where no loop runs. */
    int deliver();

    Client (const Client&) = delete;
    Client& operator= (const Client&) = delete;

private:
    struct State;
    std::shared_ptr<Service> service;
    std::shared_ptr<State> state;
};

//==============================================================================
/**
    Field groups a result may write (NOTES.md, Results into a zone edit). The host keeps one counter
    per group per zone, records them at submission, and passes as locked every group the user edited
    since: applyToZone leaves those as the user set them.
*/
enum FieldGroup : std::uint32_t
{
    rootAndTune = 1,
    loopGroup = 2,
    region = 4,                                         // start, end, fades
    level = 8,
    ranges = 16
};

struct ZoneEditCounters
{
    std::array<std::uint32_t, 5> counters {};           // in FieldGroup bit order

    std::uint32_t& operator[] (FieldGroup g) noexcept;
    /** The groups whose counter moved since `atSubmission`. */
    std::uint32_t changedSince (const ZoneEditCounters& atSubmission) const noexcept;
};

} // namespace agate::analysis
