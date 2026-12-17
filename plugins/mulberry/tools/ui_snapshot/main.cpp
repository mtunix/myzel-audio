/*
    MulberryUiSnapshot: renders the editor to PNG files for visual review (headless with xvfb-run).

    Usage: MulberryUiSnapshot <output dir> [--leakcheck] [--selftest]
*/

#include "plugin/PluginProcessor.h"
#include "ui/FactoryPresets.h"
#include "ui/MulberryEditor.h"
#include "ui/PanelController.h"
#include "ui/Texts.h"
#include "ui/UiState.h"

#include "SelfTest.h"

#include "common/testing/ManualScenes.h"
#include "common/testing/SnapshotTool.h"
#include "common/testing/TipManualChecks.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace
{
using namespace myzel::testing;
using mulberry::MulberryEditor;
using mulberry::MulberryProcessor;
namespace params = mulberry::params;
namespace uistate = mulberry::ui::uistate;
using mulberry::ui::ViewMode;
using M = mulberry::Machine;
using Mode = mulberry::Mode;

void runFrames (MulberryEditor& editor, int frames, double start = 0.0)
{
    for (int i = 0; i < frames; ++i)
        editor.animateFrame (start + (double) i / 60.0);
}

struct Scene
{
    const char* name;
    std::function<void (MulberryProcessor&)> setup;
    float livePeakDb = -14.0f;     // synthetic wet level behind the echo map (below -66 = none)
    float editorScale = 1.0f;
    std::function<void (MulberryEditor&)> after;
    bool alsoRetina = false;
    bool studio = false;
    float inDb = -18.0f, outDb = -14.0f, reductionDb = 0.0f;   // studio meters; reductionDb also the panel's duck strip
};

void runScene (const Scene& scene, const juce::File& dir)
{
    MulberryProcessor processor;
    processor.getUiState().setProperty (uistate::scale, scene.editorScale, nullptr);
    processor.getUiState().setProperty (uistate::view, toString (scene.studio ? ViewMode::studio : ViewMode::panel), nullptr);
    resetParams (processor);

    if (scene.setup != nullptr)
        scene.setup (processor);

    if (! scene.studio && scene.reductionDb > 0.0f)
        processor.getMeters().duckGain.store (juce::Decibels::decibelsToGain (-scene.reductionDb));

    auto editor = std::make_unique<MulberryEditor> (processor);
    editor->setVisible (true);
    runFrames (*editor, 120);

    if (scene.studio)
        editor->getStudioPanel().getMeters().setLevelsForSnapshot ({ scene.inDb, scene.livePeakDb - 3.0f, scene.outDb }, scene.reductionDb);
    else if (scene.livePeakDb > -66.0f)
        editor->getMainPanel().getEchoMap().fillHistoryForSnapshot (scene.livePeakDb);

    if (scene.after != nullptr)
        scene.after (*editor);

    saveScene (*editor, dir, scene.name, scene.alsoRetina);
    editor.reset();
}

void machine (MulberryProcessor& p, M m) { setParam (p, params::machine, (float) (int) m); }
void mode (MulberryProcessor& p, Mode m) { setParam (p, params::mode, (float) (int) m); }

void threeHeads (MulberryProcessor& p)
{
    machine (p, M::loop);
    setParam (p, params::note, 10.0f);
    setParam (p, params::feedback, 45.0f);
    setParam (p, params::paramA, 92.9f);
    setParam (p, params::paramB, 40.0f);
    setParam (p, params::wobble, 62.0f);
}

void gallop (MulberryProcessor& p)
{
    mode (p, Mode::pattern);
    setParam (p, params::note, 16.0f);
    setParam (p, params::steps, 6.0f);
    setParam (p, params::feedback, 25.0f);
    const float levels[] = { 100.0f, 25.0f, 70.0f, 0.0f, 90.0f, 45.0f };
    for (int i = 0; i < 6; ++i)
        setParam (p, params::stepId (i).toRawUTF8(), levels[i]);
    setParam (p, params::groove, 60.0f);
}

void dualBucket (MulberryProcessor& p)
{
    machine (p, M::bucket);
    mode (p, Mode::dual);
    setParam (p, params::note, 11.0f);
    setParam (p, params::noteRight, 13.0f);
    setParam (p, params::feedback, 55.0f);
    setParam (p, params::paramA, 87.5f);
    setParam (p, params::crossFeed, 30.0f);
    setParam (p, params::diffuse, 35.0f);
}

void drumSwell (MulberryProcessor& p)
{
    machine (p, M::drum);
    setParam (p, params::note, 16.0f);
    setParam (p, params::feedback, 60.0f);
    setParam (p, params::paramA, 90.0f);
    setParam (p, params::paramB, 70.0f);
}

void deltaGrain (MulberryProcessor& p)
{
    machine (p, M::delta);
    setParam (p, params::note, 16.0f);
    setParam (p, params::feedback, 45.0f);
    setParam (p, params::paramA, 12.5f);
    setParam (p, params::paramB, 50.0f);
}

void runaway (MulberryProcessor& p)
{
    setParam (p, params::feedback, 108.0f);
    setParam (p, params::drive, 2.9f);
    setParam (p, params::lowCut, 180.0f);
    setParam (p, params::highCut, 4000.0f);
}

const std::vector<Scene> scenes {
    { "01-default", nullptr, -15.0f, 1.0f, nullptr, true },
    { "02-loop-three-heads", threeHeads, -13.0f, 1.0f, nullptr, true },
    { "03-pattern", gallop, -14.0f, 1.0f, nullptr },
    { "04-dual-bucket", dualBucket, -14.0f, 1.0f, nullptr },
    { "05-runaway", runaway, -8.0f, 1.0f, nullptr },
    { "06-hold-oilcan", [] (MulberryProcessor& p)
      {
          machine (p, M::oilCan);
          setParam (p, params::sync, 0.0f);
          setParam (p, params::time, 320.0f);
          setParam (p, params::feedback, 60.0f);
          setParam (p, params::hold, 1.0f);
      },
      -12.0f, 1.0f, nullptr },
    { "07-advanced", [] (MulberryProcessor& p)
      {
          mode (p, Mode::pingPong);
          setParam (p, params::groove, 62.0f);
          setParam (p, params::duck, 1.0f);
          setParam (p, params::noise, 30.0f);
          p.getUiState().setProperty (uistate::advancedOpen, true, nullptr);
      },
      -15.0f, 1.0f, nullptr, true },
    { "08-scale-75", nullptr, -15.0f, 0.75f, nullptr },
    { "09-advanced-75", [] (MulberryProcessor& p) { p.getUiState().setProperty (uistate::advancedOpen, true, nullptr); },
      -15.0f, 0.75f, nullptr },
    { "10-scale-200", [] (MulberryProcessor& p)
      {
          machine (p, M::rack);
          setParam (p, params::sync, 0.0f);
          setParam (p, params::time, 250.0f);
          setParam (p, params::paramA, 5.6f);
      },
      -14.0f, 2.0f, nullptr },
    { "11-hover-readout", [] (MulberryProcessor& p)
      {
          machine (p, M::clean);
          setParam (p, params::paramB, 75.0f);
      },
      -15.0f, 1.0f,
      [] (MulberryEditor& e)
      {
          if (auto* k = e.getMainPanel().findKnob (params::paramB))
              k->setHoverForSnapshot (true);
      } },
    { "12-relabel-crossfade", [] (MulberryProcessor& p) { machine (p, M::bucket); },
      -66.0f, 1.0f,
      [] (MulberryEditor& e)
      {
          // Switch machine (Bucket -> Loop) and stop half way through the legend crossfade.
          e.getMainPanel().getMachineKey ((int) M::loop).onClick();
          runFrames (e, 5, 2.0);
      } },
    { "13-save-dialog", nullptr, -15.0f, 1.0f,
      [] (MulberryEditor& e)
      {
          myzel::ui::InlineDialog::Options o;
          o.title = "Save preset";
          o.message = "Name your preset. It is stored as an XML file in your user preset folder.";
          o.withTextField = true;
          o.initialText = "Night Bus Dub";
          o.confirmLabel = "Save";
          e.getDialog().open (o);
      } },
    { "14-bypass", [] (MulberryProcessor& p) { setParam (p, params::bypass, 1.0f); }, -24.0f, 1.0f, nullptr },
    { "15-free-time", [] (MulberryProcessor& p)
      {
          machine (p, M::clean);
          setParam (p, params::paramB, 0.0f);
          setParam (p, params::sync, 0.0f);
          setParam (p, params::time, 480.0f);
          setParam (p, params::feedback, 62.0f);
      },
      -15.0f, 1.0f, nullptr },
    { "16-drum-swell", drumSwell, -13.0f, 1.0f, nullptr },
    { "17-duck-reduction", [] (MulberryProcessor& p)
      {
          threeHeads (p);
          setParam (p, params::duck, 1.0f);
          setParam (p, params::duckAmount, 12.0f);
      },
      -13.0f, 1.0f, nullptr, true, false, -18.0f, -14.0f, 9.0f },
    { "18-duck-reduction-75", [] (MulberryProcessor& p)
      {
          threeHeads (p);
          setParam (p, params::duck, 1.0f);
          setParam (p, params::duckAmount, 12.0f);
      },
      -13.0f, 0.75f, nullptr, false, false, -18.0f, -14.0f, 9.0f },
    { "19-advanced-circuit", [] (MulberryProcessor& p)
      {
          machine (p, M::oilCan);
          setParam (p, params::drive, 5.0f);
          p.getUiState().setProperty (uistate::advancedOpen, true, nullptr);
      },
      -14.0f, 1.0f, nullptr, true },
    { "31-advanced-hover", [] (MulberryProcessor& p)
      {
          mode (p, Mode::dual);
          setParam (p, params::crossFeed, 35.0f);
          p.getUiState().setProperty (uistate::advancedOpen, true, nullptr);
      },
      -15.0f, 1.0f,
      [] (MulberryEditor& e)
      {
          if (auto* k = e.getMainPanel().findKnob (params::crossFeed))
              k->setHoverForSnapshot (true);
      },
      true },
    { "32-delta-grain", deltaGrain, -14.0f, 1.0f, nullptr },

    // The studio view.
    { "20-studio-default", nullptr, -15.0f, 1.0f, nullptr, true, true },
    { "21-studio-pattern", gallop, -14.0f, 1.0f, nullptr, false, true, -14.0f, -9.0f },
    { "22-studio-dual", dualBucket, -12.0f, 1.0f, nullptr, true, true },
    { "23-studio-hold-duck", [] (MulberryProcessor& p)
      {
          threeHeads (p);
          setParam (p, params::hold, 1.0f);
          setParam (p, params::duck, 1.0f);
          setParam (p, params::holdMode, 1.0f);
      },
      -12.0f, 1.0f, nullptr, false, true, -9.0f, -7.5f, 8.5f },
    { "24-studio-scale-75", nullptr, -15.0f, 0.75f, nullptr, false, true },
    { "25-studio-scale-200", threeHeads, -14.0f, 2.0f, nullptr, false, true },
    { "26-studio-text-entry", nullptr, -15.0f, 1.0f,
      [] (MulberryEditor& e)
      {
          if (auto* s = e.getStudioPanel().findSlider (params::feedback))
              s->showTextEntry();
      }, false, true },
    { "27-studio-bypass", [] (MulberryProcessor& p) { setParam (p, params::bypass, 1.0f); }, -24.0f, 1.0f, nullptr, false, true },
    { "28-studio-runaway", runaway, -8.0f, 1.0f, nullptr, false, true, -12.0f, -2.0f },
    { "29-studio-drum", drumSwell, -13.0f, 1.0f, nullptr, false, true },
    { "30-studio-circuit", [] (MulberryProcessor& p)
      {
          machine (p, M::oilCan);
          setParam (p, params::drive, 5.0f);
          setParam (p, params::driveCircuit, 2.0f);   // Class A
      },
      -14.0f, 1.0f, nullptr, false, true },
    { "33-studio-delta", [] (MulberryProcessor& p)
      {
          deltaGrain (p);
          setParam (p, params::paramA, 37.5f);   // 128k
          setParam (p, params::paramB, 0.0f);    // Syllabic, the longest read-outs
      },
      -14.0f, 1.0f, nullptr, false, true },

    // The grown Tip (F1): a row (Feedback), Time with its gesture row, a deck row, a mode's row marked in the studio,
    // at 100 % and at 75 %.
    { "40-grown-tip", nullptr, -14.0f, 1.0f,
      [] (MulberryEditor& e) { openGrownTip (e, e.getTipManual(), params::feedback); }, true },
    { "41-grown-tip-75", [] (MulberryProcessor& p) { setParam (p, params::mode, (float) (int) Mode::dual); }, -14.0f, 0.75f,
      [] (MulberryEditor& e) { openGrownTip (e, e.getTipManual(), params::time); } },
    { "42-grown-tip-deck", [] (MulberryProcessor& p) { p.getUiState().setProperty (uistate::advancedOpen, true, nullptr); }, -14.0f, 1.0f,
      [] (MulberryEditor& e) { openGrownTip (e, e.getTipManual(), params::driveCircuit); } },
    { "43-studio-grown-tip", [] (MulberryProcessor& p) { setParam (p, params::mode, (float) (int) Mode::pingPong); }, -14.0f, 1.0f,
      [] (MulberryEditor& e) { openGrownTip (e, e.getTipManual(), params::mode); }, true, true },
    { "44-studio-grown-tip-75", nullptr, -14.0f, 0.75f,
      [] (MulberryEditor& e) { openGrownTip (e, e.getTipManual(), params::paramB); }, false, true },
};

void timeRendering (ViewMode view)
{
    std::printf ("-- %s view --\n", toString (view).toRawUTF8());
    MulberryProcessor processor;
    processor.getUiState().setProperty (uistate::view, toString (view), nullptr);
    auto editor = std::make_unique<MulberryEditor> (processor);
    editor->setVisible (true);
    timeRepaints (*editor);

    if (view == ViewMode::panel)
    {
        auto& map = editor->getMainPanel().getEchoMap();
        map.fillHistoryForSnapshot (-12.0f);
        const auto start = juce::Time::getMillisecondCounterHiRes();
        for (int i = 0; i < 20; ++i)
            juce::ignoreUnused (map.createComponentSnapshot (map.getLocalBounds(), true, 1.0f));
        std::printf ("echo map (live): %.2f ms per repaint\n", (juce::Time::getMillisecondCounterHiRes() - start) / 20.0);

        // The duck strip's region, lit, as its repaint draws it: the panel behind it and the strip.
        setParam (processor, params::duck, 1.0f);
        processor.getMeters().duckGain.store (juce::Decibels::decibelsToGain (-9.0f));
        editor->animateFrame (0.0);
        auto& strip = editor->getMainPanel().getDuckStrip();
        const auto region = strip.getBounds();
        juce::ignoreUnused (editor->getMainPanel().createComponentSnapshot (region, true, 1.0f));   // the panel's cache at 1x
        const auto stripStart = juce::Time::getMillisecondCounterHiRes();

        for (int i = 0; i < 20; ++i)
            juce::ignoreUnused (editor->getMainPanel().createComponentSnapshot (region, true, 1.0f));

        std::printf ("duck strip (ducking): %.3f ms per repaint\n", (juce::Time::getMillisecondCounterHiRes() - stripStart) / 20.0);
        setParam (processor, params::duck, 0.0f);
        processor.getMeters().duckGain.store (1.0f);
        editor->animateFrame (0.0);
    }

    auto& meters = processor.getMeters();
    timeFrames ([&] (int i)
    {
        meters.wetRms.store (0.1f + 0.08f * std::sin ((float) i * 0.1f));
        editor->animateFrame ((double) i / 60.0);
    });

    if (view == ViewMode::panel)
    {
        // Ducking: the strip follows a moving reduction on every frame.
        setParam (processor, params::duck, 1.0f);
        std::printf ("Duck on, ducking (0-12 dB):\n");
        timeFrames ([&] (int i)
        {
            meters.duckGain.store (juce::Decibels::decibelsToGain (-6.0f - 6.0f * std::sin ((float) i * 0.1f)));
            editor->animateFrame ((double) (600 + i) / 60.0);
        });
    }
}

/** The help card's manual section (common/DESIGN.md, Manual, The section view) as the Tip's last section: Mulberry's
    Tip palette on its bubble, 340 px wide, at most 60 % of the window tall. */
void renderManualScenes (const juce::File& dir)
{
    using myzel::ui::ManualLook;
    const auto& pal = myzel::ui::Theme::palette();
    const auto look = ManualLook::family (pal);
    const ManualCard card { pal.headerBottom, pal.bubbleFill, pal.bubbleEdge.withMultipliedAlpha (0.8f), 5.0f, 11, 7, 340, 348 };

    saveManualScene (dir, { "manual-01-time-centre", "time-centre", {}, {}, {}, 0.0f, true }, look, card);
    saveManualScene (dir, { "manual-02-loop-end", "the-loop-left-top-row", {}, {}, "Feedback", 1.0f, false }, look, card);
    saveManualScene (dir, { "manual-03-loop-feedback", "the-loop-left-top-row", {}, {}, "Feedback", 0.0f, true }, look, card);
    saveManualScene (dir, { "manual-04-machines", "the-machines", {}, {}, {}, 0.0f, false }, look, card);
    saveManualScene (dir, { "manual-06-feedback-row", "the-loop-left-top-row", "Feedback", {}, {}, 0.0f, true }, look, card);
    saveManualScene (dir, { "manual-05-subset", {}, {}, manualSubsetSample(), "Dual", 0.0f, true }, look,
                     { pal.headerBottom, pal.bubbleFill, pal.bubbleEdge.withMultipliedAlpha (0.8f), 5.0f, 11, 7, 340, 1000 });
}

/** The tooltip sheet: Mulberry's kinds of tip as the kit draws them, then two kit patterns Mulberry does not use. */
std::vector<myzel::ui::Tip> tipSheet()
{
    namespace tips = mulberry::ui::tips;
    using mulberry::ui::PanelController;
    using myzel::ui::Tip;

    return {
        PanelController::machineTip (M::rack),
        tips::panelDrag (PanelController::timeTip (Mode::dual)),
        tips::catchesAt (tips::output(), tips::catchesAt0dB),
        tips::duck().withGesture (Tip::Gesture::advanced, tips::duckHint).withState (Tip::State::on),
        tips::feedback(),
        tips::drive().withGesture (Tip::Gesture::advanced, tips::circuitHint),
        tips::hold().withGesture (Tip::Gesture::advanced, tips::holdModeHint).withState (Tip::State::off),
        PanelController::machineTip (M::reel),
        tips::studioTyping (PanelController::timeTip (Mode::single)),
        PanelController::characterTip (M::clean, false),
        tips::mode(),
        tips::holdMode(),
        PanelController::circuitTip (M::oilCan),
        tips::bypass().withState (Tip::State::off),
        Tip ("Save your changes.").withTitle ("Save").withContext ("Factory presets can't be overwritten, so you'll be asked for a new name."),
        Tip ("Bypass the echo. With Trails on, the echoes ring out naturally."),
        Tip ("Previous preset"),
        Tip().withTag ("Dual mode"),
        Tip().withTitle ("Wobble").withState (Tip::State::on),
        Tip ("A title that is longer than the room the tag leaves it.").withTitle ("Cross-feed between the left and right echoes")
            .withTag ("Dual mode, Ping-Pong mode", Tip::Icon::chip),
        Tip ("A bright steel plate, dense from the first moment.").withTitle ("Plate").withTag ("Algorithm")
            .withGoodFor ({ "vocals", "snare", "clean guitar" }),
        Tip ("What gets saturated.").withTitle ("Stereo")
            .withChoice ("L/R", "Everything.")
            .withChoice ("Mid", "Only the centre; the image stays steady.")
            .withChoice ("Side", "Only the sides, for width.")
            .withChoice ("M/S", "Both, each with its own drive."),
    };
}

} // namespace

int main (int argc, char* argv[])
{
    return runSnapshotTool (argc, argv, {
        .pluginName = "Mulberry",
        .makeProcessor = [] { return std::make_unique<MulberryProcessor>(); },
        .runSelfTest = runUiSelfTest,
        .renderScenes = [] (const juce::File& dir)
        {
            renderManualScenes (dir);
            for (const auto& scene : scenes)
                runScene (scene, dir);

            namespace tips = mulberry::ui::tips;
            using mulberry::ui::PanelController;
            saveTipSheet (dir, "45-tips-manual-line", { tips::feedback(), PanelController::machineTip (M::reel),
                                                       PanelController::modeAmountTip (Mode::pattern) });
        },
        .timeRendering = []
        {
            timeRendering (ViewMode::panel);
            timeRendering (ViewMode::studio);
        },
        .tipSheet = tipSheet,
    });
}
