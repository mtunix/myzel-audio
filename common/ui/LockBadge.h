#pragma once

#include "common/ui/Tip.h"
#include "common/ui/TipButton.h"
#include "common/ui/ToggleAccessibility.h"

namespace myzel::ui
{

/**
    The mix lock's padlock after the Mix legend: dim while the lock is off, lit while it is on.
    A click, Space, Return or a screen reader's toggle runs onClick, which flips the lock; the
    owner shows the result with setLocked(). Same glyph everywhere: the owner inks it and places it.
*/
class LockBadge final : public TipButton
{
public:
    struct Inks
    {
        juce::Colour dim, lit, focus;
    };

    LockBadge()
        : TipButton ("Mix lock")
    {
        setClickingTogglesState (false);
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        setWantsKeyboardFocus (true);
        setMouseClickGrabsKeyboardFocus (false);
        setTitle ("Mix lock");
    }

    void setInks (Inks newInks)
    {
        if (newInks.dim != inks.dim || newInks.lit != inks.lit || newInks.focus != inks.focus)
        {
            inks = newInks;
            repaint();
        }
    }

    void setTooltips (const Tip& whileOff, const Tip& whileOn)
    {
        offTooltip = whileOff;
        onTooltip = whileOn;
        setTip (*this, isLocked() ? onTooltip : offTooltip);
    }

    void setLocked (bool shouldShowLocked)
    {
        setToggleState (shouldShowLocked, juce::dontSendNotification);
        setTip (*this, shouldShowLocked ? onTooltip : offTooltip);
    }

    bool isLocked() const noexcept { return getToggleState(); }

    /** The glyph's size in base coordinates (the kit's; a face with smaller type sets its own). */
    static constexpr int width = 9, height = 11;
    void setGlyphSize (int newWidth, int newHeight)
    {
        glyphSize = { newWidth, newHeight };
        repaint();
    }

    /** The side of the hit area a placement gives it: the kit's minimum target (WCAG 2.5.8). */
    static constexpr int hitSize = 24;

    /**
        Places it in its parent: the glyph centred on glyphCentre, clicks taken only in hitArea,
        which no other control may take and which need not be centred on the glyph. The
        component also covers the hover disc and focus ring around the glyph.
    */
    void place (juce::Point<int> glyphCentre, juce::Rectangle<int> hitArea)
    {
        const auto ring = juce::Rectangle<int> (ringSize + 2, ringSize + 2).withCentre (glyphCentre);
        const auto bounds = hitArea.getUnion (ring);
        glyphCentreLocal = glyphCentre - bounds.getPosition();
        hitAreaLocal = hitArea - bounds.getPosition();
        setBounds (bounds);
        repaint();
    }

    /** Where it takes clicks, in its parent's coordinates. */
    juce::Rectangle<int> getHitArea() const noexcept { return hitAreaLocal + getPosition(); }

    bool hitTest (int x, int y) override { return hitAreaLocal.contains (x, y); }

    bool keyPressed (const juce::KeyPress& key) override
    {
        if (isEnabled() && key.isKeyCode (juce::KeyPress::spaceKey))
        {
            triggerClick();
            return true;
        }

        return juce::Button::keyPressed (key);
    }

    void paintButton (juce::Graphics& g, bool highlighted, bool) override
    {
        const auto glyph = juce::Rectangle<int> (glyphSize.x, glyphSize.y).withCentre (glyphCentreLocal).toFloat();

        if (highlighted)
        {
            g.setColour (inks.lit.withMultipliedAlpha (0.12f));
            g.fillEllipse (glyph.withSizeKeepingCentre ((float) ringSize, (float) ringSize));
        }

        const auto body = juce::Rectangle<float> (glyph.getX(), glyph.getY() + glyph.getHeight() * 0.42f, glyph.getWidth(), glyph.getHeight() * 0.58f);

        juce::Path shackle;
        const auto sw = glyph.getWidth() * 0.62f;
        shackle.addCentredArc (glyph.getCentreX(), body.getY(), sw * 0.5f, glyph.getHeight() * 0.34f, 0.0f,
                               -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, true);

        g.setColour (isLocked() ? inks.lit : inks.dim.withMultipliedAlpha (highlighted ? 0.85f : 0.55f));
        g.strokePath (shackle, juce::PathStrokeType (1.3f));
        g.fillRoundedRectangle (body, 1.2f);

        if (hasKeyboardFocus (false))
        {
            g.setColour (inks.focus);
            g.drawEllipse (glyph.withSizeKeepingCentre ((float) ringSize, (float) ringSize), 1.4f);
        }
    }

    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override
    {
        // The mix lock, not the button, holds the state; setLocked() mirrors it in the toggle state.
        return std::make_unique<ToggleAccessibilityHandler> (*this);
    }

private:
    Inks inks;
    static constexpr int ringSize = 17;   // the hover disc and the focus ring

    juce::Point<int> glyphSize { width, height };
    juce::Point<int> glyphCentreLocal { hitSize / 2, hitSize / 2 };
    juce::Rectangle<int> hitAreaLocal { hitSize, hitSize };
    Tip offTooltip, onTooltip;
};

} // namespace myzel::ui
