/*
    SpinelUiSnapshot: renders the editor in both roles to PNG files for visual review, and runs the
    editor's self-test (headless with xvfb-run).

    Usage: SpinelUiSnapshot <output dir> [--leakcheck] [--selftest]
*/

#include "Bench.h"
#include "SelfTest.h"

#include "common/testing/SnapshotTool.h"
#include "common/ui/workbench/UserSettings.h"
#include "ui/SpinelEditor.h"

namespace
{
using namespace myzel::testing;
using namespace spinel;
using spinel::tools::Bench;
namespace wb = myzel::workbench;
using T = wb::ThemeChoice;

void frames (SpinelEditor& editor, int n)
{
    static double t = 0.0;
    for (int i = 0; i < n; ++i)
        editor.animateFrame (t += 1.0 / 60.0);
}

void scene (SpinelProcessor& p, const juce::File& dir, const juce::String& name, int width, int height, T theme,
            const std::function<void (SpinelEditor&)>& after = {}, bool retina = false)
{
    wb::userSettings::setTheme (theme);
    wb::userSettings::setWindowSize ({ width, height });
    SpinelEditor editor (p);
    editor.stopVBlankClock();
    editor.setVisible (true);
    frames (editor, 20);
    if (after != nullptr)
        after (editor);
    frames (editor, 3);
    saveScene (editor, dir, name.toRawUTF8(), retina);
}

void renderLeadScenes (const juce::File& dir)
{
    constexpr int w = SpinelEditor::defaultWidth, h = SpinelEditor::defaultHeight;
    const auto listed = [] (Bench& bench) { bench.linked(); juce::Thread::sleep (200); };
    {
        Bench bench (1);
        bench.learn();
        listed (bench);
        scene (*bench.lead, dir, "22-lead-one-double-dark", w, h, T::dark);
        scene (*bench.lead, dir, "23-lead-one-double-minimum-light", SpinelEditor::minWidth, SpinelEditor::minHeight, T::light);
    }
    Bench bench (6);
    bench.learn();
    constexpr float values[] { 0.8f, 0.8f, 0.65f, 0.725f, 1.0f, 0.3f };
    for (int i = 0; i < 6; ++i)
    {
        auto known = *bench.dbl (i).getEngine().learned();
        for (auto& r : known.regions)
            for (std::size_t k = 0; k < r.points.size(); ++k)
                r.points[k].doubt = i % 2 == 0 && static_cast<int> (k) % 9 < i / 2 ? 5.0 : 1.0;
        bench.dbl (i).getEngine().setLearned (i == 5 ? learn::Learned {} : known);
        bench.dbl (i).getState().getParameter (params::tightness)->setValueNotifyingHost (values[i]);
    }
    listed (bench);
    for (const auto theme : { T::dark, T::light })
    {
        const juce::String suffix = theme == T::dark ? "-dark" : "-light";
        scene (*bench.lead, dir, "24-lead-six-doubles" + suffix, w, h, theme);
        scene (*bench.lead, dir, "25-lead-six-minimum" + suffix, SpinelEditor::minWidth, SpinelEditor::minHeight, theme);
    }
    // Every status in the narrowest rows; the list is not read again within the scene's last frames.
    scene (*bench.lead, dir, "26-lead-every-status-dark", SpinelEditor::minWidth, 600, T::dark, [] (SpinelEditor& e)
    {
        std::vector<ui::DoublesList::Row> rows;
        for (std::uint32_t s = 1; s <= static_cast<std::uint32_t> (learn::Status::tooShort); ++s)
            rows.push_back ({ s, s == 5 ? "A double with quite a long name" : "Harmony high", s, 12, 80.0f });
        e.getDoubles().show (rows);
    });
}

void renderScenes (const juce::File& dir)
{
    renderLeadScenes (dir);
    constexpr int w = SpinelEditor::defaultWidth, h = SpinelEditor::defaultHeight;
    {
        Bench bench (0);
        scene (*bench.lead, dir, "01-lead-alone-dark", w, h, T::dark);
        SpinelProcessor other;
        other.setRole (Role::dbl);
        bench.lead->setRole (Role::dbl);
        juce::Thread::sleep (200);
        scene (other, dir, "02-double-no-lead-dark", w, h, T::dark);
    }

    Bench bench (4);
    bench.linked();
    scene (bench.dbl(), dir, "03-double-not-learned-dark", w, h, T::dark);
    scene (*bench.lead, dir, "04-lead-not-learned-light", w, h, T::light);
    bench.dbl().getEngine().learn (true);
    Bench::waitFor ([&] { return bench.dbl().getEngine().status() == learn::Status::armed; });
    bench.play (0.0, 3.0);
    Bench::waitFor ([&] { return bench.dbl().getEngine().secondsHeard() > 2.5; });
    scene (bench.dbl(), dir, "05-double-listening-dark", w, h, T::dark);
    scene (*bench.lead, dir, "06-lead-listening-dark", w, h, T::dark);
    bench.stop();
    Bench::waitFor ([&] { return ! learn::isLearning (bench.dbl().getEngine().status()); });

    bench.learn();
    for (const auto theme : { T::dark, T::light })
    {
        const juce::String suffix = theme == T::dark ? "-dark" : "-light";
        scene (bench.dbl(), dir, "07-double-learned" + suffix, w, h, theme, {}, true);
        scene (*bench.lead, dir, "08-lead-learned" + suffix, w, h, theme, {}, true);
    }

    const auto edit = [] (SpinelEditor& e)
    {
        auto& c = e.getController();
        const auto point = c.points()[c.points().size() / 3];
        c.apply (c.withMoved (point, { point.at.lead, point.at.dbl + 0.03 }).edits, "Move point");
        c.apply (c.withLeftAlone (6.4, 8.1), "Leave alone");
        e.getTiming().keyPressed (juce::KeyPress (juce::KeyPress::rightKey));
    };
    scene (bench.dbl(), dir, "09-double-edited-dark", w, h, T::dark, edit);
    bench.play (2.0, 4.0);
    auto known = *bench.dbl().getEngine().learned();
    for (auto& r : known.regions)
        for (std::size_t i = 0; i < r.points.size(); ++i)
            r.points[i].doubt = i % 9 == 4 ? 5.0 : 1.0;
    bench.dbl().getEngine().setLearned (known);
    scene (bench.dbl(), dir, "18-double-to-check-dark", w, h, T::dark);
    scene (bench.dbl(), dir, "10-double-playing-light", w, h, T::light);
    bench.stop();
    scene (bench.dbl(), dir, "11-double-minimum-dark", SpinelEditor::minWidth, SpinelEditor::minHeight, T::dark);
    scene (*bench.lead, dir, "12-lead-minimum-light", SpinelEditor::minWidth, SpinelEditor::minHeight, T::light);
    scene (bench.dbl(), dir, "13-double-large-dark", 1400, 700, T::dark);
    const auto aligned = [] (SpinelEditor& e) { e.getTiming().setAligned (true); };
    scene (bench.dbl(), dir, "19-double-aligned-dark", w, h, T::dark, aligned);
    scene (bench.dbl(), dir, "20-double-aligned-light", w, h, T::light, aligned);
    scene (bench.dbl(), dir, "21-double-aligned-zoomed-dark", w, h, T::dark, [&aligned] (SpinelEditor& e)
    {
        aligned (e);
        for (int i = 0; i < 5; ++i)
            e.getTiming().keyPressed (juce::KeyPress ('+', {}, '+'));
    });
    scene (bench.dbl(), dir, "14-double-zoomed-dark", w, h, T::dark, [] (SpinelEditor& e)
    {
        for (int i = 0; i < 6; ++i)
            e.getTiming().keyPressed (juce::KeyPress ('+', {}, '+'));
    });
    scene (bench.dbl(), dir, "15-help-dialog-light", w, h, T::light, [] (SpinelEditor& e) { e.performSettingsItem (SpinelEditor::helpItem); });
    tools::setBypass (bench.dbl(), true);
    scene (bench.dbl(), dir, "16-double-bypassed-dark", w, h, T::dark);
    tools::setBypass (bench.dbl(), false);
    scene (bench.dbl(), dir, "17-manual-card-dark", w, h, T::dark, [] (SpinelEditor& e)
    {
        auto& knob = e.getTightness();
        knob.mouseEnter (makeEvent (knob, knob.getLocalBounds().toFloat().getCentre(), {}));
        e.openManual (&knob, knob.getHelp(), false);
    });
}

void timeRendering()
{
    Bench bench;
    bench.learn();
    wb::userSettings::setWindowSize ({ SpinelEditor::defaultWidth, SpinelEditor::defaultHeight });
    SpinelEditor editor (bench.dbl());
    editor.setVisible (true);
    timeRepaints (editor);
    timeFrames ([&] (int i) { editor.animateFrame (i / 60.0); });
}

} // namespace

int main (int argc, char* argv[])
{
    const spinel::tools::PrivateSegment segment;

    return runSnapshotTool (argc, argv, {
        .pluginName = "Spinel",
        .makeProcessor = [] { return std::make_unique<SpinelProcessor>(); },
        .runSelfTest = spinel::tools::runUiSelfTest,
        .renderScenes = renderScenes,
        .timeRendering = timeRendering,
    });
}
