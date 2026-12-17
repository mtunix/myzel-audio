#pragma once

#include "common/ui/Tip.h"
#include "ui/MachineFace.h"

/**
    Tooltips, one tip per control for both views (common/DESIGN.md, Tooltips); a view adds the
    gestures it offers (panelDrag, catchesAt, studioTyping, the "under Advanced" hints). Tips
    that follow the machine or the mode are PanelController's, the machine's text MachineFace's.
*/
namespace mulberry::ui::tips
{
    using myzel::ui::Tip;
    using Gesture = Tip::Gesture;

    inline constexpr auto time           = "The time between echoes. With Sync on, a note value at the song tempo.";
    inline constexpr auto timeDual       = "The left echo's time; Right time sets the right one. With Sync on, a note value at the song tempo.";
    inline constexpr auto timePattern    = "The length of the pattern; its steps spread evenly across it. With Sync on, a note value at the song tempo.";
    inline constexpr auto width          = "How wide the echoes spread. 0 is a mono echo.";
    inline constexpr auto rightTime      = "The right echo's time; Time sets the left one.";
    inline constexpr auto steps          = "How many echoes, spread evenly across Time.";
    inline constexpr auto electronic     = "A circuit holds the sound, and Wobble is a regular modulation.";
    inline constexpr auto mechanical     = "A moving medium holds the sound. Time bends the pitch with inertia; Wobble comes from the mechanics.";
    inline constexpr auto electronicTag  = "Electronic machine";
    inline constexpr auto mechanicalTag  = "Mechanical machine";
    inline constexpr auto circuit        = "What Drive saturates.";
    inline constexpr auto dualMode       = "Dual mode";
    inline constexpr auto patternMode    = "Pattern mode";

    // Where the panel's knobs catch (the studio's sliders do not).
    inline constexpr auto catchesAtMiddle = "the middle";
    inline constexpr auto catchesAt0dB    = "0 dB";
    inline constexpr auto catchesAtBeat   = "the beat";
    inline constexpr auto catchesAt1x     = "1x";

    // What the panel's controls keep under Advanced.
    inline constexpr auto duckHint        = "Fine-tune";
    inline constexpr auto holdModeHint    = "Momentary mode";
    inline constexpr auto latchModeHint   = "Latch mode";
    inline constexpr auto circuitHint     = "Choose the circuit";

    /** The panel's knob drag: Drag, Shift for fine, double-click resets. */
    inline Tip panelDrag (const Tip& t) { return t.withDragGestures(); }

    /** A panel knob with a detent: where it catches, and the double-click. */
    inline Tip catchesAt (const Tip& t, const char* where) { return t.withGesture (Gesture::catches, where).withGesture (Gesture::reset); }

    /** A studio value that takes a typed time. */
    inline Tip studioTyping (const Tip& t) { return t.withGesture (Gesture::type, "375 ms or 1/8D"); }

    inline Tip titled (const char* title, const char* text) { return Tip (text).withTitle (title); }

    inline Tip sync()           { return titled ("Sync", "Lock Time to the song tempo, as a note value.")
                                         .withState (Tip::State::button)
                                         .withContext ("Turning Sync off keeps the same time.").withManual ("sync"); }
    inline Tip tap()            { return titled ("Tap", "Tap in time, twice or more, to set the echo time. Turns Sync off; pause 2 s to start over.").withManual ("tap"); }
    inline Tip feedback()       { return titled ("Feedback", "How many repeats you hear.")
                                         .withContext ("Above 100 %, in the RUN zone, the echoes keep growing until the machine distorts "
                                                       "and holds them there; below 100 % they die away.").withManual ("feedback"); }
    inline Tip drive()          { return titled ("Drive", "Saturates the echoes in a circuit before the machine records them: 0 leaves them "
                                                          "clean, 10 drives them hard. They keep their loudness.")
                                         .withContext (driveCircuitsSentence()).withManual ("drive"); }
    /** The studio's Drive: Circuit is on its Time card, not under Advanced. */
    inline Tip driveStudio()    { return drive().withContext (driveCircuitsSentence() + " Choose another with Circuit, on the Time card."); }
    inline Tip wobble()         { return titled ("Wobble", "How unsteady the machine runs. 0 is perfect, the middle is a healthy machine, "
                                                           "the top is worn out.").withManual ("wobble"); }
    inline Tip diffuse()        { return titled ("Diffuse", "Blurs each repeat more than the last, until the trail turns into a wash.").withManual ("diffuse"); }
    inline Tip lowCut()         { return titled ("Low Cut", "Each repeat gets thinner than the last. All the way left is off.").withManual ("lowCut"); }
    inline Tip highCut()        { return titled ("High Cut", "Each repeat gets darker than the last. All the way right is off.").withManual ("highCut"); }
    inline Tip mode()           { return titled ("Mode", "How the echoes are laid out in stereo; the knob next to it changes with the mode.")
                                         .withChoice ("Single", "Each side echoes itself.")
                                         .withChoice ("Dual", "Two separate echoes; Time sets the left echo and that knob the right one. "
                                                              "Cross-feed is under Advanced.")
                                         .withChoice ("Ping-Pong", "Echoes bounce between left and right.")
                                         .withChoice ("Pattern", "Up to 16 echoes across Time, each with its own level.").withManual ("mode"); }
    inline Tip mix()            { return titled ("Mix", "How loud the echoes are. Up to 50 %, only the echoes get louder; past 50 %, "
                                                        "your dry sound fades out.").withManual ("mix"); }
    inline Tip output()         { return titled ("Output", "Output level.").withManual ("output"); }
    inline Tip duck()           { return titled ("Duck", "Turns the echoes down while you play and brings them back when you stop, "
                                                         "so they don't crowd you.")
                                         .withState (Tip::State::button).withManual ("duck"); }
    inline Tip wet()            { return titled ("Wet", "Echoes only, no dry signal, whatever Mix is set to. Use it when Mulberry is on a send.")
                                         .withState (Tip::State::button).withManual ("wetOnly"); }
    inline Tip hold()           { return titled ("Hold", "Freeze the echoes you hear and play over them. Click again to let them fade.")
                                         .withState (Tip::State::button).withManual ("hold"); }
    inline Tip clear()          { return titled ("Clear", "Empties the echoes at once: they fade out in 20 ms and the delay is wiped. "
                                                          "Your dry sound and what you play next carry on.")
                                         .withContext ("Hold stays as it is. Map a footswitch to Clear through host automation.").withManual ("clear"); }
    inline Tip holdMomentary()  { return titled ("Hold", "Freeze the echoes you hear while you hold this key.").withTag ("Momentary").withManual ("hold"); }
    inline Tip echoMap (const char* title)
                                { return titled (title, "The echoes of a single click with your settings: left channel on top, right below.")
                                         .withContext ("In Pattern mode, drag a step up or down to set its level.")
                                         .withManual ("echoMap"); }
    inline Tip meters()         { return titled ("Meters", "Input, echo and output levels, and how far Duck is turning the echoes down.")
                                         .withContext ("Click to reset the peaks.").withManual ("meters"); }

    inline Tip advanced()       { return titled ("Advanced", "More controls: groove and feel, stereo, wobble, noise, Drive's circuit, "
                                                             "Duck settings, tempo, Hold and Trails.").withManual ("advanced"); }
    inline Tip groove()         { return titled ("Groove", "Swing: delays every other echo. 50 % is straight.").withManual ("groove"); }
    inline Tip feel()           { return titled ("Feel", "Pushes every echo ahead of the beat or drags it behind.").withManual ("feel"); }
    inline Tip crossFeed()      { return titled ("Cross-feed", "Feeds each side's repeats into the other, so the echoes cross over.").withTag (dualMode).withManual ("crossFeed"); }
    inline Tip stepPan()        { return titled ("Step Pan", "Where the steps sit in stereo: centred, alternating, sweeping or scattered.")
                                         .withTag (patternMode).withManual ("panRule"); }
    inline Tip wobbleRate()     { return titled ("Rate", "How fast the wobble moves, from a quarter to four times the machine's own rate.")
                                         .withTag ("Wobble").withManual ("wobbleRate"); }
    inline Tip wobbleShape()    { return titled ("Shape", "Regular wobble or random drift. The middle is the machine's own mix.").withTag ("Wobble").withManual ("wobbleShape"); }
    inline Tip noise()          { return titled ("Noise", "The machine's own hiss and noise. 0 is silent; the middle is as noisy as the real thing.").withManual ("noise"); }
    inline Tip trails()         { return titled ("Trails", "Let the old echoes ring out when you bypass or change machine or preset. "
                                                           "Off cuts them right away.")
                                         .withState (Tip::State::button).withManual ("trails"); }
    inline Tip duckAmount()     { return titled ("Amount", "How far the echoes drop while you play.").withTag ("Duck").withManual ("duckAmount"); }
    inline Tip duckThreshold()  { return titled ("Threshold", "How loud you play before the echoes drop.").withTag ("Duck").withManual ("duckThreshold"); }
    inline Tip duckRelease()    { return titled ("Release", "How quickly the echoes come back when you stop.").withTag ("Duck").withManual ("duckRelease"); }
    inline Tip bpm()            { return titled ("Tempo", "The tempo for synced settings when the host doesn't send one, as in the Standalone app.").withManual ("bpm"); }
    inline Tip holdMode()       { return titled ("Mode", "How the Hold key works.")
                                         .withTag ("Hold")
                                         .withChoice ("Latch", "Click Hold on, click again for off.")
                                         .withChoice ("Momentary", "Held only while you hold the key.").withManual ("holdMode"); }
    inline Tip latch()          { return titled ("Latch", "Click Hold on, click again for off.").withTag ("Hold mode").withManual ("holdMode"); }
    inline Tip momentary()      { return titled ("Press", "Held only while you hold the key.").withTag ("Hold mode").withManual ("holdMode"); }

    inline Tip bypass()         { return titled ("Bypass", "Bypass the echo.")
                                         .withState (Tip::State::button)
                                         .withContext ("With Trails on, the echoes ring out naturally.").withManual ("bypass"); }
    inline Tip settings()       { return titled ("Settings", "Mix lock, Start Wet and window size.").withManual ("settings"); }
    inline Tip mixLockOff()     { return titled ("Mix lock", "Keep Mix and Wet as they are when you change presets or switch A/B.")
                                         .withState (Tip::State::button)
                                         .withContext ("Useful on a send.").withManual ("mixLock"); }
    inline Tip mixLockOn()      { return titled ("Mix lock", "Mix and Wet are locked: presets and A/B won't change them. Click to unlock.")
                                         .withState (Tip::State::button).withManual ("mixLock"); }
}
