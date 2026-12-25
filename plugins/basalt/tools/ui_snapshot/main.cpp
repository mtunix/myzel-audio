/*
    BasaltUiSnapshot: renders the workbench editor to PNG files for visual review, times its frame clock and
    repaints, and runs the editor self-test (headless with xvfb-run).

    Usage: BasaltUiSnapshot <output dir> [--leakcheck] [--selftest]; BASALT_TIMING_ONLY=1 skips the scenes,
    BASALT_SCENES=<part of a name> renders only those.
*/

#include "common/ui/workbench/UserSettings.h"
#include "plugin/PluginProcessor.h"
#include "ui/BasaltEditor.h"
#include "ui/UiState.h"

#include "Capture.h"
#include "Programme.h"
#include "SelfTest.h"

#include "common/testing/SnapshotTool.h"

#include <ctime>

namespace
{
using namespace myzel::testing;
using basalt::BasaltEditor;
using basalt::BasaltProcessor;
namespace params = basalt::params;
namespace uistate = basalt::ui::uistate;
namespace wb = myzel::workbench;

constexpr double uiBudgetPercent = 5.0;

/** This thread's CPU time where the system gives it (the editor's own cost, whatever else the machine does), else wall time. */
double cpuMs()
{
   #if JUCE_LINUX
    timespec ts {};
    clock_gettime (CLOCK_THREAD_CPUTIME_ID, &ts);
    return (double) ts.tv_sec * 1000.0 + (double) ts.tv_nsec * 1.0e-6;
   #else
    return juce::Time::getMillisecondCounterHiRes();
   #endif
}

struct Scene
{
    juce::String name;
    wb::ThemeChoice theme = wb::ThemeChoice::dark;
    std::function<void (BasaltProcessor&)> setup {};
    std::function<void (BasaltEditor&)> after {};
    int width = BasaltEditor::defaultWidth, height = BasaltEditor::defaultHeight;
    float level = 0.2f;
    int channels = 2;
    double settle = 0.8;                // seconds of audio after `after`
    std::vector<float> scales { 1.0f };
    std::function<std::pair<juce::Component*, juce::PopupMenu> (BasaltEditor&)> menu {};
};

void runScene (const Scene& scene, const juce::File& dir)
{
    wb::userSettings::setTheme (scene.theme);
    wb::userSettings::setWindowSize ({ scene.width, scene.height });

    // On the heap: the chain's buffers are too large for the stack.
    auto owned = std::make_unique<BasaltProcessor>();
    auto& processor = *owned;
    if (scene.setup != nullptr)
        scene.setup (processor);

    Programme programme;
    programme.setLevel (scene.level);
    programme.prepare (processor, 512, scene.channels);
    programme.play (processor, 6.0);

    auto editor = std::make_unique<BasaltEditor> (processor);
    parkPointer (*editor);
    editor->addToDesktop (0);
    editor->setVisible (true);

    // Ahead of the vblank clock's own times, so these frames advance whatever it drew.
    auto time = 1.0e7;
    const auto play = [&] (double seconds)
    {
        for (int i = 0; i < juce::roundToInt (seconds * 60.0); ++i)
        {
            programme.play (processor, 1.0 / 60.0);
            // A solve gets a slice of wall time per call; finished within its frame, Threshold moves at the same sample on any machine.
            auto& learn = processor.getLearn();
            do
                learn.service();
            while (learn.state() == basalt::LearnState::solving);
            editor->animateFrame (time += 1.0 / 60.0);
        }
    };
    play (1.0);
    if (scene.after != nullptr)
        scene.after (*editor);
    play (scene.settle);

    for (const auto scale : scene.scales)
    {
        const auto suffix = juce::approximatelyEqual (scale, 1.0f) ? juce::String()
                          : juce::approximatelyEqual (scale, 2.0f) ? juce::String ("@2x")
                          : "@" + juce::String (juce::roundToInt (scale * 100.0f)) + "pct";
        const auto file = dir.getChildFile (scene.name + suffix + ".png");
        if (scene.menu != nullptr)
        {
            auto [target, menu] = scene.menu (*editor);
            writePng (snapshotWithMenu (*editor, *target, menu, scale), file);
        }
        else
        {
            writePng (editor->createComponentSnapshot (editor->getLocalBounds(), true, scale), file);
        }
    }
    editor->removeFromDesktop();
    editor.reset();
}

void set (BasaltProcessor& p, std::initializer_list<std::pair<const char*, float>> values)
{
    for (const auto& [id, value] : values)
        setParam (p, id, value);
}

/** F1 on a control under the pointer: the help grown into its manual section. */
void grow (BasaltEditor& e, juce::Component& c, const char* helpId)
{
    e.showHelp (&c, e.getController().help (helpId), false);
    e.openManual (&c, e.getController().help (helpId), false);
}

std::vector<Scene> scenes()
{
    using T = wb::ThemeChoice;
    using P = BasaltProcessor;
    using E = BasaltEditor;
    std::vector<Scene> s;

    for (const auto theme : { T::dark, T::light })
    {
        const juce::String suffix = theme == T::dark ? "-dark" : "-light";
        s.push_back ({ .name = "01-default" + suffix, .theme = theme, .scales = { 1.0f, 1.5f, 2.0f } });
        s.push_back ({ .name = "02-minimum" + suffix, .theme = theme, .width = E::minWidth, .height = E::minHeight });
        s.push_back ({ .name = "03-upward" + suffix, .theme = theme,
                       .setup = [] (P& p) { set (p, { { params::model, 5.0f }, { params::threshold, -16.0f }, { params::floor, -50.0f }, { params::ratio, 2.0f } }); } });
        s.push_back ({ .name = "04-key-eq" + suffix, .theme = theme,
                       .setup = [] (P& p)
                       {
                           p.getUiState().setProperty (uistate::keyEqShown, true, nullptr);
                           set (p, { { params::keyHpf, 120.0f }, { params::keyBellFreq, 2500.0f }, { params::keyBellGain, 6.0f }, { params::threshold, -30.0f } });
                       } });
        s.push_back ({ .name = "05-bypass" + suffix, .theme = theme, .setup = [] (P& p) { set (p, { { params::threshold, -30.0f }, { params::bypass, 1.0f } }); } });
        s.push_back ({ .name = "06-learned" + suffix, .theme = theme,
                       .after = [] (E& e) { e.getController().getProcessor().getLearn().start(); }, .settle = 10.0 });
        s.push_back ({ .name = "07-advanced" + suffix, .theme = theme,
                       .setup = [] (P& p)
                       {
                           p.getUiState().setProperty (uistate::advancedOpen, true, nullptr);
                           set (p, { { params::character, 1.0f }, { params::driveLink, 1.0f }, { params::drive, 9.0f }, { params::lookahead, 5.0f } });
                       } });
    }

    const char* modelNames[] { "clean", "vca", "fet", "opto", "vari-mu" };
    for (int m = 1; m < 5; ++m)
        s.push_back ({ .name = juce::String ("08-model-") + modelNames[m],
                       .setup = [m] (P& p) { set (p, { { params::model, (float) m }, { params::threshold, -30.0f }, { params::vcaDetector, 1.0f }, { params::autoGain, 1.0f } }); } });

    s.push_back ({ .name = "09-listening", .after = [] (E& e) { e.getController().getProcessor().getLearn().start(); }, .settle = 4.0 });
    s.push_back ({ .name = "10-no-levels", .setup = [] (P& p) { p.getUiState().setProperty (uistate::levelsShown, false, nullptr); } });
    s.push_back ({ .name = "11-mono", .channels = 1 });
    s.push_back ({ .name = "12-quiet", .level = 0.02f });
    s.push_back ({ .name = "13-large", .width = 1600, .height = 900 });
    s.push_back ({ .name = "14-wide-low", .width = 1700, .height = 540 });
    s.push_back ({ .name = "15-minimum-advanced", .setup = [] (P& p) { p.getUiState().setProperty (uistate::advancedOpen, true, nullptr); },
                   .width = E::minWidth, .height = E::minHeight });
    s.push_back ({ .name = "16-minimum-key-eq", .theme = T::light, .setup = [] (P& p) { p.getUiState().setProperty (uistate::keyEqShown, true, nullptr); },
                   .width = E::minWidth, .height = E::minHeight });
    s.push_back ({ .name = "17-menu-settings", .menu = [] (E& e) { return std::pair<juce::Component*, juce::PopupMenu> (&e.getHeader().getSettings(), e.settingsMenu()); } });
    s.push_back ({ .name = "18-menu-listen", .menu = [] (E& e) { return std::pair<juce::Component*, juce::PopupMenu> (&e.getControlBar().getListen(), e.getControlBar().listenMenu()); } });
    for (const auto theme : { T::dark, T::light })
        s.push_back ({ .name = juce::String ("19-manual") + (theme == T::dark ? "-dark" : "-light"), .theme = theme,
                       .after = [] (E& e) { grow (e, e.getControlBar().getLearn(), "learn"); } });
    s.push_back ({ .name = "20-focus", .theme = T::light, .after = [] (E& e) { e.getControlBar().getThreshold().grabKeyboardFocus(); } });
    return s;
}

//==============================================================================
/**
    The editor's cost at 200 % (the budget's case: PLAN.md, Performance budget): 600 frames of the frame clock with
    the programme playing, every part that asked for a repaint painted into an image at 2x, in this thread's CPU time.
*/
void timeDisplay (bool keyEq)
{
    wb::userSettings::setTheme (wb::ThemeChoice::dark);
    wb::userSettings::setWindowSize ({ BasaltEditor::defaultWidth, BasaltEditor::defaultHeight });

    auto owned = std::make_unique<BasaltProcessor>();
    auto& processor = *owned;
    processor.getUiState().setProperty (uistate::keyEqShown, keyEq, nullptr);
    Programme programme;
    programme.prepare (processor);
    programme.play (processor, 8.0);
    auto editor = std::make_unique<BasaltEditor> (processor);
    editor->setVisible (true);

    constexpr float scale = 2.0f;
    struct Target
    {
        juce::Component* part;
        std::function<std::uint32_t()> asked;
        std::function<juce::Rectangle<int>()> area {};     // what its frame's repaint covers, the whole part when empty
        juce::Image image {};
        std::uint32_t painted = 0;
        double ms = 0.0;
        int paints = 0;
    };
    std::vector<Target> targets;
    targets.push_back ({ &editor->getTimeline(), [&] { return editor->getTimeline().frameRepaints(); } });
    if (keyEq)
        targets.push_back ({ &editor->getKeyEq(), [&] { return editor->getKeyEq().frameRepaints(); }, [&] { return editor->getKeyEq().askedArea(); } });
    else
        targets.push_back ({ &editor->getCurve(), [&] { return editor->getCurve().frameRepaints(); }, [&] { return editor->getCurve().askedArea(); } });
    targets.push_back ({ &editor->getLevels(), [&] { return editor->getLevels().frameRepaints(); } });
    targets.push_back ({ &editor->getMeters(), [&] { return editor->getMeters().frameRepaints(); } });
    for (auto& t : targets)
        t.image = juce::Image (juce::Image::ARGB, juce::roundToInt ((float) t.part->getWidth() * scale),
                               juce::roundToInt ((float) t.part->getHeight() * scale), true);

    auto time = 1.0e7, clockMs = 0.0, paintMs = 0.0;
    constexpr int warmUp = 60, frames = 600;
    for (int i = 0; i < warmUp + frames; ++i)
    {
        programme.play (processor, 1.0 / 60.0);
        const auto t0 = cpuMs();
        editor->animateFrame (time += 1.0 / 60.0);
        if (i >= warmUp)
            clockMs += cpuMs() - t0;

        for (auto& t : targets)
        {
            if (t.asked() == t.painted)
                continue;
            t.painted = t.asked();
            const auto start = cpuMs();
            {
                juce::Graphics g (t.image);
                g.addTransform (juce::AffineTransform::scale (scale));
                if (t.area)
                    g.reduceClipRegion (t.area());
                t.part->paintEntireComponent (g, true);
            }
            if (i >= warmUp)
            {
                const auto ms = cpuMs() - start;
                paintMs += ms;
                t.ms += ms;
                ++t.paints;
            }
        }
    }

    for (const auto& t : targets)
        std::printf ("  %s: %d repaints in %d frames, %.3f ms each\n", t.part->getTitle().toRawUTF8(), t.paints, frames, t.paints > 0 ? t.ms / t.paints : 0.0);
    std::printf ("display at 200 %%%s: frame clock %.3f ms + repaints %.3f ms per frame = %.2f %% of a core at 60 fps (budget: under %.0f %%)\n",
                 keyEq ? ", Key EQ" : "", clockMs / frames, paintMs / frames, (clockMs + paintMs) / frames * 60.0 / 10.0, uiBudgetPercent);

    // A stopped transport: the host feeds silence; once the window has scrolled clear and the histogram emptied, nothing repaints.
    Programme silence;
    silence.setLevel (0.0f);
    silence.prepare (processor);
    const auto quiet = [&] (int n)
    {
        for (int i = 0; i < n; ++i)
        {
            silence.play (processor, 1.0 / 60.0);
            editor->animateFrame (time += 1.0 / 60.0);
        }
    };
    quiet (60 * 32);
    std::vector<std::uint32_t> before;
    for (const auto& t : targets)
        before.push_back (t.asked());
    const auto t0 = cpuMs();
    quiet (600);
    std::printf ("silence playing: %.4f ms per frame with the audio;", (cpuMs() - t0) / 600.0);
    for (size_t i = 0; i < targets.size(); ++i)
        std::printf (" %s %u", targets[i].part->getTitle().upToFirstOccurrenceOf (":", false, false).toRawUTF8(), targets[i].asked() - before[i]);
    std::printf (" repaints in 600 frames\n");

    if (! keyEq)
        timeRepaints (*editor);
}

} // namespace

int main (int argc, char* argv[])
{
    return runSnapshotTool (argc, argv, {
        .pluginName = "Basalt",
        .makeProcessor = [] { return std::make_unique<BasaltProcessor>(); },
        .runSelfTest = runUiSelfTest,
        .renderScenes = [] (const juce::File& dir)
        {
            if (juce::SystemStats::getEnvironmentVariable ("BASALT_TIMING_ONLY", {}).isNotEmpty())
                return;
            const auto only = juce::SystemStats::getEnvironmentVariable ("BASALT_SCENES", {});
            for (const auto& s : scenes())
                if (only.isEmpty() || s.name.contains (only))
                    runScene (s, dir);
        },
        .timeRendering = []
        {
            if (juce::SystemStats::getEnvironmentVariable ("BASALT_SCENES", {}).isNotEmpty())
                return;
            timeDisplay (false);
            timeDisplay (true);
        },
    });
}
