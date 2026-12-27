#include "dsp/match/Evidence.h"

#include "dsp/net/Net.h"

#include <cmath>
#include <thread>

namespace spinel::match
{

namespace
{
    constexpr int trainedReach = 100;           // frames: likelihoods are among the shifts it was trained to tell apart
    constexpr float mostFromNet = 6.0f;
    constexpr float unknown = 5.3f;             // log (2 * trainedReach + 1): every shift alike
    constexpr float perTenDb = 4.0f, freeDb = 6.0f, quietest = -45.0f, loudest = -15.0f;

    /** Levels against the take's peak, limited to what tells sound from silence. */
    std::vector<float> limited (const std::vector<float>& levels)
    {
        auto out = levels;
        const auto peak = levels.empty() ? 0.0f : *std::max_element (levels.begin(), levels.end());
        for (auto& v : out)
            v = std::clamp (v - peak, quietest, loudest);
        return out;
    }

    float likeness (const float* a, const float* b, int size)
    {
        constexpr int lanes = 8;
        float sums[lanes] {};
        int k = 0;
        for (; k + lanes <= size; k += lanes)
            for (int l = 0; l < lanes; ++l)
                sums[l] += a[k + l] * b[k + l];
        auto sum = 0.0f;
        for (; k < size; ++k)
            sum += a[k] * b[k];
        for (const auto v : sums)
            sum += v;
        return sum / std::sqrt (static_cast<float> (size));
    }

    /** Log of a sum of exponentials, as they come. */
    struct LogSum
    {
        float top = -1.0e9f;
        double sum = 0.0;
        void add (float v)
        {
            if (v > top)
            {
                sum *= std::exp (static_cast<double> (top) - v);
                top = v;
            }
            sum += std::exp (static_cast<double> (v) - top);
        }
        float value() const { return sum > 0.0 ? top + static_cast<float> (std::log (sum)) : 0.0f; }
    };
}

Evidence::Evidence (const analysis::TakeAnalysis& lead, const analysis::TakeAnalysis& dbl, int rangeFrames)
    : count (lead.numFrames()), reach (std::clamp (rangeFrames, 1, trainedReach)),
      cells (static_cast<std::size_t> (count) * static_cast<std::size_t> (2 * reach + 1))
{
    const auto& net = net::Net::shipped();
    // Nearly all of the time goes here, so the takes are heard side by side.
    net::Vectors a;
    std::thread other ([&] { a = net.run (net::prepared (lead.bands())); });
    const auto b = net.run (net::prepared (dbl.bands()));
    other.join();
    const auto dblFrames = dbl.numFrames();
    const auto leadLevel = limited (lead.windowLevelsDb()), dblLevel = limited (dbl.windowLevelsDb());

    // How likely a shift is, among all of the lead's frame and among all of the double's: half of each. A double's
    // frame is met by lead frames up to `trainedReach` after it, so the products wait in a ring until those are in.
    constexpr int width = 2 * trainedReach + 1;
    std::vector<float> ring (static_cast<std::size_t> (width) * static_cast<std::size_t> (width));
    const auto product = [&] (int i, int shift) -> float& { return ring[static_cast<std::size_t> (i % width) * width + static_cast<std::size_t> (shift + trainedReach)]; };
    std::vector<float> ofLead (static_cast<std::size_t> (count));
    std::vector<LogSum> ofDouble (static_cast<std::size_t> (dblFrames));

    const auto finish = [&] (int i)
    {
        const auto x = static_cast<std::size_t> (i);
        for (int s = -reach; s <= reach; ++s)
        {
            const auto j = i + s;
            const auto inside = j >= 0 && j < dblFrames;
            auto cost = unknown;
            if (inside)
                cost = std::clamp (0.5f * (ofLead[x] + ofDouble[static_cast<std::size_t> (j)].value()) - product (i, s), 0.0f, mostFromNet);
            // Outside its recording the double is silent.
            const auto apart = std::abs (leadLevel[x] - (inside ? dblLevel[static_cast<std::size_t> (j)] : quietest));
            cost += perTenDb * std::max (0.0f, apart - freeDb) / 10.0f;
            cells[cell (i, s)] = static_cast<std::uint8_t> (std::lround (std::min (255.0f, cost * perNat)));
        }
    };
    for (int i = 0; i < count + width - 1; ++i)
    {
        if (i < count)
        {
            LogSum sum;
            for (int s = std::max (-trainedReach, -i); s <= trainedReach && i + s < dblFrames; ++s)
            {
                const auto v = likeness (a.at (i), b.at (i + s), a.size);
                product (i, s) = v;
                sum.add (v);
                ofDouble[static_cast<std::size_t> (i + s)].add (v);
            }
            ofLead[static_cast<std::size_t> (i)] = sum.value();
        }
        if (const auto ready = i - (width - 1); ready >= 0)
            finish (ready);
    }
}

} // namespace spinel::match
