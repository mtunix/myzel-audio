#pragma once

#include "common/ui/Theme.h"

#include <array>
#include <vector>

namespace myzel::workbench
{

/** One colour of the categorical set: the fill for areas (carrying navy text), the ink for lines, handles and text. */
struct Category
{
    juce::Colour fill, text;
};

/**
    The workbench's colours as named tokens: the Navy canvas and the lane palette every tool shares, and no colour
    of a plugin's own (common/DESIGN.md, Workbench, Lane palette). Drawing code takes every colour from here, never
    a literal (black and white shading alphas excepted).
*/
struct Tokens
{
    juce::Colour background, surface, raised, line;
    juce::Colour text, secondary;
    juce::Colour signal, signalFill;            // the waveform's peak; the spectrum's fill
    juce::Colour signalCore;                    // the waveform's RMS core, inside the peak
    juce::Colour accentFill, accentText;        // the lane's accent, amber: fills and areas; lines, arcs, handles and text
    juce::Colour secondFill, secondText;        // the second accent, burnt orange: a tool's second band or stage
    juce::Colour removedEdge;                   // the removed part's outer pixel; transparent where the fill reads alone

    juce::Colour caution;                       // Bypass only, apart from the accent
    juce::Colour lineSoft;                      // dividers inside a part
    juce::Colour canvas;                        // plots and the status line, a step under the background
    juce::Colour panel;                         // the meters and sidebars
    juce::Colour track, trackActive;            // segmented controls and tabs: the well, the chosen segment
    juce::Colour hover;                         // a control under the pointer
    juce::Colour selectedTint;                  // a selected pill or row: a wash of the accent
    juce::Colour faint;                         // inactive only (disabled text, unlit marks): no 4.5:1 claim
    juce::Colour grid, zeroLine;                // display grids, the 0 dB line
    juce::Colour onAccent;                      // text on an accent fill (value chips, the filled button)
    juce::Colour signalLine;                    // the spectrum's output line
    juce::Colour meterPeak, meterRms;           // the meters' peak and RMS bars
    juce::Colour focus;                         // keyboard focus ring: the accent's ink
    juce::Colour overlay;                       // behind a dialog or an overlay

    static constexpr int categoryCount = 6;
    std::array<Category, categoryCount> categories; // set "Stepped": what names things (groups, zones, bands), never what acts

    /** The categorical colour of the item at an index; a seventh item cycles back to the first. */
    const Category& category (int index) const noexcept
    {
        return categories[(size_t) (((index % categoryCount) + categoryCount) % categoryCount)];
    }
};

/**
    What a workbench plugin brings: its name (the wordmark, the settings file) and its version; never a colour.
    Declared here, defined once per binary in the plugin's UI sources; a folder of two plugins linked into one
    test binary (Calcite) defines one, in a source both plugins share.
*/
struct Brand
{
    juce::String name, version;
};

const Brand& brand();

enum class ThemeName
{
    dark = 0,
    light
};

/** ⚙ › Theme. Stored by name in the user settings (UserSettings), never in the session. */
enum class ThemeChoice
{
    dark = 0,
    light,
    system      // the desktop's dark mode where JUCE can read it, otherwise Light (JUCE reports no dark mode)
};

namespace theme
{
    const Tokens& tokens (ThemeName) noexcept;

    /** The theme every editor of this plugin in this process draws with now (message thread). */
    const Tokens& current() noexcept;
    ThemeName currentName() noexcept;

    /** Switches the drawing theme (message thread); also restyles the shared kit's palette. */
    void apply (ThemeName);

    /** What a choice resolves to here and now. */
    ThemeName resolve (ThemeChoice);

    juce::String toString (ThemeChoice);
    ThemeChoice choiceFromString (const juce::String&, ThemeChoice fallback);

    /** WCAG 2 contrast ratio of two opaque colours (1 … 21). */
    double contrast (juce::Colour a, juce::Colour b);

    /** A text colour over its background, as a self-test checks it. */
    struct ContrastPair
    {
        juce::String what;
        juce::Colour foreground, background;
        double minimum;
    };

    /** The lane palette's pairings over the Navy grounds, which every workbench self-test checks; a plugin lists only its own. */
    std::vector<ContrastPair> contrastPairs (const Tokens&);

    /** The categorical set's names, in its order. */
    inline constexpr std::array<const char*, Tokens::categoryCount> categoryNames { "sky", "violet", "mint", "blue", "rose", "lime" };

    /** The accent fill's strength over the part of a filled button's progress still to come. */
    inline constexpr float progressRemainderAlpha = 0.45f;
}

/** The bundled faces: Inter for labels, JetBrains Mono for values (assets/fonts). Sizes are px. */
class Fonts
{
public:
    Fonts();

    juce::Font sans (float px) const;          // Inter Regular
    juce::Font sansMedium (float px) const;
    juce::Font sansSemiBold (float px) const;
    juce::Font mono (float px) const;          // JetBrains Mono Regular
    juce::Font monoMedium (float px) const;

    juce::Typeface::Ptr defaultSans() const { return regular; }

private:
    juce::Typeface::Ptr regular, medium, semiBold, monoRegular, monoMed;

    JUCE_DECLARE_NON_COPYABLE (Fonts)
};

/** Type sizes, in px at 100 % display scale (the host's scale multiplies them; resizing never does). */
namespace type
{
    inline constexpr float wordmark = 14.0f;
    inline constexpr float preset = 12.5f;
    inline constexpr float button = 11.5f;
    inline constexpr float control = 11.0f;        // tabs, segments, fields, the status line
    inline constexpr float label = 10.5f;          // control labels, the legend
    inline constexpr float caps = 10.0f;           // part titles in tracked capitals
    inline constexpr float axis = 9.5f;
    inline constexpr float meter = 8.0f;           // the meters' labels under a narrow strip
    inline constexpr float knobLarge = 13.0f;
    inline constexpr float knobSmall = 11.0f;
    inline constexpr float total = 17.0f;
}

/** Text width in px. */
float textWidth (const juce::Font&, const juce::String&);

/** The text cut to fit a width, with an ellipsis if it had to be cut. */
juce::String fitted (const juce::String&, const juce::Font&, float width);

/** Display spelling of a read-out: a leading hyphen becomes the minus sign (U+2212). */
juce::String withMinus (const juce::String&);

} // namespace myzel::workbench
