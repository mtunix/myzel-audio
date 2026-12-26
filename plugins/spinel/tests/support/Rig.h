#pragma once

#include "common/testing/ProcessorHelpers.h"
#include "plugin/Parameters.h"
#include "plugin/PluginProcessor.h"
#include "support/Singer.h"

#include <catch2/catch_test_macros.hpp>

#include <thread>

namespace spinel::testing
{

using namespace myzel::testing;

struct Transport final : juce::AudioPlayHead
{
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        info.setIsPlaying (playing);
        info.setTimeInSamples (position);
        return info;
    }
    std::int64_t position = 0;
    bool playing = false;
};

/** A song with a lead and a double, played as a host plays it. */
struct Song
{
    explicit Song (double seconds = 12.0, double sampleRate = 48000.0, unsigned seed = 3)
        : rate (sampleRate), length (seconds), line (makeLine (0.8, seconds - 0.8, seed)), loose (loosen (line, 0.09, seed + 1)),
          leadAudio (sing (line, seconds, rate)), dblAudio (sing (loose, seconds, rate, 0.35f))
    {
    }
    int samples() const { return static_cast<int> (leadAudio.size()); }

    double rate, length;
    std::vector<Syllable> line, loose;
    std::vector<float> leadAudio, dblAudio;
};

inline void prepare (SpinelProcessor& p, double rate, int channels = 2, int block = 512)
{
    const auto set = channels == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo();
    REQUIRE (p.setBusesLayout ({ { set }, { set } }));
    p.setRateAndBufferSizeDetails (rate, block);
    p.prepareToPlay (rate, block);
}

/** Plays audio through a processor from a song position; `audio` starts at song position 0. */
inline std::vector<float> playSong (SpinelProcessor& p, Transport& transport, const std::vector<float>& audio, std::int64_t from, int count,
                                const std::vector<int>& blocks = { 512 }, bool playing = true)
{
    p.setPlayHead (&transport);
    std::vector<float> out;
    juce::MidiBuffer midi;
    std::size_t k = 0;
    for (int done = 0; done < count;)
    {
        const auto n = std::min (blocks[k++ % blocks.size()], count - done);
        juce::AudioBuffer<float> buffer (p.getTotalNumInputChannels(), n);
        for (int c = 0; c < buffer.getNumChannels(); ++c)
            for (int i = 0; i < n; ++i)
            {
                const auto at = from + done + i;
                buffer.setSample (c, i, at >= 0 && at < std::ssize (audio) ? audio[static_cast<std::size_t> (at)] : 0.0f);
            }
        transport.position = from + done;
        transport.playing = playing;
        p.processBlock (buffer, midi);
        out.insert (out.end(), buffer.getReadPointer (0), buffer.getReadPointer (0) + n);
        done += n;
    }
    return out;
}

inline bool waitUntil (const std::function<bool()>& done, int milliseconds = 20000)
{
    const auto end = juce::Time::getMillisecondCounter() + static_cast<juce::uint32> (milliseconds);
    while (! done())
    {
        if (juce::Time::getMillisecondCounter() > end)
            return false;
        std::this_thread::sleep_for (std::chrono::milliseconds (3));
    }
    return true;
}

/** Plays both tracks while the double learns, as fast as its worker keeps up. */
inline void learnSong (SpinelProcessor& lead, SpinelProcessor& dbl, const Song& song, std::int64_t from = 0, int count = -1, bool press = true)
{
    Transport transport;
    if (count < 0)
        count = song.samples();
    auto& engine = dbl.getEngine();
    REQUIRE (waitUntil ([&] { return engine.followedLead() == lead.getLinkId(); }));
    if (press)
        engine.learn (true);
    REQUIRE (waitUntil ([&] { return engine.status() == learn::Status::armed; }));

    const auto chunk = static_cast<int> (song.rate);
    for (int done = 0; done < count; done += chunk)
    {
        const auto n = std::min (chunk, count - done);
        playSong (dbl, transport, song.dblAudio, from + done, n);
        playSong (lead, transport, song.leadAudio, from + done, n);
        REQUIRE (waitUntil ([&] { return ! learn::isLearning (engine.status()) || engine.secondsHeard() > (done + n) / song.rate - 1.0; }));
    }
    playSong (dbl, transport, song.dblAudio, 0, 512, { 512 }, false);
    REQUIRE (waitUntil ([&] { return ! learn::isLearning (engine.status()); }));
    REQUIRE (engine.waitForPlan (20000));
}

/** When each syllable is heard, against when it should be: the shift that fits its own audio best, seconds late. */
inline std::vector<double> lateness (const std::vector<float>& out, int latency, const Song& song)
{
    std::vector<double> result;
    for (std::size_t s = 0; s < song.line.size(); ++s)
    {
        // The syllable's first 90 ms in the double's audio, sought around the lead's place in the output.
        const auto from = static_cast<long> (song.loose[s].start * song.rate), want = static_cast<long> (song.line[s].start * song.rate) + latency;
        const auto n = static_cast<long> (0.09 * song.rate), reach = static_cast<long> (0.13 * song.rate);
        double best = -1.0;
        long bestAt = 0;
        for (long shift = -reach; shift <= reach; shift += 8)
        {
            double xy = 0.0, xx = 1.0e-9, yy = 1.0e-9;
            for (long i = 0; i < n; i += 3)
            {
                const auto a = from + i, b = want + shift + i;
                if (a < 0 || b < 0 || a >= std::ssize (song.dblAudio) || b >= std::ssize (out))
                    continue;
                const double x = song.dblAudio[static_cast<std::size_t> (a)], y = out[static_cast<std::size_t> (b)];
                xy += x * y;
                xx += x * x;
                yy += y * y;
            }
            if (const auto v = xy / std::sqrt (xx * yy); v > best)
            {
                best = v;
                bestAt = shift;
            }
        }
        result.push_back (static_cast<double> (bestAt) / song.rate);
    }
    return result;
}

inline double shareWithin (const std::vector<double>& late, double seconds)
{
    return static_cast<double> (std::count_if (late.begin(), late.end(), [=] (double t) { return std::abs (t) <= seconds; })) / static_cast<double> (late.size());
}

} // namespace spinel::testing
