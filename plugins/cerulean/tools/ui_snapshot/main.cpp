/*
    CeruleanUiSnapshot: renders the editor to PNG files for visual review (headless with xvfb-run).

    Usage: CeruleanUiSnapshot <output dir> [--leakcheck] [--selftest]
*/

#include "plugin/PluginProcessor.h"
#include "ui/CeruleanEditor.h"
#include "ui/FactoryPresets.h"
#include "ui/PanelController.h"
#include "ui/Texts.h"
#include "ui/UiState.h"

#include "SelfTest.h"

#include "common/testing/SnapshotTool.h"
#include "common/testing/TipManualChecks.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace
{
using namespace myzel::testing;
using cerulean::CeruleanEditor;
using cerulean::CeruleanProcessor;
namespace params = cerulean::params;
namespace uistate = cerulean::ui::uistate;
using cerulean::ui::ViewMode;

void runFrames (CeruleanEditor& editor, int frames, double start = 0.0)
{
    for (int i = 0; i < frames; ++i)
        editor.animateFrame (start + (double) i / 60.0);
}

struct Scene
{
    const char* name;
    std::function<void (CeruleanProcessor&)> setup;
    float livePeakDb = -14.0f;     // synthetic phrase in the tail display (below -66 = none)
    float editorScale = 1.0f;
    std::function<void (CeruleanEditor&)> after;
    bool alsoRetina = false;
    bool studio = false;
    float inDb = -18.0f, outDb = -14.0f, reductionDb = 0.0f;   // studio meters; reductionDb also the panel's duck strip
};

void runScene (const Scene& scene, const juce::File& dir)
{
    CeruleanProcessor processor;
    processor.getUiState().setProperty (uistate::scale, scene.editorScale, nullptr);
    processor.getUiState().setProperty (uistate::view, toString (scene.studio ? ViewMode::studio : ViewMode::panel), nullptr);
    resetParams (processor);

    if (scene.setup != nullptr)
        scene.setup (processor);

    if (! scene.studio && scene.reductionDb > 0.0f)
        processor.getMeters().duckGain.store (juce::Decibels::decibelsToGain (-scene.reductionDb));

    auto editor = std::make_unique<CeruleanEditor> (processor);
    editor->setVisible (true);

    runFrames (*editor, 120);

    if (scene.studio)
    {
        auto& studio = editor->getStudioPanel();

        if (scene.livePeakDb > -66.0f)
            studio.getTail().fillHistoryForSnapshot (scene.livePeakDb, 0.4f);

        studio.getMeters().setLevelsForSnapshot ({ scene.inDb, scene.livePeakDb - 3.0f, scene.outDb }, scene.reductionDb);
    }
    else if (scene.livePeakDb > -66.0f)
        editor->getMainPanel().getTail().fillHistoryForSnapshot (scene.livePeakDb, 0.4f);

    if (scene.after != nullptr)
        scene.after (*editor);

    saveScene (*editor, dir, scene.name, scene.alsoRetina);
    editor.reset();
}

using A = cerulean::Algorithm;

void algorithm (CeruleanProcessor& p, A a)
{
    setParam (p, params::algorithm, (float) (int) a);
}

const std::vector<Scene> scenes {
    { "01-default", nullptr, -15.0f, 1.0f, nullptr, true },

    { "02-halo-shimmer", [] (CeruleanProcessor& p)
      {
          algorithm (p, A::halo);
          setParam (p, params::decay, 9.0f);
          setParam (p, params::preDelay, 45.0f);
          setParam (p, params::size, 72.0f);
          setParam (p, params::mod, 48.0f);
          setParam (p, params::tone, 2.0f);
          setParam (p, params::paramA, 75.0f);
          setParam (p, params::paramB, 62.0f);
          setParam (p, params::mix, 42.0f);
          setParam (p, params::lowEnd, 1.4f);
      },
      -12.0f, 1.0f, nullptr, true },

    { "03-frozen", [] (CeruleanProcessor& p)
      {
          algorithm (p, A::nimbus);
          setParam (p, params::decay, 14.0f);
          setParam (p, params::size, 80.0f);
          setParam (p, params::paramA, 80.0f);
          setParam (p, params::freeze, 1.0f);
          setParam (p, params::mix, 55.0f);
      },
      -10.0f, 1.0f, nullptr },

    { "04-echo-synced", [] (CeruleanProcessor& p)
      {
          algorithm (p, A::echo);
          setParam (p, params::echoSync, 1.0f);
          setParam (p, params::echoNote, 6.0f);
          setParam (p, params::decay, 2.6f);
          setParam (p, params::paramB, 58.0f);
          setParam (p, params::duck, 1.0f);
          setParam (p, params::preDelaySync, 1.0f);
          setParam (p, params::preDelayNote, 2.0f);
      },
      -16.0f, 1.0f, nullptr },

    { "05-room", [] (CeruleanProcessor& p)
      {
          p.getPresets().setMixLocked (true);   // shows the padlock by MIX
          algorithm (p, A::room);
          setParam (p, params::decay, 0.8f);
          setParam (p, params::preDelay, 4.0f);
          setParam (p, params::size, 30.0f);
          setParam (p, params::paramA, 30.0f);
          setParam (p, params::paramB, 70.0f);
          setParam (p, params::tone, 3.0f);
          setParam (p, params::wetOnly, 1.0f);
      },
      -18.0f, 1.0f, nullptr },

    { "06-rise-swell", [] (CeruleanProcessor& p)
      {
          algorithm (p, A::rise);
          setParam (p, params::decay, 5.0f);
          setParam (p, params::paramA, 62.0f);
          setParam (p, params::paramB, 0.0f);
          setParam (p, params::tone, -3.5f);
          setParam (p, params::lowEnd, 0.7f);
      },
      -15.0f, 1.0f, nullptr },

    { "07-advanced", [] (CeruleanProcessor& p)
      {
          setParam (p, params::preDelaySync, 1.0f);
          setParam (p, params::inLowCut, 120.0f);
          setParam (p, params::duck, 1.0f);
          p.getUiState().setProperty (uistate::advancedOpen, true, nullptr);
      },
      -15.0f, 1.0f, nullptr, true },

    { "08-scale-75", nullptr, -15.0f, 0.75f, nullptr },

    { "09-advanced-75", [] (CeruleanProcessor& p) { p.getUiState().setProperty (uistate::advancedOpen, true, nullptr); },
      -15.0f, 0.75f, nullptr },

    { "10-scale-200", [] (CeruleanProcessor& p)
      {
          algorithm (p, A::plate);
          setParam (p, params::decay, 2.2f);
          setParam (p, params::tone, 3.5f);
          setParam (p, params::paramA, 70.0f);
      },
      -14.0f, 2.0f, nullptr },

    { "11-hover-readout", [] (CeruleanProcessor& p)
      {
          algorithm (p, A::choir);
          setParam (p, params::paramA, 37.0f);
          setParam (p, params::paramB, 70.0f);
          setParam (p, params::decay, 6.0f);
      },
      -15.0f, 1.0f,
      [] (CeruleanEditor& e)
      {
          if (auto* k = e.getMainPanel().findKnob (params::paramA))
              k->setHoverForSnapshot (true);
      } },

    { "17-advanced-hover", [] (CeruleanProcessor& p)
      {
          setParam (p, params::inLowCut, 120.0f);
          p.getUiState().setProperty (uistate::advancedOpen, true, nullptr);
      },
      -15.0f, 1.0f,
      [] (CeruleanEditor& e)
      {
          if (auto* k = e.getMainPanel().findKnob (params::inLowCut))
              k->setHoverForSnapshot (true);
      },
      true },

    { "12-relabel-crossfade", [] (CeruleanProcessor& p) { algorithm (p, A::spring); },
      -66.0f, 1.0f,
      [] (CeruleanEditor& e)
      {
          // Switch algorithm (Spring -> Halo) and stop half way through the legend crossfade.
          auto& key = e.getMainPanel().getAlgorithmKey (5);
          key.onClick();
          runFrames (e, 5, 2.0);
      } },

    { "14-bypass", [] (CeruleanProcessor& p)
      {
          setParam (p, params::bypass, 1.0f);
          setParam (p, params::size, 64.0f);
      },
      -24.0f, 1.0f, nullptr },

    { "15-duck-reduction", [] (CeruleanProcessor& p)
      {
          algorithm (p, A::plate);
          setParam (p, params::decay, 2.4f);
          setParam (p, params::duck, 1.0f);
          setParam (p, params::duckAmount, 12.0f);
      },
      -12.0f, 1.0f, nullptr, true, false, -18.0f, -14.0f, 9.0f },

    { "16-duck-reduction-75", [] (CeruleanProcessor& p)
      {
          algorithm (p, A::plate);
          setParam (p, params::decay, 2.4f);
          setParam (p, params::duck, 1.0f);
          setParam (p, params::duckAmount, 12.0f);
      },
      -12.0f, 0.75f, nullptr, false, false, -18.0f, -14.0f, 9.0f },

    { "13-save-dialog", nullptr, -15.0f, 1.0f,
      [] (CeruleanEditor& e)
      {
          cerulean::ui::InlineDialog::Options o;
          o.title = "Save preset";
          o.message = "Name your preset. It is stored as an XML file in your user preset folder.";
          o.withTextField = true;
          o.initialText = "Glass Cathedral";
          o.confirmLabel = "Save";
          e.getDialog().open (o);
      } },

    // The studio view.
    { "20-studio-default", nullptr, -15.0f, 1.0f, nullptr, true, true },

    { "21-studio-halo", [] (CeruleanProcessor& p)
      {
          algorithm (p, A::halo);
          setParam (p, params::decay, 9.0f);
          setParam (p, params::preDelay, 45.0f);
          setParam (p, params::size, 72.0f);
          setParam (p, params::mod, 48.0f);
          setParam (p, params::tone, 2.0f);
          setParam (p, params::paramA, 75.0f);
          setParam (p, params::paramB, 62.0f);
          setParam (p, params::mix, 42.0f);
          setParam (p, params::lowEnd, 1.4f);
      },
      -12.0f, 1.0f, nullptr, true, true, -14.0f, -9.0f },

    { "22-studio-frozen", [] (CeruleanProcessor& p)
      {
          algorithm (p, A::nimbus);
          setParam (p, params::decay, 14.0f);
          setParam (p, params::size, 80.0f);
          setParam (p, params::paramA, 80.0f);
          setParam (p, params::freeze, 1.0f);
          setParam (p, params::freezeMode, 1.0f);
          setParam (p, params::freezeLayer, 1.0f);
          setParam (p, params::mix, 55.0f);
      },
      -10.0f, 1.0f, nullptr, false, true },

    { "23-studio-echo-duck", [] (CeruleanProcessor& p)
      {
          p.getPresets().setMixLocked (true);   // shows the padlock by MIX
          algorithm (p, A::echo);
          setParam (p, params::echoSync, 1.0f);
          setParam (p, params::echoNote, 6.0f);
          setParam (p, params::decay, 2.6f);
          setParam (p, params::paramB, 58.0f);
          setParam (p, params::duck, 1.0f);
          setParam (p, params::preDelaySync, 1.0f);
          setParam (p, params::preDelayNote, 2.0f);
          setParam (p, params::inLowCut, 140.0f);
          setParam (p, params::inHighCut, 6500.0f);
      },
      -16.0f, 1.0f, nullptr, false, true, -9.0f, -7.5f, 8.5f },

    { "24-studio-room-hot", [] (CeruleanProcessor& p)
      {
          algorithm (p, A::room);
          setParam (p, params::decay, 0.8f);
          setParam (p, params::preDelay, 4.0f);
          setParam (p, params::size, 30.0f);
          setParam (p, params::paramA, 30.0f);
          setParam (p, params::paramB, 70.0f);
          setParam (p, params::tone, -3.0f);
          setParam (p, params::wetOnly, 1.0f);
          setParam (p, params::output, 4.5f);
      },
      -18.0f, 1.0f, nullptr, false, true, -3.0f, -2.0f },

    { "25-studio-scale-75", [] (CeruleanProcessor& p) { algorithm (p, A::spring); }, -15.0f, 0.75f, nullptr, false, true },

    { "26-studio-scale-200", [] (CeruleanProcessor& p)
      {
          algorithm (p, A::choir);
          setParam (p, params::paramA, 37.0f);
          setParam (p, params::paramB, 70.0f);
          setParam (p, params::decay, 6.0f);
      },
      -14.0f, 2.0f, nullptr, false, true },

    { "27-studio-text-entry", [] (CeruleanProcessor& p) { algorithm (p, A::plate); }, -15.0f, 1.0f,
      [] (CeruleanEditor& e)
      {
          if (auto* s = e.getStudioPanel().findSlider (params::decay))
              s->showTextEntry();
      }, false, true },

    { "29-studio-bypass", [] (CeruleanProcessor& p)
      {
          setParam (p, params::bypass, 1.0f);
          setParam (p, params::size, 64.0f);
      },
      -24.0f, 1.0f, nullptr, false, true },

    { "28-studio-save-dialog", nullptr, -15.0f, 1.0f,
      [] (CeruleanEditor& e)
      {
          cerulean::ui::InlineDialog::Options o;
          o.title = "Save preset";
          o.message = "Name your preset. It is stored as an XML file in your user preset folder.";
          o.withTextField = true;
          o.initialText = "Glass Cathedral";
          o.confirmLabel = "Save";
          e.getDialog().open (o);
      }, false, true },

    // The grown Tip (F1): a section on the panel, a deck row, the studio's, at 100 % and at the smallest scale.
    { "30-grown-tip", nullptr, -15.0f, 1.0f,
      [] (CeruleanEditor& e) { openGrownTip (e, e.getTipManual(), params::mix); }, true },
    { "31-grown-tip-75", nullptr, -15.0f, 0.75f,
      [] (CeruleanEditor& e) { openGrownTip (e, e.getTipManual(), params::decay); } },
    { "32-grown-tip-deck-row", [] (CeruleanProcessor& p) { p.getUiState().setProperty (uistate::advancedOpen, true, nullptr); }, -15.0f, 1.0f,
      [] (CeruleanEditor& e) { openGrownTip (e, e.getTipManual(), params::lowEnd); } },
    { "33-studio-grown-tip", [] (CeruleanProcessor& p) { algorithm (p, A::halo); }, -15.0f, 1.0f,
      [] (CeruleanEditor& e) { openGrownTip (e, e.getTipManual(), params::duckThreshold); }, true, true },
    { "34-studio-grown-tip-75", nullptr, -15.0f, 0.75f,
      [] (CeruleanEditor& e) { openGrownTip (e, e.getTipManual(), "algorithm"); }, false, true },
};

void timeRendering (ViewMode view)
{
    std::printf ("-- %s view --\n", toString (view).toRawUTF8());
    CeruleanProcessor processor;
    processor.getUiState().setProperty (uistate::view, toString (view), nullptr);
    auto editor = std::make_unique<CeruleanEditor> (processor);
    editor->setVisible (true);

    timeRepaints (*editor);

    // Tail display alone, with a live trace.
    if (view == ViewMode::panel)
    {
        auto& tail = editor->getMainPanel().getTail();
        tail.fillHistoryForSnapshot (-12.0f, 0.2f);
        const auto start = juce::Time::getMillisecondCounterHiRes();

        for (int i = 0; i < 20; ++i)
            juce::ignoreUnused (tail.createComponentSnapshot (tail.getLocalBounds(), true, 1.0f));

        std::printf ("tail display (live): %.2f ms per repaint\n", (juce::Time::getMillisecondCounterHiRes() - start) / 20.0);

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

/** The tooltip sheet: every algorithm, then one of each kind of Cerulean's tips, as the kit draws them. */
std::vector<myzel::ui::Tip> tipSheet()
{
    namespace tips = cerulean::ui::tips;
    using cerulean::Algorithm;
    using cerulean::ui::PanelController;
    using myzel::ui::Tip;

    std::vector<Tip> sheet;

    for (int i = 0; i < cerulean::numAlgorithms; ++i)
        sheet.push_back (PanelController::algorithmTip (static_cast<Algorithm> (i)));

    for (const auto& tip : {
             PanelController::characterTip (Algorithm::halo, false),
             tips::catchesAt (PanelController::characterTip (Algorithm::room, false), tips::catchesAtEven),
             PanelController::characterTip (Algorithm::billow, true),
             tips::panelDrag (tips::decay()),
             tips::studioTyping (tips::decay().withContext (tips::decayHandle).withGesture (Tip::Gesture::drag)),
             tips::catchesAt (tips::tone(), tips::catchesAtFlat),
             tips::freeze().withGesture (Tip::Gesture::advanced, tips::freezeModeHint).withState (Tip::State::off),
             tips::freezeMomentary().withGesture (Tip::Gesture::advanced, tips::latchModeHint),
             tips::duck().withGesture (Tip::Gesture::advanced, tips::duckHint).withState (Tip::State::on),
             tips::mod().withGesture (Tip::Gesture::advanced, tips::modRateHint),
             tips::size(),
             tips::preDelaySync().withState (Tip::State::off),
             tips::echoSync().withState (Tip::State::on),
             tips::freezeMode(),
             tips::latch(),
             tips::layer().withState (Tip::State::on),
             tips::catchesAt (tips::lowEnd(), tips::catchesAt1x),
             tips::lowCut(),
             tips::duckRelease(),
             tips::bpm(),
             tips::tailDisplay(),
             tips::tailGraph(),
             tips::meters(),
             tips::wet().withState (Tip::State::off),
             tips::bypass().withState (Tip::State::on),
             tips::mixLockOff().withState (Tip::State::off),
             Tip ("Previous preset"),
         })
        sheet.push_back (tip);

    return sheet;
}

} // namespace

int main (int argc, char* argv[])
{
    return runSnapshotTool (argc, argv, {
        .pluginName = "Cerulean",
        .makeProcessor = [] { return std::make_unique<CeruleanProcessor>(); },
        .runSelfTest = runUiSelfTest,
        .renderScenes = [] (const juce::File& dir)
        {
            for (const auto& scene : scenes)
                runScene (scene, dir);

            namespace tips = cerulean::ui::tips;
            saveTipSheet (dir, "35-tips-manual-line", { tips::panelDrag (tips::decay()),
                                                       tips::catchesAt (tips::lowEnd(), tips::catchesAt1x),
                                                       cerulean::ui::PanelController::algorithmTip (cerulean::Algorithm::halo) });
        },
        .timeRendering = []
        {
            timeRendering (ViewMode::panel);
            timeRendering (ViewMode::studio);
        },
        .tipSheet = tipSheet,
    });
}
