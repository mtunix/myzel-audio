#pragma once

#include "common/dsp/Fades.h"
#include "dsp/Modes.h"
#include "dsp/chain/Engines.h"
#include "dsp/dynamics/Model.h"
#include "dsp/dynamics/Stereo.h"

#include <array>
#include <memory>

namespace basalt::dsp
{

using myzel::dsp::Crossfade;

/** What a lane hears: one engine on one key, in one stereo mode, on one bus width. */
struct LaneConfig
{
    int engine = static_cast<int> (Engine::clean);
    StereoMode stereo = StereoMode::linked;     // Linked on a mono bus, where the mode does not apply
    KeySource key = KeySource::internal;        // the source heard: External falls back to the input with the side chain off
    int numChannels = 2;                        // of the audio

    bool operator== (const LaneConfig&) const = default;

    dynamics::StereoLayout layout() const noexcept { return dynamics::layoutFor (stereo, numChannels); }
};

/** What an engine is heard with: its parameters, and the levels after it that were set for it. */
struct EngineSettings
{
    dynamics::ModelParams params;
    float gainDb = 0.0f;
    bool autoGain = false;
    float mix = 1.0f;           // 0 … 1
    float outputDb = 0.0f;

    /** Auto Gain's make-up for a model on these settings, 0 with Auto Gain off. */
    double autoGainDb (const dynamics::DynamicsModel& model) const noexcept { return autoGain ? dynamics::autoGainDb (model, params) : 0.0; }
};

/**
    The reduction `to` starts at so that the level heard, dry part included, stays where `from` left
    it at `reductionDb` (Settled 92).
*/
double carriedOver (double reductionDb, const dynamics::DynamicsModel& from, const EngineSettings& fromSettings,
                    const dynamics::DynamicsModel& to, const EngineSettings& toSettings) noexcept;

/**
    How long a model follows the key from rest before it is heard: its settleMs() plus the
    look-ahead window, in samples.
*/
int warmUpSamples (const dynamics::DynamicsModel&, const dynamics::ModelParams&, double lookahead, double sampleRate) noexcept;

/**
    One key configuration's dynamics: a model per engine, each run on the same detector channels.
    Only the heard engine runs. A new engine first follow()s the key unheard from rest for its
    settleMs() plus the look-ahead window, then starts at the reduction applied and the two
    reductions crossfade in dB over 30 ms with both processing (Settled 33; models/vca/NOTES.md,
    Switching detectors; dynamics/NOTES.md, The chain). A different key or stereo mode needs
    another lane (BasaltChain).

    Each engine keeps the settings it was last asked for with, so one that fades out stays as it was
    heard while the settings already belong to the next.
*/
class DynamicsLane
{
public:
    static constexpr int maxSamples = 256;
    static constexpr double fadeSeconds = 0.03;

    /** Not real-time safe. The lane owns the model from here; prepare() comes after. */
    void install (int engine, std::unique_ptr<dynamics::DynamicsModel>);

    /** Not real-time safe: prepares every installed model. */
    void prepare (double sampleRate);

    /** Releases every model and takes the configuration; the lane is unheard until seed(). */
    void start (const LaneConfig&, const EngineSettings& = {}) noexcept;

    /** Starts the configuration's engine at these reductions, one per detector channel. */
    void seed (const double* reductionDb) noexcept;

    /** Detector channel c's key for the next block, after the key EQ, the stereo matrix and the look-ahead tap. */
    double* key (int channel) noexcept { return keys[(size_t) channel].data(); }

    /** Before process(): how many samples from here on a key EQ move reaches (KeyBlock::movingSamples). */
    void setKeyMove (int samples) noexcept { keyMoveSamples = samples; }

    /**
        Asks for an engine before a block: a different one starts its warm-up, unless a crossfade
        is running (it waits for the end); a change during a warm-up restarts it, or cancels it
        when the engine heard is asked for again. The settings are that engine's alone.
        `lookahead` is the tap's look-ahead now. The new engine starts at the level heard (carriedOver).
    */
    void request (int engine, const EngineSettings&, double lookahead) noexcept;

    /** Asks for nothing new: a switch under way carries on, every engine on the settings it has. */
    void carryOn (double lookahead) noexcept { request (targetEngine(), targetSettings(), lookahead); }

    /** The reductions and gains for n ≤ maxSamples samples of key; `lookahead` is the tap's per sample. */
    void process (const double* lookahead, int n) noexcept;

    /** Unheard: the engine runs only its key-only states (a lane warming up for a key or stereo switch). */
    void follow (const double* lookahead, int n) noexcept;

    /**
        Samples until the lane's next decision (a warm-up's end, a crossfade's end); a block that
        ends there keeps the output independent of the block size.
    */
    int samplesToDecision() const noexcept;

    const LaneConfig& config() const noexcept { return lane; }
    int detectorChannels() const noexcept { return numDetectors; }
    bool switching() const noexcept { return incoming >= 0 || warming >= 0; }

    /** The engine heard now, and the one it heads to (the same outside a switch). */
    int heardEngine() const noexcept { return heard; }
    int targetEngine() const noexcept { return incoming >= 0 ? incoming : (warming >= 0 ? warming : heard); }
    const dynamics::DynamicsModel& heardModel() const noexcept { return *models[(size_t) heard]; }
    const dynamics::DynamicsModel& targetModel() const noexcept { return *models[(size_t) targetEngine()]; }

    const EngineSettings& heardSettings() const noexcept { return settings; }
    const EngineSettings& targetSettings() const noexcept { return switching() ? nextSettings : settings; }

    /** Whether two engines' reductions crossfade now; asked before process(). */
    bool crossfading() const noexcept { return incoming >= 0; }

    /** The incoming engine's weight per sample of the last block, if it crossfaded. */
    const float* incomingWeights() const noexcept { return incomingWeight.data(); }

    /** The last block's, per detector channel and sample. */
    const double* reductions (int channel) const noexcept { return applied[(size_t) channel].data(); }
    const float* gains (int channel) const noexcept { return gain[(size_t) channel].data(); }

    /** Auto Gain's make-up in dB per sample of the last block, the engine heard's and the incoming one's. */
    const double* makeups() const noexcept { return makeup.data(); }
    const double* incomingMakeups() const noexcept { return incomingMakeup.data(); }

    /** The reduction applied at the last sample processed, per detector channel. */
    const double* lastApplied() const noexcept { return last.data(); }

private:
    dynamics::ModelParams paramsFor (const dynamics::DynamicsModel&, const EngineSettings&) const noexcept;
    void run (dynamics::DynamicsModel&, const EngineSettings&, const dynamics::KeyBlock&, double* const* reductionDb, double* makeupDb) noexcept;
    dynamics::KeyBlock keyBlock (const double* lookahead, int n) const noexcept;

    using Doubles = std::array<std::array<double, maxSamples>, dynamics::maxDetectorChannels>;

    std::array<std::unique_ptr<dynamics::DynamicsModel>, maxEngines> models;
    LaneConfig lane;
    dynamics::StereoLayout stereoLayout;
    double rate = 48000.0;
    int numDetectors = 2;
    int heard = 0, incoming = -1, warming = -1, warmUpLeft = 0;
    int keyMoveSamples = 0;
    EngineSettings settings, nextSettings;      // the engine heard's, and the one's warming up or coming in
    Crossfade fade;

    Doubles keys {}, applied {}, incomingReductions {};
    std::array<std::array<float, maxSamples>, dynamics::maxDetectorChannels> gain {};
    std::array<double, dynamics::maxDetectorChannels> last {};
    std::array<float, maxSamples> incomingWeight {};
    std::array<double, maxSamples> makeup {}, incomingMakeup {};
};

} // namespace basalt::dsp
