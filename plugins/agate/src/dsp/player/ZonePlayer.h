#pragma once

#include "dsp/player/Kernels.h"
#include "dsp/player/Player.h"

#include <array>
#include <cstdint>
#include <memory>

namespace agate::player
{

/**
    One voice's sample player (NOTES.md, The player). The zone runs in a timeline q that moves forward
    from `start` for a forward zone and maps to the file as p = start + end − 1 − q for a reversed
    one, so loops, fades and release to end are written once (NOTES.md, Reverse). Samples whose
    position needs no loop, fade or path crossfade are rendered in runs, one inner loop per path;
    the others one at a time. Both call the same reads, so a sample's value never depends on which.
*/
class ZonePlayer final : public SamplePlayer
{
public:
    enum class Path : std::uint8_t
    {
        linear2x,
        twoX,
        scaled
    };

    explicit ZonePlayer (const KernelSet&);

    void start (const StartParams&) noexcept override;
    void beginTick (double ratio) noexcept override;
    void setLoop (const LoopSpec&) noexcept override;
    void release() noexcept override;
    void render (float* const* out, int numSamples) noexcept override;

    bool finished() const noexcept override { return done; }
    int channels() const noexcept override { return numChannels; }
    Pos position() const noexcept override { return toFile (q); }
    std::int64_t framesAhead() const noexcept override;
    bool starved() const noexcept override { return hungry; }

    /** A start between frames, `fraction` past the whole start: the measurements' fractional phases (Gates 2, 3, 5). */
    void startAt (const StartParams&, Pos fraction) noexcept;

    Path path() const noexcept { return current; }
    bool crossfadingPath() const noexcept { return switching; }
    Pos increment() const noexcept { return inc; }
    bool looping() const noexcept { return inLoop; }
    int direction() const noexcept { return fileDirection(); }
    double stretch() const noexcept { return setup.stretch; }

    /** The loop in force, in file frames (after clamping); mode off when the voice does not loop. */
    LoopSpec loopInForce() const noexcept;

private:
    struct Loop
    {
        LoopMode mode = LoopMode::off;
        Pos ls = 0, le = 0, last = 0, length = 0, xfade = 0;   // in the timeline q
        LoopCrossfadeShape shape = LoopCrossfadeShape::equalGain;
        float correlation = 1.0f;
        std::int64_t spanFirst = 0, spanEnd = 0;               // the file frames its reads touch
    };

    /** One pass's seam: the wrap at `at` lands on `land`, crossfaded over the x before it (forward) or after it (reverse). */
    struct Seam
    {
        Pos at = 0, land = 0, x = 0;
        double invX = 0.0;
    };

    /**
        The seam buffer of a seam without a crossfade (NOTES.md, Loops, The seam buffer): both planes of
        the file as the voice meets it there, the frames before the seam joined to those it lands on,
        plane O remade across the join. Reads within `zone` of the seam take it, before the wrap and after.
    */
    struct Splice
    {
        bool active = false, wrapped = false;
        Pos at = 0, shift = 0;                  // the seam in the timeline; at − land, added to a position after the wrap
        stream::FrameRun run;                   // file frames [run.first, run.end) of the joined planes
    };

    static constexpr int spliceHalf = 2 * stream::padFrames + 64;

    struct SpliceFrames
    {
        std::array<std::array<float, 2 * spliceHalf>, 2> even {}, odd {};
    };

    static constexpr std::int64_t unlimited = std::int64_t (1) << 40;

    const KernelSet& kernels;
    stream::SampleView view;
    int numChannels = 1;
    Tier tier = Tier::standard;
    PlayRegion region;

    bool reversed = false;
    Pos qStart = 0, qEnd = 0, mirror = 0;
    Pos q = 0;
    int dir = 1;

    Pos inc = 0, step = 0, target = 0;
    int tickPhase = tickSamples;

    Path current = Path::twoX, previous = Path::twoX;
    bool switching = false;
    ScaledKernel::Setup setup;
    int reach = 8;

    Pos fadeInEnd = 0, fadeOutStart = 0;
    double invFadeIn = 0.0, invFadeOut = 0.0;

    Loop loop, pending;
    Seam seam;
    Splice splice;
    std::unique_ptr<SpliceFrames> spliceFrames;

    // What spliceFrames hold: the same seam on the same sample is not built again (an unmoved loop builds once).
    struct SpliceKey
    {
        std::int64_t join = 0, shift = 0;
        std::int64_t half = 0;
        bool beyondHigh = false;
        bool operator== (const SpliceKey&) const = default;
    };
    SpliceKey spliceBuilt;
    bool spliceHeld = false;
    bool inLoop = false, hasPending = false, leave = false;
    bool decided = false, crossWraps = true, adoptAtWrap = false;
    std::array<float, KernelSet::gainPoints + 2> correlatedGain {};
    float tableCorrelation = 2.0f;

    std::array<stream::FrameRun, 2> runs {};
    std::array<bool, 2> runValid {};

    bool done = true, hungry = false;

    Pos toFile (Pos t) const noexcept { return reversed ? mirror - t : t; }
    int fileDirection() const noexcept { return reversed ? -dir : dir; }

    Path choosePath (double ratio) const noexcept;
    int reachOf (Path) const noexcept;
    void updateReach() noexcept;

    bool latch (const LoopSpec&, Loop&) const noexcept;
    void adopt (const Loop&) noexcept;
    void adoptPending() noexcept;
    Pos firstEvent (const Loop&) const noexcept;
    Pos lead (const Loop&) const noexcept;
    Pos spliceZone() const noexcept;
    void buildSplice() noexcept;
    bool spliceRead (Pos t, Pos& p) const noexcept;

    bool decisionReached() const noexcept;
    void decide() noexcept;
    bool pastSeam() const noexcept;
    void wrap() noexcept;
    bool turnReached() const noexcept;
    void turn() noexcept;
    void normalise() noexcept;
    void settle() noexcept;
    void publishStream (double ratio) noexcept;

    bool window (int slot, std::int64_t frame) noexcept;
    template <bool stereo> void readPath (Path, const stream::FrameRun&, Pos p, float* v) const noexcept;
    void readAt (Pos t, int slot, float* v) noexcept;
    void crossfadeGains (double t, float& gOut, float& gIn) const noexcept;

    void finishRun (int samples) noexcept;
    int renderRun (float* const* out, int offset, int count) noexcept;
    void renderOne (float* const* out, int offset) noexcept;

    template <int fileDir, bool stereo, typename Read>
    int runLoop (float* const* out, int offset, int count, Pos stop, Read&& read) noexcept;
    template <int fileDir>
    int runCopy (float* const* out, int offset, int count, Pos stop) noexcept;
};

/** The kernels of one host rate and the players that read them. */
class ZonePlayerFactory final : public PlayerFactory
{
public:
    void prepare (double hostRate) override { kernels.prepare (hostRate); }
    std::unique_ptr<SamplePlayer> create() override { return std::make_unique<ZonePlayer> (kernels); }
    double switchRatio() const noexcept override { return kernels.switchRatio(); }

    const KernelSet& kernelSet() const noexcept { return kernels; }

private:
    KernelSet kernels;
};

} // namespace agate::player
