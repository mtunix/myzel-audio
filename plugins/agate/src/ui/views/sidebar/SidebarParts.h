#pragma once

#include "common/ui/workbench/Widgets.h"

namespace agate::ui
{

using namespace myzel::workbench;

/** One rule of the group inspector: its name on the left, its value in mono on the right; a click opens its menu. */
class RuleRow final : public HelpedButton
{
public:
    explicit RuleRow (const juce::String& name);

    void setLabel (const juce::String&);
    void setValue (const juce::String&);
    const juce::String& getLabel() const noexcept { return label; }
    const juce::String& getValue() const noexcept { return value; }

    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

    static constexpr int height = 22;

private:
    juce::String label, value;
};

/** The preview strip's round button: play, or stop while a preview sounds. */
class PreviewButton final : public HelpedButton
{
public:
    PreviewButton();

    void setPlaying (bool p) { if (p != playing) { playing = p; setTitle (p ? "Stop preview" : "Preview"); repaint(); } }
    bool isPlaying() const noexcept { return playing; }

    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

private:
    bool playing = false;
};

/** The kit's switch with its label beside it; a click on either toggles. */
class LabelledSwitch final : public juce::Component
{
public:
    explicit LabelledSwitch (const juce::String& label);

    Switch& getSwitch() noexcept { return toggle; }
    void setOn (bool on) { toggle.setToggleState (on, juce::dontSendNotification); }
    bool isOn() const noexcept { return toggle.getToggleState(); }
    std::function<void (bool)> onChange;

    int idealWidth() const;
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    juce::SharedResourcePointer<Fonts> fonts;
    juce::String text;
    Switch toggle;
};

namespace sidebarDraw
{
    enum class Glyph { star, folder, pack, clock, play, file };

    /** The browser's small glyphs (the mock's 12 px outlines): places, folders, the previewing file. */
    void glyph (juce::Graphics&, Glyph, juce::Rectangle<float> area, juce::Colour);

    /** A type tag ("FLAC", "SFZ"): mono 9.5 in `secondary` inside a round `line` outline. */
    void tag (juce::Graphics&, const Fonts&, const juce::String&, juce::Rectangle<float> cell);

    /** A group's swatch: a 10 px square in its categorical fill, rounded 3. */
    void swatch (juce::Graphics&, juce::Rectangle<float> centreArea, juce::Colour fill);
}

} // namespace agate::ui
