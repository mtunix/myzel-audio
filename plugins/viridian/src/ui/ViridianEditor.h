#pragma once

#include "common/ui/PluginEditor.h"
#include "ui/MainPanel.h"
#include "ui/PanelController.h"
#include "ui/StudioPanel.h"
#include "ui/Theme.h"

namespace viridian
{

class ViridianProcessor;

/**
    Viridian's editor: hosts the panel or the studio view and scales it (75-200 %, fixed aspect
    ratio). The PanelController lives here and outlives the views.
*/
class ViridianEditor final : public myzel::ui::PluginEditor
{
public:
    explicit ViridianEditor (ViridianProcessor& p);

    ui::PanelController& getController() noexcept { return static_cast<ui::PanelController&> (PluginEditor::getController()); }
    ui::MainPanel& getMainPanel() noexcept;
    ui::StudioPanel& getStudioPanel() noexcept;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ViridianEditor)
};

} // namespace viridian
