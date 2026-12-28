#include "Demo.h"

namespace demo
{

namespace
{
    constexpr int blockSize = 32;            // automation granularity: events land on block boundaries
    constexpr double settleSeconds = 1.0;    // silence before the source, so parameter smoothing has finished

    struct Ramp
    {
        juce::RangedAudioParameter* param;
        double from, to;
        float start, end;
    };

    struct Event
    {
        double at;
        juce::var params;
    };
}

/** An audio effect: the source through a preset, parameters and their moves. */
juce::AudioBuffer<float> render (const juce::var&, const juce::var& version, const juce::AudioBuffer<float>& source, double sampleRate)
{
    DEMO_PROCESSOR processor;
    auto& state = processor.getState();

    processor.setNonRealtime (true);
    processor.setPlayConfigDetails (2, 2, sampleRate, blockSize);
    processor.prepareToPlay (sampleRate, blockSize);

    if (const auto preset = version["preset"].toString(); preset.isNotEmpty())
    {
        const auto& entries = processor.getPresets().getEntries();
        const auto it = std::find_if (entries.begin(), entries.end(), [&] (const auto& e) { return e.name == preset; });

        if (it == entries.end())
            fail ("no factory preset '" + preset + "'");

        processor.getPresets().load ((int) std::distance (entries.begin(), it));
    }

    applyParams (state, version["params"]);

    std::vector<Event> events;
    std::vector<Ramp> ramps;

    if (auto* list = version["events"].getArray())
        for (const auto& e : *list)
        {
            if (e.hasProperty ("ramp"))
            {
                auto& p = parameter (state, e["ramp"].toString());
                ramps.push_back ({ &p, (double) e["from"], (double) e["to"],
                                   p.convertTo0to1 ((float) (double) e["start"]), p.convertTo0to1 ((float) (double) e["end"]) });
            }
            else
            {
                events.push_back ({ (double) e["at"], e["params"] });
            }
        }

    const auto latency = processor.getLatencySamples();
    const auto settle = (int) (settleSeconds * sampleRate);
    const auto total = settle + latency + source.getNumSamples();

    juce::AudioBuffer<float> io (2, blockSize);
    juce::AudioBuffer<float> out (2, source.getNumSamples());
    juce::MidiBuffer midi;
    size_t nextEvent = 0;

    std::sort (events.begin(), events.end(), [] (const Event& a, const Event& b) { return a.at < b.at; });

    for (int pos = 0; pos < total; pos += blockSize)
    {
        const auto n = std::min (blockSize, total - pos);
        const auto t = (double) (pos - settle) / sampleRate;   // seconds into the source

        while (nextEvent < events.size() && events[nextEvent].at <= t)
            applyParams (state, events[nextEvent++].params);

        for (const auto& r : ramps)
            if (t >= r.from && t <= r.to + (double) blockSize / sampleRate)
            {
                const auto k = (float) juce::jlimit (0.0, 1.0, (t - r.from) / (r.to - r.from));
                r.param->setValueNotifyingHost (r.start + k * (r.end - r.start));
            }

        io.setSize (2, n, false, false, true);
        io.clear();

        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < n; ++i)
                if (const auto s = pos + i - settle; s >= 0 && s < source.getNumSamples())
                    io.setSample (ch, i, source.getSample (ch, s));

        processor.processBlock (io, midi);

        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < n; ++i)
                if (const auto s = pos + i - settle - latency; s >= 0 && s < out.getNumSamples())
                    out.setSample (ch, s, io.getSample (ch, i));
    }

    return out;
}

} // namespace demo
