#include "formats/SfzExport.h"

#include "dsp/stream/HeldLength.h"
#include "formats/Json.h"
#include "formats/PackZip.h"
#include "formats/SfzImport.h"
#include "formats/SoundFontReader.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <set>

namespace agate::formats
{

using namespace engine;

namespace
{
    using Severity = ReportItem::Severity;

    // Six significant digits: a float's sum or product reads 0.3, not 0.30000001.
    std::string num (double x)
    {
        if (juce::exactlyEqual (x, 0.0) || ! std::isfinite (x))
            return "0";
        const auto scale = std::pow (10.0, 5.0 - std::floor (std::log10 (std::abs (x))));
        return json::formatDouble (std::round (x * scale) / scale);
    }
    std::string num (float x) { return num ((double) x); }
    std::string num (int x) { return std::to_string (x); }
    std::string num (std::int64_t x) { return std::to_string (x); }

    std::string line (const juce::String& s)
    {
        return s.replaceCharacters ("\r\n", "  ").trim().toStdString();
    }

    /** What the export cannot carry, grouped by what. */
    class Lost
    {
    public:
        void add (Severity s, const juce::String& what, const juce::String& where, const juce::String& message)
        {
            const auto key = std::make_pair ((int) s, what);
            if (const auto it = index.find (key); it != index.end())
            {
                ++items[it->second].count;
                return;
            }
            ReportItem item;
            item.severity = s;
            item.code = s == Severity::approximated ? "approximated" : "lost";
            item.what = what;
            item.where = where;
            item.message = message;
            index.emplace (key, items.size());
            items.push_back (item);
        }

        void lost (const juce::String& what, const juce::String& where, const juce::String& message)
        {
            add (Severity::unsupported, what, where, message);
        }

        void approximated (const juce::String& what, const juce::String& where, const juce::String& message)
        {
            add (Severity::approximated, what, where, message);
        }

        std::vector<ReportItem> items;

    private:
        std::map<std::pair<int, juce::String>, size_t> index;
    };

    using Opcodes = std::vector<std::pair<std::string, std::string>>;

    void put (Opcodes& o, std::string name, std::string value) { o.emplace_back (std::move (name), std::move (value)); }

    constexpr float timeMax[] { 10.0f, 20.0f, 10.0f, 20.0f, 20.0f };      // delay, attack, hold, decay, release
    constexpr const char* timeNames[] { "delay", "attack", "hold", "decay", "release" };
    constexpr const char* egNames[] { "ampeg", "fileg", "pitcheg" };

    float baseTime (const Instrument& inst, int env, int t)
    {
        const auto& e = inst.voice.env[(size_t) env];
        if (env == 0)
        {
            switch (t)
            {
                case 1: return inst.globals.ampAttack / 1000.0f;
                case 3: return inst.globals.ampDecay / 1000.0f;
                case 4: return inst.globals.ampRelease / 1000.0f;
                default: break;
            }
        }
        const float values[] { e.delay, e.attack, e.hold, e.decay, e.release };
        return values[t];
    }

    float baseSustain (const Instrument& inst, int env)
    {
        return env == 0 ? inst.globals.ampSustain / 100.0f : inst.voice.env[(size_t) env].sustain;
    }

    std::string filterType (const FilterSettings& f)
    {
        switch (f.mode)
        {
            case FilterMode::lowpass:  return f.slope24 ? "lpf_4p" : "lpf_2p";
            case FilterMode::highpass: return f.slope24 ? "hpf_4p" : "hpf_2p";
            case FilterMode::bandpass: return "bpf_2p";
            case FilterMode::notch:    return "brf_2p";
            case FilterMode::peak:     return "pkf_2p";
            case FilterMode::ladder:   return "lpf_4p";
            case FilterMode::off:      break;
        }
        return {};
    }

    class Writer
    {
    public:
        Writer (const Instrument& i, const juce::File& sfz, const SfzExportOptions& o)
            : inst (i), sfzFile (sfz), options (o) {}

        SfzExport run()
        {
            SfzExport result;
            usedEnv[0] = true;
            for (const auto& s : inst.matrix)
                for (auto src : { s.source.source, s.via.source })
                {
                    if (src == ModSource::env2)
                        usedEnv[1] = true;
                    if (src == ModSource::env3)
                        usedEnv[2] = true;
                }

            reportInstrument();
            assignMacroCcs();

            Opcodes global, control;
            globalOpcodes (global);
            std::map<juce::String, Opcodes> scoped;
            for (const auto& slot : inst.matrix)
            {
                auto& into = slot.scopeGroupId.isEmpty() ? global : scoped[slot.scopeGroupId];
                if (slot.scopeGroupId.isNotEmpty() && inst.findGroup (slot.scopeGroupId) == nullptr)
                {
                    lost.lost ("matrix", "matrix", "a slot scoped to a group that does not exist");
                    continue;
                }
                slotOpcodes (slot, into);
            }
            controlOpcodes (control);

            std::string& t = text;
            t += "// " + line (inst.meta.name) + ": exported by Agate\n";
            if (inst.meta.author.isNotEmpty())
                t += "// " + line (inst.meta.author) + "\n";
            t += "\n";
            if (! control.empty())
                section ("control", control);
            for (const auto& [points, index] : curves)
            {
                t += "<curve>\ncurve_index=" + std::to_string (index) + "\n";
                for (const auto& [x, y] : curveValues[(size_t) index - 7])
                    t += "v" + juce::String (x).paddedLeft ('0', 3).toStdString() + "=" + num (y) + "\n";
                t += "\n";
            }
            section ("global", global);

            for (const auto& g : inst.groups)
            {
                Opcodes group;
                groupOpcodes (g, group);
                const auto it = scoped.find (g.id);
                if (it != scoped.end())
                    group.insert (group.end(), it->second.begin(), it->second.end());
                section ("group", group);

                for (const auto& z : g.zones)
                {
                    Opcodes region;
                    if (! regionOpcodes (g, z, region))
                        continue;
                    section ("region", region);
                }
            }

            result.text = std::move (text);
            result.report = lost.items;
            result.copies = copies;
            result.decodes = decodes;
            return result;
        }

    private:
        const Instrument& inst;
        juce::File sfzFile;
        const SfzExportOptions& options;
        Lost lost;
        std::string text;
        std::array<bool, 3> usedEnv {};
        std::map<std::string, int> curves;                  // points key → curve_index
        std::vector<Breakpoints> curveValues;
        std::map<int, int> macroCc;                         // macro 1…8 → CC
        std::vector<std::pair<juce::File, juce::File>> copies;
        std::vector<std::pair<SampleRef, juce::File>> decodes;
        std::map<juce::String, juce::String> collectedNames;
        std::map<juce::String, std::vector<std::pair<const MatrixSlot*, bool>>> perRegionSlots;    // group id ("" all) → sampleStart slots

        /** A label SFZ reads back as one value: `=`, `<`, `>` and `//` would start an opcode, a header or a comment. */
        std::string label (const juce::String& s, const juce::String& where)
        {
            auto safe = juce::String (line (s)).replaceCharacter ('=', '-').replaceCharacter ('<', '(').replaceCharacter ('>', ')');
            while (safe.contains ("//"))
                safe = safe.replace ("//", "/");
            if (safe != juce::String (line (s)))
                lost.approximated ("label", where, "a name with '=', '<', '>' or '//' is written with those replaced");
            return safe.toStdString();
        }

        void section (const char* header, const Opcodes& opcodes)
        {
            text += "<" + std::string (header) + ">\n";
            for (const auto& [name, value] : opcodes)
                text += name + "=" + value + "\n";
            text += "\n";
        }

        //==============================================================================
        void reportInstrument()
        {
            const auto& v = inst.voice;
            if (! juce::exactlyEqual (v.drive, 0.0f))
                lost.lost ("drive", "voice", "SFZ has no drive stage");
            if (v.routing != FilterRouting::serial)
                lost.lost ("filter routing", "voice", "parallel filters are written as serial ones");
            if (! juce::exactlyEqual (v.blend, 1.0f))
                lost.lost ("filter blend", "voice", "SFZ has no filter blend");
            for (int f = 0; f < numFilters; ++f)
                if (v.filters[(size_t) f].mode == FilterMode::ladder)
                    lost.approximated ("ladder", "voice", "the ladder filter is written as lpf_4p");
            if (! juce::exactlyEqual (v.env[0].velocity, 1.0f))
                lost.lost ("env1 velocity", "voice", "amplitude velocity sensitivity other than 100 % is not written");
            if (! juce::exactlyEqual (v.env[1].velocity, 0.0f) || ! juce::exactlyEqual (v.env[2].velocity, 0.0f))
                lost.lost ("env velocity", "voice", "ENV 2 and 3 velocity sensitivity is not written");
            if (v.lfo[3] != LfoSettings())
                lost.lost ("lfo4", "voice", "SFZ v1 has three LFOs");
            if (v.polyphony != 64 || v.flexPolyphony != 16)
                lost.lost ("polyphony", "voice", "the instrument's voice cap is not written (players choose their own)");
            if (v.glideMode != GlideMode::time || v.mpe != MpeMode::off || v.articulationCc >= 0 || ! v.volumeCcs)
                lost.lost ("voice", "voice", "glide mode, MPE, the articulation CC and the volume CCs are not written");
            if (v.keySwitch && v.keySwitch->latched)
                lost.add (Severity::info, "keySwitch.latched", "voice", "the latched key switch is not written; sw_default is");

            const Globals defaults;
            const auto& g = inst.globals;
            if (! juce::exactlyEqual (g.volume, defaults.volume) || ! juce::exactlyEqual (g.pan, defaults.pan)
                || ! juce::exactlyEqual (g.tune, defaults.tune) || ! juce::exactlyEqual (g.glide, defaults.glide)
                || g.polyMode != defaults.polyMode)
                lost.lost ("globals", "globals", "the instrument's Volume, Pan, Tune, Glide and Poly Mode are host parameters SFZ does not hold");
            if (inst.quick.has_value())
                lost.add (Severity::info, "quick", "quick", "Quick's settings are not written");
        }

        //==============================================================================
        void controlOpcodes (Opcodes& o)
        {
            if (options.collectSamples)
                put (o, "default_path", line (sfzFile.getFileNameWithoutExtension() + " Samples/"));

            std::set<int> written;
            for (const auto& [macro, cc] : macroCc)
            {
                put (o, "label_cc" + std::to_string (cc), label (inst.macroNames[(size_t) macro - 1], "macro " + juce::String (macro)));
                put (o, "set_cc" + std::to_string (cc), num (inst.globals.macros[(size_t) macro - 1] / 100.0f * 127.0f));
                written.insert (cc);
            }
            for (const auto& [cc, value] : sfzInitialCcValues (inst))
            {
                if (written.count (cc))
                {
                    lost.lost ("set_ccN", "extensions.sfz", "a CC's initial value collides with a macro's CC");
                    continue;
                }
                put (o, "set_cc" + std::to_string (cc), num (value * 127.0f));
            }
        }

        void globalOpcodes (Opcodes& o)
        {
            for (int e = 0; e < 3; ++e)
            {
                if (! usedEnv[(size_t) e])
                    continue;
                const std::string p = egNames[e];
                for (int t = 0; t < 5; ++t)
                    put (o, p + "_" + timeNames[t], num (std::clamp (baseTime (inst, e, t), 0.0f, timeMax[t])));
                put (o, p + "_sustain", num (std::clamp (baseSustain (inst, e), 0.0f, 1.0f) * 100.0f));
                const auto& env = inst.voice.env[(size_t) e];
                const float curves3[] { env.attackCurve, env.decayCurve, env.releaseCurve };
                constexpr float defaults[] { 0.0f, 1.0f, 1.0f };
                constexpr const char* names[] { "attack", "decay", "release" };
                for (int c = 0; c < 3; ++c)
                    if (! juce::exactlyEqual (curves3[c], defaults[c]))
                    {
                        put (o, p + "_" + names[c] + "_shape", num (-curves3[c] * 10.0f));
                        lost.approximated ("envelope curve", "voice", "envelope curves are written as ARIA shapes, a different law");
                    }
            }

            for (int f = 0; f < numFilters; ++f)
            {
                const auto& fs = inst.voice.filters[(size_t) f];
                const auto type = filterType (fs);
                if (type.empty())
                    continue;
                const std::string p = f == 0 ? "" : "2";
                put (o, f == 0 ? "fil_type" : "fil2_type", type);
                put (o, "cutoff" + p, num (std::clamp (inst.globals.filterCutoff[(size_t) f], 20.0f, 20000.0f)));
                put (o, "resonance" + p, num (std::clamp (inst.globals.filterResonance[(size_t) f] / 100.0f, 0.0f, 1.0f) * sfzResonanceDbAtFull));
                if (! juce::exactlyEqual (fs.keyTrack, 0.0f))
                    put (o, f == 0 ? "fil_keytrack" : "fil2_keytrack", num (fs.keyTrack * 100.0f));
                if (fs.keyCenter != 60)
                    put (o, f == 0 ? "fil_keycenter" : "fil2_keycenter", num (fs.keyCenter));
            }

            const auto& vc = inst.voice.velocityCurve;
            if (! vc.points.empty())
            {
                auto points = vc.points;
                if (points.back().first < 127.0f)
                    points.emplace_back (127.0f, points.back().second);
                if (points.front().first > 1.0f)
                    points.insert (points.begin(), { 1.0f, points.front().second });
                for (const auto& [x, y] : points)
                {
                    const auto n = (int) std::round (x);
                    if (! juce::exactlyEqual ((float) n, x))
                        lost.approximated ("velocity curve", "voice", "velocity breakpoints are written at whole velocities");
                    put (o, "amp_velcurve_" + std::to_string (std::clamp (n, 0, 127)), num (y));
                }
            }
            else if (vc.preset == VelocityPreset::linear)
            {
                put (o, "amp_velcurve_1", num (1.0f / 127.0f));
                put (o, "amp_velcurve_127", "1");
            }

            if (inst.voice.bendUp != 2 || inst.voice.bendDown != 2)
            {
                put (o, "bend_up", num (inst.voice.bendUp * 100));
                put (o, "bend_down", num (-inst.voice.bendDown * 100));
            }

            if (const auto& ks = inst.voice.keySwitch)
            {
                put (o, "sw_lokey", num (ks->lo));
                put (o, "sw_hikey", num (ks->hi));
                put (o, "sw_default", num (ks->defaultKey));
            }

            static constexpr const char* lfoNames[] { "fillfo", "pitchlfo", "amplfo" };
            for (int l = 0; l < 3; ++l)
            {
                const auto& lfo = inst.voice.lfo[(size_t) l];
                const bool used = std::any_of (inst.matrix.begin(), inst.matrix.end(), [l] (const MatrixSlot& s)
                                               { return s.source.source == (ModSource) ((int) ModSource::lfo1 + l); });
                if (! used)
                    continue;
                const std::string p = lfoNames[l];
                put (o, p + "_freq", num (lfo.rateHz));
                if (! juce::exactlyEqual (lfo.delay, 0.0f))
                    put (o, p + "_delay", num (lfo.delay));
                if (! juce::exactlyEqual (lfo.fade, 0.0f))
                    put (o, p + "_fade", num (lfo.fade));
                if (lfo.shape != LfoShape::triangle || lfo.sync || ! lfo.poly || ! juce::exactlyEqual (lfo.phase, 0.0f) || lfo.randomPhase)
                    lost.approximated ("lfo shape", "voice", "SFZ v1 LFOs are free-running triangles per voice");
            }
        }

        //==============================================================================
        int curveIndex (const Breakpoints& points)
        {
            std::string key;
            for (const auto& [x, y] : points)
                key += num (x) + ":" + num (y) + ";";
            if (const auto it = curves.find (key); it != curves.end())
                return it->second;

            // A <curve> holds values at whole CC numbers 0…127.
            Breakpoints values;
            for (const auto& [x, y] : points)
            {
                const auto n = std::clamp ((int) std::round (x), 0, 127);
                if (! juce::exactlyEqual ((float) n, x))
                    lost.approximated ("curve", "matrix", "curve points are written at whole CC values");
                values.emplace_back ((float) n, y);
            }
            if (values.empty() || values.front().first > 0.0f)
                values.insert (values.begin(), { 0.0f, values.empty() ? 0.0f : values.front().second });
            if (values.back().first < 127.0f)
                values.emplace_back (127.0f, values.back().second);

            const auto index = 7 + (int) curves.size();
            curves.emplace (key, index);
            curveValues.push_back (values);
            return index;
        }

        int ccOf (const MatrixSlot::Source& s)
        {
            if (s.source == ModSource::cc)
                return s.number;
            const auto it = macroCc.find (s.number);
            if (it != macroCc.end())
                return it->second;
            jassertfalse;    // assignMacroCcs gives every macro a CC
            return 19 + std::clamp (s.number, 1, numMacros);
        }

        /** A CC per macro a slot reads: "CC N" names keep N when free, the rest take free CCs from 20 up. */
        void assignMacroCcs()
        {
            std::set<int> used { 1, 7, 10, 11, 64, 66, 67 };
            std::set<int> macros;
            for (const auto& s : inst.matrix)
            {
                for (auto [src, number] : { std::make_pair (s.source.source, s.source.number), std::make_pair (s.via.source, s.via.number) })
                {
                    if (src == ModSource::cc)
                        used.insert (number);
                    if (src == ModSource::macro)
                        macros.insert (std::clamp (number, 1, numMacros));
                }
            }
            for (const auto& g : inst.groups)
            {
                for (const auto& cc : g.rules.cc)
                    used.insert (cc.cc);
                if (g.crossfadeSource == CrossfadeSource::cc)
                    used.insert (g.crossfadeNumber);
            }
            for (const auto& [cc, value] : sfzInitialCcValues (inst))
                used.insert (cc);

            std::vector<int> unnamed;
            for (auto m : macros)
            {
                const auto& name = inst.macroNames[(size_t) m - 1];
                const auto n = name.startsWith ("CC ") ? name.substring (3).getIntValue() : -1;
                if (name.startsWith ("CC ") && name.substring (3).containsOnly ("0123456789") && n >= 0 && n < 128 && ! used.count (n))
                {
                    macroCc.emplace (m, n);
                    used.insert (n);
                }
                else
                    unnamed.push_back (m);
            }
            int next = 20;
            for (auto m : unnamed)
            {
                while (used.count (next) && next < 127)
                    ++next;
                macroCc.emplace (m, next);
                used.insert (next);
            }
        }

        void slotOpcodes (const MatrixSlot& s, Opcodes& o)
        {
            const auto where = juce::String ("matrix ") + juce::String (infoOf (s.source.source).id.data()) + " → " + juce::String (infoOf (s.target).id.data());
            auto lostSlot = [&] { lost.lost ("matrix slot", where, "a modulation SFZ cannot express"); };

            if (s.bypass || s.target == ModTarget::none || s.source.source == ModSource::none)
            {
                if (s.bypass && s.target != ModTarget::none)
                    lost.lost ("bypassed slot", where, "bypassed slots are not written");
                return;
            }
            if (juce::exactlyEqual (s.amount, 0.0f) && juce::exactlyEqual (s.amountAtViaMin, 0.0f))
                return;
            if (s.source.invert && ! (s.target == ModTarget::level))
                return lostSlot();

            const auto src = s.source.source;
            const bool midi = src == ModSource::cc || src == ModSource::macro;

            if (midi && s.via.source == ModSource::none)
            {
                const auto cc = std::to_string (ccOf (s.source));
                std::string name;
                std::string value;
                switch (s.target)
                {
                    case ModTarget::level:
                        if (! s.source.invert)
                            return lostSlot();
                        name = "amplitude_oncc";
                        value = num (-s.amount * 100.0f);
                        break;
                    case ModTarget::volume:           name = "volume_oncc"; value = num (s.amount); break;
                    case ModTarget::pan:              name = "pan_oncc"; value = num (s.amount * 100.0f); break;
                    case ModTarget::pitch:            name = "pitch_oncc"; value = num (s.amount * 100.0f); break;
                    case ModTarget::filter1Cutoff:    name = "cutoff_oncc"; value = num (s.amount * 100.0f); break;
                    case ModTarget::filter2Cutoff:    name = "cutoff2_oncc"; value = num (s.amount * 100.0f); break;
                    case ModTarget::filter1Resonance: name = "resonance_oncc"; value = num (s.amount * sfzResonanceDbAtFull); break;
                    case ModTarget::filter2Resonance: name = "resonance2_oncc"; value = num (s.amount * sfzResonanceDbAtFull); break;
                    case ModTarget::env1Sustain:      name = "ampeg_sustain_oncc"; value = num (s.amount * 100.0f); break;
                    case ModTarget::none:
                    case ModTarget::sampleSelect:
                    case ModTarget::sampleStart:
                    case ModTarget::loopPosition:
                    case ModTarget::loopLength:
                    case ModTarget::drive:
                    case ModTarget::blend:
                    case ModTarget::lfo1Rate:
                    case ModTarget::lfo2Rate:
                    case ModTarget::lfo3Rate:
                    case ModTarget::lfo4Rate:
                    case ModTarget::lfo1Depth:
                    case ModTarget::lfo2Depth:
                    case ModTarget::lfo3Depth:
                    case ModTarget::lfo4Depth:
                    case ModTarget::env1Delay:
                    case ModTarget::env1Attack:
                    case ModTarget::env1Hold:
                    case ModTarget::env1Decay:
                    case ModTarget::env1Release:
                    case ModTarget::env2Delay:
                    case ModTarget::env2Attack:
                    case ModTarget::env2Hold:
                    case ModTarget::env2Decay:
                    case ModTarget::env2Release:
                    case ModTarget::env3Delay:
                    case ModTarget::env3Attack:
                    case ModTarget::env3Hold:
                    case ModTarget::env3Decay:
                    case ModTarget::env3Release:
                    case ModTarget::env2Sustain:
                    case ModTarget::env3Sustain:
                    case ModTarget::glide:
                    case ModTarget::flexSpeed:
                    {
                        for (int t = 0; t < 5; ++t)
                            if (s.target == envTimeTarget (0, t))
                            {
                                const auto base = baseTime (inst, 0, t);
                                if (base <= 0.0f)
                                    return lostSlot();
                                name = std::string ("ampeg_") + timeNames[t] + "_oncc";
                                value = num (base * (std::exp2 (s.amount) - 1.0f));
                                lost.approximated ("envelope time by CC", where, "octaves become seconds at the instrument's base time");
                            }
                        for (int l = 0; l < 3; ++l)
                            if (s.target == lfoRateTarget (l))
                            {
                                static constexpr const char* lfoNames[] { "fillfo", "pitchlfo", "amplfo" };
                                const auto base = inst.voice.lfo[(size_t) l].rateHz;
                                name = std::string (lfoNames[l]) + "_freqcc";
                                value = num (base * (std::exp2 (s.amount) - 1.0f));
                                lost.approximated ("LFO rate by CC", where, "octaves become Hz at the LFO's rate");
                            }
                        if (s.target == ModTarget::sampleStart)
                        {
                            ccOf (s.source);
                            perRegionSlots[s.scopeGroupId].push_back ({ &s, true });
                            return;
                        }
                        if (name.empty())
                            return lostSlot();
                    }
                }
                put (o, name + cc, value);
                if (! s.source.points.empty())
                {
                    auto curveName = name;
                    curveName.replace (curveName.find ("_oncc"), 5, "_curvecc");
                    put (o, curveName + cc, num (curveIndex (s.source.points)));
                }
                return;
            }

            if (! s.source.points.empty() || s.source.curve != CurvePreset::linear)
                return lostSlot();

            // LFO depth, with a CC or macro as Via for the depth*ccN opcodes.
            if (src == ModSource::lfo1 || src == ModSource::lfo2 || src == ModSource::lfo3)
            {
                const auto l = (int) src - (int) ModSource::lfo1;
                static constexpr ModTarget targets[] { ModTarget::filter1Cutoff, ModTarget::pitch, ModTarget::volume };
                static constexpr const char* names[] { "fillfo", "pitchlfo", "amplfo" };
                if (s.target != targets[l])
                    return lostSlot();
                const auto scale = l == 2 ? 1.0f : 100.0f;
                if (s.via.source == ModSource::none)
                {
                    put (o, std::string (names[l]) + "_depth", num (s.amount * scale));
                    return;
                }
                if ((s.via.source != ModSource::cc && s.via.source != ModSource::macro) || s.via.invert)
                    return lostSlot();
                MatrixSlot::Source via;
                via.source = s.via.source;
                via.number = s.via.number;
                if (! juce::exactlyEqual (s.amountAtViaMin, 0.0f))
                    put (o, std::string (names[l]) + "_depth", num (s.amountAtViaMin * scale));
                put (o, std::string (names[l]) + "_depthcc" + std::to_string (ccOf (via)), num ((s.amount - s.amountAtViaMin) * scale));
                return;
            }

            if (src == ModSource::env2 || src == ModSource::env3)
            {
                const auto target = src == ModSource::env2 ? ModTarget::filter1Cutoff : ModTarget::pitch;
                const std::string p = src == ModSource::env2 ? "fileg" : "pitcheg";
                if (s.target != target || (s.via.source != ModSource::none && (s.via.source != ModSource::velocity || s.via.invert)))
                    return lostSlot();
                if (s.via.source == ModSource::none)
                {
                    put (o, p + "_depth", num (s.amount * 100.0f));
                    return;
                }
                put (o, p + "_depth", num (s.amountAtViaMin * 100.0f));
                put (o, p + "_vel2depth", num ((s.amount - s.amountAtViaMin) * 100.0f));
                return;
            }

            if (s.via.source != ModSource::none)
                return lostSlot();

            if (src == ModSource::velocity)
            {
                if (s.target == ModTarget::filter1Cutoff || s.target == ModTarget::filter2Cutoff)
                {
                    put (o, s.target == ModTarget::filter1Cutoff ? "fil_veltrack" : "fil2_veltrack", num (s.amount * 100.0f));
                    return;
                }
                if (s.target == envSustainTarget (0))
                {
                    put (o, "ampeg_vel2sustain", num (s.amount * 100.0f));
                    return;
                }
                for (int t = 0; t < 5; ++t)
                    if (s.target == envTimeTarget (0, t))
                    {
                        const auto base = baseTime (inst, 0, t);
                        if (base <= 0.0f)
                            return lostSlot();
                        put (o, std::string ("ampeg_vel2") + timeNames[t], num (base * (std::exp2 (s.amount) - 1.0f)));
                        lost.approximated ("envelope time by velocity", where, "octaves become seconds at the instrument's base time");
                        return;
                    }
                return lostSlot();
            }

            if (src == ModSource::constant && s.target == ModTarget::pitch)
            {
                const auto semis = std::round (s.amount);
                put (o, "transpose", num ((int) semis));
                if (! juce::exactlyEqual (semis, s.amount))
                    put (o, "group_tune", num ((s.amount - semis) * 100.0f));
                return;
            }

            if (src == ModSource::random && s.target == ModTarget::sampleStart)
            {
                perRegionSlots[s.scopeGroupId].push_back ({ &s, false });
                return;
            }

            lostSlot();
        }

        //==============================================================================
        void groupOpcodes (const Group& g, Opcodes& o)
        {
            const auto where = "group \"" + g.name + "\"";
            put (o, "group_label", label (g.name, "group \"" + g.name + "\""));

            const auto& r = g.rules;
            if (const auto& ks = r.keySwitch)
            {
                if (ks->mode == KeySwitchMode::last)
                {
                    if (ks->lo == ks->hi)
                        put (o, "sw_last", num (ks->lo));
                    else
                    {
                        put (o, "sw_lolast", num (ks->lo));
                        put (o, "sw_hilast", num (ks->hi));
                    }
                }
                else
                {
                    if (ks->lo != ks->hi)
                        lost.approximated ("key switch range", where, "down, up and previous switches are single keys in SFZ; the lowest is written");
                    put (o, ks->mode == KeySwitchMode::down ? "sw_down" : ks->mode == KeySwitchMode::up ? "sw_up" : "sw_previous", num (ks->lo));
                }
            }
            for (const auto& cc : r.cc)
            {
                put (o, "locc" + std::to_string (cc.cc), num (cc.lo));
                put (o, "hicc" + std::to_string (cc.cc), num (cc.hi));
            }
            if (r.articulation)
                lost.lost ("articulation", where, "SFZ has no articulation rule");
            if (r.channel)
            {
                put (o, "lochan", num (r.channel->lo));
                put (o, "hichan", num (r.channel->hi));
            }
            if (r.bend)
            {
                put (o, "lobend", num ((int) std::round (r.bend->lo * 8192.0f)));
                put (o, "hibend", num ((int) std::round (r.bend->hi * 8192.0f)));
            }
            if (r.tempo)
            {
                put (o, "lobpm", num (r.tempo->lo));
                put (o, "hibpm", num (r.tempo->hi));
            }
            if (r.roundRobin)
            {
                if (r.roundRobin->mode == RoundRobinMode::random)
                    lost.lost ("random round robin", where, "a random group chain has no SFZ form");
                else
                    lost.approximated ("round-robin chain", where, "a chain across groups becomes a per-region sequence (seq_*)");
            }
            switch (r.trigger)
            {
                case Trigger::release: put (o, "trigger", r.releaseIgnoresSustain ? "release_key" : "release"); break;
                case Trigger::first:   put (o, "trigger", "first"); break;
                case Trigger::legato:  put (o, "trigger", "legato"); break;
                case Trigger::attack:  break;
            }
            if (! juce::exactlyEqual (r.releaseDecay, 0.0f))
                put (o, "rt_decay", num (r.releaseDecay));
            if (r.releaseVelocity != ReleaseVelocity::noteOn)
                lost.lost ("release velocity", where, "release regions play at the note-on velocity in SFZ");

            const auto& c = g.choke;
            if (c.chokeClass != 0)
                put (o, "group", num (c.chokeClass));
            if (c.chokedBy != 0)
            {
                int first = 0;
                while (((c.chokedBy >> first) & 1u) == 0)
                    ++first;
                put (o, "off_by", num (first + 1));
                if ((c.chokedBy & ~(1u << first)) != 0)
                    lost.lost ("choke", where, "SFZ's off_by names one group; the other classes that choke this group are not written");
            }
            if (c.chokeClass != 0 || c.chokedBy != 0)
            {
                if (c.fadeIsRelease)
                    put (o, "off_mode", "normal");
                else if (std::abs (c.fade - 0.006f) > 1.0e-7f)
                {
                    put (o, "off_mode", "time");
                    put (o, "off_time", num (c.fade));
                }
                else
                    put (o, "off_mode", "fast");
            }

            if (g.voiceLimit > 0)
                put (o, "polyphony", num (g.voiceLimit));
            if (g.notePolyphony > 0)
                put (o, "note_polyphony", num (g.notePolyphony));
            if (! g.noteSelfMask)
                put (o, "note_selfmask", "off");

            if (g.crossfadeCurve == CrossfadeCurve::linearGain)
                for (auto* n : { "xf_keycurve", "xf_velcurve", "xf_cccurve" })
                    put (o, n, "gain");
            if (g.crossfadeCurve == CrossfadeCurve::linearDb)
                lost.approximated ("crossfade curve", where, "the linear-dB crossfade is written as power");
            if (g.crossfadeSource == CrossfadeSource::macro)
                lost.lost ("crossfade source", where, "a crossfade by macro is written as a velocity crossfade");

            if (g.mute || g.solo)
                lost.lost ("mute, solo", where, "mute and solo are not written");
            if (g.tint != 0)
                lost.add (Severity::info, "tint", where, "group colours are not written");
        }

        //==============================================================================
        juce::File fileOf (const SampleRef& s) const
        {
            if (options.sampleFile)
                return options.sampleFile (s);
            if (s.absolutePath.isNotEmpty() && juce::File::isAbsolutePath (s.absolutePath))
                return juce::File (s.absolutePath);
            return sfzFile.getParentDirectory().getChildFile (s.path);
        }

        juce::String samplesFolderName() const { return sfzFile.getFileNameWithoutExtension() + " Samples"; }

        juce::String samplePath (const SampleRef& s, const juce::String& where)
        {
            const auto file = fileOf (s);
            const auto inContainer = s.container.type != SampleContainer::Type::none;
            if (! options.collectSamples && ! inContainer)
            {
                auto rel = file.getRelativePathFrom (sfzFile.getParentDirectory()).replaceCharacter ('\\', '/');
                return rel;
            }

            const auto prefix = options.collectSamples ? juce::String() : samplesFolderName() + "/";
            if (const auto it = collectedNames.find (s.id); it != collectedNames.end())
                return prefix + it->second;

            // A container's sample becomes a WAV of its own: the archive or bank itself is no SFZ sample.
            const auto wanted = s.container.type == SampleContainer::Type::zip ? s.container.entry.fromLastOccurrenceOf ("/", false, false)
                              : s.container.type == SampleContainer::Type::sf2 ? (s.container.sampleName.isNotEmpty() ? s.container.sampleName : s.name)
                                                                               : file.getFileName();
            const auto stem = inContainer ? zip::safeComponent (wanted.upToLastOccurrenceOf (".", false, false).isNotEmpty()
                                                                    && s.container.type == SampleContainer::Type::zip
                                                                    ? wanted.upToLastOccurrenceOf (".", false, false) : wanted, "sample")
                                          : file.getFileNameWithoutExtension();
            const auto extension = inContainer ? juce::String (".wav") : file.getFileExtension();

            auto name = stem + extension;
            std::set<juce::String> usedNames;
            for (const auto& [id, n] : collectedNames)
                usedNames.insert (n.toLowerCase());
            for (int k = 2; usedNames.count (name.toLowerCase()) > 0; ++k)
                name = stem + " " + juce::String (k) + extension;
            collectedNames.emplace (s.id, name);

            const auto target = sfzFile.getParentDirectory().getChildFile (samplesFolderName()).getChildFile (name);
            if (inContainer)
            {
                decodes.emplace_back (s, target);
                lost.add (Severity::info, "containerSample", where,
                          "the sample inside " + file.getFileName() + " is written as a WAV in \"" + samplesFolderName() + "/\"");
            }
            else
                copies.emplace_back (file, target);
            return prefix + name;
        }

        bool regionOpcodes (const Group& g, const Zone& z, Opcodes& o)
        {
            const auto where = "zone \"" + z.name + "\" in \"" + g.name + "\"";
            const SampleRef* sample = inst.findSample (z.sampleId);
            if (z.flex && z.flex->enabled)
            {
                if (const auto* rendered = inst.findSample (z.flex->renderedSampleId))
                {
                    sample = rendered;
                    lost.approximated ("flex", where, "the rendered Flex file is written in place of the original");
                }
                else
                    lost.lost ("flex", where, "Flex has no SFZ form; the original file is written");
            }

            if (sample == nullptr)
            {
                if (g.choke.chokeClass == 0 && g.choke.chokedBy == 0)
                {
                    lost.lost ("zone without a sample", where, "a zone with no sample and no choke does nothing in SFZ");
                    return false;
                }
                put (o, "sample", "*silence");
            }
            else
            {
                const auto path = samplePath (*sample, where);
                if (path.contains ("=") || path.contains ("<") || path.contains ("//") || path.containsChar ('\n'))
                    lost.approximated ("sample path", where, "a path with '=', '<' or '//' may not read back");
                put (o, "sample", path.toStdString());
            }

            put (o, "lokey", num (z.keyLo));
            put (o, "hikey", num (z.keyHi));
            put (o, "pitch_keycenter", num (z.rootKey));

            const bool ccFade = g.crossfadeSource == CrossfadeSource::cc;
            if (ccFade)
            {
                const auto cc = std::to_string (g.crossfadeNumber);
                if (z.velLo > 1 || z.velFadeIn > 0)
                {
                    put (o, "xfin_locc" + cc, num (z.velLo - 1));
                    put (o, "xfin_hicc" + cc, num (z.velLo + z.velFadeIn));
                }
                if (z.velHi < 127 || z.velFadeOut > 0)
                {
                    put (o, "xfout_locc" + cc, num (z.velHi - z.velFadeOut));
                    put (o, "xfout_hicc" + cc, num (z.velHi + 1));
                }
            }
            else
            {
                if (z.velLo != 1)
                    put (o, "lovel", num (z.velLo));
                if (z.velHi != 127)
                    put (o, "hivel", num (z.velHi));
                if (z.velFadeIn > 0)
                {
                    put (o, "xfin_lovel", num (z.velLo - 1));
                    put (o, "xfin_hivel", num (z.velLo + z.velFadeIn));
                }
                if (z.velFadeOut > 0)
                {
                    put (o, "xfout_lovel", num (z.velHi - z.velFadeOut));
                    put (o, "xfout_hivel", num (z.velHi + 1));
                }
            }
            if (z.keyFadeIn > 0)
            {
                put (o, "xfin_lokey", num (z.keyLo - 1));
                put (o, "xfin_hikey", num (z.keyLo + z.keyFadeIn));
            }
            if (z.keyFadeOut > 0)
            {
                put (o, "xfout_lokey", num (z.keyHi - z.keyFadeOut));
                put (o, "xfout_hikey", num (z.keyHi + 1));
            }

            if (! juce::exactlyEqual (z.fineTune, 0.0f))
                put (o, "tune", num (z.fineTune));
            if (! juce::exactlyEqual (z.pitchTracking, 1.0f))
                put (o, "pitch_keytrack", num (z.pitchTracking * 100.0f));

            const auto level = std::max (silenceDb, z.levelDb) + g.levelDb;
            if (! juce::exactlyEqual (level, 0.0f))
                put (o, "volume", num (z.levelDb <= silenceDb || g.levelDb <= silenceDb ? -144.0f : level));
            const auto pan = std::clamp (z.pan + g.pan, -1.0f, 1.0f);
            if (! juce::exactlyEqual (pan, 0.0f))
                put (o, "pan", num (pan * 100.0f));
            if (! juce::exactlyEqual (z.keyScaleDbPerOct, 0.0f))
            {
                put (o, "amp_keytrack", num (z.keyScaleDbPerOct / 12.0f));
                put (o, "amp_keycenter", num (z.rootKey));
            }

            const auto output = z.output >= 0 ? z.output : g.output;
            if (output != 0)
                put (o, "output", num (output));

            if (z.start > 0)
                put (o, "offset", num (z.start));
            if (z.end != endOfSample)
                put (o, "end", num (z.end - 1));
            if (z.reverse)
                put (o, "direction", "reverse");

            const auto rate = sample != nullptr && sample->info && sample->info->rate > 0.0 ? sample->info->rate : sfzAssumedRate;
            const auto& l = z.loop;
            if (z.oneShot)
                put (o, "loop_mode", "one_shot");
            else if (l.mode == LoopMode::off)
                put (o, "loop_mode", "no_loop");
            else
            {
                put (o, "loop_mode", l.playToEndOnRelease ? "loop_sustain" : "loop_continuous");
                if (l.mode == LoopMode::reverse)
                    put (o, "loop_type", "backward");
                else if (l.mode == LoopMode::alternate)
                    put (o, "loop_type", "alternate");
            }
            if (l.mode != LoopMode::off || l.start != 0 || l.end != endOfSample)
            {
                put (o, "loop_start", num (l.start));
                if (l.end != endOfSample)
                    put (o, "loop_end", num (l.end - 1));
            }
            if (l.crossfade > 0)
            {
                put (o, "loop_crossfade", json::formatDouble ((double) l.crossfade / rate));
                if (sample == nullptr || ! sample->info || sample->info->rate <= 0.0)
                    lost.approximated ("loop crossfade", where, "the sample's rate is unknown; written at 48 kHz");
            }
            if (l.crossfade > 0 && l.crossfadeShape != LoopCrossfadeShape::equalGain)
                lost.lost ("loop crossfade shape", where, "SFZ has one crossfade shape");
            if (z.fadeIn > 0 || z.fadeOut > 0)
                lost.lost ("zone fades", where, "zone fade-in and fade-out have no SFZ form");
            if (z.anchor != z.start && z.anchor != 0)
                lost.add (Severity::info, "anchor", where, "the Follow-tempo anchor is not written");

            if (z.rrLength > 0)
            {
                put (o, "seq_length", num (z.rrLength));
                put (o, "seq_position", num (z.rrPosition));
            }
            else if (g.rules.roundRobin && g.rules.roundRobin->mode == RoundRobinMode::cycle && g.rules.roundRobin->length > 1)
            {
                put (o, "seq_length", num (g.rules.roundRobin->length));
                put (o, "seq_position", num (g.rules.roundRobin->position));
            }
            if (! juce::exactlyEqual (z.randomLo, 0.0f) || ! juce::exactlyEqual (z.randomHi, 1.0f))
            {
                put (o, "lorand", num (z.randomLo));
                put (o, "hirand", num (z.randomHi));
            }

            // Envelope and filter offsets, folded into the region's own values.
            static constexpr int stageOf[] { 0, 1, 2, 3, 4 };
            for (int e = 0; e < 3; ++e)
            {
                const bool offset = ! juce::exactlyEqual (g.offsets.envSustain[(size_t) e] + z.offsets.envSustain[(size_t) e], 0.0f)
                                 || std::any_of (stageOf, stageOf + 5, [&] (int t)
                                                 { return ! juce::exactlyEqual (g.offsets.envTime[(size_t) e][(size_t) t] + z.offsets.envTime[(size_t) e][(size_t) t], 0.0f); });
                if (! offset)
                    continue;
                if (! usedEnv[(size_t) e])
                    continue;
                for (int t = 0; t < 5; ++t)
                {
                    const auto base = std::clamp (baseTime (inst, e, t), 0.0f, timeMax[t]);
                    const auto value = std::clamp (baseTime (inst, e, t) + g.offsets.envTime[(size_t) e][(size_t) t] + z.offsets.envTime[(size_t) e][(size_t) t], 0.0f, timeMax[t]);
                    if (! juce::exactlyEqual (value, base))
                        put (o, std::string (egNames[e]) + "_" + timeNames[t], num (value));
                }
                const auto base = std::clamp (baseSustain (inst, e), 0.0f, 1.0f);
                const auto value = std::clamp (baseSustain (inst, e) + g.offsets.envSustain[(size_t) e] + z.offsets.envSustain[(size_t) e], 0.0f, 1.0f);
                if (! juce::exactlyEqual (value, base))
                    put (o, std::string (egNames[e]) + "_sustain", num (value * 100.0f));
            }
            for (int f = 0; f < numFilters; ++f)
            {
                if (inst.voice.filters[(size_t) f].mode == FilterMode::off)
                    continue;
                const auto cut = g.offsets.cutoff[(size_t) f] + z.offsets.cutoff[(size_t) f];
                const auto res = g.offsets.resonance[(size_t) f] + z.offsets.resonance[(size_t) f];
                const std::string p = f == 0 ? "" : "2";
                const auto baseHz = std::clamp (inst.globals.filterCutoff[(size_t) f], 20.0f, 20000.0f);
                if (! juce::exactlyEqual (cut, 0.0f))
                    put (o, "cutoff" + p, num (std::clamp (baseHz * std::exp2 (cut / 12.0f), 20.0f, 20000.0f)));
                if (! juce::exactlyEqual (res, 0.0f))
                    put (o, "resonance" + p, num (std::clamp (inst.globals.filterResonance[(size_t) f] / 100.0f + res, 0.0f, 1.0f) * sfzResonanceDbAtFull));
            }
            if (! juce::exactlyEqual (g.offsets.drive + z.offsets.drive, 0.0f))
                lost.lost ("drive offset", where, "SFZ has no drive stage");

            // Start-offset modulation needs the zone's reach.
            for (const auto& key : { g.id, juce::String() })
            {
                const auto it = perRegionSlots.find (key);
                if (it == perRegionSlots.end())
                    continue;
                for (const auto& [slot, byCc] : it->second)
                {
                    const auto endFrame = z.end != endOfSample ? z.end : (sample != nullptr && sample->info ? sample->info->frames : -1);
                    if (endFrame <= z.start)
                    {
                        lost.lost ("sample start modulation", where, "the sample's length is unknown; a start modulation cannot be written in frames");
                        continue;
                    }
                    const auto reach = std::min<double> ((double) (endFrame - z.start), 20.0 * rate);
                    const auto frames = num ((std::int64_t) std::llround (slot->amount * reach));
                    if (byCc)
                        put (o, "offset_oncc" + std::to_string (ccOf (slot->source)), frames);
                    else
                        put (o, "offset_random", frames);
                }
            }

            return true;
        }
    };
} // namespace

namespace
{
    /** Decodes a zip entry or a bank's sample to a WAV (through a temporary file), at its own bit depth where WAV holds it. */
    juce::Result decodeToWav (const SampleRef& s, const juce::File& source, const juce::File& target)
    {
        const auto fail = [&] { return juce::Result::fail ("Cannot decode " + s.name.quoted() + " from " + source.getFullPathName()); };

        std::unique_ptr<juce::AudioFormatReader> juceReader;
        std::unique_ptr<stream::FrameReader> bankReader;
        double rate = 0.0;
        std::int64_t frames = 0;
        int channels = 0, bits = 24;

        if (s.container.type == SampleContainer::Type::sf2)
        {
            bankReader = openSoundFontSample (source, s.container.index, s.container.pair);
            if (bankReader == nullptr)
                return fail();
            rate = bankReader->sampleRate;
            frames = bankReader->lengthInFrames;
            channels = std::min (2, bankReader->numChannels);
            bits = bankReader->bitsPerSample == 16 ? 16 : 24;
        }
        else
        {
            auto stream = zip::openArchiveEntry (source, s.container.entry);
            if (stream == nullptr)
                return fail();

            // A WAV entry is copied byte for byte: decoding and encoding again is not exact at 24 bits.
            char head[12] {};
            if (stream->read (head, 12) == 12 && std::memcmp (head, "RIFF", 4) == 0 && std::memcmp (head + 8, "WAVE", 4) == 0)
            {
                if (! target.getParentDirectory().createDirectory() || ! stream->setPosition (0))
                    return fail();
                juce::TemporaryFile temp (target);
                {
                    juce::FileOutputStream out (temp.getFile());
                    if (! out.openedOk() || out.writeFromInputStream (*stream, -1) != stream->getTotalLength())
                        return fail();
                    out.flush();
                    if (out.getStatus().failed())
                        return out.getStatus();
                }
                return temp.overwriteTargetFileWithTemporary() ? juce::Result::ok() : juce::Result::fail ("Cannot replace " + target.getFullPathName());
            }
            if (! stream->setPosition (0))
                return fail();

            juce::AudioFormatManager formats;
            formats.registerBasicFormats();
            juceReader.reset (formats.createReaderFor (std::move (stream)));
            if (juceReader == nullptr)
                return fail();
            stream::boundLength (*juceReader);
            rate = juceReader->sampleRate;
            frames = juceReader->lengthInSamples;
            channels = (int) std::min (2u, juceReader->numChannels);
            bits = juceReader->usesFloatingPointData ? 32 : (juceReader->bitsPerSample <= 16 ? 16 : 24);
        }

        if (channels <= 0 || rate <= 0.0 || ! target.getParentDirectory().createDirectory())
            return fail();

        juce::TemporaryFile temp (target);
        {
            auto file = std::make_unique<juce::FileOutputStream> (temp.getFile());
            if (! file->openedOk())
                return juce::Result::fail ("Cannot write " + target.getFullPathName());
            std::unique_ptr<juce::OutputStream> out (file.release());
            const auto options = juce::AudioFormatWriterOptions {}
                                     .withSampleRate (rate)
                                     .withNumChannels (channels)
                                     .withBitsPerSample (bits);
            juce::WavAudioFormat wav;
            const auto writer = wav.createWriterFor (out, options);
            if (writer == nullptr)
                return fail();

            constexpr int block = 65536;
            juce::AudioBuffer<float> buffer (channels, block);
            for (std::int64_t at = 0; at < frames; at += block)
            {
                const auto n = (int) std::min<std::int64_t> (block, frames - at);
                const auto ok = bankReader != nullptr ? bankReader->read (buffer.getArrayOfWritePointers(), channels, at, n) == n
                                                      : juceReader->read (buffer.getArrayOfWritePointers(), channels, at, n);
                if (! ok || ! writer->writeFromFloatArrays (buffer.getArrayOfReadPointers(), channels, n))
                    return fail();
            }
        }

        return temp.overwriteTargetFileWithTemporary() ? juce::Result::ok() : juce::Result::fail ("Cannot replace " + target.getFullPathName());
    }
} // namespace

SfzExport exportSfz (const Instrument& instrument, const juce::File& sfzFile, const SfzExportOptions& options)
{
    Writer writer (instrument, sfzFile, options);
    return writer.run();
}

juce::Result writeSfz (const Instrument& instrument, const juce::File& sfzFile, const SfzExportOptions& options, std::vector<ReportItem>* report)
{
    auto result = exportSfz (instrument, sfzFile, options);
    if (report != nullptr)
        *report = result.report;

    for (const auto& [from, to] : result.copies)
    {
        if (! from.existsAsFile())
            return juce::Result::fail ("Missing sample: " + from.getFullPathName());
        if (! to.getParentDirectory().createDirectory() || ! from.copyFileTo (to))
            return juce::Result::fail ("Cannot copy " + from.getFullPathName() + " to " + to.getFullPathName());
    }

    for (const auto& [sample, to] : result.decodes)
    {
        const auto source = options.sampleFile ? options.sampleFile (sample)
                          : juce::File::isAbsolutePath (sample.absolutePath) ? juce::File (sample.absolutePath)
                                                                            : sfzFile.getParentDirectory().getChildFile (sample.path);
        if (const auto r = decodeToWav (sample, source, to); r.failed())
            return r;
    }

    juce::TemporaryFile temp (sfzFile);
    {
        juce::FileOutputStream out (temp.getFile());
        if (! out.openedOk() || ! out.write (result.text.data(), result.text.size()))
            return juce::Result::fail ("Cannot write " + sfzFile.getFullPathName());
        out.flush();
        if (out.getStatus().failed())
            return out.getStatus();
    }
    if (! temp.overwriteTargetFileWithTemporary())
        return juce::Result::fail ("Cannot replace " + sfzFile.getFullPathName());
    return juce::Result::ok();
}

} // namespace agate::formats
