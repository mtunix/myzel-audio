/*
    HaliteUiSnapshot: renders the workbench editor to PNG files for visual review, and runs the editor
    self-test (headless with xvfb-run).

    Usage: HaliteUiSnapshot <output dir> [--leakcheck] [--selftest]; HALITE_TIMING_ONLY=1 skips the scenes,
    HALITE_TIMING_ONLY=window runs only the real window's timing (it needs a screen of 2560 x 1600);
    HALITE_SCENES=<text> renders the scenes whose names have it and times nothing, HALITE_SELFTEST_ONLY=blocks runs Blocks' checks alone
*/

#include "common/ui/workbench/UserSettings.h"
#include "plugin/PluginProcessor.h"
#include "ui/HaliteEditor.h"
#include "ui/UiState.h"

#include "Programme.h"
#include "ScannedSong.h"
#include "SelfTest.h"
#include "SelfTestParts.h"

#include "common/testing/ManualScenes.h"
#include "common/testing/SnapshotTool.h"
#include "common/ui/workbench/ManualLook.h"

#include <atomic>
#include <chrono>
#include <thread>

#if JUCE_LINUX
 #include <linux/perf_event.h>
 #include <sys/ioctl.h>
 #include <sys/syscall.h>
 #include <unistd.h>
#endif

namespace
{
using namespace myzel::testing;
using halite::HaliteEditor;
using halite::HaliteProcessor;
namespace params = halite::params;
namespace uistate = halite::ui::uistate;
namespace ui = halite::ui;

void runFrames (HaliteEditor& editor, int frames, double start = 0.0)
{
    for (int i = 0; i < frames; ++i)
        editor.animateFrame (start + (double) i / 60.0);
}

struct Scene
{
    juce::String name;
    int width = 1200, height = 720;
    ui::ThemeChoice theme = ui::ThemeChoice::dark;
    std::function<void (HaliteProcessor&)> setup;
    std::function<void (HaliteEditor&)> after;
    double songSeconds = -1.0;                                                  // ≥ 0: the host plays from there
    std::function<void (HaliteEditor&, Programme&, const std::function<void (double)>& play)> live;    // audio and frames after `after`
};

void runScene (const Scene& scene, const juce::File& dir)
{
    ui::userSettings::setTheme (scene.theme);
    ui::userSettings::setWindowSize ({ scene.width, scene.height });

    // On the heap: the chain's buffers are too large for the stack.
    auto owned = std::make_unique<HaliteProcessor>();
    auto& processor = *owned;
    resetParams (processor);

    if (scene.setup != nullptr)
        scene.setup (processor);

    // Half a minute before the editor opens (the Cloud's default window), then a second of audio and
    // frames together, so the views scroll as they do in a host.
    Programme programme;
    programme.prepare (processor);
    if (scene.songSeconds >= 0.0)
        programme.playTransport (processor, scene.songSeconds);
    programme.play (processor, 31.0);

    auto editor = std::make_unique<HaliteEditor> (processor);
    editor->setVisible (true);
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
    if (scene.live != nullptr)
        scene.live (*editor, programme, play);

    runFrames (*editor, 2, time + 1.0 / 60.0);
    saveScene (*editor, dir, scene.name.toRawUTF8(), false);

    // What the display held, so a programme that stopped producing esses shows here.
    const auto& m = editor->getModel();
    auto cut = 0;
    for (int i = 0; i < m.esses().size(); ++i)
        cut += m.esses()[i].cutDb >= ui::DisplayModel::cutDrawnDb ? 1 : 0;
    std::printf ("  %d esses (%d cut), %d events\n", m.esses().size(), cut, m.events().size());
    editor.reset();
}

using Setup = std::function<void (HaliteProcessor&)>;
using After = std::function<void (HaliteEditor&)>;

Scene scene (const juce::String& name, int w, int h, ui::ThemeChoice theme, Setup setup = nullptr, After after = nullptr)
{
    Scene s;
    s.name = name;
    s.width = w;
    s.height = h;
    s.theme = theme;
    s.setup = std::move (setup);
    s.after = std::move (after);
    return s;
}

void harsh (HaliteProcessor& p)
{
    setParam (p, params::harshOn, 1.0f);
    p.getUiState().setProperty (uistate::selectedBand, "harsh", nullptr);
}

std::vector<Scene> scenes()
{
    using T = ui::ThemeChoice;
    std::vector<Scene> s;

    for (const auto theme : { T::dark, T::light })
    {
        const juce::String suffix = theme == T::dark ? "-dark" : "-light";
        s.push_back (scene ("01-default" + suffix, 1200, 720, theme));
        s.push_back (scene ("02-minimum" + suffix, 720, 420, theme));
        s.push_back (scene ("03-harsh" + suffix, 1200, 720, theme, harsh));
        s.push_back (scene ("04-advanced" + suffix, 1200, 720, theme,
                       [] (HaliteProcessor& p) { p.getUiState().setProperty (uistate::advancedOpen, true, nullptr); }));
    }

    s.push_back (scene ("10-small", 960, 576, T::dark));
    s.push_back (scene ("11-xl", 1680, 1008, T::dark));
    s.push_back (scene ("12-tall", 900, 1100, T::dark));
    s.push_back (scene ("13-sidebar-collapsed", 1200, 720, T::dark,
                   [] (HaliteProcessor& p) { p.getUiState().setProperty (uistate::eventsShown, false, nullptr); }));
    s.push_back (scene ("14-overlay", 960, 640, T::dark, nullptr, [] (HaliteEditor& e) { e.toggleSidebar(); }));
    s.push_back (scene ("27-minimum-overlay", 720, 420, T::light, nullptr, [] (HaliteEditor& e) { e.toggleSidebar(); }));
    s.push_back (scene ("15-cloud", 1200, 720, T::dark,
                   [] (HaliteProcessor& p) { p.getUiState().setProperty (uistate::displayView, "cloud", nullptr); }));
    s.push_back (scene ("16-wrapped", 860, 600, T::light, harsh));
    s.push_back (scene ("17-minimum-advanced", 720, 420, T::dark,
                   [] (HaliteProcessor& p) { p.getUiState().setProperty (uistate::advancedOpen, true, nullptr); }));
    s.push_back (scene ("18-allround-live", 1200, 720, T::dark, [] (HaliteProcessor& p)
                   {
                       setParam (p, params::detection, 1.0f);
                       setParam (p, params::shape, 1.0f);
                       p.setLatencyMode (halite::LatencyMode::live);
                       p.getUiState().setProperty (uistate::advancedOpen, true, nullptr);
                   }));
    s.push_back (scene ("19-bypass-listen", 1200, 720, T::light, [] (HaliteProcessor& p)
                   {
                       setParam (p, params::bypass, 1.0f);
                       setParam (p, params::listen, 1.0f);
                   }));
    s.push_back (scene ("20-save-dialog", 1200, 720, T::dark, nullptr, [] (HaliteEditor& e) { e.getPresetMenus().performPresetItem (ui::PresetMenus::saveAsItem); }));
    s.push_back (scene ("21-typed-entry", 1200, 720, T::light, nullptr, [] (HaliteEditor& e)
                   {
                       e.getControlBar().getDetectLow().openTextEntry();
                       e.getControlBar().getRange (ui::Band::ess).openTextEntry();
                   }));
    s.push_back (scene ("22-help-hover", 1200, 720, T::dark, nullptr, [] (HaliteEditor& e)
                   {
                       auto& k = e.getControlBar().getThreshold (ui::Band::ess);
                       k.mouseEnter (makeEvent (k, k.getLocalBounds().toFloat().getCentre(), {}));
                   }));
    s.push_back (scene ("23-help-dialog", 1200, 720, T::light, nullptr, [] (HaliteEditor& e) { e.performSettingsItem (HaliteEditor::helpItem); }));
    // The host playing (song positions in the list), Learn listening, learned, and with too few esses.
    for (auto* first : { &s[0], &s[4] })
        first->songSeconds = 42.0;
    {
        auto listening = scene ("24-learn-listening-dark", 1200, 720, T::dark);
        listening.live = [] (HaliteEditor& e, Programme&, const std::function<void (double)>& play)
        {
            e.getControlBar().getLearn().onClick();
            play (4.6);
        };
        s.push_back (listening);

        auto learned = scene ("25-learned-light", 1200, 720, T::light);
        learned.songSeconds = 95.5;
        learned.live = [] (HaliteEditor& e, Programme&, const std::function<void (double)>& play)
        {
            e.getControlBar().getLearn().onClick();
            play (8.4);
            e.getController().getProcessor().getLearn().service();
            play (0.1);
        };
        s.push_back (learned);

        auto tooFew = scene ("26-too-few-dark", 1200, 720, T::dark);
        tooFew.live = [] (HaliteEditor& e, Programme& programme, const std::function<void (double)>& play)
        {
            programme.setEsses (false);
            play (0.5);
            e.getControlBar().getLearn().onClick();
            play (8.4);
            e.getController().getProcessor().getLearn().service();
            play (0.1);
        };
        s.push_back (tooFew);
    }

    // The solos: Ess's lit with Harsh off (Harsh's dimmed), and Harsh's lit with the Harsh band on and selected.
    s.push_back (scene ("28-solo-ess-dark", 1200, 720, T::dark, [] (HaliteProcessor& p) { setParam (p, params::listen, (float) halite::Listen::essTrigger); }));
    s.push_back (scene ("29-solo-harsh-light", 1200, 720, T::light, [] (HaliteProcessor& p)
                   {
                       harsh (p);
                       setParam (p, params::listen, (float) halite::Listen::harshTrigger);
                   }));

    // A knob in keyboard focus: the ring open at the bottom, clear of the read-out (the large one; a small one on the
    // compact rails). Focus needs a window, so these two scenes put the editor on the desktop.
    s.push_back (scene ("32-focus-light", 1200, 720, T::light, nullptr, [] (HaliteEditor& e)
                   {
                       e.addToDesktop (0);
                       e.getControlBar().getThreshold (ui::Band::ess).grabKeyboardFocus();
                   }));
    s.push_back (scene ("33-focus-compact-dark", 960, 576, T::dark, harsh, [] (HaliteEditor& e)
                   {
                       e.addToDesktop (0);
                       e.getControlBar().getHarshSpeed().grabKeyboardFocus();
                   }));

    // Harsh inside the Ess band: the spectrum's chips side by side, not on top of each other.
    s.push_back (scene ("31-close-bands-dark", 1200, 720, T::dark, [] (HaliteProcessor& p)
                   {
                       harsh (p);
                       setParam (p, params::harshFreq, 6000.0f);
                       setParam (p, params::harshWidth, 0.3f);
                   }));

    {
        // The sidebar reset by a click on the totals 3 s ago, the pointer still over them (their frame, the status line's help).
        auto reset = scene ("30-sidebar-reset-dark", 1200, 720, T::dark);
        reset.live = [] (HaliteEditor& e, Programme&, const std::function<void (double)>& play)
        {
            auto& totals = e.getSidebar().getTotals();
            const auto centre = totals.getLocalBounds().toFloat().getCentre();
            totals.mouseDown (makeEvent (totals, centre, {}));
            play (3.0);
            totals.mouseEnter (makeEvent (totals, centre, {}));
        };
        s.push_back (reset);
    }

    s.push_back (scene ("05-spectral-dark", 1200, 720, T::dark, [] (HaliteProcessor& p)
                   {
                       setParam (p, params::shape, 1.0f);
                       setParam (p, params::harshOn, 1.0f);
                   }));
    s.push_back (scene ("06-cloud-harsh-light", 1200, 720, T::light, [] (HaliteProcessor& p)
                   {
                       harsh (p);
                       p.getUiState().setProperty (uistate::displayView, "cloud", nullptr);
                   }));
    s.push_back (scene ("07-revealed-light", 1200, 720, T::light, nullptr, [] (HaliteEditor& e)
                   {
                       // The oldest caught ess in the sidebar: choosing it freezes the Timeline and scrolls back.
                       const auto& rows = e.getModel().rows();
                       for (int i = 0; i < (int) rows.size(); ++i)
                           if (rows[(size_t) i].caught)
                           {
                               e.getSidebar().getList().choose (i);
                               break;
                           }
                   }));

    // The grown help card (F1 on a control under the pointer): Shape has a section of its own, with the current
    // shape's row marked; Range a row of the Controls table.
    for (const auto row : { false, true })
        for (const auto theme : { T::dark, T::light })
            for (const auto minimum : { false, true })
                s.push_back (scene ("34-manual-" + juce::String (row ? "row" : "section") + (theme == T::dark ? "-dark" : "-light") + (minimum ? "-min" : ""),
                                    minimum ? HaliteEditor::minWidth : HaliteEditor::defaultWidth,
                                    minimum ? HaliteEditor::minHeight : HaliteEditor::defaultHeight, theme, nullptr, [row] (HaliteEditor& e)
                                    {
                                        auto& bar = e.getControlBar();
                                        juce::Component& c = row ? static_cast<juce::Component&> (bar.getRange (ui::Band::ess)) : bar.getShape();
                                        const auto help = row ? bar.getRange (ui::Band::ess).getHelp() : bar.getShape().getHelp();
                                        c.mouseEnter (makeEvent (c, c.getLocalBounds().toFloat().getCentre(), {}));
                                        e.openManual (&c, help, false);
                                    }));
    return s;
}


//==============================================================================
/** Blocks' scenes: the programme scanned as a song (or on its way there), the editor opened on it. */
struct BlocksScene
{
    juce::String name;
    int width = 1200, height = 720;
    ui::ThemeChoice theme = ui::ThemeChoice::dark;
    double seconds = 40.0;                                          // of song scanned; 0: nothing
    double playhead = 14.2;                                         // where the host stands, or plays
    bool playing = false;
    std::function<void (HaliteProcessor&, ScannedSong&)> setup;     // after the scan
    std::function<void (HaliteEditor&, ScannedSong&)> after;
};

void runBlocksScene (const BlocksScene& scene, const juce::File& dir)
{
    ui::userSettings::setTheme (scene.theme);
    ui::userSettings::setWindowSize ({ scene.width, scene.height });
    auto owned = std::make_unique<HaliteProcessor>();
    auto& processor = *owned;
    resetParams (processor);
    processor.getScan().setOn (true);

    ScannedSong song (processor);
    if (scene.seconds > 0.0)
    {
        song.scan (scene.seconds);
        song.playTo (scene.playhead, true);
    }
    else
    {
        Programme idle;
        idle.prepare (processor);
        idle.play (processor, 2.0);
    }
    if (scene.setup != nullptr)
        scene.setup (processor, song);

    auto editor = std::make_unique<HaliteEditor> (processor);
    editor->setVisible (true);
    runFrames (*editor, 60);
    if (scene.seconds > 0.0 && ! scene.playing)
        song.stop();
    runFrames (*editor, 2, 1.0);
    if (scene.after != nullptr)
        scene.after (*editor, song);
    runFrames (*editor, 2, 1.1);
    saveScene (*editor, dir, scene.name.toRawUTF8(), false);

    const auto& t = editor->getBlocks().totals();
    std::printf ("  %d blocks (%d cutting), %.1f s scanned\n", t.blocks, t.cutting, t.scannedSeconds);
    editor.reset();
}

/** The blocks in view that cut and are wide enough to look at, in order of time. */
std::vector<halite::dsp::blocks::Block> cuttingInView (HaliteEditor& e, double least = 2.0)
{
    std::vector<halite::dsp::blocks::Block> found;
    auto& m = e.getBlocks();
    for (const auto& b : m.blocks())
        if (b.start > m.start() + 0.02 * m.span() && b.end < m.start() + 0.92 * m.span() && (double) m.cutOf (b) >= least)
            found.push_back (b);
    return found;
}

/** What a user leaves behind: one trimmed deeper and selected, one off, one trimmed the other way. */
void handleSome (HaliteEditor& e)
{
    auto& m = e.getBlocks();
    const auto shown = cuttingInView (e);
    if (shown.size() < 3)
        return;
    m.scan().setOff (std::array { shown[0].id }, true);
    m.scan().setTrim (std::array { shown[2].id }, 1.5f);
    m.scan().setTrim (std::array { shown[1].id }, -2.0f);
    m.select ({ shown[1].id }, shown[1].id);
}

std::vector<BlocksScene> blocksScenes()
{
    using T = ui::ThemeChoice;
    std::vector<BlocksScene> s;
    auto add = [&] (const juce::String& name, int w, int h, T theme, std::function<void (HaliteEditor&, ScannedSong&)> after) -> BlocksScene&
    {
        BlocksScene b;
        b.name = name;
        b.width = w;
        b.height = h;
        b.theme = theme;
        b.after = std::move (after);
        s.push_back (std::move (b));
        return s.back();
    };

    for (const auto theme : { T::dark, T::light })
    {
        const juce::String suffix = theme == T::dark ? "-dark" : "-light";
        add ("40-blocks" + suffix, 1200, 720, theme, [] (HaliteEditor& e, ScannedSong&) { handleSome (e); });

        // Three taken together, held in mid-drag.
        add ("41-blocks-drag" + suffix, 1200, 720, theme, [] (HaliteEditor& e, ScannedSong&)
        {
            using halite::selftest::dragEvent;
            auto& m = e.getBlocks();
            auto& v = e.getBlocksView();
            const auto shown = cuttingInView (e);
            if (shown.size() < 4)
                return;
            m.select ({ shown[1].id, shown[2].id, shown[3].id }, shown[2].id);
            runFrames (e, 1, 1.05);
            const juce::Point<float> from { v.songMap().xOf (0.5 * (shown[2].start + shown[2].end)), v.cutBottom (shown[2]) };
            v.mouseMove (dragEvent (v, from, from, {}, false));
            v.mouseDown (dragEvent (v, from, from, {}, false));
            v.mouseDrag (dragEvent (v, from, from.translated (0.0f, 10.0f), {}, true));
            v.mouseDrag (dragEvent (v, from, from.translated (0.0f, 24.0f), {}, true));
        });

        auto& far = add ("42-blocks-song" + suffix, 1200, 720, theme, [] (HaliteEditor& e, ScannedSong&)
        {
            handleSome (e);
            e.getBlocks().setZoom (0.0f);
        });
        far.seconds = 240.0;
        far.playhead = 95.0;

        add ("43-blocks-close" + suffix, 1200, 720, theme, [] (HaliteEditor& e, ScannedSong&)
        {
            handleSome (e);
            const auto b = *e.getBlocks().primary();
            e.getBlocks().setZoom (2.0f);
            e.getBlocks().scrollTo (b.start - 0.7);
        });

        auto& scanning = add ("44-blocks-scanning" + suffix, 1200, 720, theme, [] (HaliteEditor& e, ScannedSong& song)
        {
            for (int i = 0; i < 40; ++i)
            {
                song.play (0.25);
                runFrames (e, 1, 2.0 + 0.25 * i);
            }
        });
        scanning.seconds = 0.0;
        scanning.setup = [] (HaliteProcessor& p, ScannedSong& song)
        {
            p.getScan().start();
            song.begin (0.0);
            song.play (22.0);
        };

        add ("45-blocks-empty" + suffix, 1200, 720, theme, nullptr).seconds = 0.0;
        add ("46-blocks-minimum" + suffix, 720, 420, theme, [] (HaliteEditor& e, ScannedSong&) { handleSome (e); });
        add ("47-blocks-minimum-list" + suffix, 720, 420, theme, [] (HaliteEditor& e, ScannedSong&)
        {
            handleSome (e);
            e.toggleSidebar();
        });
    }

    add ("48-blocks-armed-dark", 1200, 720, T::dark, [] (HaliteEditor& e, ScannedSong&) { e.getBlocks().scan().start(); }).seconds = 0.0;
    add ("49-blocks-scan-again-dark", 1200, 720, T::dark, [] (HaliteEditor& e, ScannedSong&)
    {
        handleSome (e);
        setParam (e.getController().getProcessor(), params::detectLow, 5200.0f);
    });
    // The other Detection needs a new scan: part of the song has it, Auto works in the rest.
    add ("50-blocks-other-unit-light", 1200, 720, T::light, [] (HaliteEditor& e, ScannedSong& song)
    {
        setParam (e.getController().getProcessor(), params::detection, 1.0f);
        e.getBlocks().scan().start();
        song.begin (12.0);
        song.play (6.0);
        song.stop();
        e.getBlocks().setZoom (10.0f);
        e.getBlocks().scrollTo (10.0);
    });
    for (const auto small : { false, true })
        add (juce::String ("56-blocks-options") + (small ? "-minimum-light" : "-dark"), small ? 720 : 1200, small ? 420 : 720, small ? T::light : T::dark, [] (HaliteEditor& e, ScannedSong&)
        {
            handleSome (e);
            const auto b = *e.getBlocks().primary();
            e.getController().setAdvancedOpen (true);
            e.getBlocks().scan().setOptions ({ 40, halite::dsp::blocks::FadeCurve::linear, 20 });
            e.getBlocks().setZoom (2.0f);
            e.getBlocks().scrollTo (b.start - 0.7);
        });
    // Other audio than was scanned plays from 0:12 on.
    add ("51-blocks-changed-dark", 1200, 720, T::dark, [] (HaliteEditor& e, ScannedSong& song)
    {
        song.begin (10.0);
        song.play (6.0);
        song.stop();
        e.getBlocks().setZoom (10.0f);
        e.getBlocks().scrollTo (8.0);
    });
    auto& split = add ("52-blocks-split-harsh-light", 1200, 720, T::light, [] (HaliteEditor& e, ScannedSong&) { handleSome (e); });
    split.playing = true;
    split.setup = [] (HaliteProcessor& p, ScannedSong&)
    {
        harsh (p);
        p.getScan().setShape (halite::Shape::split);
    };
    add ("53-blocks-wrapped-dark", 860, 600, T::dark, [] (HaliteEditor& e, ScannedSong& song)
    {
        handleSome (e);
        e.getBlocks().scan().start();
        song.begin (0.0);
        song.play (12.0);
    });
    // Audio and no song position; and a song scanned again in part after Detect Low moved.
    add ("54-blocks-no-position-dark", 1200, 720, T::dark, [] (HaliteEditor& e, ScannedSong&)
    {
        auto& p = e.getController().getProcessor();
        p.getScan().start();
        Programme idle;
        idle.prepare (p);
        for (int i = 0; i < 20; ++i)
        {
            idle.play (p, 0.25);
            runFrames (e, 15, 2.0 + 0.25 * i);
        }
    }).seconds = 0.0;
    for (const auto theme : { T::dark, T::light })
        add (juce::String ("55-blocks-older-settings-") + (theme == T::dark ? "dark" : "light"), 1200, 720, theme, [] (HaliteEditor& e, ScannedSong& song)
        {
            setParam (e.getController().getProcessor(), params::detectLow, 5200.0f);
            e.getBlocks().scan().start();
            song.begin (0.0);
            song.play (12.6);
            song.stop();
            e.getBlocks().setZoom (10.0f);
            e.getBlocks().scrollTo (8.0);
        });
    return s;
}

// The help card's manual section (common/DESIGN.md, Manual, The section view) on the workbench's card: 460 px wide, at
// most 60 % of the default window tall.
void renderManualScenes (const juce::File& dir)
{
    namespace wb = myzel::workbench;
    for (const auto name : { wb::ThemeName::dark, wb::ThemeName::light })
    {
        const auto& t = wb::theme::tokens (name);
        const auto look = wb::manualLook (t);
        const auto dark = name == wb::ThemeName::dark;
        ManualCard card { t.background, t.raised, t.line, 8.0f, 12, 10, 460, 432 };

        saveManualScene (dir, { dark ? "manual-01-three-shapes-dark" : "manual-02-three-shapes-light", "the-three-shapes", {}, {}, "Split", 0.0f, dark },
                         look, card);
        saveManualScene (dir, { dark ? "manual-05-subset-dark" : "manual-06-subset-light", {}, {}, manualSubsetSample(), "Dual", 0.0f, dark },
                         look, { t.background, t.raised, t.line, 8.0f, 12, 10, 460, 1000 });
        if (! dark)
            continue;

        card.maxHeight = 240;
        saveManualScene (dir, { "manual-03-three-shapes-scrolled-dark", "the-three-shapes", {}, {}, "Spectral", 0.4f, true }, look, card);
        saveManualScene (dir, { "manual-07-wide-in-view-dark", "the-three-shapes", {}, {}, "Wide", -1.0f, true }, look, card);
        card.maxHeight = 432;
        saveManualScene (dir, { "manual-04-threshold-row-dark", "controls", "Threshold", {}, {}, 0.0f, true }, look, card);
    }
}

void timeRendering()
{
    ui::userSettings::setTheme (ui::ThemeChoice::dark);
    ui::userSettings::setWindowSize ({ 1200, 720 });

    auto owned = std::make_unique<HaliteProcessor>();
    auto& processor = *owned;
    playProgramme (processor, 1.0);
    auto editor = std::make_unique<HaliteEditor> (processor);
    editor->setVisible (true);
    timeRepaints (*editor);
    timeFrames ([&] (int i) { editor->animateFrame ((double) i / 60.0); });
}

// The editor's budget at 200 % (src/ui/DESIGN.md, Performance), in % of a core at the full clock; it is set on the
// image timing, so the window's figure is printed beside it as a guide, not judged against it.
constexpr double uiBudgetPercent = 5.0;

/** This thread's CPU time in ms where the system gives it (other processes' load then does not count), else wall time. */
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

/**
    This thread's CPU cycles in user space since construction, where Linux's perf events allow it (a negative
    count elsewhere): unlike CPU time, they do not grow when the governor lowers the clock for a light load.
*/
class CycleCounter
{
public:
    CycleCounter()
    {
       #if JUCE_LINUX
        perf_event_attr attr {};
        attr.type = PERF_TYPE_HARDWARE;
        attr.size = sizeof (attr);
        attr.config = PERF_COUNT_HW_CPU_CYCLES;
        attr.exclude_kernel = 1;
        attr.exclude_hv = 1;
        fd = (int) syscall (__NR_perf_event_open, &attr, 0, -1, -1, 0);
       #endif
    }

    ~CycleCounter()
    {
       #if JUCE_LINUX
        if (fd >= 0)
            close (fd);
       #endif
    }

    double count() const
    {
        long long cycles = -1;
       #if JUCE_LINUX
        if (fd < 0 || read (fd, &cycles, sizeof (cycles)) != (ssize_t) sizeof (cycles))
            return -1.0;
       #endif
        return (double) cycles;
    }

private:
    int fd = -1;
    JUCE_DECLARE_NON_COPYABLE (CycleCounter)
};

/** The clock in GHz while this thread works flat out (cycles over CPU time), or 0 where cycles are not counted. */
double busyClockGHz()
{
    CycleCounter cycles;
    const auto start = cpuMs();
    volatile auto x = 1.0;
    while (cpuMs() - start < 300.0)
        for (int i = 0; i < 100000; ++i)
            x = x * 1.0000001 + 1.0e-9;
    const auto c = cycles.count();
    return c > 0.0 ? c / ((cpuMs() - start) * 1.0e6) : 0.0;
}

/**
    PLAN.md's UI performance check (Behaviour, Rendering), in this thread's CPU time at the clock it runs flat out
    at: with audio arriving, each frame's clock and the repaints of what asked for one (the main view every frame,
    the spectrum and the meters at 30 fps, the sidebar's parts when their data changes), at 200 % into ARGB images
    kept from frame to frame, each asked area cleared and painted under a clip, as JUCE's Linux window paints.
    Prints the share of one core at 60 fps against the plan's budget.
*/
void timeDisplay (ui::DisplayView view)
{
    ui::userSettings::setTheme (ui::ThemeChoice::dark);
    ui::userSettings::setWindowSize ({ 1200, 720 });

    auto owned = std::make_unique<HaliteProcessor>();
    auto& processor = *owned;
    resetParams (processor);
    processor.getUiState().setProperty (uistate::displayView, view == ui::DisplayView::cloud ? "cloud" : "timeline", nullptr);
    Programme programme;
    programme.prepare (processor);
    programme.play (processor, 31.0);

    auto editor = std::make_unique<HaliteEditor> (processor);
    editor->setVisible (true);

    constexpr float scale = 2.0f;
    struct Target
    {
        juce::Component* part;
        std::function<std::uint32_t()> asked;
        std::function<juce::RectangleList<int>()> area;     // what it asked to repaint, where that is not all of it
        juce::Image image;
        std::uint32_t painted = 0;
        double ms = 0.0;
        int paints = 0;
    };

    auto& mainView = editor->getMainView();
    auto& spectrum = editor->getSpectrum();
    auto& meters = editor->getMeters();
    std::vector<Target> targets;
    auto& shown = mainView.current();
    targets.push_back ({ &shown, [&] { return shown.frameRepaints(); }, [&] { return shown.takeAskedArea(); }, {} });
    targets.push_back ({ &spectrum, [&] { return spectrum.frameRepaints(); }, [&] { return spectrum.takeAskedArea(); }, {} });
    targets.push_back ({ &meters, [&] { return meters.frameRepaints(); }, {}, {} });
    auto& sidebar = editor->getSidebar();
    targets.push_back ({ &sidebar.getTotals(), [&] { return sidebar.getTotals().frameRepaints(); }, {}, {} });
    targets.push_back ({ &sidebar.getList(), [&] { return sidebar.getList().frameRepaints(); }, {}, {} });
    targets.push_back ({ &sidebar.getHistogram(), [&] { return sidebar.getHistogram().frameRepaints(); }, {}, {} });
    for (auto& t : targets)
        t.image = juce::Image (juce::Image::ARGB, juce::roundToInt ((float) t.part->getWidth() * scale),
                               juce::roundToInt ((float) t.part->getHeight() * scale), true);

    auto time = 0.0, clockMs = 0.0, paintMs = 0.0;
    constexpr int warmUp = 60, frames = 600;
    std::unique_ptr<CycleCounter> cycles;
    auto cpuAtStart = 0.0;

    for (int i = 0; i < warmUp + frames; ++i)
    {
        programme.play (processor, 1.0 / 60.0);

        if (i == warmUp)
        {
            cycles = std::make_unique<CycleCounter>();
            cpuAtStart = cpuMs();
        }
        const auto t0 = cpuMs();
        editor->animateFrame (time += 1.0 / 60.0);
        const auto t1 = cpuMs();
        if (i >= warmUp)
            clockMs += t1 - t0;

        // Only the parts that asked for a repaint this frame, over the area they asked for.
        for (auto& t : targets)
        {
            if (t.asked() == t.painted)
                continue;
            t.painted = t.asked();
            const auto area = t.area != nullptr ? t.area() : juce::RectangleList<int> (t.part->getLocalBounds());

            const auto start = cpuMs();
            for (const auto& r : area)
                t.image.clear ((r.toFloat() * scale).getSmallestIntegerContainer());
            {
                juce::Graphics g (t.image);
                g.addTransform (juce::AffineTransform::scale (scale));
                g.reduceClipRegion (area);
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

    // The clock the loop ran at (the programme's audio included): what the CPU time below is measured at.
    const auto ghz = cycles != nullptr && cycles->count() > 0.0 ? cycles->count() / ((cpuMs() - cpuAtStart) * 1.0e6) : 0.0;

    for (const auto& t : targets)
        std::printf ("  %s: %d repaints in %d frames, %.3f ms each\n", t.part->getTitle().toRawUTF8(), t.paints, frames,
                     t.paints > 0 ? t.ms / t.paints : 0.0);
    const auto perFrame = (clockMs + paintMs) / frames;
    std::printf ("display, %s at 200 %%: frame clock %.3f ms + repaints %.3f ms per frame = %.2f %% of a core at 60 fps, at %.2f GHz "
                 "(budget: under %.0f %%)\n",
                 view == ui::DisplayView::cloud ? "Cloud" : "Timeline", clockMs / frames, paintMs / frames, perFrame * 60.0 / 10.0, ghz,
                 uiBudgetPercent);
}

/** The same for Blocks: a four-minute song with the playhead crossing the view at 200 %, then one block dragged, which draws the
    whole view anew each frame. */
void timeBlocks()
{
    ui::userSettings::setTheme (ui::ThemeChoice::dark);
    ui::userSettings::setWindowSize ({ 1200, 720 });
    auto owned = std::make_unique<HaliteProcessor>();
    auto& processor = *owned;
    resetParams (processor);
    ScannedSong song (processor);
    song.scan (240.0);
    song.playTo (20.0, true);

    auto editor = std::make_unique<HaliteEditor> (processor);
    editor->setVisible (true);
    auto& view = editor->getBlocksView();
    auto& spectrum = editor->getSpectrum();
    auto& meters = editor->getMeters();
    constexpr float scale = 2.0f;
    auto time = 0.0;

    auto run = [&] (const char* what, int frames, bool withAudio, const std::function<void (int)>& before)
    {
        struct Target
        {
            juce::Component* part;
            std::function<juce::RectangleList<int>()> area;
            juce::Image image;
            double ms = 0.0;
            int paints = 0;
        };
        auto metersPainted = meters.frameRepaints();
        std::vector<Target> targets;
        targets.push_back ({ &view, [&] { return view.takeAskedArea(); }, {} });
        targets.push_back ({ &spectrum, [&] { return spectrum.takeAskedArea(); }, {} });
        targets.push_back ({ &meters, [&] { return std::exchange (metersPainted, meters.frameRepaints()) != meters.frameRepaints() ? juce::RectangleList<int> (meters.getLocalBounds())
                                                                                                                                   : juce::RectangleList<int>(); }, {} });
        for (auto& t : targets)
            t.image = juce::Image (juce::Image::ARGB, juce::roundToInt ((float) t.part->getWidth() * scale), juce::roundToInt ((float) t.part->getHeight() * scale), true);

        auto clockMs = 0.0;
        for (int i = -30; i < frames; ++i)
        {
            if (withAudio)
                song.play (1.0 / 60.0);
            const auto t0 = cpuMs();
            before (i);
            editor->animateFrame (time += 1.0 / 60.0);
            if (i >= 0)
                clockMs += cpuMs() - t0;
            for (auto& t : targets)
            {
                const auto area = t.area();
                if (area.isEmpty())
                    continue;
                const auto start = cpuMs();
                for (const auto& r : area)
                    t.image.clear ((r.toFloat() * scale).getSmallestIntegerContainer());
                {
                    juce::Graphics g (t.image);
                    g.addTransform (juce::AffineTransform::scale (scale));
                    g.reduceClipRegion (area);
                    t.part->paintEntireComponent (g, true);
                }
                if (i >= 0)
                {
                    t.ms += cpuMs() - start;
                    ++t.paints;
                }
            }
        }
        auto paintMs = 0.0;
        for (const auto& t : targets)
        {
            paintMs += t.ms;
            std::printf ("  %s: %d repaints in %d frames, %.3f ms each\n", t.part->getTitle().toRawUTF8(), t.paints, frames, t.paints > 0 ? t.ms / t.paints : 0.0);
        }
        std::printf ("display, Blocks at 200 %%, %s: frame clock %.3f ms + repaints %.3f ms per frame = %.2f %% of a core at 60 fps (budget: under %.0f %%)\n", what,
                     clockMs / frames, paintMs / frames, (clockMs + paintMs) / frames * 6.0, uiBudgetPercent);
    };

    run ("playing", 600, true, [] (int) {});
    song.stop();
    const auto shown = cuttingInView (*editor);
    if (shown.empty())
        return;
    const auto x = view.songMap().xOf (0.5 * (shown[0].start + shown[0].end)), y = view.cutBottom (shown[0]);
    using halite::selftest::dragEvent;
    view.mouseDown (dragEvent (view, { x, y }, { x, y }, {}, false));
    run ("a block dragged", 120, false, [&] (int i) { view.mouseDrag (dragEvent (view, { x, y }, { x, y + 20.0f + (float) (i & 31) }, {}, true)); });
    view.mouseUp (dragEvent (view, { x, y }, { x, y }, {}, true));
}

/**
    The same check in a real window: the editor on the desktop at a global scale, its own frame clock driving
    it and the window repainting what asked, while a second thread plays the programme in real time as a
    host's audio thread does. Reports the message thread's CPU time over ten seconds (every repaint, the
    window's blit and the message loop count; the audio does not) and the main view's paints a second, which
    the window coalesces below the frames asked for while its last blit is pending. A light load runs at
    whatever clock the governor picks (on this machine often under 1 GHz), so the figure is also given in
    cycles and as the share of a core at `fullGHz`, the clock a thread runs flat out at.
*/
void timeWindow (ui::DisplayView view, float scale, double fullGHz)
{
    // Every case on the one documented screen, so a figure from another X setup is never printed as comparable.
    const auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay();
    if (display == nullptr || display->logicalBounds.getWidth() < 2560 || display->logicalBounds.getHeight() < 1600)
    {
        std::printf ("window timing skipped: it needs a screen of 2560 x 1600 (xvfb-run -s \"-screen 0 2560x1600x24\")\n");
        return;
    }

    ui::userSettings::setTheme (ui::ThemeChoice::dark);
    ui::userSettings::setWindowSize ({ 1200, 720 });

    auto owned = std::make_unique<HaliteProcessor>();
    auto& processor = *owned;
    resetParams (processor);
    processor.getUiState().setProperty (uistate::displayView, view == ui::DisplayView::cloud ? "cloud" : "timeline", nullptr);
    Programme programme;
    programme.prepare (processor);
    programme.play (processor, 31.0);

    juce::Desktop::getInstance().setGlobalScaleFactor (scale);
    auto editor = std::make_unique<HaliteEditor> (processor);
    editor->addToDesktop (0);
    editor->setVisible (true);

    std::atomic<bool> running { true };
    std::thread audio ([&]
    {
        constexpr double blockSeconds = 512.0 / 48000.0;
        auto next = std::chrono::steady_clock::now();
        while (running.load())
        {
            programme.play (processor, blockSeconds);
            next += std::chrono::microseconds ((int) (blockSeconds * 1.0e6));
            std::this_thread::sleep_until (next);
        }
    });

    auto* mm = juce::MessageManager::getInstance();
    mm->runDispatchLoopUntil (1500);

    auto& shown = editor->getMainView().current();
    const auto paints0 = shown.paintsDone();
    CycleCounter cycles;
    const auto cpu0 = cpuMs();
    const auto wall0 = juce::Time::getMillisecondCounterHiRes();
    mm->runDispatchLoopUntil (10000);
    const auto cpu = cpuMs() - cpu0;
    const auto cycleCount = cycles.count();
    const auto wall = juce::Time::getMillisecondCounterHiRes() - wall0;
    const auto paints = shown.paintsDone() - paints0;

    // A figure is only worth printing at the scale it claims: the scale the main view's image was drawn at.
    const auto painted = shown.paintedScale();

    running = false;
    audio.join();
    editor->removeFromDesktop();
    editor.reset();
    juce::Desktop::getInstance().setGlobalScaleFactor (1.0f);

    if (std::abs (painted - scale) > 0.01f)
    {
        std::printf ("window, %s at %d %%: not valid, the window painted at %.2fx (%.2f %% of a core)\n",
                     view == ui::DisplayView::cloud ? "Cloud" : "Timeline", juce::roundToInt (scale * 100.0f), (double) painted,
                     100.0 * cpu / wall);
        return;
    }

    std::printf ("window, %s at %d %%: %.0f ms of the message thread in %.0f ms = %.2f %% of a core; the main view painted "
                 "%.1f times a second at %.2fx\n",
                 view == ui::DisplayView::cloud ? "Cloud" : "Timeline", juce::roundToInt (scale * 100.0f), cpu, wall,
                 100.0 * cpu / wall, (double) paints * 1000.0 / wall, (double) painted);

    if (cycleCount > 0.0 && fullGHz > 0.0)
        std::printf ("  %.0f M cycles a second in user space, the clock %.2f GHz; at the full %.2f GHz %.2f %% of a core (a guide; the budget of %.0f %% is "
                     "the image timing's)\n",
                     cycleCount * 1.0e-3 / wall, cycleCount / (cpu * 1.0e6), fullGHz, 100.0 * cycleCount / (wall * 1.0e6 * fullGHz),
                     uiBudgetPercent);
}

} // namespace

int main (int argc, char* argv[])
{
    return runSnapshotTool (argc, argv, {
        .pluginName = "Halite",
        .makeProcessor = [] { return std::make_unique<HaliteProcessor>(); },
        .runSelfTest = runUiSelfTest,
        .renderScenes = [] (const juce::File& dir)
        {
            // HALITE_TIMING_ONLY=1: the timing alone, without the scenes.
            if (juce::SystemStats::getEnvironmentVariable ("HALITE_TIMING_ONLY", {}).isNotEmpty())
                return;
            // HALITE_SCENES=blocks: only the scenes with that in their name.
            const auto only = juce::SystemStats::getEnvironmentVariable ("HALITE_SCENES", {});
            if (only.isEmpty())
                renderManualScenes (dir);
            for (const auto& scene : scenes())
                if (scene.name.contains (only))
                    runScene (scene, dir);
            for (const auto& scene : blocksScenes())
                if (scene.name.contains (only))
                    runBlocksScene (scene, dir);
        },
        .timeRendering = []
        {
            if (juce::SystemStats::getEnvironmentVariable ("HALITE_SCENES", {}).isNotEmpty())
                return;
            // HALITE_TIMING_ONLY=window: the real window's timing alone (run it with a screen of 2560 x 1600 or more).
            if (juce::SystemStats::getEnvironmentVariable ("HALITE_TIMING_ONLY", {}) != "window")
            {
                timeRendering();
                timeDisplay (ui::DisplayView::timeline);
                timeDisplay (ui::DisplayView::cloud);
                timeBlocks();
            }
            const auto fullGHz = busyClockGHz();
            timeWindow (ui::DisplayView::timeline, 2.0f, fullGHz);
            timeWindow (ui::DisplayView::cloud, 2.0f, fullGHz);
            timeWindow (ui::DisplayView::timeline, 1.0f, fullGHz);
        },
    });
}
