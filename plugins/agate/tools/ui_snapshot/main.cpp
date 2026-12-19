/*
    AgateUiSnapshot: renders the workbench editor to PNG files for visual review, times its frame clock and repaints,
    and runs the editor self-test (headless with xvfb-run). The views add scenes and checks from views/<view>/
    (Registry.h).

    Usage: AgateUiSnapshot <output dir> [--leakcheck] [--selftest] [--only <prefix>]; AGATE_TIMING_ONLY=1 skips the scenes.
*/

#include "Capture.h"
#include "Programme.h"
#include "Registry.h"
#include "SelfTest.h"

#include "common/testing/SnapshotTool.h"
#include "common/ui/workbench/UserSettings.h"
#include "plugin/Parameters.h"
#include "plugin/Presets.h"
#include "ui/UiState.h"

#include <cstdlib>
#include <ctime>

namespace
{
using namespace agate::snapshot;
using agate::AgateProcessor;
namespace params = agate::params;
namespace uistate = agate::ui::uistate;

constexpr double uiBudgetPercent = 5.0;
juce::String onlyPrefix;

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

int sceneFailures = 0;

void runScene (const Scene& scene, const juce::File& dir)
{
    wb::userSettings::setTheme (scene.theme);

    // The scene's setup goes in before the editor opens, as a session would bring it.
    Rig rig (scene.width, scene.height, scene.playing);
    auto& editor = rig.editor();
    parkPointer (editor);
    if (scene.setup != nullptr)
    {
        auto ui = rig.processor().getPresets().getUiState();
        scene.setup (rig.processor(), ui);
        rig.model().sessionRestored();
        editor.resized();
    }
    // Into the phrase: the second chord held, the trumpet's line over it.
    rig.play (scene.playing ? 2.2 + scene.seconds : scene.seconds);
    if (scene.after != nullptr)
        scene.after (editor);
    // After the scene's own edits, so the header shows the name with no unsaved dot.
    if (scene.named.isNotEmpty())
    {
        auto& host = rig.processor().getInstrumentHost();
        for (int i = 0; i < 5000 && ! host.isSettled(); ++i)
        {
            host.service();
            juce::Thread::sleep (1);
        }
        const auto saved = rig.processor().getPresets().manager().saveUserPreset (scene.named);
        if (saved.failed())
            check (false, scene.name + ": saved as " + scene.named + " (" + saved.getErrorMessage() + ")");
        Rig::pump (50);
        rig.frames (2);
    }

    rig.play (50.0 / 60.0);
    Rig::pump (150);

    for (const auto scale : scene.scales)
    {
        const auto suffix = juce::approximatelyEqual (scale, 1.0f) ? juce::String()
                          : juce::approximatelyEqual (scale, 2.0f) ? juce::String ("@2x")
                          : "@" + juce::String (juce::roundToInt (scale * 100.0f)) + "pct";
        const auto file = dir.getChildFile (scene.name + suffix + ".png");
        if (scene.menu != nullptr)
        {
            auto [target, menu] = scene.menu (editor);
            writePng (snapshotWithMenu (editor, *target, menu, scale), file);
        }
        else
            writePng (editor.createComponentSnapshot (editor.getLocalBounds(), true, scale), file);
    }
}

void selectZone (juce::ValueTree& ui, const juce::String& zone, const juce::String& group, const char* scope)
{
    ui.setProperty (uistate::scope, scope, nullptr);
    ui.setProperty (uistate::selectedGroups, group, nullptr);
    ui.setProperty (uistate::selectedZones, zone, nullptr);
}

/** The foundation's own scenes: the editor around the views (each view adds its own from views/<view>/). */
std::vector<Scene> editorScenes()
{
    using T = wb::ThemeChoice;
    std::vector<Scene> s;

    for (const auto theme : { T::dark, T::light })
    {
        const juce::String suffix = theme == T::dark ? "-dark" : "-light";
        auto d = scene ("editor-01-default" + suffix, theme);
        d.scales = { 1.0f, 2.0f };
        s.push_back (d);

        auto m = scene ("editor-02-minimum" + suffix, theme);
        m.width = AgateEditor::minWidth;
        m.height = AgateEditor::minHeight;
        s.push_back (m);

        s.push_back (scene ("editor-03-zone-scope" + suffix, theme, [] (AgateProcessor&, juce::ValueTree& ui)
                            { selectZone (ui, "z00000005", "g00000002", "zone"); }));

        s.push_back (scene ("editor-04-advanced" + suffix, theme, [] (AgateProcessor&, juce::ValueTree& ui)
                            {
                                ui.setProperty (uistate::advancedOpen, true, nullptr);
                                selectZone (ui, "", "g00000002", "group");
                            }));
    }

    auto compact = scene ("editor-05-compact", T::dark);
    compact.width = 1000;
    compact.height = 620;
    s.push_back (compact);

    auto wide = scene ("editor-06-wide", T::dark);
    wide.width = 1920;
    wide.height = 760;
    s.push_back (wide);

    auto xl = scene ("editor-07-xl", T::light);
    xl.width = 1680;
    xl.height = 1008;
    s.push_back (xl);

    const char* views[] { "quick", "map", "wave", "mod" };
    for (const auto* v : views)
        s.push_back (scene (juce::String ("editor-08-tab-") + v, T::dark, [v] (AgateProcessor&, juce::ValueTree& ui)
                            { ui.setProperty (uistate::displayView, v, nullptr); }));

    s.push_back (scene ("editor-09-browser", T::dark, [] (AgateProcessor&, juce::ValueTree& ui)
                        { ui.setProperty (uistate::sidebarMode, "browser", nullptr); }));
    s.push_back (scene ("editor-10-sidebar-closed", T::light, [] (AgateProcessor&, juce::ValueTree& ui)
                        { ui.setProperty (uistate::sidebarOpen, false, nullptr); }));
    s.push_back (scene ("editor-11-group-scope", T::dark, [] (AgateProcessor&, juce::ValueTree& ui)
                        { selectZone (ui, "", "g00000002", "group"); }));

    s.push_back (scene ("editor-12-help", T::dark, nullptr, [] (AgateEditor& e) { hover (e, e.getControlBar().getCutoff()); }));
    s.push_back (scene ("editor-13-focus", T::light, nullptr, [] (AgateEditor& e) { e.getControlBar().getCutoff().grabKeyboardFocus(); }));

    auto settings = scene ("editor-14-menu-settings", T::dark);
    settings.menu = [] (AgateEditor& e) { return std::pair<juce::Component*, juce::PopupMenu> (&e.getHeader().getSettings(), e.settingsMenu()); };
    s.push_back (settings);

    auto filter = scene ("editor-15-menu-filter-type", T::light);
    filter.menu = [] (AgateEditor& e) { return std::pair<juce::Component*, juce::PopupMenu> (&e.getControlBar().getFilterType(), e.getControlBar().filterTypeMenu()); };
    s.push_back (filter);

    auto presets = scene ("editor-16-menu-instruments", T::dark);
    presets.menu = [] (AgateEditor& e) { return std::pair<juce::Component*, juce::PopupMenu> (&e.getHeader().getPresetName(), e.getPresetMenus().presetMenu()); };
    s.push_back (presets);

    auto silent = scene ("editor-17-idle", T::dark);
    silent.playing = false;
    s.push_back (silent);

    // The knob's right-click as the kit builds it, with the editor's Add modulation for the focus group.
    auto modulation = scene ("editor-18-menu-add-modulation", T::light, [] (AgateProcessor&, juce::ValueTree& ui)
                             { selectZone (ui, "", "g00000002", "group"); });
    modulation.menu = [] (AgateEditor& e)
    {
        auto& knob = e.getControlBar().getCutoff();
        juce::PopupMenu m;
        m.addSectionHeader (knob.getHelp().title + "  " + knob.getBinding().text());
        m.addItem (1, "Type a value...");
        m.addItem (2, "Reset to default");
        m.addSeparator();
        e.addMenuItems (m, knob, knob.getHelp());
        return std::pair<juce::Component*, juce::PopupMenu> (&knob, m);
    };
    s.push_back (modulation);
    return s;
}

static const SceneRegistration editorSceneRegistration { "editor", editorScenes };

//==============================================================================
/**
    The editor's cost at 200 %: 600 frames of the frame clock with the phrase playing, and each part that asked for a
    repaint painted into an image at 2x (the keyboard strip when its keys changed, the header's read-out when the
    voices or the memory changed, the status line when its summary did), in this thread's CPU time. Then idle: nothing plays, nothing asks.
*/
void timeDisplay()
{
    wb::userSettings::setTheme (wb::ThemeChoice::dark);
    Rig rig (AgateEditor::defaultWidth, AgateEditor::defaultHeight, true);
    auto& editor = rig.editor();
    rig.play (2.0);

    constexpr float scale = 2.0f;
    struct Target
    {
        juce::Component* part;
        std::function<juce::String()> asked;      // changes when the part asked for a repaint
        juce::Image image;
        juce::String painted;
        double ms = 0.0;
        int paints = 0;
    };

    auto& keys = editor.getKeyboard();
    std::vector<Target> targets;
    targets.push_back ({ &keys, [&] { return juce::String ((int) keys.frameRepaints()); }, {}, {}, 0.0, 0 });
    targets.push_back ({ &editor.getHeader().getLatency(), [&] { return editor.getController().voicesText(); }, {}, {}, 0.0, 0 });
    targets.push_back ({ &editor.getStatusLine(), [&] { return editor.getStatusLine().shownSummary(); }, {}, {}, 0.0, 0 });
    for (auto& t : targets)
    {
        t.image = juce::Image (juce::Image::ARGB, juce::roundToInt ((float) t.part->getWidth() * scale),
                               juce::roundToInt ((float) t.part->getHeight() * scale), true);
        t.painted = t.asked();
    }

    auto clockMs = 0.0, paintMs = 0.0;
    constexpr int frames = 600;
    const auto paintAsked = [&] (bool count)
    {
        auto total = 0.0;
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
            total += ms;
            if (count)
            {
                t.ms += ms;
                ++t.paints;
            }
        }
        return total;
    };

    for (int i = 0; i < frames; ++i)
    {
        rig.audio (1.0 / 60.0);
        const auto t0 = cpuMs();
        rig.frames (1);
        clockMs += cpuMs() - t0;
        paintMs += paintAsked (true);
    }

    const char* names[] { "keyboard strip", "voices read-out", "status line" };
    for (size_t i = 0; i < targets.size(); ++i)
        std::printf ("  %s: %d repaints in %d frames, %.3f ms each\n", names[i], targets[i].paints, frames,
                     targets[i].paints > 0 ? targets[i].ms / targets[i].paints : 0.0);

    double load[3] {};
    int loads = -1;
   #if defined (__unix__) || defined (__APPLE__)
    loads = getloadavg (load, 3);
   #endif
    std::printf ("display at 200 %% (load average %.2f): frame clock %.3f ms + repaints %.3f ms per frame = %.2f %% of a core at 60 fps "
                 "(budget: under %.0f %%)\n",
                 loads > 0 ? load[0] : -1.0, clockMs / frames, paintMs / frames, (clockMs + paintMs) / frames * 6.0, uiBudgetPercent);

    // Idle: nothing plays (the phrase's held notes stay as they were); no part asks for a repaint.
    rig.frames (120);
    paintAsked (false);
    const auto renders = keys.keyRendersForTest();
    const auto asked = keys.frameRepaints();
    const auto idle0 = cpuMs();
    rig.frames (600);
    std::printf ("idle: frame clock %.4f ms per frame, %u keyboard repaints and %d key-image renders in 600 frames\n",
                 (cpuMs() - idle0) / 600.0, keys.frameRepaints() - asked, keys.keyRendersForTest() - renders);

    myzel::testing::timeRepaints (editor);
}

//==============================================================================
/** Over the whole editor, painting nothing: counts what the window repaints and how much of it (DESIGN.md, Rendering). */
struct RepaintProbe final : public juce::Component
{
    RepaintProbe()
    {
        setInterceptsMouseClicks (false, false);
        setWantsKeyboardFocus (false);
        setAlwaysOnTop (true);
    }

    void paint (juce::Graphics& g) override
    {
        const auto clip = g.getClipBounds();
        ++paints;
        area += (double) clip.getWidth() * (double) clip.getHeight();
    }

    void reset() { paints = 0; area = 0.0; }

    int paints = 0;
    double area = 0.0;
};

/** The window's work after a frame, timed in parts: the repaint of what was asked, and the message loop that takes the X
    server's completion of the last blit (and runs JUCE's and the editor's timers) so the next frame can paint again. */
struct Presenter
{
    juce::ComponentPeer* peer = nullptr;
    double paintMs = 0.0, loopMs = 0.0;

    void operator()()
    {
        if (peer == nullptr)
            return;
        auto t = cpuMs();
        peer->performAnyPendingRepaintsNow();
        paintMs += cpuMs() - t;
        t = cpuMs();
        juce::MessageManager::getInstance()->runDispatchLoopUntil (1);
        loopMs += cpuMs() - t;
        t = cpuMs();
        peer->performAnyPendingRepaintsNow();
        paintMs += cpuMs() - t;
    }

    void reset() { paintMs = loopMs = 0.0; }
};

/**
    The editor's whole cost on each tab at 200 % (the desktop's scale): the phrase playing with keys held to the
    polyphony (64 voices), 600 frames of the frame clock each followed by the window's own repaint of what was asked
    (ComponentPeer::performAnyPendingRepaintsNow, the X server's blit included), in this thread's CPU time. Then the
    same editor with the audio stopped, and one with nothing playing: neither may paint at all.
*/
void timeViews()
{
    juce::Desktop::getInstance().setGlobalScaleFactor (2.0f);
    double load[3] {};

    struct Case { const char* name; const char* view; const char* sidebar; const char* zone; };
    const Case cases[] { { "Map", "map", "groups", "" }, { "Wave", "wave", "groups", "z00000005" }, { "Mod", "mod", "groups", "" },
                         { "Quick (the test instrument: its message)", "quick", "groups", "" }, { "Map with the Browser", "map", "browser", "" } };

    for (const auto& c : cases)
    {
        wb::userSettings::setTheme (wb::ThemeChoice::dark);
        Rig rig (AgateEditor::defaultWidth, AgateEditor::defaultHeight, true);
        auto& editor = rig.editor();
        auto& m = rig.model();
        if (juce::String (c.zone).isNotEmpty())
        {
            m.selectZones ({ c.zone });
            m.setScope (agate::engine::UiScope::zone);
        }
        m.setUiValue (uistate::sidebarMode, c.sidebar);
        m.setUiValue (uistate::displayView, c.view);
        rig.play (2.0);

        // Keys held across the range until the engine plays its 64 voices with the phrase.
        for (int k = 30; k < 90; ++k)
        {
            rig.processor().playEditorNote (k, 0.8f, true);
            if (k % 16 == 15)
                rig.audio (0.006);
        }
        rig.play (0.5);

        RepaintProbe probe;
        editor.addAndMakeVisible (probe);
        probe.setBounds (editor.getLocalBounds());
        Presenter present { editor.getPeer() };
        present();
        probe.reset();
        editor.repaint();
        for (int i = 0; i < 100 && probe.paints == 0; ++i)
            present();
        const auto seen = probe.paints > 0;
        present.reset();
        probe.reset();

        constexpr int frames = 600;
        auto frameMs = 0.0, voices = 0.0;
        auto fewest = 1000;
        for (int i = 0; i < frames; ++i)
        {
            rig.audio (1.0 / 60.0);
            const auto t0 = cpuMs();
            rig.frames (1);
            frameMs += cpuMs() - t0;
            present();
            const auto active = rig.model().telemetry().activeVoices;
            voices += active;
            fewest = std::min (fewest, active);
        }
        const auto window = (double) editor.getWidth() * editor.getHeight();
        const auto editorMs = (frameMs + present.paintMs) / frames;
   #if defined (__unix__) || defined (__APPLE__)
        getloadavg (load, 3);
   #endif
        std::printf ("%s at 200 %%, %.1f voices (at least %d): frame clock %.3f ms + repaints %.3f ms a frame = %.2f %% of a core at 60 fps "
                     "(budget under %.0f %%); %d paints, %.2f %% of the window a frame; the message loop besides %.3f ms a frame; "
                     "load average %.2f%s\n",
                     c.name, voices / frames, fewest, frameMs / frames, present.paintMs / frames, editorMs * 6.0, uiBudgetPercent,
                     probe.paints, probe.area / frames / window * 100.0, present.loopMs / frames, load[0],
                     seen ? "" : " (void: the probe saw no full repaint)");

        // The audio stops: what the voices showed stays, so nothing may ask for a repaint.
        // The window finishes what the last frames asked first: under load the X server's blit completion can take longer
        // than one present's loop, and the playheads' last repaint, left pending, landed in the count below.
        rig.frames (30);
        for (int i = 0, quiet = 0; i < 200 && quiet < 10; ++i)
        {
            const auto before = probe.paints;
            present();
            quiet = probe.paints == before ? quiet + 1 : 0;
        }
        present.reset();
        probe.reset();
        auto idleMs = 0.0;
        for (int i = 0; i < frames; ++i)
        {
            const auto t0 = cpuMs();
            rig.frames (1);
            idleMs += cpuMs() - t0;
            present();
        }
        std::printf ("  audio stopped: frame clock %.4f ms + repaints %.4f ms a frame, %d paints in %d frames\n", idleMs / frames,
                     present.paintMs / frames, probe.paints, frames);
        editor.removeChildComponent (&probe);
    }

    {
        Rig rig (AgateEditor::defaultWidth, AgateEditor::defaultHeight, false);
        RepaintProbe probe;
        rig.editor().addAndMakeVisible (probe);
        probe.setBounds (rig.editor().getLocalBounds());
        Presenter present { rig.editor().getPeer() };
        rig.play (1.0);
        present();
        present.reset();
        probe.reset();
        auto ms = 0.0;
        for (int i = 0; i < 600; ++i)
        {
            rig.audio (1.0 / 60.0);
            const auto t0 = cpuMs();
            rig.frames (1);
            ms += cpuMs() - t0;
            present();
        }
   #if defined (__unix__) || defined (__APPLE__)
        getloadavg (load, 3);
   #endif
        std::printf ("nothing playing, the audio running: frame clock %.4f ms + repaints %.4f ms a frame, %d paints in 600 frames; "
                     "load average %.2f\n", ms / 600.0, present.paintMs / 600.0, probe.paints, load[0]);
        rig.editor().removeChildComponent (&probe);
    }

    juce::Desktop::getInstance().setGlobalScaleFactor (1.0f);
}

} // namespace

int main (int argc, char* argv[])
{
    // Every file the tool writes for "the user" (instruments, the browser's places, the analysis cache) goes to a folder of its own.
    const auto home = juce::File::getSpecialLocation (juce::File::tempDirectory)
                          .getChildFile ("agate-ui-home-" + juce::String (juce::Time::currentTimeMillis()) + "-"
                                         + juce::String::toHexString (juce::Random::getSystemRandom().nextInt64()));
    home.createDirectory();
   #if ! JUCE_WINDOWS // Windows' user folders do not follow the environment; the tool runs under xvfb on Linux.
    for (const auto* var : { "HOME", "XDG_CONFIG_HOME", "XDG_CACHE_HOME", "XDG_DATA_HOME" })
        setenv (var, home.getChildFile (var).getFullPathName().toRawUTF8(), 1);
    setenv ("HOME", home.getFullPathName().toRawUTF8(), 1);
   #endif

    std::vector<char*> args;
    for (int i = 0; i < argc; ++i)
    {
        if (juce::String (argv[i]) == "--only" && i + 1 < argc)
            onlyPrefix = argv[++i];
        else
            args.push_back (argv[i]);
    }

    const auto result = myzel::testing::runSnapshotTool ((int) args.size(), args.data(), {
        .pluginName = "Agate",
        .makeProcessor = [] { return std::make_unique<AgateProcessor>(); },
        .runSelfTest = runUiSelfTest,
        .renderScenes = [] (const juce::File& dir)
        {
            if (juce::SystemStats::getEnvironmentVariable ("AGATE_TIMING_ONLY", {}).isNotEmpty())
                return;
            for (const auto& [owner, make] : sceneFactories())
                for (const auto& s : make())
                    if (onlyPrefix.isEmpty() || s.name.startsWith (onlyPrefix))
                        runScene (s, dir);
            std::printf ("scenes: %s, %d failure%s\n", sceneFailures == 0 ? "PASS" : "FAIL", sceneFailures, sceneFailures == 1 ? "" : "s");
        },
        .timeRendering = []
        {
            timeDisplay();
            timeViews();
        },
    });

    home.deleteRecursively();
    return result;
}
