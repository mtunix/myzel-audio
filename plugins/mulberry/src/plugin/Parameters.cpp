#include "plugin/Parameters.h"

#include "common/plugin/TypedNumber.h"
#include "dsp/NoteValues.h"
#include "ui/MachineFace.h"

namespace mulberry
{

namespace params
{

namespace
{
    using namespace juce;
    using FloatAttrs = AudioParameterFloatAttributes;
    using myzel::plugin::choiceParameter, myzel::plugin::floatParameter, myzel::plugin::switchParameter;
    using myzel::plugin::numberAnywhereIn, myzel::plugin::numberIn, myzel::plugin::plainNumber;

    ParameterID pid (const String& id) { return { id, versionHint }; }

    /** The value with `decimals` places, or as many more as it takes that the number typed back is not
        the word beside it: just above Off, Low Cut reads "20.3 Hz", as "20 Hz" is Off. */
    template <typename IsWord>
    String numberBeside (float value, int decimals, IsWord&& isWord)
    {
        auto text = decimals > 0 ? String (value, decimals) : String (roundToInt (value));
        while (decimals < 6 && isWord (text.getFloatValue()))
            text = String (value, ++decimals);
        return text;
    }

    // The read-outs pick their unit and precision from the number as printed, so what they show reads
    // back as itself (9.996 kHz is "10.0 kHz", not "10.00 kHz").
    String formatHz (float hz, bool (*isOff) (float))
    {
        if (roundToInt (hz) < 1000)
            return numberBeside (hz, 0, isOff) + " Hz";
        const auto khz = hz / 1000.0f;
        const auto decimals = String (khz, 2).getFloatValue() < 10.0f ? 2 : 1;
        return numberBeside (khz, decimals, [isOff] (float k) { return isOff (k * 1000.0f); }) + " kHz";
    }

    /** What rounds to zero has no sign. */
    String formatDb (float db)
    {
        const auto text = String (std::abs (db), 1);
        return (text == "0.0" ? "" : db > 0.0f ? "+" : "-") + text + " dB";
    }

    std::optional<float> parseHz (const String& text, float offValue)
    {
        if (text == "off")
            return offValue;
        const auto value = numberIn (text);
        return value && text.containsChar ('k') ? *value * 1000.0f : value;
    }

    std::optional<float> parseMs (const String& text)
    {
        const auto value = numberAnywhereIn (text);
        return value && text.endsWith ("s") && ! text.endsWith ("ms") ? *value * 1000.0f : value;
    }

    NormalisableRange<float> frequencyRange (float min, float max, float centre)
    {
        NormalisableRange<float> range { min, max };
        range.setSkewForCentre (centre);
        return range;
    }

    /** Exponential range: equal knob travel = equal ratio. */
    NormalisableRange<float> logRange (float min, float max)
    {
        return { min, max,
                 [] (float lo, float hi, float x) { return lo * std::pow (hi / lo, x); },
                 [] (float lo, float hi, float v) { return std::log (v / lo) / std::log (hi / lo); },
                 [] (float lo, float hi, float v) { return jlimit (lo, hi, v); } };
    }

    FloatAttrs percentAttrs()
    {
        return FloatAttrs().withLabel ("%")
            .withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " %"; });
    }

    FloatAttrs msAttrs()
    {
        return FloatAttrs().withLabel ("ms")
            .withStringFromValueFunction ([] (float v, int) { return formatMs (v); });
    }

    String formatMultiplier (float x) { return String (x, 2) + "x"; }

    /** maps::wobbleScale the other way: the multiple shown -> the knob's percent. */
    float wobbleAtScale (float x) { return x <= 1.0f ? 50.0f * x : 50.0f + 100.0f * (x - 1.0f) / 6.0f; }
}

juce::String stepId (int index)
{
    return "step" + juce::String (index + 1);
}

juce::String formatMs (double ms)
{
    // By the number as printed: 9.96 ms is "10 ms", 999.7 ms "1.00 s".
    if (const auto tenths = juce::String (ms, 1); tenths.getDoubleValue() < 10.0)
        return tenths + " ms";
    if (juce::roundToInt (ms) < 1000)
        return juce::String (juce::roundToInt (ms)) + " ms";
    return juce::String (ms / 1000.0, 2) + " s";
}

juce::StringArray machineNames()
{
    juce::StringArray names;
    for (const auto& m : machineInfos)
        names.add (m.name);
    return names;
}

juce::StringArray modeNames() { return { "Single", "Dual", "Ping-Pong", "Pattern" }; }

juce::StringArray noteNames()
{
    juce::StringArray names;
    for (const auto* n : notes::names)
        names.add (n);
    return names;
}

juce::StringArray panRuleNames() { return { "Centre", "Alternate", "Sweep", "Scatter" }; }

juce::StringArray driveCircuitNames()
{
    juce::StringArray names { "By machine" };
    for (int c = 0; c < dsp::drive::numCircuits; ++c)
        names.add (dsp::drive::circuitLabel (static_cast<dsp::drive::Circuit> (c)));
    return names;
}

int driveCircuitFromText (const juce::String& text)
{
    const auto squeezed = [] (const juce::String& t) { return t.removeCharacters (" \t").toLowerCase(); };
    const auto typed = squeezed (text);

    if (typed == "machine")
        return 0;

    const auto names = driveCircuitNames();
    for (int i = 0; i < names.size(); ++i)
        if (squeezed (names[i]) == typed)
            return i;

    return -1;
}

juce::String characterText (Machine m, bool isParamB, float percent)
{
    return ui::machineFace (m).knob (isParamB).readOut (juce::jlimit (0.0f, 1.0f, percent / 100.0f), percent);
}

float characterPercentFromText (Machine m, bool isParamB, const juce::String& typed)
{
    using namespace juce;
    const auto text = plainNumber (typed).trim();
    if (text.isEmpty())
        return -1.0f;

    // Scans the displayed values; returns the middle of the first run of positions that match.
    auto findRun = [m, isParamB] (auto&& matches) -> float
    {
        constexpr int n = 1000;
        int first = -1, last = -1;
        for (int i = 0; i <= n; ++i)
        {
            if (matches (characterText (m, isParamB, 100.0f * (float) i / (float) n)))
            {
                if (first < 0)
                    first = i;
                last = i;
            }
            else if (first >= 0)
            {
                break;
            }
        }
        return first < 0 ? -1.0f : 100.0f * 0.5f * (float) (first + last) / (float) n;
    };

    // Clean's Off is exactly 0 (no reversed read at all), Reverse exactly 100.
    if (ui::machineFace (m).knob (isParamB).exactEnds)
    {
        if (text.equalsIgnoreCase (characterText (m, isParamB, 0.0f)))
            return 0.0f;
        if (text.equalsIgnoreCase (characterText (m, isParamB, 100.0f)))
            return 100.0f;
    }

    if (const auto exact = findRun ([&text] (const String& shown) { return shown.equalsIgnoreCase (text); }); exact >= 0.0f)
        return exact;

    const auto lower = text.toLowerCase();
    if (! lower.containsAnyOf ("0123456789"))
        return -1.0f;

    const auto number = lower.retainCharacters ("0123456789.+-").getFloatValue();

    if (! lower.endsWith ("%"))
    {
        // "12" -> "12 bits", "15" -> "15 ips", "8" -> "8.0 kHz", "1+2" -> heads.
        const auto counted = findRun ([number, &lower] (const String& shown)
        {
            const auto start = shown.trimStart();
            if (start.isEmpty() || shown.endsWith ("%") || ! (CharacterFunctions::isDigit (start[0]) || start[0] == '+' || start[0] == '-'))
                return false;
            if (shown.containsChar ('+') && ! shown.startsWithChar ('+'))
                return shown.equalsIgnoreCase (lower);
            const auto value = start.getFloatValue();
            const auto typedKhz = lower.contains ("k") || number < 100.0f;
            const auto scaled = shown.contains ("kHz") && ! typedKhz ? value * 1000.0f : value;
            return std::abs (scaled - number) < 0.05f * std::max (1.0f, std::abs (number) * 0.02f);
        });
        if (counted >= 0.0f)
            return counted;
    }

    return jlimit (0.0f, 100.0f, number);
}

const juce::StringArray& soundParameterIds()
{
    static const juce::StringArray ids = []
    {
        juce::StringArray s {
            machine, mode, time, sync, note, feedback, drive, wobble, diffuse, lowCut, highCut,
            paramA, paramB, timeRight, noteRight, width, steps, mix, output, duck, wetOnly,
            groove, feel, crossFeed, panRule, wobbleRate, wobbleShape, noise, driveCircuit, trails,
            duckAmount, duckThreshold, duckRelease
        };
        for (int i = 0; i < maxSteps; ++i)
            s.add (stepId (i));
        return s;
    }();
    return ids;
}

juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using namespace juce;

    AudioProcessorValueTreeState::ParameterLayout layout;

    auto percent = [&] (const String& id, const String& name, float def)
    {
        layout.add (floatParameter (
            pid (id), name, NormalisableRange<float> { 0.0f, 100.0f, 0.01f }, def, percentAttrs(), numberIn));
    };

    // Front panel ------------------------------------------------------------
    layout.add (choiceParameter (
        pid (machine), "Machine", machineNames(), static_cast<int> (Machine::reel)));
    layout.add (choiceParameter (
        pid (mode), "Mode", modeNames(), static_cast<int> (Mode::single)));

    layout.add (floatParameter (
        pid (time), "Time", logRange (maps::minTimeMs, maps::maxTimeMs), 375.0f, msAttrs(), parseMs));
    layout.add (switchParameter (pid (sync), "Sync", true));
    layout.add (choiceParameter (pid (note), "Note", noteNames(), notes::index1_8D));
    layout.add (switchParameter (pid (hold), "Hold", false));

    layout.add (floatParameter (
        pid (feedback), "Feedback", NormalisableRange<float> { 0.0f, 120.0f, 0.01f }, 35.0f, percentAttrs(), numberIn));

    layout.add (floatParameter (
        pid (drive), "Drive", NormalisableRange<float> { 0.0f, driveMax, 0.01f }, 0.0f,
        FloatAttrs()
            .withStringFromValueFunction ([] (float v, int) { return String (v, 1); }),
        numberIn));

    layout.add (floatParameter (
        pid (wobble), "Wobble", NormalisableRange<float> { 0.0f, 100.0f, 0.01f }, 50.0f,
        FloatAttrs().withLabel ("%")
            .withStringFromValueFunction ([] (float v, int)
            {
                if (v < 0.05f) return String ("Off");
                if (std::abs (v - 50.0f) < 0.5f) return String ("Nominal");
                // Off ends at 0.05 %; the next step is 0.06 %.
                return numberBeside (maps::wobbleScale (v / 100.0f), 2, [] (float x) { return wobbleAtScale (x) < 0.055f; }) + "x";
            }),
        [] (const String& s) -> std::optional<float>
        {
            if (s == "off") return 0.0f;
            if (s == "nominal") return 50.0f;
            const auto v = numberIn (s);
            return v && s.endsWithChar ('x') ? wobbleAtScale (*v) : v;
        }));

    percent (diffuse, "Diffuse", 0.0f);

    layout.add (floatParameter (
        pid (lowCut), "Low Cut", frequencyRange (lowCutOffHz, lowCutMaxHz, 150.0f), lowCutOffHz,
        FloatAttrs().withLabel ("Hz")
            .withStringFromValueFunction ([] (float v, int) { return isLowCutOff (v) ? String ("Off") : formatHz (v, isLowCutOff); }),
        [] (const String& s) { return parseHz (s, lowCutOffHz); }));

    layout.add (floatParameter (
        pid (highCut), "High Cut", frequencyRange (highCutMinHz, highCutOffHz, 5000.0f), highCutOffHz,
        FloatAttrs().withLabel ("Hz")
            .withStringFromValueFunction ([] (float v, int) { return isHighCutOff (v) ? String ("Off") : formatHz (v, isHighCutOff); }),
        [] (const String& s) { return parseHz (s, highCutOffHz); }));

    percent (paramA, "Param A", 50.0f);
    percent (paramB, "Param B", 50.0f);

    layout.add (floatParameter (
        pid (timeRight), "Right Time", logRange (maps::minTimeMs, maps::maxTimeMs), 500.0f, msAttrs(), parseMs));
    layout.add (choiceParameter (pid (noteRight), "Right Note", noteNames(), notes::index1_4));

    percent (width, "Width", 100.0f);
    layout.add (myzel::plugin::typedParameter<AudioParameterInt> (
        AudioParameterIntAttributes(),
        [] (const String& s) -> std::optional<int>
        {
            if (const auto v = numberIn (s))
                return (int) *v;
            return std::nullopt;
        },
        pid (steps), "Steps", 1, maxSteps, 4));

    percent (mix, "Mix", 35.0f);

    layout.add (floatParameter (
        pid (output), "Output",
        NormalisableRange<float> { -outputRangeDb, outputRangeDb, 0.01f }, 0.0f,
        FloatAttrs().withLabel ("dB")
            .withStringFromValueFunction ([] (float v, int) { return formatDb (v); }),
        numberIn));

    layout.add (switchParameter (pid (duck), "Duck", false));
    layout.add (switchParameter (pid (wetOnly), "Wet Only", false));
    layout.add (switchParameter (pid (bypass), "Bypass", false));

    // Advanced deck ----------------------------------------------------------
    layout.add (floatParameter (
        pid (groove), "Groove", NormalisableRange<float> { 50.0f, 75.0f, 0.01f }, 50.0f,
        FloatAttrs().withLabel ("%")
            .withStringFromValueFunction ([] (float v, int)
            {
                const auto isStraight = [] (float x) { return x < 50.05f; };
                return isStraight (v) ? String ("Straight") : numberBeside (v, 0, isStraight) + " %";
            }),
        [] (const String& s) { return s == "straight" ? 50.0f : numberIn (s); }));

    layout.add (floatParameter (
        pid (feel), "Feel", NormalisableRange<float> { -feelMaxMs, feelMaxMs, 0.01f }, 0.0f,
        FloatAttrs().withLabel ("ms").withStringFromValueFunction ([] (float v, int)
        {
            if (std::abs (v) < 0.05f) return String ("On the beat");
            return (v > 0.0f ? "Drag +" : "Push ") + String (v, 1) + " ms";
        }),
        [] (const String& s) { return s.startsWith ("on") ? 0.0f : myzel::plugin::sidedNumberIn (s, "push"); }));

    percent (crossFeed, "Cross-feed", 0.0f);
    layout.add (choiceParameter (
        pid (panRule), "Step Pan", panRuleNames(), static_cast<int> (PanRule::alternate)));

    {
        NormalisableRange<float> range { wobbleRateMin, wobbleRateMax };
        range.setSkewForCentre (1.0f);
        layout.add (floatParameter (
            pid (wobbleRate), "Wobble Rate", range, 1.0f,
            FloatAttrs()
                .withStringFromValueFunction ([] (float v, int) { return formatMultiplier (v); }),
            numberIn));
    }

    layout.add (floatParameter (
        pid (wobbleShape), "Wobble Shape", NormalisableRange<float> { 0.0f, 100.0f, 0.01f }, 50.0f,
        FloatAttrs().withLabel ("%")
            .withStringFromValueFunction ([] (float v, int)
            {
                const auto word = [] (float x) -> const char*
                {
                    if (std::abs (x - 50.0f) < 0.5f) return "Nominal";
                    if (x < 0.5f) return "Periodic";
                    return x > 99.5f ? "Random" : nullptr;
                };
                if (const auto* w = word (v)) return String (w);
                return numberBeside (v, 0, [word] (float x) { return word (x) != nullptr; }) + " %";
            }),
        [] (const String& s) -> std::optional<float>
        {
            if (s == "periodic") return 0.0f;
            if (s == "nominal") return 50.0f;
            return s == "random" ? 100.0f : numberIn (s);
        }));

    layout.add (floatParameter (
        pid (noise), "Noise", NormalisableRange<float> { 0.0f, 100.0f, 0.01f }, 0.0f,
        FloatAttrs().withLabel ("%")
            .withStringFromValueFunction ([] (float v, int)
            {
                const auto isOff = [] (float x) { return x < 0.05f; };
                return isOff (v) ? String ("Off") : numberBeside (v, 0, isOff) + " %";
            }),
        [] (const String& s) { return s == "off" ? 0.0f : numberIn (s); }));

    layout.add (choiceParameter (pid (driveCircuit), "Circuit", driveCircuitNames(), 0));

    layout.add (switchParameter (pid (trails), "Trails", true));

    layout.add (floatParameter (
        pid (duckAmount), "Duck Amount", NormalisableRange<float> { 0.0f, duckAmountMaxDb, 0.01f }, 3.0f,
        FloatAttrs().withLabel ("dB")
            .withStringFromValueFunction ([] (float v, int) { return v < 0.05f ? String ("0 dB") : formatDb (-v); }),
        [] (const String& s) -> std::optional<float>
        {
            if (const auto v = numberIn (s))
                return std::abs (*v);
            return std::nullopt;
        }));

    layout.add (floatParameter (
        pid (duckThreshold), "Duck Threshold", NormalisableRange<float> { duckThresholdMin, 0.0f, 0.01f }, -40.0f,
        FloatAttrs().withLabel ("dB")
            .withStringFromValueFunction ([] (float v, int) { return formatDb (v); }),
        numberIn));

    {
        NormalisableRange<float> range { duckReleaseMinMs, duckReleaseMaxMs };
        range.setSkewForCentre (300.0f);
        layout.add (floatParameter (
            pid (duckRelease), "Duck Release", range, 300.0f, msAttrs(), parseMs));
    }

    layout.add (floatParameter (
        pid (bpm), "BPM", NormalisableRange<float> { bpmMin, bpmMax, 0.01f }, 120.0f,
        FloatAttrs()
            .withStringFromValueFunction ([] (float v, int) { return String (v, 1) + " BPM"; }),
        numberIn));

    layout.add (choiceParameter (
        pid (holdMode), "Hold Mode", StringArray { "Latch", "Momentary" }, static_cast<int> (HoldMode::latch)));

    for (int i = 0; i < maxSteps; ++i)
        percent (stepId (i), "Step " + String (i + 1), 100.0f);

    // Added after the steps (issue #32), so no parameter moves.
    layout.add (switchParameter (pid (clear), "Clear", false));

    return layout;
}

} // namespace params

namespace
{
    std::atomic<float>* raw (juce::AudioProcessorValueTreeState& apvts, const juce::String& id)
    {
        auto* p = apvts.getRawParameterValue (id);
        jassert (p != nullptr);
        return p;
    }
}

ParameterRefs::ParameterRefs (juce::AudioProcessorValueTreeState& apvts)
    : machine       (raw (apvts, params::machine)),
      mode          (raw (apvts, params::mode)),
      time          (raw (apvts, params::time)),
      sync          (raw (apvts, params::sync)),
      note          (raw (apvts, params::note)),
      hold          (raw (apvts, params::hold)),
      feedback      (raw (apvts, params::feedback)),
      drive         (raw (apvts, params::drive)),
      wobble        (raw (apvts, params::wobble)),
      diffuse       (raw (apvts, params::diffuse)),
      lowCut        (raw (apvts, params::lowCut)),
      highCut       (raw (apvts, params::highCut)),
      paramA        (raw (apvts, params::paramA)),
      paramB        (raw (apvts, params::paramB)),
      timeRight     (raw (apvts, params::timeRight)),
      noteRight     (raw (apvts, params::noteRight)),
      width         (raw (apvts, params::width)),
      steps         (raw (apvts, params::steps)),
      mix           (raw (apvts, params::mix)),
      output        (raw (apvts, params::output)),
      duck          (raw (apvts, params::duck)),
      wetOnly       (raw (apvts, params::wetOnly)),
      groove        (raw (apvts, params::groove)),
      feel          (raw (apvts, params::feel)),
      crossFeed     (raw (apvts, params::crossFeed)),
      panRule       (raw (apvts, params::panRule)),
      wobbleRate    (raw (apvts, params::wobbleRate)),
      wobbleShape   (raw (apvts, params::wobbleShape)),
      noise         (raw (apvts, params::noise)),
      driveCircuit  (raw (apvts, params::driveCircuit)),
      trails        (raw (apvts, params::trails)),
      duckAmount    (raw (apvts, params::duckAmount)),
      duckThreshold (raw (apvts, params::duckThreshold)),
      duckRelease   (raw (apvts, params::duckRelease)),
      bpm           (raw (apvts, params::bpm)),
      holdMode      (raw (apvts, params::holdMode)),
      bypass        (dynamic_cast<juce::AudioParameterBool*> (apvts.getParameter (params::bypass))),
      clear         (dynamic_cast<juce::AudioParameterBool*> (apvts.getParameter (params::clear)))
{
    for (int i = 0; i < params::maxSteps; ++i)
        stepLevels[(size_t) i] = raw (apvts, params::stepId (i));
    jassert (bypass != nullptr && clear != nullptr);
}

} // namespace mulberry
