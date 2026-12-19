#include "ui/Help.h"

namespace agate::ui
{

static const HelpTable waveHelp { "wave", {
    { "waveDisplay", "Waveform", "The zone's audio: drag a marker, Ctrl or Cmd with the wheel zooms, the wheel scrolls, and Up, Down, Left and Right move a marker from the keys." },
    { "waveRelink", "Relink", "Searches your folders for the zone's missing sample, by name and by content, and fixes every zone that uses it." },
    { "waveStart", "Start", "Drag to where the zone starts playing; with Snap on it lands on the nearest zero crossing, Shift moves it finely and Alt skips the snap." },
    { "waveEnd", "End", "Drag to where the zone stops playing; with Snap on it lands on the nearest zero crossing, Shift moves it finely and Alt skips the snap." },
    { "waveFadeIn", "Fade in", "Drag the handle to set how long the zone fades in from its start." },
    { "waveFadeOut", "Fade out", "Drag the handle to set how long the zone fades out before its end." },
    { "waveLoopStart", "Loop start", "Drag to move where the loop starts; with Snap on it lands on the nearest zero crossing, and Shift moves it finely." },
    { "waveLoopEnd", "Loop end", "Drag to move where the loop ends; with Snap on it lands on the nearest zero crossing, and Shift moves it finely." },
    { "waveCrossfadeHandle", "Loop crossfade", "Drag the handle to set how long the loop's end fades into the audio before its start." },
    { "waveLoopChip", "Loop", "Drag the chip to move the whole loop, its length kept." },
    { "waveAnchor", "Anchor", "Drag the triangle to the beat point Follow tempo lines up with the host's beat." },
    { "waveSeam", "Loop seam", "The loop's end over its start, so a step or a jump at the seam shows before you hear it." },
    { "waveCandidates", "Auto-loop candidates", "The loops Auto-loop found, best first: click one, or choose with Up and Down and press Return, to loop on it." },
    { "waveRoot", "Root key", "The key at which the zone plays its audio at its own pitch." },
    { "waveTune", "Tune", "Fine tuning of the zone in cents." },
    { "waveKeyLo", "Lowest key", "The lowest key the zone plays on." },
    { "waveKeyHi", "Highest key", "The highest key the zone plays on." },
    { "waveVelLo", "Lowest velocity", "The softest velocity the zone plays at." },
    { "waveVelHi", "Highest velocity", "The hardest velocity the zone plays at." },
    { "waveLevel", "Zone level", "The zone's level in decibels, on top of its group's." },
    { "wavePan", "Zone pan", "Where the zone sits between left and right, on top of its group's pan." },
    { "waveOutput", "Zone output", "The output the zone plays on, or its group's." },
    { "waveOneShot", "One shot", "Plays the zone from start to end whatever the key does, without its loop." },
    { "waveLoopMode", "Loop", "How the zone loops while the key is held: not at all, forward, back and forth, or backwards." },
    { "waveCrossfade", "Crossfade", "How long the loop's end fades into the audio before its start, which smooths the seam." },
    { "waveCrossfadeShape", "Crossfade shape", "The crossfade's curve: equal gain for alike material, equal power for unrelated, correlated as Auto-loop measured it." },
    { "wavePlayToEnd", "Play to end on release", "After the key is let go, the zone leaves its loop and plays on to its end." },
    { "waveSnap", "Snap to zero crossings", "Dragged starts, ends and loop points land on the nearest zero crossing, the same as Snap in the toolbar." },
    { "waveFlex", "Flex", "Keeps the zone at its own speed at every key, or at the host's tempo with Follow tempo." },
    { "waveFlexType", "Flex type", "Rhythmic keeps attacks tight; Tonal suits sustained notes and chords." },
    { "waveFollowTempo", "Follow tempo", "Plays the zone at the host's tempo, its anchor on the beat." },
    { "waveSpeed", "Speed", "Plays the zone at half, the same or double its speed under Flex." },
    { "waveAutoLoop", "Auto-loop", "Finds a loop in the zone's sustain; pressed again it takes the next candidate." },
    { "waveCrop", "Crop", "Cuts the zone to its audible part with short fades, or writes that part as a new file the zone then plays." },
    { "waveNormalise", "Normalise", "Sets the zone's level so it plays at the instrument's target loudness." },
    { "waveFindRoot", "Find root key", "Sets the root key and tuning from the file's header, its name or its pitch, in that order." },
} };

} // namespace agate::ui
