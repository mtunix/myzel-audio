#include "common/ui/ReductionStrip.h"

#include "common/ui/StudioMeters.h"

namespace myzel::ui
{

namespace
{
    // The studio meter's dimmed read-out.
    constexpr float dimmedAlpha = 0.4f;
}

ReductionStrip::ReductionStrip (std::function<float()> g, juce::Colour f)
    : gain (std::move (g)),
      fill (f)
{
    setInterceptsMouseClicks (false, false);
    setWantsKeyboardFocus (false);
    setAccessible (false);
}

void ReductionStrip::setSlot (juce::Rectangle<float> slotInParent)
{
    slot = slotInParent;
    setBounds (slot.expanded (2.0f).getSmallestIntegerContainer());
}

float ReductionStrip::getLitLength() const noexcept
{
    if (! active || reductionDb <= StudioMeters::minimumShownDb)
        return 0.0f;

    return slot.getHeight() * reductionDb / StudioMeters::reductionRangeDb;
}

int ReductionStrip::litPixels() const noexcept
{
    return juce::roundToInt (getLitLength() * paintedScale);
}

bool ReductionStrip::tick (bool shouldBeActive)
{
    active = shouldBeActive;

    if (active && gain != nullptr)
        reductionDb = StudioMeters::reductionDbForGain (gain());

    const auto pixels = litPixels();

    if (active == shownActive && pixels == shownPixels)
        return false;

    shownActive = active;
    shownPixels = pixels;
    repaint();
    return true;
}

void ReductionStrip::paint (juce::Graphics& g)
{
    const auto& pal = Theme::palette();
    const auto window = slot.translated (-(float) getX(), -(float) getY());
    paintedScale = drawing::physicalScale (g);
    ++paints;

    // The window set into the panel, as a key's LED: a dark slot with its rim. Dimmed as one layer,
    // so the rim does not darken the lens through it.
    if (! active)
        g.beginTransparencyLayer (dimmedAlpha);

    g.setColour (pal.lensOffRim);
    g.fillRoundedRectangle (window.expanded (1.0f), 2.0f);
    g.setColour (pal.lensOff);
    g.fillRoundedRectangle (window, 1.5f);

    if (! active)
        g.endTransparencyLayer();

    const auto length = getLitLength();

    if (length <= 0.0f)
        return;

    const auto lit = window.withHeight (length);
    g.setColour (fill);
    g.fillRoundedRectangle (lit, juce::jmin (1.5f, length * 0.5f));
    g.setColour (juce::Colours::white.withAlpha (0.22f));
    g.fillRect (lit.reduced (window.getWidth() * 0.3f, juce::jmin (1.0f, length * 0.25f)));
}

} // namespace myzel::ui
