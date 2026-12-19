#pragma once

#include "dsp/flex/Flex.h"

#include <array>
#include <cstdint>
#include <limits>

// The unrolled zone timeline a Flex voice's stretcher reads (NOTES.md, Reading the source): the
// frames in the order a plain voice at Speed 1 would pass them, loops unrolled with their
// crossfades, reversal and fades applied, so the stretcher only ever moves forward.

namespace agate::flex
{

/**
    Unrolled frame u ≥ 0 is the zone's u-th frame in playing order. The timeline is a chain of
    pieces, each a straight run of the zone's timeline q (q from the zone's start, mirrored for a
    reversed zone as the player mirrors it, ../player/NOTES.md, Reverse) whose last frames may blend
    into its landing (a loop's crossfade). Pieces are made once, in order, and kept while a read can
    still reach them; a release or a loop change remakes the first kept piece whose landing no read
    has reached and drops those after it, so a frame a grain has read is never rewritten.
    Audio thread; nothing allocates.
*/
class Timeline
{
public:
    static constexpr std::int64_t unknown = std::numeric_limits<std::int64_t>::max();

    void start (const player::PlayRegion&, std::int64_t offset) noexcept;

    struct ReadResult
    {
        int muteHead = 0, muteTail = 0;         // zeros before frame 0 and after the end
        std::int64_t lowest = 0, highest = 0;   // the file frames read (lowest > highest: none)
        Want want;                              // when the read failed: the frames it waits for
    };

    /**
        Frames [u, u + n) into dst[c][0 … n), c < channels: before frame 0 and after the end as zeros.
        False, with result.want set, when a frame is not readable in `source` now. A read never starts
        before the last one's start.
    */
    bool read (const stream::SampleView& source, std::int64_t u, int n, const std::array<float*, 2>& dst, int channels,
               ReadResult& result) noexcept;

    /** The note's release: with play to end, the loop is left at the first landing no read has reached. */
    void release() noexcept;

    /** A new loop (zone frames), taken at the first landing no read has reached. */
    void setLoop (const player::LoopSpec&) noexcept;

    /** The unrolled frame where the zone ends, once the timeline has made it; `unknown` before. */
    std::int64_t end() const noexcept { return endU; }

    /** The file frame of unrolled frame u, for u among the kept pieces (else the nearest kept frame's). */
    std::int64_t fileFrame (std::int64_t u) const noexcept;

    /** Pieces kept at most; a loop shorter than a read's width over this many passes is remade, not kept (NOTES.md). */
    static constexpr int maxPieces = 256;

private:
    struct Loop
    {
        player::LoopMode mode = player::LoopMode::off;
        std::int64_t ls = 0, le = 0, x = 0;     // in q
        player::LoopCrossfadeShape shape = player::LoopCrossfadeShape::equalGain;
        float correlation = 1.0f;

        bool operator== (const Loop&) const = default;
    };

    /** What comes after a piece. */
    enum class Next : std::uint8_t
    {
        end,
        runUp,              // from nextQ (the start, or where a changed loop's mode begins) to the loop or the end
        forwardPass,        // forward loop: a pass from ls to le
        backwardPass,       // reverse loop, or alternate on its way down: from nextQ down to ls
        upPass              // alternate on its way up: from ls + 1 to le − 1
    };

    /** Everything that decides the pieces from here on. */
    struct Generator
    {
        Loop loop;
        Next next = Next::end;
        std::int64_t nextQ = 0;
        bool leave = false;                     // play to end after a release: at the first piece that can leave
        bool moving = false;                    // a new loop: the next landing lands on it
        Loop moved;
    };

    /** A straight run: q = q0 + dir·k for k in [0, n); its last x frames blend towards q + partner. */
    struct Piece
    {
        std::int64_t u0 = 0, n = 0;
        std::int64_t q0 = 0;
        int dir = 1;
        std::int64_t x = 0, partner = 0;
        player::LoopCrossfadeShape shape = player::LoopCrossfadeShape::equalGain;
        float correlation = 1.0f;
        bool silent = false;                    // past the zone's end
        Generator before;                       // the state it was made from
    };

    player::PlayRegion region;
    bool reversed = false;
    std::int64_t qStart = 0, qEnd = 0;          // the zone, in q
    std::int64_t fadeInEnd = 0, fadeOutStart = 0;
    double invFadeIn = 0.0, invFadeOut = 0.0;

    std::array<Piece, maxPieces> pieces {};     // a ring: [first, first + count)
    int first = 0, count = 0;
    Generator after;                            // the state after the last kept piece
    std::int64_t readStart = 0, readEnd = 0;    // the last read's start; the furthest any read reached
    std::int64_t endU = unknown;

    Piece& at (int i) noexcept { return pieces[(size_t) ((first + i) % maxPieces)]; }
    const Piece& at (int i) const noexcept { return pieces[(size_t) ((first + i) % maxPieces)]; }

    std::int64_t fileOf (std::int64_t q) const noexcept { return reversed ? region.start + region.end - 1 - q : q; }
    Loop toQ (const player::LoopSpec&) const noexcept;

    /** The piece that starts at u0, made from g, which it advances. */
    Piece make (std::int64_t u0, Generator& g) const noexcept;
    Piece runToEnd (std::int64_t u0, std::int64_t q0, int dir, Generator& g) const noexcept;
    Piece forwardRun (std::int64_t u0, std::int64_t q0, Generator& g, bool canLeave) const noexcept;
    Piece takeNewMode (std::int64_t u0, std::int64_t q, Generator& g) const noexcept;

    /** The u of the first frame of a piece's landing: its crossfade, or its end without one. */
    static std::int64_t landing (const Piece& p) noexcept { return p.u0 + p.n - std::min (p.x, p.n); }

    /** Applies a change to the first kept piece whose landing no read has reached, or to what follows them. */
    template <typename Change>
    void change (Change&&) noexcept;

    void keep (const Piece&) noexcept;
    float gainAt (std::int64_t q) const noexcept;
};

} // namespace agate::flex
