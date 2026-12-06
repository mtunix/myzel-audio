// Renders a plugin's demo versions offline through its real processor (tools/demos/README.md).
// Usage: <Name>Demo <spec.json> <source.wav> <out-dir>
// Writes <out-dir>/<index>.wav (32-bit float, the source's rate) for every version that is not dry.

#include DEMO_PROCESSOR_HEADER

#include <juce_audio_formats/juce_audio_formats.h>

#include <iostream>

namespace
{
    constexpr int blockSize = 32;            // automation granularity: events land on block boundaries
    constexpr double settleSeconds = 1.0;    // silence before the source, so parameter smoothing has finished

    [[noreturn]] void fail (const juce::String& message)
    {
        std::cerr << "error: " << message << std::endl;
        std::exit (1);
    }

    juce::RangedAudioParameter& parameter (juce::AudioProcessorValueTreeState& state, const juce::String& id)
    {
        if (auto* p = state.getParameter (id))
            return *p;

        fail ("no parameter '" + id + "'");
    }

    // Numbers are in the parameter's own units, strings go through its text parser ("Valve", "Removed").
    float normalised (juce::RangedAudioParameter& p, const juce::var& value)
    {
        if (value.isBool())
            return (bool) value ? 1.0f : 0.0f;

        if (value.isString())
        {
            const auto text = value.toString();

            if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (&p))
            {
                const auto index = choice->choices.indexOf (text, true);

                if (index < 0)
                    fail (p.getParameterID() + ": no choice '" + text + "'");

                return p.convertTo0to1 ((float) index);
            }

            return p.getValueForText (text);
        }

        return p.convertTo0to1 ((float) (double) value);
    }

    void applyParams (juce::AudioProcessorValueTreeState& state, const juce::var& params)
    {
        if (auto* object = params.getDynamicObject())
            for (const auto& [id, value] : object->getProperties())
            {
                auto& p = parameter (state, id.toString());
                p.setValueNotifyingHost (normalised (p, value));
            }
    }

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

    juce::AudioBuffer<float> readSource (const juce::File& file, double& sampleRate)
    {
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));

        if (reader == nullptr)
            fail ("cannot read " + file.getFullPathName());

        sampleRate = reader->sampleRate;
        juce::AudioBuffer<float> buffer (2, (int) reader->lengthInSamples);
        reader->read (&buffer, 0, buffer.getNumSamples(), 0, true, true);

        if (reader->numChannels == 1)
            buffer.copyFrom (1, 0, buffer, 0, 0, buffer.getNumSamples());

        return buffer;
    }

    void writeWav (const juce::File& file, const juce::AudioBuffer<float>& buffer, double sampleRate)
    {
        file.deleteFile();
        std::unique_ptr<juce::OutputStream> stream = file.createOutputStream();

        if (stream == nullptr)
            fail ("cannot write " + file.getFullPathName());

        const auto options = juce::AudioFormatWriterOptions()
                                 .withSampleRate (sampleRate)
                                 .withNumChannels (buffer.getNumChannels())
                                 .withBitsPerSample (32)
                                 .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint);
        juce::WavAudioFormat wav;
        auto writer = wav.createWriterFor (stream, options);

        if (writer == nullptr)
            fail ("cannot write " + file.getFullPathName());

        writer->writeFromAudioSampleBuffer (buffer, 0, buffer.getNumSamples());
    }

    juce::AudioBuffer<float> render (const juce::var& version, const juce::AudioBuffer<float>& source, double sampleRate)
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
}

int main (int argc, char* argv[])
{
    if (argc != 4)
    {
        std::cerr << "usage: " << argv[0] << " <spec.json> <source.wav> <out-dir>" << std::endl;
        return 2;
    }

    juce::ScopedJuceInitialiser_GUI juce;

    const auto spec = juce::JSON::parse (juce::File (argv[1]));
    const juce::File outDir (argv[3]);
    outDir.createDirectory();

    double sampleRate = 0.0;
    const auto source = readSource (juce::File (argv[2]), sampleRate);

    auto* versions = spec["versions"].getArray();

    if (versions == nullptr)
        fail ("the spec has no versions");

    for (int i = 0; i < versions->size(); ++i)
    {
        const auto& version = versions->getReference (i);

        if ((bool) version["dry"])
            continue;

        std::cout << "  " << version["label"].toString() << std::endl;
        writeWav (outDir.getChildFile (juce::String (i) + ".wav"), render (version, source, sampleRate), sampleRate);
    }

    return 0;
}
