#pragma once

#include "common/ui/workbench/Controller.h"
#include "ui/common/CalciteUi.h"

namespace calcite::ui
{

/** The kit's controller with Switch's meanings: the help texts, Trim's step and the status line's right side. */
class SwitchController final : public wb::Controller
{
public:
    explicit SwitchController (KitHost& kitHost) : Controller (kitHost, kitHost.getPresets()) {}

    wb::HelpText help (const juce::String& id) const override;
    float step (const juce::String& id) const override;
    juce::String modeSummary() const override;

private:
    wb::HelpText texts (const juce::String& id) const;
};

} // namespace calcite::ui
