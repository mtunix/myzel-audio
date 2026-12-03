#pragma once

#include "dsp/stream/FrameReader.h"
#include "dsp/stream/HalfBand.h"

#include <array>
#include <cstdint>
#include <vector>

// The one way frames become planes (NOTES.md, Load 5): resident regions and ring chunks both go
// through decode(), so a streamed frame equals the resident one in both planes. Loader threads only.

namespace agate::stream
{

/**
    The plane-E frames one run of a stream shares with the next in its direction, so a stream reads
    each frame of its file once. One per stream; the decoder's buffers are per worker.
*/
struct DecodeCarry
{
    static constexpr int frames = 2 * halfBand::margin;

    std::array<std::array<float, frames>, 2> e {};
    std::int64_t first = 0;                 // e holds E[first, first + frames)
    bool valid = false;

    void reset() noexcept { valid = false; }
};

class PlaneDecoder
{
public:
    /** Allocates for runs of up to maxFrames. */
    explicit PlaneDecoder (int maxFrames);

    /**
        Planes E and O of frames [first, first + n), n ≤ capacity(), read through the reader with
        halfBand::margin frames on each side, the side shared with the run before it taken from the
        carry. False when the file failed (the carry is then invalid).
    */
    bool decode (FrameReader&, int channels, std::int64_t first, int n, int direction, DecodeCarry&);

    const float* even (int channel) const noexcept { return staging[(size_t) channel].data() + halfBand::margin; }
    const float* odd (int channel) const noexcept { return oddOut[(size_t) channel].data(); }

    int capacity() const noexcept { return maxFrames; }

private:
    int maxFrames = 0;
    std::array<std::vector<float>, 2> staging, oddOut;
};

} // namespace agate::stream
