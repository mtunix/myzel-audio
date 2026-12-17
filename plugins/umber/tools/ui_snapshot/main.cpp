/*
    UmberUiSnapshot: renders the editor to PNG files for visual review (headless with xvfb-run).

    Usage: UmberUiSnapshot <output dir> [--leakcheck] [--selftest] [--tips]
*/

#include "plugin/PluginProcessor.h"
#include "ui/Texts.h"
#include "ui/UmberEditor.h"
#include "ui/UiState.h"

#include "SelfTest.h"

#include "common/testing/SnapshotTool.h"
#include "common/testing/TipManualChecks.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace
{
using namespace myzel::testing;
using umber::UmberEditor;
using umber::UmberProcessor;
namespace params = umber::params;
namespace uistate = umber::ui::uistate;

const auto studioView = umber::ui::toString (umber::ui::ViewMode::studio);

struct Levels
{
    float driveRms = 0.0f, outputRms = 0.0f, outputPeak = 0.0f;
};

void runFrames (UmberProcessor& p, UmberEditor& editor, Levels levels, int frames)
{
    auto& meters = p.getMeters();

    for (int i = 0; i < frames; ++i)
    {
        meters.driveRms.store (levels.driveRms);
        meters.outputRms.store (levels.outputRms);
        meters.outputPeak.store (levels.outputPeak);
        editor.animateFrame ((double) i / 60.0);
    }
}

void midSide (UmberProcessor& p)
{
    setParam (p, params::model, 0.0f);
    setParam (p, params::drive, 4.5f);
    setParam (p, params::stereoMode, 3.0f);
    setParam (p, params::sideDrive, 4.0f);
}

/** Opens the editor's tooltip for a control as a hover would after the delay (offset from its centre), in sections. */
void showTooltip (UmberEditor& e, juce::Component& target, juce::Point<float> offset)
{
    std::function<juce::TooltipWindow* (juce::Component&)> find = [&find] (juce::Component& c) -> juce::TooltipWindow*
    {
        for (auto* child : c.getChildren())
        {
            if (auto* tw = dynamic_cast<juce::TooltipWindow*> (child))
                return tw;

            if (auto* found = find (*child))
                return found;
        }

        return nullptr;
    };

    if (auto* tw = find (e))
        if (auto* client = dynamic_cast<juce::TooltipClient*> (&target))
            tw->displayTip (e.getLocalPoint (&target, target.getLocalBounds().toFloat().getCentre() + offset).roundToInt(), myzel::ui::TipWindow::textFor (target, client->getTooltip()));
}

struct Scene
{
    const char* name;
    std::function<void (UmberProcessor&)> setup;
    Levels levels;
    float editorScale = 1.0f;
    std::function<void (UmberEditor&)> after;
    bool alsoRetina = false;
};

void runScene (const Scene& scene, const juce::File& dir)
{
    UmberProcessor processor;
    processor.getUiState().setProperty (uistate::scale, scene.editorScale, nullptr);
    resetParams (processor);

    if (scene.setup != nullptr)
        scene.setup (processor);

    auto editor = std::make_unique<UmberEditor> (processor);
    editor->setVisible (true);

    runFrames (processor, *editor, scene.levels, 120);

    if (scene.after != nullptr)
        scene.after (*editor);

    saveScene (*editor, dir, scene.name, scene.alsoRetina);
    editor.reset();
}

const std::vector<Scene> scenes {
    { "01-default", nullptr, { 0.06f, 0.09f, 0.0f }, 1.0f, nullptr, true },

    { "02-valve-slam-hot", [] (UmberProcessor& p)
      {
          setParam (p, params::model, 3.0f);
          setParam (p, params::slam, 1.0f);
          setParam (p, params::drive, 8.6f);
      },
      { 1.6f, 0.17f, 1.0f }, 1.0f, nullptr, true },

    { "03-fuzz", [] (UmberProcessor& p)
      {
          setParam (p, params::model, 4.0f);
          setParam (p, params::drive, 6.2f);
          setParam (p, params::mix, 72.0f);
          setParam (p, params::tone, 2.5f);
      },
      { 0.42f, 0.11f, 0.0f }, 1.0f, nullptr },

    { "04-filters", [] (UmberProcessor& p)
      {
          setParam (p, params::model, 0.0f);
          setParam (p, params::lowCut, 160.0f);
          setParam (p, params::weight, 1.0f);
          setParam (p, params::highCut, 6500.0f);
          setParam (p, params::tone, -4.0f);
          setParam (p, params::drive, 4.5f);
          setParam (p, params::autoGain, 0.0f);
          setParam (p, params::output, -3.5f);
      },
      { 0.2f, 0.12f, 0.0f }, 1.0f, nullptr },

    { "05-scale-75", nullptr, { 0.1f, 0.1f, 0.0f }, 0.75f, nullptr },
    { "06-scale-200", [] (UmberProcessor& p)
      {
          setParam (p, params::model, 3.0f);
          setParam (p, params::drive, 6.8f);
      },
      { 0.8f, 0.14f, 0.0f }, 2.0f, nullptr },

    { "07-hover-drag", [] (UmberProcessor& p)
      {
          setParam (p, params::model, 1.0f);
          setParam (p, params::tone, 3.2f);
          setParam (p, params::drive, 5.0f);
      },
      { 0.3f, 0.12f, 0.0f }, 1.0f,
      [] (UmberEditor& e)
      {
          if (auto* k = e.getMainPanel().findKnob (params::tone))
              k->setHoverForSnapshot (true);
      }, false },

    { "08-weight-dimmed-drive-meter", [] (UmberProcessor& p)
      {
          setParam (p, params::weight, 1.0f);
          setParam (p, params::model, 2.0f);
          setParam (p, params::drive, 3.0f);
          p.getUiState().setProperty (uistate::meterMode, 1, nullptr);
      },
      { 0.25f, 0.1f, 0.0f }, 1.0f, nullptr },

    { "09-save-dialog", nullptr, { 0.0f, 0.0f, 0.0f }, 1.0f,
      [] (UmberEditor& e)
      {
          umber::ui::InlineDialog::Options o;
          o.title = "Save preset";
          o.message = "Name your preset. It is stored as an XML file in your user preset folder.";
          o.withTextField = true;
          o.initialText = "Snare Fire";
          o.confirmLabel = "Save";
          e.getDialog().open (o);
      }, false },

    { "10-bypass", [] (UmberProcessor& p) { setParam (p, params::bypass, 1.0f); },
      { 0.06f, 0.09f, 0.0f }, 1.0f, nullptr },

    // The studio view.
    { "11-studio", [] (UmberProcessor& p) { p.getUiState().setProperty (uistate::view, studioView, nullptr); },
      { 0.0f, 0.0f, 0.0f }, 1.0f, [] (UmberEditor& e) { e.getStudioPanel().getMeters().setLevelsForSnapshot ({ -16.0f, -11.0f, -13.0f }); }, true },

    { "12-studio-fuzz-weight", [] (UmberProcessor& p)
      {
          p.getUiState().setProperty (uistate::view, studioView, nullptr);
          setParam (p, params::model, 4.0f);
          setParam (p, params::drive, 7.5f);
          setParam (p, params::slam, 1.0f);
          setParam (p, params::lowCut, 120.0f);
          setParam (p, params::weight, 1.0f);
          setParam (p, params::bias, 3.0f);
          setParam (p, params::emphasis, -2.5f);
          setParam (p, params::stereoMode, 1.0f);
          setParam (p, params::highCut, 9000.0f);
          setParam (p, params::tone, 2.0f);
          setParam (p, params::mix, 80.0f);
      },
      { 0.0f, 0.0f, 0.0f }, 1.0f, [] (UmberEditor& e) { e.getStudioPanel().getMeters().setLevelsForSnapshot ({ -14.0f, 1.5f, -4.0f }); } },

    { "13-studio-bypass-mixlock", [] (UmberProcessor& p)
      {
          p.getUiState().setProperty (uistate::view, studioView, nullptr);
          p.getUiState().setProperty (uistate::mixLock, true, nullptr);
          setParam (p, params::bypass, 1.0f);
      },
      { 0.0f, 0.0f, 0.0f }, 1.0f, [] (UmberEditor& e) { e.getStudioPanel().getMeters().setLevelsForSnapshot ({ -16.0f, -11.0f, -13.0f }); } },

    // M/S: the centre splits into MID and SIDE, the studio head likewise.
    { "14-ms", [] (UmberProcessor& p) { midSide (p); }, { 0.35f, 0.11f, 0.0f }, 1.0f, nullptr, true },
    { "15-ms-scale-75", [] (UmberProcessor& p) { midSide (p); }, { 0.35f, 0.11f, 0.0f }, 0.75f, nullptr },
    { "16-ms-scale-200", [] (UmberProcessor& p) { midSide (p); }, { 0.35f, 0.11f, 0.0f }, 2.0f, nullptr },
    { "17-ms-side-hover", [] (UmberProcessor& p) { midSide (p); }, { 0.35f, 0.11f, 0.0f }, 1.0f,
      [] (UmberEditor& e)
      {
          if (auto* k = e.getMainPanel().findKnob (params::sideDrive))
          {
              k->setHoverForSnapshot (true);
              showTooltip (e, *k, { 0.0f, 40.0f });
          }
      } },

    { "18-studio-ms", [] (UmberProcessor& p)
      {
          p.getUiState().setProperty (uistate::view, studioView, nullptr);
          midSide (p);
      },
      { 0.0f, 0.0f, 0.0f }, 1.0f, [] (UmberEditor& e) { e.getStudioPanel().getMeters().setLevelsForSnapshot ({ -16.0f, -9.0f, -15.0f }); }, true },

    // The grown Tip (F1): a circuit key's (its row marked), a knob's, the studio's, at 100 % and at the smallest scale.
    { "20-grown-tip", [] (UmberProcessor& p) { setParam (p, params::model, 3.0f); }, { 0.1f, 0.1f, 0.0f }, 1.0f,
      [] (UmberEditor& e) { openGrownTip (e, e.getTipManual(), params::model); }, true },
    { "21-grown-tip-75", nullptr, { 0.1f, 0.1f, 0.0f }, 0.75f,
      [] (UmberEditor& e) { openGrownTip (e, e.getTipManual(), params::bias); } },
    { "22-studio-grown-tip", [] (UmberProcessor& p) { p.getUiState().setProperty (uistate::view, studioView, nullptr); },
      { 0.1f, 0.1f, 0.0f }, 1.0f, [] (UmberEditor& e) { openGrownTip (e, e.getTipManual(), params::emphasis); }, true },
    { "23-studio-grown-tip-75", [] (UmberProcessor& p) { p.getUiState().setProperty (uistate::view, studioView, nullptr); },
      { 0.1f, 0.1f, 0.0f }, 0.75f, [] (UmberEditor& e) { openGrownTip (e, e.getTipManual(), params::autoGain); } },
};

void timeRendering()
{
    UmberProcessor processor;
    auto editor = std::make_unique<UmberEditor> (processor);
    editor->setVisible (true);

    timeRepaints (*editor);

    auto& meters = processor.getMeters();
    timeFrames ([&] (int i)
    {
        meters.driveRms.store (0.5f + 0.4f * std::sin ((float) i * 0.1f));
        meters.outputRms.store (0.1f);
        editor->animateFrame ((double) i / 60.0);
    });
}

/** The tooltip sheet: every circuit, then Umber's other kinds of tip as the kit draws them. */
std::vector<myzel::ui::Tip> tipSheet()
{
    namespace tips = umber::ui::tips;
    using myzel::ui::Tip;
    using State = Tip::State;

    std::vector<Tip> sheet;

    for (int i = 0; i < 5; ++i)
        sheet.push_back (umber::ui::circuitTip (i));

    for (const auto& t : { tips::drive(),
                           tips::midDrive(),
                           tips::catchesAt (tips::sideDrive(), tips::catchesAt0dB),
                           tips::sideDrive().withGesture (Tip::Gesture::reset),
                           tips::stereo(),
                           tips::catchesAt (tips::tone(), tips::catchesAtFlat),
                           tips::emphasis(),
                           tips::bias(),
                           tips::slam().withState (State::on),
                           tips::weight().withState (State::off),
                           tips::autoGain().withState (State::on),
                           tips::delta().withState (State::off),
                           tips::meter(),
                           tips::meters(),
                           tips::bypass().withState (State::off),
                           tips::mixLockOff().withState (State::off),
                           tips::settings(),
                           Tip ("Previous preset") })
        sheet.push_back (t);

    return sheet;
}

} // namespace

int main (int argc, char* argv[])
{
    return runSnapshotTool (argc, argv, {
        .pluginName = "Umber",
        .makeProcessor = [] { return std::make_unique<UmberProcessor>(); },
        .runSelfTest = runUiSelfTest,
        .renderScenes = [] (const juce::File& dir)
        {
            for (const auto& scene : scenes)
                runScene (scene, dir);

            namespace tips = umber::ui::tips;
            saveTipSheet (dir, "24-tips-manual-line", { tips::catchesAt (tips::bias(), tips::catchesAt0), umber::ui::circuitTip (1),
                                                       tips::autoGain().withState (myzel::ui::Tip::State::on) });
        },
        .timeRendering = timeRendering,
        .tipSheet = tipSheet,
    });
}
