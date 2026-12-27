#include "ui/Help.h"

#include "plugin/Parameters.h"

#include <map>

namespace halite::ui
{

namespace
{
    const std::map<juce::String, HelpText>& texts()
    {
        using namespace params;

        static const std::map<juce::String, HelpText> all {
            { threshold,         { "Threshold", "Lower it to catch more esses, raise it to catch fewer; soft and loud passages get the same treatment." } },
            { thresholdAbs,      { "Threshold", "Lower it to catch more sibilance, raise it to catch less." } },
            { range,             { "Range", "The deepest cut Halite makes; raise it if loud esses still poke through." } },
            { detectLow,         { "Detect Low", "The bottom of the range Halite watches for esses." } },
            { detectHigh,        { "Detect High", "The top of the range Halite watches for esses." } },
            { focus,             { "Vowel Guard", "Turn it up if bright vowels or sung notes get cut, down if Halite misses esses (Voice only)." } },
            { shape,             { "Shape", "Split dips the ess band, right for most voices; Spectral cuts only what sticks out, for bright, airy vocals; Wide turns everything down, the classic de-esser." } },
            { detection,         { "Detection", "Voice for vocals, judging each ess against the voice around it; Allround for instruments and mixes, using the band's level alone." } },
            { speedAuto,         { "Speed", "How quickly the cut lets go after an ess; Auto adapts to each one." } },
            { release,           { "Speed", "How quickly the cut lets go after an ess; Auto adapts to each one." } },
            { lookahead,         { "Look-ahead", "Lets Halite hear each ess a moment early, so it catches the start; not available in Live." } },
            { stereo,            { "Stereo", "Linked cuts both channels together, Unlinked each on its own, and Mid or Side only that part." } },
            { key,               { "Key", "Listen to the track itself, or to a side-chain input." } },
            { keyHpf,            { "Key HPF", "Stops low rumble from triggering the detectors." } },
            { output,            { "Output", "The level after Halite." } },
            { bypass,            { "Bypass", "Compare with the unprocessed signal, kept in time." } },
            { listen,            { "Listen", "What you hear; choose Removed to check that Halite takes out esses and nothing else." } },
            { harshOn,           { "Harsh", "Turn on a second band that tames harsh upper mids when the voice pushes." } },
            { harshThreshold,    { "Harsh threshold", "Lower it to tame more harshness, raise it to tame less." } },
            { harshThresholdAbs, { "Harsh threshold", "Lower it to tame more harshness, raise it to tame less." } },
            { harshRange,        { "Harsh range", "The deepest cut the Harsh band makes." } },
            { harshFreq,         { "Harsh freq", "Sweep it to find where the harshness sits." } },
            { harshWidth,        { "Harsh width", "How wide the Harsh band is." } },
            { harshSpeedAuto,    { "Harsh speed", "How quickly the Harsh cut lets go; Auto adapts to how long the harshness lasts." } },
            { harshRelease,      { "Harsh speed", "How quickly the Harsh cut lets go; Auto adapts to how long the harshness lasts." } },

            { "learn",           { "Learn", "Play a passage with esses and click: Halite listens for 8 seconds and sets the threshold for you." } },
            { "bandEss",         { "Ess band", "Show the Ess band's controls." } },
            { "bandHarsh",       { "Harsh band", "Show the Harsh band's controls; the switch turns the band on or off." } },
            { "soloEss",         { "Ess solo", "Hear what the Ess detector listens to; click again to go back." } },
            { "soloHarsh",       { "Harsh solo", "Hear what the Harsh detector listens to; click again to go back." } },
            { "more",            { "More", "More controls: Ess speed, look-ahead, stereo, side-chain and output, and in Blocks the fades and Burst Guard." } },
            { "preset",          { "Preset", "Click to browse, save or rename presets; a dot means unsaved changes." } },
            { "presetPrev",      { "Previous preset", "Steps to the preset before this one." } },
            { "presetNext",      { "Next preset", "Steps to the next preset." } },
            { "ab",              { "A/B", "Switch between two settings to compare them; right-click to copy the one you hear to the other." } },
            { "undo",            { "Undo", "Takes back the last edit (Ctrl/Cmd+Z)." } },
            { "redo",            { "Redo", "Does the undone edit again (Ctrl/Cmd+Shift+Z)." } },
            { "latency",         { "Latency", "About 11 ms in Normal; Live has none, for tracking, but no Spectral shape or look-ahead." } },
            { "settings",        { "Settings", "Latency, theme, window size and help." } },
            { "mode",            { "Auto or Blocks", "Auto works on whatever plays; Blocks scans the song once and gives you every ess as a block to edit by hand." } },
            { "scan",            { "Scan", "Click, then play the song from its start: Halite listens once and marks every ess; click again to stop." } },
            { "scanAgain",       { "Scan again", "Something the scan depends on changed; play the song once more and Halite puts your changes on the new blocks." } },
            { "follow",          { "Follow", "Turns the page with the playhead; scrolling away lets go." } },
            { "blocksZoom",      { "Zoom", "How much of the song the view shows; Ctrl/Cmd with the wheel zooms at the pointer." } },
            { "blocksEvents",    { "Block list", "Show or hide the list of blocks." } },
            { "blocksView",      { "Blocks", "Every ess of the song; drag a block up or down for its cut, drag over an empty place to select, double-click there to add one." } },
            { "blockKeys",       { "Blocks", "Left and Right step through the blocks, Up and Down trim (Shift finely), Delete turns one off, Return resets it." } },
            { "block",           { "Block", "Drag up for less cut, down for more (Shift finely); double-click to reset, right-click for more." } },
            { "blockEdge",       { "Block", "Drag the edge to make the block longer or shorter." } },
            { "blocksOverview",  { "Overview", "The whole song with its blocks; drag the window, or click to go there." } },
            { "blockFade",       { "Fade", "How long each block takes to fade in and out; short blocks and close neighbours get a shorter one." } },
            { "blockCurve",      { "Curve", "Smooth eases into the cut and out of it, Linear runs straight, as the two usual crossfades do." } },
            { "blockGuard",      { "Burst Guard", "Turn it up if hard t sounds or clicks get cut, down if short esses stay loud; Off goes by each block's loudest moment." } },
            { "blocksTotals",    { "Totals", "How many blocks cut, by how much on average, and how many you trimmed or turned off." } },
            { "blocksList",      { "Block list", "Every block, with when, how strong, how much is cut and your trim; click one to go there." } },
            { "blocksLevels",    { "All levels", "How strong the esses of the whole song are, against your threshold." } },
            { "view",            { "View", "Timeline scrolls the last few seconds; Cloud shows every recent ess as a dot, the quickest way to set Threshold and Range." } },
            { "zoom",            { "Zoom", "How many seconds the view shows." } },
            { "freeze",          { "Freeze", "Pause the display while the audio keeps running; click again to go live." } },
            { "meterIn",         { "In", "Input level; click to reset the peak hold." } },
            { "meterOut",        { "Out", "Output level; click to reset the peak hold." } },
            { "meterCut",        { "Cut", "How much each band is cutting right now; click to reset the held maximum." } },
            { "events",          { "Events", "Show or hide the list of recent esses." } },
            { "totals",          { "Totals", "Ess and Harsh cuts in the last minute; click to reset the count." } },
            { "eventList",       { "Events", "Every ess from the last minute, with when, how strong and how much was cut; click one to find it in the display." } },
            { "learnHistogram",  { "Learn histogram", "How strong the last minute's esses were, against your threshold." } },
            { "learnHistogramDone", { "Learn histogram", "What Learn heard and the threshold it set; click to go back to the last minute." } },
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

} // namespace halite::ui
