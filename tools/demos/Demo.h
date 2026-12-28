#pragma once

#include DEMO_PROCESSOR_HEADER

#include <iostream>

// What the renderers share (tools/demos/README.md): Main.cpp reads the spec and the source, and one of
// Effect.cpp, Agate.cpp or Spinel.cpp renders each version.
namespace demo
{

[[noreturn]] inline void fail (const juce::String& message)
{
    std::cerr << "error: " << message << std::endl;
    std::exit (1);
}

inline juce::RangedAudioParameter& parameter (juce::AudioProcessorValueTreeState& state, const juce::String& id)
{
    if (auto* p = state.getParameter (id))
        return *p;

    fail ("no parameter '" + id + "'");
}

// Numbers are in the parameter's own units, strings go through its text parser ("Valve", "Removed").
inline float normalised (juce::RangedAudioParameter& p, const juce::var& value)
{
    if (value.isBool())
        return (bool) value ? 1.0f : 0.0f;

    if (value.isString())
    {
        const auto text = value.toString();

        if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (&p))
        {
            const auto index = choice->choices.indexOf (text, true);

            if (index < 0)
                fail (p.getParameterID() + ": no choice '" + text + "'");

            return p.convertTo0to1 ((float) index);
        }

        return p.getValueForText (text);
    }

    const auto number = (float) (double) value;

    if (const auto& range = p.getNormalisableRange(); number < range.start || number > range.end)
        fail (p.getParameterID() + ": " + value.toString() + " is outside its range (a control that stores its position takes text)");

    return p.convertTo0to1 (number);
}

inline void applyParams (juce::AudioProcessorValueTreeState& state, const juce::var& params)
{
    if (auto* object = params.getDynamicObject())
        for (const auto& [id, value] : object->getProperties())
        {
            auto& p = parameter (state, id.toString());
            p.setValueNotifyingHost (normalised (p, value));
        }
}

/** One version of the demo, as long as the source. */
juce::AudioBuffer<float> render (const juce::var& spec, const juce::var& version, const juce::AudioBuffer<float>& source, double sampleRate);

} // namespace demo
