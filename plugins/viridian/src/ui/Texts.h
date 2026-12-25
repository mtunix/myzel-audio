#pragma once

#include "common/ui/Tip.h"

/**
    Tooltips, one tip per control for both views (common/DESIGN.md, Tooltips); a view adds the
    gestures it offers. The slot controls' tips follow the model and are SlotFace's.
*/
namespace viridian::ui::tips
{
    using myzel::ui::Tip;
    using Gesture = Tip::Gesture;

    /** The panel's knob drag: Drag, Shift for fine, double-click resets. */
    inline Tip panelDrag (const Tip& t) { return t.withDragGestures(); }

    /** A panel knob with a detent: where it catches, and the double-click. */
    inline Tip catchesAt (const Tip& t, const char* where) { return t.withGesture (Gesture::catches, where).withGesture (Gesture::reset); }

    inline constexpr auto catchesAt0dB = "0 dB";

    inline Tip titled (const char* title, const char* text) { return Tip (text).withTitle (title); }

    inline Tip drive()          { return titled ("Drive", "How hard the signal hits the circuit: more colour from the amps, coils and transformers. "
                                                          "With Auto Gain on the level stays; off, it gets louder too.")
                                         .withContext ("At 0 dB, 0 dBFS meets the circuit at +18 dBu.").withManual ("drive"); }
    inline Tip autoGain()       { return titled ("Auto Gain", "Takes Drive's level back off after the circuit, so you judge the colour, not the loudness.")
                                         .withState (Tip::State::button)
                                         .withContext ("Turn it off to let Drive get louder; Output trims.").withManual ("autoGain"); }
    inline Tip output()         { return titled ("Output", "Output level.").withManual ("output"); }
    inline Tip stereo()         { return titled ("Stereo", "Which part of the sound the EQ curve works on. The circuit's amps stay on left and right.")
                                         .withChoice ("Stereo", "Both sides alike.")
                                         .withChoice ("Mid", "Only what both sides share: the centre.")
                                         .withChoice ("Side", "Only what differs between them: the width.").withManual ("stereo"); }
    inline Tip eqIn()           { return titled ("EQ In", "Takes the EQ curve out and leaves the circuit's amps and transformers in, "
                                                          "as the switch on the hardware does.")
                                         .withState (Tip::State::button)
                                         .withContext ("Bypass takes the whole plugin out.").withManual ("eqIn"); }

    inline Tip advanced()       { return titled ("Advanced", "More controls: Tolerance, Noise and the analyser.").withManual ("advanced"); }
    inline Tip tolerance()      { return titled ("Tolerance", "How far the parts of the left and the right channel stray from their printed values, "
                                                              "as in two real units.")
                                         .withContext ("At 0 both channels match exactly.").withManual ("tolerance"); }
    inline Tip noise()          { return titled ("Noise", "The circuit's own hiss and hum. 0 is silent; 100 % is as noisy as the real thing.").withManual ("noise"); }

    inline Tip analyserMode()   { return titled ("Analyser", "The spectrum behind the curve.")
                                         .withChoice ("Off", "The curve alone.")
                                         .withChoice ("Post", "What leaves the EQ.")
                                         .withChoice ("Pre + Post", "What comes in as a line, what leaves as an area.")
                                         .withContext ("It leans up 4.5 dB an octave, so a balanced mix looks level. It shows the centre, or the sides while Stereo is on Side.").withManual ("analyser"); }
    inline Tip analyserSpeed()  { return titled ("Analyser speed", "How quickly the spectrum follows the sound.").withManual ("analyser"); }

    inline Tip curveWindow()    { return titled ("Curve", "What the EQ does to the sound: the circuit's exact response with each band behind it, "
                                                          "over the live spectrum.")
                                         .withContext ("Point at it to read a frequency.").withManual ("curve"); }
    inline Tip curveGraph()     { return titled ("Curve", "What the EQ does to the sound. Drag a node: sideways for the frequency, up and down for the gain.")
                                         .withContext ("Shift drags finely, the wheel turns the band's third knob (Q; Atten and Bandwidth on Passive), a double-click takes the band out. "
                                                       "On a stepped model the nodes land on the switch's positions.").withManual ("curve"); }
    inline Tip meters()         { return titled ("Meters", "Input and output levels.").withContext ("Click to reset the peaks.").withManual ("meters"); }

    inline Tip bypass()         { return titled ("Bypass", "Takes the whole plugin out: the curve, the amps and the transformers.")
                                         .withState (Tip::State::button).withManual ("bypass"); }
    inline Tip settings()       { return titled ("Settings", "Window size.").withManual ("settings"); }
}
