#pragma once

#include "common/link/SharedMemory.h"
#include "dsp/learn/Status.h"
#include "dsp/link/Endpoints.h"
#include "plugin/Parameters.h"
#include "plugin/PluginProcessor.h"
#include "support/Singer.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace spinel::tools
{

/** The tool maps a segment of its own, so it never meets a host the user has open. */
struct PrivateSegment
{
    PrivateSegment() { link::setSegmentNameOverride (name); }
    ~PrivateSegment() { myzel::link::SharedMemory::unlink (name); }

#if defined(_WIN32)
    std::string name = "Local\\MyzelSpinelUi-" + std::to_string (myzel::link::currentProcessId());
#else
    std::string name = "/spinel-ui-" + std::to_string (myzel::link::currentProcessId());
#endif
};

inline void setBypass (SpinelProcessor& p, bool on)
{
    p.getState().getParameter (params::bypass)->setValueNotifyingHost (on ? 1.0f : 0.0f);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (20);     // a stopped lead tells its doubles from there
}

struct PlayHead final : juce::AudioPlayHead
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

/** A lead and its doubles as a host runs them, singing the same line. */
struct Bench
{
    static constexpr double rate = 48000.0;
    static constexpr int block = 512;
    const double seconds;

    explicit Bench (int numDoubles = 1, double length = 12.0)
        : seconds (length), line (testing::makeLine (0.8, seconds - 0.8, 3)), leadAudio (testing::sing (line, seconds, rate))
    {
        lead = add ("Lead vocal");
        static constexpr const char* names[] { "Double left", "Double right", "Harmony high", "Harmony low", "Whisper", "Shout" };
        for (int i = 0; i < numDoubles; ++i)
        {
            doubles.push_back (add (names[i % 6]));
            audio.push_back (testing::sing (testing::loosen (line, 0.09, 4u + static_cast<unsigned> (i)), seconds, rate, 0.35f));
        }
    }
    ~Bench()
    {
        doubles.clear();
        lead.reset();
    }

    SpinelProcessor& dbl (int i = 0) { return *doubles[static_cast<std::size_t> (i)]; }

    static bool waitFor (const std::function<bool()>& done, int milliseconds = 20000)
    {
        const auto end = juce::Time::getMillisecondCounter() + static_cast<juce::uint32> (milliseconds);
        while (! done())
        {
            if (juce::Time::getMillisecondCounter() > end)
                return false;
            juce::Thread::sleep (3);
        }
        return true;
    }

    /** Plays every track over a stretch of the song. */
    void play (double from, double to, bool withLead = true)
    {
        const auto first = static_cast<std::int64_t> (from * rate), last = static_cast<std::int64_t> (to * rate);
        for (auto at = first; at < last; at += block)
        {
            const auto n = static_cast<int> (std::min<std::int64_t> (block, last - at));
            if (withLead)
                run (*lead, leadAudio, at, n, true);
            for (std::size_t i = 0; i < doubles.size(); ++i)
                run (*doubles[i], audio[i], at, n, true);
        }
    }
    /** The whole song, slowly enough for the workers to hear all of it, then stopped. */
    void playSlowly()
    {
        for (auto s = 0.0; s < seconds; s += 1.0)
        {
            play (s, s + 1.0);
            juce::Thread::sleep (90);
        }
        stop();
        juce::Thread::sleep (200);
    }
    void stop()
    {
        run (*lead, leadAudio, 0, block, false);
        for (std::size_t i = 0; i < doubles.size(); ++i)
            run (*doubles[i], audio[i], 0, block, false);
    }

    bool linked()
    {
        return waitFor ([&] { return std::all_of (doubles.begin(), doubles.end(), [&] (auto& d) { return d->getEngine().followedLead() == lead->getLinkId(); }); });
    }

    /** One double, or every one, learns the whole song. */
    bool learn (int only = -1)
    {
        const auto each = [&] (auto&& ok) { for (int i = 0; i < static_cast<int> (doubles.size()); ++i) if ((only < 0 || i == only) && ! waitFor ([&] { return ok (dbl (i).getEngine()); })) return false; return true; };
        if (! linked())
            return false;
        for (int i = 0; i < static_cast<int> (doubles.size()); ++i)
            if (only < 0 || i == only)
                dbl (i).getEngine().learn (true);
        if (! each ([] (Engine& e) { return e.status() == learn::Status::armed; }))
            return false;
        for (auto s = 0.0; s < seconds; s += 1.0)
        {
            play (s, s + 1.0);
            each ([&] (Engine& e) { return e.secondsHeard() > s - 0.5; });
        }
        stop();
        return each ([] (Engine& e) { return ! learn::isLearning (e.status()); }) && each ([] (Engine& e) { return e.waitForPlan (20000); });
    }

    std::vector<testing::Syllable> line;
    std::vector<float> leadAudio;
    std::vector<std::vector<float>> audio;
    std::unique_ptr<SpinelProcessor> lead;
    std::vector<std::unique_ptr<SpinelProcessor>> doubles;

private:
    std::unique_ptr<SpinelProcessor> add (const char* name)
    {
        auto p = std::make_unique<SpinelProcessor>();
        p->setUserName (name);
        p->setRateAndBufferSizeDetails (rate, block);
        p->prepareToPlay (rate, block);
        p->setPlayHead (&head);
        return p;
    }

    void run (SpinelProcessor& p, const std::vector<float>& from, std::int64_t at, int count, bool playing)
    {
        juce::AudioBuffer<float> buffer (2, count);
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < count; ++i)
                buffer.setSample (c, i, playing && at + i < std::ssize (from) ? from[static_cast<std::size_t> (at + i)] : 0.0f);
        head.position = at;
        head.playing = playing;
        p.processBlock (buffer, midi);
    }

    PlayHead head;
    juce::MidiBuffer midi;
};

} // namespace spinel::tools
