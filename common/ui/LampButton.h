#pragma once

#include "common/ui/Drawing.h"

namespace myzel::ui
{

/**
    A console-style key with a lamp in the accent colour. A select key (one of a set, or an
    action) has a thin LED bar; a toggle key (on and off) has a round lamp and is pressed in
    while on.

    The lamp fades towards the toggle state (~80 ms) when tick() is called by the editor's
    frame clock. The key face is cached (raised, and pressed for a toggle key); only the lamp
    and the label are drawn per frame.
*/
class LampButton final : public juce::Button
{
public:
    /** Where a select key's LED bar sits (a toggle key's lamp: see Role). */
    enum class Shape
    {
        square,     // horizontal LED above the label
        wide,       // vertical LED left of the label
        compact     // small key, short vertical LED left of a small label (SYNC)
    };

    enum class Role
    {
        select,     // picks one of a set, or an action: the LED bar
        toggle      // turns something on and off: a round lamp left of the label (square) or in the bar's
                    // place (wide, compact), and the key stays pressed in while on
    };

    LampButton (const juce::String& label, Shape shape, Role role = Role::select);

    Role getRole() const noexcept { return role; }

    /** Extra space around the key for the shadow and focus ring (component bounds = key + margin). */
    static constexpr float margin = 14.0f;

    void setKeyBounds (juce::Rectangle<float> keyBounds);

    /** The key and this much around it take the mouse; the rest of the margin is shadow and focus ring. */
    static constexpr float hitSlack = 4.0f;
    juce::Rectangle<int> getHitBounds() const;
    bool hitTest (int x, int y) override;

    /** Space clicks the key, as Return does. */
    bool keyPressed (const juce::KeyPress&) override;

    /** The LED and label are shown dimmed because the control has no effect right now. */
    void setDimmed (bool shouldBeDimmed);

    /**
        Momentary keys (e.g. a hold-to-freeze key) report press and release through onPress
        instead of toggling. The click that follows a mouse press is swallowed: see
        takeMomentaryClick(). Keyboard and accessibility clicks still arrive as onClick.
    */
    void setMomentary (bool shouldBeMomentary);
    bool isMomentary() const noexcept { return momentary; }
    std::function<void (bool isDown)> onPress;

    /** True (once) if the current click is the release of a momentary mouse press. */
    bool takeMomentaryClick() noexcept { return std::exchange (pressedMomentarily, false); }

    void setLabel (const juce::String& newLabel);

    /** Advances the LED fade; returns true while something is still moving. */
    bool tick (float dtSeconds);

    /** Snaps the LED to its target (no fade), e.g. after construction. */
    void snapLamp();

    void paintButton (juce::Graphics& g, bool highlighted, bool down) override;
    void resized() override;
    void buttonStateChanged() override;
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

private:
    void renderKey (juce::Graphics& g, juce::Rectangle<float> key, bool pressedIn) const;
    void drawLed (juce::Graphics& g, juce::Rectangle<float> key, const juce::Path& face, float lit) const;
    void drawLamp (juce::Graphics& g, juce::Rectangle<float> lamp, const juce::Path& face, float lit) const;
    juce::Font labelFont (juce::Rectangle<float> key) const;
    juce::Rectangle<float> keyArea() const;
    juce::Rectangle<float> ledArea (juce::Rectangle<float> key) const;
    juce::Rectangle<float> lampArea (juce::Rectangle<float> key) const;
    juce::Rectangle<float> labelArea (juce::Rectangle<float> key) const;

    juce::SharedResourcePointer<Fonts> fonts;
    juce::String label;
    Shape shape;
    Role role;
    bool dimmed = false;
    bool momentary = false, momentaryDown = false, pressedMomentarily = false;

    float level = 0.0f;      // smoothed LED level 0..1
    float shownLevel = -1.0f;

    drawing::CachedLayer keyLayer, pressedLayer;   // raised; pressed in (a toggle key while on)

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LampButton)
};

} // namespace myzel::ui
