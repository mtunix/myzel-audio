#pragma once

#include "common/ui/workbench/Controller.h"
#include "common/ui/workbench/Theme.h"

namespace myzel::workbench
{

/**
    The status line (common/DESIGN.md, Workbench): the name and one sentence of the control under the pointer
    or in focus on the left (or a short message from the controller's flash), the controller's mode
    summary on the right. Where the manual has the control's section, "Manual ›" and the F1 keycap follow the
    sentence (the keycap alone where the sentence needs the room): a click grows the help into its card, as F1
    does. The help of a control the pointer left lingers a moment, and stays while the pointer is on the line
    (the editor's keepsHelp), so the link can be reached; leaving the line lets it go (HelpHost::releaseHelp).
*/
class StatusLine final : public juce::Component
{
public:
    explicit StatusLine (Controller&);

    void update();
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

    const HelpText& shownHelp() const noexcept { return help; }
    const juce::String& shownSummary() const noexcept { return summary; }
    bool showsManualLink() const noexcept { return manual; }

    /** The help's sentence shows whole beside the summary, not cut short with an ellipsis. */
    bool helpFits() const;

    /** Whether another help would show whole here, beside the current summary. */
    bool fits (const HelpText&) const;

    /** The pointer is over the line now: the help of a control it just left stays. */
    bool holdsPointer() const;

    /** "Manual ›" and its keycap, in the line's coordinates; empty while the help has no section. */
    juce::Rectangle<float> manualLinkArea() const;
    bool manualLinkHasWords() const;

    /** What a click on the link does (the self-test clicks it so). */
    void openManual();

    static const juce::String manualLabel;

private:
    struct Areas
    {
        juce::Rectangle<float> summary, title, text, manual;
        bool words = false;
    };
    Areas areas() const;
    Areas areasFor (const HelpText&, bool withManual) const;
    bool hasManual (const HelpText&) const;

    Controller& controller;
    juce::SharedResourcePointer<Fonts> fonts;
    HelpText help;
    juce::String summary;
    bool manual = false, overLink = false;
};

} // namespace myzel::workbench
