#pragma once

#include "common/ui/Drawing.h"

#include <functional>

namespace myzel::ui
{

/**
    A gain-reduction strip on a panel: a slim LED window set into the panel beside a key, lit from
    the top down by the reduction it reads, on the studio meter's scale and conversion
    (StudioMeters::reductionDbForGain, 0 to 24 dB). While inactive (its processor off) the window
    is dimmed and unlit, as the studio meter greys out. It takes no mouse and no focus; the owner
    calls tick() from the editor's frame clock.
*/
class ReductionStrip final : public juce::Component
{
public:
    /** gain: linear, 1 = no reduction. fill: the lit colour, from the plugin's palette. */
    ReductionStrip (std::function<float()> gain, juce::Colour fill);

    /** The LED window, in the parent's coordinates; the component is the window and its rim. */
    void setSlot (juce::Rectangle<float> slotInParent);
    juce::Rectangle<float> getSlot() const noexcept { return slot; }

    /** Reads the gain while active. Repaints only when the lit length moves by a device pixel
        (at the scale last painted) or active changes; returns whether it repainted. */
    bool tick (bool shouldBeActive);

    bool isActive() const noexcept { return active; }
    float getReductionDb() const noexcept { return reductionDb; }

    /** The lit length from the window's top, in base units (0 while inactive). */
    float getLitLength() const noexcept;

    /** Test hook: how often the strip has painted. */
    int getPaintCount() const noexcept { return paints; }

    void paint (juce::Graphics& g) override;

private:
    int litPixels() const noexcept;

    std::function<float()> gain;
    juce::Colour fill;
    juce::Rectangle<float> slot;
    float reductionDb = 0.0f, paintedScale = 1.0f;
    bool active = false, shownActive = false;
    int shownPixels = 0, paints = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ReductionStrip)
};

} // namespace myzel::ui
