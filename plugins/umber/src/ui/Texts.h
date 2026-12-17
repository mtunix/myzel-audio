#pragma once

#include "common/ui/Tip.h"

namespace umber::ui
{

/** What a circuit (model) sounds like and what it is good on (the studio view's note). */
juce::String circuitDescription (int model);

/** A word or two on a circuit (the studio view's circuit list). */
juce::String circuitTagline (int model);

/** A circuit key's and the studio row's tip: the note's sound, tagged Circuit, and what it is good on as tags. */
myzel::ui::Tip circuitTip (int model);

/**
    Tooltips, one tip per control for both views (common/DESIGN.md, Tooltips); a view adds the
    gestures only it offers (the panel's detents, `catchesAt`).
*/
namespace tips
{
    using myzel::ui::Tip;
    using Gesture = Tip::Gesture;

    inline constexpr auto circuitTag = "Circuit";
    inline constexpr auto midSideTag = "Stereo M/S";   // the drives that only M/S has

    // Where the panel's knobs catch (the studio's sliders do not).
    inline constexpr auto catchesAtFlat = "Flat";
    inline constexpr auto catchesAt0dB  = "0 dB";
    inline constexpr auto catchesAt0    = "0";

    /** A panel knob with a detent: where it catches, and the double-click. */
    inline Tip catchesAt (const Tip& t, const char* where) { return t.withGesture (Gesture::catches, where).withGesture (Gesture::reset); }

    inline Tip titled (const char* title, const char* text) { return Tip (text).withTitle (title); }

    inline Tip drive()      { return titled ("Drive", "How hard you push the circuit. Around 3 is subtle, 6 obvious, 10 heavy.").withDragGestures().withManual ("drive"); }
    inline Tip midDrive()   { return titled ("Mid drive", "How hard you push the centre; it drives the sides too, adjusted by Side.")
                                     .withTag (midSideTag)
                                     .withDragGestures().withManual ("drive"); }
    inline Tip sideDrive()  { return titled ("Side drive", "An offset from Drive in dB: drive the sides harder than the centre for a denser, "
                                                           "wider image, or softer to keep them clean.")
                                     .withTag (midSideTag)
                                     .withContext ("0 drives both the same, and a double-click returns there.").withManual ("sideDrive"); }
    inline Tip slam()       { return titled ("Slam", "20 dB more drive, for destruction.").withState (Tip::State::button).withManual ("slam"); }
    inline Tip stereo()     { return titled ("Stereo", "What gets saturated.")
                                     .withChoice ("L/R", "Everything.")
                                     .withChoice ("Mid", "Only the centre; the image stays steady.")
                                     .withChoice ("Side", "Only the sides, for width.")
                                     .withChoice ("M/S", "Both, each with its own drive.").withManual ("stereoMode"); }
    inline Tip emphasis()   { return titled ("Emphasis", "Choose what saturates first, without changing the tone.")
                                     .withContext ("Highs: bite without muddy lows. Lows: a thick bottom with a clean top.").withManual ("emphasis"); }
    inline Tip bias()       { return titled ("Bias", "Like the bias trim on real hardware: changes the harmonics and how early it clips.")
                                     .withContext ("Each circuit reacts differently; 0 is the circuit as designed.").withManual ("bias"); }
    inline Tip lowCut()     { return titled ("Low Cut", "Cut lows before the circuit, so they don't drive it.").withManual ("lowCut"); }
    inline Tip weight()     { return titled ("Weight", "Add a resonant bump at the Low Cut frequency.")
                                     .withState (Tip::State::button)
                                     .withContext ("Only works with Low Cut on.").withManual ("weight"); }
    inline Tip highCut()    { return titled ("High Cut", "Cut highs after the circuit, to tame fizz.").withManual ("highCut"); }
    inline Tip tone()       { return titled ("Tone", "A gentle tilt after the circuit, darker or brighter.").withManual ("tone"); }
    inline Tip mix()        { return titled ("Mix", "Blend clean and saturated, for parallel saturation. No phasing at any setting.").withManual ("mix"); }
    inline Tip output()     { return titled ("Output", "Output level.").withManual ("output"); }
    inline Tip autoGain()   { return titled ("Auto", "Keeps the loudness steady as you drive, so you judge the colour, not the level.")
                                     .withState (Tip::State::button)
                                     .withContext ("Turn it off to let it get louder.").withManual ("autoGain"); }
    inline Tip delta()      { return titled ("Delta", "Hear only what the circuit adds.")
                                     .withState (Tip::State::button)
                                     .withContext ("Handy for setting Drive and Bias by ear.").withManual ("delta"); }
    inline Tip meter()      { return titled ("VU meter", "The output level, or the level hitting the circuit.")
                                     .withContext ("Click to switch between them.").withManual ("vuMeter"); }
    inline Tip meters()     { return titled ("Meters", "Input, the level hitting the circuit, and output.")
                                     .withContext ("Click to reset the peaks.").withManual ("meters"); }

    inline Tip bypass()     { return titled ("Bypass", "Bypass the saturation.")
                                     .withState (Tip::State::button)
                                     .withContext ("With Auto on, the comparison is level-matched.").withManual ("bypass"); }
    inline Tip settings()   { return titled ("Settings", "Oversampling quality, Mix lock and window size.").withManual ("settings"); }
    inline Tip mixLockOff() { return titled ("Mix lock", "Keep Mix where it is when you change presets or switch A/B.")
                                     .withState (Tip::State::button).withManual ("mixLock"); }
    inline Tip mixLockOn()  { return titled ("Mix lock", "Mix is locked: presets and A/B won't change it. Click to unlock.")
                                     .withState (Tip::State::button).withManual ("mixLock"); }
}

} // namespace umber::ui
