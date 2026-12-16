/*
    GalenaUiSnapshot: renders the workbench editor to PNG files for visual review, times its frame clock and
    repaints, and runs the editor self-test (headless with xvfb-run).

    Usage: GalenaUiSnapshot <output dir> [--leakcheck] [--selftest]; GALENA_TIMING_ONLY=1 skips the scenes.
*/

#include "common/ui/workbench/UserSettings.h"
#include "plugin/PluginProcessor.h"
#include "ui/GalenaEditor.h"
#include "ui/UiState.h"

#include "Capture.h"
#include "Programme.h"
#include "SelfTest.h"

#include "common/testing/SnapshotTool.h"

#include <ctime>

namespace
{
using namespace myzel::testing;
using galena::GalenaEditor;
using galena::GalenaProcessor;
namespace params = galena::params;
namespace uistate = galena::ui::uistate;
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
    int width = GalenaEditor::defaultWidth, height = GalenaEditor::defaultHeight;
    wb::ThemeChoice theme = wb::ThemeChoice::dark;
    std::function<void (GalenaProcessor&)> setup;
    std::function<void (GalenaEditor&)> after;
    std::function<void (GalenaEditor&)> opened;     // as the editor opens, before its second of audio
    double rate = 48000.0;
    float level = 1.0f;
    int channels = 2;
    std::vector<float> scales { 1.0f };
    std::function<std::pair<juce::Component*, juce::PopupMenu> (GalenaEditor&)> menu;    // drawn open under its field
    bool expectsCard = false;
};

int sceneFailures = 0;

void runScene (const Scene& scene, const juce::File& dir)
{
    wb::userSettings::setTheme (scene.theme);
    wb::userSettings::setWindowSize ({ scene.width, scene.height });

    // On the heap: the chain's buffers are too large for the stack.
    auto owned = std::make_unique<GalenaProcessor>();
    auto& processor = *owned;
    resetParams (processor);
    if (scene.setup != nullptr)
        scene.setup (processor);

    // Four seconds before the editor opens, then a second of audio and frames together, as in a host.
    Programme programme (scene.rate);
    programme.setLevel (scene.level);
    programme.prepare (processor, 512, scene.channels);
    programme.play (processor, 4.0);

    // The scene alone hovers and clocks: the real pointer parked off the window, vblank kept out of the frames.
    auto editor = std::make_unique<GalenaEditor> (processor);
    editor->stopVBlankClock();
    parkPointer (*editor);
    editor->addToDesktop (0);
    editor->setVisible (true);
    if (scene.opened != nullptr)
        scene.opened (*editor);
    auto time = 0.0;
    auto play = [&] (double seconds)
    {
        for (int i = 0; i < juce::roundToInt (seconds * 60.0); ++i)
        {
            programme.play (processor, 1.0 / 60.0);
            editor->animateFrame (time += 1.0 / 60.0);
        }
    };
    play (1.0);

    if (scene.after != nullptr)
        scene.after (*editor);

    // The help card needs its moment; the audio plays on.
    play (50.0 / 60.0);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (150);

    if (scene.expectsCard && ! editor->getHelpCard().isShowing())
    {
        std::printf ("FAILED: %s shows no help card\n", scene.name.toRawUTF8());
        ++sceneFailures;
    }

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

Scene scene (const juce::String& name, wb::ThemeChoice theme, std::function<void (GalenaProcessor&)> setup = nullptr,
             std::function<void (GalenaEditor&)> after = nullptr)
{
    Scene s;
    s.name = name;
    s.theme = theme;
    s.setup = std::move (setup);
    s.after = std::move (after);
    return s;
}

void hover (GalenaEditor& e, juce::Component& c, const char* helpId)
{
    e.showHelp (&c, e.getController().help (helpId), false);
}

/** F1 on a control under the pointer: the help grown into its manual section (common/DESIGN.md, Workbench). */
void grow (GalenaEditor& e, juce::Component& c, const char* helpId)
{
    hover (e, c, helpId);
    e.openManual (&c, e.getController().help (helpId), false);
}

std::vector<Scene> scenes()
{
    using T = wb::ThemeChoice;
    std::vector<Scene> s;

    for (const auto theme : { T::dark, T::light })
    {
        const juce::String suffix = theme == T::dark ? "-dark" : "-light";
        auto d = scene ("01-default" + suffix, theme);
        d.scales = { 0.75f, 1.0f, 1.5f, 2.0f };
        s.push_back (d);

        auto m = scene ("02-minimum" + suffix, theme);
        m.width = GalenaEditor::minWidth;
        m.height = GalenaEditor::minHeight;
        s.push_back (m);

        s.push_back (scene ("03-ceiling-low" + suffix, theme, [] (GalenaProcessor& p) { setParam (p, params::ceiling, -9.0f); }));
        s.push_back (scene ("04-delta" + suffix, theme, [] (GalenaProcessor& p) { setParam (p, params::delta, 1.0f); }));
        s.push_back (scene ("05-bypass" + suffix, theme, [] (GalenaProcessor& p) { setParam (p, params::bypass, 1.0f); }));
    }

    const char* modeNames[] { "hard", "soft", "smooth", "warm" };
    for (int m : { 0, 2, 3 })
        s.push_back (scene (juce::String ("06-mode-") + modeNames[m], T::dark, [m] (GalenaProcessor& p)
                            {
                                setParam (p, params::mode, (float) m);
                                setParam (p, params::ceiling, -4.0f);
                            }));

    s.push_back (scene ("07-auto-gain-off", T::dark, [] (GalenaProcessor& p)
                        {
                            setParam (p, params::autoGain, 0.0f);
                            setParam (p, params::ceiling, -6.0f);
                            setParam (p, params::output, -3.5f);
                        }));

    auto quiet = scene ("08-quiet", T::dark);
    quiet.level = 0.18f;
    s.push_back (quiet);

    auto mono = scene ("09-mono", T::dark);
    mono.channels = 1;
    s.push_back (mono);

    auto narrow = scene ("10-narrow", T::dark);
    narrow.width = GalenaEditor::minWidth;
    narrow.height = 640;
    s.push_back (narrow);

    auto wide = scene ("11-wide", T::dark);
    wide.width = 1700;
    wide.height = 560;
    s.push_back (wide);

    auto large = scene ("12-xl", T::light);
    large.width = 1380;
    large.height = 840;
    s.push_back (large);

    auto card = scene ("13-help-card", T::dark, nullptr, [] (GalenaEditor& e) { hover (e, e.getControlBar().getCeiling(), params::ceiling); });
    card.expectsCard = true;
    s.push_back (card);
    auto cardLight = scene ("14-help-card-light", T::light, nullptr, [] (GalenaEditor& e) { hover (e, e.getToolbar().getLive(), "osLive"); });
    cardLight.expectsCard = true;
    s.push_back (cardLight);

    auto liveMenu = scene ("15-menu-live", T::dark);
    liveMenu.menu = [] (GalenaEditor& e) { return std::pair<juce::Component*, juce::PopupMenu> (&e.getToolbar().getLive(), e.getToolbar().factorMenu (false)); };
    s.push_back (liveMenu);

    auto filterMenu = scene ("16-menu-filter-light", T::light);
    filterMenu.menu = [] (GalenaEditor& e) { return std::pair<juce::Component*, juce::PopupMenu> (&e.getToolbar().getFilter(), e.getToolbar().filterMenu()); };
    s.push_back (filterMenu);

    // 32× chosen for Live, the session at 96 kHz: the field shows the 16× in effect, the menu says why.
    auto capped = scene ("17-capped-96k", T::dark, [] (GalenaProcessor& p) { p.getOversampling().setLive (5); });
    capped.rate = 96000.0;
    capped.menu = [] (GalenaEditor& e) { return std::pair<juce::Component*, juce::PopupMenu> (&e.getToolbar().getLive(), e.getToolbar().factorMenu (false)); };
    s.push_back (capped);

    s.push_back (scene ("18-minimum-phase", T::dark, [] (GalenaProcessor& p) { p.getOversampling().setFilter (galena::OversamplingFilter::minimum); }));

    auto settings = scene ("19-menu-settings", T::dark);
    settings.menu = [] (GalenaEditor& e) { return std::pair<juce::Component*, juce::PopupMenu> (&e.getHeader().getSettings(), e.settingsMenu()); };
    s.push_back (settings);

    s.push_back (scene ("20-focus", T::light, nullptr, [] (GalenaEditor& e)
                        {
                            e.getControlBar().getOutput().grabKeyboardFocus();
                            setParam (e.getController().getProcessor(), params::output, 4.5f);
                        }));

    // A quiet bus (peaks about −9 dBFS) under a −6 dB Ceiling: Learn, pressed as the editor opens, brings it up into the Ceiling.
    auto learn = scene ("21-input-learn-dark", T::dark, [] (GalenaProcessor& p) { setParam (p, params::ceiling, -6.0f); });
    learn.level = 0.18f;
    learn.opened = [] (GalenaEditor& e) { e.getController().startLearn(); };
    s.push_back (learn);

    // Auto Gain off, Input as drive: the read-out says what switching it on would take back.
    s.push_back (scene ("22-input-drive", T::light, [] (GalenaProcessor& p)
                        {
                            setParam (p, params::autoGain, 0.0f);
                            setParam (p, params::input, 4.5f);
                            setParam (p, params::ceiling, -3.0f);
                        }));

    // The grown help card: Auto Gain has a section of its own, Ceiling a row of the Controls table.
    for (const auto row : { false, true })
        for (const auto theme : { T::dark, T::light })
            for (const auto minimum : { false, true })
            {
                auto grown = scene ("23-manual-" + juce::String (row ? "row" : "section") + (theme == T::dark ? "-dark" : "-light")
                                        + (minimum ? "-min" : ""),
                                    theme, [] (GalenaProcessor& p) { setParam (p, params::ceiling, -4.0f); },
                                    [row] (GalenaEditor& e)
                                    {
                                        if (row)
                                            grow (e, e.getControlBar().getCeiling(), params::ceiling);
                                        else
                                            grow (e, e.getControlBar().getAutoGain(), params::autoGain);
                                    });
                if (minimum)
                {
                    grown.width = GalenaEditor::minWidth;
                    grown.height = GalenaEditor::minHeight;
                }
                s.push_back (grown);
            }
    return s;
}

//==============================================================================
/**
    The editor's cost at 200 % (the budget's case: PLAN.md, UI): 600 frames of the frame clock with the programme
    playing, every part that asked for a repaint painted into an image at 2x, in this thread's CPU time.
*/
void timeDisplay()
{
    wb::userSettings::setTheme (wb::ThemeChoice::dark);
    wb::userSettings::setWindowSize ({ GalenaEditor::defaultWidth, GalenaEditor::defaultHeight });

    auto owned = std::make_unique<GalenaProcessor>();
    auto& processor = *owned;
    resetParams (processor);
    Programme programme;
    programme.prepare (processor);
    programme.play (processor, 4.0);

    auto editor = std::make_unique<GalenaEditor> (processor);
    editor->setVisible (true);

    constexpr float scale = 2.0f;
    struct Target
    {
        juce::Component* part;
        std::function<std::uint32_t()> asked;
        juce::Image image;
        std::uint32_t painted = 0;
        double ms = 0.0;
        int paints = 0;
    };

    auto& scope = editor->getScope();
    auto& meters = editor->getMeters();
    std::vector<Target> targets;
    targets.push_back ({ &scope, [&] { return scope.frameRepaints(); }, {} });
    targets.push_back ({ &meters, [&] { return meters.frameRepaints(); }, {} });
    for (auto& t : targets)
        t.image = juce::Image (juce::Image::ARGB, juce::roundToInt ((float) t.part->getWidth() * scale),
                               juce::roundToInt ((float) t.part->getHeight() * scale), true);

    auto time = 0.0, clockMs = 0.0, paintMs = 0.0;
    constexpr int warmUp = 60, frames = 600;

    for (int i = 0; i < warmUp + frames; ++i)
    {
        programme.play (processor, 1.0 / 60.0);

        const auto t0 = cpuMs();
        editor->animateFrame (time += 1.0 / 60.0);
        const auto t1 = cpuMs();
        if (i >= warmUp)
            clockMs += t1 - t0;

        for (auto& t : targets)
        {
            if (t.asked() == t.painted)
                continue;
            t.painted = t.asked();

            const auto start = cpuMs();
            {
                juce::Graphics g (t.image);
                g.addTransform (juce::AffineTransform::scale (scale));
                t.part->paintEntireComponent (g, true);
            }
            const auto ms = cpuMs() - start;
            if (i >= warmUp)
            {
                paintMs += ms;
                t.ms += ms;
                ++t.paints;
            }
        }
    }

    for (const auto& t : targets)
        std::printf ("  %s: %d repaints in %d frames, %.3f ms each\n", t.part->getTitle().toRawUTF8(), t.paints, frames,
                     t.paints > 0 ? t.ms / t.paints : 0.0);
    const auto perFrame = (clockMs + paintMs) / frames;
    std::printf ("display at 200 %%: frame clock %.3f ms + repaints %.3f ms per frame = %.2f %% of a core at 60 fps (budget: under %.0f %%)\n",
                 clockMs / frames, paintMs / frames, perFrame * 60.0 / 10.0, uiBudgetPercent);

    // Idle: no audio, nothing changes; after the meters have fallen, no part asks for a repaint.
    for (int i = 0; i < 600; ++i)
        editor->animateFrame (time += 1.0 / 60.0);
    const auto scopeBefore = scope.frameRepaints(), metersBefore = meters.frameRepaints();
    const auto idle0 = cpuMs();
    for (int i = 0; i < 600; ++i)
        editor->animateFrame (time += 1.0 / 60.0);
    std::printf ("idle: frame clock %.4f ms per frame, %u scope and %u meter repaints in 600 frames\n", (cpuMs() - idle0) / 600.0,
                 scope.frameRepaints() - scopeBefore, meters.frameRepaints() - metersBefore);

    // A stopped transport: the host feeds silence; once the window has scrolled clear, nothing repaints.
    Programme silence;
    silence.setLevel (0.0f);
    silence.prepare (processor);
    for (int i = 0; i < 360; ++i)
    {
        silence.play (processor, 1.0 / 60.0);
        editor->animateFrame (time += 1.0 / 60.0);
    }
    const auto scopeSilent = scope.frameRepaints(), metersSilent = meters.frameRepaints();
    auto silentMs = 0.0;
    for (int i = 0; i < 600; ++i)
    {
        silence.play (processor, 1.0 / 60.0);
        const auto t0 = cpuMs();
        editor->animateFrame (time += 1.0 / 60.0);
        silentMs += cpuMs() - t0;
    }
    std::printf ("silence playing: frame clock %.4f ms per frame, %u scope and %u meter repaints in 600 frames\n", silentMs / 600.0,
                 scope.frameRepaints() - scopeSilent, meters.frameRepaints() - metersSilent);

    timeRepaints (*editor);
}

} // namespace

int main (int argc, char* argv[])
{
    return runSnapshotTool (argc, argv, {
        .pluginName = "Galena",
        .makeProcessor = [] { return std::make_unique<GalenaProcessor>(); },
        .runSelfTest = runUiSelfTest,
        .renderScenes = [] (const juce::File& dir)
        {
            if (juce::SystemStats::getEnvironmentVariable ("GALENA_TIMING_ONLY", {}).isNotEmpty())
                return;
            for (const auto& s : scenes())
                runScene (s, dir);
            std::printf ("scenes: %s, %d failure%s\n", sceneFailures == 0 ? "PASS" : "FAIL", sceneFailures, sceneFailures == 1 ? "" : "s");
        },
        .timeRendering = [] { timeDisplay(); },
    });
}
