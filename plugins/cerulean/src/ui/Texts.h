#pragma once

#include "common/ui/Tip.h"

/**
    Tooltips, one tip per control for both views (common/DESIGN.md, Tooltips); a view adds the
    gestures it offers (panelDrag, catchesAt, studioTyping, the "under Advanced" hints). Tips
    that follow the algorithm are PanelController's.
*/
namespace cerulean::ui::tips
{
    using myzel::ui::Tip;
    using Gesture = Tip::Gesture;

    inline constexpr auto algorithmTag   = "Algorithm";
    inline constexpr auto momentaryTag   = "Momentary";
    inline constexpr auto decayHandle    = "The solid handle in the graph sets it too.";

    // Where the panel's knobs catch (the studio's sliders do not).
    inline constexpr auto catchesAtFlat  = "Flat";
    inline constexpr auto catchesAt0dB   = "0 dB";
    inline constexpr auto catchesAt1x    = "1x";
    inline constexpr auto catchesAtEven  = "Even";

    // What the panel keeps under Advanced.
    inline constexpr auto duckHint       = "Fine-tune";
    inline constexpr auto modRateHint    = "Mod Rate";
    inline constexpr auto freezeModeHint = "Momentary mode";
    inline constexpr auto latchModeHint  = "Latch mode";

    /** The panel's knob drag: Drag, Shift for fine, double-click resets. */
    inline Tip panelDrag (const Tip& t) { return t.withDragGestures(); }

    /** A panel knob with a detent: where it catches, and the double-click. */
    inline Tip catchesAt (const Tip& t, const char* where) { return t.withGesture (Gesture::catches, where).withGesture (Gesture::reset); }

    /** A studio value that takes a typed time. */
    inline Tip studioTyping (const Tip& t) { return t.withGesture (Gesture::type, "4.2 s or 800 ms"); }

    inline Tip titled (const char* title, const char* text) { return Tip (text).withTitle (title); }

    inline Tip decay()          { return titled ("Decay", "How long the reverb rings. About 1 to 2 s for a room or plate, 3 to 6 s for a hall, "
                                                          "10 s and up for ambient.").withManual ("decay"); }
    inline Tip preDelay()       { return titled ("Pre-delay", "A gap between your note and the reverb. 10 to 30 ms keeps the attack clear; "
                                                              "longer separates the reverb from the note.").withManual ("preDelay"); }
    inline Tip preDelaySync()   { return titled ("Sync", "Lock pre-delay to the song tempo, as a note value.")
                                         .withState (Tip::State::button)
                                         .withContext ("Turning Sync off keeps the same time.").withManual ("preDelaySync"); }
    inline Tip size()           { return titled ("Size", "The size of the space, separate from Decay: a small room with a long tail, "
                                                         "or a huge space with a short one.")
                                         .withContext ("Moving it while the tail rings bends the pitch.").withManual ("size"); }
    inline Tip mod()            { return titled ("Mod", "How much the tail moves. 0 is still and crystalline; turn it up to chorus and detune the tail.").withManual ("mod"); }
    inline Tip tone()           { return titled ("Tone", "Makes the reverb darker or brighter.").withManual ("tone"); }
    inline Tip echoSync()       { return titled ("Sync", "Lock the echo time to the song tempo, as a note value.")
                                         .withState (Tip::State::button)
                                         .withContext ("Turning Sync off goes back to the echo time the knob is set to.").withManual ("echoSync"); }
    inline Tip freeze()         { return titled ("Freeze", "Hold the current tail forever and play over it. Click again to release it.")
                                         .withState (Tip::State::button).withManual ("freeze"); }
    inline Tip freezeMomentary() { return titled ("Freeze", "Hold the current tail while you hold this key, and play over it.").withTag (momentaryTag).withManual ("freeze"); }
    inline Tip mix()            { return titled ("Mix", "How much reverb. Up to 50 %, only the reverb gets louder; past 50 %, "
                                                        "your dry sound fades out.").withManual ("mix"); }
    inline Tip output()         { return titled ("Output", "Output level.").withManual ("output"); }
    inline Tip duck()           { return titled ("Duck", "Turns the reverb down while you play and lets it bloom when you stop, "
                                                         "so it doesn't crowd you.")
                                         .withState (Tip::State::button).withManual ("duck"); }
    inline Tip wet()            { return titled ("Wet", "Reverb only, no dry signal, whatever Mix is set to. Use it when Cerulean is on a send.")
                                         .withState (Tip::State::button).withManual ("wetOnly"); }
    inline Tip tailDisplay()    { return titled ("Tail display", "The shape of your reverb: the pre-delay gap, the early reflections, "
                                                                 "and how the lows, mids and highs die away.")
                                         .withContext ("The live reverb level runs across it.").withManual ("tailDisplay"); }
    inline Tip tailGraph()      { return titled ("Tail graph", "How long the lows, mids and highs ring.")
                                         .withContext ("The solid handle sets Decay, the open one Pre-delay.")
                                         .withDragGestures().withManual ("tailGraph"); }
    inline Tip meters()         { return titled ("Meters", "Input, reverb and output levels, and how far Duck is turning the reverb down.")
                                         .withContext ("Click to reset the peaks.").withManual ("meters"); }

    inline Tip advanced()       { return titled ("Advanced", "More controls: low end, diffusion, width, input filters, Duck settings, tempo, "
                                                             "Freeze and Trails.").withManual ("advanced"); }
    inline Tip lowEnd()         { return titled ("Low End", "How long the lows ring compared with the mids. Up for a warmer, bigger tail; "
                                                            "down for a tighter, clearer one.").withManual ("lowEnd"); }
    inline Tip diffusion()      { return titled ("Diffusion", "How fast the reverb thickens from separate echoes into a smooth wash. "
                                                              "Turn it down for more definition on drums.").withManual ("diffusion"); }
    inline Tip modRate()        { return titled ("Mod Rate", "How fast the tail moves, relative to the algorithm's own speed.").withManual ("modRate"); }
    inline Tip width()          { return titled ("Width", "Stereo width of the reverb, from mono to wider than natural.").withManual ("width"); }
    inline Tip lowCut()         { return titled ("Low Cut", "Cut bass before it reaches the reverb, to keep mud out of the tail. "
                                                            "All the way left is off.")
                                         .withContext ("Your dry sound is untouched.").withManual ("inLowCut"); }
    inline Tip highCut()        { return titled ("High Cut", "Cut highs before they reach the reverb, to keep pick noise and fizz out of the tail. "
                                                             "All the way right is off.")
                                         .withContext ("Your dry sound is untouched.").withManual ("inHighCut"); }
    inline Tip duckAmount()     { return titled ("Amount", "How far the reverb drops while you play.").withTag ("Duck").withManual ("duckAmount"); }
    inline Tip duckThreshold()  { return titled ("Threshold", "How loud you play before the reverb drops.").withTag ("Duck").withManual ("duckThreshold"); }
    inline Tip duckRelease()    { return titled ("Release", "How quickly the reverb blooms back when you stop.").withTag ("Duck").withManual ("duckRelease"); }
    inline Tip bpm()            { return titled ("Tempo", "The tempo for synced settings when the host doesn't send one, as in the Standalone app.")
                                         .withContext ("While the host sends a tempo, it shows that.").withManual ("bpm"); }
    inline Tip freezeMode()     { return titled ("Mode", "How the Freeze key works.")
                                         .withTag ("Freeze")
                                         .withChoice ("Latch", "Click Freeze on, click again for off.")
                                         .withChoice ("Momentary", "Frozen only while you hold the key.").withManual ("freezeMode"); }
    inline Tip latch()          { return titled ("Latch", "Click Freeze on, click again for off.").withTag ("Freeze mode").withManual ("freezeMode"); }
    inline Tip momentary()      { return titled ("Hold", "Frozen only while you hold the key.").withTag ("Freeze mode").withManual ("freezeMode"); }
    inline Tip layer()          { return titled ("Layer", "While frozen, what you play adds to the held sound, so you can build a chord note by note.")
                                         .withState (Tip::State::button)
                                         .withContext ("Older layers make room for new ones.").withManual ("freezeLayer"); }
    inline Tip trails()         { return titled ("Trails", "Let the old tail ring out when you bypass or change algorithm or preset. "
                                                           "Off cuts it right away.")
                                         .withState (Tip::State::button).withManual ("trails"); }

    inline Tip bypass()         { return titled ("Bypass", "Bypass the reverb.")
                                         .withState (Tip::State::button)
                                         .withContext ("With Trails on, the tail rings out naturally.").withManual ("bypass"); }
    inline Tip settings()       { return titled ("Settings", "Mix lock, Start Wet and window size.").withManual ("settings"); }
    inline Tip mixLockOff()     { return titled ("Mix lock", "Keep Mix and Wet as they are when you change presets or switch A/B.")
                                         .withState (Tip::State::button)
                                         .withContext ("Useful on a send.").withManual ("mixLock"); }
    inline Tip mixLockOn()      { return titled ("Mix lock", "Mix and Wet are locked: presets and A/B won't change them. Click to unlock.")
                                         .withState (Tip::State::button).withManual ("mixLock"); }
}
