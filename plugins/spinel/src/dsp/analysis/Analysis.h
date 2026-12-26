#pragma once

#include <array>
#include <cstdint>
#include <memory>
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

inline constexpr std::size_t numLags = 3;

/** Where a take can be cut and rejoined unheard (NOTES.md, Splices). A lag L at frame k says the
    audio from there on repeats L samples later, as well as `match` says. */
struct SpliceFrame
{
    std::array<std::uint16_t, numLags> lag {};      // samples: about 2.5 … 8 ms, 8 … 20 ms, 20 … 40 ms
    std::array<std::uint8_t, numLags> match {};     // correlation, 0 … 255
    std::uint8_t level = 0;                         // dBFS + 100, 0 … 100
    std::uint8_t change = 0;                        // how much the level changes here, 0 … 255
    std::uint8_t noise = 0;                         // 255 in an s or a breath, where no lag can match and none needs to
};

/** The voices a double is analysed in: the bands moved down or up, as another singer's formants are. */
inline constexpr std::array<double, 5> voices { 0.84, 0.92, 1.0, 1.09, 1.19 };
inline constexpr int numBands = 26;             // wide enough at the bottom to blur a voice's harmonics together

/**
    Analyses a take as it is played, keeping only the last 0.2 s of its audio. push() the audio in any
    blocks, then finish() once. The result depends on the audio only, never on the blocks.
*/
class TakeAnalysis
{
public:
    enum class Kind { lead, dbl };      // a double also gets the other voices and the splice frames

    TakeAnalysis (double sampleRate, Kind);
    ~TakeAnalysis();

    void push (const float* audio, int numSamples);
    void finish();

    std::int64_t numSamples() const noexcept { return received; }
    int numFrames() const noexcept;
    /** After finish(). A lead has one voice, its own. */
    Features features (std::size_t voice) const;
    std::size_t numVoices() const noexcept { return logBands.size(); }
    const std::vector<SpliceFrame>& spliceFrames() const noexcept { return splices; }
    /** The level alone, dBFS + 100. */
    std::vector<std::uint8_t> levels() const;

private:
    struct Tables;

    float sampleAt (std::int64_t position) const noexcept;
    void run (bool last);
    void featureFrame (int frame);
    void spliceFrame (int frame);

    double sampleRate;
    Kind kind;
    std::unique_ptr<Tables> tables;
    std::vector<float> recent;                  // the audio from `recentStart` on
    std::int64_t recentStart = 0, received = 0;
    std::vector<std::vector<std::array<float, numBands>>> logBands;     // per voice, per frame
    std::vector<float> windowLevels;
    std::vector<double> centreLevels;
    std::vector<SpliceFrame> splices;
    bool finished = false;
};

/** The level of a splice frame from the mean power of the 10 ms around it: what the player compares
    a live double with (play/Player.h). */
double spliceLevelDb (double meanPower) noexcept;

/** The first sample of frame k's hop, and its centre. */
inline std::int64_t frameCentre (std::int64_t frame, double sampleRate) noexcept
{
    return static_cast<std::int64_t> (static_cast<double> (frame) * sampleRate / framesPerSecond + 0.5);
}

} // namespace spinel::analysis
