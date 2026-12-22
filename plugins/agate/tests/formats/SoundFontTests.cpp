// Gate 10 for SF2 and SF3 (src/formats/NOTES.md, SF2 and SF3; Round trips and the oracle): the bank
// listing, the mapping of the generated feature bank against hand-written expectations (the
// replacement oracle while ConvertWithMoss cannot run here), FluidR3_GS as SF2 and as SF3, the sample
// reader, and the load report. The renders against FluidSynth are tests/SoundFontRenderTests.cpp.

#include "formats/SoundFont.h"
#include "formats/SoundFontReader.h"
#include "dsp/engine/Modulation.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "common/testing/Allocations.h"

#include <cmath>
#include <cstring>
#include <iostream>

#if JUCE_LINUX || JUCE_MAC || JUCE_BSD
 #include <sys/mman.h>
 #include <unistd.h>
 #define AGATE_GUARD_PAGES 1
#else
 #define AGATE_GUARD_PAGES 0
#endif

using namespace agate;
using namespace agate::formats;
using Catch::Approx;

namespace
{
    juce::File dataFile (const char* relative)
    {
        return juce::File (AGATE_TEST_DATA_DIR).getChildFile ("data/formats").getChildFile (relative);
    }

    juce::File featureBank() { return dataFile ("soundfont/features.sf2"); }
    juce::File fluidSf2() { return dataFile ("fluidr3/FluidR3_GS.sf2"); }
    juce::File fluidSf3() { return dataFile ("fluidr3/FluidR3_GS.sf3"); }

    int presetIndex (const juce::File& file, int bank, int program)
    {
        const auto b = readSoundFontBank (file);
        REQUIRE (b.result.wasOk());
        for (const auto& p : b.presets)
            if (p.bank == bank && p.program == program)
                return p.index;
        FAIL ("no preset " << bank << ":" << program);
        return -1;
    }

    DocumentRead importPreset (const juce::File& file, int bank, int program)
    {
        auto read = importSoundFont (file, presetIndex (file, bank, program));
        INFO (read.result.getErrorMessage());
        REQUIRE (read.result.wasOk());
        return read;
    }

    /** The zone of the instrument that key and velocity select first, with its group. */
    std::pair<const engine::Group*, const engine::Zone*> zoneAt (const engine::Instrument& ins, int key, int velocity = 100)
    {
        for (const auto& g : ins.groups)
            for (const auto& z : g.zones)
                if (key >= z.keyLo && key <= z.keyHi && velocity >= z.velLo && velocity <= z.velHi)
                    return { &g, &z };
        return { nullptr, nullptr };
    }

    const engine::Zone& zoneOn (const engine::Instrument& ins, int key, int velocity = 100)
    {
        const auto [g, z] = zoneAt (ins, key, velocity);
        INFO ("key " << key << " velocity " << velocity);
        REQUIRE (z != nullptr);
        return *z;
    }

    /** The pitch a zone plays at `key`, in semitones above MIDI 0 of a sample at its root. */
    double pitchOf (const engine::Zone& z, int key) { return z.pitchTracking * (key - z.rootKey) + z.fineTune / 100.0; }

    float level (const engine::Instrument& ins, const engine::Zone& z) { return z.levelDb + ins.globals.volume; }

    double ampSustain (const engine::Instrument& ins, const engine::Zone& z) { return ins.globals.ampSustain / 100.0 + z.offsets.envSustain[0]; }
    double ampDecay (const engine::Instrument& ins, const engine::Zone& z) { return ins.globals.ampDecay / 1000.0 + z.offsets.envTime[0][3]; }
    double ampRelease (const engine::Instrument& ins, const engine::Zone& z) { return ins.globals.ampRelease / 1000.0 + z.offsets.envTime[0][4]; }

    const ReportItem* item (const LoadReport& r, const char* code, const char* what = nullptr)
    {
        return r.find (code, what != nullptr ? juce::String::fromUTF8 (what) : juce::String());
    }
} // namespace

TEST_CASE ("SoundFont bank listing reads the presets without the sample data", "[sf2][list]")
{
    const auto bank = readSoundFontBank (fluidSf2());
    REQUIRE (bank.result.wasOk());
    CHECK (bank.versionMajor == 2);
    CHECK (bank.versionMinor == 1);
    CHECK (bank.presets.size() == 33);
    CHECK (bank.copyright.isNotEmpty());

    // Sorted by bank, then program; the drum bank 128 last.
    for (size_t i = 1; i < bank.presets.size(); ++i)
    {
        const auto& a = bank.presets[i - 1];
        const auto& b = bank.presets[i];
        CHECK ((a.bank < b.bank || (a.bank == b.bank && a.program <= b.program)));
    }
    CHECK (bank.presets.back().bank == 128);
    CHECK (bank.presets.back().name == "SFX");

    const auto sf3 = readSoundFontBank (fluidSf3());
    REQUIRE (sf3.result.wasOk());
    CHECK (sf3.versionMajor == 3);
    REQUIRE (sf3.presets.size() == bank.presets.size());
    for (size_t i = 0; i < bank.presets.size(); ++i)
        CHECK (sf3.presets[i].name == bank.presets[i].name);

    const auto features = readSoundFontBank (featureBank());
    REQUIRE (features.result.wasOk());
    CHECK (features.presets.size() == 14);
}

TEST_CASE ("SoundFont dump", "[.dump]")
{
    const auto file = juce::SystemStats::getEnvironmentVariable ("AGATE_SF2", featureBank().getFullPathName());
    const auto bank = readSoundFontBank (juce::File (file));
    REQUIRE (bank.result.wasOk());
    for (const auto& p : bank.presets)
    {
        const auto read = importSoundFont (juce::File (file), p.index);
        std::cout << "== " << p.bank << ":" << p.program << " " << p.name << " (" << read.result.getErrorMessage() << ") groups "
                  << read.report.groups << " zones " << read.report.zones << "\n";
        const auto& ins = read.instrument;
        std::cout << "   amp A/D/S/R " << ins.globals.ampAttack << " " << ins.globals.ampDecay << " " << ins.globals.ampSustain << " "
                  << ins.globals.ampRelease << " decayCurve " << ins.voice.env[0].decayCurve << " filter " << (int) ins.voice.filters[0].mode << " "
                  << ins.globals.filterCutoff[0] << " Hz res " << ins.globals.filterResonance[0] << " slots " << ins.matrix.size() << "\n";
        for (const auto& g : ins.groups)
        {
            std::cout << "   group " << g.name << " choke " << g.choke.chokeClass << "\n";
            for (const auto& z : g.zones)
                std::cout << "     " << z.name << " k " << z.keyLo << "-" << z.keyHi << " v " << z.velLo << "-" << z.velHi << " root " << z.rootKey
                          << " fine " << z.fineTune << " track " << z.pitchTracking << " start " << z.start << " end " << z.end << " loop "
                          << (int) z.loop.mode << " " << z.loop.start << "-" << z.loop.end << " lvl " << z.levelDb << " pan " << z.pan
                          << " cut " << z.offsets.cutoff[0] << "\n";
        }
        for (const auto& m : ins.matrix)
            std::cout << "   slot " << (int) m.source.source << " via " << (int) m.via.source << " -> " << (int) m.target << " " << m.amountAtViaMin
                      << ".." << m.amount << (m.scopeGroupId.isNotEmpty() ? " scoped" : "") << "\n";
        for (const auto& i : read.report.items)
            std::cout << "   [" << (int) i.severity << "] " << i.code << " " << i.what << " x" << i.count << ": " << i.message << "\n";
    }
}

//==============================================================================
// The feature bank against expectations computed by hand from the specification and the FluidSynth
// conventions measured in NOTES.md (SF2 and SF3): attenuation × 0.4, 96 dB over 0…1000 cB of sustain.

namespace
{
    /** The frequency a zone sounds at `key`, for the bank's 220 Hz samples. */
    double hzOf (const engine::Zone& z, int key) { return 220.0 * std::pow (2.0, pitchOf (z, key) / 12.0); }
}

TEST_CASE ("SoundFont levels, pan and velocity", "[sf2][mapping]")
{
    const auto read = importPreset (featureBank(), 0, 0);
    const auto& ins = read.instrument;
    CHECK (level (ins, zoneOn (ins, 60)) == Approx (0.0f).margin (1e-4));
    CHECK (level (ins, zoneOn (ins, 62)) == Approx (-4.0f));     // 100 cB
    CHECK (level (ins, zoneOn (ins, 64)) == Approx (-8.0f));     // 200 cB
    CHECK (level (ins, zoneOn (ins, 66)) == Approx (-19.2f));    // 480 cB
    CHECK (zoneOn (ins, 68).pan == Approx (-0.5f));              // −250
    CHECK (ins.voice.velocityCurve.preset == engine::VelocityPreset::sf2Concave);
    CHECK (ins.voice.velocityCurve.points.empty());
    CHECK (ins.voice.bendUp == 2);

    const auto plus = importPreset (featureBank(), 0, 1);       // preset-level +60 cB, added
    CHECK (level (plus.instrument, zoneOn (plus.instrument, 60)) == Approx (-2.4f));
    CHECK (level (plus.instrument, zoneOn (plus.instrument, 66)) == Approx (-21.6f));
}

TEST_CASE ("SoundFont pitch", "[sf2][mapping]")
{
    const auto read = importPreset (featureBank(), 0, 3);
    const auto& ins = read.instrument;
    CHECK (hzOf (zoneOn (ins, 60), 60) == Approx (392.00).epsilon (1e-4));   // coarse +7 over root override
    CHECK (hzOf (zoneOn (ins, 62), 62) == Approx (287.46).epsilon (1e-4));   // fine −37
    CHECK (zoneOn (ins, 64).pitchTracking == Approx (0.5f));                 // scaleTuning 50
    CHECK (hzOf (zoneOn (ins, 66), 66) == Approx (220.0 * std::pow (2.0, 1.0 / 12.0)).epsilon (1e-4));
    CHECK (hzOf (zoneOn (ins, 74), 74) == Approx (293.66).epsilon (1e-4));   // root override 69
    CHECK (hzOf (zoneOn (ins, 76), 76) == Approx (218.48).epsilon (1e-4));   // chPitchCorrection −12
    CHECK (hzOf (zoneOn (ins, 78), 78) == Approx (164.81).epsilon (1e-4));   // scaleTuning 0 and coarse −5
    CHECK (zoneOn (ins, 78).pitchTracking == Approx (1.0f));                 // one key: the root carries it
    CHECK (zoneOn (ins, 80).rootKey == 80);

    const auto up = importPreset (featureBank(), 0, 4);                     // preset coarse +12
    CHECK (hzOf (zoneOn (up.instrument, 60), 60) == Approx (783.99).epsilon (1e-4));
}

TEST_CASE ("SoundFont volume envelope", "[sf2][mapping]")
{
    const auto read = importPreset (featureBank(), 0, 2);
    const auto& ins = read.instrument;
    const auto s200 = std::pow (10.0, -19.2 / 20.0);
    const auto& a = zoneOn (ins, 60);
    CHECK (ampSustain (ins, a) == Approx (s200).margin (1e-5));
    CHECK (ampDecay (ins, a) == Approx (0.2).margin (1e-5));                 // 1 s · 19.2/96
    CHECK (ins.voice.env[0].decayCurve == Approx (19.2 / 60.0137).margin (1e-4));
    CHECK (ampRelease (ins, a) == Approx (0.5 * 60.0137 / 96.0).margin (1e-5));   // global zone −1200 tc

    const auto& b = zoneOn (ins, 64);
    CHECK (ins.globals.ampAttack / 1000.0 + b.offsets.envTime[0][1] == Approx (0.5).margin (1e-5));
    const auto& c = zoneOn (ins, 66);
    CHECK (ins.voice.env[0].hold + c.offsets.envTime[0][2] == Approx (0.25).margin (1e-5));
    CHECK (ampDecay (ins, c) == Approx (0.1).margin (1e-5));
    const auto& d = zoneOn (ins, 68);
    CHECK (ins.voice.env[0].delay + d.offsets.envTime[0][0] == Approx (0.25).margin (1e-5));
    CHECK (ampRelease (ins, d) == Approx (60.0137 / 96.0).margin (1e-5));
    CHECK (ampDecay (ins, zoneOn (ins, 70)) == Approx (std::pow (2.0, -1000.0 / 1200.0) * 0.2).margin (1e-5));
    CHECK (item (read.report, "keyScaledEnvelope", "keynumToVolEnvDecay") != nullptr);

    // A decay to silence: ENV 1 runs to −60 dB in 60/96 of the time, ENV 3 carries the rest on a Volume slot.
    const auto deep = importPreset (featureBank(), 0, 11);
    const auto& di = deep.instrument;
    const auto& dz = zoneOn (di, 62);
    CHECK (ampDecay (di, dz) == Approx (2.0 * 60.0137 / 96.0).margin (1e-4));
    CHECK (ampSustain (di, dz) == Approx (1.0 / 1001.0).margin (1e-6));
    CHECK (di.voice.env[2].attack == Approx (2.0 * (96.0 - 60.0137) / 96.0).margin (1e-4));
    const auto tail = std::find_if (di.matrix.begin(), di.matrix.end(), [] (const auto& m) { return m.source.source == engine::ModSource::env3; });
    REQUIRE (tail != di.matrix.end());
    CHECK (tail->target == engine::ModTarget::volume);
    CHECK (tail->amount == Approx (-(96.0 - 60.0137)).margin (1e-3));

    const auto mixed = importPreset (featureBank(), 0, 13);
    CHECK (item (mixed.report, "envelopeCurve") != nullptr);
}

TEST_CASE ("SoundFont filter", "[sf2][mapping]")
{
    const auto read = importPreset (featureBank(), 0, 5);
    const auto& ins = read.instrument;
    CHECK (ins.voice.filters[0].mode == engine::FilterMode::lowpass);
    CHECK (ins.globals.filterCutoff[0] == Approx (8.176 * std::pow (2.0, 9000.0 / 1200.0)).epsilon (1e-4));
    CHECK (zoneOn (ins, 60).offsets.cutoff[0] == Approx (0.0f).margin (1e-4));
    const auto& q = zoneOn (ins, 62);
    CHECK (q.offsets.cutoff[0] == Approx (10.0f).margin (1e-4));
    CHECK (q.levelDb == Approx (-5.0f));                                     // Q 100 cB: half the peak
    CHECK (ins.globals.filterResonance[0] / 100.0f + q.offsets.resonance[0] == Approx (10.0f / 29.0309f).margin (1e-3));
    CHECK (zoneOn (ins, 64).offsets.cutoff[0] == Approx (12.0 * std::log2 (20000.0 / 1479.98)).margin (0.01));
    CHECK (zoneOn (ins, 66).offsets.cutoff[0] == Approx (-10.0f).margin (1e-4));
    CHECK (item (read.report, "filterOpen") != nullptr);
}

TEST_CASE ("SoundFont positions, loops, stereo pairs and exclusive classes", "[sf2][mapping]")
{
    const auto pos = importPreset (featureBank(), 0, 7);
    const auto& a = zoneOn (pos.instrument, 60);
    CHECK (a.start == 100);
    CHECK (a.loop.mode == engine::LoopMode::forward);
    CHECK (a.loop.start == 7056);
    CHECK (a.loop.end == 10584);
    const auto& b = zoneOn (pos.instrument, 62);
    CHECK (b.end == 10025);
    CHECK (b.loop.mode == engine::LoopMode::off);
    CHECK (item (pos.report, "badLoop") != nullptr);

    const auto stereo = importPreset (featureBank(), 0, 6);
    const auto& si = stereo.instrument;
    const auto* pair = si.findSample (zoneOn (si, 60).sampleId);
    REQUIRE (pair != nullptr);
    CHECK (pair->container.type == engine::SampleContainer::Type::sf2);
    CHECK (pair->container.pair >= 0);
    CHECK (si.findSample (zoneOn (si, 62).sampleId)->container.pair == -1);
    CHECK (item (stereo.report, "stereoSplit") != nullptr);

    const auto kit = importPreset (featureBank(), 128, 0);
    const auto& ki = kit.instrument;
    const auto [g42, z42] = zoneAt (ki, 42, 40);
    REQUIRE (g42 != nullptr);
    CHECK (g42->choke.chokeClass == 1);
    CHECK (g42->choke.isChokedBy (1));
    CHECK (z42->velHi == 63);
    CHECK (zoneOn (ki, 42, 100).velLo == 64);
    CHECK (zoneAt (ki, 46).first == g42);
    CHECK (zoneAt (ki, 36).first->choke.chokeClass == 0);
    CHECK (zoneAt (ki, 90).second == nullptr);
    CHECK (item (kit.report, "emptyZone") != nullptr);
    CHECK (item (kit.report, "partitioned") != nullptr);
}

TEST_CASE ("SoundFont modulation partitions groups and scopes their slots", "[sf2][mapping]")
{
    const auto read = importPreset (featureBank(), 0, 9);
    const auto& ins = read.instrument;
    CHECK (ins.groups.size() == 3);
    CHECK (item (read.report, "partitioned") != nullptr);
    CHECK (ins.matrix.size() <= (size_t) engine::numMatrixSlots);
    int scoped = 0;
    for (const auto& m : ins.matrix)
        if (m.scopeGroupId.isNotEmpty())
        {
            ++scoped;
            CHECK (std::any_of (ins.groups.begin(), ins.groups.end(), [&] (const auto& g) { return g.id == m.scopeGroupId; }));
        }
    CHECK (scoped > 0);
}

TEST_CASE ("SoundFont load report lists every unsupported item once with its count", "[sf2][report]")
{
    const auto read = importPreset (featureBank(), 0, 10);
    const auto& r = read.report;
    CHECK (r.format == "sf2");

    struct Expected { const char* code; const char* what; int count; };
    const Expected expected[] {
        { "ignoredAtPresetLevel", "startAddrsOffset", 1 }, { "ignoredZone", nullptr, 1 },
        { "ignoredGenerator", "unused1", 4 }, { "ignoredGenerator", "chorusEffectsSend", 4 }, { "ignoredGenerator", "reverbEffectsSend", 4 },
        { "unsupportedGenerator", "velocity", 1 }, { "romSample", nullptr, 1 }, { "keynum", "keynum", 1 },
        { "keyScaledEnvelope", "keynumToVolEnvHold", 1 },
        { "unsupportedModulator", "pitch wheel sensitivity \xe2\x86\x92 pan", 1 }, { "unsupportedModulator", "velocity \xe2\x86\x92 decayVolEnv", 1 },
    };
    for (const auto& e : expected)
    {
        INFO (e.code << " " << (e.what != nullptr ? e.what : ""));
        const auto* i = item (r, e.code, e.what);
        REQUIRE (i != nullptr);
        CHECK (i->count == e.count);
        const auto same = std::count_if (r.items.begin(), r.items.end(), [&] (const auto& x) { return x.code == i->code && x.what == i->what; });
        CHECK (same == 1);
    }
    CHECK (r.items.size() == std::size (expected));
}

TEST_CASE ("SoundFont SF3 maps as its SF2 source does", "[sf2][sf3]")
{
    const auto sf2 = readSoundFontBank (fluidSf2());
    for (const auto& p : sf2.presets)
    {
        INFO (p.bank << ":" << p.program << " " << p.name);
        const auto a = importSoundFont (fluidSf2(), p.index);
        const auto b = importSoundFont (fluidSf3(), presetIndex (fluidSf3(), p.bank, p.program));
        REQUIRE (a.result.wasOk());
        REQUIRE (b.result.wasOk());
        CHECK (b.instrument.meta.importedFrom->format == "sf3");
        REQUIRE (a.instrument.groups.size() == b.instrument.groups.size());
        for (size_t g = 0; g < a.instrument.groups.size(); ++g)
        {
            const auto& za = a.instrument.groups[g].zones;
            const auto& zb = b.instrument.groups[g].zones;
            REQUIRE (za.size() == zb.size());
            for (size_t z = 0; z < za.size(); ++z)
            {
                CHECK (za[z].keyLo == zb[z].keyLo);
                CHECK (za[z].keyHi == zb[z].keyHi);
                CHECK (za[z].velLo == zb[z].velLo);
                CHECK (za[z].rootKey == zb[z].rootKey);
                CHECK (za[z].fineTune == Approx (zb[z].fineTune));
                CHECK (za[z].levelDb == Approx (zb[z].levelDb));
                CHECK (za[z].loop.mode == zb[z].loop.mode);
                if (za[z].loop.mode != engine::LoopMode::off)
                    CHECK (std::abs ((za[z].loop.end - za[z].loop.start) - (zb[z].loop.end - zb[z].loop.start)) <= 1);
            }
        }
    }
}

TEST_CASE ("SoundFont samples read in place: PCM exactly, SF3 decoded", "[sf2][reader]")
{
    // Feature bank sample 0: 'sine 220', 0.5 · sin at 44.1 kHz, 11025 frames, 16-bit.
    auto reader = openSoundFontSample (featureBank(), 0, -1);
    REQUIRE (reader != nullptr);
    CHECK (reader->lengthInFrames == 11025);
    CHECK (reader->sampleRate == Approx (44100.0));
    std::vector<float> frames (11025);
    float* dest[] { frames.data() };
    std::int64_t done = 0;
    while (done < 11025)
    {
        const auto n = reader->read (dest, 1, done, (int) std::min<std::int64_t> (4096, 11025 - done));
        REQUIRE (n > 0);
        dest[0] += n;
        done += n;
    }
    double worst = 0.0;
    for (int i = 0; i < 11025; ++i)
    {
        const auto expected = std::round (0.5 * 32767.0 * std::sin (2.0 * juce::MathConstants<double>::pi * 220.0 * i / 44100.0)) / 32768.0;
        worst = std::max (worst, std::abs (frames[(size_t) i] - expected));
    }
    CHECK (worst < 1e-6);

    // A stereo pair reads as two channels.
    const auto stereo = importPreset (featureBank(), 0, 6);
    const auto* ref = stereo.instrument.findSample (zoneOn (stereo.instrument, 60).sampleId);
    auto pair = openSoundFontSample (featureBank(), ref->container.index, ref->container.pair);
    REQUIRE (pair != nullptr);
    CHECK (pair->numChannels == 2);

    // SF3: the decoded sample against the SF2 original, within the codec's error.
    auto pcm = openSoundFontSample (fluidSf2(), 0, -1);
    auto ogg = openSoundFontSample (fluidSf3(), 0, -1);
    REQUIRE (pcm != nullptr);
    REQUIRE (ogg != nullptr);
    CHECK (std::abs (pcm->lengthInFrames - ogg->lengthInFrames) <= 1);
    const auto n = (int) std::min<std::int64_t> ({ pcm->lengthInFrames, ogg->lengthInFrames, 44100 });
    std::vector<float> x ((size_t) n), y ((size_t) n);
    float* px[] { x.data() };
    float* py[] { y.data() };
    REQUIRE (pcm->read (px, 1, 0, n) == n);
    REQUIRE (ogg->read (py, 1, 0, n) == n);
    auto snrAt = [&] (int lag)
    {
        double signal = 0.0, error = 0.0;
        for (int i = 8; i < n - 8; ++i)
        {
            const auto a = (double) x[(size_t) i], b = (double) y[(size_t) (i + lag)];
            signal += a * a;
            error += (a - b) * (a - b);
        }
        return 10.0 * std::log10 (signal / std::max (error, 1e-30));
    };
    auto best = 0;
    for (int lag = -4; lag <= 4; ++lag)
        if (snrAt (lag) > snrAt (best))
            best = lag;
    std::cout << "SF3 sample 0 decoded against SF2: " << snrAt (0) << " dB SNR over " << n << " frames (best lag " << best << ")\n";
    CHECK (best == 0);
    CHECK (snrAt (0) > 15.0);   // libvorbis -q 4 on this sample (NOTES.md, SF2 and SF3, Test material)
}

//==============================================================================
namespace
{
    /** Room for inputs between two pages that fault when read (POSIX); the copy ends at the trailing one. */
    class GuardedBuffer
    {
    public:
        explicit GuardedBuffer (size_t capacity)
        {
           #if AGATE_GUARD_PAGES
            page = (size_t) sysconf (_SC_PAGESIZE);
            dataPages = (capacity + page - 1) / page + 1;
            total = (dataPages + 2) * page;
            auto* p = mmap (nullptr, total, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
            REQUIRE (p != MAP_FAILED);
            base = static_cast<char*> (p);
            REQUIRE (mprotect (base, page, PROT_NONE) == 0);
            REQUIRE (mprotect (base + (dataPages + 1) * page, page, PROT_NONE) == 0);
           #else
            fallback.resize (capacity);
           #endif
        }

        ~GuardedBuffer()
        {
           #if AGATE_GUARD_PAGES
            munmap (base, total);
           #endif
        }

        GuardedBuffer (const GuardedBuffer&) = delete;
        GuardedBuffer& operator= (const GuardedBuffer&) = delete;

        char* place (const void* bytes, size_t size)
        {
           #if AGATE_GUARD_PAGES
            auto* at = base + page + dataPages * page - size;
            std::memcpy (at, bytes, size);
            return at;
           #else
            std::memcpy (fallback.data(), bytes, size);
            return fallback.data();
           #endif
        }

    private:
       #if AGATE_GUARD_PAGES
        size_t page = 0, dataPages = 0, total = 0;
        char* base = nullptr;
       #else
        std::vector<char> fallback;
       #endif
    };

    struct FuzzTally
    {
        int copies = 0, refused = 0;
        long long cleanBytes = 0, worstBytes = 0;
    };

    void fuzzOne (const char* data, size_t size, const juce::File& file, int preset, FuzzTally& t)
    {
        ++t.copies;
        myzel::testing::CountAllocations count;
        const auto bank = readSoundFontBank (data, size);
        const auto read = importSoundFont (data, size, preset, file);
        count.stop();
        t.worstBytes = std::max (t.worstBytes, count.bytes());
        if (read.result.failed())
            ++t.refused;
        else
            for (const auto& g : read.instrument.groups)
                for (const auto& z : g.zones)
                    CHECK (z.keyLo <= z.keyHi);
        juce::ignoreUnused (bank);
    }

    /** Every RIFF chunk header's offset, walking LISTs. */
    void chunkHeaders (const unsigned char* d, size_t begin, size_t end, std::vector<size_t>& out)
    {
        for (auto at = begin; at + 8 <= end;)
        {
            out.push_back (at);
            std::uint32_t size = 0;
            std::memcpy (&size, d + at + 4, 4);
            if (std::memcmp (d + at, "LIST", 4) == 0 || std::memcmp (d + at, "RIFF", 4) == 0)
                chunkHeaders (d, at + 12, std::min (end, at + 8 + (size_t) size), out);
            at += 8 + (size_t) size + (size & 1u);
        }
    }

    FuzzTally fuzzFile (const juce::File& file)
    {
        juce::MemoryBlock bytes;
        REQUIRE (file.loadFileAsData (bytes));
        const auto* d = static_cast<const char*> (bytes.getData());
        const auto size = bytes.getSize();
        const auto presets = readSoundFontBank (d, size).presets.size();
        REQUIRE (presets > 0);

        GuardedBuffer buffer (size);
        FuzzTally t;
        juce::Random random ((juce::int64) size);
        auto presetFor = [&] (int i) { return (int) ((size_t) i % presets); };

        fuzzOne (buffer.place (d, size), size, file, 0, t);
        t.cleanBytes = t.worstBytes;

        // Truncated: every byte under 4 kB, else 10,000 random lengths.
        const auto cuts = size < 4096 ? (int) size : 10000;
        for (int i = 0; i < cuts; ++i)
        {
            const auto cut = size < 4096 ? (size_t) i : (size_t) random.nextInt64() % size;
            fuzzOne (buffer.place (d, cut), cut, file, presetFor (i), t);
        }

        // Bit-flipped at 10,000 random positions.
        std::vector<char> copy (d, d + size);
        for (int i = 0; i < 10000; ++i)
        {
            const auto at = (size_t) random.nextInt64() % size;
            const auto old = copy[at];
            copy[at] = (char) (copy[at] ^ (1 << random.nextInt (8)));
            fuzzOne (buffer.place (copy.data(), size), size, file, presetFor (i), t);
            copy[at] = old;
        }

        // Size-lied: every chunk's size field set to 0, odd, one over, 2³¹ and 0xFFFFFFF0.
        std::vector<size_t> headers;
        chunkHeaders (reinterpret_cast<const unsigned char*> (d), 0, size, headers);
        REQUIRE (headers.size() > 10);
        for (const auto h : headers)
        {
            std::uint32_t original = 0;
            std::memcpy (&original, d + h + 4, 4);
            for (const std::uint32_t lie : { 0u, 1u, original + 1u, original + 46u, original - 2u, 0x80000000u, 0xFFFFFFF0u })
            {
                std::memcpy (copy.data() + h + 4, &lie, 4);
                for (int p = 0; p < (int) std::min<size_t> (presets, 3); ++p)
                    fuzzOne (buffer.place (copy.data(), size), size, file, p, t);
            }
            std::memcpy (copy.data() + h + 4, &original, 4);
        }
        return t;
    }
} // namespace

TEST_CASE ("SoundFont hostile inputs: truncated, bit-flipped and size-lied copies", "[sf2][fuzz]")
{
    for (const auto& file : { featureBank(), fluidSf3(), fluidSf2() })
    {
        INFO (file.getFileName());
        const auto t = fuzzFile (file);
        std::cout << file.getFileName() << ": " << t.copies << " copies, " << t.refused << " refused; allocation intact " << t.cleanBytes
                  << " bytes, worst " << t.worstBytes << " (" << (double) t.worstBytes / (double) file.getSize() << " x the input)\n";
        // Gate 10's bound (NOTES.md, SF2 and SF3, Robustness).
        CHECK (t.worstBytes <= 4 * file.getSize());
    }
}
