// Gate 10, FluidSynth as the second SF2 oracle (src/formats/NOTES.md, Round trips and the oracle): the
// committed banks rendered note by note by FluidSynth and by Agate's engine, compared on pitch (the
// strongest partial, within 2 cents) and level (20 ms RMS at 50, 200 and 1000 ms, within 1 dB after
// one calibration offset per bank and the pan laws' difference). A report tier: the rows print, and
// the test fails only on the feature bank, whose expectations are exact; FluidR3's rows are reported.
// Runs where FluidSynth is installed (AGATE_FLUIDSYNTH, else /usr/bin/fluidsynth); skips elsewhere.

#include "support/EngineRig.h"

#include "formats/SoundFont.h"
#include "formats/SoundFontReader.h"
#include "dsp/stream/FrameReader.h"

#include "common/testing/GateChecks.h"

#include <catch2/catch_test_macros.hpp>

#include <juce_dsp/juce_dsp.h>

#include <cmath>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <sstream>

using namespace agate;

namespace
{
    constexpr double rate = 48000.0;
    constexpr double hold = 1.5, spacing = 3.0;
    constexpr std::array<double, 3> times { 0.05, 0.2, 1.0 };

    juce::File dataFile (const char* relative)
    {
        return juce::File (AGATE_TEST_DATA_DIR).getChildFile ("data/formats").getChildFile (relative);
    }

    juce::File fluidsynth()
    {
        const auto env = juce::SystemStats::getEnvironmentVariable ("AGATE_FLUIDSYNTH", "/usr/bin/fluidsynth");
        return juce::File (env);
    }

    struct Note
    {
        int presetIndex = 0, bank = 0, program = 0, key = 60, velocity = 127;
        juce::String name;
    };

    /** One MIDI file, the notes `spacing` apart, each held for `hold`; bank 128 on channel 10. */
    juce::File writeMidi (const std::vector<Note>& notes, const juce::File& file)
    {
        juce::MidiMessageSequence track;
        constexpr double ticksPerSecond = 960.0;   // 480 per quarter at 120 BPM
        for (size_t i = 0; i < notes.size(); ++i)
        {
            const auto& n = notes[i];
            const auto ch = n.bank == 128 ? 10 : 1;
            const auto t = (double) i * spacing * ticksPerSecond;
            track.addEvent (juce::MidiMessage::controllerEvent (ch, 0, n.bank == 128 ? 0 : n.bank), t);
            track.addEvent (juce::MidiMessage::programChange (ch, n.program), t);
            track.addEvent (juce::MidiMessage::noteOn (ch, n.key, (juce::uint8) n.velocity), t + 1);
            track.addEvent (juce::MidiMessage::noteOff (ch, n.key), t + 1 + hold * ticksPerSecond);
        }
        track.addEvent (juce::MidiMessage::endOfTrack(), (double) notes.size() * spacing * ticksPerSecond);
        track.updateMatchedPairs();

        juce::MidiFile midi;
        midi.setTicksPerQuarterNote (480);
        midi.addTrack (track);
        file.deleteFile();
        juce::FileOutputStream out (file);
        midi.writeTo (out);
        return file;
    }

    std::optional<juce::AudioBuffer<float>> renderFluidSynth (const juce::File& bank, const juce::File& midi, const juce::File& wav)
    {
        juce::ChildProcess p;
        juce::StringArray args { fluidsynth().getFullPathName(), "-ni", "-q", "-g", "1", "-R", "0", "-C", "0", "-r", "48000",
                                 "-O", "float", "-T", "wav", "-F", wav.getFullPathName(), bank.getFullPathName(), midi.getFullPathName() };
        if (! p.start (args, juce::ChildProcess::wantStdOut | juce::ChildProcess::wantStdErr))
            return std::nullopt;
        p.readAllProcessOutput();
        p.waitForProcessToFinish (120000);

        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (wav));
        if (reader == nullptr)
            return std::nullopt;
        juce::AudioBuffer<float> audio ((int) reader->numChannels, (int) reader->lengthInSamples);
        reader->read (&audio, 0, audio.getNumSamples(), 0, true, true);
        return audio;
    }

    engine::HostParameters hostParameters (const engine::Globals& g)
    {
        engine::HostParameters h;
        h.volumeGain = juce::exactlyEqual (g.volume, 0.0f) ? 1.0f : juce::Decibels::decibelsToGain (g.volume);
        h.pan = g.pan / 100.0f;
        h.tune = g.tune;
        h.glide = g.glide / 1000.0f;
        h.filterCutoff = g.filterCutoff;
        h.filterResonance = { g.filterResonance[0] / 100.0f, g.filterResonance[1] / 100.0f };
        h.ampAttack = g.ampAttack / 1000.0f;
        h.ampDecay = g.ampDecay / 1000.0f;
        h.ampSustain = g.ampSustain / 100.0f;
        h.ampRelease = g.ampRelease / 1000.0f;
        h.quality = player::Tier::high;
        return h;
    }

    /** Agate's render of one note, Main as two channels. */
    std::optional<juce::AudioBuffer<float>> renderAgate (const juce::File& bank, const Note& n)
    {
        auto read = formats::importSoundFont (bank, n.presetIndex);
        if (read.result.failed())
            return std::nullopt;

        measure::RigSetup setup;
        setup.hostRate = rate;
        setup.readers = formats::makeSoundFontReaderSource (stream::makeFileReaderSource());
        measure::EngineRig rig (setup);
        rig.context.parameters = hostParameters (read.instrument.globals);

        std::string error;
        if (! rig.load (read.instrument, &error))
        {
            UNSCOPED_INFO (error);
            return std::nullopt;
        }

        const auto frames = (std::int64_t) (spacing * rate);
        const auto r = rig.render ({ measure::events::on (0, n.key, (float) n.velocity / 127.0f), measure::events::off ((std::int64_t) (hold * rate), n.key) }, frames);
        juce::AudioBuffer<float> out (2, (int) frames);
        for (int c = 0; c < 2; ++c)
            std::copy_n (r.main (c).data(), frames, out.getWritePointer (c));
        return out;
    }

    double levelDb (const juce::AudioBuffer<float>& a, int offset, double t)
    {
        const auto w = (int) (0.02 * rate);
        const auto centre = offset + (int) (t * rate);
        double power = 0.0;
        for (int c = 0; c < a.getNumChannels(); ++c)
            for (int i = centre - w / 2; i < centre + w / 2; ++i)
                if (i >= 0 && i < a.getNumSamples())
                    power += (double) a.getSample (c, i) * a.getSample (c, i);
        return 10.0 * std::log10 (power / w + 1e-30);
    }

    /** The strongest partial's frequency in [from, from + span) s (default 0.3 … 0.7), or near `near` (±60 cents) when given. */
    double partialHz (const juce::AudioBuffer<float>& a, int offset, double near = 0.0, double* prominenceDb = nullptr, double from = 0.3, double span = 0.4)
    {
        constexpr int order = 16, size = 1 << order;
        const auto start = offset + (int) (from * rate), length = (int) (span * rate);
        std::vector<double> x ((size_t) length);
        for (int i = 0; i < length; ++i)
        {
            double v = 0.0;
            for (int c = 0; c < a.getNumChannels(); ++c)
                v += start + i < a.getNumSamples() ? a.getSample (c, start + i) : 0.0f;
            x[(size_t) i] = v * (0.5 - 0.5 * std::cos (2.0 * std::numbers::pi * i / (length - 1)));
        }

        std::vector<float> buffer ((size_t) size * 2, 0.0f);
        for (int i = 0; i < length; ++i)
            buffer[(size_t) i] = (float) x[(size_t) i];
        juce::dsp::FFT fft (order);
        fft.performFrequencyOnlyForwardTransform (buffer.data());

        const auto binHz = rate / size;
        auto lo = (int) (30.0 / binHz), hi = size / 2 - 1;
        if (near > 0.0)
        {
            lo = std::max (1, (int) (near * std::pow (2.0, -60.0 / 1200.0) / binHz));
            hi = std::min (size / 2 - 1, (int) (near * std::pow (2.0, 60.0 / 1200.0) / binHz) + 1);
        }
        auto k = lo;
        for (int i = lo; i <= hi; ++i)
            if (buffer[(size_t) i] > buffer[(size_t) k])
                k = i;

        if (prominenceDb != nullptr)
        {
            std::vector<float> mags (buffer.begin() + 1, buffer.begin() + size / 2);
            std::nth_element (mags.begin(), mags.begin() + (long) mags.size() / 2, mags.end());
            *prominenceDb = 20.0 * std::log10 ((buffer[(size_t) k] + 1e-12) / (mags[mags.size() / 2] + 1e-12));
        }

        // Refine on the windowed segment's own spectrum: a golden-section search of |DTFT| over ±1 bin.
        auto magnitude = [&] (double hz)
        {
            const auto w = 2.0 * std::numbers::pi * hz / rate;
            double re = 0.0, im = 0.0;
            for (int i = 0; i < length; ++i)
            {
                re += x[(size_t) i] * std::cos (w * i);
                im -= x[(size_t) i] * std::sin (w * i);
            }
            return re * re + im * im;
        };
        double a0 = (k - 1) * binHz, b0 = (k + 1) * binHz;
        const auto phi = (std::sqrt (5.0) - 1.0) / 2.0;
        auto c0 = b0 - phi * (b0 - a0), d0 = a0 + phi * (b0 - a0);
        auto fc = magnitude (c0), fd = magnitude (d0);
        for (int i = 0; i < 40; ++i)
        {
            if (fc > fd)
            {
                b0 = d0;
                d0 = c0;
                fd = fc;
                c0 = b0 - phi * (b0 - a0);
                fc = magnitude (c0);
            }
            else
            {
                a0 = c0;
                c0 = d0;
                fc = fd;
                d0 = a0 + phi * (b0 - a0);
                fd = magnitude (d0);
            }
        }
        return 0.5 * (a0 + b0);
    }

    struct Row
    {
        Note note;
        double pitchCents = 0.0;
        bool pitchMeasured = false;
        std::array<double, 3> agate {}, fluid {}, diff {};
        std::array<bool, 3> levelMeasured {};
    };

    struct Tally
    {
        int pitchRows = 0, pitchPass = 0, levelRows = 0, levelPass = 0;
    };

    /** Renders every note both ways; the first note is the bank's calibration (a mono zone in the centre). */
    std::vector<Row> compare (const juce::File& bank, const std::vector<Note>& notes, double& calibration, Tally& tally, std::optional<double> fixed = {})
    {
        const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("agate-fluidsynth-" + juce::String::toHexString (juce::Random::getSystemRandom().nextInt64()));
        dir.createDirectory();
        const auto fluid = renderFluidSynth (bank, writeMidi (notes, dir.getChildFile ("notes.mid")), dir.getChildFile ("fluid.wav"));
        REQUIRE (fluid.has_value());

        std::vector<Row> rows;
        double reference = 0.0;
        for (size_t i = 0; i < notes.size(); ++i)
        {
            Row row;
            row.note = notes[i];
            const auto agate = renderAgate (bank, notes[i]);
            REQUIRE (agate.has_value());

            // MIDI ticks put FluidSynth's note one tick (1/960 s) after the slot's start.
            const auto fluidOffset = (int) std::lround (((double) i * spacing + 1.0 / 960.0) * rate);
            for (size_t t = 0; t < times.size(); ++t)
            {
                row.agate[t] = levelDb (*agate, 0, times[t]);
                row.fluid[t] = levelDb (*fluid, fluidOffset, times[t]);
            }
            if (i == 0)
            {
                calibration = fixed.value_or (row.agate[1] - row.fluid[1]);
                reference = fixed.has_value() ? row.agate[1] - calibration : row.fluid[1];
            }

            for (size_t t = 0; t < times.size(); ++t)
            {
                row.diff[t] = row.agate[t] - calibration - row.fluid[t];
                // Both more than 60 dB below the calibration note: silence, not a level to compare.
                row.levelMeasured[t] = std::max (row.agate[t] - calibration, row.fluid[t]) > reference - 60.0;
            }

            double prominenceA = 0.0, prominenceF = 0.0;
            const auto fa = partialHz (*agate, 0, 0.0, &prominenceA);
            const auto ff = partialHz (*fluid, fluidOffset, fa, &prominenceF);
            // A pitch row counts where FluidSynth's own partial holds within 3 cents across the window's two halves
            // (sweeps and noise in the SFX banks have no single pitch to compare).
            const auto early = partialHz (*fluid, fluidOffset, ff, nullptr, 0.3, 0.2), late = partialHz (*fluid, fluidOffset, ff, nullptr, 0.5, 0.2);
            const auto steady = std::abs (1200.0 * std::log2 (early / late)) < 3.0;
            row.pitchMeasured = steady && prominenceA > 30.0 && prominenceF > 30.0 && levelDb (*fluid, fluidOffset, 0.5) > reference - 50.0;
            row.pitchCents = 1200.0 * std::log2 (fa / ff);

            if (row.pitchMeasured)
            {
                ++tally.pitchRows;
                tally.pitchPass += std::abs (row.pitchCents) <= 2.0 ? 1 : 0;
            }
            for (size_t t = 0; t < times.size(); ++t)
                if (row.levelMeasured[t])
                {
                    ++tally.levelRows;
                    tally.levelPass += std::abs (row.diff[t]) <= 1.0 ? 1 : 0;
                }
            rows.push_back (row);
        }
        dir.deleteRecursively();
        return rows;
    }

    void print (const juce::String& title, const std::vector<Row>& rows, double calibration, const Tally& tally, bool everyRow)
    {
        std::ostringstream o;
        o << std::fixed << std::setprecision (2);
        o << title << ": calibration " << calibration << " dB; pitch " << tally.pitchPass << " of " << tally.pitchRows
          << " within 2 cents; level " << tally.levelPass << " of " << tally.levelRows << " within 1 dB\n";
        if (everyRow)
            for (const auto& r : rows)
            {
                o << "  " << std::setw (3) << r.note.bank << ":" << std::setw (3) << std::left << r.note.program << std::right << " key "
                  << std::setw (3) << r.note.key << " vel " << std::setw (3) << r.note.velocity << "  pitch ";
                if (r.pitchMeasured)
                    o << std::setw (7) << r.pitchCents << " ct";
                else
                    o << "      -   ";
                for (size_t t = 0; t < times.size(); ++t)
                {
                    o << "  " << (int) (times[t] * 1000) << " ms ";
                    if (r.levelMeasured[t])
                        o << std::setw (6) << r.diff[t];
                    else
                        o << "     -";
                }
                o << "   " << r.note.name << "\n";
            }
        std::cout << o.str() << std::flush;
    }

    bool showRows() { return juce::SystemStats::getEnvironmentVariable ("AGATE_FLUIDSYNTH_ROWS", {}).isNotEmpty(); }

    int indexOf (const juce::File& bank, int b, int program)
    {
        for (const auto& p : formats::readSoundFontBank (bank).presets)
            if (p.bank == b && p.program == program)
                return p.index;
        return -1;
    }
} // namespace

TEST_CASE ("SoundFont feature bank renders as FluidSynth does", "[sf2][fluidsynth]")
{
    if (! fluidsynth().existsAsFile())
        SKIP ("FluidSynth not installed");

    const auto bank = dataFile ("soundfont/features.sf2");
    std::vector<Note> notes;
    auto add = [&] (int b, int program, std::initializer_list<int> keys, int velocity = 127)
    {
        for (const auto key : keys)
        {
            Note n;
            n.bank = b;
            n.program = program;
            n.key = key;
            n.velocity = velocity;
            n.presetIndex = indexOf (bank, b, program);
            REQUIRE (n.presetIndex >= 0);
            n.name = "features " + juce::String (b) + ":" + juce::String (program);
            notes.push_back (n);
        }
    };

    add (0, 0, { 60, 62, 64, 66, 68 });      // levels and pan; key 60 is the calibration note
    add (0, 1, { 60 });                      // preset-level attenuation
    add (0, 0, { 60 }, 100);
    add (0, 0, { 60 }, 64);
    add (0, 0, { 60 }, 32);
    add (0, 2, { 60, 64, 66, 68, 70 });      // envelopes
    add (0, 11, { 62 });
    add (0, 12, { 62 });
    add (0, 3, { 60, 62, 64, 68, 74, 76, 78, 80 });
    add (0, 4, { 60 });
    add (0, 5, { 60, 62, 64, 66 });          // filter
    add (0, 5, { 62 }, 80);
    add (0, 6, { 60, 62 });                  // stereo
    add (0, 7, { 60, 62, 64 });              // positions
    add (128, 0, { 36, 46 });
    add (128, 0, { 42 }, 40);
    add (128, 0, { 42 }, 100);
    add (0, 9, { 60, 62, 64 });              // modulation and mixed decays: the rows that differ are held by name
    add (0, 13, { 60, 62 });

    double calibration = 0.0;
    Tally tally;
    const auto rows = compare (bank, notes, calibration, tally);
    print ("features.sf2 against FluidSynth", rows, calibration, tally, true);

    // Every row gated; the known differences held by name (the shared kit's rule), so they show failing and warn once they pass.
    std::vector<myzel::testing::gates::Row> gateRows;
    for (const auto& r : rows)
    {
        const auto group = (r.note.name + " key " + juce::String (r.note.key) + " velocity " + juce::String (r.note.velocity)).toStdString();
        if (r.pitchMeasured)
            gateRows.push_back (myzel::testing::gates::atMost ("10", group, "pitch", std::abs (r.pitchCents), 2.0, "cents"));
        for (size_t t = 0; t < times.size(); ++t)
            if (r.levelMeasured[t])
                gateRows.push_back (myzel::testing::gates::atMost ("10", group, "level at " + std::to_string ((int) std::lround (times[t] * 1000.0)) + " ms",
                                                                   std::abs (r.diff[t]), 1.0, "dB"));
    }
    // Preset 9's LFO volume at 1 s and preset 13's decay that needs another curve (src/formats/NOTES.md, Gate 10 against FluidSynth).
    myzel::testing::gates::checkRows (gateRows, { "features 0:9 key 60 velocity 127 | level at 1000 ms",
                                                  "features 0:13 key 62 velocity 127 | level at 50 ms",
                                                  "features 0:13 key 62 velocity 127 | level at 200 ms",
                                                  "features 0:13 key 62 velocity 127 | level at 1000 ms" });
}

TEST_CASE ("FluidR3 renders against FluidSynth are reported", "[sf2][fluidsynth]")
{
    if (! fluidsynth().existsAsFile())
        SKIP ("FluidSynth not installed");

    for (const auto* name : { "fluidr3/FluidR3_GS.sf2", "fluidr3/FluidR3_GS.sf3" })
    {
        const auto bank = dataFile (name);
        const auto list = formats::readSoundFontBank (bank);
        REQUIRE (list.result.wasOk());

        std::vector<Note> notes;
        for (const auto& p : list.presets)
        {
            const auto read = formats::importSoundFont (bank, p.index);
            REQUIRE (read.result.wasOk());

            // Key 60 where the preset plays it, else the centre of its first zone.
            auto key = -1;
            for (const auto& g : read.instrument.groups)
                for (const auto& z : g.zones)
                {
                    if (60 >= z.keyLo && 60 <= z.keyHi && z.velHi == 127)
                        key = 60;
                    else if (key < 0)
                        key = (z.keyLo + z.keyHi) / 2;
                }
            if (key < 0)
                continue;

            for (const auto velocity : { 127, 80 })
            {
                Note n;
                n.bank = p.bank;
                n.program = p.program;
                n.presetIndex = p.index;
                n.key = key;
                n.velocity = velocity;
                n.name = p.name;
                notes.push_back (n);
            }
        }

        // The offset between the two renderers is theirs, not the bank's: the feature bank's
        // calibration note (a plain mono zone in the centre) sets it for FluidR3 too.
        double calibration = 0.0;
        {
            Note n;
            n.presetIndex = indexOf (dataFile ("soundfont/features.sf2"), 0, 0);
            Tally ignored;
            compare (dataFile ("soundfont/features.sf2"), { n }, calibration, ignored);
        }
        Tally tally;
        const auto rows = compare (bank, notes, calibration, tally, calibration);
        print (juce::String (name) + " against FluidSynth", rows, calibration, tally, showRows());
        CHECK (tally.levelRows > 0);
    }
}
