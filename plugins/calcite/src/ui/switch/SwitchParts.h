#pragma once

#include "ui/common/CalciteUi.h"

namespace calcite::ui
{

/**
    One half of Listen, a large panel: MIX or REFERENCE, its loudness, a line under it. The one being
    heard is lit in the accent (src/ui/DESIGN.md, Parts). A click listens to it.
*/
class ListenPanel final : public wb::HelpedButton
{
public:
    /** `name` is the panel's own (Mix, Reference); its title is that in capitals. */
    ListenPanel (const juce::String& name, const juce::String& subtitle);

    /** Repaints only on a change. */
    void show (bool active, const juce::String& loudness);
    bool isActive() const noexcept { return active; }
    const juce::String& shownLoudness() const noexcept { return loudness; }

    /** The loudness figure's size: grows with the panel, 26 to 48 px. */
    float numberSize() const;

    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

private:
    juce::String title, subtitle, loudness;
    bool active = false;
};

/** The Reference drop-down: the link lamp, the chosen Tap's name, a caret. */
class ReferenceButton final : public wb::HelpedButton
{
public:
    ReferenceButton();

    void show (const juce::String& text, bool lit, bool chosen);
    const juce::String& shownText() const noexcept { return text; }

    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

private:
    juce::String text;
    bool lit = false, chosen = false;
};

/**
    Placement, at the status line's right end: where Switch is set to sit, Master bus or Any track, and a
    click to change it (PLAN.md, Placement).
*/
class PlacementButton final : public wb::HelpedButton
{
public:
    PlacementButton();

    void show (const juce::String& text, bool anyTrack);
    const juce::String& shownText() const noexcept { return text; }
    int idealWidth() const;

    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

private:
    juce::String text;
    bool anyTrack = false;
};

/**
    The status line: the help of the control under the pointer or in focus, or a short message; otherwise
    the link's state with its lamp (PLAN.md, Calcite Switch). The right side says what the figures are,
    left of the Placement button, which sits over its right end.
*/
class LinkStatusLine final : public juce::Component
{
public:
    struct Content
    {
        juce::String title, text, summary;
        bool lamp = false, lit = false;

        bool operator== (const Content&) const = default;
    };

    void show (const Content&);
    const Content& shown() const noexcept { return content; }

    /** Pixels at the right end left to the Placement button. */
    void setReservedRight (int pixels);

    void paint (juce::Graphics&) override;

private:
    juce::SharedResourcePointer<wb::Fonts> fonts;
    Content content;
    int reservedRight = 0;
};

} // namespace calcite::ui
