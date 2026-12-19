// Gate 4 through the engine (src/dsp/engine/NOTES.md, Click-free events): a 10 s sine of 220 Hz at
// amplitude 0.5 played at its root, the third-difference crest over [event − 5 ms, event + fade +
// 50 ms] against the steady RMS 0.5/√2, every output channel, the worst. The voice that ends plays
// on Main and the voice that starts on Out 2, so each is measured alone; every zone starts at a
// sine peak (the worst start, and the start ramp of every new voice is measured with the event).
// Each row also checks that the engine did what the row is about (the observer's kill and its
// reason), so a row cannot pass by measuring nothing.

#include "support/EngineRig.h"
#include "support/MeasureKit.h"

#include <algorithm>
#include <functional>
#include <map>
#include <optional>

namespace agate::measure
{

namespace
{
    constexpr const char* gate = "clicks";
    constexpr double amplitude = 0.5;
    constexpr double sineHz = 220.0;
    constexpr int keyA = 50, keyB = 52, keyBoth = 57;

    using Reason = engine::VoiceEvent::Reason;
    using Kind = engine::VoiceEvent::Kind;

    struct Files
    {
        MemoryFiles memory;
        juce::File low, high;      // 220 Hz, and 330 Hz for the crossfade's upper layer
    };

    /** The frame of a sine peak about 100 periods in, where every zone starts. */
    std::int64_t peakFrame (double rate) { return (std::int64_t) std::llround (rate / sineHz * 100.25); }

    /** Group A (Main) plays key 50 and group B (Out 2) key 52, the 220 Hz file at their roots, both from a peak. */
    engine::Instrument twoGroups (const Files& f, double rate)
    {
        auto in = bareInstrument();
        in.samples.push_back (sampleOf ("s00000001", f.low));
        in.samples.push_back (sampleOf ("s00000002", f.high));

        auto zoneFor = [&] (const char* id, int key)
        {
            auto z = wholeZone (id, "s00000001", key);
            z.keyLo = z.keyHi = key;
            z.start = peakFrame (rate);
            return z;
        };
        in.groups[0].output = 0;
        in.groups[0].zones.push_back (zoneFor ("z0000000a", keyA));

        engine::Group b;
        b.id = "g0000000b";
        b.name = "B";
        b.output = 1;
        b.zones.push_back (zoneFor ("z0000000b", keyB));
        in.groups.push_back (b);
        return in;
    }

    /** One group, two zones on key 57: A (Main) and B (Out 2). */
    engine::Instrument twoZones (const Files& f, double rate, const char* sampleB)
    {
        auto in = twoGroups (f, rate);
        in.groups.pop_back();
        auto& zones = in.groups[0].zones;
        zones[0].keyLo = zones[0].keyHi = zones[0].rootKey = keyBoth;
        zones[0].output = 0;
        auto b = zones[0];
        b.id = "z0000000b";
        b.sampleId = sampleB;
        b.output = 1;
        zones.push_back (b);
        return in;
    }

    struct Case
    {
        std::string name;
        bool gated = true;
        std::function<engine::Instrument (const Files&, double)> instrument;
        std::function<void (EngineRig&)> setup;         // host parameters
        std::function<std::vector<engine::Event> (double rate, std::int64_t t0, std::int64_t te)> events;
        double fadeSeconds = 0.006;                     // the event's own length, for the window
        std::optional<Reason> expectKill;               // the observer must see a kill for this reason
        std::function<engine::Instrument (const engine::Instrument&)> editAt;   // an edit published at te
        bool streamingHeld = false;                     // the underrun row: streaming, the file held from the start
        std::int64_t teOffset = 0;                      // added to te (a release at a zero crossing)
        int soundsAfter = -1;                           // this bus must carry the sine at full level after the window
    };

    std::vector<Case> cases()
    {
        std::vector<Case> out;
        const auto noSetup = [] (EngineRig&) {};
        const auto steady = [] (const Files& f, double rate) { return twoGroups (f, rate); };
        const auto aThenB = [] (double, std::int64_t t0, std::int64_t te) { return std::vector { events::on (t0, keyA), events::on (te, keyB) }; };

        {
            Case c;
            c.name = "note-on at a non-zero start (sine peak)";
            c.instrument = steady;
            c.setup = noSetup;
            c.events = [] (double, std::int64_t, std::int64_t te) { return std::vector { events::on (te, keyA) }; };
            c.fadeSeconds = 0.002;
            c.soundsAfter = 0;
            out.push_back (c);
        }
        for (const auto release : { 0.0, 0.15 })
            for (const auto zero : { false, true })
            {
                Case c;
                c.name = kit::format ("release %s, at a sine %s", release > 0.0 ? "150 ms" : "0 (the 2 ms floor)", zero ? "zero crossing" : "peak");
                c.instrument = steady;
                c.setup = [release] (EngineRig& r) { r.context.parameters.ampRelease = (float) release; };
                c.events = [] (double, std::int64_t t0, std::int64_t te) { return std::vector { events::on (t0, keyA), events::off (te, keyA) }; };
                c.fadeSeconds = std::max (release, 0.002) * 1.5;
                c.teOffset = zero ? 1 : 0;      // in quarter periods, resolved per rate below
                out.push_back (c);
            }
        {
            Case c;
            c.name = "steal (polyphony 1)";
            c.instrument = [] (const Files& f, double rate)
            {
                auto in = twoGroups (f, rate);
                in.voice.polyphony = 1;
                return in;
            };
            c.setup = noSetup;
            c.events = aThenB;
            c.expectKill = Reason::steal;
            c.soundsAfter = 1;
            out.push_back (c);
        }
        {
            Case c;
            c.name = "choke (class 1 stops group A, 6 ms)";
            c.instrument = [] (const Files& f, double rate)
            {
                auto in = twoGroups (f, rate);
                in.groups[1].choke.chokeClass = 1;
                in.groups[0].choke.chokedBy = 1u;
                return in;
            };
            c.setup = noSetup;
            c.events = aThenB;
            c.expectKill = Reason::choke;
            c.soundsAfter = 1;
            out.push_back (c);
        }
        {
            Case c;
            c.name = "CLAP note choke";
            c.instrument = steady;
            c.setup = noSetup;
            c.events = [] (double, std::int64_t t0, std::int64_t te) { return std::vector { events::on (t0, keyA), events::choke (te, keyA, 0) }; };
            c.expectKill = Reason::noteChoke;
            out.push_back (c);
        }
        {
            Case c;
            c.name = "CC 120 (all sound off)";
            c.instrument = steady;
            c.setup = noSetup;
            c.events = [] (double, std::int64_t t0, std::int64_t te) { return std::vector { events::on (t0, keyA), events::cc (te, 120, 0) }; };
            c.expectKill = Reason::allSoundOff;
            out.push_back (c);
        }
        {
            Case c;
            c.name = "mono re-trigger";
            c.instrument = steady;
            c.setup = [] (EngineRig& r) { r.context.parameters.voiceMode = engine::VoiceMode::mono; };
            c.events = aThenB;
            c.expectKill = Reason::monoRetrigger;
            c.soundsAfter = 1;
            out.push_back (c);
        }
        {
            Case c;
            c.name = "legato hand-over to another zone";
            c.instrument = steady;
            c.setup = [] (EngineRig& r) { r.context.parameters.voiceMode = engine::VoiceMode::legato; };
            c.events = aThenB;
            c.expectKill = Reason::legatoHandOver;
            c.soundsAfter = 1;
            out.push_back (c);
        }
        for (const auto kills : { false, true })
        {
            Case c;
            c.name = kills ? "round-robin change, note polyphony 1 kills the previous" : "round-robin change, the previous plays on";
            c.instrument = [kills] (const Files& f, double rate)
            {
                auto in = twoZones (f, rate, "s00000001");
                in.groups[0].zones[0].rrPosition = 1;
                in.groups[0].zones[1].rrPosition = 2;
                in.groups[0].zones[0].rrLength = in.groups[0].zones[1].rrLength = 2;
                in.groups[0].notePolyphony = kills ? 1 : 0;
                return in;
            };
            c.setup = noSetup;
            c.events = [] (double, std::int64_t t0, std::int64_t te) { return std::vector { events::on (t0, keyBoth), events::on (te, keyBoth) }; };
            if (kills)
                c.expectKill = Reason::notePolyphony;
            c.soundsAfter = 1;
            out.push_back (c);
        }
        {
            Case c;
            c.name = "group crossfade, CC 1 0 to 127 in 250 ms, 220 to 330 Hz";
            c.instrument = [] (const Files& f, double rate)
            {
                auto in = twoZones (f, rate, "s00000002");
                auto& g = in.groups[0];
                g.crossfadeSource = engine::CrossfadeSource::cc;
                g.crossfadeNumber = 1;
                g.zones[0].velFadeOut = 126;
                g.zones[1].velFadeIn = 126;
                return in;
            };
            c.setup = noSetup;
            c.events = [] (double rate, std::int64_t t0, std::int64_t te)
            {
                std::vector<engine::Event> list { events::cc (0, 1, 0), events::on (t0, keyBoth) };
                for (int v = 1; v <= 127; ++v)
                    list.push_back (events::cc (te + (std::int64_t) std::llround (0.25 * rate * v / 127.0), 1, v));
                return list;
            };
            c.fadeSeconds = 0.25;
            c.soundsAfter = 1;
            out.push_back (c);
        }

        // Reported rows.
        {
            Case c;
            c.name = "underrun (streaming, the file held after its head)";
            c.gated = false;
            c.instrument = steady;
            c.setup = noSetup;
            c.events = [] (double, std::int64_t t0, std::int64_t) { return std::vector { events::on (t0, keyA) }; };
            c.expectKill = Reason::underrun;
            c.streamingHeld = true;
            out.push_back (c);
        }
        const auto edit = [&] (const char* name, std::function<engine::Instrument (const engine::Instrument&)> f, std::optional<Reason> kill, double fade)
        {
            Case c;
            c.name = name;
            c.gated = false;
            c.instrument = steady;
            c.setup = noSetup;
            c.events = [] (double, std::int64_t t0, std::int64_t) { return std::vector { events::on (t0, keyA) }; };
            c.editAt = std::move (f);
            c.expectKill = kill;
            c.fadeSeconds = fade;
            out.push_back (c);
        };
        edit ("mute (group A muted by an edit)", [] (const engine::Instrument& i) { auto n = i; n.groups[0].mute = true; return n; }, Reason::edit, 0.006);
        edit ("zone deleted", [] (const engine::Instrument& i) { auto n = i; n.groups[0].zones.clear(); return n; }, Reason::edit, 0.006);
        edit ("zone level -12 dB", [] (const engine::Instrument& i) { auto n = i; n.groups[0].zones[0].levelDb = -12.0f; return n; }, std::nullopt, 0.01);
        edit ("filter 1 off to low-pass (20 kHz)", [] (const engine::Instrument& i)
              {
                  auto n = i;
                  n.voice.filters[0].mode = engine::FilterMode::lowpass;
                  return n;
              }, std::nullopt, 0.005);
        edit ("drive 0 to 0.3", [] (const engine::Instrument& i) { auto n = i; n.voice.drive = 0.3f; return n; }, std::nullopt, 0.002);
        edit ("loop on (forward, one second)", [] (const engine::Instrument& i)
              {
                  auto n = i;
                  auto& z = n.groups[0].zones[0];
                  z.loop.mode = engine::LoopMode::forward;
                  z.loop.start = z.start + 20000;
                  z.loop.end = z.loop.start + 44100;
                  return n;
              }, std::nullopt, 0.01);
        {
            Case c;
            c.name = "poly mode Poly to Mono with two voices";
            c.gated = false;
            c.instrument = steady;
            c.setup = noSetup;
            c.events = [] (double, std::int64_t t0, std::int64_t) { return std::vector { events::on (t0, keyA), events::on (t0, keyB) }; };
            c.expectKill = Reason::modeChange;
            out.push_back (c);
        }
        return out;
    }

    std::vector<Row> runCase (const Case& c, double rate, int block, const Files& shared, const std::string& dumpDir)
    {
        // The underrun row holds its file: a copy of its own, so the other rows' rigs read on.
        Files own;
        if (c.streamingHeld)
        {
            own.low = own.memory.add ("sine220", sineBuffer (sineHz, rate, (std::int64_t) (10.0 * rate), 1, amplitude), rate);
            own.high = own.memory.add ("sine330", sineBuffer (1.5 * sineHz, rate, (std::int64_t) (10.0 * rate), 1, amplitude), rate);
        }
        const auto& files = c.streamingHeld ? own : shared;

        const auto group = kit::format ("%s, block %d", kit::rateName (rate).c_str(), block);
        const auto item = c.name;

        RigSetup setup;
        setup.hostRate = rate;
        setup.readers = files.memory.source();
        if (c.streamingHeld)
        {
            setup.threaded = true;
            setup.streaming.loadIntoRam = false;
            setup.streaming.preloadFrames = 32768;
        }
        EngineRig rig (setup);
        auto instrument = c.instrument (files, rate);
        std::string error;
        if (! rig.load (instrument, &error))
            return { kit::gated (gate, group, item + ": load", 1.0, 0.0, 0.0, 0.0, "", error) };

        c.setup (rig);
        const auto period = rate / sineHz;
        const auto t0 = (std::int64_t) std::llround (0.1 * rate);
        auto te = t0 + (std::int64_t) std::llround (std::round (0.5 * rate / period) * period);
        te += (std::int64_t) std::llround ((double) c.teOffset * period / 4.0);
        const auto total = te + (std::int64_t) ((c.fadeSeconds + 0.3) * rate);

        std::shared_ptr<stream::FaultFile> held;
        if (c.streamingHeld)
        {
            held = files.memory.faults (files.low);
            held->hold();
        }

        auto list = c.events (rate, t0, te);
        const auto modeChange = c.name.rfind ("poly mode", 0) == 0;
        auto edited = false;
        const auto r = rig.render (list, total, { block, 0u, false }, [&] (std::int64_t pos)
                                   {
                                       if (pos + block > te && ! edited)
                                       {
                                           edited = true;
                                           if (c.editAt)
                                               rig.edit (c.editAt (rig.instrument()));
                                           if (modeChange)
                                               rig.context.parameters.voiceMode = engine::VoiceMode::mono;
                                       }
                                   });
        if (held != nullptr)
            held->release();

        if (! dumpDir.empty())
        {
            const auto file = juce::File (dumpDir).getChildFile (juce::File::createLegalFileName (group + " " + item + ".f32"));
            if (auto stream = file.createOutputStream(); stream != nullptr)
            {
                stream->setPosition (0);
                stream->truncate();
                for (std::int64_t i = 0; i < r.frames; ++i)
                    for (const auto ch : { 0, 2 })
                        stream->writeFloat (r.channels[(size_t) ch][(size_t) i]);
            }
        }

        // The window: from 5 ms before the event to 50 ms after its fade; the underrun's event time is the kill the engine reports.
        auto eventAt = te;
        const auto kill = std::find_if (r.voiceEvents.begin(), r.voiceEvents.end(), [&] (const engine::VoiceEvent& e)
                                        { return e.kind == Kind::kill && c.expectKill.has_value() && e.reason == *c.expectKill; });
        if (c.streamingHeld && kill != r.voiceEvents.end())
            eventAt = kill->time;
        const auto from = eventAt - (std::int64_t) (0.005 * rate);
        const auto to = eventAt + block + (std::int64_t) ((c.fadeSeconds + 0.05) * rate);

        double worst = -400.0;
        int worstChannel = 0;
        for (int ch = 0; ch < numChannels; ++ch)
        {
            const auto crest = clickCrestDb (r.channels[(size_t) ch], from, to, amplitude / std::sqrt (2.0));
            if (crest > worst)
            {
                worst = crest;
                worstChannel = ch;
            }
        }

        // What happened, from the observer: the kill the row is about, and the new voice's start.
        std::string note = kit::format ("worst on %s", worstChannel / 2 == 0 ? "Main" : kit::format ("Out %d", worstChannel / 2 + 1).c_str());
        if (c.expectKill.has_value())
            note += kill != r.voiceEvents.end() ? kit::format ("; kill at %+.1f ms, fade %d samples", 1000.0 * (double) (kill->time - te) / rate, kill->fadeSamples)
                                                : "; the expected kill did NOT happen";
        // After the window: what each bus carries, and its own steady crest (a driven sine's harmonics raise it).
        const auto after = std::min (to + (std::int64_t) (0.1 * rate), r.frames);
        auto sounds = c.soundsAfter < 0;
        for (const auto bus : { 0, 1 })
        {
            const auto& y = r.channels[(size_t) (2 * bus)];
            double e = 0.0;
            for (auto i = to; i < after; ++i)
                e += (double) y[(size_t) i] * y[(size_t) i];
            const auto rms = std::sqrt (e / (double) std::max<std::int64_t> (1, after - to));
            if (bus == c.soundsAfter && std::abs (kit::toDb (rms / (amplitude / std::sqrt (2.0)))) < 0.5)
                sounds = true;
            note += rms < 1.0e-6 ? kit::format ("; %s silent after", bus == 0 ? "Main" : "Out 2")
                                 : kit::format ("; %s after: %.1f dB, steady crest %.1f dB", bus == 0 ? "Main" : "Out 2", kit::toDb (rms / (amplitude / std::sqrt (2.0))),
                                                clickCrestDb (y, to, after, amplitude / std::sqrt (2.0)));
        }
        if (r.allocations != 0)
            note += kit::format ("; %ld allocations in process()", r.allocations);

        std::vector<Row> rows;
        const auto happened = (! c.expectKill.has_value() || kill != r.voiceEvents.end()) && sounds;
        if (! sounds)
            note += kit::format ("; %s does NOT carry the new voice", c.soundsAfter == 0 ? "Main" : "Out 2");
        if (c.gated)
            rows.push_back (kit::gated (gate, group, item, happened ? worst : 0.0, -60.0, -std::numeric_limits<double>::infinity(), -60.0, "dB", note));
        else
            rows.push_back (kit::reported (gate, group, item, worst, "dB", note));
        if (c.gated && ! happened)
            rows.back().verdict = Verdict::fail;
        return rows;
    }
} // namespace

std::vector<Row> clicks (const Options& o)
{
    const auto rates = kit::ratesOr (o, o.quick ? std::vector<double> { 48000.0 } : std::vector<double> { 44100.0, 48000.0, 96000.0 });
    const auto blocks = o.quick ? std::vector<int> { 1, 512 } : std::vector<int> { 1, 64, 512 };
    const auto all = cases();

    std::map<double, std::unique_ptr<Files>> files;
    for (const auto rate : rates)
    {
        auto f = std::make_unique<Files>();
        f->low = f->memory.add ("sine220", sineBuffer (sineHz, rate, (std::int64_t) (10.0 * rate), 1, amplitude), rate);
        f->high = f->memory.add ("sine330", sineBuffer (1.5 * sineHz, rate, (std::int64_t) (10.0 * rate), 1, amplitude, 0.0), rate);
        files[rate] = std::move (f);
    }

    std::vector<kit::Job> jobs;
    for (const auto rate : rates)
        for (const auto block : blocks)
            for (const auto& c : all)
                jobs.push_back ([&, rate, block] { return runCase (c, rate, block, *files[rate], o.dumpDir); });
    auto rows = kit::runJobs (jobs, o.jobs);

    // Gate 4's Speed jump is measured on a Flex voice, where the stretcher is: the flex gate's "4 Speed jump" rows.
    rows.push_back (kit::notGated (gate, "Flex", "Flex Speed change", "measured by AgateMeasure flex, rows \"4 Speed jump, rhythmic\" and \"tonal\""));
    return rows;
}

} // namespace agate::measure
