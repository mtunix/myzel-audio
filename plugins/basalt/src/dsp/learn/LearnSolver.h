#pragma once

#include "dsp/chain/Engines.h"
#include "dsp/dynamics/Model.h"
#include "dsp/learn/KeyCapture.h"

#include <memory>
#include <vector>

namespace basalt::dsp
{

/** What Learn solves for: the sound's settings at the end of the capture. The curve's Threshold is what it finds. */
struct LearnTask
{
    Engine engine = Engine::clean;
    dynamics::ModelParams params;
    double lookaheadMs = 0.0;
    double targetDb = 3.0;
    double minThresholdDb = -60.0, maxThresholdDb = 0.0;
};

enum class LearnOutcome
{
    solved,
    tooQuiet,       // under 2 s of key above -60 dBFS: Threshold stays
    outOfReach,     // no Threshold gives as much as Target with this Ratio, Range or Floor: Threshold stays
    tooMuch         // every Threshold gives more than Target: Threshold stays
};

struct LearnResult
{
    LearnOutcome outcome = LearnOutcome::tooQuiet;
    double thresholdDb = 0.0;
    double reductionDb = 0.0;       // the mean at that Threshold, or the most (out of reach) or least (too much) there is; a lift is positive too
    double soundingSeconds = 0.0;
};

/**
    Finds the Threshold at which a model, run over a capture, gives the Target (PLAN.md, Learn;
    NOTES.md here): the mean reduction over the loud half of the frames, or for Upward the mean lift
    over the quiet half above Floor. The model is the plugin's own, on a key rebuilt from each
    frame's peak and mean square at a low rate, so there is no second copy of any model to keep in
    step. Bisection on the message thread, one run a step(), so a caller can spread it out.
*/
class LearnSolver
{
public:
    /** The rebuilt key's rate. */
    static constexpr int samplesPerFrame = 16;
    static constexpr double replayRate = (double) (samplesPerFrame * KeyCapture::framesPerSecond);

    static constexpr double soundingDb = -60.0, minSoundingSeconds = 2.0;
    static constexpr double resolutionDb = 0.05;

    /** How far past Target the range's two ends must reach: at Range = Target the mean only settles on it, at any low Threshold. */
    static constexpr double reachDb = 0.05;

    LearnSolver (const std::vector<KeyFrame>&, const CaptureInfo&, const LearnTask&);

    /** One run of the model. True once result() stands. */
    bool step();
    LearnResult solve();

    const LearnResult& result() const noexcept { return answer; }

    /** The figure Learn aims at Target, at any Threshold (the display's prediction, and the gates). */
    double meanAt (double thresholdDb);

    /**
        Which frames count: the louder channel's level over the capture's median, or for a lift the
        frames above Floor that lie under theirs. `levelDb` is each frame's, on the detector scale.
    */
    static std::vector<bool> counted (const std::vector<double>& levelDb, bool lifts, double floorDb);

    /** A frame's level: the louder channel's mean square, on the detector scale. */
    static double levelOf (const KeyFrame&, int detectorChannels) noexcept;

private:
    LearnTask task;
    bool lifts;
    int channels;
    std::vector<std::vector<double>> key;       // the rebuilt key, per detector channel
    std::vector<bool> counts;
    std::unique_ptr<dynamics::DynamicsModel> model;

    double low, high;
    enum class Stage { most, least, search };
    Stage stage = Stage::most;
    bool finished = false;
    LearnResult answer;
};

} // namespace basalt::dsp
