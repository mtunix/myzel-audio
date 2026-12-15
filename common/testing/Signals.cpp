#include "common/testing/Signals.h"

#include "common/testing/Gates.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>

namespace myzel::testing::gates
{

static_assert (std::endian::native == std::endian::little, "golden files are read and written as little-endian float32");

namespace
{
    constexpr double tiny = 1.0e-30;

    template <typename T>
    double thirdDifference (std::span<const T> x, std::int64_t i)
    {
        const auto at = [x] (std::int64_t k) { return x[(size_t) k]; };
        return (double) at (i) - 3.0 * at (i - 1) + 3.0 * at (i - 2) - (double) at (i - 3);
    }

    template <typename T>
    double rmsOver (std::span<const T> x, std::int64_t from, std::int64_t to)
    {
        auto sum = 0.0;
        for (auto i = from; i < to; ++i)
            sum += (double) x[(size_t) i] * x[(size_t) i];
        return to > from ? std::sqrt (sum / (double) (to - from)) : 0.0;
    }

    template <typename T>
    double crestDb (std::span<const T> x, std::int64_t from, std::int64_t to, std::optional<double> referenceRms)
    {
        const auto size = (std::int64_t) x.size();
        from = std::clamp<std::int64_t> (from, 0, size);
        to = std::clamp<std::int64_t> (to, from, size);
        if (to <= std::max<std::int64_t> (from, 3))
            return std::numeric_limits<double>::infinity();
        auto peak = 0.0;
        for (auto i = std::max<std::int64_t> (from, 3); i < to; ++i)
            peak = std::max (peak, std::abs (thirdDifference (x, i)));
        const auto rms = referenceRms.has_value() ? *referenceRms : rmsOver (x, from, to);
        return 20.0 * std::log10 (std::max (peak, tiny) / std::max (rms, tiny));
    }

    /** Δ³ over [from, to), 0 where it is undefined (before sample 3). */
    std::vector<double> thirdDifferences (std::span<const float> x, std::int64_t from, std::int64_t to)
    {
        std::vector<double> d ((size_t) (to - from), 0.0);
        for (auto i = std::max<std::int64_t> (from, 3); i < to; ++i)
            d[(size_t) (i - from)] = thirdDifference (x, i);
        return d;
    }

    std::string scaleName (GoldenScale s)
    {
        switch (s)
        {
            case GoldenScale::goldenEnergy: return "dB re the golden's energy";
            case GoldenScale::changedEnergy: return "dB re what the processing changed";
            case GoldenScale::worstSample: return "at the worst sample";
        }
        return {};
    }
}

double clickCrestDb (std::span<const float> x, std::int64_t from, std::int64_t to, std::optional<double> referenceRms)
{
    return crestDb (x, from, to, referenceRms);
}

double clickCrestDb (std::span<const double> x, std::int64_t from, std::int64_t to, std::optional<double> referenceRms)
{
    return crestDb (x, from, to, referenceRms);
}

double clickExcessDb (std::span<const float> y, std::span<const float> a, std::span<const float> b, std::int64_t from, std::int64_t to)
{
    constexpr std::int64_t reach = 2;
    constexpr double allowance = 2.0;
    const auto size = (std::int64_t) std::min ({ y.size(), a.size(), b.size() });
    from = std::clamp<std::int64_t> (from, 0, size);
    to = std::clamp<std::int64_t> (to, from, size);
    const auto dy = thirdDifferences (y, from, to), da = thirdDifferences (a, from, to), db = thirdDifferences (b, from, to);
    auto excess = 0.0;
    const auto count = to - from;
    for (std::int64_t i = 0; i < count; ++i)
    {
        auto steady = 0.0;
        for (auto j = std::max<std::int64_t> (0, i - reach); j <= std::min (count - 1, i + reach); ++j)
            steady = std::max ({ steady, std::abs (da[(size_t) j]), std::abs (db[(size_t) j]) });
        excess = std::max (excess, std::abs (dy[(size_t) i]) - allowance * steady);
    }
    return 20.0 * std::log10 (std::max (excess, tiny) / std::max (rmsOver (y, from, to), tiny));
}

bool goldenRecording (const std::string& plugin)
{
    const auto* value = std::getenv ((plugin + "_UPDATE_GOLDEN").c_str());
    return value != nullptr && *value != '\0' && std::string (value) != "0";
}

GoldenResult compareGolden (std::span<const float> out, const std::string& path, double limit, bool record, GoldenScale scale,
                            std::span<const float> reference)
{
    using Status = GoldenResult::Status;
    GoldenResult r;
    const auto bytes = out.size() * sizeof (float);

    if (record)
    {
        std::error_code ignored;
        std::filesystem::create_directories (std::filesystem::path (path).parent_path(), ignored);
        std::ofstream file (path, std::ios::binary | std::ios::trunc);
        file.write (reinterpret_cast<const char*> (out.data()), (std::streamsize) bytes);
        file.close();
        r.golden.assign (out.begin(), out.end());
        r.status = file ? Status::recorded : Status::unwritten;
        r.passed = r.status == Status::recorded;
        r.message = (r.passed ? "recorded " : "could not write ") + path + format (" (%zu samples)", out.size());
        return r;
    }

    std::ifstream file (path, std::ios::binary | std::ios::ate);
    if (! file)
    {
        r.message = "no golden file at " + path;
        return r;
    }
    const auto size = (std::uintmax_t) (std::streamoff) file.tellg();
    if (size != bytes)
    {
        r.status = Status::wrongLength;
        r.message = format ("%s holds %ju bytes, the render %zu samples (%zu bytes)", path.c_str(), size, out.size(), bytes);
        return r;
    }
    r.golden.resize (out.size());
    file.seekg (0);
    file.read (reinterpret_cast<char*> (r.golden.data()), (std::streamsize) bytes);
    if (! file)
    {
        r.status = Status::wrongLength;
        r.message = "could not read " + path;
        return r;
    }

    if (scale == GoldenScale::changedEnergy && reference.size() != out.size())
    {
        r.status = Status::unscaled;
        r.message = format ("%s: the reference holds %zu samples, the render %zu", path.c_str(), reference.size(), out.size());
        return r;
    }

    if (scale == GoldenScale::worstSample)
    {
        auto worst = 0.0;
        for (size_t i = 0; i < out.size(); ++i)
            worst = std::max (worst, std::abs ((double) out[i] - r.golden[i]));
        r.measured = worst;
    }
    else
    {
        double errorSq = 0.0, scaleSq = 0.0;
        for (size_t i = 0; i < out.size(); ++i)
        {
            const auto e = (double) out[i] - r.golden[i];
            const auto s = scale == GoldenScale::changedEnergy ? (double) reference[i] - r.golden[i] : (double) r.golden[i];
            errorSq += e * e;
            scaleSq += s * s;
        }
        if (! (scaleSq > 0.0))
        {
            r.status = Status::unscaled;
            r.message = path + ": nothing to compare against, the " + (scale == GoldenScale::changedEnergy ? "change" : "golden") + " is silent";
            return r;
        }
        r.measured = 10.0 * std::log10 ((errorSq + tiny) / (scaleSq + tiny));
    }

    r.status = Status::compared;
    r.passed = r.measured <= limit;
    r.message = format ("%s: %.6g %s, limit %.6g", path.c_str(), r.measured, scaleName (scale).c_str(), limit);
    return r;
}

} // namespace myzel::testing::gates
