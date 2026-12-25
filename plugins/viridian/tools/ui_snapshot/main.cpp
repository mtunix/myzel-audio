/*
    ViridianUiSnapshot: renders the editor to PNG files for visual review (headless with xvfb-run).

    Usage: ViridianUiSnapshot <output dir> [--leakcheck] [--selftest] [--tips]
*/

#include "plugin/PluginProcessor.h"
#include "ui/SlotFace.h"
#include "ui/Texts.h"
#include "ui/UiState.h"
#include "ui/ViridianEditor.h"

#include "SelfTest.h"

#include "common/testing/SnapshotTool.h"
#include "common/testing/TipManualChecks.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace
{
using namespace myzel::testing;
using viridian::ViridianEditor;
using viridian::ViridianProcessor;
using viridian::Control;
using viridian::Model;
namespace params = viridian::params;
namespace uistate = viridian::ui::uistate;

const auto studioView = viridian::ui::toString (viridian::ui::ViewMode::studio);

/** Pink-ish programme through the processor, so the meters and the analyser show real levels. */
void play (ViridianProcessor& p, float level)
{
    constexpr int block = 512;
    // As a host does: prepareToPlay() alone leaves getSampleRate() at 0, and the analyser off.
    p.setRateAndBufferSizeDetails (48000.0, block);
    p.prepareToPlay (48000.0, block);
    juce::Random random (7);
    std::array<float, 3> b {};
    juce::AudioBuffer<float> buffer (2, block);
    juce::MidiBuffer midi;
    for (int n = 0; n < 96; ++n)
    {
        for (int i = 0; i < block; ++i)
        {
            const auto white = random.nextFloat() * 2.0f - 1.0f;
            b[0] = 0.99765f * b[0] + white * 0.0990460f;
            b[1] = 0.96300f * b[1] + white * 0.2965164f;
            b[2] = 0.57000f * b[2] + white * 1.0526913f;
            const auto x = level * 0.18f * (b[0] + b[1] + b[2] + white * 0.1848f);
            buffer.setSample (0, i, x);
            buffer.setSample (1, i, x);
        }
        p.processBlock (buffer, midi);
    }
}

void runFrames (ViridianEditor& editor, int frames)
{
    for (int i = 0; i < frames; ++i)
        editor.animateFrame ((double) i / 60.0);
}

struct Scene
{
    const char* name;
    std::function<void (ViridianProcessor&)> setup;
    float level = 0.5f;             // programme level; 0: silence
    float editorScale = 1.0f;
    std::function<void (ViridianEditor&)> after = nullptr;
    bool alsoRetina = false;
};

void runScene (const Scene& scene, const juce::File& dir)
{
    ViridianProcessor processor;
    processor.getUiState().setProperty (uistate::scale, scene.editorScale, nullptr);
    resetParams (processor);
    if (scene.setup != nullptr)
        scene.setup (processor);

    auto editor = std::make_unique<ViridianEditor> (processor);
    editor->setVisible (true);
    if (scene.level > 0.0f)
        play (processor, scene.level);
    runFrames (*editor, 14);
    if (scene.after != nullptr)
        scene.after (*editor);

    saveScene (*editor, dir, scene.name, scene.alsoRetina);
    editor.reset();
}

/** A factory preset, by name. */
std::function<void (ViridianProcessor&)> preset (const char* name, bool studio = false)
{
    return [name, studio] (ViridianProcessor& p)
    {
        const auto& all = viridian::ui::factoryPresets();
        for (size_t i = 0; i < all.size(); ++i)
            if (juce::String (all[i].name) == name)
                p.getPresets().load ((int) i);
        if (studio)
            p.getUiState().setProperty (uistate::view, studioView, nullptr);
    };
}

void setPosition (ViridianProcessor& p, Control c, float position) { setParam (p, params::controlId (c), position); }

const std::vector<Scene> scenes {
    { "01-default", nullptr, 0.0f, 1.0f, nullptr, true },
    { "02-inductor", preset ("Vocal Presence"), 0.5f, 1.0f, nullptr, true },
    { "03-passive", preset ("Low End Trick"), 0.5f, 1.0f, nullptr, true },
    { "04-proportional", preset ("Kick Knock") },
    { "05-console", preset ("Snare Crack") },
    { "06-mastering", preset ("Gentle Smile") },
    { "07-console-tight-telephone", preset ("Telephone") },
    { "08-advanced-open", [] (ViridianProcessor& p)
      {
          preset ("Mix Bus Lift") (p);
          p.getUiState().setProperty (uistate::advancedOpen, true, nullptr);
          p.getUiState().setProperty (uistate::analyserMode, 2, nullptr);
          setParam (p, params::tolerance, 35.0f);
      }, 0.5f, 1.0f, nullptr, true },
    { "09-hover", preset ("Box Out"), 0.5f, 1.0f, [] (ViridianEditor& e)
      {
          e.getMainPanel().findKnob (params::hmGain)->setHoverForSnapshot (true);
          e.getMainPanel().getCurveDisplay().setHoverForSnapshot ({ 430.0f, 90.0f });
      } },
    { "10-bypass", [] (ViridianProcessor& p) { preset ("Bass Growl") (p); setParam (p, params::bypass, 1.0f); } },
    { "11-eq-out", [] (ViridianProcessor& p) { preset ("Bass Growl") (p); setParam (p, params::eqIn, 0.0f); } },
    { "11b-auto-gain-off", [] (ViridianProcessor& p) { preset ("Bass Growl") (p); setParam (p, params::autoGain, 0.0f); } },
    { "12-scale-75", preset ("Vocal Presence"), 0.5f, 0.75f },
    { "13-scale-200", preset ("Vocal Presence"), 0.5f, 2.0f },
    { "14-wide-range", [] (ViridianProcessor& p)
      {
          setParam (p, params::model, (float) Model::console);
          setPosition (p, Control::lowGain, 1.0f);
          setPosition (p, Control::lmGain, 0.0f);
          setPosition (p, Control::hmGain, 1.0f);
          setPosition (p, Control::highGain, 1.0f);
      } },

    // The studio view.
    { "20-studio", preset ("Vocal Presence", true), 0.5f, 1.0f, nullptr, true },
    { "21-studio-mastering", preset ("Piano Clarity", true), 0.5f, 1.0f, nullptr, true },
    { "22-studio-passive", preset ("Mix Bus Lift", true) },
    { "23-studio-node-hover", [] (ViridianProcessor& p)
      {
          preset ("Snare Crack", true) (p);
          p.getUiState().setProperty (uistate::analyserMode, 2, nullptr);
      }, 0.5f, 1.0f, [] (ViridianEditor& e)
      {
          auto& graph = e.getStudioPanel().getGraph();
          if (const auto at = graph.getNodePosition (viridian::Slot::highMid))
              graph.setHoverForSnapshot (*at);
          runFrames (e, 1);
      }, true },
    { "24-studio-proportional", preset ("Centre Mud Cut", true) },
    { "25-studio-bypass", [] (ViridianProcessor& p) { preset ("Bass Slot", true) (p); setParam (p, params::bypass, 1.0f); } },
    { "26-studio-75", preset ("Vocal Presence", true), 0.5f, 0.75f },

    // The grown Tip (F1).
    { "30-grown-tip", preset ("Low End Trick"), 0.5f, 1.0f, [] (ViridianEditor& e) { openGrownTip (e, e.getTipManual(), params::model); }, true },
    { "31-studio-grown-tip", preset ("Vocal Presence", true), 0.5f, 1.0f, [] (ViridianEditor& e) { openGrownTip (e, e.getTipManual(), params::drive); } },
};

void timeRendering()
{
    ViridianProcessor processor;
    preset ("Vocal Presence") (processor);
    auto editor = std::make_unique<ViridianEditor> (processor);
    editor->setVisible (true);
    play (processor, 0.5f);

    timeRepaints (*editor);
    timeFrames ([&] (int i)
    {
        // The dearest frame: a knob moves, so the curve is designed again.
        setPosition (processor, Control::lowGain, 0.5f + 0.3f * std::sin ((float) i * 0.1f));
        editor->animateFrame ((double) i / 60.0);
    });
}

/** The tooltip sheet: every model, every kind of slot control, then the panel's other tips. */
std::vector<myzel::ui::Tip> tipSheet()
{
    namespace tips = viridian::ui::tips;
    namespace slotface = viridian::ui::slotface;
    using State = myzel::ui::Tip::State;

    std::vector<myzel::ui::Tip> sheet;
    for (const auto& m : viridian::modelInfos())
        sheet.push_back (slotface::modelTip (m.model));

    for (const auto& t : { slotface::controlTip (Model::passive, false, Control::lowQ),
                           slotface::controlTip (Model::passive, false, Control::hpfFreq),
                           slotface::controlTip (Model::inductor, false, Control::lmFreq),
                           slotface::controlTip (Model::inductor, false, Control::highFreq),
                           slotface::controlTip (Model::proportional, false, Control::lowShape),
                           tips::catchesAt (slotface::controlTip (Model::console, true, Control::lmGain), tips::catchesAt0dB),
                           slotface::altTip (Model::console).withState (State::on),
                           slotface::altTip (Model::mastering),
                           tips::panelDrag (tips::drive()),
                           tips::catchesAt (tips::output(), tips::catchesAt0dB),
                           tips::stereo(),
                           tips::autoGain().withState (State::on),
                           tips::eqIn().withState (State::on),
                           tips::tolerance(),
                           tips::noise(),
                           tips::analyserMode(),
                           tips::analyserSpeed(),
                           tips::curveWindow(),
                           tips::curveGraph(),
                           tips::meters(),
                           tips::advanced(),
                           tips::bypass().withState (State::off),
                           tips::settings() })
        sheet.push_back (t);
    return sheet;
}

} // namespace

int main (int argc, char* argv[])
{
    // VIRIDIAN_SCENE=<part of a name> renders only those scenes.
    const auto only = juce::SystemStats::getEnvironmentVariable ("VIRIDIAN_SCENE", {});
    return runSnapshotTool (argc, argv, {
        .pluginName = "Viridian",
        .makeProcessor = [] { return std::make_unique<ViridianProcessor>(); },
        .runSelfTest = runUiSelfTest,
        .renderScenes = [&only] (const juce::File& dir)
        {
            for (const auto& scene : scenes)
                if (only.isEmpty() || juce::String (scene.name).contains (only))
                    runScene (scene, dir);
        },
        .timeRendering = [&only] { if (only.isEmpty()) timeRendering(); },
        .tipSheet = tipSheet,
    });
}
