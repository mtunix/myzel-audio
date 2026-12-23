// M2's demo through the processor and its builder, as a user would make it: an Optimized drop of a
// folder of the committed VSCO excerpts played with a MIDI phrase, and a Quick Slice of the committed
// E-GMD excerpt with Flex's Follow tempo replayed at 120 BPM from its Drag MIDI pattern. Set
// AGATE_M2_DEMO_DIR to a folder to keep both renders for listening (src/plugin/OPERATIONS.md).

#include "support/InstrumentRig.h"
#include "support/ProcessorRig.h"

#include "dsp/analysis/Onsets.h"
#include "dsp/build/Quick.h"
#include "dsp/build/SliceMidi.h"
#include "plugin/InstrumentBuilder.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cstdio>
#include <cstdlib>
#include <map>
#include <tuple>

using namespace agate;
using namespace agate::testing;

namespace
{
    constexpr double hostRate = 48000.0;
    constexpr int blockSize = 256;

    juce::File corpus (const juce::String& name) { return juce::File (AGATE_TEST_DATA_DIR).getChildFile ("corpus").getChildFile (name); }

    int at (double seconds) { return (int) std::lround (seconds * hostRate); }

    /** A steady transport at `bpm`, playing: what Follow tempo reads. */
    class SteadyPlayHead final : public juce::AudioPlayHead
    {
    public:
        explicit SteadyPlayHead (double b) : bpm (b) {}

        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo info;
            info.setBpm (bpm);
            info.setIsPlaying (true);
            info.setTimeSignature (TimeSignature { 4, 4 });
            return info;
        }

        double bpm;
    };

    /** Runs the builder's operation to its end, delivering what a message loop would. */
    bool finish (InstrumentBuilder& builder, const build::Operation& op, double seconds = 120.0)
    {
        const auto until = juce::Time::getMillisecondCounterHiRes() + seconds * 1000.0;
        while (! op.finished())
        {
            if (builder.deliverPending() == 0)
            {
                if (juce::Time::getMillisecondCounterHiRes() > until)
                    return false;
                juce::Thread::sleep (1);
            }
        }
        for (const auto& n : op.notes())
            UNSCOPED_INFO ("note: " << n);
        return true;
    }

    float peakOf (const juce::AudioBuffer<float>& b)
    {
        auto peak = 0.0f;
        for (int c = 0; c < 2; ++c)
            peak = std::max (peak, b.getMagnitude (c, 0, b.getNumSamples()));
        return peak;
    }

    double rmsOf (const juce::AudioBuffer<float>& b, int start, int n)
    {
        double sum = 0.0;
        for (int c = 0; c < 2; ++c)
            for (int i = start; i < start + n; ++i)
                sum += (double) b.getSample (c, i) * b.getSample (c, i);
        return std::sqrt (sum / (2.0 * n));
    }

    void keep (const juce::AudioBuffer<float>& audio, const char* name, double seconds)
    {
        const auto* dir = std::getenv ("AGATE_M2_DEMO_DIR");
        if (dir == nullptr)
            return;
        const auto file = juce::File (juce::String::fromUTF8 (dir)).getChildFile (name);
        file.getParentDirectory().createDirectory();
        juce::AudioBuffer<float> main (2, audio.getNumSamples());
        for (int c = 0; c < 2; ++c)
            main.copyFrom (c, 0, audio, c, 0, audio.getNumSamples());
        REQUIRE (writeWav (file, main, hostRate, 24));
        std::printf ("m2 demo: %s, %.1f s, peak %.2f dBFS\n", file.getFullPathName().toRawUTF8(), seconds,
                     juce::Decibels::gainToDecibels (peakOf (audio)));
    }

    /** Chords over the dropped roots with a line above them, all released by 12.2 s; one channel, as a drop is one group. */
    juce::MidiBuffer phrase()
    {
        juce::MidiBuffer midi;
        auto note = [&] (int key, int velocity, double on, double off)
        {
            midi.addEvent (juce::MidiMessage::noteOn (1, key, (juce::uint8) velocity), at (on));
            midi.addEvent (juce::MidiMessage::noteOff (1, key), at (off));
        };

        const int chords[][3] { { 43, 55, 62 }, { 40, 52, 59 }, { 36, 52, 60 }, { 38, 54, 57 } };
        for (int c = 0; c < 4; ++c)
            for (int i = 0; i < 3; ++i)
                note (chords[c][i], 60 + 12 * i, 3.0 * c + 0.02 * i, 3.0 * (c + 1) - 0.1);

        const std::tuple<int, int, double, double> line[] {
            { 67, 70, 0.5, 1.5 }, { 69, 110, 1.5, 3.0 }, { 71, 80, 3.0, 4.4 }, { 72, 118, 4.5, 6.0 },
            { 74, 90, 6.0, 7.5 }, { 76, 112, 7.5, 9.0 }, { 74, 70, 9.0, 10.4 }, { 72, 100, 10.5, 12.0 },
        };
        for (const auto& [key, velocity, on, off] : line)
            note (key, velocity, on, off);
        return midi;
    }
} // namespace

TEST_CASE ("M2 demo: an Optimized drop of a folder plays a phrase", "[integration][demo][m2]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    TempFolder temp;
    const auto folder = temp.dir.getChildFile ("Corpus ensemble");
    REQUIRE (folder.createDirectory().wasOk());
    for (const auto* name : { "vsco-PSBassoon_A#1_v2_1", "vsco-ViolaEns_susvib_B2_v2_1", "vsco-LLVln_ArcoVib_G4_f",
                              "vsco-Sum_SHTrumpet_sus_C3_v1_rr1", "vsco-Sum_SHTrumpet_sus_C3_v3_rr1", "vsco-UR1_C3_f_RR2" })
        REQUIRE (corpus (juce::String (name) + ".flac").copyFileTo (folder.getChildFile (juce::String (name) + ".flac")));

    AgateProcessor p;
    p.prepareToPlay (hostRate, blockSize);
    auto& builder = p.getBuilder();
    // VSCO's names disagree on middle C between instruments: the analysis decides (as the Optimized drop test).
    builder.context().options.rootOrder = { analysis::RootSource::analysis, analysis::RootSource::header, analysis::RootSource::name };

    build::DropSettings settings;
    settings.target = build::DropTarget::optimized;
    const auto op = builder.drop ({ folder }, settings);
    REQUIRE (finish (builder, *op));
    REQUIRE (op->status() == build::Operation::Status::done);
    CHECK (op->name() == "Optimized: Corpus ensemble");
    CHECK (builder.undoManager().canUndo());
    REQUIRE (waitUntilSettled (p));

    const auto instrument = p.getInstrumentData();
    REQUIRE (instrument.groups.size() == 1);
    const auto& group = instrument.groups.front();
    CHECK (group.name == "Corpus ensemble");
    REQUIRE (group.zones.size() == 6);
    std::map<int, int> perRoot;
    int looped = 0;
    for (const auto& z : group.zones)
    {
        ++perRoot[z.rootKey];
        looped += z.loop.mode != engine::LoopMode::off ? 1 : 0;
    }
    // The pitch job's roots (analysis/PitchTests.cpp); the two trumpets stack as layers on C3.
    CHECK (perRoot == std::map<int, int> { { 46, 1 }, { 48, 1 }, { 59, 1 }, { 60, 2 }, { 67, 1 } });
    CHECK (looped == 5);                        // every sustained note; the upright piano decays
    for (const auto& l : p.getInstrumentHost().sampleLocations())
        CHECK (l.status == formats::SampleStatus::found);

    // Each stack is normalised to −12 LUFS; three-note chords under a line want the mix's headroom.
    REQUIRE (setParameter (p, "volume", -9.0f));
    constexpr double seconds = 14.0;
    const auto audio = render (p, phrase(), at (seconds), blockSize);
    CHECK (allFinite (audio));
    const auto peak = peakOf (audio);
    INFO ("peak " << juce::Decibels::gainToDecibels (peak) << " dBFS");
    CHECK (peak < 1.0f);
    CHECK (peak > 0.05f);
    for (double s = 0.1; s < 12.0; s += 1.0)
    {
        INFO ("second " << s);
        CHECK (rmsOf (audio, at (s), at (1.0)) > 1.0e-3);
    }
    CHECK (juce::exactlyEqual (rmsOf (audio, at (13.5), at (seconds) - at (13.5)), 0.0));
    CHECK (p.getTelemetry().activeVoices.load() == 0);
    CHECK (p.getTelemetry().underruns.load() == 0);

    keep (audio, "optimized-folder.wav", seconds);
}

TEST_CASE ("M2 demo: a Quick Slice follows 120 BPM through Flex", "[integration][demo][m2][flex]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    AgateProcessor p;
    SteadyPlayHead head (120.0);
    p.setPlayHead (&head);
    p.prepareToPlay (hostRate, blockSize);
    auto& builder = p.getBuilder();

    build::DropSettings settings;
    settings.target = build::DropTarget::slice;
    settings.hostTempo = 120.0;
    const auto file = corpus ("egmd-11_rock_100_beat_4-4_56-dea9cc.flac");
    const auto op = builder.drop ({ file }, settings);
    REQUIRE (finish (builder, *op));
    REQUIRE (op->status() == build::Operation::Status::done);

    // Quick in Slice mode. The excerpt is E-GMD's 100 BPM beat; its name has no "bpm" token, so the length
    // rule guessed the tempo. The user sets it in the inspector and turns Flex on for every slice
    // (Follow tempo is a fresh set's mode).
    auto instrument = p.getInstrumentData();
    const auto view = build::quickView (instrument);
    REQUIRE (view.has_value());
    CHECK (view->mode == engine::QuickMode::slice);
    REQUIRE (view->slices.size() >= 8);
    auto& slices = instrument.groups.front().zones;
    for (auto& z : slices)
    {
        REQUIRE (z.flex.has_value());
        CHECK (z.flex->mode == engine::FlexMode::followTempo);
        z.flex->enabled = true;
        z.flex->tempo = 100.0;
        z.flex->tempoSource = engine::TempoSource::manual;
    }
    constexpr double fileTempo = 100.0;
    p.setInstrumentData (instrument, {});
    REQUIRE (waitUntilSettled (p));

    // Drag MIDI's pattern at the host tempo replays the beat at 120 BPM instead of the file's.
    const auto pattern = build::sliceMidi (p.getInstrumentData(), 120.0);
    REQUIRE (pattern.getNumTracks() == 1);
    juce::MidiFile timed = pattern;
    timed.convertTimestampTicksToSeconds();
    juce::MidiBuffer midi;
    std::vector<double> noteOns;
    double last = 0.0;
    const auto& track = *timed.getTrack (0);
    for (int i = 0; i < track.getNumEvents(); ++i)
    {
        const auto& m = track.getEventPointer (i)->message;
        if (! m.isNoteOnOrOff())
            continue;
        midi.addEvent (m, at (m.getTimeStamp()));
        if (m.isNoteOn())
            noteOns.push_back (m.getTimeStamp());
        last = std::max (last, m.getTimeStamp());
    }
    REQUIRE (noteOns.size() == slices.size());

    const auto current = p.getInstrumentData();
    const auto* sample = current.findSample (slices.front().sampleId);
    REQUIRE (sample != nullptr);
    const auto rate = sample->info->rate;
    const auto lastStart = (double) slices.back().start / rate - (double) slices.front().start / rate;
    INFO ("file tempo " << fileTempo << " BPM, last slice at " << lastStart << " s in the file, " << noteOns.back() << " s at 120 BPM");
    CHECK (noteOns.back() == Catch::Approx (lastStart * fileTempo / 120.0).epsilon (0.01));

    const auto seconds = last + 1.5;
    const auto audio = render (p, midi, at (seconds), blockSize);
    CHECK (allFinite (audio));
    const auto peak = peakOf (audio);
    INFO ("peak " << juce::Decibels::gainToDecibels (peak) << " dBFS");
    CHECK (peak < 1.0f);
    CHECK (peak > 0.05f);
    CHECK (p.getTelemetry().underruns.load() == 0);

    // Every stroke of the file lands where 120 BPM puts it: SuperFlux on the render against the file's own
    // onsets moved by 100 / 120, ±50 ms (Gate 8c's measure); and a stroke on each of the pattern's notes.
    const auto onsetsOf = [] (const juce::AudioBuffer<float>& b, double fs)
    {
        std::vector<float> mono ((size_t) b.getNumSamples());
        for (int i = 0; i < b.getNumSamples(); ++i)
            mono[(size_t) i] = b.getNumChannels() > 1 ? 0.5f * (b.getSample (0, i) + b.getSample (1, i)) : b.getSample (0, i);
        return analysis::onsetSeconds (analysis::pickOnsets (analysis::odfPeaks (analysis::superFlux (mono, fs)), analysis::deltaOf (50.0)));
    };
    const auto played = onsetsOf (audio, hostRate);
    double fileRate = 0.0;
    std::vector<double> expected;
    for (const auto t : onsetsOf (readAudio (file, &fileRate), rate))
        if (t >= (double) slices.front().start / rate - 0.005)
            expected.push_back ((t - (double) slices.front().start / rate) * fileTempo / 120.0);
    const auto moved = analysis::scoreOnsets (played, analysis::combineOnsets (expected), 0.05);
    INFO ("onsets against the file's at 120 BPM: F " << moved.f << " (" << moved.truePositives << " matched, " << moved.falsePositives
                                                    << " extra, " << moved.falseNegatives << " missed)");
    CHECK (moved.f >= 0.9);
    const auto notes = analysis::scoreOnsets (played, analysis::combineOnsets (noteOns), 0.05);
    INFO ("the pattern's notes: recall " << notes.recall);
    CHECK (notes.recall >= 0.9);
    std::printf ("m2 demo, slice: %d slices at 120 BPM from 100, onsets F %.3f against the file's moved (%d/%d/%d), note recall %.3f\n",
                 (int) noteOns.size(), moved.f, moved.truePositives, moved.falsePositives, moved.falseNegatives, notes.recall);

    keep (audio, "slice-flex-120bpm.wav", seconds);
    p.setPlayHead (nullptr);
}
