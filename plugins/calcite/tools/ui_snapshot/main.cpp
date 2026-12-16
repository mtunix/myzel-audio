/*
    CalciteUiSnapshot: renders both editors, Switch's and Tap's, to PNG files for visual review, and runs
    the editors' self-test (headless with xvfb-run).

    Usage: CalciteUiSnapshot <output dir> [--leakcheck] [--selftest]
*/

#include "Bench.h"
#include "SelfTest.h"

#include "common/testing/SnapshotTool.h"
#include "common/ui/workbench/UserSettings.h"
#include "ui/switch/SwitchEditor.h"
#include "ui/tap/TapEditor.h"

namespace
{
using namespace myzel::testing;
using namespace calcite;
using calcite::tools::Bench;
namespace wb = myzel::workbench;
using T = wb::ThemeChoice;

template <typename Editor>
void frames (Editor& editor, int n)
{
    static double t = 0.0;
    for (int i = 0; i < n; ++i)
        editor.animateFrame (t += 1.0 / 60.0);
}

struct SwitchScene
{
    juce::String name;
    int width = 420, height = 240;
    T theme = T::dark;
    bool withTap = true, tapRuns = true;
    int slots = 3;   // Taps playing, one a slot
    std::function<void (Bench&)> setup {};
    std::function<void (SwitchEditor&)> after {};
    bool retina = false;
};

void render (const SwitchScene& s, const juce::File& dir)
{
    wb::userSettings::setTheme (s.theme);
    wb::userSettings::setWindowSize ({ s.width, s.height }, "switch");

    Bench bench (s.withTap, true);
    if (s.withTap && s.slots > 1)
        bench.fillSlots (s.slots);
    if (s.setup != nullptr)
        s.setup (bench);
    bench.play (s.withTap ? 6.0 : 0.5, s.tapRuns);

    auto editor = std::make_unique<SwitchEditor> (*bench.sw);
    editor->setVisible (true);
    if (s.after != nullptr)
        s.after (*editor);
    frames (*editor, 3);
    saveScene (*editor, dir, s.name.toRawUTF8(), s.retina);
}

struct TapScene
{
    juce::String name;
    int width = 320, height = 140;
    T theme = T::dark;
    bool read = true;
    juce::String tapName {};
};

void render (const TapScene& s, const juce::File& dir)
{
    wb::userSettings::setTheme (s.theme);
    wb::userSettings::setWindowSize ({ s.width, s.height }, "tap");

    Bench bench (true, s.read);
    if (s.tapName.isNotEmpty())
        bench.tap->setTapName (s.tapName);

    auto editor = std::make_unique<TapEditor> (*bench.tap);
    editor->setVisible (true);

    // Audio and frames together, so the meter shows what a host would.
    for (int i = 0; i < 60; ++i)
    {
        bench.play (1.0 / 60.0);
        frames (*editor, 1);
    }
    saveScene (*editor, dir, s.name.toRawUTF8(), false);
}

void renderScenes (const juce::File& dir)
{
    auto listenReference = [] (Bench& b) { tools::setParam (b.sw->getState(), params::listen, 1.0f); };
    auto listenRef2 = [] (Bench& b)
    {
        tools::setParam (b.sw->getState(), params::reference, 1.0f);
        tools::setParam (b.sw->getState(), params::listen, 1.0f);
    };

    std::vector<SwitchScene> switches;
    auto add = [&] (SwitchScene s) { switches.push_back (std::move (s)); };

    for (const auto theme : { T::dark, T::light })
    {
        const juce::String suffix = theme == T::dark ? "-dark" : "-light";
        add ({ .name = "01-switch-mix" + suffix, .theme = theme });
        add ({ .name = "02-switch-reference" + suffix, .theme = theme, .setup = listenRef2, .retina = true });   // @2x: the website's
        add ({ .name = "03-switch-no-tap" + suffix, .theme = theme, .withTap = false });
    }

    add ({ .name = "04-switch-match-off-dark", .setup = [&] (Bench& b)
           {
               listenReference (b);
               tools::setParam (b.sw->getState(), params::match, 0.0f);
           } });
    add ({ .name = "05-switch-no-signal-light", .theme = T::light, .tapRuns = false, .setup = listenReference });
    add ({ .name = "06-switch-bypass-dark", .setup = [] (Bench& b) { tools::setParam (b.sw->getState(), params::bypass, 1.0f); } });
    add ({ .name = "07-switch-medium-dark", .width = 560, .height = 320, .setup = listenRef2 });
    add ({ .name = "08-switch-large-light", .width = 700, .height = 400, .theme = T::light });
    add ({ .name = "09-switch-wide-dark", .width = 900, .height = 260, .setup = listenReference });
    add ({ .name = "10-switch-help-hover-dark", .after = [] (SwitchEditor& e)
           {
               auto& m = e.getMatchSwitch();
               m.mouseEnter (makeEvent (m, m.getLocalBounds().toFloat().getCentre(), {}));
           } });
    add ({ .name = "11-switch-help-dialog-light", .theme = T::light,
           .after = [] (SwitchEditor& e) { e.performSettingsItem (SwitchEditor::helpItem); } });
    add ({ .name = "12-switch-trim-entry-dark", .setup = listenRef2, .after = [] (SwitchEditor& e) { e.getTrim (1).openTextEntry(); } });
    add ({ .name = "13-switch-tap-late-dark", .slots = 1, .setup = [&] (Bench& b)
           {
               listenReference (b);
               b.playSwitchFirst (1.0);
           } });
    add ({ .name = "14-switch-any-track-light", .theme = T::light, .setup = [&] (Bench& b)
           {
               listenReference (b);
               b.sw->setAnyTrack (true);
           } });

    add ({ .name = "15-switch-four-slots-dark", .slots = 4, .setup = listenRef2 });
    add ({ .name = "16-switch-four-slots-medium-light", .width = 560, .height = 320, .theme = T::light, .slots = 4 });

    // The grown help card (F1 on a control under the pointer): Match has a section of its own, Trim a row of the
    // Controls table; at the minimum (and default) size and at Large; a panel, which leaves no room beside it.
    for (const auto row : { false, true })
        for (const auto theme : { T::dark, T::light })
            for (const auto large : { false, true })
                add ({ .name = "17-switch-manual-" + juce::String (row ? "row" : "section") + (theme == T::dark ? "-dark" : "-light") + (large ? "-large" : ""),
                       .width = large ? 700 : 420, .height = large ? 400 : 240, .theme = theme, .setup = listenRef2,
                       .after = [row] (SwitchEditor& e)
                       {
                           juce::Component& c = row ? static_cast<juce::Component&> (e.getTrim (1)) : e.getMatchSwitch();
                           const auto help = row ? e.getTrim (1).getHelp() : e.getMatchSwitch().getHelp();
                           c.mouseEnter (makeEvent (c, c.getLocalBounds().toFloat().getCentre(), {}));
                           e.openManual (&c, help, false);
                       } });
    add ({ .name = "18-switch-manual-panel-dark", .setup = listenRef2, .after = [] (SwitchEditor& e)
           {
               auto& panel = e.getReferencePanel (1);
               e.openManual (&panel, panel.getHelp(), false);
           } });

    for (const auto& s : switches)
        render (s, dir);

    for (const auto& s : std::vector<TapScene> {
             { .name = "20-tap-linked-dark" },
             { .name = "21-tap-linked-light", .theme = T::light },
             { .name = "22-tap-waiting-dark", .read = false },
             { .name = "23-tap-medium-light", .width = 400, .height = 176, .theme = T::light, .tapName = "Album master" },
             { .name = "24-tap-large-dark", .width = 480, .height = 210, .tapName = "Reference 2" } })
        render (s, dir);
}

void timeRendering()
{
    wb::userSettings::setTheme (T::dark);
    wb::userSettings::setWindowSize ({ 420, 240 }, "switch");
    wb::userSettings::setWindowSize ({ 320, 140 }, "tap");

    Bench bench;
    bench.play (4.0);
    tools::setParam (bench.sw->getState(), params::listen, 1.0f);

    {
        SwitchEditor editor (*bench.sw);
        editor.setVisible (true);
        std::printf ("Switch, 420 x 240:\n");
        timeRepaints (editor);
        timeFrames ([&] (int i) { editor.animateFrame (i / 60.0); });
    }
    {
        TapEditor editor (*bench.tap);
        editor.setVisible (true);
        std::printf ("Tap, 320 x 140:\n");
        timeRepaints (editor);
        timeFrames ([&] (int i) { editor.animateFrame (i / 60.0); });
    }
}

} // namespace

int main (int argc, char* argv[])
{
    const calcite::tools::PrivateSegment segment;

    return runSnapshotTool (argc, argv, {
        .pluginName = "Calcite",
        .makeProcessor = [] { return std::make_unique<SwitchProcessor>(); },
        .runSelfTest = calcite::tools::runUiSelfTest,
        .renderScenes = renderScenes,
        .timeRendering = timeRendering,
    });
}
