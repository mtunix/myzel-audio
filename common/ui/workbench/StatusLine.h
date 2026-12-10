#pragma once

#include "common/ui/workbench/Controller.h"
#include "common/ui/workbench/Theme.h"

namespace myzel::workbench
{

/**
    The status line (common/DESIGN.md, Workbench): the name and one sentence of the control under the pointer
    or in focus on the left (or a short message from the controller's flash), the controller's mode
    summary on the right.
*/
class StatusLine final : public juce::Component
{
public:
    explicit StatusLine (Controller&);

    void update();
    void paint (juce::Graphics&) override;

    const HelpText& shownHelp() const noexcept { return help; }
    const juce::String& shownSummary() const noexcept { return summary; }

    /** The help's sentence shows whole beside the summary, not cut short with an ellipsis. */
    bool helpFits() const;

    /** Whether another help would show whole here, beside the current summary. */
    bool fits (const HelpText&) const;

private:
    struct Areas
    {
        juce::Rectangle<float> summary, title, text;
    };
    Areas areas() const;
    Areas areasFor (const HelpText&) const;

    Controller& controller;
    juce::SharedResourcePointer<Fonts> fonts;
    HelpText help;
    juce::String summary;
};

} // namespace myzel::workbench
