#include "ui/Help.h"

#include "plugin/Parameters.h"

#include <map>

namespace galena::ui
{

namespace
{
    const std::map<juce::String, HelpText>& texts()
    {
        using namespace params;

        // One sentence each: what the control does to the sound, then which way to turn it (src/ui/DESIGN.md, Parts: the help card).
        static const std::map<juce::String, HelpText> all {
            { input,         { "Input", "The level into the clip: turn it up to push more into the Ceiling, and Auto Gain takes it back off afterwards." } },
            { "learn",       { "Learn", juce::String (juce::CharPointer_UTF8 ("Play the loudest part: Input is set so its peak sits at 0\xc2\xa0" "dBFS; click again to stop, then adjust Input by hand.")) } },
            { ceiling,       { "Ceiling", "The level the peaks are clipped at; pull it down to shave more off, and Auto Gain turns the result back up." } },
            { mode,          { "Mode", "How the corner is turned: Hard clips flat, Soft rounds the top 6 dB, Smooth the top 12 dB, Warm is Soft above and Smooth below." } },
            { autoGain,      { "Auto Gain", "Undoes Input and the Ceiling after the clip, so the peaks land where the input's were, only denser." } },
            { output,        { "Output", "The level after Auto Gain, to match the bypassed signal or trim the result." } },
            { delta,         { "Delta", "Hear only what the clip removes, at the output's gain; click again to go back." } },
            { bypass,        { "Bypass", "Compare with the unprocessed signal, kept in time." } },

            { "scopeWindow", { "Scope", "How many seconds the scope shows." } },
            { "oversampling", { "Oversampling", "Runs the clip at a multiple of the sample rate so less of what it adds folds back as aliasing, in Live while you play and in Render offline." } },
            { "osLive",      { "Live", "Oversampling while you play: more means less aliasing and more CPU; shown as the factor in effect at this sample rate." } },
            { "osRender",    { "Render", "Oversampling when the host renders offline, where time does not matter; shown as the factor in effect." } },
            { "osFilter",    { "Filter", "Linear phase keeps the timing exact at about 2 ms of latency; Minimum phase has almost none but shifts the phase." } },
            { "latency",     { "Latency", "The delay Galena adds, which the host makes up for; the Filter sets it." } },
            { "scope",       { "Scope", "The signal after Input scrolling right to left, what the clip removes in colour; the dashed lines are the Ceiling." } },
            { "meterClip",   { "Clip", "How much the clip takes off the peaks now; the figure is the most since you clicked." } },
            { "meterOut",    { "Out", "Output level, left and right; the figure is the highest peak since you clicked." } },
        };
        return all;
    }
}

HelpText helpFor (const juce::String& id)
{
    if (const auto it = texts().find (id); it != texts().end())
        return { it->second.title, it->second.text, id };

    return {};
}

HelpText withHint (HelpText h, const juce::String& hint)
{
    auto text = h.text.trimEnd();
    if (text.endsWithChar ('.'))
        text = text.dropLastCharacters (1);
    h.text = text + "; " + hint + ".";
    return h;
}

juce::StringArray helpIds()
{
    juce::StringArray ids;
    for (const auto& [id, help] : texts())
        ids.add (id);
    return ids;
}

} // namespace galena::ui
