#include "dsp/stream/PlaneDecoder.h"

#include <algorithm>

namespace agate::stream
{

PlaneDecoder::PlaneDecoder (int maxRunFrames) : maxFrames (std::max (1, maxRunFrames))
{
    // E[first − margin, first + n + margin), plus the block slack computeOdd() reads past n.
    const auto stagingSize = (size_t) (halfBand::roundUp (maxFrames) + DecodeCarry::frames);
    for (int c = 0; c < 2; ++c)
    {
        staging[(size_t) c].assign (stagingSize, 0.0f);
        oddOut[(size_t) c].assign ((size_t) halfBand::roundUp (maxFrames), 0.0f);
    }
}

bool PlaneDecoder::decode (FrameReader& reader, int channels, std::int64_t first, int n, int direction, DecodeCarry& carry)
{
    constexpr int carryFrames = DecodeCarry::frames;

    n = std::clamp (n, 0, maxFrames);
    const auto stagingFirst = first - halfBand::margin;
    const auto stagingFrames = n + carryFrames;

    std::array<float*, 2> dest {};
    auto readInto = [&] (int offset, std::int64_t from, int count)
    {
        for (int c = 0; c < channels; ++c)
            dest[(size_t) c] = staging[(size_t) c].data() + offset;
        return count <= 0 || readFrames (reader, dest.data(), channels, from, count);
    };

    auto ok = false;
    if (carry.valid && carry.first == stagingFirst)
    {
        for (int c = 0; c < channels; ++c)
            std::copy (carry.e[(size_t) c].begin(), carry.e[(size_t) c].end(), staging[(size_t) c].begin());
        ok = readInto (carryFrames, stagingFirst + carryFrames, stagingFrames - carryFrames);
    }
    else if (carry.valid && carry.first == stagingFirst + n)
    {
        for (int c = 0; c < channels; ++c)
            std::copy (carry.e[(size_t) c].begin(), carry.e[(size_t) c].end(), staging[(size_t) c].begin() + n);
        ok = readInto (0, stagingFirst, n);
    }
    else
    {
        ok = readInto (0, stagingFirst, stagingFrames);
    }

    carry.valid = false;
    if (! ok)
        return false;

    // The slack past the run feeds only outputs nobody reads; zeros keep it free of denormals.
    for (int c = 0; c < channels; ++c)
    {
        auto& s = staging[(size_t) c];
        std::fill (s.begin() + stagingFrames, s.end(), 0.0f);
        halfBand::computeOdd (s.data() + halfBand::margin, oddOut[(size_t) c].data(), n);
    }

    const auto keepFrom = direction >= 0 ? n : 0;
    for (int c = 0; c < channels; ++c)
        std::copy_n (staging[(size_t) c].begin() + keepFrom, carryFrames, carry.e[(size_t) c].begin());
    carry.first = stagingFirst + keepFrom;
    carry.valid = true;
    return true;
}

} // namespace agate::stream
