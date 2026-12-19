#include "dsp/engine/Engine.h"

#include "dsp/engine/Mpe.h"
#include "dsp/engine/Selection.h"
#include "dsp/engine/SnapshotBuild.h"
#include "dsp/stream/VoiceSource.h"

#include "common/dsp/Blocks.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include <algorithm>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstring>
#include <mutex>
#include <numbers>

namespace agate::engine
{

namespace
{
    constexpr int tickSamples = player::tickSamples;
    constexpr int maxNotes = 1024;
    constexpr int maxDraining = 8;
    constexpr int releaseQueueCapacity = 64;
    constexpr int maxRetiredLocal = 16;
    constexpr int maxNoteEnds = 512;
    constexpr int maxChains = maxGroups;

    constexpr double killSeconds = 0.006;
    constexpr double underrunFadeSeconds = 0.002;
    constexpr double startRampSeconds = 0.002;
    constexpr double youngVoiceSeconds = 0.05;
    constexpr double sampleStartReachSeconds = 20.0;

    enum class SlotState : std::uint8_t
    {
        idle,
        held,
        released,
        killing
    };

    enum class Phase : std::uint8_t
    {
        attack,
        release,        // the note's gate closed: release groups without releaseIgnoresSustain
        releaseKey      // the key went up: release groups with releaseIgnoresSustain
    };

    void approach (float& x, float target, float a) noexcept
    {
        // Settled to the bit, the step below would leave x as it is.
        if (std::bit_cast<std::uint32_t> (x) == std::bit_cast<std::uint32_t> (target))
            return;

        const auto d = target - x;
        x = std::abs (d) <= 1.0e-6f ? target : x + a * d;
    }

    float tickCoefficient (double seconds, double rate) noexcept
    {
        return (float) (1.0 - std::exp (-(double) tickSamples / (seconds * rate)));
    }

    bool sameLoop (const player::LoopSpec& a, const player::LoopSpec& b) noexcept
    {
        return a.mode == b.mode && a.start == b.start && a.end == b.end && a.crossfade == b.crossfade
            && a.shape == b.shape && juce::exactlyEqual (a.correlation, b.correlation);
    }

    bool matches (int pattern, int value) noexcept { return pattern < 0 || pattern == value; }

    /** CC 7 and 11's law, 40·log10 (v/127) dB, is (v/127)²; exactly 1 at 127. */
    double ccVolumeGain (int value) noexcept
    {
        const auto x = (double) value / 127.0;
        return value >= 127 ? 1.0 : x * x;
    }

    struct Note
    {
        bool used = false;
        int key = 0, channel = 0;
        std::int32_t noteId = -1;
        float velocity = 0.0f;
        std::int64_t onTime = 0;
        std::uint64_t serial = 0;
        bool keyDown = false;           // the key is physically down
        bool sustained = false;         // the key is up and a pedal holds the gate
        bool latched = false;           // sostenuto caught it while it was down
        bool released = false;          // the gate closed
        bool member = false;            // on an MPE member channel
        bool keySwitch = false;         // a key-switch key: it plays nothing and ends at its note-off
        int busy = 0;                   // voices are being started for it: it cannot end now
        int voices = 0;

        NoteSources sources, targets;
        float bend = 0.0f, bendTarget = 0.0f;           // MPE member bend, −1…+1
        float tuning = 0.0f, tuningTarget = 0.0f;       // CLAP, semitones
        float volume = 1.0f, volumeTarget = 1.0f;       // CLAP, linear
        float pan = 0.5f, panTarget = 0.5f;             // CLAP, 0…1
    };

    struct Slot
    {
        stream::VoiceSource source;
        std::unique_ptr<voice::VoiceProcessor> dsp;

        SlotState state = SlotState::idle;
        const EngineSnapshot* owner = nullptr;          // started under it: its SampleData stays alive
        const EngineSnapshot* settings = nullptr;       // the VoiceProcessor's settings and matrix: owner, or the last snapshot it was remapped to
        int zone = -1, group = -1;                      // in the current snapshot; zone −1: its zone is gone
        Handle zoneHandle = noHandle;
        std::uint64_t fileId = 0;
        int note = -1;
        int key = 60;
        int bus = 0;
        float velocity = 0.0f;
        float coordinate = 127.0f;                      // the selection velocity, the crossfade coordinate of a velocity source
        float ampVelocityGain = 1.0f;
        float releaseGain = 1.0f;
        double glideKeys = 0.0, glideSpan = 0.0;        // keys still to glide (signed), and the whole interval
        bool ungated = false, releaseVoice = false;
        std::int64_t startTime = 0;
        std::uint64_t serial = 0;
        float level = 0.0f;
        float staticNoVelocity = 1.0f;

        const stream::SampleData* data = nullptr;
        player::PlayRegion region;
        player::LoopSpec loop;

        voice::VoiceControl control;
        std::uint64_t controlEpoch = 0;                 // the inputs control was made from (NOTES.md, Performance): 0 never
        int controlZone = -1, controlKey = -1;
        const stream::SampleData* ratioData = nullptr;  // ratioOfPitch was made from this file and pitch; null: none yet
        double ratioPitch = 0.0, ratioOfPitch = 1.0;
        voice::VoiceStart start;                        // kept for a relaunch at the start sample
        std::int64_t offset = 0;
        float gainL = 1.0f, gainR = 1.0f;
        double ratio = 1.0;
        double flexSpeed = 1.0;
        flex::Config flexConfig;                        // when its source plays Flex: its stretcher slot's
    };

    struct SelectOptions
    {
        Phase phase = Phase::attack;
        bool glide = false;
        double glideFrom = 0.0;         // a key, possibly between keys
        bool legato = false;            // replace the hand-over victims only
    };

    struct VoiceArgs
    {
        float velocity = 0.0f;
        int selectionVelocity = 127;
        float startFraction = 0.0f;
        float releaseGain = 1.0f;
        bool releaseVoice = false;
        int handOver = -1;
        bool glide = false;
        double glideFrom = 0.0;
    };
} // namespace

//==============================================================================
struct Engine::Impl
{
    explicit Impl (EngineParts p)
        : parts (std::move (p))
    {
        jassert (parts.players != nullptr && parts.voices != nullptr);
        chainCounter.assign ((size_t) maxChains * numKeys, 0);
        chainLast.assign ((size_t) maxChains * numKeys, 0);
        zoneCounter.assign ((size_t) maxGroups * numKeys, 0);
        zoneCounterSpare.assign ((size_t) maxGroups * numKeys, 0);
        resetState();
    }

    ~Impl()
    {
        for (auto& v : slots)
            v.source.stop();

        if (parts.stream != nullptr)
            parts.stream->syncWithLoader();

        delete pending.exchange (nullptr);
        delete current;

        for (int i = 0; i < numDraining; ++i)
            delete draining[(size_t) i];
        for (int i = 0; i < numRetiredLocal; ++i)
            delete retiredLocal[(size_t) i];

        const auto scope = releaseFifo.read (releaseFifo.getNumReady());
        scope.forEach ([this] (int i) { delete releaseQueue[(size_t) i]; });
    }

    //==============================================================================
    void prepare (double sampleRate, int maximumBlockSize)
    {
        rate = sampleRate;
        maxBlock = std::max (1, maximumBlockSize);

        parts.players->prepare (rate);
        parts.voices->prepare (rate, maxBlock);

        for (auto& v : slots)
            v.source.stop();

        slots.clear();
        slots.resize ((size_t) maxPoolVoices);
        for (auto& v : slots)
        {
            v.source = stream::VoiceSource (parts.players->create(), parts.stream.get());
            v.dsp = parts.voices->createVoice();
            v.dsp->prepare (rate, maxBlock);
        }

        instrumentModulation = parts.voices->createInstrumentModulation();
        instrumentModulation->prepare (rate);

        coeffCc = tickCoefficient (0.005, rate);
        coeffBend = tickCoefficient (0.002, rate);
        coeffMacro = tickCoefficient (0.010, rate);
        coeffExpression = tickCoefficient (0.002, rate);
        busCoefficient = 1.0 - std::exp (-1.0 / (0.001 * rate));
        killSamples = std::max (1, (int) std::lround (killSeconds * rate));
        underrunSamples = std::max (1, (int) std::lround (underrunFadeSeconds * rate));
        rampSamples = std::max (1, (int) std::lround (startRampSeconds * rate));
        youngSamples = (std::int64_t) std::llround (youngVoiceSeconds * rate);

        prepared = true;
        reset();
    }

    //==============================================================================
    void publish (std::unique_ptr<EngineSnapshot> s)
    {
        delete pending.exchange (s.release(), std::memory_order_acq_rel);
    }

    void collectGarbage()
    {
        {
            const auto scope = releaseFifo.read (releaseFifo.getNumReady());
            scope.forEach ([this] (int i) { waiting.emplace_back (releaseQueue[(size_t) i]); });
        }

        // Every voice of a retired snapshot has stopped its ring; a loader round begun before that may
        // still read the snapshot's samples, and none after it (../stream/NOTES.md, Rings, Lifetime).
        // The pool itself may live on in the current snapshot.
        if (! waiting.empty() && parts.stream != nullptr)
            parts.stream->syncWithLoader();

        waiting.clear();
    }

    //==============================================================================
    void resetState() noexcept
    {
        now = 0;
        nextTick = 0;
        serial = 0;

        ccRaw.fill (0);
        ccRaw[7] = 127;
        ccRaw[10] = 64;
        ccRaw[11] = 127;
        for (size_t i = 0; i < (size_t) numCcs; ++i)
            ccTarget[i] = (float) ccRaw[i] / 127.0f;

        instrument = {};
        instrument.cc = ccTarget;
        bendRaw = bendTarget = aftertouchTarget = modWheelTarget = 0.0f;
        modMsb = modLsb = 0;
        sustainDown = sostenutoDown = false;
        ccPan = 0.0f;
        cc7 = cc11 = 1.0;
        chanBend.fill (0.0f);
        chanPressure.fill (0.0f);
        chanSlide.fill (0.5f);
        rpnMsb.fill (127);
        rpnLsb.fill (127);

        keysDown.fill (0);
        playableDown = 0;
        previousKey = -1;
        lastKeySwitch = loadedKeySwitch;
        publishKeySwitch();

        for (auto& n : notes)
            n = {};
        numLive = 0;
        numFree = maxNotes;
        for (int i = 0; i < maxNotes; ++i)
            freeNotes[(size_t) i] = maxNotes - 1 - i;
        stackSize = 0;
        monoNote = -1;
        lastNoteKey = -1.0;
        firstNotePending = false;

        std::fill (chainCounter.begin(), chainCounter.end(), (std::uint16_t) 0);
        std::fill (chainLast.begin(), chainLast.end(), (std::uint8_t) 0);
        std::fill (zoneCounter.begin(), zoneCounter.end(), (std::uint16_t) 0);

        const auto seed = current != nullptr ? current->voice.seed : 0x41474154u;
        noteRng.setSeed (seed);
        roundRobinRng.setSeed (seed ^ 0x9e3779b9u);

        anchor = {};
        wasPlaying = false;
        snapSmoothers = true;
        busGain1 = busGain2 = busTarget = 1.0;
        numEnds = 0;
    }

    void reset() noexcept
    {
        takeSnapshot();

        for (int i = 0; i < numActive; ++i)
        {
            auto& v = slots[(size_t) active[(size_t) i]];
            v.source.stop();
            v.state = SlotState::idle;
        }

        numActive = 0;
        releaseDrained();
        resetState();

        if (instrumentModulation != nullptr)
            instrumentModulation->reset();

        for (auto& t : telemetry.voices)
        {
            t.zoneAndFrame.store (0, std::memory_order_relaxed);
            t.level.store (0.0f, std::memory_order_relaxed);
        }
        telemetry.activeVoices.store (0, std::memory_order_relaxed);
    }

    //==============================================================================
    void process (EventList events, const BlockContext& ctx, const OutputBuses& out, int numFrames) noexcept
    {
        juce::ScopedNoDenormals noDenormals;
        numEnds = 0;
        blockStart = now;

        if (numFrames <= 0)
            return;

        // Not prepared, or no Main: silence, and the clock stays on its grid.
        if (! prepared || out.channels[0][0] == nullptr || out.channels[0][1] == nullptr)
        {
            for (int b = 0; b < numOutputBuses; ++b)
                if (out.enabled (b))
                    for (auto* c : out.channels[(size_t) b])
                        if (c != nullptr)
                            std::fill (c, c + numFrames, 0.0f);
            return;
        }

        takeSnapshot();
        releaseDrained();
        readParameters (ctx);

        for (int b = 0; b < numOutputBuses; ++b)
            busMap[(size_t) b] = out.enabled (b) && out.channels[(size_t) b][1] != nullptr ? b : 0;

        int pos = 0;
        size_t next = 0;
        auto timeOf = [&] (const Event& e) { return std::clamp ((int) e.time, 0, numFrames - 1); };

        while (pos < numFrames)
        {
            const auto t = now + pos;

            if (t == nextTick)
            {
                tick (t);
                nextTick += tickSamples;
            }

            while (next < events.size() && timeOf (events[next]) <= pos)
                apply (events[next++], t);

            auto end = (int) std::min<std::int64_t> (numFrames, pos + (nextTick - t));
            if (next < events.size())
                end = std::min (end, timeOf (events[next]));

            render (out, pos, end - pos);
            pos = end;
        }

        now += numFrames;
        publishTelemetry();
    }

    //==============================================================================
    void takeSnapshot() noexcept
    {
        if (numDraining >= maxDraining || numRetiredLocal >= maxRetiredLocal)
            return;

        auto* next = pending.exchange (nullptr, std::memory_order_acq_rel);
        if (next == nullptr)
            return;

        auto* old = current;
        current = next;
        ++controlEpoch;

        for (int i = 0; i < numActive; ++i)
        {
            const auto s = active[(size_t) i];
            auto& v = slots[(size_t) s];
            if (v.zone < 0)
                continue;

            const auto zi = next->zoneIndex (v.zoneHandle);
            const bool keeps = zi >= 0 && next->zones[(size_t) zi].sample >= 0 && next->zones[(size_t) zi].fileId == v.fileId
                            && next->groups[(size_t) next->zones[(size_t) zi].group].audible;

            if (keeps)
            {
                v.zone = zi;
                v.group = next->zones[(size_t) zi].group;
                v.settings = next;
                v.dsp->remap (next->voice, v.group);
            }
            else
            {
                v.zone = -1;
                kill (s, killSamples, VoiceEvent::Reason::edit, now);
            }
        }

        if (old != nullptr)
            draining[(size_t) numDraining++] = old;

        // A new epoch is a load: its saved latch. A key-switch edit within one: the new default.
        const auto& ks = next->voice.keySwitch;
        const auto& oldKs = old != nullptr ? old->voice.keySwitch : std::optional<KeySwitchRange> {};
        if (old == nullptr || next->keySwitchEpoch != old->keySwitchEpoch)
            lastKeySwitch = loadedKeySwitch = ks ? ks->loadedKey() : -1;
        else if (ks.has_value() != oldKs.has_value() || (ks && ! ks->sameKeys (*oldKs)))
            lastKeySwitch = loadedKeySwitch = ks ? ks->defaultKey : -1;
        publishKeySwitch();

        if (old == nullptr || old->chainSignature != next->chainSignature)
        {
            std::fill (chainCounter.begin(), chainCounter.end(), (std::uint16_t) 0);
            std::fill (chainLast.begin(), chainLast.end(), (std::uint8_t) 0);
        }

        if (old != nullptr)
            carryZoneCounters (*old, *next);

        if (old == nullptr)
        {
            noteRng.setSeed (next->voice.seed);
            roundRobinRng.setSeed (next->voice.seed ^ 0x9e3779b9u);
        }

        if (! sessionMpe)
            mpe = MpeLayout::fromMode (next->voice.mpe);

        // A load's starting CCs arrive as the messages would, on a channel outside an MPE zone's members.
        if (old == nullptr || next->loadEpoch != old->loadEpoch)
        {
            const auto channel = mpe.isMember (0) ? 15 : 0;
            for (const auto& [number, value] : next->initialCcs)
                if (number < 120)
                    controlChange (channel, number, value, now);
        }

        telemetry.polyphony.store (next->voice.polyphony, std::memory_order_relaxed);
        telemetry.memoryBytes.store (next->memoryBytes, std::memory_order_relaxed);
    }

    /** Zone round-robin counters belong to a group, not to its index: they follow it when groups are inserted or reordered. */
    void carryZoneCounters (const EngineSnapshot& old, const EngineSnapshot& next) noexcept
    {
        bool moved = old.groups.size() != next.groups.size();
        for (size_t gi = 0; gi < next.groups.size() && ! moved; ++gi)
            moved = old.groups[gi].handle != next.groups[gi].handle;

        if (! moved)
            return;

        for (size_t gi = 0; gi < next.groups.size(); ++gi)
        {
            const auto from = old.groupIndex (next.groups[gi].handle);
            auto* row = zoneCounterSpare.data() + gi * numKeys;
            if (from >= 0)
                std::copy_n (zoneCounter.data() + (size_t) from * numKeys, numKeys, row);
            else
                std::fill_n (row, numKeys, (std::uint16_t) 0);
        }

        std::swap (zoneCounter, zoneCounterSpare);
    }

    void releaseDrained() noexcept
    {
        while (numRetiredLocal > 0 && releaseFifo.getFreeSpace() > 0)
            pushRelease (retiredLocal[(size_t) --numRetiredLocal]);

        for (int d = 0; d < numDraining;)
        {
            auto* s = draining[(size_t) d];
            bool used = false;
            for (int i = 0; i < numActive && ! used; ++i)
                used = slots[(size_t) active[(size_t) i]].owner == s || slots[(size_t) active[(size_t) i]].settings == s;

            if (used || (releaseFifo.getFreeSpace() == 0 && numRetiredLocal >= maxRetiredLocal))
            {
                ++d;
                continue;
            }

            if (releaseFifo.getFreeSpace() > 0)
                pushRelease (s);
            else
                retiredLocal[(size_t) numRetiredLocal++] = s;

            draining[(size_t) d] = draining[(size_t) --numDraining];
        }
    }

    void pushRelease (EngineSnapshot* s) noexcept
    {
        const auto scope = releaseFifo.write (1);
        scope.forEach ([this, s] (int i) { releaseQueue[(size_t) i] = s; });
    }

    bool playable() const noexcept { return current != nullptr && current->matrix != nullptr; }

    //==============================================================================
    void readParameters (const BlockContext& ctx) noexcept
    {
        const auto oldMode = context.parameters.voiceMode;
        context = ctx;
        const auto& p = context.parameters;
        tier = ctx.offline ? player::Tier::render : p.quality;

        for (size_t f = 0; f < (size_t) numFilters; ++f)
            cutoffSemitones[f] = semitonesOfHz (p.filterCutoff[f]);

        const ControlParameters seen { cutoffSemitones, p.filterResonance, { p.ampAttack, p.ampDecay, p.ampSustain, p.ampRelease }, tempo() };
        if (std::memcmp (&seen, &controlParameters, sizeof (seen)) != 0)
        {
            controlParameters = seen;
            ++controlEpoch;
        }

        updateBusTarget();

        if (snapSmoothers)
        {
            for (size_t m = 0; m < (size_t) numMacros; ++m)
                instrument.macro[m] = p.macros[m];
            busGain1 = busGain2 = busTarget;
            snapSmoothers = false;
        }
        else if (p.voiceMode != oldMode && p.voiceMode != VoiceMode::poly)
        {
            keepOnlyNewestNote (now, VoiceEvent::Reason::modeChange);
        }

        const auto& tr = ctx.transport;
        const auto bpm = tr.hasTempo && tr.tempoBpm > 0.0 ? tr.tempoBpm : 120.0;
        const auto predicted = anchor.beats + (double) (now - anchor.sample) * anchor.bpm / 60.0 / rate;

        if (tr.playing && tr.hasPosition)
        {
            const auto driftSamples = std::abs (predicted - tr.ppqPosition) * 60.0 / bpm * rate;
            if (! wasPlaying || driftSamples > (double) tickSamples || ! juce::exactlyEqual (bpm, anchor.bpm))
                anchor = { now, tr.ppqPosition, bpm };
        }
        else if (! juce::exactlyEqual (bpm, anchor.bpm))
        {
            anchor = { now, predicted, bpm };
        }

        wasPlaying = tr.playing && tr.hasPosition;
    }

    void updateBusTarget() noexcept
    {
        busTarget = (double) context.parameters.volumeGain * cc7 * cc11;
    }

    double tempo() const noexcept
    {
        return context.transport.hasTempo && context.transport.tempoBpm > 0.0 ? context.transport.tempoBpm : 120.0;
    }

    int memberBend() const noexcept
    {
        return sessionMemberBend >= 0 ? sessionMemberBend : (current != nullptr ? current->voice.mpeBend : 48);
    }

    //==============================================================================
    void tick (std::int64_t t) noexcept
    {
        approach (instrument.bend, bendTarget, coeffBend);
        approach (instrument.modWheel, modWheelTarget, coeffCc);
        approach (instrument.aftertouch, aftertouchTarget, coeffCc);
        if (std::memcmp (instrument.cc.data(), ccTarget.data(), sizeof (ccTarget)) != 0)
            for (size_t i = 0; i < (size_t) numCcs; ++i)
                approach (instrument.cc[i], ccTarget[i], coeffCc);
        for (size_t m = 0; m < (size_t) numMacros; ++m)
            approach (instrument.macro[m], std::clamp (context.parameters.macros[m], 0.0f, 1.0f), coeffMacro);

        for (int i = 0; i < numLive; ++i)
        {
            auto& n = notes[(size_t) liveNotes[(size_t) i]];
            approach (n.sources.pressure, n.targets.pressure, coeffExpression);
            approach (n.sources.slide, n.targets.slide, coeffExpression);
            approach (n.sources.expression, n.targets.expression, coeffExpression);
            approach (n.sources.vibrato, n.targets.vibrato, coeffExpression);
            approach (n.bend, n.bendTarget, coeffExpression);
            approach (n.tuning, n.tuningTarget, coeffExpression);
            approach (n.volume, n.volumeTarget, coeffExpression);
            approach (n.pan, n.panTarget, coeffExpression);
        }

        if (playable())
            instrumentModulation->tick (t, current->voice, *current->matrix, anchor, firstNotePending, instrument);
        firstNotePending = false;

        // Ends are decided on the grid only, so a slot frees at the same sample whatever the block size.
        for (int i = 0; i < numActive;)
        {
            const auto s = active[(size_t) i];
            if (slots[(size_t) s].dsp->ended())
                endSlot (s, t, VoiceEvent::Reason::none);
            else
                ++i;
        }

        for (int i = 0; i < numActive; ++i)
        {
            const auto s = active[(size_t) i];
            auto& v = slots[(size_t) s];
            if (v.state != SlotState::killing && v.source.finished())
                kill (s, killSamples, VoiceEvent::Reason::sampleEnd, t);

            tickSlot (v, s, t);
        }
    }

    voice::VoiceControl controlFor (const Slot& v) const noexcept
    {
        const auto& s = current->voice;
        const auto& offsets = current->zones[(size_t) v.zone].offsets;
        const auto& p = context.parameters;
        voice::VoiceControl c;

        for (size_t f = 0; f < (size_t) numFilters; ++f)
        {
            c.cutoffSt[f] = cutoffSemitones[f] + offsets.cutoff[f] + s.filters[f].keyTrack * (float) (v.key - s.filters[f].keyCenter);
            c.resonance[f] = p.filterResonance[f] + offsets.resonance[f];
        }

        c.drive = s.drive + offsets.drive;
        c.blend = s.blend;

        static constexpr std::array<float, 5> maxima { 10.0f, 20.0f, 10.0f, 20.0f, 20.0f };
        for (size_t e = 0; e < (size_t) numEnvelopes; ++e)
        {
            const auto& b = s.env[e];
            std::array<float, 5> times { b.delay, b.attack, b.hold, b.decay, b.release };
            auto sustain = b.sustain;

            if (e == 0)
            {
                times[1] = p.ampAttack;
                times[3] = p.ampDecay;
                times[4] = p.ampRelease;
                sustain = p.ampSustain;
            }

            for (size_t i = 0; i < 5; ++i)
                times[i] = std::clamp (times[i] + offsets.envTime[e][i], 0.0f, maxima[i]);

            c.envelopes[e] = { times[0], times[1], times[2], times[3], std::clamp (sustain + offsets.envSustain[e], 0.0f, 1.0f), times[4] };
        }

        c.tempoBpm = tempo();
        return c;
    }

    /** controlFor's inputs are the snapshot, the block's parameters, the zone and the key: computed again only when one of them moved. */
    void setControl (Slot& v) const noexcept
    {
        v.control = controlFor (v);
        v.controlEpoch = controlEpoch;
        v.controlZone = v.zone;
        v.controlKey = v.key;
    }

    void tickSlot (Slot& v, int s, std::int64_t t) noexcept
    {
        sums.clear();
        const ModSources sources { &instrument, &notes[(size_t) v.note].sources };

        if (v.zone < 0)
        {
            v.dsp->tick (v.control, sources, *v.settings->matrix, sums);
            if (v.source.isFlex())
                v.source.setFlexControl (v.flexSpeed, rate, context.offline, underrunSamples);
            v.source.beginTick (v.ratio);
            v.dsp->setGains (v.gainL, v.gainR);
            return;
        }

        if (v.controlEpoch != controlEpoch || v.controlZone != v.zone || v.controlKey != v.key)
            setControl (v);

        v.dsp->tick (v.control, sources, *v.settings->matrix, sums);

        const auto previousRatio = v.ratio;
        applyTargets (v, false);
        v.source.beginTick (v.ratio);
        v.level = v.dsp->amplitudeEnvelope() * v.staticNoVelocity;

        if (v.source.newlyStarved())
            telemetry.hardUnderruns.fetch_add (1, std::memory_order_relaxed);

        if (v.state != SlotState::killing
            && v.source.ahead (std::max (previousRatio, v.ratio), underrunSamples, context.offline) == stream::VoiceSource::Ahead::fade)
        {
            telemetry.underruns.fetch_add (1, std::memory_order_relaxed);
            kill (s, underrunSamples, VoiceEvent::Reason::underrun, t);
        }
    }

    /** Pitch, ratio, gains and loop from the current zone and group and the matrix sums (NOTES.md, The voice). */
    void applyTargets (Slot& v, bool atStart) noexcept
    {
        const auto& snap = *current;
        const auto& z = snap.zones[(size_t) v.zone];
        const auto& g = snap.groups[(size_t) z.group];
        const auto& note = notes[(size_t) v.note];
        const auto& p = context.parameters;

        if (! atStart && ! juce::exactlyEqual (v.glideKeys, 0.0))
        {
            const auto time = std::clamp ((double) p.glide * std::exp2 ((double) sums[ModTarget::glide]), 0.0, 5.0);
            if (time <= 0.0)
            {
                v.glideKeys = 0.0;
            }
            else
            {
                const auto keysPerSample = snap.voice.glideMode == GlideMode::time ? v.glideSpan / (time * rate) : 12.0 / (time * rate);
                const auto step = keysPerSample * tickSamples;

                // The glide lands on the tick nearest its time, so rounding never adds a tick.
                v.glideKeys = std::abs (v.glideKeys) < 1.5 * step ? 0.0 : v.glideKeys - std::copysign (step, v.glideKeys);
            }
        }

        const auto bendRange = instrument.bend >= 0.0f ? snap.voice.bendUp : snap.voice.bendDown;
        const auto pitch = (double) z.pitchTracking * ((double) (v.key - z.rootKey) + v.glideKeys)
                         + (double) z.fineTune / 100.0 + (double) p.tune + (double) instrument.bend * bendRange
                         + (note.member ? (double) note.bend * memberBend() : 0.0) + (double) note.tuning
                         + (double) sums[ModTarget::pitch];

        // The same pitch gives the same ratio: the exp2 runs only when the pitch moved.
        if (v.ratioData != v.data || std::bit_cast<std::uint64_t> (pitch) != std::bit_cast<std::uint64_t> (v.ratioPitch))
        {
            v.ratioData = v.data;
            v.ratioPitch = pitch;
            v.ratioOfPitch = std::clamp (std::exp2 (pitch / 12.0) * v.data->fileRate / rate, 1.0 / 16777216.0, 4096.0);
        }

        v.ratio = v.ratioOfPitch;
        v.bus = z.output;

        if (v.source.isFlex())
        {
            // Speed: the zone's, the matrix's octaves, and with Follow tempo the host's tempo over the zone's (../flex/NOTES.md, Speed).
            auto speed = (double) z.flex.speed * std::exp2 (std::clamp ((double) sums[ModTarget::flexSpeed], -2.0, 2.0));
            if (z.flex.followTempo && context.transport.hasTempo && context.transport.tempoBpm > 0.0)
                speed *= context.transport.tempoBpm / z.flex.tempo;
            v.flexSpeed = std::clamp (speed, 1.0 / 32.0, 32.0);
            v.source.setFlexControl (v.flexSpeed, rate, context.offline, underrunSamples);
        }

        float coordinate = v.coordinate;
        const bool continuous = g.crossfadeSource != CrossfadeSource::velocity;
        if (g.crossfadeSource == CrossfadeSource::cc)
            coordinate = std::max (1.0f, (float) ccRaw[(size_t) std::clamp (g.crossfadeNumber, 0, numCcs - 1)]);
        else if (g.crossfadeSource == CrossfadeSource::macro)
            coordinate = std::max (1.0f, 127.0f * instrument.macro[(size_t) std::clamp (g.crossfadeNumber - 1, 0, numMacros - 1)]);

        const auto crossfade = zoneCrossfade (z, g.crossfadeCurve, (float) v.key, coordinate, continuous);
        const auto keyScale = juce::exactlyEqual (z.keyScaleDbPerOct, 0.0f) ? 1.0f : gainOfDb (z.keyScaleDbPerOct * (float) (v.key - z.rootKey) / 12.0f);
        const auto level = std::clamp (1.0f + sums[ModTarget::level], 0.0f, 4.0f);
        const auto volume = gainOfDb (std::clamp (sums[ModTarget::volume], silenceDb, 24.0f));

        v.staticNoVelocity = z.gain * g.gain * keyScale * crossfade * v.releaseGain * note.volume * level * volume;
        const auto gain = v.staticNoVelocity * v.ampVelocityGain;

        const auto pan = std::clamp (z.pan + g.pan + p.pan + ccPan + (note.pan * 2.0f - 1.0f) + sums[ModTarget::pan], -1.0f, 1.0f);
        constexpr auto halfPi = std::numbers::pi_v<float> * 0.5f;
        const auto left = pan > 0.0f ? std::cos (halfPi * pan) : 1.0f;
        const auto right = pan < 0.0f ? std::cos (-halfPi * pan) : 1.0f;
        v.gainL = gain * left;
        v.gainR = gain * right;
        v.dsp->setGains (v.gainL, v.gainR);

        if (! v.releaseVoice && z.region.loop.mode != LoopMode::off)
        {
            auto loop = z.region.loop;
            const auto mPosition = sums[ModTarget::loopPosition], mLength = sums[ModTarget::loopLength];

            if (! juce::exactlyEqual (mPosition, 0.0f) || ! juce::exactlyEqual (mLength, 0.0f))
            {
                const auto length = loop.end - loop.start;
                const auto start = z.region.start, end = z.region.end;
                const auto newLength = std::clamp ((std::int64_t) std::llround ((double) length * std::exp2 ((double) std::clamp (mLength, -1.0f, 1.0f))),
                                                   std::max<std::int64_t> (1, length / 2), length * 2);
                loop.start = std::clamp (loop.start + (std::int64_t) std::llround ((double) std::clamp (mPosition, -1.0f, 1.0f) * (double) length), start, end - 1);
                loop.end = std::clamp (loop.start + newLength, loop.start + 1, end);
                loop.crossfade = std::min ({ loop.crossfade, loop.end - loop.start, loop.start - start });
            }

            if (! atStart && ! sameLoop (loop, v.loop))
                v.source.setLoop (loop);

            v.loop = loop;
        }
    }

    //==============================================================================
    void render (const OutputBuses& out, int pos, int length) noexcept
    {
        std::array<bool, numOutputBuses> written {};
        float* in[2] = { scratch[0].data(), scratch[1].data() };

        for (int i = 0; i < numActive; ++i)
        {
            auto& v = slots[(size_t) active[(size_t) i]];
            v.source.render (in, length);

            const auto bus = (size_t) busMap[(size_t) v.bus];
            v.dsp->render (in, out.channels[bus][0] + pos, out.channels[bus][1] + pos, length, ! written[bus]);
            written[bus] = true;
        }

        for (size_t b = 0; b < (size_t) numOutputBuses; ++b)
            if (! written[b] && out.enabled ((int) b))
                for (auto* c : out.channels[b])
                    if (c != nullptr)
                        std::fill (c + pos, c + pos + length, 0.0f);

        // Volume and CC 7, 11 after the voices; skipped while the smoother rests at exactly 1 (Gate 1).
        if (juce::exactlyEqual (busTarget, 1.0) && juce::exactlyEqual (busGain1, 1.0) && juce::exactlyEqual (busGain2, 1.0))
            return;

        for (int n = 0; n < length; ++n)
        {
            busGain1 += busCoefficient * (busTarget - busGain1);
            busGain2 += busCoefficient * (busGain1 - busGain2);
            if (std::abs (busTarget - busGain1) < 1.0e-12 && std::abs (busTarget - busGain2) < 1.0e-12)
                busGain1 = busGain2 = busTarget;
            gainRun[(size_t) n] = (float) busGain2;
        }

        for (size_t b = 0; b < (size_t) numOutputBuses; ++b)
            if (out.enabled ((int) b))
                for (auto* c : out.channels[b])
                    if (c != nullptr)
                        for (int n = 0; n < length; ++n)
                            c[pos + n] *= gainRun[(size_t) n];
    }

    //==============================================================================
    void apply (const Event& e, std::int64_t t) noexcept
    {
        const auto channel = std::clamp ((int) e.channel, 0, 15);

        switch (e.type)
        {
            case EventType::noteOn:
                if (e.value > 0.0f)
                    noteOn (e, t);
                else
                    noteOff (e, t);
                break;

            case EventType::noteOff:         noteOff (e, t); break;
            case EventType::noteChoke:       noteChoke (e, t); break;
            case EventType::controlChange:   controlChange (channel, std::clamp ((int) e.number, 0, 127), std::clamp ((int) std::lround (e.value), 0, 127), t); break;
            case EventType::pitchBend:       pitchBend (channel, std::clamp (e.value, -1.0f, 1.0f), t); break;
            case EventType::channelPressure: channelPressure (channel, std::clamp (e.value, 0.0f, 1.0f), t); break;
            case EventType::polyPressure:
                forNotes (e.key, e.channel, -1, [&] (Note& n)
                {
                    setTarget (n, n.sources.pressure, n.targets.pressure, std::clamp (e.value, 0.0f, 1.0f), t);
                    relaunch (n, t);
                });
                break;

            case EventType::noteExpression:  noteExpression (e, t); break;
            case EventType::noteMacro:
                if (e.number >= 0 && e.number < numMacros)
                    forNotes (e.key, e.channel, e.noteId, [&] (Note& n)
                    {
                        n.sources.macroOffset[(size_t) e.number] = n.targets.macroOffset[(size_t) e.number] = e.value;
                        relaunch (n, t);
                    });
                break;

            case EventType::mpeLayout:
                sessionMpe = true;
                mpe.setZone (e.number == 1, (int) std::lround (e.value));
                sessionMemberBend = 48;
                remapMembers();
                break;
        }
    }

    /** A layout change mid-note: a note follows its channel's new role, its member bend gliding to the channel's. */
    void remapMembers() noexcept
    {
        for (int i = 0; i < numLive; ++i)
        {
            auto& n = notes[(size_t) liveNotes[(size_t) i]];
            if (n.keySwitch)
                continue;

            n.member = mpe.isMember (n.channel);
            n.bendTarget = n.member ? chanBend[(size_t) n.channel] : 0.0f;
        }
    }

    template <typename Fn>
    void forNotes (int key, int channel, std::int32_t noteId, Fn&& fn) noexcept
    {
        for (int i = 0; i < numLive; ++i)
        {
            auto& n = notes[(size_t) liveNotes[(size_t) i]];
            if (matches (key, n.key) && matches (channel, n.channel) && (noteId < 0 || noteId == n.noteId))
                fn (n);
        }
    }

    /** CLAP: an expression at the note-on's sample applies from its first sample; later ones glide (NOTES.md, Expression). */
    static void setTarget (const Note& n, float& value, float& target, float x, std::int64_t t) noexcept
    {
        target = x;
        if (n.onTime == t)
            value = x;
    }

    void noteExpression (const Event& e, std::int64_t t) noexcept
    {
        forNotes (e.key, e.channel, e.noteId, [&] (Note& n)
        {
            switch ((Expression) e.number)
            {
                case Expression::volume:     setTarget (n, n.volume, n.volumeTarget, std::clamp (e.value, 0.0f, 4.0f), t); break;
                case Expression::pan:        setTarget (n, n.pan, n.panTarget, std::clamp (e.value, 0.0f, 1.0f), t); break;
                case Expression::tuning:     setTarget (n, n.tuning, n.tuningTarget, std::clamp (e.value, -120.0f, 120.0f), t); break;
                case Expression::vibrato:    setTarget (n, n.sources.vibrato, n.targets.vibrato, std::clamp (e.value, 0.0f, 1.0f), t); break;
                case Expression::expression: setTarget (n, n.sources.expression, n.targets.expression, std::clamp (e.value, 0.0f, 1.0f), t); break;
                case Expression::brightness: setTarget (n, n.sources.slide, n.targets.slide, std::clamp (e.value, 0.0f, 1.0f), t); break;
                case Expression::pressure:   setTarget (n, n.sources.pressure, n.targets.pressure, std::clamp (e.value, 0.0f, 1.0f), t); break;
            }

            relaunch (n, t);
        });
    }

    void pitchBend (int channel, float value, std::int64_t t) noexcept
    {
        if (mpe.isMember (channel))
        {
            chanBend[(size_t) channel] = value;
            forNotes (-1, channel, -1, [&] (Note& n) { setTarget (n, n.bend, n.bendTarget, value, t); });
            return;
        }

        bendRaw = bendTarget = value;
    }

    void channelPressure (int channel, float value, std::int64_t t) noexcept
    {
        if (mpe.isMember (channel))
        {
            chanPressure[(size_t) channel] = value;
            forNotes (-1, channel, -1, [&] (Note& n) { setTarget (n, n.sources.pressure, n.targets.pressure, value, t); });
            return;
        }

        aftertouchTarget = value;
    }

    void controlChange (int channel, int number, int value, std::int64_t t) noexcept
    {
        if (mpe.isMember (channel))
        {
            if (number == 74)
            {
                chanSlide[(size_t) channel] = (float) value / 127.0f;
                forNotes (-1, channel, -1, [&] (Note& n) { setTarget (n, n.sources.slide, n.targets.slide, (float) value / 127.0f, t); });
            }
            else if (number == 101)
                rpnMsb[(size_t) channel] = value;
            else if (number == 100)
                rpnLsb[(size_t) channel] = value;
            else if (number == 6 && rpnMsb[(size_t) channel] == 0 && rpnLsb[(size_t) channel] == 0)
                sessionMemberBend = std::min (value, 96);

            return;
        }

        ccRaw[(size_t) number] = (std::uint8_t) value;
        ccTarget[(size_t) number] = (float) value / 127.0f;
        const bool volumeCcs = current == nullptr || current->voice.volumeCcs;

        switch (number)
        {
            case 1:
                modMsb = value;
                modLsb = -1;
                modWheelTarget = (float) value / 127.0f;
                break;

            case 33:
                modLsb = value;
                modWheelTarget = (float) (modMsb * 128 + value) / 16383.0f;
                break;

            case 7:
            case 11:
                (number == 7 ? cc7 : cc11) = volumeCcs ? ccVolumeGain (value) : 1.0;
                updateBusTarget();
                break;

            case 10:
                ccPan = volumeCcs ? std::clamp ((float) (value - 64) / 63.5f, -1.0f, 1.0f) : 0.0f;
                break;

            case 64: sustainPedal (value >= 64, t); break;
            case 66: sostenutoPedal (value >= 64, t); break;

            case 120:
                for (int i = 0; i < numActive; ++i)
                    kill (active[(size_t) i], killSamples, VoiceEvent::Reason::allSoundOff, t);
                break;

            case 121: resetControllers (t); break;

            case 123:
            case 124:
            case 125:
            case 126:
            case 127:
                allNotesOff (t);
                break;

            default: break;
        }
    }

    /** MIDI RP-015: volume, pan and the bank are kept. */
    void resetControllers (std::int64_t t) noexcept
    {
        for (const auto number : { 1, 33, 64, 65, 66, 67 })
        {
            ccRaw[(size_t) number] = 0;
            ccTarget[(size_t) number] = 0.0f;
        }

        ccRaw[11] = 127;
        ccTarget[11] = 1.0f;
        cc11 = 1.0;
        updateBusTarget();
        modMsb = 0;
        modLsb = -1;
        modWheelTarget = aftertouchTarget = 0.0f;
        bendRaw = bendTarget = 0.0f;
        chanBend.fill (0.0f);
        chanPressure.fill (0.0f);
        sustainPedal (false, t);
        sostenutoPedal (false, t);
    }

    //==============================================================================
    void sustainPedal (bool down, std::int64_t t) noexcept
    {
        if (down == sustainDown)
            return;

        sustainDown = down;
        if (! down)
            for (int i = numLive; --i >= 0;)
                if (i < numLive)
                    if (auto& n = notes[(size_t) liveNotes[(size_t) i]]; n.sustained && ! (sostenutoDown && n.latched))
                        releaseNote (liveNotes[(size_t) i], t);
    }

    void sostenutoPedal (bool down, std::int64_t t) noexcept
    {
        if (down == sostenutoDown)
            return;

        sostenutoDown = down;
        for (int i = numLive; --i >= 0;)
        {
            if (i >= numLive)
                continue;

            const auto index = liveNotes[(size_t) i];
            auto& n = notes[(size_t) index];
            if (down)
            {
                n.latched = n.keyDown;
            }
            else if (n.latched)
            {
                n.latched = false;
                if (n.sustained && ! sustainDown)
                    releaseNote (index, t);
            }
        }
    }

    void allNotesOff (std::int64_t t) noexcept
    {
        keysDown.fill (0);
        playableDown = 0;
        stackSize = 0;

        for (int i = numLive; --i >= 0;)
        {
            if (i >= numLive)
                continue;

            const auto index = liveNotes[(size_t) i];
            auto& n = notes[(size_t) index];
            n.keyDown = false;
            n.latched = false;
            releaseNote (index, t);
        }

        monoNote = -1;
    }

    //==============================================================================
    bool isKeySwitch (int key) const noexcept
    {
        if (current == nullptr || ! current->voice.keySwitch)
            return false;

        const auto& ks = *current->voice.keySwitch;
        return key >= ks.lo && key <= ks.hi;
    }

    void noteOn (const Event& e, std::int64_t t) noexcept
    {
        const auto key = std::clamp ((int) e.key, 0, 127);
        const auto channel = std::clamp ((int) e.channel, 0, 15);
        const bool keySwitch = isKeySwitch (key);

        bool anyGate = false;
        for (int i = 0; i < numLive && ! anyGate; ++i)
            if (const auto& other = notes[(size_t) liveNotes[(size_t) i]]; ! other.keySwitch)
                anyGate = ! other.released;

        // Every note-on gets a Note, a key switch's too, so each one ends (CLAP NOTE_END) at its own note-off.
        const auto n = allocateNote (t);
        if (n < 0)
            return;

        keysDown[(size_t) key] = (std::uint8_t) std::min (255, keysDown[(size_t) key] + 1);

        auto& note = notes[(size_t) n];
        note.used = true;
        note.key = key;
        note.channel = channel;
        note.noteId = e.noteId;
        note.velocity = std::clamp (e.value, 0.0f, 1.0f);
        note.onTime = t;
        note.serial = serial++;
        note.keyDown = true;
        note.keySwitch = keySwitch;

        if (keySwitch)
        {
            lastKeySwitch = key;
            previousKey = key;
            publishKeySwitch();
            return;
        }

        ++playableDown;
        note.member = mpe.isMember (channel);
        note.sources = {};
        note.sources.velocity = note.velocity;
        note.sources.key = std::clamp ((float) (key - 60) / 60.0f, -1.0f, 1.0f);
        note.sources.random = noteRng.uniform();
        if (note.member)
        {
            note.sources.pressure = chanPressure[(size_t) channel];
            note.sources.slide = chanSlide[(size_t) channel];
            note.bend = note.bendTarget = chanBend[(size_t) channel];
        }
        note.targets = note.sources;

        if (stackSize < maxNotes)
            stack[(size_t) stackSize++] = n;

        if (! anyGate)
            firstNotePending = true;

        if (! playable())
        {
            previousKey = key;
            return;
        }

        const auto mode = context.parameters.voiceMode;
        const bool gateOpen = monoNote >= 0 && notes[(size_t) monoNote].used && ! notes[(size_t) monoNote].released;

        if (mode == VoiceMode::legato && gateOpen)
        {
            legatoMove (monoNote, n, t);
            monoNote = n;
        }
        else if (mode == VoiceMode::mono)
        {
            SelectOptions o;
            o.glide = context.parameters.glide > 0.0f && lastNoteKey >= 0.0;
            o.glideFrom = glidedKey (monoNote);

            for (int i = 0; i < numActive; ++i)
                if (const auto s = active[(size_t) i]; slots[(size_t) s].note != n && ! slots[(size_t) s].releaseVoice)
                    kill (s, killSamples, VoiceEvent::Reason::monoRetrigger, t);

            select (n, t, o);
            monoNote = n;
        }
        else
        {
            select (n, t, {});
            if (mode == VoiceMode::legato)
                monoNote = n;
        }

        previousKey = key;
        lastNoteKey = (double) key;
    }

    /** Where the mono line is now: the sounding voice's key with its glide, else the last key played. */
    double glidedKey (int noteIndex) const noexcept
    {
        for (int i = 0; i < numActive; ++i)
            if (const auto& v = slots[(size_t) active[(size_t) i]]; v.note == noteIndex && noteIndex >= 0 && v.state != SlotState::killing)
                return (double) v.key + v.glideKeys;

        return lastNoteKey;
    }

    /**
        An exact key and channel (MIDI, most CLAP hosts) releases the newest matching note; a CLAP
        wildcard (key or channel −1) releases every note it matches (events.h).
    */
    void noteOff (const Event& e, std::int64_t t) noexcept
    {
        if (e.key >= 0 && e.channel >= 0)
        {
            const auto key = std::clamp ((int) e.key, 0, 127);
            const auto channel = std::clamp ((int) e.channel, 0, 15);

            int found = -1;
            for (int i = 0; i < numLive; ++i)
            {
                const auto index = liveNotes[(size_t) i];
                const auto& n = notes[(size_t) index];
                if (n.keyDown && n.key == key && n.channel == channel && (e.noteId < 0 || e.noteId == n.noteId)
                    && (found < 0 || n.serial > notes[(size_t) found].serial))
                    found = index;
            }

            if (found >= 0)
                keyUp (found, e.value, t);
            return;
        }

        for (int i = numLive; --i >= 0;)
        {
            if (i >= numLive)
                continue;

            const auto index = liveNotes[(size_t) i];
            const auto& n = notes[(size_t) index];
            if (n.keyDown && matches (e.key, n.key) && matches (e.channel, n.channel) && (e.noteId < 0 || e.noteId == n.noteId))
                keyUp (index, e.value, t);
        }
    }

    /** The held-key counts follow the notes, so a stray note-off or a choked note changes nothing. */
    void liftKey (Note& n) noexcept
    {
        if (! n.keyDown)
            return;

        n.keyDown = false;
        if (keysDown[(size_t) n.key] > 0)
            --keysDown[(size_t) n.key];
        if (! n.keySwitch)
            playableDown = std::max (0, playableDown - 1);
    }

    void keyUp (int found, float releaseVelocity, std::int64_t t) noexcept
    {
        auto& note = notes[(size_t) found];
        liftKey (note);

        if (note.keySwitch)
        {
            note.released = true;
            checkNoteEnd (found, t);
            return;
        }

        note.sources.releaseVelocity = note.targets.releaseVelocity = std::clamp (releaseVelocity, 0.0f, 1.0f);
        removeFromStack (found);

        if (current != nullptr && current->hasReleaseGroups && playable())
        {
            ++note.busy;
            select (found, t, { Phase::releaseKey });
            --note.busy;
        }

        const auto mode = context.parameters.voiceMode;
        if (mode != VoiceMode::poly && found == monoNote && stackSize > 0 && playable())
        {
            const auto top = stack[(size_t) stackSize - 1];
            if (mode == VoiceMode::legato)
            {
                legatoMove (found, top, t);
            }
            else
            {
                SelectOptions o;
                o.glide = context.parameters.glide > 0.0f;
                o.glideFrom = glidedKey (found);
                for (int i = 0; i < numActive; ++i)
                    if (const auto s = active[(size_t) i]; slots[(size_t) s].note == found && ! slots[(size_t) s].releaseVoice)
                        kill (s, killSamples, VoiceEvent::Reason::monoRetrigger, t);
                select (top, t, o);
            }

            monoNote = top;
            note.released = true;
            checkNoteEnd (found, t);
            return;
        }

        if (sustainDown || (sostenutoDown && note.latched))
        {
            note.sustained = true;
            return;
        }

        releaseNote (found, t);
    }

    void removeFromStack (int n) noexcept
    {
        for (int i = 0; i < stackSize; ++i)
            if (stack[(size_t) i] == n)
            {
                std::copy (stack.begin() + i + 1, stack.begin() + stackSize, stack.begin() + i);
                --stackSize;
                return;
            }
    }

    /** The gate closes: attack voices release, then the release groups fire (NOTES.md, Release triggers). */
    void releaseNote (int n, std::int64_t t) noexcept
    {
        auto& note = notes[(size_t) n];
        note.sustained = false;

        if (! note.released)
        {
            note.released = true;
            for (int i = 0; i < numActive; ++i)
                if (const auto s = active[(size_t) i]; slots[(size_t) s].note == n)
                    releaseSlot (s, t);

            if (! note.keySwitch && current != nullptr && current->hasReleaseGroups && playable())
            {
                ++note.busy;
                select (n, t, { Phase::release });
                --note.busy;
            }
        }

        checkNoteEnd (n, t);
    }

    void noteChoke (const Event& e, std::int64_t t) noexcept
    {
        for (int i = numLive; --i >= 0;)
        {
            if (i >= numLive)
                continue;

            const auto index = liveNotes[(size_t) i];
            auto& n = notes[(size_t) index];
            if (! (matches (e.key, n.key) && matches (e.channel, n.channel) && (e.noteId < 0 || e.noteId == n.noteId)))
                continue;

            for (int k = 0; k < numActive; ++k)
                if (const auto s = active[(size_t) k]; slots[(size_t) s].note == index)
                    kill (s, killSamples, VoiceEvent::Reason::noteChoke, t);

            // CLAP sends no note-off after a choke: the key counts as up from here.
            liftKey (n);
            n.sustained = n.latched = false;
            n.released = true;
            removeFromStack (index);
            if (monoNote == index)
                monoNote = -1;
            checkNoteEnd (index, t);
        }
    }

    //==============================================================================
    int allocateNote (std::int64_t t) noexcept
    {
        if (numFree == 0)
        {
            int victim = -1;
            for (int i = 0; i < numLive; ++i)
                if (const auto index = liveNotes[(size_t) i]; notes[(size_t) index].voices == 0
                                                                && (victim < 0 || notes[(size_t) index].serial < notes[(size_t) victim].serial))
                    victim = index;

            if (victim < 0)
                return -1;

            auto& v = notes[(size_t) victim];
            liftKey (v);
            v.sustained = false;
            removeFromStack (victim);
            if (monoNote == victim)
                monoNote = -1;
            checkNoteEnd (victim, t);
        }

        const auto n = freeNotes[(size_t) --numFree];
        notes[(size_t) n] = {};
        liveNotes[(size_t) numLive++] = n;
        return n;
    }

    void checkNoteEnd (int n, std::int64_t t) noexcept
    {
        auto& note = notes[(size_t) n];
        if (! note.used || note.busy > 0 || note.voices > 0 || note.keyDown || note.sustained)
            return;

        if (numEnds < maxNoteEnds)
            ends[(size_t) numEnds++] = { (std::int32_t) std::clamp<std::int64_t> (t - blockStart, 0, std::numeric_limits<std::int32_t>::max()),
                                         note.noteId, (std::int16_t) note.key, (std::int8_t) note.channel };

        note.used = false;
        for (int i = 0; i < numLive; ++i)
            if (liveNotes[(size_t) i] == n)
            {
                liveNotes[(size_t) i] = liveNotes[(size_t) --numLive];
                break;
            }

        freeNotes[(size_t) numFree++] = n;
        if (monoNote == n)
            monoNote = -1;
    }

    //==============================================================================
    /** Kills every attack voice but those of the newest gated note: a switch to Mono or Legato (NOTES.md, Global parameters). */
    void keepOnlyNewestNote (std::int64_t t, VoiceEvent::Reason reason) noexcept
    {
        int newest = -1;
        for (int i = 0; i < numLive; ++i)
            if (const auto index = liveNotes[(size_t) i]; ! notes[(size_t) index].released && ! notes[(size_t) index].keySwitch
                                                          && (newest < 0 || notes[(size_t) index].serial > notes[(size_t) newest].serial))
                newest = index;

        for (int i = 0; i < numActive; ++i)
            if (const auto s = active[(size_t) i]; slots[(size_t) s].note != newest && ! slots[(size_t) s].releaseVoice)
                kill (s, killSamples, reason, t);

        monoNote = newest;
    }

    /** Legato: the line moves from one note to another without a re-attack (NOTES.md, Mono, legato, glide). */
    void legatoMove (int from, int to, std::int64_t t) noexcept
    {
        const auto toKey = notes[(size_t) to].key;
        const bool glide = context.parameters.glide > 0.0f;
        numVictims = 0;

        for (int i = 0; i < numActive; ++i)
        {
            const auto s = active[(size_t) i];
            auto& v = slots[(size_t) s];
            if (v.note != from || v.state == SlotState::killing || v.releaseVoice)
                continue;

            const bool stays = v.zone >= 0 && toKey >= current->zones[(size_t) v.zone].keyLo && toKey <= current->zones[(size_t) v.zone].keyHi;
            if (! stays)
            {
                victims[(size_t) numVictims] = s;
                victimUsed[(size_t) numVictims++] = false;
                continue;
            }

            stayOnLine (s, from, to, glide, t);
        }

        if (numVictims > 0)
        {
            SelectOptions o;
            o.legato = true;
            o.glide = glide;
            select (to, t, o);

            // A victim no zone replaced ends only while the line sounds on; else it stays and glides, so a
            // move to a key no selected group can take never falls silent.
            const bool lineSounds = notes[(size_t) to].voices > 0;
            for (int i = 0; i < numVictims; ++i)
            {
                const auto s = victims[(size_t) i];
                if (victimUsed[(size_t) i] || lineSounds)
                    kill (s, killSamples, VoiceEvent::Reason::legatoHandOver, t);
                else
                    stayOnLine (s, from, to, glide, t);
            }
        }

        numVictims = 0;
        checkNoteEnd (from, t);
    }

    /** A legato voice moves to the new note's key without a re-attack, gliding when Glide is on. */
    void stayOnLine (int s, int from, int to, bool glide, std::int64_t t) noexcept
    {
        auto& v = slots[(size_t) s];
        const auto toKey = notes[(size_t) to].key;
        const auto fromKey = (double) v.key + v.glideKeys;
        v.key = toKey;
        v.glideKeys = glide ? fromKey - (double) toKey : 0.0;
        v.glideSpan = std::abs (v.glideKeys);
        --notes[(size_t) from].voices;
        ++notes[(size_t) to].voices;
        v.note = to;
        notify (VoiceEvent::Kind::legato, VoiceEvent::Reason::none, s, t);
    }

    //==============================================================================
    /** Note-on steps 4–7 for one note (NOTES.md, Event order): groups, round robin, zones, limits, chokes. */
    int select (int n, std::int64_t t, const SelectOptions& o) noexcept
    {
        const auto& snap = *current;
        auto& note = notes[(size_t) n];
        const auto key = note.key;
        const auto firstSerial = serial;

        RuleContext ctx;
        ctx.key = key;
        ctx.channel = mpe.ruleChannel (note.channel);
        ctx.lastKeySwitch = lastKeySwitch;
        ctx.previousKey = previousKey;
        ctx.keysDown = &keysDown;
        ctx.cc = &ccRaw;
        ctx.articulation = snap.voice.articulationCc >= 0 ? (int) ccRaw[(size_t) std::min (snap.voice.articulationCc, 127)] : 0;
        ctx.bend = bendRaw;
        ctx.tempo = tempo();

        const bool otherHeld = playableDown > (note.keyDown ? 1 : 0);
        const auto numGroups = snap.groups.size();

        for (size_t gi = 0; gi < numGroups; ++gi)
        {
            const auto& g = snap.groups[gi];
            const auto trigger = g.rules.trigger;
            bool pass = g.audible;

            if (pass)
            {
                switch (o.phase)
                {
                    case Phase::attack:
                        pass = trigger == Trigger::attack || (trigger == Trigger::first && ! otherHeld) || (trigger == Trigger::legato && otherHeld);
                        break;
                    case Phase::release:    pass = trigger == Trigger::release && ! g.rules.releaseIgnoresSustain; break;
                    case Phase::releaseKey: pass = trigger == Trigger::release && g.rules.releaseIgnoresSustain; break;
                }
            }

            groupPass[gi] = pass && rulesPass (g.rules, ctx);
            groupEvaluated[gi] = false;
            groupRoundRobinUsed[gi] = false;
            groupStarted[gi] = false;
        }

        const auto numChains = (size_t) snap.numRoundRobinChains;
        std::fill_n (chainHit.begin(), numChains, false);
        for (size_t gi = 0; gi < numGroups; ++gi)
            if (groupPass[gi] && snap.groups[gi].roundRobinChain >= 0)
                chainHit[(size_t) snap.groups[gi].roundRobinChain] = true;

        for (size_t c = 0; c < numChains; ++c)
        {
            if (! chainHit[c])
                continue;

            const auto& chain = snap.chains[c];
            const auto index = c * numKeys + (size_t) key;
            if (chain.mode == RoundRobinMode::cycle)
                chainPosition[c] = (std::uint8_t) (chainCounter[index]++ % chain.length + 1);
            else
                chainPosition[c] = chainLast[index] = (std::uint8_t) drawWithoutRepeat (roundRobinRng.next(), chain.length, chainLast[index]);
        }

        const auto draw = roundRobinRng.uniform();
        const auto heldSeconds = (float) ((double) (t - note.onTime) / rate);
        int started = 0;

        const auto& kz = snap.keyZones[(size_t) key];
        for (std::uint32_t i = 0; i < kz.count; ++i)
        {
            const auto zi = (int) snap.keyZoneIndices[kz.first + i];
            const auto& z = snap.zones[(size_t) zi];
            const auto gi = (size_t) z.group;
            if (! groupPass[gi])
                continue;

            const auto& g = snap.groups[gi];
            if (g.roundRobinChain >= 0 && g.rules.roundRobin->position != chainPosition[(size_t) g.roundRobinChain])
                continue;

            if (z.sample < 0 || ! snap.samples[(size_t) z.sample]->isReady())
                continue;

            const auto releaseVelocity = o.phase != Phase::attack && g.rules.releaseVelocity == ReleaseVelocity::release;
            const auto velocity = releaseVelocity ? note.sources.releaseVelocity : note.velocity;

            if (! groupEvaluated[gi])
            {
                sums.clear();
                parts.voices->evaluateNoteOn (*snap.matrix, { &instrument, &note.sources }, snap.voice, (int) gi, sums);
                groupSelection[gi] = selectionVelocity (velocity, sums[ModTarget::sampleSelect]);
                groupStartFraction[gi] = sums[ModTarget::sampleStart];
                groupEvaluated[gi] = true;
            }

            const auto selVel = groupSelection[gi];
            if (g.crossfadeSource == CrossfadeSource::velocity && (selVel < z.velLo || selVel > z.velHi))
                continue;

            if (z.rrPosition > 0)
            {
                groupRoundRobinUsed[gi] = true;
                if ((int) (zoneCounter[gi * numKeys + (size_t) key] % z.rrLength) + 1 != z.rrPosition)
                    continue;
            }

            if (! (draw >= z.randomLo && draw < z.randomHi))
                continue;

            VoiceArgs a;
            a.velocity = velocity;
            a.selectionVelocity = selVel;
            a.startFraction = groupStartFraction[gi];
            a.glide = o.glide;
            a.glideFrom = o.glideFrom;

            if (o.phase != Phase::attack)
            {
                const auto db = -g.rules.releaseDecay * heldSeconds;
                if (db <= silenceDb)
                    continue;
                a.releaseGain = gainOfDb (db);
                a.releaseVoice = true;
            }

            if (started >= snap.voice.polyphony)
                break;

            if (o.legato)
            {
                if (sounds (n, zi))
                    continue;

                // First pass: a victim of the zone's own group; a zone left without one waits for the second.
                int victim = -1;
                for (int k = 0; k < numVictims && victim < 0; ++k)
                    if (! victimUsed[(size_t) k] && slots[(size_t) victims[(size_t) k]].group == (int) gi)
                        victim = k;

                if (victim < 0)
                {
                    if (numWaiting < (int) waitingZones.size())
                        waitingZones[(size_t) numWaiting++] = { zi, a };
                    continue;
                }

                handOver (victim, a);
            }

            if (startVoice (n, zi, a, t) >= 0)
            {
                ++started;
                groupStarted[gi] = true;
            }
        }

        // Second pass: whatever group the selection chose on the new key takes an unused victim, so the line never falls silent.
        for (int w = 0; w < numWaiting && started < snap.voice.polyphony; ++w)
        {
            int victim = -1;
            for (int k = 0; k < numVictims && victim < 0; ++k)
                if (! victimUsed[(size_t) k])
                    victim = k;

            if (victim < 0)
                break;

            auto& [zi, a] = waitingZones[(size_t) w];
            handOver (victim, a);
            if (startVoice (n, zi, a, t) >= 0)
            {
                ++started;
                groupStarted[(size_t) snap.zones[(size_t) zi].group] = true;
            }
        }
        numWaiting = 0;

        std::uint32_t chokeMask = 0;
        for (size_t gi = 0; gi < numGroups; ++gi)
        {
            if (groupRoundRobinUsed[gi])
                ++zoneCounter[gi * numKeys + (size_t) key];

            if (groupStarted[gi] && snap.groups[gi].choke.chokeClass > 0)
                chokeMask |= 1u << (snap.groups[gi].choke.chokeClass - 1);
        }

        if (chokeMask != 0)
            choke (chokeMask, firstSerial, t);

        return started;
    }

    void handOver (int victim, VoiceArgs& a) noexcept
    {
        victimUsed[(size_t) victim] = true;
        const auto& old = slots[(size_t) victims[(size_t) victim]];
        a.handOver = victims[(size_t) victim];
        a.glideFrom = (double) old.key + old.glideKeys;
    }

    /** A voice of note n already plays zone zi (a legato voice that stayed): the hand-over must not double it. */
    bool sounds (int n, int zi) const noexcept
    {
        for (int i = 0; i < numActive; ++i)
            if (const auto& v = slots[(size_t) active[(size_t) i]]; v.note == n && v.zone == zi && v.state != SlotState::killing)
                return true;

        return false;
    }

    /** Directional choke (NOTES.md, Choke): voices started before this note-on, in groups that the started classes stop. */
    void choke (std::uint32_t mask, std::uint64_t before, std::int64_t t) noexcept
    {
        for (int i = 0; i < numActive; ++i)
        {
            const auto s = active[(size_t) i];
            auto& v = slots[(size_t) s];
            if (v.serial >= before || v.group < 0 || (v.state != SlotState::held && v.state != SlotState::released))
                continue;

            const auto& c = current->groups[(size_t) v.group].choke;
            if ((c.chokedBy & mask) == 0)
                continue;

            if (c.fadeIsRelease && ! v.ungated)
                releaseSlot (s, t);
            else
                kill (s, std::max (1, (int) std::lround (c.fade * rate)), VoiceEvent::Reason::choke, t);
        }
    }

    //==============================================================================
    bool counting (const Slot& v) const noexcept { return v.state == SlotState::held || v.state == SlotState::released; }

    /** Stealing order (NOTES.md, Voices): released voices, the quietest; held voices older than 50 ms, the quietest; the oldest. Ties to the older. */
    template <typename InScope>
    int pickVictim (InScope&& inScope, std::int64_t t, bool preferFlex = false) const noexcept
    {
        int released = -1, held = -1, oldest = -1;
        auto quieter = [this, preferFlex] (int a, int b)
        {
            const auto &x = slots[(size_t) a], &y = slots[(size_t) b];
            if (preferFlex && x.source.isFlex() != y.source.isFlex())
                return x.source.isFlex();
            return x.level < y.level || (juce::exactlyEqual (x.level, y.level) && x.serial < y.serial);
        };

        for (int i = 0; i < numActive; ++i)
        {
            const auto s = active[(size_t) i];
            const auto& v = slots[(size_t) s];
            if (! counting (v) || ! inScope (v))
                continue;

            if (oldest < 0 || v.serial < slots[(size_t) oldest].serial)
                oldest = s;

            if (v.state == SlotState::released)
            {
                if (released < 0 || quieter (s, released))
                    released = s;
            }
            else if (t - v.startTime >= youngSamples && (held < 0 || quieter (s, held)))
            {
                held = s;
            }
        }

        return released >= 0 ? released : held >= 0 ? held : oldest;
    }

    int countWhere (auto&& predicate) const noexcept
    {
        int count = 0;
        for (int i = 0; i < numActive; ++i)
            if (const auto& v = slots[(size_t) active[(size_t) i]]; counting (v) && predicate (v))
                ++count;
        return count;
    }

    int startVoice (int n, int zi, const VoiceArgs& a, std::int64_t t) noexcept
    {
        const auto& snap = *current;
        const auto& z = snap.zones[(size_t) zi];
        const auto gi = z.group;
        const auto& g = snap.groups[(size_t) gi];
        auto& note = notes[(size_t) n];

        if (g.notePolyphony > 0)
        {
            int count = 0, candidate = -1;
            for (int i = 0; i < numActive; ++i)
            {
                const auto s = active[(size_t) i];
                const auto& v = slots[(size_t) s];
                if (! counting (v) || v.group != gi || v.key != note.key || v.note == n)
                    continue;

                ++count;
                if ((! g.noteSelfMask || v.velocity <= a.velocity) && (candidate < 0 || v.serial < slots[(size_t) candidate].serial))
                    candidate = s;
            }

            if (count >= g.notePolyphony && candidate >= 0)
                kill (candidate, killSamples, VoiceEvent::Reason::notePolyphony, t);
        }

        if (g.voiceLimit > 0)
            while (countWhere ([gi] (const Slot& v) { return v.group == gi; }) >= g.voiceLimit)
            {
                const auto victim = pickVictim ([gi] (const Slot& v) { return v.group == gi; }, t);
                if (victim < 0)
                    break;
                kill (victim, killSamples, VoiceEvent::Reason::voiceLimit, t);
            }

        const auto* data = snap.samples[(size_t) z.sample].get();
        const auto flexZone = z.flex.on && snap.flexPool != nullptr;
        auto isFlex = [] (const Slot& v) { return v.source.isFlex(); };

        if (flexZone)
            while (countWhere (isFlex) >= snap.voice.flexPolyphony)
            {
                const auto victim = pickVictim (isFlex, t);
                if (victim < 0)
                    break;
                kill (victim, killSamples, VoiceEvent::Reason::flexLimit, t);
            }

        while (countWhere ([] (const Slot&) { return true; }) >= snap.voice.polyphony)
        {
            // The plain order (released, then held past 50 ms, then oldest); within a rank a Flex voice, the costliest, goes first.
            const auto victim = pickVictim ([] (const Slot&) { return true; }, t, true);
            if (victim < 0)
                break;
            kill (victim, killSamples, VoiceEvent::Reason::steal, t);
        }

        const auto s = freeSlot (t);
        if (s < 0)
            return -1;

        flex::Voice* stretcher = nullptr;
        flex::Config flexConfig;
        if (flexZone)
        {
            flexConfig = { z.flex.type, std::clamp (data->channels, 1, 2), data->fileRate };
            stretcher = snap.flexPool->acquire (flexConfig);

            // Every slot of the config fades a stolen voice: the oldest of them is cut, as freeSlot cuts one.
            if (stretcher == nullptr)
                if (const auto cut = oldestFading ([&flexConfig] (const Slot& v) { return v.source.isFlex() && v.flexConfig == flexConfig; }); cut >= 0)
                {
                    telemetry.forcedCuts.fetch_add (1, std::memory_order_relaxed);
                    endSlot (cut, t, VoiceEvent::Reason::forcedCut);
                    stretcher = snap.flexPool->acquire (flexConfig);
                }

            if (stretcher == nullptr)
                return -1;
        }

        auto& v = slots[(size_t) s];

        v.region = z.region;
        if (a.releaseVoice)
        {
            v.region.loop = {};
            v.region.playToEnd = false;
        }

        const auto length = v.region.end - v.region.start;
        const auto reach = std::min (length, (std::int64_t) std::llround (sampleStartReachSeconds * data->fileRate));
        const auto offset = std::clamp<std::int64_t> (std::llround ((double) std::clamp (a.startFraction, 0.0f, 1.0f) * (double) reach), 0, length - 1);
        const auto direction = v.region.reverse ? -1 : 1;
        const auto playFrom = v.region.reverse ? v.region.end - 1 - offset : v.region.start + offset;

        if (stretcher != nullptr)
            v.source.openFlex (*data, snap.rings.get(), playFrom, direction, *snap.flexPool, *stretcher);
        else
            v.source.open (*data, snap.rings.get(), playFrom, direction);
        v.flexConfig = flexConfig;
        v.flexSpeed = 1.0;
        v.data = data;
        v.owner = current;
        v.settings = current;
        v.zone = zi;
        v.group = gi;
        v.zoneHandle = z.handle;
        v.fileId = z.fileId;
        v.note = n;
        v.key = note.key;
        v.bus = z.output;
        v.velocity = a.velocity;
        v.coordinate = (float) a.selectionVelocity;
        v.releaseVoice = a.releaseVoice;
        v.ungated = a.releaseVoice || z.oneShot;
        v.releaseGain = a.releaseGain;
        v.startTime = t;
        v.serial = serial++;
        v.glideKeys = a.glide ? a.glideFrom - (double) note.key : 0.0;
        v.glideSpan = std::abs (v.glideKeys);

        const auto velocityIndex = (size_t) std::clamp ((int) std::lround (a.velocity * 127.0f), 0, 127);
        v.ampVelocityGain = std::pow (snap.velocityCurve[velocityIndex], snap.voice.env[0].velocity);

        auto& start = v.start;
        start = {};
        start.settings = &snap.voice;
        start.groupIndex = gi;
        start.velocity = a.velocity;
        start.ampVelocityGain = v.ampVelocityGain;
        start.key = note.key;
        start.seed = noteRng.next();
        start.inputChannels = data->channels;
        start.startRampSamples = (a.handOver < 0 && direction > 0 && playFrom == 0) ? 0 : rampSamples;
        start.handOver = a.handOver >= 0 ? slots[(size_t) a.handOver].dsp.get() : nullptr;
        v.offset = offset;

        launch (v);
        v.state = (a.releaseVoice || note.released) ? SlotState::released : SlotState::held;
        ++note.voices;
        insertActive (s);
        notify (VoiceEvent::Kind::start, VoiceEvent::Reason::none, s, t);
        return s;
    }

    /** The voice's first control values and its player's start, at its start sample; again for a CLAP expression at that sample. */
    void launch (Slot& v) noexcept
    {
        const auto& z = current->zones[(size_t) v.zone];
        auto& note = notes[(size_t) v.note];

        setControl (v);
        v.ratioData = nullptr;
        v.start.control = v.control;
        v.dsp->start (v.start);

        sums.clear();
        v.dsp->tick (v.control, { &instrument, &note.sources }, *v.settings->matrix, sums);
        v.region.loop = v.releaseVoice ? player::LoopSpec {} : z.region.loop;
        v.loop = v.region.loop;
        applyTargets (v, true);
        v.region.loop = v.loop;
        v.level = v.dsp->amplitudeEnvelope() * v.staticNoVelocity;

        player::StartParams params;
        params.region = v.region;
        params.tier = tier;
        params.ratio = v.ratio;
        params.offset = v.offset;
        v.source.start (params);
    }

    /** CLAP: an expression at the note-on's sample applies from its first sample (events.h). Nothing has rendered yet. */
    void relaunch (const Note& n, std::int64_t t) noexcept
    {
        if (n.onTime != t)
            return;

        const auto index = (int) (&n - notes.data());
        for (int i = 0; i < numActive; ++i)
            if (auto& v = slots[(size_t) active[(size_t) i]]; v.note == index && v.startTime == t && v.state != SlotState::killing && v.zone >= 0)
                launch (v);
    }

    template <typename InScope>
    int oldestFading (InScope&& inScope) const noexcept
    {
        int oldest = -1;
        for (int i = 0; i < numActive; ++i)
            if (const auto s = active[(size_t) i]; slots[(size_t) s].state == SlotState::killing && inScope (slots[(size_t) s])
                                                    && (oldest < 0 || slots[(size_t) s].serial < slots[(size_t) oldest].serial))
                oldest = s;
        return oldest;
    }

    int freeSlot (std::int64_t t) noexcept
    {
        const auto poolSize = std::min ((int) slots.size(), current->voice.polyphony + overflowVoices);
        for (int s = 0; s < poolSize; ++s)
            if (slots[(size_t) s].state == SlotState::idle)
                return s;

        const auto oldest = oldestFading ([] (const Slot&) { return true; });

        if (oldest >= 0)
        {
            telemetry.forcedCuts.fetch_add (1, std::memory_order_relaxed);
            endSlot (oldest, t, VoiceEvent::Reason::forcedCut);
        }

        return oldest;
    }

    void insertActive (int s) noexcept
    {
        auto i = numActive++;
        while (i > 0 && active[(size_t) i - 1] > s)
        {
            active[(size_t) i] = active[(size_t) i - 1];
            --i;
        }
        active[(size_t) i] = s;
    }

    void kill (int s, int samples, VoiceEvent::Reason reason, std::int64_t t) noexcept
    {
        auto& v = slots[(size_t) s];
        if (v.state == SlotState::idle || v.state == SlotState::killing)
            return;

        v.dsp->fadeOut (samples);
        v.state = SlotState::killing;

        if (reason == VoiceEvent::Reason::steal || reason == VoiceEvent::Reason::voiceLimit || reason == VoiceEvent::Reason::notePolyphony)
            telemetry.steals.fetch_add (1, std::memory_order_relaxed);

        notify (VoiceEvent::Kind::kill, reason, s, t, samples);
    }

    void releaseSlot (int s, std::int64_t t) noexcept
    {
        auto& v = slots[(size_t) s];
        if (v.state != SlotState::held)
            return;

        v.state = SlotState::released;
        if (! v.ungated)
        {
            v.dsp->release();
            v.source.release();
        }

        notify (VoiceEvent::Kind::release, VoiceEvent::Reason::none, s, t);
    }

    void endSlot (int s, std::int64_t t, VoiceEvent::Reason reason) noexcept
    {
        auto& v = slots[(size_t) s];
        v.source.stop();
        v.state = SlotState::idle;

        for (int i = 0; i < numActive; ++i)
            if (active[(size_t) i] == s)
            {
                std::copy (active.begin() + i + 1, active.begin() + numActive, active.begin() + i);
                --numActive;
                break;
            }

        notify (VoiceEvent::Kind::end, reason, s, t);

        const auto n = v.note;
        v.note = -1;
        if (n >= 0)
        {
            --notes[(size_t) n].voices;
            checkNoteEnd (n, t);
        }
    }

    void notify (VoiceEvent::Kind kind, VoiceEvent::Reason reason, int s, std::int64_t t, int fade = 0) const noexcept
    {
        if (observer == nullptr)
            return;

        const auto& v = slots[(size_t) s];
        VoiceEvent e;
        e.kind = kind;
        e.reason = reason;
        e.slot = s;
        e.time = t;
        e.zone = v.zoneHandle;
        e.group = v.group;
        e.key = v.key;
        e.velocity = v.velocity;
        e.fadeSamples = fade;
        if (v.note >= 0)
        {
            e.channel = notes[(size_t) v.note].channel;
            e.noteId = notes[(size_t) v.note].noteId;
        }
        observer->voiceEvent (e);
    }

    void publishKeySwitch() noexcept
    {
        const auto epoch = current != nullptr ? current->keySwitchEpoch : 0u;
        telemetry.keySwitch.store (EngineTelemetry::packKeySwitch (epoch, lastKeySwitch), std::memory_order_relaxed);
    }

    void publishTelemetry() noexcept
    {
        int count = 0;
        for (size_t s = 0; s < slots.size(); ++s)
        {
            const auto& v = slots[s];
            auto& out = telemetry.voices[s];
            if (v.state == SlotState::idle)
            {
                out.zoneAndFrame.store (0, std::memory_order_relaxed);
                out.level.store (0.0f, std::memory_order_relaxed);
                continue;
            }

            count += counting (v) ? 1 : 0;
            out.zoneAndFrame.store (VoiceTelemetry::pack (v.zoneHandle, player::intOf (v.source.position())), std::memory_order_relaxed);
            out.level.store (v.level, std::memory_order_relaxed);
        }

        telemetry.activeVoices.store (count, std::memory_order_relaxed);
    }

    //==============================================================================
    EngineParts parts;
    EngineTelemetry telemetry;
    EngineObserver* observer = nullptr;

    double rate = 48000.0;
    int maxBlock = 512;
    bool prepared = false;

    std::vector<Slot> slots;
    std::array<int, maxPoolVoices> active {};       // busy slots in slot order: the order voices sum into a bus
    int numActive = 0;
    std::unique_ptr<voice::InstrumentModulation> instrumentModulation;
    TargetSums sums;

    std::atomic<EngineSnapshot*> pending { nullptr };
    EngineSnapshot* current = nullptr;
    std::array<EngineSnapshot*, maxDraining> draining {};
    int numDraining = 0;
    juce::AbstractFifo releaseFifo { releaseQueueCapacity };
    std::array<EngineSnapshot*, releaseQueueCapacity> releaseQueue {};
    std::array<EngineSnapshot*, maxRetiredLocal> retiredLocal {};
    int numRetiredLocal = 0;
    std::vector<std::unique_ptr<EngineSnapshot>> waiting;

    std::int64_t now = 0, nextTick = 0, blockStart = 0;
    std::uint64_t serial = 0;
    BlockContext context;
    player::Tier tier = player::Tier::standard;
    std::array<float, numFilters> cutoffSemitones {};
    bool snapSmoothers = true;

    /** What controlFor reads from the block besides the snapshot; a change starts a new controlEpoch. */
    struct ControlParameters
    {
        std::array<float, numFilters> cutoffSemitones {}, resonance {};
        std::array<float, 4> amp {};
        double tempo = 0.0;
    };

    ControlParameters controlParameters;
    std::uint64_t controlEpoch = 1;

    std::array<std::uint8_t, numCcs> ccRaw {};
    std::array<float, numCcs> ccTarget {};
    InstrumentSources instrument;
    float bendRaw = 0.0f, bendTarget = 0.0f, aftertouchTarget = 0.0f, modWheelTarget = 0.0f;
    int modMsb = 0, modLsb = -1;
    bool sustainDown = false, sostenutoDown = false;
    float ccPan = 0.0f;
    double cc7 = 1.0, cc11 = 1.0;
    std::array<float, 16> chanBend {}, chanPressure {}, chanSlide {};
    std::array<int, 16> rpnMsb {}, rpnLsb {};
    MpeLayout mpe;
    bool sessionMpe = false;
    int sessionMemberBend = -1;

    std::array<std::uint8_t, numKeys> keysDown {};
    int playableDown = 0;
    int lastKeySwitch = -1, previousKey = -1;
    int loadedKeySwitch = -1;               // what reset() returns to: set at the last load or key-switch edit

    std::array<Note, maxNotes> notes {};
    std::array<int, maxNotes> liveNotes {}, freeNotes {}, stack {};
    int numLive = 0, numFree = 0, stackSize = 0;
    int monoNote = -1;
    double lastNoteKey = -1.0;
    bool firstNotePending = false;

    std::vector<std::uint16_t> chainCounter, zoneCounter, zoneCounterSpare;
    std::vector<std::uint8_t> chainLast;
    myzel::dsp::Rng noteRng, roundRobinRng;

    std::array<bool, maxGroups> groupPass {}, groupEvaluated {}, groupRoundRobinUsed {}, groupStarted {};
    std::array<int, maxGroups> groupSelection {};
    std::array<float, maxGroups> groupStartFraction {};
    std::array<bool, maxChains> chainHit {};
    std::array<std::uint8_t, maxChains> chainPosition {};
    std::array<int, maxPoolVoices> victims {};
    std::array<bool, maxPoolVoices> victimUsed {};
    int numVictims = 0;
    std::array<std::pair<int, VoiceArgs>, maxPoolVoices> waitingZones {};
    int numWaiting = 0;

    std::array<int, numOutputBuses> busMap {};
    double busGain1 = 1.0, busGain2 = 1.0, busTarget = 1.0, busCoefficient = 0.0;
    std::array<std::array<float, tickSamples>, 2> scratch {};
    std::array<float, tickSamples> gainRun {};

    voice::TempoAnchor anchor;
    bool wasPlaying = false;

    std::array<NoteEnd, maxNoteEnds> ends {};
    int numEnds = 0;

    float coeffCc = 0.0f, coeffBend = 0.0f, coeffMacro = 0.0f, coeffExpression = 0.0f;
    int killSamples = 288, underrunSamples = 96, rampSamples = 96;
    std::int64_t youngSamples = 2400;

    // The last snapshot's stretcher slots, handed back to the next build that needs the same (message thread).
    std::mutex flexPoolLock;
    std::weak_ptr<flex::Pool> lastFlexPool;
};

//==============================================================================
Engine::Engine (EngineParts parts)
    : impl (std::make_unique<Impl> (std::move (parts)))
{
}

Engine::~Engine() = default;

void Engine::prepare (double sampleRate, int maximumBlockSize) { impl->prepare (sampleRate, maximumBlockSize); }

std::unique_ptr<EngineSnapshot> Engine::buildSnapshot (const Instrument& instrument, std::span<const ResolvedSample> samples) const
{
    const std::scoped_lock lock (impl->flexPoolLock);
    auto s = buildEngineSnapshot (instrument, samples, *impl->parts.voices, impl->parts.stream.get(), impl->parts.flex.get(), impl->lastFlexPool.lock());
    if (s->flexPool != nullptr)
        impl->lastFlexPool = s->flexPool;
    return s;
}

void Engine::publish (std::unique_ptr<EngineSnapshot> s) { impl->publish (std::move (s)); }
void Engine::collectGarbage() { impl->collectGarbage(); }
const EngineTelemetry& Engine::telemetry() const noexcept { return impl->telemetry; }
void Engine::reset() noexcept { impl->reset(); }

void Engine::process (EventList events, const BlockContext& context, const OutputBuses& buses, int numFrames) noexcept
{
    impl->process (events, context, buses, numFrames);
}

std::span<const NoteEnd> Engine::noteEnds() const noexcept { return { impl->ends.data(), (size_t) impl->numEnds }; }
std::int64_t Engine::time() const noexcept { return impl->now; }
void Engine::setObserver (EngineObserver* o) noexcept { impl->observer = o; }

} // namespace agate::engine
