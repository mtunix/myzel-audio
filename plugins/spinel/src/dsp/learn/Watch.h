#pragma once

#include "dsp/edit/Plan.h"

#include <array>
#include <cstdint>
#include <vector>

namespace spinel::learn
{

/**
    Compares a track with what was learned from it while it plays, and remembers where they differ until that part
    is heard again (NOTES.md, Watching). By level alone, so it needs no audio of the learned take. The worker's.
*/
class Watch
{
public:
    /** The levels a stretch was learned with: dBFS + 100 every 5 ms from `start`, seconds of the song. */
    struct Stretch
    {
        double start = 0.0;
        std::vector<std::uint8_t> levels;
    };

    /** What is known about a part stays where the new stretches hold the same levels. */
    void setLearned (std::vector<Stretch>);

    /** Audio by song position; a gap or a jump ends the run. */
    void hear (double sampleRate, std::int64_t position, const float* audio, int numSamples);
    /** Nothing follows what was heard last: judges it by what there is. */
    void endRun();

    /** Where the track is not the one that was learned, seconds of the song, in order. */
    const std::vector<edit::Protected>& changed() const noexcept { return spans; }

private:
    /** Sums for the correlation of how two level curves rise and fall. */
    struct Agreement
    {
        float both = 0.0f, live = 0.0f, learned = 0.0f;
    };
    struct Block
    {
        float off = -1.0f;      // how far the levels are apart, dB; negative before it was heard
        bool moved = false;     // the same recording, earlier or later
        bool other = false;     // the seconds around it move like another take's
        std::array<Agreement, 5> agreement {};      // the live levels up to 2 frames earlier or later
        int sounding = 0;       // frames that count
    };
    struct Part
    {
        Stretch learned;
        std::vector<Block> blocks;
    };

    void enter (std::int64_t position);
    void judgeUpTo (int frame);
    void judge (Part&, int block);
    void compareMovement (const Part&, int block, Block&) const;
    static void findOtherTakes (Part&, int from, int to);
    void findSpans();

    std::vector<Part> parts;
    std::vector<edit::Protected> spans;

    // The run being heard: which part, and its levels from frame `first` on.
    double rate = 0.0;
    std::int64_t expected = 0, partStart = 0, hopEnd = 0;
    bool running = false;
    int part = -1, frame = 0, first = 0, nextBlock = 0;
    std::vector<std::uint8_t> live;
    double energy = 0.0, energyBefore = 0.0;
    int samples = 0, samplesBefore = 0;
};

} // namespace spinel::learn
