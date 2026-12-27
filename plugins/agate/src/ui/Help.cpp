#include "ui/Help.h"

#include "plugin/Parameters.h"

#include <algorithm>

namespace agate::ui
{

namespace
{
    std::vector<const HelpTable*>& registry()
    {
        static std::vector<const HelpTable*> tables;
        return tables;
    }
}

HelpTable::HelpTable (const char* owner, std::initializer_list<HelpEntry> entries) : name (owner), list (entries)
{
    registry().push_back (this);
}

HelpTable::~HelpTable()
{
    auto& r = registry();
    r.erase (std::remove (r.begin(), r.end(), this), r.end());
}

const std::vector<const HelpTable*>& helpTables() { return registry(); }

HelpText helpFor (const juce::String& id)
{
    for (const auto* table : registry())
        for (const auto& e : table->entries())
            if (id == e.id)
                return { juce::String::fromUTF8 (e.title), juce::String::fromUTF8 (e.text), id };
    return {};
}

juce::StringArray helpIds()
{
    juce::StringArray ids;
    for (const auto* table : registry())
        for (const auto& e : table->entries())
            ids.addIfNotAlreadyThere (e.id);
    return ids;
}

juce::StringArray duplicateHelpIds()
{
    juce::StringArray seen, twice;
    for (const auto* table : registry())
        for (const auto& e : table->entries())
            if (seen.contains (e.id))
                twice.addIfNotAlreadyThere (e.id);
            else
                seen.add (e.id);
    return twice;
}

// One sentence each: what the control does to the sound or the instrument, then how to act on it (src/ui/DESIGN.md,
// Help texts). The views' and the sidebar's tables are in their own folders.
static const HelpTable editorHelp { "editor", {
    { "preset",          "Instrument", "Click to open, save or rename instruments; a dot means unsaved changes." },
    { "presetPrev",      "Previous instrument", "Opens the instrument before this one in its folder." },
    { "presetNext",      "Next instrument", "Opens the next instrument in its folder." },
    { "ab",              "A/B", "Switch between two instruments to compare them; right-click to copy the one you hear to the other; a session embeds the samples of the one you hear only." },
    { "undo",            "Undo", "Takes back the last edit, a knob's or the instrument's, in the order you made them (Ctrl/Cmd+Z)." },
    { "redo",            "Redo", "Does the undone edit again (Ctrl/Cmd+Shift+Z)." },
    { "voices",          "Voices and memory", "Voices playing out of the instrument's limit, and the memory its samples take now." },
    { "settings",        "Settings", "Theme, window size and help." },

    { "viewTabs",        "View", "Quick plays one sound, Map lays the zones over the keys and velocities, Wave edits a zone's audio and Mod the matrix and envelopes." },
    { "crumbInstrument", "Instrument", "Click to edit the whole instrument in the control bar." },
    { "crumbGroup",      "Group", "The group in focus; click to edit it in the control bar." },
    { "crumbZone",       "Zone", "The zone in focus; click to edit it in the control bar." },
    { "zoom",            "Zoom", "How much of the view shows; choose a range or the whole." },
    { "snap",            "Snap", "Drags land on keys, zero crossings and grid lines while it is on." },
    { "sidebar",         "Sidebar", "Shows or hides the panel on the right: the groups, the browser or the view's inspector." },
    { "keyboard",        "Keyboard", "Click a key to play it, lower on the key for a louder note; lit keys are playing, key switches are orange and the bar marks the instrument's range." },

    { "editAt",          "Edit at", "Chooses what the control bar edits: the whole instrument, the selected groups or the selected zones." },
    { "scopeChip",       "In focus", "The group or zone the control bar edits now; several selected move together." },
    { params::tune,      "Tune", "Transposes the whole instrument, in semitones and cents." },
    { params::glide,     "Glide", "How long a note slides from the last one's pitch; Off plays each note at its own pitch." },
    { "zoneRoot",        "Root key", "The key at which the zone plays at its recorded pitch; type a note or drag." },
    { "zoneFine",        "Fine", "Tunes the zone up or down in cents, to match its neighbours." },
    { "filterSelect",    "Filter", "Chooses which of the two filters the control bar shows." },
    { "filterType",      "Filter type", "The filter's kind for the whole instrument: off, low-pass, band-pass, high-pass, notch, peak or ladder." },
    { params::filter1Cutoff,    "Cutoff", "Where Filter 1 starts to cut, for the whole instrument; groups and zones add their offsets." },
    { params::filter1Resonance, "Resonance", "How much Filter 1 rings at its cutoff." },
    { params::filter2Cutoff,    "Cutoff", "Where Filter 2 starts to cut, for the whole instrument; groups and zones add their offsets." },
    { params::filter2Resonance, "Resonance", "How much Filter 2 rings at its cutoff." },
    { "drive",           "Drive", "Saturates each voice before the filters; 0 leaves the sound clean." },
    { "offsetCutoff",    "Cutoff offset", "Moves the cutoff of the selection up or down in semitones, on top of the instrument's." },
    { "offsetResonance", "Resonance offset", "Adds to or takes from the instrument's resonance for the selection." },
    { "offsetDrive",     "Drive offset", "Adds to or takes from the instrument's drive for the selection." },
    { "ampEnvelope",     "Amp envelope", "The level of each note over time: attack, decay, sustain and release, with the selection's offsets." },
    { params::ampAttack,  "Attack", "How long a note takes to reach full level." },
    { params::ampDecay,   "Decay", "How long a held note takes to fall to the sustain level." },
    { params::ampSustain, "Sustain", "The level a held note stays at after its decay." },
    { params::ampRelease, "Release", "How long a note takes to fade after its key is let go." },
    { "offsetAttack",    "Attack offset", "Adds to or takes from the instrument's attack for the selection, in seconds." },
    { "offsetDecay",     "Decay offset", "Adds to or takes from the instrument's decay for the selection, in seconds." },
    { "offsetSustain",   "Sustain offset", "Adds to or takes from the instrument's sustain level for the selection." },
    { "offsetRelease",   "Release offset", "Adds to or takes from the instrument's release for the selection, in seconds." },
    { params::macro1,    "Macro 1", "A control the matrix routes to any target; automate it to move them together." },
    { params::macro2,    "Macro 2", "A control the matrix routes to any target; automate it to move them together." },
    { params::macro3,    "Macro 3", "A control the matrix routes to any target; automate it to move them together." },
    { params::macro4,    "Macro 4", "A control the matrix routes to any target; automate it to move them together." },
    { params::macro5,    "Macro 5", "A control the matrix routes to any target; automate it to move them together." },
    { params::macro6,    "Macro 6", "A control the matrix routes to any target; automate it to move them together." },
    { params::macro7,    "Macro 7", "A control the matrix routes to any target; automate it to move them together." },
    { params::macro8,    "Macro 8", "A control the matrix routes to any target; automate it to move them together." },
    { "more",            "More", "Shows or hides the Advanced row: level, pan, polyphony, voice mode, quality, preload, output and MPE." },

    { params::volume,    "Volume", "The instrument's output level on every output." },
    { params::pan,       "Pan", "Moves every voice left or right." },
    { "groupLevel",      "Level", "The selected groups' level, before the instrument's volume." },
    { "groupPan",        "Pan", "Moves the selected groups' voices left or right." },
    { "zoneLevel",       "Level", "The selected zones' level, before their group's." },
    { "zonePan",         "Pan", "Moves the selected zones' voices left or right." },
    { "polyphony",       "Polyphony", "How many voices the instrument plays at once before it takes one, released and quiet voices first." },
    { params::polyMode,  "Voice mode", "Poly plays chords, Mono one note at a time, Legato glides between held notes without a new attack." },
    { params::quality,   "Quality", "How cleanly samples are pitched: Draft costs least, High most; offline renders always use the best." },
    { "preload",         "Preload", "How much of each sample is held in memory before it streams from disk; more is safer on slow disks." },
    { "output",          "Output", "Which of the nine stereo outputs the selection plays through; an output the host has off plays through Main." },
    { "mpe",             "MPE", "Expressive controllers that send each note on its own channel: the zone they use, or off." },
} };

} // namespace agate::ui
