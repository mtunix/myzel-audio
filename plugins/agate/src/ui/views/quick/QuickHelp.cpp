#include "ui/Help.h"

namespace agate::ui
{

// Quick's controls (src/ui/DESIGN.md, Quick): a name and one sentence each.
static const HelpTable quickHelp { "quick", {
    { "quickMode", "Mode", "Classic plays the sound across the keys, One Shot plays it whole, Slice cuts it into keys, Record captures the input." },
    { "quickWave", "Waveform", "Drag a marker to move it; double-click the wave to add one, Alt-click a marker to delete it." },
    { "quickSliceBy", "Slice by", "Where the markers go: at the hits, on the beat, in equal parts, or by hand." },
    { "quickSensitivity", "Sensitivity", "Higher finds quieter hits, lower keeps only the loudest." },
    { "quickBeat", "Every", "The note value a marker falls on when slicing by beat." },
    { "quickDivisions", "Slices", "How many equal parts the sound is cut into." },
    { "quickStartKey", "Start key", "The key the first slice plays from; the others follow upwards." },
    { "quickKeys", "Keys", "Which keys the slices take: every key, the white keys or the black keys." },
    { "quickPlayback", "Playback", "Gate stops a slice when the key is released, To end plays it out." },
    { "quickSliceFadeIn", "Slice fade in", "A short fade at each slice's start, against clicks." },
    { "quickSliceFadeOut", "Slice fade out", "A short fade at each slice's end, against clicks." },
    { "quickRoot", "Root key", "The key that plays the sound at its own pitch." },
    { "quickFine", "Fine tune", "Tunes the sound in cents, a hundredth of a semitone each." },
    { "quickLoop", "Loop", "How the held sound repeats between the loop markers." },
    { "quickCrossfade", "Crossfade", "Blends the loop's end into its start so the seam does not click." },
    { "quickFadeIn", "Fade in", "How long the sound takes to rise from silence." },
    { "quickFadeOut", "Fade out", "How long the sound takes to fall to silence at its end." },
    { "quickDirection", "Direction", "Plays the sound forwards, or backwards from its end." },
    { "quickRecord", "Record", "Captures the plugin's second input into a new sound that lands in Classic." },
    { "quickRecordStart", "Start", "Now starts the take at once, Threshold waits for the input to get loud enough." },
    { "quickThreshold", "Threshold", "The input level that starts a take when Start is Threshold." },
    { "quickMaxLength", "Longest take", "A take stops by itself after this long." },
    { "quickInput", "Input", "The level arriving at the plugin's second input, with the threshold marked." },
    { "quickFlex", "Flex", "Stretches the sound in time so its speed and pitch move apart." },
    { "quickFollowTempo", "Follow tempo", "Plays the sound at the host's tempo instead of its own." },
    { "quickSpeed", "Speed", "Plays the sound at half, the same or twice its speed, without changing pitch." },
    { "quickDragMidi", "Drag MIDI", "Drag this onto a track in the host to get the slices' pattern as MIDI notes." },
    { "quickOpenInstrument", "Open as instrument", "Shows the same sound in the Map, with every zone to edit by hand." },
    { "quickLfoShape", "LFO shape", "The wave the LFO moves in." },
    { "quickLfoRate", "LFO rate", "How fast the LFO moves, in cycles a second." },
    { "quickLfoTarget", "LFO target", "What the LFO moves: pitch, the filter's cutoff, the level or the pan." },
    { "quickLfoAmount", "LFO amount", "How far the LFO moves its target, either way." },
} };

} // namespace agate::ui
