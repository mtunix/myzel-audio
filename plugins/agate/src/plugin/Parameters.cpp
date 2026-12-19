#include "plugin/Parameters.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <optional>
#include <string>

namespace agate
{

namespace params
{

namespace
{
    using namespace juce;
    using Layout = AudioProcessorValueTreeState::ParameterLayout;
    using ToText = std::function<String (float)>;
    using FromText = std::function<std::optional<float> (const String&)>;

    ParameterID pid (const char* id) { return { id, versionHint }; }

    /** Equal knob travel per octave. */
    NormalisableRange<float> logRange (float min, float max)
    {
        return { min, max,
                 [] (float start, float end, float proportion)
                 {
                     if (proportion <= 0.0f)
                         return start;
                     if (proportion >= 1.0f)
                         return end;
                     return start * std::exp (std::log (end / start) * proportion);
                 },
                 [] (float start, float end, float value)
                 {
                     return std::log (jlimit (start, end, value) / start) / std::log (end / start);
                 },
                 [] (float start, float end, float value) { return jlimit (start, end, value); } };
    }

    /** 0 … max with `centre` at half the travel: times that must reach exactly 0. */
    NormalisableRange<float> skewedTimeRange (float max, float centre)
    {
        NormalisableRange<float> range { 0.0f, max };
        range.setSkewForCentre (centre);
        return range;
    }

    NormalisableRange<float> linearRange (float min, float max) { return { min, max, 0.01f }; }

    const String infinity = String::charToString ((juce_wchar) 0x221e);

    /** An optional sign (ASCII or U+2212), digits with one decimal point or comma, then only a unit.
        A comma before exactly three digits ("4,500") could be a thousands separator, so it does not
        parse: text that could be misread leaves the value where it is. */
    std::optional<float> numberIn (const String& typed)
    {
        const auto text = typed.replaceCharacter ((juce_wchar) 0x2212, '-');
        const auto length = text.length();
        auto i = 0;
        String number;

        if (i < length && (text[i] == '+' || text[i] == '-'))
            number << (text[i++] == '-' ? "-" : "");

        auto digits = 0, decimals = 0;
        juce_wchar separator = 0;

        for (; i < length; ++i)
        {
            const auto c = text[i];

            if (CharacterFunctions::isDigit (c))
            {
                number << String::charToString (c);
                ++digits;
                decimals += separator != 0 ? 1 : 0;
            }
            else if ((c == '.' || c == ',') && separator == 0)
            {
                separator = c;
                number << ".";
            }
            else
            {
                break;
            }
        }

        if (digits == 0 || (separator == ',' && decimals == 3) || text.substring (i).containsAnyOf ("0123456789+-.,"))
            return std::nullopt;

        return number.getFloatValue();
    }

    std::optional<float> hzIn (const String& text)
    {
        const auto value = numberIn (text);
        if (value && text.containsChar ('k'))
            return *value * 1000.0f;
        return value;
    }

    /** Milliseconds, or the unit typed: "ms" or "s". */
    std::optional<float> msIn (const String& text)
    {
        const auto value = numberIn (text);
        if (! value)
            return value;
        const auto t = text.trimEnd();
        if (t.endsWith ("ms"))
            return value;
        if (t.endsWithChar ('s'))
            return *value * 1000.0f;
        return value;
    }

    /** Semitones, or cents when the unit says so ("50 ct", "50 cents"). */
    std::optional<float> semitonesIn (const String& text)
    {
        const auto value = numberIn (text);
        if (value && (text.contains ("ct") || text.contains ("cent")))
            return *value / 100.0f;
        return value;
    }

    /** "C" (or "centre", "center"), "L 25", "R 25", or a signed number (negative is left). */
    std::optional<float> panIn (const String& typed)
    {
        const auto text = typed.trim();
        if (text == "c" || text == "centre" || text == "center")
            return 0.0f;
        if (text.startsWithChar ('l') || text.startsWithChar ('r'))
        {
            const auto value = numberIn (text.substring (1).trimStart());
            if (! value || *value < 0.0f)
                return std::nullopt;
            return text.startsWithChar ('l') ? -*value : *value;
        }
        return numberIn (text);
    }

    // The read-outs pick their precision from the value as rounded, not as stored, so that what they
    // show parses back to the same text.
    float roundedTo (float value, int decimals)
    {
        const auto scale = std::pow (10.0f, (float) decimals);
        return std::round (value * scale) / scale;
    }

    String hzText (float hz)
    {
        if (roundToInt (hz) < 1000)
            return String (roundToInt (hz)) + " Hz";
        const auto khz = hz / 1000.0f;
        return String (khz, roundedTo (khz, 2) < 10.0f ? 2 : 1) + " kHz";
    }

    /** Never "0.0" for a value that is not exactly 0 (Volume is bit-transparent only there), nor "-60.0",
        which parses back to silence. */
    String volumeText (float db)
    {
        if (db <= volumeMinDb)
            return "-" + infinity + " dB";
        if (exactlyEqual (db, 0.0f))
            return "0.0 dB";
        const auto tenths = roundedTo (db, 1);
        const auto decimals = exactlyEqual (tenths, 0.0f) || tenths <= volumeMinDb ? 2 : 1;
        return (db > 0.0f ? "+" : "") + String (db, decimals) + " dB";
    }

    std::optional<float> volumeIn (const String& text)
    {
        if (text.contains ("inf") || text.contains (infinity))
            return volumeMinDb;
        return numberIn (text);
    }

    /** Never "C" for a pan that is not exactly centre. */
    String panText (float v)
    {
        if (exactlyEqual (v, 0.0f))
            return "C";
        const auto magnitude = std::abs (v);
        const auto text = roundToInt (magnitude) == 0 ? String (magnitude, exactlyEqual (roundedTo (magnitude, 1), 0.0f) ? 2 : 1)
                                                       : String (roundToInt (magnitude));
        return (v < 0.0f ? "L " : "R ") + text;
    }

    /** Never "0.00 st" for a tune that is not exactly 0. */
    String semitonesText (float st)
    {
        if (exactlyEqual (st, 0.0f))
            return "0.00 st";
        const auto decimals = exactlyEqual (roundedTo (st, 2), 0.0f) ? 3 : 2;
        return (st > 0.0f ? "+" : "") + String (st, decimals) + " st";
    }

    /** 0 ms, then 2 decimals below 1 ms, 1 below 10 ms, whole milliseconds below 1 s, then seconds. A time
        shorter than 0.005 ms reads as the finest step, 0.01 ms: "0.00 ms" would parse back to 0. */
    String timeText (float ms)
    {
        if (exactlyEqual (ms, 0.0f))
            return "0 ms";
        if (const auto hundredths = std::max (roundedTo (ms, 2), 0.01f); hundredths < 1.0f)
            return String (hundredths, 2) + " ms";
        if (roundedTo (ms, 1) < 10.0f)
            return String (ms, 1) + " ms";
        if (roundToInt (ms) < 1000)
            return String (roundToInt (ms)) + " ms";
        return String (ms / 1000.0f, 2) + " s";
    }

    /** Whole percent, but never "0 %" or "100 %" for a value that is not exactly that. */
    String percentText (float v)
    {
        const auto isEnd = [] (float x) { return exactlyEqual (x, 0.0f) || exactlyEqual (x, 100.0f); };

        if (isEnd (v) || ! isEnd ((float) roundToInt (v)))
            return String (roundToInt (v)) + " %";
        return String (v, isEnd (roundedTo (v, 1)) ? 2 : 1) + " %";
    }

    /** The CLAP wrapper passes typed text to getValueForText as a const char*, which juce::String reads one
        byte per character: UTF-8 such as "\u2212" or "\u221e" arrives as Latin-1. Such text is decoded once more. */
    String repairedUtf8 (const String& text)
    {
        std::string bytes;
        auto wide = false;
        for (auto p = text.getCharPointer(); ! p.isEmpty(); ++p)
        {
            const auto c = *p;
            if (c > 0xff)
                return text;
            wide = wide || c > 0x7f;
            bytes.push_back ((char) (unsigned char) c);
        }
        if (! wide || ! CharPointer_UTF8::isValidString (bytes.data(), (int) bytes.size()))
            return text;
        return String::fromUTF8 (bytes.data(), (int) bytes.size());
    }

    /** Typed text that does not parse leaves the parameter where it is. */
    template <typename Parameter, typename... Extra>
    void addFloatOf (Layout& layout, const char* id, const String& name, NormalisableRange<float> range,
                     float defaultValue, const char* label, ToText toText, FromText fromText, Extra... extra)
    {
        const auto self = std::make_shared<const AudioParameterFloat*>();
        auto parameter = std::make_unique<Parameter> (
            extra..., pid (id), name, range, defaultValue,
            AudioParameterFloatAttributes()
                .withLabel (label)
                .withStringFromValueFunction ([toText] (float v, int) { return toText (v); })
                .withValueFromStringFunction ([fromText, self] (const String& s)
                {
                    if (const auto v = fromText (repairedUtf8 (s).trim().toLowerCase()))
                        return *v;
                    return (*self)->get();
                }));
        *self = parameter.get();
        layout.add (std::move (parameter));
    }

    void addFloat (Layout& layout, const char* id, const String& name, NormalisableRange<float> range,
                   float defaultValue, const char* label, ToText toText, FromText fromText)
    {
        addFloatOf<AudioParameterFloat> (layout, id, name, range, defaultValue, label, std::move (toText), std::move (fromText));
    }

    void addChoice (Layout& layout, const char* id, const char* name, const StringArray& choices, int defaultIndex)
    {
        layout.add (std::make_unique<AudioParameterChoice> (pid (id), name, choices, defaultIndex));
    }

    void addPercent (Layout& layout, const char* id, const String& name, float defaultValue)
    {
        addFloat (layout, id, name, linearRange (0.0f, 100.0f), defaultValue, "%", percentText, numberIn);
    }

    void addTime (Layout& layout, const char* id, const char* name, float defaultValue)
    {
        addFloat (layout, id, name, skewedTimeRange (envTimeMaxMs, envTimeCentreMs), defaultValue, "ms", timeText, msIn);
    }

    void addCutoff (Layout& layout, const char* id, const char* name)
    {
        addFloat (layout, id, name, logRange (cutoffMinHz, cutoffMaxHz), cutoffMaxHz, "Hz", hzText, hzIn);
    }
}

juce::StringArray polyModeNames() { return { "Poly", "Mono", "Legato" }; }
juce::StringArray qualityNames()  { return { "Draft", "Standard", "High" }; }

const juce::StringArray& macroIds()
{
    static const juce::StringArray ids { macro1, macro2, macro3, macro4, macro5, macro6, macro7, macro8 };
    return ids;
}

const juce::StringArray& allParameterIds()
{
    static const juce::StringArray ids {
        volume, pan, tune, glide, polyMode,
        macro1, macro2, macro3, macro4, macro5, macro6, macro7, macro8,
        filter1Cutoff, filter1Resonance, filter2Cutoff, filter2Resonance,
        ampAttack, ampDecay, ampSustain, ampRelease,
        quality
    };
    return ids;
}

const juce::StringArray& instrumentParameterIds()
{
    static const juce::StringArray ids = []
    {
        auto s = allParameterIds();
        s.removeString (quality);
        return s;
    }();
    return ids;
}

juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using namespace juce;

    Layout layout;

    addFloat (layout, volume, "Volume", linearRange (volumeMinDb, volumeMaxDb), 0.0f, "dB", volumeText, volumeIn);
    addFloat (layout, pan, "Pan", linearRange (-panRange, panRange), 0.0f, "", panText, panIn);
    addFloat (layout, tune, "Tune", linearRange (-tuneRangeSemis, tuneRangeSemis), 0.0f, "st", semitonesText, semitonesIn);

    addFloat (layout, glide, "Glide", skewedTimeRange (glideMaxMs, glideCentreMs), 0.0f, "ms",
              [] (float v) { return exactlyEqual (v, 0.0f) ? String ("Off") : timeText (v); },
              [] (const String& s) { return s == "off" ? std::optional<float> (0.0f) : msIn (s); });

    addChoice (layout, polyMode, "Poly Mode", polyModeNames(), static_cast<int> (PolyMode::poly));

    for (int i = 0; i < numMacros; ++i)
        addFloatOf<MacroParameter> (layout, macroIds()[i].toRawUTF8(), "Macro " + String (i + 1), linearRange (0.0f, 100.0f),
                                    0.0f, "%", percentText, numberIn, i);

    addCutoff (layout, filter1Cutoff, "Filter 1 Cutoff");
    addPercent (layout, filter1Resonance, "Filter 1 Resonance", 0.0f);
    addCutoff (layout, filter2Cutoff, "Filter 2 Cutoff");
    addPercent (layout, filter2Resonance, "Filter 2 Resonance", 0.0f);

    addTime (layout, ampAttack, "Amp Attack", 0.0f);
    addTime (layout, ampDecay, "Amp Decay", ampDecayDefaultMs);
    addPercent (layout, ampSustain, "Amp Sustain", 100.0f);
    addTime (layout, ampRelease, "Amp Release", ampReleaseDefaultMs);

    addChoice (layout, quality, "Quality", qualityNames(), static_cast<int> (Quality::standard));

    return layout;
}

} // namespace params

void MacroParameter::applyMonophonicModulation (double amount)
{
    if (auto* s = sink.load (std::memory_order_acquire))
        s->macroModulated (index, -1, -1, -1, amount);
}

void MacroParameter::applyPolyphonicModulation (int32_t noteId, int16_t, int16_t channel, int16_t key, double amount)
{
    if (auto* s = sink.load (std::memory_order_acquire))
        s->macroModulated (index, noteId, channel, key, amount);
}

namespace
{
    std::atomic<float>* raw (juce::AudioProcessorValueTreeState& apvts, const char* id)
    {
        auto* p = apvts.getRawParameterValue (id);
        jassert (p != nullptr);
        return p;
    }
}

ParameterRefs::ParameterRefs (juce::AudioProcessorValueTreeState& apvts)
    : volume           (raw (apvts, params::volume)),
      pan              (raw (apvts, params::pan)),
      tune             (raw (apvts, params::tune)),
      glide            (raw (apvts, params::glide)),
      polyMode         (raw (apvts, params::polyMode)),
      filter1Cutoff    (raw (apvts, params::filter1Cutoff)),
      filter1Resonance (raw (apvts, params::filter1Resonance)),
      filter2Cutoff    (raw (apvts, params::filter2Cutoff)),
      filter2Resonance (raw (apvts, params::filter2Resonance)),
      ampAttack        (raw (apvts, params::ampAttack)),
      ampDecay         (raw (apvts, params::ampDecay)),
      ampSustain       (raw (apvts, params::ampSustain)),
      ampRelease       (raw (apvts, params::ampRelease)),
      quality          (raw (apvts, params::quality))
{
    for (int i = 0; i < params::numMacros; ++i)
        macros[(size_t) i] = raw (apvts, params::macroIds()[i].toRawUTF8());
}

} // namespace agate
