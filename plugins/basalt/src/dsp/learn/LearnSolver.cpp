#include "dsp/learn/LearnSolver.h"

#include "dsp/dynamics/Stereo.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace basalt::dsp
{

using namespace dynamics;

double LearnSolver::levelOf (const KeyFrame& f, int detectorChannels) noexcept
{
    return meanSquareDb (detectorChannels == 2 ? std::max (f.meanSquare[0], f.meanSquare[1]) : f.meanSquare[0]);
}

std::vector<bool> LearnSolver::counted (const std::vector<double>& levelDb, bool lifts, double floorDb)
{
    std::vector<double> sorted;
    for (const auto l : levelDb)
        if (! lifts || l > floorDb)
            sorted.push_back (l);

    std::vector<bool> in (levelDb.size(), false);
    if (sorted.empty())
        return in;

    const auto middle = sorted.begin() + (std::ptrdiff_t) (sorted.size() / 2);
    std::nth_element (sorted.begin(), middle, sorted.end());
    const auto median = *middle;
    // A steady tone has no louder half: then its frames at the median, all of them, count.
    const auto steady = std::none_of (levelDb.begin(), levelDb.end(), [median] (double l) { return l > median; });
    for (size_t i = 0; i < in.size(); ++i)
        in[i] = lifts ? levelDb[i] > floorDb && levelDb[i] <= median : levelDb[i] > median || (steady && levelDb[i] >= median);
    return in;
}

LearnSolver::LearnSolver (const std::vector<KeyFrame>& frames, const CaptureInfo& info, const LearnTask& t)
    : task (t), lifts (modelOf (t.engine) == Model::upward), channels (info.detectorChannels), low (t.minThresholdDb), high (t.maxThresholdDb)
{
    const auto n = (size_t) std::min (info.frames, (int) frames.size());

    std::vector<double> level (n);
    auto sounding = 0;
    for (size_t i = 0; i < n; ++i)
    {
        level[i] = levelOf (frames[i], channels);
        sounding += level[i] > soundingDb ? 1 : 0;
    }
    answer.soundingSeconds = (double) sounding / KeyCapture::framesPerSecond;
    if (answer.soundingSeconds < minSoundingSeconds)
    {
        finished = true;
        return;
    }

    counts = counted (level, lifts, task.params.floorDb);

    // Each frame as one sample at its peak and the rest at the level that keeps its mean square.
    key.assign ((size_t) channels, std::vector<double> (n * samplesPerFrame));
    for (size_t c = 0; c < key.size(); ++c)
        for (size_t i = 0; i < n; ++i)
        {
            const double peak = frames[i].peak[c], power = frames[i].meanSquare[c];
            const auto rest = std::sqrt (std::max (samplesPerFrame * power - peak * peak, 0.0) / (samplesPerFrame - 1));
            auto* x = key[c].data() + i * samplesPerFrame;
            std::fill (x, x + samplesPerFrame, std::min (rest, peak));
            x[samplesPerFrame / 2] = peak;
        }

    model = makeEngine (task.engine);
    model->prepare (replayRate);
    task.params.linked = layoutFor (info.key.stereo, channels).linked;
}

double LearnSolver::meanAt (double thresholdDb)
{
    if (model == nullptr)
        return 0.0;

    auto p = task.params;
    p.curve.thresholdDb = thresholdDb;
    model->reset();

    constexpr int block = 256;
    std::array<std::array<double, block>, maxDetectorChannels> out {};
    std::array<double*, maxDetectorChannels> reduction { out[0].data(), out[1].data() };

    // The key is read this far ahead of the audio, so each reduction belongs to a frame that much earlier.
    const auto ahead = std::round (task.lookaheadMs * 0.001 * replayRate);
    std::array<double, block> lookahead {};
    lookahead.fill (ahead);

    auto sum = 0.0;
    long count = 0;
    const auto n = (int) key[0].size();
    for (int at = 0; at < n; at += block)
    {
        KeyBlock k;
        k.numChannels = channels;
        k.numSamples = std::min (block, n - at);
        k.lookahead = lookahead.data();
        for (size_t c = 0; c < maxDetectorChannels; ++c)
            k.channels[c] = key[std::min (c, key.size() - 1)].data() + at;
        model->process (p, k, reduction.data());

        for (int i = 0; i < k.numSamples; ++i)
        {
            const auto frame = (at + i - (int) ahead) / samplesPerFrame;
            if (at + i < (int) ahead || ! counts[(size_t) frame])
                continue;
            const auto a = out[0][(size_t) i], b = channels == 2 ? out[1][(size_t) i] : a;
            sum += lifts ? -std::min (a, b) : std::max (a, b);
            ++count;
        }
    }
    return count > 0 ? sum / (double) count : 0.0;
}

bool LearnSolver::step()
{
    if (finished)
        return true;

    // A compressor does the most at the lowest Threshold, a lift at the highest.
    if (stage != Stage::search)
    {
        const auto most = stage == Stage::most;
        const auto mean = meanAt (most == lifts ? high : low);
        finished = most ? mean < task.targetDb + reachDb : mean > task.targetDb + reachDb;
        if (finished)
        {
            answer.outcome = most ? LearnOutcome::outOfReach : LearnOutcome::tooMuch;
            answer.reductionDb = mean;
        }
        stage = most ? Stage::least : Stage::search;
        return finished;
    }

    const auto middle = 0.5 * (low + high);
    const auto mean = meanAt (middle);
    ((mean > task.targetDb) == lifts ? high : low) = middle;
    answer = { LearnOutcome::solved, middle, mean, answer.soundingSeconds };
    finished = high - low <= resolutionDb;
    return finished;
}

LearnResult LearnSolver::solve()
{
    while (! step())
    {
    }
    return answer;
}

} // namespace basalt::dsp
