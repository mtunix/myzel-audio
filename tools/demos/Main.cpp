// Renders a plugin's demo versions offline through its real processor (tools/demos/README.md).
// Usage: <Name>Demo <spec.json> <source.wav> <out-dir>
// Writes <out-dir>/<index>.wav (32-bit float, the source's rate) for every version that is not dry.

#include "Demo.h"

#include <juce_audio_formats/juce_audio_formats.h>

using namespace demo;

namespace
{
    juce::AudioBuffer<float> readSource (const juce::File& file, double& sampleRate)
    {
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));

        if (reader == nullptr)
            fail ("cannot read " + file.getFullPathName());

        sampleRate = reader->sampleRate;
        juce::AudioBuffer<float> buffer ((int) reader->numChannels, (int) reader->lengthInSamples);
        reader->read (buffer.getArrayOfWritePointers(), buffer.getNumChannels(), 0, buffer.getNumSamples());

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
}

int main (int argc, char* argv[])
{
    if (argc != 4)
    {
        std::cerr << "usage: " << argv[0] << " <spec.json> <source.wav> <out-dir>" << std::endl;
        return 2;
    }

    const juce::ScopedJuceInitialiser_GUI juce;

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
        writeWav (outDir.getChildFile (juce::String (i) + ".wav"), render (spec, version, source, sampleRate), sampleRate);
    }

    return 0;
}
