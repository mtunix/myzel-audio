#pragma once

#include <juce_core/juce_core.h>

namespace umber::ui
{

/** What a circuit (model) sounds like and what it is good on (tooltips, the studio view's note). */
juce::String circuitDescription (int model);

/** A word or two on a circuit (the studio view's circuit list). */
juce::String circuitTagline (int model);

/** Tooltips, the same in both views; `toneDetent` is the panel's only, where the knob catches. */
namespace tips
{
    inline constexpr auto drive    = "How hard you push the circuit. Around 3 is subtle, 6 obvious, 10 heavy. "
                                     "Drag, Shift-drag for fine, double-click to reset.";
    inline constexpr auto slam     = "20 dB more drive, for destruction.";
    inline constexpr auto tone     = "A gentle tilt after the circuit, darker or brighter.";
    inline constexpr auto toneDetent = "Catches at Flat.";
    inline constexpr auto lowCut   = "Cut lows before the circuit, so they don't drive it.";
    inline constexpr auto weight   = "Add a resonant bump at the Low Cut frequency. Only works with Low Cut on.";
    inline constexpr auto highCut  = "Cut highs after the circuit, to tame fizz.";
    inline constexpr auto mix      = "Blend clean and saturated, for parallel saturation. No phasing at any setting.";
    inline constexpr auto output   = "Output level.";
    inline constexpr auto autoGain = "Keeps the loudness steady as you drive, so you judge the colour, not the level. "
                                     "Turn it off to let it get louder.";
    inline constexpr auto delta    = "Hear only what the circuit adds. Handy for setting Drive and Bias by ear.";
    inline constexpr auto stereo   = "What gets saturated. L/R: everything. Mid: only the centre, so the stereo image stays steady. "
                                     "Side: only the sides, for width. M/S: both, each with its own drive.";
    inline constexpr auto midDrive = "How hard you push the centre; it drives the sides too, adjusted by Side. "
                                     "Drag, Shift-drag for fine, double-click to reset.";
    inline constexpr auto sideDrive = "An offset from Drive in dB: drive the sides harder than the centre for a denser, wider image, "
                                      "or softer to keep them clean. 0 drives both the same; double-click to reset to 0.";
    inline constexpr auto emphasis = "Choose what saturates first, without changing the tone. "
                                     "Highs: bite without muddy lows. Lows: a thick bottom with a clean top.";
    inline constexpr auto bias     = "Like the bias trim on real hardware: changes the harmonics and how early it clips. "
                                     "Each circuit reacts differently; 0 is the circuit as designed.";
}

} // namespace umber::ui
