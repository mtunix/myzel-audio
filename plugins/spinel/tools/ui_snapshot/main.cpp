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
            rows.push_back ({ s, s == 5 ? "A double with quite a long name" : "Harmony high", s, 12, 80.0f, 0, { 0.0, 185.0, 1 }, { 62.3, 66.1, 1 } });
        e.getDoubles().show (rows);
    });
}

/** A song of real length: the lateness curve, the strip of the whole song, and close to one match. */
void renderSongScenes (const juce::File& dir)
{
    constexpr int w = SpinelEditor::defaultWidth, h = SpinelEditor::defaultHeight;
    Bench bench (1, 180.0);
    bench.learn();
    auto known = *bench.dbl().getEngine().learned();
    for (auto& r : known.regions)
        for (std::size_t i = 0; i < r.points.size(); ++i)
            r.points[i].doubt = i % 41 == 17 ? 5.0 : 1.0;
    bench.dbl().getEngine().setLearned (known);
    bench.dbl().getEngine().waitForPlan (20000);
    for (const auto theme : { T::dark, T::light })
        scene (bench.dbl(), dir, juce::String ("27-song") + (theme == T::dark ? "-dark" : "-light"), w, h, theme);
    const auto aligned = [] (SpinelEditor& e) { e.getTiming().setAligned (true); };
    scene (bench.dbl(), dir, "28-song-aligned-dark", w, h, T::dark, aligned);
    scene (bench.dbl(), dir, "29-song-check-next-dark", w, h, T::dark, [] (SpinelEditor& e) { e.getTiming().checkNext(); });
}

/** Eight seconds into Learn: with a lead that sings, and with one that is muted. */
void renderListeningScenes (const juce::File& dir)
{
    for (const auto silent : { false, true })
    {
        Bench bench;
        if (silent)
            std::fill (bench.leadAudio.begin(), bench.leadAudio.end(), 0.0f);
        bench.linked();
        bench.dbl().getEngine().learn (true);
        Bench::waitFor ([&] { return bench.dbl().getEngine().status() == learn::Status::armed; });
        for (int s = 0; s < 8; ++s)
        {
            bench.play (s, s + 1.0);
            Bench::waitFor ([&] { return bench.dbl().getEngine().secondsHeard() > s + 0.5; }, 1000);
        }
        juce::Thread::sleep (300);
        scene (bench.dbl(), dir, silent ? "31-listening-silent-lead-dark" : "30-listening-dark", SpinelEditor::defaultWidth, SpinelEditor::defaultHeight, T::dark);
        scene (*bench.lead, dir, silent ? "33-lead-listening-silent-dark" : "32-lead-listening-dark", SpinelEditor::defaultWidth, SpinelEditor::defaultHeight, T::dark);
    }
}

/** What a session goes through after Learn: parts left alone, tracks sung again, Bypass in the lead, two leads. */
void renderChangeScenes (const juce::File& dir)
{
    constexpr int w = SpinelEditor::defaultWidth, h = SpinelEditor::defaultHeight;
    {
        Bench bench (4);
        bench.learn();
        const auto alone = [] (SpinelEditor& e) { e.getController().apply (e.getController().withLeftAlone (6.4, 8.1), "Leave alone"); };
        scene (bench.dbl (2), dir, "34-left-alone-light", w, h, T::light, alone);
        scene (bench.dbl (2), dir, "35-part-chosen-dark", w, h, T::dark, [] (SpinelEditor& e) { e.getTiming().setSpan (3.05, 4.7); });
        tools::setBypass (*bench.lead, true);
        juce::Thread::sleep (300);
        scene (*bench.lead, dir, "36-lead-bypasses-dark", w, h, T::dark);
        scene (bench.dbl (1), dir, "37-bypassed-by-lead-dark", w, h, T::dark);
        tools::setBypass (*bench.lead, false);

        const auto other = testing::sing (testing::makeLine (0.8, 11.2, 91), 12.0, Bench::rate);
        const auto replace = [&other] (std::vector<float>& audio, int from, int to) { std::copy (other.begin() + from * 48000, other.begin() + to * 48000, audio.begin() + from * 48000); };
        replace (bench.audio[0], 6, 9);
        bench.playSlowly();
        scene (bench.dbl (0), dir, "38-double-changed-dark", w, h, T::dark);
        replace (bench.leadAudio, 2, 4);
        bench.playSlowly();
        scene (bench.dbl (0), dir, "39-both-changed-light", w, h, T::light);
        scene (bench.dbl (1), dir, "40-lead-changed-dark", w, h, T::dark);
        scene (*bench.lead, dir, "41-lead-changed-list-dark", w, h, T::dark);
        scene (bench.dbl (1), dir, "42-swap-dark", w, h, T::dark, [] (SpinelEditor& e) { e.getRole().setIndex (0); });
        scene (bench.dbl (1), dir, "43-lead-changed-minimum-light", SpinelEditor::minWidth, SpinelEditor::minHeight, T::light);
        bench.leadAudio = other;
        bench.playSlowly();
        scene (bench.dbl (1), dir, "45-another-lead-dark", w, h, T::dark);
        scene (bench.dbl (1), dir, "46-another-lead-minimum-light", SpinelEditor::minWidth, SpinelEditor::minHeight, T::light);
        scene (*bench.lead, dir, "47-another-lead-list-dark", w, h, T::dark);
    }
    SpinelProcessor first, second, third;
    second.setRole (Role::lead);
    third.setRole (Role::dbl);
    juce::Thread::sleep (300);
    scene (third, dir, "44-two-leads-dark", w, h, T::dark);
}

void renderScenes (const juce::File& dir)
{
    // One group at a time, for several runs beside each other: lead, song, listen, change, double.
    const auto only = juce::SystemStats::getEnvironmentVariable ("SPINEL_SCENES", {});
    const auto wanted = [&only] (const char* group) { return only.isEmpty() || only == group; };
    if (wanted ("song"))
        renderSongScenes (dir);
    if (wanted ("listen"))
        renderListeningScenes (dir);
    if (wanted ("change"))
        renderChangeScenes (dir);
    if (wanted ("lead"))
        renderLeadScenes (dir);
    if (! wanted ("double"))
        return;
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
