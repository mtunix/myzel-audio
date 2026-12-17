#pragma once

#include "common/ui/Tip.h"

/**
    Tooltips (common/DESIGN.md, Tooltips): the header's soft keys and preset name, the seed line,
    the strip's pills and the padlock after MIX. The display's pages explain themselves on the
    glass (the seed line's read-outs, the module page's caption) and carry none.
*/
namespace inkcap::ui::tips
{
    using myzel::ui::Tip;

    // The seed line's clock, as it reads: sync or free.
    inline constexpr auto syncTag = "Sync";
    inline constexpr auto freeTag = "Free";

    inline Tip titled (const char* title, const char* text) { return Tip (text).withTitle (title); }

    /** The seed line's: tagged with its clock, which the context explains. */
    inline Tip seed (bool followingHost)
    {
        return titled ("Seed", "The seed behind the chaos: the same seed gives the same glitches. "
                               "Click for the seed menu: copy, paste, type a word or go back to an earlier seed.")
            .withTag (followingHost ? syncTag : freeTag)
            .withContext (followingHost ? "Inkcap follows your song position, so the glitches land on the same bars every play."
                                        : "The transport is stopped, or this is the Standalone, so the grid runs on its own.")
            .withManual ("seed");
    }

    inline Tip preset()     { return titled ("Preset", "Click to browse presets.").withManual ("preset"); }
    inline Tip presets()    { return titled ("Presets", "Browse, save and manage presets.").withManual ("presets"); }
    inline Tip ab()         { return titled ("A/B", "Switch between two settings to compare them.")
                                     .withContext ("Right-click to copy this one to the other.").withManual ("ab"); }
    inline Tip undo()       { return titled ("Undo", "Undo the last change.").withContext ("Right-click to redo.").withManual ("undo"); }
    inline Tip bypass()     { return titled ("Bypass", "Hear your dry sound, kept in time.").withState (Tip::State::button).withManual ("bypass"); }
    inline Tip settings()   { return titled ("Settings", "Loudness match, tempo, locks, the seed menu and window size.").withManual ("settings"); }

    inline Tip lock()       { return titled ("Lock", "Keep this seed when you change presets or switch A/B.").withState (Tip::State::button).withManual ("lock"); }
    inline Tip reroll()     { return titled ("Reroll", "Roll a new seed: different glitches and wobble, with the same settings.")
                                     .withContext ("Earlier seeds stay in the seed menu.").withManual ("reroll"); }
    inline Tip mixLockOff() { return titled ("Mix lock", "Keep Mix where it is when you change presets or switch A/B.")
                                     .withState (Tip::State::button)
                                     .withContext ("Useful on a send.").withManual ("mixLock"); }
    inline Tip mixLockOn()  { return titled ("Mix lock", "Mix is locked: presets and A/B won't change it.")
                                     .withState (Tip::State::button)
                                     .withContext ("Click to unlock.").withManual ("mixLock"); }
}
