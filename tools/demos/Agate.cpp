#include "Demo.h"

#include "formats/BrowserInfo.h"

namespace demo
{

namespace
{
    constexpr int blockSize = 256;
    constexpr int loadTimeoutMs = 60000;

    juce::MidiBuffer phrase (const juce::var& spec, double sampleRate)
    {
        const auto beat = 60.0 / (double) spec["bpm"] * sampleRate;
        juce::MidiBuffer midi;

        for (const auto& note : *spec["notes"].getArray())
        {
            const int key = note[0];
            const double start = note[1], length = note[2];
            midi.addEvent (juce::MidiMessage::noteOn (1, key, (juce::uint8) (int) note[3]), juce::roundToInt (start * beat));
            midi.addEvent (juce::MidiMessage::noteOff (1, key), juce::roundToInt ((start + length) * beat) - 1);
        }

        return midi;
    }

    void load (DEMO_PROCESSOR& processor, const juce::File& pack, const juce::String& name)
    {
        const auto info = agate::formats::browser::readInfo (pack);
        const auto it = std::find_if (info.presets.begin(), info.presets.end(), [&] (const auto& p) { return p.name == name; });

        if (it == info.presets.end())
            fail ("no instrument '" + name + "' in " + pack.getFullPathName());

        processor.loadInstrumentFile (pack, it->item);
        auto& host = processor.getInstrumentHost();
        const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) loadTimeoutMs;

        do
        {
            juce::Thread::sleep (2);
            host.service();
        } while (! host.isSettled() && juce::Time::getMillisecondCounter() < end);

        if (! host.isSettled() || host.instrument().meta.name != name)
            fail ("could not load '" + name + "'");
    }
}

/** The spec's phrase, played by one instrument of a pack under the cache. */
juce::AudioBuffer<float> render (const juce::var& spec, const juce::var& version, const juce::AudioBuffer<float>& source, double sampleRate)
{
    DEMO_PROCESSOR processor;
    processor.setNonRealtime (true);
    processor.setRateAndBufferSizeDetails (sampleRate, blockSize);
    processor.prepareToPlay (sampleRate, blockSize);

    const auto cache = juce::SystemStats::getEnvironmentVariable ("MYZEL_CACHE", "~/.cache/myzel");
    load (processor, juce::File (cache).getChildFile (spec["pack"].toString()), version["instrument"].toString());
    applyParams (processor.getState(), version["params"]);

    const auto midi = phrase (spec, sampleRate);
    const auto latency = processor.getLatencySamples();
    const auto total = source.getNumSamples() + latency;
    const auto channels = std::max (processor.getTotalNumInputChannels(), processor.getTotalNumOutputChannels());

    juce::AudioBuffer<float> io (channels, blockSize);
    juce::AudioBuffer<float> out (2, source.getNumSamples());

    for (int pos = 0; pos < total; pos += blockSize)
    {
        const auto n = std::min (blockSize, total - pos);
        juce::MidiBuffer slice;
        slice.addEvents (midi, pos, n, -pos);
        io.setSize (channels, n, false, false, true);
        io.clear();
        processor.processBlock (io, slice);

        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < n; ++i)
                if (const auto s = pos + i - latency; s >= 0 && s < out.getNumSamples())
                    out.setSample (ch, s, io.getSample (ch, i));
    }

    return out;
}

} // namespace demo
