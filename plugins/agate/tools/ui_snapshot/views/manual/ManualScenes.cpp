// The grown help card (F1) over Agate's editor: scenes and the kit's card check (common/DESIGN.md, The manual card).

#include "Programme.h"
#include "Registry.h"

#include "common/testing/UiTestKit.h"
#include "common/testing/WorkbenchSelfTest.h"
#include "plugin/Parameters.h"
#include "plugin/Presets.h"
#include "support/ProcessorRig.h"
#include "ui/UiState.h"
#include "ui/views/wave/WaveInspector.h"
#include "ui/views/wave/WaveView.h"

namespace agate::snapshot
{

namespace
{
    using T = wb::ThemeChoice;

    /** F1 on a control under the pointer: its help grown into its section or table row. */
    void grow (AgateEditor& e, juce::Component& c)
    {
        hover (e, c);
        if (auto* control = dynamic_cast<wb::Control*> (&c))
            e.openManual (&c, control->getHelp(), false);
        else if (auto* button = dynamic_cast<wb::HelpedButton*> (&c))
            e.openManual (&c, button->getHelp(), false);
    }

    std::vector<Scene> scenes()
    {
        std::vector<Scene> s;
        // Edit at has a section of its own, Cutoff a row of the Controls table.
        for (const auto row : { false, true })
            for (const auto theme : { T::dark, T::light })
                for (const auto minimum : { false, true })
                {
                    auto grown = scene ("manual-0" + juce::String (row ? 2 : 1) + "-card-" + (row ? "row" : "section")
                                            + (theme == T::dark ? "-dark" : "-light") + (minimum ? "-min" : ""),
                                        theme, nullptr,
                                        [row] (AgateEditor& e)
                                        {
                                            if (row)
                                                grow (e, e.getControlBar().getCutoff());
                                            else
                                                grow (e, e.getControlBar().getEditAt());
                                        });
                    if (minimum)
                    {
                        grown.width = AgateEditor::minWidth;
                        grown.height = AgateEditor::minHeight;
                    }
                    s.push_back (grown);
                }

        // A view's own control: the Wave inspector's Loop, a row of the inspector's table.
        s.push_back (scene ("manual-03-card-wave-dark", T::dark,
                            [] (AgateProcessor&, juce::ValueTree& ui)
                            {
                                ui.setProperty (ui::uistate::displayView, "wave", nullptr);
                                ui.setProperty (ui::uistate::scope, "zone", nullptr);
                                ui.setProperty (ui::uistate::selectedGroups, "g00000002", nullptr);
                                ui.setProperty (ui::uistate::selectedZones, "z00000004", nullptr);
                            },
                            [] (AgateEditor& e)
                            {
                                auto& wave = dynamic_cast<ui::WaveView&> (e.getView (ui::ViewKind::wave));
                                grow (e, wave.getInspector().getLoopMode());
                            }));
        return s;
    }

    void checkCard (Rig& rig)
    {
        // The kit's check opens an editor of its own; the rig's would sit under it on the desktop.
        rig.editor().setVisible (false);

        auto p = std::make_unique<AgateProcessor>();
        myzel::testing::resetParams (p->getPresets());
        p->prepareToPlay (48000.0, 512);
        check (loadTestInstrument (*p), "the test instrument loads for the card check");
        myzel::testing::workbench::checkManualCard<AgateEditor> (
            *p, { "The grown help card (F1)", {}, "editAt", params::filter1Cutoff, params::filter1Resonance, "snap",
                  { "voices", "keyboard", "mapMap", "mapZone", "mapDropOptimized", "sidebarGroups", "waveDisplay", "modSlotList" },
                  { { AgateEditor::minWidth, AgateEditor::minHeight }, { AgateEditor::defaultWidth, AgateEditor::defaultHeight } } });
        p->releaseResources();
    }
}

static const SceneRegistration manualScenes { "manual", scenes };
static const CheckRegistration manualChecks { "manual", checkCard };

} // namespace agate::snapshot
