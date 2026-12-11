#pragma once

#include "common/ui/workbench/Widgets.h"
#include "ui/GalenaController.h"

namespace galena::ui
{

/** A drop-down field with its name inside: the label in the secondary ink, the value in the text ink, a caret. */
class FieldButton final : public HelpedButton
{
public:
    explicit FieldButton (const juce::String& label);

    void setValue (const juce::String& v);
    const juce::String& getValue() const noexcept { return value; }
    const juce::String& getLabel() const noexcept { return label; }

    /** The width that holds the label and the widest of these values. */
    int widthFor (const juce::StringArray& values) const;

    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

    static constexpr int height = 24;

private:
    juce::String label, value;
};

/**
    The row over the scope and the meters (PLAN.md, UI): on the left "Scope" and its window; on the right
    "Oversampling" with Live, Render and Filter as drop-down fields showing what is in effect after the rate cap
    (PLAN.md, Settled 27), and the latency the Filter sets. The "Oversampling" title gives way first on a narrow window.
*/
class DisplayToolbar final : public juce::Component
{
public:
    explicit DisplayToolbar (GalenaController&);

    /** Opens a menu under a field; the editor shows it in its look. */
    std::function<void (juce::Component&, juce::PopupMenu, std::function<void (int)>)> showMenu;

    void update();
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

    // The menus, and what choosing an item does (the self-test calls both).
    juce::PopupMenu windowMenu() const;
    void performWindowItem (int itemId);
    juce::PopupMenu factorMenu (bool render) const;
    void performFactorItem (bool render, int itemId);
    juce::PopupMenu filterMenu() const;
    void performFilterItem (int itemId);

    MenuButton& getWindow() noexcept { return window; }
    FieldButton& getLive() noexcept { return live; }
    FieldButton& getRender() noexcept { return render; }
    FieldButton& getFilter() noexcept { return filter; }

    /** Where the titles and the latency are drawn (the title of the oversampling empty when it gave way). */
    juce::Rectangle<int> scopeTitleArea() const noexcept { return scopeTitle; }
    juce::Rectangle<int> oversamplingTitleArea() const noexcept { return osTitle; }
    juce::Rectangle<int> latencyArea() const noexcept { return latencyBox; }
    const juce::String& latencyShown() const noexcept { return shownLatency; }

    static juce::String windowText (float seconds);
    static juce::String filterText (OversamplingFilter);

private:
    void openMenu (juce::Component&, juce::PopupMenu, std::function<void (int)>);

    GalenaController& controller;
    juce::SharedResourcePointer<Fonts> fonts;

    MenuButton window { "Scope window" };
    FieldButton live { "Live" }, render { "Render" }, filter { "Filter" };
    juce::Rectangle<int> scopeTitle, osTitle, latencyBox;
    juce::String shownLatency;
    OversamplingFilter shownFilter = OversamplingFilter::linear;
    double shownRate = 0.0;
    bool helpShown = false;
};

} // namespace galena::ui
