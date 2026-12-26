#pragma once

#include <array>
#include <cstdint>
#include <vector>

namespace spinel::analysis
{

/** Frames per second of every track below: 5 ms hops at any sample rate, frame k centred on k * 5 ms. */
inline constexpr int framesPerSecond = 200;
inline constexpr int numCoefficients = 12;

/** What the matcher compares: the shape of the spectrum (little pitch in it) and the level. */
struct Features
{
    std::vector<std::array<float, numCoefficients>> shape;  // c1 … c12, normalised over the take's sounding frames
    std::vector<float> levelDb;                             // dBFS, RMS over the window
    std::vector<float> onset;                               // how strongly a sound starts here, 0 … about 1
    int size() const noexcept { return static_cast<int> (levelDb.size()); }
};

/** Where a take can be cut and rejoined unheard (NOTES.md, Splices). A lag L at frame k says the
    audio from there on repeats L samples later, as well as `match` says. */
struct SpliceFrame
{
    std::uint16_t shortLag = 0, longLag = 0;        // samples: about 2.5 … 8 ms, 8 … 20 ms
    std::uint8_t shortMatch = 0, longMatch = 0;     // correlation, 0 … 255
    std::uint8_t level = 0;                         // dBFS + 100, 0 … 100
    std::uint8_t change = 0;                        // how much the level changes here, 0 … 255
    std::uint8_t noise = 0;                         // 255 in an s or a breath, where no lag can match and none needs to
};

/** `voice` moves the bands up (above 1) or down: another singer's formants sit elsewhere. */
Features computeFeatures (const float* audio, int numSamples, double sampleRate, double voice = 1.0);
std::vector<SpliceFrame> computeSpliceFrames (const float* audio, int numSamples, double sampleRate);

} // namespace spinel::analysis
