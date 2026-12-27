#pragma once

#include "common/dsp/Fades.h"
#include "dsp/Modes.h"
#include "dsp/chain/DelayLine.h"
#include "dsp/chain/DynamicsLane.h"
#include "dsp/chain/Meters.h"
#include "dsp/character/Character.h"
#include "dsp/feed/DisplayFeed.h"
#include "dsp/learn/KeyCapture.h"
#include "dsp/dynamics/KeyPath.h"

#include <array>

namespace basalt::dsp
{

using myzel::dsp::Crossfade;
using myzel::dsp::GainSmoother;

/** Plain-value snapshot of every control the chain reads, taken once per block. */
struct ChainSettings
{
    Model model = Model::clean;
    VcaDetector vcaDetector = VcaDetector::peak;
    double thresholdDb = -18.0;
    double inverseRatio = 0.25;     // exactly 0 at ∞ (Parameters.h)
    double kneeDb = 6.0;
    double attackMs = 10.0;
    double releaseMs = 150.0;
    bool autoRelease = true;
    double rangeDb = 40.0;
    double floorDb = -70.0;
    float gainDb = 0.0f;
    bool autoGain = false;
    double mix = 1.0;               // 0 … 1
    CharacterMode character = CharacterMode::off;
    double driveDb = 6.0;           // as it acts, Link to Threshold applied (linkedDriveDb)
    bool characterPost = true;
    double lookaheadMs = 0.0;
    StereoMode stereo = StereoMode::linked;
    double link = 1.0;              // 0 … 1
    KeySource key = KeySource::internal;
    dynamics::KeyEqSettings keyEq;  // Off already decided from the read-outs (Parameters.h)
    Listen listen = Listen::output;
    float outputDb = 0.0f;
    bool bypass = false;
    LatencyMode latency = LatencyMode::normal;
};

/**
    The Basalt signal path (PLAN.md, Signal flow; dynamics/NOTES.md, The side chain, in order):
    the key, internal or the side chain, through the key EQ into a delay line the look-ahead
    reads; the stereo matrix and the dynamics in a lane; the reductions as gains on the audio
    delayed by the look-ahead's budget, with Character before or after them or, while it is off,
    the plain delay it has in Normal; Gain and Auto Gain on the wet path; Mix against the aligned
    dry path; Listen; Output; Bypass.

    With a gain of exactly 1 everywhere (nothing over Threshold, Ratio 1 or Range 0; Gain 0 or
    Auto Gain's make-up 0; Mix 100 %; Output 0 dB; Bypass settled) the output is the input delayed
    by the latency, bit for bit: the samples pass as copies, never through arithmetic.

    Switches crossfade over 30 ms with both paths running: a model in its lane (the reductions in
    dB), a key source or stereo mode between two lanes (the audio), Character's placement or its
    switch between two wet paths (the audio). The incoming model or lane first follows the key
    unheard until its level states have settled, then starts at the reduction applied (Settled 33,
    56). Until that fade ends the outgoing one keeps the settings it was heard with, Gain, Auto Gain,
    Mix and Output included; the controls already belong to the incoming one (Settled 99). An
    incoming wet path fills its filters unheard. A change of latency fades out, switches and fades
    in, 10 ms each way. Every decision falls on a chunk's first sample and a chunk ends where the
    next is due, so the output does not depend on the host's block size.
*/
class BasaltChain
{
public:
    BasaltChain();

    /** Not real-time safe. */
    void prepare (double sampleRate, int maximumBlockSize, int numChannels, LatencyMode);

    /**
        As prepare(), with the delay that stands in for Character in Normal given instead of
        characterDelaySamples(): the tests show with it that it moves nothing else. Character itself
        must stay off then.
    */
    void prepare (double sampleRate, int maximumBlockSize, int numChannels, LatencyMode, int characterDelay);

    void reset() noexcept;

    /**
        Mono (one channel) or stereo (two), any block length, in place. `key` is the side chain
        (0, 1 or 2 channels; null when the host has it off): External with no key channels hears
        the input, as Halite (its Settled 143).
    */
    void process (float* const* channels, int numChannels, int numSamples, const ChainSettings&,
                  const float* const* key = nullptr, int numKeyChannels = 0) noexcept;

    /** What the host is told: Normal is the look-ahead's budget plus Character's delay, Live 0 (PLAN.md, Latency). */
    static int latencySamples (LatencyMode, double sampleRate) noexcept;

    /** The audio's delay that gives the detector its look-ahead: 10 ms in Normal, 0 in Live. */
    static int lookaheadDelaySamples (LatencyMode, double sampleRate) noexcept;

    /** Character's integer delay in Normal, on or off (character/NOTES.md, Latency); 0 in Live, which reports none. */
    static int characterDelaySamples (LatencyMode, double sampleRate) noexcept;

    /** Output's linear gain: exactly 1 at 0 dB, never 10^(0/20) computed (PLAN.md, Signal flow). */
    static float gainFor (float db) noexcept;

    const ChainMeters& meters() const noexcept { return chainMeters; }
    ChainMeters& meters() noexcept { return chainMeters; }
    const ChainStatus& status() const noexcept { return chainStatus; }

    /** Learn's capture of what the detectors heard now hear. */
    KeyCapture& capture() noexcept { return keyCapture; }
    const KeyCapture& capture() const noexcept { return keyCapture; }

    /** What the editor's displays read. */
    const DisplayFeed& feed() const noexcept { return displayFeed; }
    DisplayFeed& feed() noexcept { return displayFeed; }

    /** The settings as every model reads them; the lane adds its stereo layout. */
    static dynamics::ModelParams paramsFor (const ChainSettings&) noexcept;

    /** The lane heard now, or heading in (tests). */
    const DynamicsLane& heardLane() const noexcept { return lanes[(size_t) (changing || laneFade.moving() ? 1 - activeLane : activeLane)]; }

    static constexpr double bypassSeconds = 0.02;
    static constexpr double fadeSeconds = 0.03;         // Listen, a lane's key or stereo change, Character's paths
    static constexpr double characterWarmUpSeconds = 0.02;  // its filters, Warm's bias and Iron's flux
    static constexpr double latencyFadeSeconds = 0.01;  // each way
    static constexpr double outputMs = 8.0;             // each pole of the Output, Gain and Mix smoothers

private:
    static constexpr int chunk = DynamicsLane::maxSamples;

    /**
        One key source's path: the key EQ, then the delay line the look-ahead taps. It runs only
        while a lane hears it; one that starts again starts from rest, and the lane that needs it
        waits until it is filled.
    */
    struct KeyLine
    {
        dynamics::KeyEq eq;
        dynamics::KeyDelay delay;
        std::array<std::array<double, chunk>, 2> block {};     // this chunk's key, sane, then through the EQ
        bool running = false;

        void start() noexcept
        {
            eq.reset();
            delay.reset();
            running = true;
        }
    };

    /** Where Character sits on a wet path. */
    enum class Placement
    {
        off,    // the plain delay stands in
        pre,
        post
    };

    /** One wet path from the delayed input to Gain. Two run while Character is switched or moved. */
    struct WetPath
    {
        Placement placement = Placement::off;
        Character character;
        std::array<DelayLine, 2> standIn;               // Character's delay, for the paths that end without it
    };

    static Placement placementFor (const ChainSettings&) noexcept;

    void startPath (WetPath&, Placement, const ChainSettings&) noexcept;

    /** The latency the audio has from now on; every wet path starts afresh with it. */
    void setLatency (LatencyMode, const ChainSettings&) noexcept;

    /** The gain cell on the buffers, in place: the lane heard, or two lanes' audio crossfading. */
    void applyCell (float* const* audio, int numChannels, int n, bool lanesFading) noexcept;

    void prime (const ChainSettings&, int numChannels, bool keyAvailable) noexcept;

    /** Up to `available` samples from `offset`, ending early at the next switch decision; returns how many. */
    int processChunk (float* const* channels, int offset, int available, int numChannels, const ChainSettings&,
                      const float* const* key, int numKeyChannels) noexcept;

    /** The latency of a mode with this chain's Character delay. */
    int latencyFor (LatencyMode) const noexcept;

    /** Character's share of the latency the audio has now. */
    int characterDelayNow() const noexcept { return latency - cellDelay; }

    LaneConfig configFor (const ChainSettings&, int numChannels, bool keyAvailable) const noexcept;
    double lookaheadTarget (const ChainSettings&) const noexcept;
    static EngineSettings engineSettingsFor (const ChainSettings&) noexcept;

    /** An engine heard over this chunk and the settings it is heard with. */
    struct Voice
    {
        const dynamics::DynamicsModel* model = nullptr;
        EngineSettings settings;
        const double* makeupDb = nullptr;       // Auto Gain's, per sample
    };

    /** A model fading in over this chunk: its weight per sample, on the reductions or on the lanes' audio. */
    struct ModelFade
    {
        Voice incoming;
        const float* weight = nullptr;
        bool ofAudio = false;
    };

    /** Auto Gain's make-up of one engine on its way to the audio. */
    struct AutoTrack
    {
        DelayLine delay;
        double lastDb = 0.0;
        float lastGain = 1.0f;
        std::array<float, chunk> gain {};
    };

    /** The levels that go with an engine, its make-up, Mix and Output: across a model switch each side has its own. */
    void setEngineLevels (const Voice& heard, const ModelFade&, int n) noexcept;

    /** Auto Gain's make-up as gains, delayed as the audio is behind the gain cell, so it meets the reduction it belongs to. */
    void readAutoGain (AutoTrack&, const double* makeupDb, int n) noexcept;

    /** A gain after the engine: the heard side's, or across a model switch the two sides' blended. */
    static void applyLevel (GainSmoother& heard, GainSmoother& incoming, float* const* audio, int numChannels, int n, const ModelFade&,
                            const float* heardTimes = nullptr, const float* incomingTimes = nullptr) noexcept;
    void tapKey (const DynamicsLane&, double delay, std::array<double, 2>& out) const noexcept;

    double sampleRate = 48000.0;
    int characterDelay = 0;                             // Normal's; Live reports none (PLAN.md, Latency)
    bool primed = false;

    LatencyMode latencyMode = LatencyMode::normal;      // what the audio has now
    int latency = 0;                                    // the audio's whole delay
    int cellDelay = 0;                                  // the audio's delay at the gain cell; the key is read at it less the look-ahead
    Crossfade latencyGain;                              // 1 except around a change of latency
    int silentLeft = 0;                                 // after one, until the wet path's delays are full
    dynamics::LinearGlide lookahead;                    // the key tap's look-ahead, in samples

    std::array<KeyLine, 2> keyLines;                    // internal, external
    int keyMoveLeft = 0;                                // until the last key EQ move has passed the detectors, in samples
    std::array<DelayLine, 2> dryDelay;

    std::array<DynamicsLane, 2> lanes;
    int activeLane = 0;
    bool changing = false;                              // the other lane follows, unheard, until it has settled
    int warmUpLeft = 0;
    Crossfade laneFade;                                 // towards the other lane

    std::array<WetPath, 2> paths;
    int activePath = 0;
    bool pathChanging = false;                          // the other path runs, unheard, until its filters are full
    int pathWarmUpLeft = 0;
    Crossfade pathFade;                                 // towards the other path
    CharacterDry characterDry;                          // Live: the dry path's own trip through Character's filters
    bool characterDryRuns = false;
    std::array<DelayLine, 2> deltaDelay;
    bool deltaRuns = false;                             // filled, or filling before Listen fades to it
    int deltaFillLeft = 0;

    KeyCapture keyCapture;
    DisplayFeed displayFeed;

    Listen listen = Listen::output, listenBefore = Listen::output;
    Crossfade listenFade;                               // from listenBefore to listen
    Crossfade bypassFade;
    GainSmoother makeupGain, mixAmount, outputGain;
    GainSmoother makeupIncoming, mixIncoming, outputIncoming;   // of the model fading in
    bool levelsFading = false;
    AutoTrack autoHeard, autoIncoming;
    float autoGainDb = 0.0f;

    ChainMeters chainMeters;
    ChainStatus chainStatus;

    template <typename T>
    using Block = std::array<std::array<T, chunk>, 2>;
    Block<float> dry {}, dryMix {}, laneOther {}, pathOther {}, delta {}, deltaOther {}, keyHeard {};
    std::array<double, chunk> tap {};                   // the look-ahead per sample
    std::array<float, chunk> laneWeight {}, pathWeight {};
};

} // namespace basalt::dsp
