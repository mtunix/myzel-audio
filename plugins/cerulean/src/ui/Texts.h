#pragma once

#include <juce_core/juce_core.h>

/** Tooltips, one description per control for both views; a view adds its own hint on how to operate it. */
namespace cerulean::ui::tips
{
    inline juce::String withHint (const char* text, const char* hint) { return juce::String (text) + " " + hint; }

    inline constexpr auto decay          = "How long the reverb rings. About 1 to 2 s for a room or plate, 3 to 6 s for a hall, 10 s and up for ambient.";
    inline constexpr auto decayPanel     = "Drag, Shift-drag for fine, double-click to reset.";
    inline constexpr auto decayStudio    = "Drag the value or the solid handle in the graph, or click the value to type one.";
    inline constexpr auto preDelay       = "A gap between your note and the reverb. 10 to 30 ms keeps the attack clear; longer separates the reverb from the note.";
    inline constexpr auto preDelaySync   = "Lock pre-delay to the song tempo, as a note value. Turning Sync off keeps the same time.";
    inline constexpr auto size           = "The size of the space, separate from Decay: a small room with a long tail, or a huge space with a short one. "
                                           "Moving it while the tail rings bends the pitch.";
    inline constexpr auto mod            = "How much the tail moves. 0 is still and crystalline; turn it up to chorus and detune the tail.";
    inline constexpr auto modRateHint    = "The rate is under Advanced.";
    inline constexpr auto modRate        = "How fast the tail moves, relative to the algorithm's own speed.";
    inline constexpr auto tone           = "Makes the reverb darker or brighter.";
    inline constexpr auto echoSync       = "Lock the echo time to the song tempo, as a note value. Turning Sync off keeps the same time.";
    inline constexpr auto freeze         = "Hold the current tail forever and play over it. Click again to release it.";
    inline constexpr auto freezeModeHint = "Momentary mode is under Advanced.";
    inline constexpr auto freezeMomentary = "Hold the current tail while you hold this key, and play over it.";
    inline constexpr auto mix            = "How much reverb. Up to 50 %, only the reverb gets louder; past 50 %, your dry sound fades out.";
    inline constexpr auto output         = "Output level.";
    inline constexpr auto duck           = "Turns the reverb down while you play and lets it bloom when you stop, so it doesn't crowd you.";
    inline constexpr auto duckHint       = "Fine-tune it under Advanced.";
    inline constexpr auto wet            = "Reverb only, no dry signal, whatever Mix is set to. Use it when Cerulean is on a send.";
    inline constexpr auto tailDisplay    = "The shape of your reverb: the pre-delay gap, the early reflections, and how the lows, mids and highs die away. "
                                           "The live reverb level runs across it.";
    inline constexpr auto tailGraph      = "How long the lows, mids and highs ring. Drag the solid handle to set Decay, the open one to set Pre-delay.";
    inline constexpr auto meters         = "Input, reverb and output levels, and how far Duck is turning the reverb down. Click to reset the peaks.";

    inline constexpr auto advanced       = "More controls: low end, diffusion, width, input filters, Duck settings, tempo, Freeze and Trails.";
    inline constexpr auto lowEnd         = "How long the lows ring compared with the mids. Up for a warmer, bigger tail; down for a tighter, clearer one.";
    inline constexpr auto diffusion      = "How fast the reverb thickens from separate echoes into a smooth wash. Turn it down for more definition on drums.";
    inline constexpr auto width          = "Stereo width of the reverb, from mono to wider than natural.";
    inline constexpr auto lowCut         = "Cut bass before it reaches the reverb, to keep mud out of the tail. Your dry sound is untouched. "
                                           "All the way left is off.";
    inline constexpr auto highCut        = "Cut highs before they reach the reverb, to keep pick noise and fizz out of the tail. Your dry sound is untouched. "
                                           "All the way right is off.";
    inline constexpr auto duckAmount     = "How far the reverb drops while you play.";
    inline constexpr auto duckThreshold  = "How loud you play before the reverb drops.";
    inline constexpr auto duckRelease    = "How quickly the reverb blooms back when you stop.";
    inline constexpr auto bpm            = "The tempo for synced settings when the host doesn't send one, as in the Standalone app.";
    inline constexpr auto bpmStudio      = "While the host sends a tempo, it shows that.";
    inline constexpr auto freezeMode     = "Latch: click Freeze on, click again for off. Momentary: frozen only while you hold the key.";
    inline constexpr auto latch          = "Click Freeze on, click again for off.";
    inline constexpr auto momentary      = "Frozen only while you hold the key.";
    inline constexpr auto layer          = "While frozen, what you play adds to the held sound, so you can build a chord note by note. "
                                           "Older layers make room for new ones.";
    inline constexpr auto trails         = "Let the old tail ring out when you bypass or change algorithm or preset. Off cuts it right away.";

    // The panel's knobs catch at their centre; the studio's sliders do not.
    inline constexpr auto catchesAtFlat = "Catches at Flat.";
    inline constexpr auto catchesAt0dB  = "Catches at 0 dB.";
    inline constexpr auto catchesAt1x   = "Catches at 1x.";
}
