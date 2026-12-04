#include "dsp/engine/InstrumentModel.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>

namespace agate::engine
{

namespace
{
    using Taken = std::function<bool (const juce::String&)>;

    std::set<juce::String> idSet (const Instrument& instrument, IdKind kind)
    {
        std::set<juce::String> ids;
        for (const auto& id : idsOf (instrument, kind))
            ids.insert (id);
        return ids;
    }

    /** Re-draws `id` if it is empty or already in `ids`, then claims it; true if it changed. */
    bool claimId (juce::String& id, IdKind kind, std::set<juce::String>& ids, juce::Random& random)
    {
        const bool redraw = id.isEmpty() || ids.count (id) > 0;

        if (redraw)
            id = drawId (kind, random, [&ids] (const juce::String& s) { return ids.count (s) > 0; });

        ids.insert (id);
        return redraw;
    }

    void giveNewHandles (Group& group)
    {
        group.handle = newHandle();
        for (auto& z : group.zones)
            z.handle = newHandle();
    }

    bool sameFile (const SampleRef& a, const SampleRef& b)
    {
        return a.path == b.path && a.absolutePath == b.absolutePath && a.fingerprint == b.fingerprint
            && a.container == b.container;
    }

    //==============================================================================
    class Validator
    {
    public:
        Validator (const IssueSink& s, juce::Random& r) : sink (s), random (r) {}

        /** Enters a member: `.key`, or `.key[index]` for an array element. */
        class Scope
        {
        public:
            Scope (Validator& v, const char* key, int index = -1) : owner (v), whatLength (v.what.length()), whereLength (v.where.length())
            {
                const auto dot = v.what.isEmpty() ? juce::String() : juce::String (".");
                v.what << dot << key;
                v.where << dot << key;
                if (index >= 0)
                    v.where << "[" << index << "]";
            }

            ~Scope()
            {
                owner.what = owner.what.substring (0, whatLength);
                owner.where = owner.where.substring (0, whereLength);
            }

            Scope (const Scope&) = delete;
            Scope& operator= (const Scope&) = delete;

        private:
            Validator& owner;
            int whatLength, whereLength;
        };

        void report (const char* code, const char* field, const juce::String& message)
        {
            if (! sink)
                return;

            const auto dot = what.isEmpty() || field == nullptr || *field == 0 ? juce::String() : juce::String (".");
            const juce::String f (field);
            sink ({ code, what + dot + f, where + dot + f, message });
        }

        template <typename T>
        void clamp (T& value, T lo, T hi, const char* field)
        {
            if constexpr (std::is_floating_point_v<T>)
            {
                if (! std::isfinite (value))
                {
                    const auto fixed = std::max (lo, std::min (T (0), hi));
                    report ("clamped", field, "not a finite number; set to " + juce::String (fixed));
                    value = fixed;
                    return;
                }
            }

            if (value < lo || value > hi)
            {
                // Not std::clamp: a reversed range is undefined there, and libstdc++ and MSVC disagree on it.
                const auto fixed = value < lo ? lo : hi;
                report ("clamped", field, juce::String (value) + " is outside " + juce::String (lo) + " … " + juce::String (hi)
                                              + "; set to " + juce::String (fixed));
                value = fixed;
            }
        }

        template <typename T>
        void order (T& lo, T& hi, const char* loField)
        {
            if (lo > hi)
            {
                report ("reordered", loField, "the range was reversed (" + juce::String (lo) + " > " + juce::String (hi) + "); swapped");
                std::swap (lo, hi);
            }
        }

        void points (Breakpoints& p, float xLo, float xHi, float yLo, float yHi, const char* field)
        {
            if ((int) p.size() > maxCurvePoints)
            {
                report ("dropped", field, juce::String ((int) p.size() - maxCurvePoints) + " points beyond " + juce::String (maxCurvePoints) + " dropped");
                p.resize ((size_t) maxCurvePoints);
            }

            bool clamped = false;
            for (auto& [x, y] : p)
            {
                const auto fx = std::isfinite (x) ? std::clamp (x, xLo, xHi) : xLo;
                const auto fy = std::isfinite (y) ? std::clamp (y, yLo, yHi) : yLo;
                clamped = clamped || ! juce::exactlyEqual (fx, x) || ! juce::exactlyEqual (fy, y);
                x = fx;
                y = fy;
            }

            if (clamped)
                report ("clamped", field, "points outside x " + juce::String (xLo) + " … " + juce::String (xHi) + ", y "
                                              + juce::String (yLo) + " … " + juce::String (yHi) + " clamped");

            const auto byX = [] (const auto& a, const auto& b) { return a.first < b.first; };
            if (! std::is_sorted (p.begin(), p.end(), byX))
            {
                std::stable_sort (p.begin(), p.end(), byX);
                report ("reordered", field, "points sorted by x");
            }
        }

        void offsets (Offsets& o)
        {
            const Scope s (*this, "offsets");

            for (int f = 0; f < numFilters; ++f)
            {
                const Scope sf (*this, f == 0 ? "filter1" : "filter2");
                clamp (o.cutoff[(size_t) f], -120.0f, 120.0f, "cutoff");
                clamp (o.resonance[(size_t) f], -1.0f, 1.0f, "resonance");
            }

            clamp (o.drive, -1.0f, 1.0f, "drive");

            static constexpr const char* envNames[] { "env1", "env2", "env3" };
            static constexpr const char* timeNames[] { "delay", "attack", "hold", "decay", "release" };

            for (int e = 0; e < numEnvelopes; ++e)
            {
                const Scope se (*this, envNames[e]);
                for (int t = 0; t < 5; ++t)
                    clamp (o.envTime[(size_t) e][(size_t) t], -20.0f, 20.0f, timeNames[t]);
                clamp (o.envSustain[(size_t) e], -1.0f, 1.0f, "sustain");
            }
        }

        void envelope (EnvelopeSettings& e)
        {
            clamp (e.delay, 0.0f, 10.0f, "delay");
            clamp (e.attack, 0.0f, 20.0f, "attack");
            clamp (e.hold, 0.0f, 10.0f, "hold");
            clamp (e.decay, 0.0f, 20.0f, "decay");
            clamp (e.sustain, 0.0f, 1.0f, "sustain");
            clamp (e.release, 0.0f, 20.0f, "release");
            clamp (e.attackCurve, -1.0f, 1.0f, "attackCurve");
            clamp (e.decayCurve, -1.0f, 1.0f, "decayCurve");
            clamp (e.releaseCurve, -1.0f, 1.0f, "releaseCurve");
            clamp (e.velocity, 0.0f, 1.0f, "velocity");
        }

        void voice (VoiceSettings& v)
        {
            const Scope s (*this, "voice");

            clamp (v.bendUp, 0, 96, "bendUp");
            clamp (v.bendDown, 0, 96, "bendDown");
            clamp (v.polyphony, 1, maxPolyphony, "polyphony");
            clamp (v.flexPolyphony, 1, 64, "flexPolyphony");
            {
                const Scope sm (*this, "mpe");
                clamp (v.mpeBend, 0, 96, "bendRange");
            }
            clamp (v.articulationCc, -1, 127, "articulationCc");

            if (v.seed == 0)
            {
                report ("clamped", "seed", "the seed must not be 0; set to the default");
                v.seed = VoiceSettings().seed;
            }

            clamp (v.drive, 0.0f, 1.0f, "drive");
            {
                const Scope sf (*this, "filters");
                clamp (v.blend, 0.0f, 1.0f, "blend");
                for (int f = 0; f < numFilters; ++f)
                {
                    const Scope sff (*this, f == 0 ? "filter1" : "filter2");
                    clamp (v.filters[(size_t) f].keyTrack, 0.0f, 2.0f, "keyTrack");
                    clamp (v.filters[(size_t) f].keyCenter, 0, 127, "keyCenter");
                }
            }
            {
                const Scope se (*this, "envelopes");
                static constexpr const char* names[] { "env1", "env2", "env3" };
                for (int e = 0; e < numEnvelopes; ++e)
                {
                    const Scope see (*this, names[e]);
                    envelope (v.env[(size_t) e]);
                }
            }
            {
                const Scope sl (*this, "lfos");
                static constexpr const char* names[] { "lfo1", "lfo2", "lfo3", "lfo4" };
                for (int l = 0; l < numLfos; ++l)
                {
                    const Scope sll (*this, names[l]);
                    auto& lfo = v.lfo[(size_t) l];
                    clamp (lfo.rateHz, 0.01f, 100.0f, "rate");
                    clamp (lfo.delay, 0.0f, 10.0f, "delay");
                    clamp (lfo.fade, 0.0f, 10.0f, "fade");
                    clamp (lfo.phase, 0.0f, 1.0f, "phase");
                }
            }
            {
                const Scope sc (*this, "velocityCurve");
                points (v.velocityCurve.points, 1.0f, 127.0f, 0.0f, 1.0f, "points");
            }

            if (v.keySwitch.has_value())
            {
                const Scope sk (*this, "keySwitch");
                auto& k = *v.keySwitch;
                clamp (k.lo, 0, 127, "lo");
                clamp (k.hi, 0, 127, "hi");
                order (k.lo, k.hi, "lo");
                clamp (k.defaultKey, k.lo, k.hi, "default");
                if (k.latched.has_value())
                    clamp (*k.latched, k.lo, k.hi, "latched");
            }
        }

        void globals (Globals& g)
        {
            const Scope s (*this, "globals");
            clamp (g.volume, -60.0f, 12.0f, "volume");
            clamp (g.pan, -100.0f, 100.0f, "pan");
            clamp (g.tune, -24.0f, 24.0f, "tune");
            clamp (g.glide, 0.0f, 5000.0f, "glide");

            static constexpr const char* macros[] { "macro1", "macro2", "macro3", "macro4", "macro5", "macro6", "macro7", "macro8" };
            for (int m = 0; m < numMacros; ++m)
                clamp (g.macros[(size_t) m], 0.0f, 100.0f, macros[m]);

            clamp (g.filterCutoff[0], 20.0f, 20000.0f, "filter1Cutoff");
            clamp (g.filterCutoff[1], 20.0f, 20000.0f, "filter2Cutoff");
            clamp (g.filterResonance[0], 0.0f, 100.0f, "filter1Resonance");
            clamp (g.filterResonance[1], 0.0f, 100.0f, "filter2Resonance");
            clamp (g.ampAttack, 0.0f, 20000.0f, "ampAttack");
            clamp (g.ampDecay, 0.0f, 20000.0f, "ampDecay");
            clamp (g.ampSustain, 0.0f, 100.0f, "ampSustain");
            clamp (g.ampRelease, 0.0f, 20000.0f, "ampRelease");
        }

        void sample (SampleRef& s)
        {
            if (s.fingerprint.size < -1)
            {
                report ("clamped", "fingerprint", "a negative size; the fingerprint is unknown");
                s.fingerprint = {};
            }

            if (s.container.type == SampleContainer::Type::sf2)
            {
                const Scope sc (*this, "container");
                clamp (s.container.index, -1, 65535, "index");
                clamp (s.container.pair, -1, 65535, "pair");
            }

            if (s.info.has_value())
            {
                const Scope si (*this, "info");
                clamp (s.info->frames, std::int64_t (0), maxFrame, "frames");
                clamp (s.info->rate, 0.0, 1.0e7, "rate");
                clamp (s.info->channels, 0, 1024, "channels");
                clamp (s.info->bits, 0, 64, "bits");
            }
        }

        void rules (Rules& r)
        {
            const Scope s (*this, "rules");

            if (r.keySwitch.has_value())
            {
                const Scope sk (*this, "keySwitch");
                clamp (r.keySwitch->lo, 0, 127, "lo");
                clamp (r.keySwitch->hi, 0, 127, "hi");
                order (r.keySwitch->lo, r.keySwitch->hi, "lo");
            }

            if ((int) r.cc.size() > maxCcRules)
            {
                report ("dropped", "cc", juce::String ((int) r.cc.size() - maxCcRules) + " CC rules beyond " + juce::String (maxCcRules) + " dropped");
                r.cc.resize ((size_t) maxCcRules);
            }

            for (size_t i = 0; i < r.cc.size(); ++i)
            {
                const Scope sc (*this, "cc", (int) i);
                clamp (r.cc[i].cc, 0, 127, "cc");
                clamp (r.cc[i].lo, 0, 127, "lo");
                clamp (r.cc[i].hi, 0, 127, "hi");
                order (r.cc[i].lo, r.cc[i].hi, "lo");
            }

            auto intRange = [this] (std::optional<IntRange>& range, const char* name, int lo, int hi)
            {
                if (! range.has_value())
                    return;
                const Scope sr (*this, name);
                clamp (range->lo, lo, hi, "lo");
                clamp (range->hi, lo, hi, "hi");
                order (range->lo, range->hi, "lo");
            };

            auto floatRange = [this] (std::optional<FloatRange>& range, const char* name, float lo, float hi)
            {
                if (! range.has_value())
                    return;
                const Scope sr (*this, name);
                clamp (range->lo, lo, hi, "lo");
                clamp (range->hi, lo, hi, "hi");
                order (range->lo, range->hi, "lo");
            };

            intRange (r.articulation, "articulation", 0, 127);
            intRange (r.channel, "channel", 1, 16);
            floatRange (r.bend, "bend", -1.0f, 1.0f);
            floatRange (r.tempo, "tempo", 0.0f, 999.0f);

            clamp (r.releaseDecay, 0.0f, 96.0f, "releaseDecay");

            if (r.roundRobin.has_value())
            {
                const Scope sr (*this, "roundRobin");
                clamp (r.roundRobin->length, 1, maxRoundRobinLength, "length");
                clamp (r.roundRobin->position, 1, r.roundRobin->length, "position");
            }
        }

        void zone (Zone& z)
        {
            {
                const Scope s (*this, "key");
                clamp (z.keyLo, 0, 127, "lo");
                clamp (z.keyHi, 0, 127, "hi");
                order (z.keyLo, z.keyHi, "lo");
                clamp (z.rootKey, 0, 127, "root");
            }
            {
                const Scope s (*this, "velocity");
                clamp (z.velLo, 1, 127, "lo");
                clamp (z.velHi, 1, 127, "hi");
                order (z.velLo, z.velHi, "lo");
            }

            clamp (z.fineTune, -100.0f, 100.0f, "fineTune");
            clamp (z.pitchTracking, 0.0f, 2.0f, "pitchTrack");
            clamp (z.levelDb, silenceDb, 24.0f, "level");
            clamp (z.pan, -1.0f, 1.0f, "pan");
            clamp (z.keyScaleDbPerOct, -12.0f, 12.0f, "keyLevel");
            {
                const Scope s (*this, "xfade");
                {
                    const Scope sk (*this, "key");
                    clamp (z.keyFadeIn, 0, 127, "in");
                    clamp (z.keyFadeOut, 0, 127, "out");
                }
                const Scope sv (*this, "velocity");
                clamp (z.velFadeIn, 0, 127, "in");
                clamp (z.velFadeOut, 0, 127, "out");
            }

            // One frame below the cap, so the anchor and loop ranges after it are never empty.
            clamp (z.start, std::int64_t (0), maxFrame - 1, "start");

            if (z.end != endOfSample)
            {
                clamp (z.end, std::int64_t (0), maxFrame, "end");
                if (z.end <= z.start)
                {
                    report ("clamped", "end", "the end is not after the start; the zone plays to the end of the audio");
                    z.end = endOfSample;
                }
            }

            const auto length = z.end == endOfSample ? maxFrame : z.end - z.start;
            clamp (z.fadeIn, std::int64_t (0), length, "fadeIn");
            clamp (z.fadeOut, std::int64_t (0), length, "fadeOut");
            clamp (z.anchor, z.start, z.end == endOfSample ? maxFrame : z.end - 1, "anchor");

            {
                const Scope s (*this, "loop");
                auto& l = z.loop;
                const auto last = z.end == endOfSample ? maxFrame - 1 : z.end - 1;
                clamp (l.start, z.start, last, "start");

                if (l.end != endOfSample)
                    clamp (l.end, l.start + 1, last + 1, "end");

                const auto loopEnd = l.end != endOfSample ? l.end : (z.end != endOfSample ? z.end : maxFrame);
                clamp (l.crossfade, std::int64_t (0), std::min (loopEnd - l.start, l.start - z.start), "crossfade");
                clamp (l.crossfadeR, -0.5f, 1.0f, "crossfadeR");
            }

            clamp (z.output, -1, numOutputBuses - 1, "output");

            {
                const Scope s (*this, "roundRobin");
                clamp (z.rrLength, 0, maxRoundRobinLength, "length");
                clamp (z.rrPosition, z.rrLength == 0 ? 0 : 1, z.rrLength, "position");
            }
            {
                const Scope s (*this, "random");
                clamp (z.randomLo, 0.0f, 1.0f, "lo");
                clamp (z.randomHi, 0.0f, 1.0f, "hi");
                order (z.randomLo, z.randomHi, "lo");
                if (! (z.randomLo < z.randomHi))
                {
                    report ("clamped", "lo", "an empty random range; set to 0 … 1");
                    z.randomLo = 0.0f;
                    z.randomHi = 1.0f;
                }
            }

            offsets (z.offsets);

            if (z.flex.has_value())
            {
                const Scope s (*this, "flex");
                clamp (z.flex->speed, 0.25f, 4.0f, "speed");
                clamp (z.flex->tempo, 1.0, 999.0, "tempo");
                clamp (z.flex->beats, 0.0, 4096.0, "beats");
            }

            if (z.slice.has_value())
            {
                const Scope s (*this, "slice");
                clamp (*z.slice, 0, 4095, "index");
            }
        }

        void group (Group& g)
        {
            clamp (g.tint, 0, 255, "tint");
            clamp (g.levelDb, silenceDb, 12.0f, "level");
            clamp (g.pan, -1.0f, 1.0f, "pan");
            clamp (g.output, 0, numOutputBuses - 1, "output");
            offsets (g.offsets);

            {
                const Scope s (*this, "xfadeSource");
                if (g.crossfadeSource == CrossfadeSource::cc)
                    clamp (g.crossfadeNumber, 0, 127, "cc");
                else if (g.crossfadeSource == CrossfadeSource::macro)
                    clamp (g.crossfadeNumber, 1, numMacros, "index");
                else
                    g.crossfadeNumber = 0;
            }

            rules (g.rules);
            clamp (g.voiceLimit, 0, maxPolyphony, "voiceLimit");
            clamp (g.notePolyphony, 0, 16, "notePolyphony");
            {
                const Scope s (*this, "choke");
                clamp (g.choke.chokeClass, 0, maxChokeClasses, "class");
                clamp (g.choke.fade, 0.002f, 0.5f, "fade");
            }
        }

        void sourceNumber (ModSource source, int& number, const char* ccField)
        {
            if (source == ModSource::cc)
                clamp (number, 0, 127, ccField);
            else if (source == ModSource::macro)
                clamp (number, 1, numMacros, "index");
            else
                number = 0;
        }

        void slot (MatrixSlot& m)
        {
            {
                const Scope s (*this, "source");
                sourceNumber (m.source.source, m.source.number, "cc");

                if (m.source.source != ModSource::none)
                {
                    const Scope sc (*this, "curve");
                    if (infoOf (m.source.source).bipolar)
                        points (m.source.points, -1.0f, 1.0f, -1.0f, 1.0f, "points");
                    else
                        points (m.source.points, 0.0f, 127.0f, -1.0f, 1.0f, "points");
                }
            }
            {
                const Scope s (*this, "via");
                sourceNumber (m.via.source, m.via.number, "cc");
                if (m.via.source == ModSource::none)
                    m.via.invert = false;
            }

            if (m.target != ModTarget::none)
            {
                const auto limit = infoOf (m.target).amountLimit;
                clamp (m.amount, -limit, limit, "amount");
                clamp (m.amountAtViaMin, -limit, limit, "amountAtViaMin");
            }
        }

        void quick (QuickSettings& q)
        {
            const Scope s (*this, "quick");
            {
                const Scope ss (*this, "slice");
                clamp (q.slice.sensitivity, 0.0f, 1.0f, "sensitivity");
                clamp (q.slice.divisions, 1, 256, "divisions");
                clamp (q.slice.startKey, 0, 127, "startKey");
                clamp (q.slice.fadeIn, 0.0f, 1.0f, "fadeIn");
                clamp (q.slice.fadeOut, 0.0f, 1.0f, "fadeOut");
            }
            const Scope sr (*this, "record");
            clamp (q.record.thresholdDb, -96.0f, 0.0f, "threshold");
            clamp (q.record.maxSeconds, 1.0f, 600.0f, "maxSeconds");
        }

        void ui (InstrumentUi& u)
        {
            const Scope s (*this, "ui");
            {
                const Scope sm (*this, "map");
                clamp (u.mapKeyLo, 0, 127, "keyLo");
                clamp (u.mapKeyHi, 0, 127, "keyHi");
                order (u.mapKeyLo, u.mapKeyHi, "keyLo");
                clamp (u.mapVelocityZoom, 0.25f, 16.0f, "velocityZoom");
            }
            const Scope sw (*this, "wave");
            clamp (u.waveStart, std::int64_t (0), maxFrame, "start");
            clamp (u.waveEnd, std::int64_t (0), maxFrame, "end");
            order (u.waveStart, u.waveEnd, "start");
        }

        void ids (Instrument& instrument)
        {
            auto check = [this] (juce::String& id, IdKind kind, std::set<juce::String>& seen)
            {
                const auto before = id;
                if (claimId (id, kind, seen, random))
                    report ("idRedrawn", "id", before.isEmpty() ? "an empty ID; drew " + id
                                                                : "the ID " + before + " is used twice; drew " + id);
            };

            std::set<juce::String> samples, groups, zones, slots;

            for (size_t i = 0; i < instrument.samples.size(); ++i)
            {
                const Scope s (*this, "samples", (int) i);
                check (instrument.samples[i].id, IdKind::sample, samples);
            }

            for (size_t gi = 0; gi < instrument.groups.size(); ++gi)
            {
                const Scope s (*this, "groups", (int) gi);
                auto& g = instrument.groups[gi];
                check (g.id, IdKind::group, groups);

                for (size_t zi = 0; zi < g.zones.size(); ++zi)
                {
                    const Scope sz (*this, "zones", (int) zi);
                    check (g.zones[zi].id, IdKind::zone, zones);
                }
            }

            for (size_t i = 0; i < instrument.matrix.size(); ++i)
            {
                const Scope s (*this, "matrix", (int) i);
                check (instrument.matrix[i].id, IdKind::slot, slots);
            }

            for (size_t gi = 0; gi < instrument.groups.size(); ++gi)
            {
                const Scope s (*this, "groups", (int) gi);
                auto& g = instrument.groups[gi];

                for (size_t zi = 0; zi < g.zones.size(); ++zi)
                {
                    const Scope sz (*this, "zones", (int) zi);
                    const auto& z = g.zones[zi];
                    if (z.sampleId.isNotEmpty() && samples.count (z.sampleId) == 0)
                        report ("danglingReference", "sample", "no sample " + z.sampleId + "; the zone is silent");
                }
            }

            for (size_t i = 0; i < instrument.matrix.size(); ++i)
            {
                const Scope s (*this, "matrix", (int) i);
                const auto& scope = instrument.matrix[i].scopeGroupId;
                if (scope.isNotEmpty() && groups.count (scope) == 0)
                    report ("danglingReference", "scope", "no group " + scope + "; the slot is bypassed");
            }
        }

        void instrument (Instrument& instrument)
        {
            if ((int) instrument.groups.size() > maxGroups)
            {
                report ("dropped", "groups", juce::String ((int) instrument.groups.size() - maxGroups) + " groups beyond " + juce::String (maxGroups) + " dropped");
                instrument.groups.resize ((size_t) maxGroups);
            }

            if ((int) instrument.matrix.size() > numMatrixSlots)
            {
                report ("dropped", "matrix", juce::String ((int) instrument.matrix.size() - numMatrixSlots) + " slots beyond " + juce::String (numMatrixSlots) + " dropped");
                instrument.matrix.resize ((size_t) numMatrixSlots);
            }

            ids (instrument);
            globals (instrument.globals);
            voice (instrument.voice);

            for (size_t i = 0; i < instrument.samples.size(); ++i)
            {
                const Scope s (*this, "samples", (int) i);
                sample (instrument.samples[i]);
            }

            for (size_t gi = 0; gi < instrument.groups.size(); ++gi)
            {
                const Scope s (*this, "groups", (int) gi);
                auto& g = instrument.groups[gi];
                group (g);

                for (size_t zi = 0; zi < g.zones.size(); ++zi)
                {
                    const Scope sz (*this, "zones", (int) zi);
                    zone (g.zones[zi]);
                }
            }

            for (size_t i = 0; i < instrument.matrix.size(); ++i)
            {
                const Scope s (*this, "matrix", (int) i);
                slot (instrument.matrix[i]);
            }

            if (instrument.quick.has_value())
                quick (*instrument.quick);

            ui (instrument.ui);
        }

    private:
        const IssueSink& sink;
        juce::Random& random;
        juce::String what, where;
    };
} // namespace

//==============================================================================
char idPrefix (IdKind kind) noexcept
{
    switch (kind)
    {
        case IdKind::group: return 'g';
        case IdKind::zone: return 'z';
        case IdKind::sample: return 's';
        case IdKind::slot: return 'm';
    }

    return '?';
}

bool isCanonicalId (IdKind kind, const juce::String& id)
{
    return id.length() == 9 && id[0] == (juce::juce_wchar) idPrefix (kind) && id.substring (1).containsOnly ("0123456789abcdef");
}

juce::String drawId (IdKind kind, juce::Random& random, const Taken& taken)
{
    for (;;)
    {
        const auto bits = (std::uint32_t) random.nextInt();
        const auto id = juce::String::charToString ((juce::juce_wchar) idPrefix (kind))
                      + juce::String::toHexString ((juce::int64) bits).paddedLeft ('0', 8);

        if (! taken || ! taken (id))
            return id;
    }
}

juce::StringArray idsOf (const Instrument& instrument, IdKind kind)
{
    juce::StringArray ids;

    switch (kind)
    {
        case IdKind::group:
            for (const auto& g : instrument.groups)
                ids.add (g.id);
            break;

        case IdKind::zone:
            for (const auto& g : instrument.groups)
                for (const auto& z : g.zones)
                    ids.add (z.id);
            break;

        case IdKind::sample:
            for (const auto& s : instrument.samples)
                ids.add (s.id);
            break;

        case IdKind::slot:
            for (const auto& m : instrument.matrix)
                ids.add (m.id);
            break;
    }

    return ids;
}

//==============================================================================
std::vector<MatrixSlot> defaultMatrixSlots (juce::Random& random, const Taken& taken)
{
    std::vector<MatrixSlot> slots (3);
    std::set<juce::String> drawn;

    for (auto& m : slots)
    {
        m.id = drawId (IdKind::slot, random, [&] (const juce::String& id) { return drawn.count (id) > 0 || (taken && taken (id)); });
        drawn.insert (m.id);
    }

    slots[0].source.source = ModSource::env2;
    slots[0].target = ModTarget::filter1Cutoff;

    slots[1].source.source = ModSource::lfo1;
    slots[1].via.source = ModSource::modWheel;
    slots[1].target = ModTarget::pitch;

    slots[2].source.source = ModSource::velocity;
    slots[2].target = ModTarget::filter1Cutoff;

    return slots;
}

Instrument newInstrument (juce::Random& random)
{
    Instrument instrument;

    Group group;
    group.id = drawId (IdKind::group, random, {});
    group.name = "Group 1";
    instrument.groups.push_back (std::move (group));

    instrument.matrix = defaultMatrixSlots (random, {});
    assignHandles (instrument);
    return instrument;
}

void assignHandles (Instrument& instrument)
{
    for (auto& s : instrument.samples)
        if (s.handle == noHandle)
            s.handle = newHandle();

    for (auto& g : instrument.groups)
    {
        if (g.handle == noHandle)
            g.handle = newHandle();

        for (auto& z : g.zones)
            if (z.handle == noHandle)
                z.handle = newHandle();
    }

    for (auto& m : instrument.matrix)
        if (m.handle == noHandle)
            m.handle = newHandle();
}

void clearRunTimeFields (Instrument& instrument)
{
    for (auto& s : instrument.samples)
        s.handle = noHandle;

    for (auto& g : instrument.groups)
    {
        g.handle = noHandle;
        for (auto& z : g.zones)
        {
            z.handle = noHandle;
            z.missing = false;
        }
    }

    for (auto& m : instrument.matrix)
        m.handle = noHandle;
}

//==============================================================================
MergeResult mergeInstrument (Instrument& into, Instrument from, juce::Random& random)
{
    MergeResult result;

    auto sampleIds = idSet (into, IdKind::sample);
    auto groupIds = idSet (into, IdKind::group);
    auto zoneIds = idSet (into, IdKind::zone);
    auto slotIds = idSet (into, IdKind::slot);

    std::map<juce::String, juce::String> sampleMap, groupMap;

    for (auto& s : from.samples)
    {
        const auto old = s.id;

        if (const auto* existing = into.findSample (s.id); existing != nullptr && sameFile (*existing, s))
        {
            ++result.samplesShared;
            continue;
        }

        if (claimId (s.id, IdKind::sample, sampleIds, random))
        {
            ++result.idsRedrawn;
            sampleMap[old] = s.id;
        }

        s.handle = newHandle();
        into.samples.push_back (std::move (s));
    }

    auto remapSample = [&sampleMap] (juce::String& id)
    {
        if (const auto it = sampleMap.find (id); it != sampleMap.end())
            id = it->second;
    };

    for (auto& g : from.groups)
    {
        if ((int) into.groups.size() >= maxGroups)
        {
            ++result.groupsDropped;
            continue;
        }

        const auto old = g.id;
        if (claimId (g.id, IdKind::group, groupIds, random))
        {
            ++result.idsRedrawn;
            groupMap[old] = g.id;
        }

        for (auto& z : g.zones)
        {
            if (claimId (z.id, IdKind::zone, zoneIds, random))
                ++result.idsRedrawn;

            remapSample (z.sampleId);
            if (z.flex.has_value())
                remapSample (z.flex->renderedSampleId);
            z.missing = false;
        }

        giveNewHandles (g);
        into.groups.push_back (std::move (g));
    }

    for (auto& m : from.matrix)
    {
        if ((int) into.matrix.size() >= numMatrixSlots)
        {
            ++result.slotsDropped;
            continue;
        }

        if (claimId (m.id, IdKind::slot, slotIds, random))
            ++result.idsRedrawn;

        if (const auto it = groupMap.find (m.scopeGroupId); it != groupMap.end())
            m.scopeGroupId = it->second;

        m.handle = newHandle();
        into.matrix.push_back (std::move (m));
    }

    return result;
}

void pasteZones (Instrument& instrument, size_t groupIndex, std::vector<Zone> zones, juce::Random& random)
{
    jassert (groupIndex < instrument.groups.size());
    auto zoneIds = idSet (instrument, IdKind::zone);
    auto& group = instrument.groups[groupIndex];

    for (auto& z : zones)
    {
        claimId (z.id, IdKind::zone, zoneIds, random);
        z.handle = newHandle();
        group.zones.push_back (std::move (z));
    }
}

void pasteGroup (Instrument& instrument, Group group, juce::Random& random)
{
    auto groupIds = idSet (instrument, IdKind::group);
    auto zoneIds = idSet (instrument, IdKind::zone);

    claimId (group.id, IdKind::group, groupIds, random);
    for (auto& z : group.zones)
        claimId (z.id, IdKind::zone, zoneIds, random);

    giveNewHandles (group);
    instrument.groups.push_back (std::move (group));
}

//==============================================================================
void validate (Instrument& instrument, const IssueSink& sink, juce::Random& random)
{
    Validator (sink, random).instrument (instrument);
}

} // namespace agate::engine
