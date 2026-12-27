#include "ui/Help.h"

namespace agate::ui
{

// The sidebar's controls (src/ui/DESIGN.md, Sidebar): Groups and Browser.
static const HelpTable sidebarHelp { "sidebar", {
    { "sidebarMode", "Sidebar", "Groups lists the groups, their rules and their zones; Browser finds files to preview, load or send to a drop target." },
    { "sidebarResize", "Sidebar width", "Drag to widen or narrow the Groups sidebar." },
    { "sidebarAddGroup", "Add group", "Adds an empty group after the selected one." },
    { "sidebarGroups", "Groups", "Click to select, Shift or Ctrl to select more; Delete removes, Ctrl+D duplicates and Return renames them." },
    { "sidebarGroupNumber", "Group", "The group's number and colour, as the map draws its zones." },
    { "sidebarGroupName", "Group name", "Double-click to rename the group; right-click for add, duplicate, rename and delete." },
    { "sidebarGroupKeys", "Group keys", "The keys the group's zones cover; drag up or down to move every zone of the selected groups along the keyboard." },
    { "sidebarGroupVelocity", "Group velocities", "The velocities the group's zones cover; drag up or down to move the selected groups' velocity ranges." },
    { "sidebarGroupMute", "Mute", "Silences the group, or every selected group if it is one of them." },
    { "sidebarGroupSolo", "Solo", "Plays only the soloed groups, this one or every selected group if it is one of them." },
    { "sidebarGroupTitle", "Rules", "The rules decide when the group plays; a change applies to every selected group." },
    { "sidebarAddRule", "Add rule", "Adds a key switch, a round robin, a controller range or a choke to the selected groups." },
    { "sidebarRuleTrigger", "Trigger", "Plays the group at the note-on, at its release, only on the first note of a phrase or only on a legato note." },
    { "sidebarRuleKeySwitch", "Key switch", "Plays the group while the last key-switch key pressed, a held key or the previous note is in this range." },
    { "sidebarRuleCc", "Controller range", "Plays the group while the controller's value is inside this range." },
    { "sidebarRuleRoundRobin", "Round robin", "Takes turns with the other groups of its chain, one per note, in order or at random." },
    { "sidebarRuleChoke", "Choke", "A note in this group's class stops the groups it chokes, and notes in the classes it is stopped by stop it." },
    { "sidebarRuleVoices", "Voice limit", "The most voices the group plays at once; beyond it, it steals its own oldest or quietest." },
    { "sidebarRuleOutput", "Output", "The stereo output the group plays through: Main or Out 2 to Out 9." },
    { "sidebarRuleCrossfade", "Crossfade", "How overlapping zones fade into each other, and what moves between them: velocity, a controller or a macro." },
    { "sidebarZones", "Zones", "The selected groups' zones; click to select, Shift or Ctrl to select more, Delete removes them." },
    { "sidebarZoneName", "Zone", "Double-click to play the zone at its root key." },
    { "sidebarZoneRoot", "Root key", "The key that plays the sample at its own pitch; drag up or down to move the selected zones' roots together." },
    { "sidebarZoneKeys", "Zone keys", "The zone's key range; drag up or down to move the selected zones along the keyboard, roots and all." },
    { "sidebarZoneVelocity", "Zone velocities", "The zone's velocity range; drag up or down to move the selected zones' ranges together." },

    { "sidebarAddPlace", "Add place", "Adds the folder shown now to your places, or asks for one." },
    { "sidebarSearch", "Search", "Searches your places by name, type (wav, sfz, instrument) and root key (C3, F#2)." },
    { "sidebarPlaces", "Places", "Your folders, the factory pack and the files you used lately; right-click a folder to remove it." },
    { "sidebarUp", "Up", "Opens the folder above this one." },
    { "sidebarFiles", "Files", "Click to preview, Shift or Ctrl to select more, Return or a double-click to load, or drag onto the map." },
    { "sidebarFileType", "Type", "What the file is: audio (WAV, AIFF, FLAC, OGG) or an instrument (AGATE, PACK, SFZ, SF2, DS, MULTI)." },
    { "sidebarFileRoot", "Root", "The root key from the file's header, its name or its analysis; the info line says which." },
    { "sidebarFileLength", "Length", "How long the audio file plays." },
    { "sidebarPreview", "Preview", "Plays the selected file on its own voice through Main, outside the polyphony, or stops it." },
    { "sidebarPreviewLevel", "Preview level", "How loud previews play, whatever the instrument's volume." },
    { "sidebarAutoPreview", "Auto-preview", "Plays each file as you select it." },
    { "sidebarHostTempo", "At host tempo", "Plays a file that has a tempo at the host's tempo, through Flex." },
    { "sidebarLastKey", "At last key", "Plays the preview at the key you last played instead of its own pitch." },
    { "sidebarInfo", "Info", "The file's length, rate, bit depth and channels, and where its root key and tempo come from." },
    { "sidebarAddToGroup", "Add to group", "Adds the selected audio files to the selected group at their detected root keys." },
    { "sidebarSendTo", "Send to", "Maps the selected files through a drop target, with the same analysis as dropping them on the map." },
} };

} // namespace agate::ui
