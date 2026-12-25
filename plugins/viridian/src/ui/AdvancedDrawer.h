#pragma once

#include "common/ui/Knob.h"
#include "common/ui/LampButton.h"
#include "ui/PanelController.h"
#include "ui/Theme.h"

#include <array>
#include <vector>

namespace viridian::ui
{

/**
    The Advanced deck: the hidden controls on a lower section of the instrument, below the panel.
    Opening it grows the editor by layout::deckHeight; nothing on the panel is covered.

        CIRCUIT: Tolerance, Noise | ANALYSER: Off, Post, Pre + Post | SPEED: Slow, Medium, Fast

    The analyser's keys are UI state (PanelController), not parameters. The artwork is cached;
    values are polled on the panel's frame clock while the deck is open.
*/
class AdvancedDrawer final : public juce::Component
{
public:
    AdvancedDrawer (PanelController& controller, ValueBubble& bubble);

    void setOpen (bool shouldBeOpen);
    bool isOpen() const noexcept { return open; }

    /** Frame clock: value read-outs and lamps (while open). */
    void tick (float dtSeconds);

    // Test hooks.
    Knob* findKnob (const juce::String& parameterId) const;
    LampButton& getModeKey (PanelController::AnalyserMode m) noexcept { return *modeKeys[(size_t) m]; }
    LampButton& getSpeedKey (AnalyserSpeed s) noexcept { return *speedKeys[(size_t) s]; }

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    struct Cell
    {
        juce::String title;
        juce::Point<float> centre;
        std::unique_ptr<Knob> knob;
        juce::String shownValue;

        juce::Rectangle<float> valueArea() const;
    };

    void renderDeck (juce::Graphics& g, juce::Rectangle<float> area, float scale) const;
    void refresh (bool force);

    PanelController& controller;
    std::array<Cell, 2> cells;
    std::array<std::unique_ptr<LampButton>, 3> modeKeys, speedKeys;
    bool open = false;

    drawing::CachedLayer background;
    juce::SharedResourcePointer<Fonts> fonts;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AdvancedDrawer)
};

//==============================================================================
/**
    ADVANCED, engraved on the instrument's bottom edge (the panel's while the deck is closed, the
    deck's while it is open): legend, a small LED and a chevron between engraved rules. Click,
    Space or Return toggles the deck.
*/
class AdvancedTab final : public juce::Button
{
public:
    AdvancedTab();

    void setOpenState (bool isOpen);

    void paintButton (juce::Graphics& g, bool highlighted, bool down) override;

private:
    juce::SharedResourcePointer<Fonts> fonts;
    bool open = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AdvancedTab)
};

} // namespace viridian::ui
