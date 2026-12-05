#pragma once

#include <juce_core/juce_core.h>

/** Tooltips, one description per control for both views; a view adds its own hint on how to operate it. */
namespace mulberry::ui::tips
{
    inline juce::String withHint (const juce::String& text, const char* hint) { return text + " " + hint; }

    inline constexpr auto time           = "The time between echoes. With Sync on, a note value at the song tempo.";
    inline constexpr auto timeDual       = "The left echo's time; Right time sets the right one. With Sync on, a note value at the song tempo.";
    inline constexpr auto timePattern    = "The length of the pattern; its steps spread evenly across it. With Sync on, a note value at the song tempo.";
    inline constexpr auto timePanel      = "Drag, Shift-drag for fine, double-click to reset.";
    inline constexpr auto timeStudio     = "Click the value to type one, like 375 ms or 1/8D.";
    inline constexpr auto rightTime      = "Right time, for Dual mode: the right echo's time. Time sets the left one.";
    inline constexpr auto sync           = "Lock Time to the song tempo, as a note value. Turning Sync off keeps the same time.";
    inline constexpr auto tap            = "Tap in time, twice or more, to set the echo time. Turns Sync off; pause 2 s to start over.";
    inline constexpr auto feedback       = "How many repeats you hear. Above 100 %, in the RUN zone, the echoes keep growing until the machine "
                                           "distorts and holds them there; turn it back below 100 % and they die away.";
    inline constexpr auto drive          = "How hot you record into the machine: more Drive, more saturation and colour. The echoes stay at the same volume.";
    inline constexpr auto wobble         = "How unsteady the machine runs. 0 is perfect, the middle is a healthy machine, the top is worn out.";
    inline constexpr auto diffuse        = "Blurs each repeat more than the last, until the trail turns into a wash.";
    inline constexpr auto lowCut         = "Each repeat gets thinner than the last. All the way left is off.";
    inline constexpr auto highCut        = "Each repeat gets darker than the last. All the way right is off.";
    inline constexpr auto machine        = "Machine: the delay device being modelled.";
    inline constexpr auto electronic     = "Electronic: a circuit holds the sound, and Wobble is a regular modulation.";
    inline constexpr auto mechanical     = "Mechanical: a moving medium holds it. Time bends the pitch with inertia; "
                                           "Wobble comes from the mechanics.";
    inline constexpr auto mode           = "How the echoes are laid out in stereo; the knob next to it changes with the mode. "
                                           "In Dual, Time sets the left echo and that knob the right one; Cross-feed is under Advanced.";
    inline constexpr auto width          = "Width: how wide the echoes spread. 0 is a mono echo.";
    inline constexpr auto steps          = "Steps, for Pattern mode: how many echoes, spread evenly across Time.";
    inline constexpr auto mix            = "How loud the echoes are. Up to 50 %, only the echoes get louder; past 50 %, your dry sound fades out.";
    inline constexpr auto output         = "Output level.";
    inline constexpr auto duck           = "Turns the echoes down while you play and brings them back when you stop, so they don't crowd you.";
    inline constexpr auto duckHint       = "Fine-tune it under Advanced.";
    inline constexpr auto wet            = "Echoes only, no dry signal, whatever Mix is set to. Use it when Mulberry is on a send.";
    inline constexpr auto hold           = "Freeze the echoes you hear and play over them. Click again to let them fade.";
    inline constexpr auto holdModeHint   = "Momentary mode is under Advanced.";
    inline constexpr auto holdMomentary  = "Freeze the echoes you hear while you hold this key.";
    inline constexpr auto echoMap        = "The echoes of a single click with your settings: left channel on top, right below. "
                                           "In Pattern mode, drag a step up or down to set its level.";
    inline constexpr auto meters         = "Input, echo and output levels, and how far Duck is turning the echoes down. Click to reset the peaks.";

    inline constexpr auto advanced       = "More controls: groove and feel, stereo, wobble, noise, Duck settings, tempo, Hold and Trails.";
    inline constexpr auto groove         = "Swing: delays every other echo. 50 % is straight.";
    inline constexpr auto feel           = "Pushes every echo ahead of the beat or drags it behind.";
    inline constexpr auto crossFeed      = "Cross-feed, for Dual mode: feeds each side's repeats into the other, so the echoes cross over.";
    inline constexpr auto stepPan        = "Step pan, for Pattern mode: where the steps sit in stereo, centred, alternating, sweeping or scattered.";
    inline constexpr auto wobbleRate     = "How fast the wobble moves, from a quarter to four times the machine's own rate.";
    inline constexpr auto wobbleShape    = "Regular wobble or random drift. The middle is the machine's own mix.";
    inline constexpr auto noise          = "The machine's own hiss and noise. 0 is silent; the middle is as noisy as the real thing.";
    inline constexpr auto trails         = "Let the old echoes ring out when you bypass or change machine or preset. Off cuts them right away.";
    inline constexpr auto duckAmount     = "How far the echoes drop while you play.";
    inline constexpr auto duckThreshold  = "How loud you play before the echoes drop.";
    inline constexpr auto duckRelease    = "How quickly the echoes come back when you stop.";
    inline constexpr auto bpm            = "The tempo for synced settings when the host doesn't send one, as in the Standalone app.";
    inline constexpr auto holdMode       = "Latch: click Hold on, click again for off. Momentary: held only while you hold the key.";
    inline constexpr auto latch          = "Click Hold on, click again for off.";
    inline constexpr auto momentary      = "Held only while you hold the key.";

    // The panel's knobs catch at their centre; the studio's sliders do not.
    inline constexpr auto catchesAtMiddle = "Catches at the middle.";
    inline constexpr auto catchesAt0dB    = "Catches at 0 dB.";
    inline constexpr auto catchesAtBeat   = "Catches at the beat.";
    inline constexpr auto catchesAt1x     = "Catches at 1x.";
}
