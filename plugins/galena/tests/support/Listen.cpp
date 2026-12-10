// The listening kit (PLAN.md, M1): every committed excerpt, normalised to a 0 dBFS peak, rendered
// as a host's offline bounce at the defaults (Render 16×, Linear phase, Auto Gain on) through every
// mode at Ceilings of −3, −6 and −12 dB, and Delta at −6 dB, as 32-bit float WAV files beside the
// normalised source, with a README.md of what each file is and its levels.

#include "support/Corpus.h"
#include "support/MeasureKit.h"
#include "support/Rig.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <stdexcept>

namespace galena::measure
{

namespace
{
    void writeWav (const juce::File& file, const Channels& audio, double rate)
    {
        file.deleteFile();
        juce::WavAudioFormat wav;
        auto stream = file.createOutputStream();
        if (stream == nullptr)
            throw std::runtime_error ("cannot write " + file.getFullPathName().toStdString());
        std::unique_ptr<juce::OutputStream> out (std::move (stream));
        const auto options = juce::AudioFormatWriterOptions {}.withSampleRate (rate).withNumChannels ((int) audio.size()).withBitsPerSample (32)
                                .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint);
        auto writer = wav.createWriterFor (out, options);
        if (writer == nullptr)
            throw std::runtime_error ("cannot write " + file.getFullPathName().toStdString());
        std::vector<const float*> channels;
        for (const auto& c : audio)
            channels.push_back (c.data());
        writer->writeFromFloatArrays (channels.data(), (int) channels.size(), (int) audio[0].size());
    }

    double rmsDb (const Channels& x, size_t from = 0)
    {
        auto sum = 0.0;
        size_t count = 0;
        for (const auto& c : x)
        {
            for (auto i = from; i < c.size(); ++i)
                sum += (double) c[i] * c[i];
            count += c.size() - std::min (from, c.size());
        }
        return 10.0 * std::log10 (sum / (double) std::max<size_t> (count, 1) + 1.0e-30);
    }

    double peakDb (const Channels& x)
    {
        auto peak = 0.0;
        for (const auto& c : x)
            peak = std::max (peak, peakOf (c));
        return kit::db (peak);
    }
}

std::vector<Row> listen (const Options& o)
{
    if (o.outDir.empty())
        throw std::runtime_error ("listen needs --out DIR");
    const juce::File root (juce::File::getCurrentWorkingDirectory().getChildFile (o.outDir));
    if (! root.createDirectory())
        throw std::runtime_error ("cannot create " + root.getFullPathName().toStdString());

    const auto corpus = loadCorpus (o.corpusDir);
    std::vector<Row> rows;
    juce::String readme;
    readme << "# Galena listening kit\n\n"
           << "Written by `GalenaMeasure listen`. Each committed excerpt (`plugins/galena/tests/corpus`, CC BY 4.0, see its\n"
           << "`ATTRIBUTION.md`), normalised to a 0 dBFS peak (`00-source.wav`), then rendered through Galena's processor as a\n"
           << "host's offline bounce at the defaults: Render 16x, Linear phase, Auto Gain on, Output 0 dB. Every mode at\n"
           << "Ceilings of -3, -6 and -12 dB (with Auto Gain the peaks stay at 0 dBFS, so the files are louder than the\n"
           << "source: compare at matched loudness, the RMS column says by how much to turn each down), and Delta (what\n"
           << "the clip removes, at the output's gain; it can pass 0 dBFS) at -6 dB. 32-bit float WAV, the excerpt's rate;\n"
           << "the latency is removed.\n\n"
           << "| Excerpt | File | Peak dBFS | RMS dBFS | RMS against the source |\n|---|---|---|---|---|\n";

    const std::vector<Mode> modes = kit::modesFor (o);
    for (const auto& e : corpus)
    {
        const auto dir = root.getChildFile (e.name);
        dir.createDirectory();
        const auto peak = std::max (peakOf (e.audio[0]), peakOf (e.audio[1]));
        const Channels source { scaled (e.audio[0], 1.0 / peak), scaled (e.audio[1], 1.0 / peak) };
        writeWav (dir.getChildFile ("00-source.wav"), source, e.rate);
        const auto sourceRms = rmsDb (source);
        readme << "| " << e.name << " | 00-source.wav | " << juce::String (peakDb (source), 2) << " | " << juce::String (sourceRms, 2) << " | 0.00 |\n";

        Rig rig (e.rate, 2, 512);
        const auto write = [&] (const std::string& name, Settings s)
        {
            s.render = 4;
            s.offline = true;
            const auto r = rig.render (s, source);
            Channels aligned (2);
            for (size_t c = 0; c < 2; ++c)
                aligned[c].assign (r.out[c].begin() + r.latency, r.out[c].end());
            writeWav (dir.getChildFile (name), aligned, e.rate);
            const auto level = rmsDb (aligned);
            readme << "| " << e.name << " | " << name << " | " << juce::String (peakDb (aligned), 2) << " | " << juce::String (level, 2) << " | "
                   << (level - sourceRms >= 0.0 ? "+" : "") << juce::String (level - sourceRms, 2) << " |\n";
            rows.push_back (kit::reported ("listen", e.name, name, level - sourceRms, std::numeric_limits<double>::quiet_NaN(), "dB RMS against the source",
                                           dir.getChildFile (name).getFullPathName().toStdString()));
        };

        for (const auto mode : modes)
        {
            for (const auto ceiling : { -3.0, -6.0, -12.0 })
                write (kit::format ("%s-ceiling%+.0fdB.wav", juce::String (modeName (mode)).toLowerCase().toRawUTF8(), ceiling), at (mode, 2, OversamplingFilter::linear, ceiling));
            auto s = at (mode, 2, OversamplingFilter::linear, -6.0);
            s.delta = true;
            write (kit::format ("%s-delta-ceiling-6dB.wav", juce::String (modeName (mode)).toLowerCase().toRawUTF8()), s);
        }
    }
    root.getChildFile ("README.md").replaceWithText (readme);
    return rows;
}

} // namespace galena::measure
