#include "Demo.h"

#include <thread>

namespace demo
{

namespace
{
    constexpr int blockSize = 512;
    constexpr int timeoutMs = 30000;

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
        bool playing = true;
    };

    template <typename Condition>
    void waitFor (const char* what, Condition&& done)
    {
        const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) timeoutMs;

        while (! done())
        {
            if (juce::Time::getMillisecondCounter() > end)
                fail (juce::String ("timed out: ") + what);

            std::this_thread::sleep_for (std::chrono::milliseconds (3));
        }
    }

    /** One track: its instance, and its channel of the source. */
    struct Track
    {
        Track (const juce::AudioBuffer<float>& s, int c, double sampleRate) : source (s), channel (c)
        {
            const auto mono = juce::AudioChannelSet::mono();

            if (! processor.setBusesLayout ({ { mono }, { mono } }))
                fail ("no mono layout");

            processor.setRateAndBufferSizeDetails (sampleRate, blockSize);
            processor.prepareToPlay (sampleRate, blockSize);
            processor.setPlayHead (&transport);
        }

        ~Track() { processor.setPlayHead (nullptr); }

        /** Plays the song from `from`; `out`, if any, gets it with the latency taken out. */
        void play (int from, int count, juce::AudioBuffer<float>* out = nullptr, bool playing = true)
        {
            const auto latency = processor.getLatencySamples();
            juce::MidiBuffer midi;

            for (int pos = from; pos < from + count; pos += blockSize)
            {
                const auto n = std::min (blockSize, from + count - pos);
                juce::AudioBuffer<float> io (1, n);

                for (int i = 0; i < n; ++i)
                    io.setSample (0, i, pos + i < source.getNumSamples() ? source.getSample (channel, pos + i) : 0.0f);

                transport.position = pos;
                transport.playing = playing;
                processor.processBlock (io, midi);

                for (int i = 0; out != nullptr && i < n; ++i)
                    if (const auto s = pos + i - latency; s >= 0 && s < out->getNumSamples())
                        out->setSample (channel, s, io.getSample (0, i));
            }
        }

        const juce::AudioBuffer<float>& source;
        const int channel;
        Transport transport;
        DEMO_PROCESSOR processor;
    };
}

/** The source's first channel on a lead, the others on doubles that Learn it; then all of them played and panned. */
juce::AudioBuffer<float> render (const juce::var& spec, const juce::var& version, const juce::AudioBuffer<float>& source, double sampleRate)
{
    std::vector<std::unique_ptr<Track>> tracks;

    for (int c = 0; c < source.getNumChannels(); ++c)
        tracks.push_back (std::make_unique<Track> (source, c, sampleRate));

    auto& lead = tracks.front()->processor;
    lead.setRole (spinel::Role::lead);

    for (size_t t = 1; t < tracks.size(); ++t)
    {
        auto& dbl = tracks[t]->processor;
        auto& engine = dbl.getEngine();
        dbl.setRole (spinel::Role::dbl);
        dbl.setChosenLead (lead.getLinkId());
        waitFor ("following the lead", [&] { return engine.followedLead() == lead.getLinkId(); });
        engine.learn (true);
        waitFor ("Learn", [&] { return engine.status() == spinel::learn::Status::armed; });
    }

    const auto length = source.getNumSamples();
    const auto second = juce::roundToInt (sampleRate);

    for (int pos = 0; pos < length; pos += second)
    {
        const auto n = std::min (second, length - pos);

        for (auto it = tracks.rbegin(); it != tracks.rend(); ++it)
            (*it)->play (pos, n);

        for (size_t t = 1; t < tracks.size(); ++t)
        {
            auto& engine = tracks[t]->processor.getEngine();
            waitFor ("hearing the song", [&] { return ! spinel::learn::isLearning (engine.status()) || engine.secondsHeard() > (pos + n) / sampleRate - 1.0; });
        }
    }

    for (size_t t = 1; t < tracks.size(); ++t)
    {
        auto& processor = tracks[t]->processor;
        auto& engine = processor.getEngine();
        tracks[t]->play (0, blockSize, nullptr, false);
        waitFor ("the end of Learn", [&] { return ! spinel::learn::isLearning (engine.status()); });
        applyParams (processor.getState(), version["params"]);

        if (! engine.waitForPlan (timeoutMs))
            fail ("timed out: the plan");
    }

    juce::AudioBuffer<float> played (source.getNumChannels(), length);
    juce::AudioBuffer<float> out (2, length);
    out.clear();

    for (const auto& track : tracks)
    {
        track->play (0, length + track->processor.getLatencySamples(), &played);

        if (track == tracks.front() && (bool) version["doublesOnly"])
            continue;

        const auto pan = (float) (double) spec["source"]["parts"][track->channel]["pan"];
        const auto angle = (pan + 1.0f) * juce::MathConstants<float>::pi / 4.0f;
        out.addFrom (0, 0, played, track->channel, 0, length, std::cos (angle));
        out.addFrom (1, 0, played, track->channel, 0, length, std::sin (angle));
    }

    return out;
}

} // namespace demo
