#pragma once

#include "ui/DisplayScales.h"
#include "ui/Theme.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

/** What the two sidebars' parts (DisplayParts, BlocksSidebar) and the block view share. */
namespace halite::ui::parts
{

inline constexpr float inset = 14.0f;

inline juce::Font caps (const Fonts& fonts, float px)
{
    return fonts.sansMedium (px).withExtraKerningFactor (0.08f);
}

/** An em dash: nothing to show. */
inline juce::String dash() { return juce::String (juce::CharPointer_UTF8 ("\xe2\x80\x94")); }

/** A read-only text for screen readers (totals, a histogram, a list's marked row). */
class TextValue final : public juce::AccessibilityTextValueInterface
{
public:
    explicit TextValue (std::function<juce::String()> f) : read (std::move (f)) {}

    bool isReadOnly() const override { return true; }
    juce::String getCurrentValueAsString() const override { return read(); }
    void setValueAsString (const juce::String&) override {}

private:
    std::function<juce::String()> read;
};

inline std::unique_ptr<juce::AccessibilityHandler> textHandler (juce::Component& c, juce::AccessibilityRole role, std::function<juce::String()> value,
                                                                juce::AccessibilityActions actions = {})
{
    return std::make_unique<juce::AccessibilityHandler> (c, role, std::move (actions),
                                                         juce::AccessibilityHandler::Interfaces { std::make_unique<TextValue> (std::move (value)) });
}

/** "+9.4 dB" over the voice in Voice, "−23.1 dBFS" in Allround. */
inline juce::String levelText (float db, Detection d)
{
    return scales::signedDb (db) + (d == Detection::voice ? " dB" : " dBFS");
}

/** A histogram of ess levels over a dB axis: the bars, those over the threshold in the accent, the threshold across them,
    the baseline. `bars` has `count` of them, scaled to the tallest but to five at least. */
void drawPeakBars (juce::Graphics&, juce::Rectangle<float> area, const int* bars, int count, juce::Range<float> axis, float threshold);

/** The axis's ends and middle under it. */
void drawPeakAxis (juce::Graphics&, const Fonts&, juce::Rectangle<float> area, juce::Range<float> axis);

} // namespace halite::ui::parts
