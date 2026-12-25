#include "ui/Help.h"

#include "plugin/Parameters.h"

#include <map>

namespace basalt::ui
{

namespace
{
    const std::map<juce::String, HelpText>& texts()
    {
        using namespace params;

        // One sentence each: what the control does to the sound, then which way to turn it (src/ui/DESIGN.md, Parts).
        static const std::map<juce::String, HelpText> all {
            { model,       { "Model", "How the compressor behaves: Clean, VCA, FET, Opto and Vari-mu turn loud parts down, each in its own way; Upward lifts quiet ones." } },
            { vcaDetector, { "VCA detector", "What the VCA listens to: Peak catches transients, RMS follows loudness and sets its own release." } },
            { threshold,   { "Threshold", "The level compression starts at; lower it to compress more, or let Learn find it." } },
            { ratio,       { "Ratio", "How firmly the level is held past Threshold: 2:1 is gentle, 4:1 firm, 10:1 and up limits; in Upward, how strongly quiet parts are lifted." } },
            { knee,        { "Knee", "How gradually compression sets in around Threshold: wide is unobtrusive, 0 dB bites at once." } },
            { attack,      { "Attack", "How fast the gain comes down: longer lets transients through, shorter holds them back." } },
            { release,     { "Release", "How fast the gain recovers: short is dense and lively, long is smooth." } },
            { autoRelease, { "Auto Release", "Lets the release follow the music: quick after a peak, slow after a long loud passage." } },
            { range,       { "Range", "The most Basalt may change the level by; lower it to keep the dynamics' shape however hot the input." } },
            { floor,       { "Floor", "Upward leaves anything quieter than this alone, so noise and room tone stay down." } },
            { gain,        { "Gain", "Make-up after the compression, before Mix." } },
            { autoGain,    { "Auto Gain", "Adds a steady make-up worked out from the curve, the figure under the button, so a lower Threshold or a higher Ratio does not just sound quieter." } },
            { mix,         { "Mix", "Blends the compressed signal with the untouched one, kept in time; lower it for parallel compression." } },
            { character,   { "Character", "Saturation around the compressor: Warm rounds and thickens, Iron weights the lows, Edge adds bite." } },
            { drive,       { "Drive", "How hard Character is driven; steady quiet material keeps its level while loud peaks round off." } },
            { charPost,    { "Placement", "Pre drives Character with the raw signal, Post with the compressed one, which is steadier." } },
            { driveLink,   { "Link to Threshold", "Raising Threshold raises Drive with it: one move from compression towards saturation." } },
            { target,      { "Target", "The average reduction Learn aims for on the loud half of what it hears; with Upward, the lift of the quiet half." } },
            { lookahead,   { "Look-ahead", "Lets the detector hear this far ahead so a fast attack catches the first hit; Live latency has none." } },
            { stereo,      { "Stereo", "Which channels are detected and compressed together: both, each alone, or the middle and the sides." } },
            { link,        { "Stereo link", "How far the louder channel's reduction also acts on the other: 100 % keeps the image still." } },
            { key,         { "Key", "What the detector listens to: the track itself, or the side chain the host sends." } },
            { keyHpf,      { "Key high-pass", "Keeps lows out of the detector, so a kick or a bass does not pump the rest." } },
            { keyLpf,      { "Key low-pass", "Keeps highs out of the detector, so cymbals or esses do not trigger it." } },
            { keyBellFreq, { "Key bell", "Where the detector's bell sits: boost it to make the compressor listen for that range." } },
            { keyBellGain, { "Key bell gain", "Up makes the detector react to the bell's range more, down makes it ignore it." } },
            { keyBellQ,    { "Key bell Q", "How narrow the bell is: higher singles out one range." } },
            { listen,      { "Listen", "What you hear: the output, the key the detector hears, or Delta, only what the compressor takes out." } },
            { output,      { "Output", "The level of everything Basalt sends, after Mix." } },
            { bypass,      { "Bypass", "Compare with the unprocessed signal, kept in time." } },

            { "learn",     { "Learn", "Play a typical part: after 8 seconds Threshold is set so Target is the average reduction of the loud half, or with Upward the lift of the quiet half; press again to stop." } },
            { "mixLock",   { "Lock Mix", "Keeps Mix where it is while you load presets or switch A/B." } },
            { "latency",   { "Latency", "Normal reports a constant delay the host makes up for; Live has none, and no look-ahead." } },
            { "timeline",  { "Timeline", "The input scrolling by with the output as a line over it, and the reduction hanging from the top, all on one dB scale." } },
            { "curve",     { "Curve", "Input level across, output level up, for the current model and before any make-up; the dot is the level now." } },
            { "keyEq",     { "Key EQ", "Shapes only what the detector hears; the picture is the key's spectrum and the filters over it." } },
            { "displayTabs", { "Curve or Key EQ", "Shows the transfer curve, or the filters in front of the detector." } },
            { "levels",    { "Levels", "How often the detector heard each level in the last 30 seconds; the coloured part is what the compressor changes." } },
            { "zoom",      { "Zoom", "How many seconds the timeline shows." } },
            { "freeze",    { "Freeze", "Holds the timeline still to look at it; the sound and the meters go on." } },
            { "sidebar",   { "Levels panel", "Shows or hides the level histogram." } },
            { "more",      { "More", "Look-ahead, stereo, side chain and output level." } },
            { "meterIn",   { "In", "The input's peak and RMS level; the figure is the highest peak since you clicked." } },
            { "meterReduction", { "Reduction", "How much the level is being changed now; the figure is the most since you clicked." } },
            { "meterOut",  { "Out", "The output's peak and RMS level; the figure is the highest peak since you clicked." } },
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

} // namespace basalt::ui
