#include "common/ui/LampButton.h"

#include "common/ui/ToggleAccessibility.h"

#include <melatonin_blur/melatonin_blur.h>

namespace myzel::ui
{

namespace
{
    constexpr float corner = 5.0f;
    constexpr float lampDiameter = 9.0f, lampGap = 5.0f;

    // Short keys (under 36 px, the small label) have little room beside the label: a smaller lamp, closer.
    bool isShort (juce::Rectangle<float> key) noexcept { return key.getHeight() < 36.0f; }
    float lampSizeFor (juce::Rectangle<float> key) noexcept { return isShort (key) ? 8.0f : lampDiameter; }
    float lampGapFor (juce::Rectangle<float> key) noexcept { return isShort (key) ? 4.0f : lampGap; }
}

LampButton::LampButton (const juce::String& labelText, Shape s, Role r)
    : juce::Button (labelText),
      label (labelText),
      shape (s),
      role (r)
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    setWantsKeyboardFocus (true);
    setMouseClickGrabsKeyboardFocus (false);
    setTitle (labelText);
}

void LampButton::setKeyBounds (juce::Rectangle<float> keyBounds)
{
    setBounds (keyBounds.expanded (margin).toNearestInt());
}

void LampButton::setLabel (const juce::String& newLabel)
{
    if (label != newLabel)
    {
        label = newLabel;
        repaint();
    }
}

void LampButton::setMomentary (bool shouldBeMomentary)
{
    // Switching to latching while held releases the press, so no gesture is left open.
    if (! shouldBeMomentary && momentaryDown)
    {
        momentaryDown = false;

        if (onPress != nullptr)
            onPress (false);
    }

    momentary = shouldBeMomentary;
}

void LampButton::buttonStateChanged()
{
    const auto down = getState() == buttonDown;

    if (! momentary || down == momentaryDown)
        return;

    momentaryDown = down;

    if (down)
        pressedMomentarily = true;

    if (onPress != nullptr)
        onPress (down);
}

void LampButton::setDimmed (bool shouldBeDimmed)
{
    if (dimmed != shouldBeDimmed)
    {
        dimmed = shouldBeDimmed;
        repaint();
    }
}

bool LampButton::tick (float dt)
{
    const auto target = getToggleState() ? 1.0f : 0.0f;
    const auto tau = metrics::lampFadeSeconds / 3.0f;
    level += (target - level) * (1.0f - std::exp (-dt / tau));

    const auto settled = std::abs (target - level) < 0.002f;

    if (settled)
        level = target;

    if (std::abs (level - shownLevel) > 0.003f)
    {
        shownLevel = level;
        repaint();
    }

    return ! settled;
}

void LampButton::snapLamp()
{
    level = getToggleState() ? 1.0f : 0.0f;
    shownLevel = -1.0f;
    repaint();
}

void LampButton::resized()
{
    keyLayer.invalidate();
    pressedLayer.invalidate();
}

juce::Rectangle<float> LampButton::keyArea() const
{
    return getLocalBounds().toFloat().reduced (margin);
}

juce::Rectangle<int> LampButton::getHitBounds() const
{
    return getBounds().reduced (juce::roundToInt (margin - hitSlack));
}

bool LampButton::hitTest (int x, int y)
{
    return getHitBounds().contains (getPosition() + juce::Point<int> (x, y));
}

bool LampButton::keyPressed (const juce::KeyPress& key)
{
    if (isEnabled() && key.isKeyCode (juce::KeyPress::spaceKey))
    {
        triggerClick();
        return true;
    }

    return juce::Button::keyPressed (key);
}

juce::Rectangle<float> LampButton::ledArea (juce::Rectangle<float> key) const
{
    if (shape == Shape::wide)
        return juce::Rectangle<float> (3.0f, juce::jmin (16.0f, key.getHeight() - 22.0f)).withCentre ({ key.getX() + 23.0f, key.getCentreY() });

    if (shape == Shape::compact)
        return juce::Rectangle<float> (3.0f, juce::jmin (10.0f, key.getHeight() - 12.0f)).withCentre ({ key.getX() + 11.0f, key.getCentreY() });

    const auto& look = Theme::look();
    const auto w = juce::jmin (22.0f, key.getWidth() - 24.0f);
    const auto y = look.keyLedY > 0.0f ? look.keyLedY : juce::jmax (9.0f, key.getHeight() * 0.27f);
    return juce::Rectangle<float> (w, 3.0f).withCentre ({ key.getCentreX(), key.getY() + y });
}

juce::Font LampButton::labelFont (juce::Rectangle<float> key) const
{
    auto font = drawing::tracked (fonts->legend (shape == Shape::wide ? 13.0f : (isShort (key) ? 9.5f : metrics::keyLabelSize)),
                                  shape == Shape::wide ? 0.22f : 0.10f);

    if (role != Role::toggle || shape != Shape::square)
        return font;

    // Beside the lamp, a long label (Umber's WEIGHT) gives up its tracking, then size, to keep 4 px from the edges.
    const auto room = key.getWidth() - 8.0f - lampSizeFor (key) - lampGapFor (key);
    auto width = [this] (const juce::Font& f) { return juce::GlyphArrangement::getStringWidth (f, label); };

    if (width (font) > room)
        font = font.withExtraKerningFactor (0.0f);

    if (const auto w = width (font); w > room)
        font = font.withHeight (font.getHeight() * room / w);

    return font;
}

juce::Rectangle<float> LampButton::lampArea (juce::Rectangle<float> key) const
{
    const auto d = lampSizeFor (key);
    const auto lamp = juce::Rectangle<float> (d, d);

    if (shape != Shape::square)
        return lamp.withCentre (ledArea (key).getCentre());

    // Lamp and label centred together on the label's line.
    const auto pair = d + lampGapFor (key) + juce::GlyphArrangement::getStringWidth (labelFont (key), label);
    return lamp.withCentre ({ key.getCentreX() - pair * 0.5f + d * 0.5f, labelArea (key).getCentreY() });
}

juce::Rectangle<float> LampButton::labelArea (juce::Rectangle<float> key) const
{
    if (shape == Shape::wide)
        return key.withTrimmedLeft (38.0f).withTrimmedRight (10.0f);

    if (shape == Shape::compact)
        return key.withTrimmedLeft (17.0f).withTrimmedRight (5.0f);

    if (const auto y = Theme::look().keyLabelY; y > 0.0f)
        return juce::Rectangle<float> (key.getWidth() - 4.0f, 16.0f).withCentre ({ key.getCentreX(), key.getY() + y });

    const auto led = ledArea (key);
    const auto top = led.getBottom() + 2.0f;
    return { key.getX() + 2.0f, top, key.getWidth() - 4.0f, juce::jmin (18.0f, key.getBottom() - top - 3.0f) };
}

void LampButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    const auto& pal = Theme::palette();
    const auto key = keyArea();
    const auto lit = juce::jlimit (0.0f, 1.0f, level * (dimmed ? 0.28f : 1.0f));
    const auto pressedIn = role == Role::toggle && getToggleState();

    juce::Path face;
    face.addRoundedRectangle (key, corner);

    {
        juce::Graphics::ScopedSaveState pressed (g);
        g.addTransform (juce::AffineTransform::translation (0.0f, down || pressedIn ? 1.0f : 0.0f));

        (pressedIn ? pressedLayer : keyLayer).draw (g, getLocalBounds().toFloat(), [this, pressedIn] (juce::Graphics& lg, juce::Rectangle<float>, float)
        {
            renderKey (lg, keyArea(), pressedIn);
        });

        if (highlighted || down)
        {
            g.setColour (juce::Colours::white.withAlpha (down ? 0.02f : 0.04f));
            g.fillPath (face);
        }

        auto area = labelArea (key);

        if (role == Role::toggle)
        {
            const auto lamp = lampArea (key);
            drawLamp (g, lamp, face, lit);

            if (shape == Shape::square)
                area = area.withLeft (lamp.getRight() + lampGapFor (key)).withRight (key.getRight() - 2.0f);
        }
        else
        {
            drawLed (g, key, face, lit);
        }

        // Label, printed on the key: brightens slightly when on.
        const auto just = role == Role::toggle && shape == Shape::square ? juce::Justification::centredLeft : juce::Justification::centred;
        g.setFont (labelFont (key));
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.drawText (label, area.translated (0.0f, -0.7f), just, false);
        g.setColour (pal.keyText.interpolatedWith (pal.keyTextActive, lit).withMultipliedAlpha (dimmed ? 0.55f : 1.0f));
        g.drawText (label, area, just, false);
    }

    if (hasKeyboardFocus (false))
    {
        g.setColour (pal.focusOnDark);
        g.drawRoundedRectangle (key.expanded (3.0f), corner + 3.0f, 1.6f);
    }
}

void LampButton::drawLed (juce::Graphics& g, juce::Rectangle<float> key, const juce::Path& face, float lit) const
{
    const auto& pal = Theme::palette();
    const auto led = ledArea (key);
    const auto wide = shape != Shape::square;

    // The LED window set into the key: a dark slot when off.
    g.setColour (pal.lensOffRim);
    g.fillRoundedRectangle (led.expanded (1.0f), 2.0f);
    g.setColour (pal.lensOff);
    g.fillRoundedRectangle (led, 1.5f);

    if (lit <= 0.01f)
        return;

    // A little light on the key face around the window.
    {
        juce::Graphics::ScopedSaveState s (g);
        g.reduceClipRegion (face);
        juce::ColourGradient spill (pal.accent.withAlpha (0.16f * lit), led.getCentre(),
                                    pal.accent.withAlpha (0.0f), led.getCentre().translated (0.0f, wide ? 0.0f : 14.0f), true);
        g.setGradientFill (spill);
        g.fillRect (led.expanded (wide ? 12.0f : 14.0f, wide ? 14.0f : 10.0f));
    }

    g.setColour (pal.accent.withAlpha (lit));
    g.fillRoundedRectangle (led, 1.5f);
    g.setColour (pal.accentCore.withAlpha (0.7f * lit));
    g.fillRoundedRectangle (led.reduced (wide ? 0.8f : 3.0f, wide ? 3.0f : 0.8f), 1.0f);
}

void LampButton::drawLamp (juce::Graphics& g, juce::Rectangle<float> lamp, const juce::Path& face, float lit) const
{
    const auto& pal = Theme::palette();

    // The lens set into the key: dark, with a rim and a faint reflection, when off.
    g.setColour (pal.lensOffRim);
    g.fillEllipse (lamp.expanded (1.0f));
    g.setColour (pal.lensOff);
    g.fillEllipse (lamp);
    g.setColour (juce::Colours::white.withAlpha (0.10f * (1.0f - lit)));
    g.fillEllipse (lamp.reduced (lamp.getWidth() * 0.3f).translated (-lamp.getWidth() * 0.14f, -lamp.getHeight() * 0.14f));

    if (lit <= 0.01f)
        return;

    {
        juce::Graphics::ScopedSaveState s (g);
        g.reduceClipRegion (face);
        drawing::fillGlow (g, lamp.getCentre(), lamp.getWidth() * 1.9f, pal.accent, 0.30f * lit);
    }

    g.setColour (pal.accent.withAlpha (lit));
    g.fillEllipse (lamp);
    g.setColour (pal.accentCore.withAlpha (0.75f * lit));
    g.fillEllipse (lamp.reduced (lamp.getWidth() * 0.2f).translated (-0.3f, -0.3f));
}

void LampButton::renderKey (juce::Graphics& g, juce::Rectangle<float> key, bool pressedIn) const
{
    const auto& pal = Theme::palette();

    juce::Path face;
    face.addRoundedRectangle (key, corner);

    if (pressedIn)
    {
        // Pressed in: no shadow under it, the top darker, the cap's edge shading the face from above.
        g.setGradientFill (juce::ColourGradient (pal.keyBottom.darker (0.35f), key.getX(), key.getY(),
                                                 pal.keyBottom, key.getX() + key.getWidth() * 0.2f, key.getBottom(), false));
        g.fillPath (face);

        melatonin::InnerShadow inner (juce::Colours::black.withAlpha (0.7f), 5,
                                      { juce::roundToInt (2.0f * metrics::shadowDx), juce::roundToInt (2.0f * metrics::shadowDy) });
        inner.render (g, face);

        juce::Path edge;
        edge.addRoundedRectangle (key.reduced (0.5f), corner - 0.5f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0x00ffffff), key.getRight() - 18.0f, key.getBottom() - 18.0f,
                                                 juce::Colour (0x28ffffff), key.getRight(), key.getBottom(), false));
        g.strokePath (edge, juce::PathStrokeType (1.0f));
        return;
    }

    drawing::drawContactShadow (g, face, 3.5f);

    // Face: matte black-anodised cap, lit from the top-left.
    g.setGradientFill (juce::ColourGradient (pal.keyTop, key.getX(), key.getY(),
                                             pal.keyBottom, key.getX() + key.getWidth() * 0.35f, key.getBottom(), false));
    g.fillPath (face);

    // Subtle dished top: darker towards the bottom edge.
    g.setGradientFill (juce::ColourGradient (juce::Colour (0x00000000), key.getCentreX(), key.getCentreY(),
                                             juce::Colour (0x38000000), key.getCentreX(), key.getBottom(), false));
    g.fillPath (face);

    // Bevel: lit upper-left edge, shadowed lower-right edge.
    juce::Path edge;
    edge.addRoundedRectangle (key.reduced (0.5f), corner - 0.5f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0x60ffffff), key.getX(), key.getY(),
                                             juce::Colour (0x00ffffff), key.getX() + 18.0f, key.getY() + 18.0f, false));
    g.strokePath (edge, juce::PathStrokeType (1.0f));
    g.setGradientFill (juce::ColourGradient (juce::Colour (0x00000000), key.getRight() - 18.0f, key.getBottom() - 18.0f,
                                             juce::Colour (0xb0000000), key.getRight(), key.getBottom(), false));
    g.strokePath (edge, juce::PathStrokeType (1.2f));
}

std::unique_ptr<juce::AccessibilityHandler> LampButton::createAccessibilityHandler()
{
    if (role != Role::toggle)
        return juce::Button::createAccessibilityHandler();

    // Press and toggle both click, so a momentary key still toggles from a screen reader.
    return std::make_unique<ToggleAccessibilityHandler> (*this);
}

} // namespace myzel::ui
