#include "SelfTest.h"

#include "Bench.h"

#include "common/testing/UiTestKit.h"
#include "common/ui/workbench/UserSettings.h"
#include "dsp/link/TapEndpoint.h"
#include "ui/switch/SwitchEditor.h"
#include "ui/tap/TapEditor.h"

#include <cmath>

namespace calcite::tools
{

namespace
{
using myzel::testing::check;
using myzel::testing::failures;
using myzel::testing::makeEvent;
namespace wb = myzel::workbench;

template <typename Editor>
void frames (Editor& editor, int n)
{
    static double t = 0.0;
    for (int i = 0; i < n; ++i)
        editor.animateFrame (t += 1.0 / 60.0);
}

void pump (int ms)
{
    juce::MessageManager::getInstance()->runDispatchLoopUntil (ms);
}

int menuItemTicked (const juce::PopupMenu& menu, int id)
{
    for (juce::PopupMenu::MenuItemIterator it (menu, true); it.next();)
        if (it.getItem().itemID == id)
            return it.getItem().isTicked ? 1 : 0;
    return -1;
}

juce::StringArray menuTexts (const juce::PopupMenu& menu)
{
    juce::StringArray texts;
    for (juce::PopupMenu::MenuItemIterator it (menu, true); it.next();)
        if (it.getItem().itemID != 0)
            texts.add (it.getItem().text);
    return texts;
}

juce::String stateXml (juce::AudioProcessor& p)
{
    juce::MemoryBlock block;
    p.getStateInformation (block);
    if (auto xml = juce::AudioProcessor::getXmlFromBinary (block.getData(), (int) block.getSize()))
        return xml->toString();
    return {};
}

struct GestureCount final : juce::AudioProcessorParameter::Listener
{
    explicit GestureCount (juce::AudioProcessorParameter& p) : param (p) { param.addListener (this); }
    ~GestureCount() override { param.removeListener (this); }

    void parameterValueChanged (int, float) override {}
    void parameterGestureChanged (int, bool starting) override { (starting ? begins : ends)++; }

    juce::AudioProcessorParameter& param;
    int begins = 0, ends = 0;
};

//==============================================================================
void checkWindows()
{
    std::printf ("Windows\n");
    Bench bench;

    {
        SwitchEditor editor (*bench.sw);
        check (editor.getWidth() == 420 && editor.getHeight() == 240, "Switch opens at 420 x 240 with no stored size");
        auto* c = editor.getConstrainer();
        check (c != nullptr && c->getMinimumWidth() == 420 && c->getMinimumHeight() == 240 && c->getFixedAspectRatio() <= 0.0,
               "Switch resizes freely from 420 x 240");
        check (menuItemTicked (editor.settingsMenu(), ui::sizeItem) == 1, "the settings menu ticks S at 420 x 240");

        editor.performSettingsItem (ui::sizeItem + 2);
        check (editor.getWidth() == 700 && editor.getHeight() == 400, "L is 700 x 400");
        check (wb::userSettings::windowSize ("switch") == juce::Rectangle<int> (700, 400), "Switch's size is a user setting");
        check (wb::userSettings::windowSize ("tap").isEmpty() && wb::userSettings::windowSize().isEmpty(),
               "kept under Switch's own name");
        check (! stateXml (*bench.sw).contains ("indowWidth"), "never in the session");
    }
    {
        SwitchEditor second (*bench.sw);
        check (second.getWidth() == 700 && second.getHeight() == 400, "a new Switch editor opens at the user's size");
        second.setWindowSize (100, 100);
        check (second.getWidth() == 420 && second.getHeight() == 240, "setWindowSize stops at the minimum");
    }
    {
        TapEditor editor (*bench.tap);
        check (editor.getWidth() == 320 && editor.getHeight() == 140, "Tap opens at 320 x 140 with no stored size");
        auto* c = editor.getConstrainer();
        check (c != nullptr && c->getMinimumWidth() == 320 && c->getMinimumHeight() == 140, "Tap resizes freely from 320 x 140");
        editor.performSettingsItem (ui::sizeItem + 1);
        check (editor.getWidth() == 400 && editor.getHeight() == 176 && wb::userSettings::windowSize ("tap") == juce::Rectangle<int> (400, 176)
                   && wb::userSettings::windowSize ("switch") == juce::Rectangle<int> (420, 240),
               "Tap's size is kept apart from Switch's");
        check (menuItemTicked (editor.settingsMenu(), ui::helpItem) == -1, "Tap's menu has no Help (no room for the dialog)");
    }

    wb::userSettings::setWindowSize ({ 420, 240 }, "switch");
    wb::userSettings::setWindowSize ({ 320, 140 }, "tap");
}

//==============================================================================
void checkLayout()
{
    std::printf ("Layout\n");
    Bench bench;
    SwitchEditor editor (*bench.sw);
    TapEditor tapEditor (*bench.tap);
    editor.setVisible (true);
    tapEditor.setVisible (true);

    auto switchFailures = 0, tapFailures = 0, sizes = 0;
    juce::String first;

    for (int w = 420; w <= 1260; w += 70)
        for (int h = 240; h <= 720; h += 40)
        {
            ++sizes;
            editor.setSize (w, h);
            const auto& l = editor.getLayout();
            const auto window = editor.getLocalBounds();
            const auto inner = window.reduced (12, 0);
            const auto where = juce::String (w) + " x " + juce::String (h);

            auto fail = [&] (const char* what)
            {
                if (switchFailures++ == 0)
                    first = where + ": " + what;
            };

            for (const auto& r : { l.mix, l.reference, l.tap, l.matchValue, l.trimTitle, l.trim.withTrimmedLeft ((int) wb::ValueField::gap), l.placement })
                if (! inner.contains (r))
                    fail ("a part leaves the window's margins");
            if (! l.status.contains (l.placement))
                fail ("Placement leaves the status line");
            if (l.mix.intersects (l.reference) || l.mix.getBottom() > l.controls.getY() || l.controls.getBottom() > l.status.getY())
                fail ("parts overlap");
            if (l.tap.getRight() > (int) l.dividers[0].getX() || l.matchValue.getRight() > (int) l.dividers[1].getX())
                fail ("a column runs into the next");
            if (l.mix.getHeight() < 96 || l.mix.getWidth() != l.reference.getWidth())
                fail ("the panels are unequal or shorter than 96 px");

            // The widest figure the panels may show, with its unit, inside the panel's padding.
            juce::SharedResourcePointer<wb::Fonts> fonts;
            auto& panel = editor.getMixPanel();
            const auto figure = wb::textWidth (fonts->mono (panel.numberSize()), wb::withMinus ("-99.9"))
                              + 5.0f + wb::textWidth (fonts->mono (wb::type::control), "LUFS");
            if (figure > (float) panel.getWidth() - 24.0f)
                fail ("the loudness figure does not fit its panel");

            const auto matchWidth = wb::textWidth (fonts->mono (wb::type::total), wb::withMinus ("-24.0 dB"));
            if (matchWidth > (float) l.matchValue.getWidth())
                fail ("the match figure does not fit");
        }

    check (switchFailures == 0, ("Switch: every part inside the window, no overlaps, the figures fit (" + juce::String (sizes) + " sizes"
                                 + (switchFailures > 0 ? ", first: " + first : juce::String()) + ")").toRawUTF8());

    for (int w = 320; w <= 960; w += 80)
        for (int h = 140; h <= 420; h += 35)
        {
            tapEditor.setSize (w, h);
            const auto& l = tapEditor.getLayout();
            const auto inner = tapEditor.getLocalBounds().reduced (12, 0);
            if (! inner.contains (l.name) || ! inner.contains (l.meter) || l.lamp.getBottom() > l.meter.getY()
                || l.header.getBottom() > l.name.getY())
                ++tapFailures;
        }
    check (tapFailures == 0, "Tap: the name, lamp and meter stay inside the window and apart, at every size");
}

//==============================================================================
void checkInteraction()
{
    std::printf ("Interaction\n");
    Bench bench;
    auto& sw = *bench.sw;
    auto& state = sw.getState();
    SwitchEditor editor (sw);
    editor.setVisible (true);
    frames (editor, 2);

    {
        GestureCount gestures (*state.getParameter (params::listen));
        editor.getReferencePanel().triggerClick();
        pump (20);
        check (valueOf (state, params::listen) > 0.5f && gestures.begins == 1 && gestures.ends == 1,
               "a click on Reference listens to it, one host gesture");
        frames (editor, 1);
        check (editor.getReferencePanel().isActive() && ! editor.getMixPanel().isActive(), "the Reference panel is lit");

        editor.getReferencePanel().triggerClick();
        pump (20);
        check (valueOf (state, params::listen) > 0.5f && gestures.begins == 1, "a click on the lit panel changes nothing");

        editor.getMixPanel().triggerClick();
        pump (20);
        check (valueOf (state, params::listen) < 0.5f, "a click on Mix goes back");
    }

    const juce::KeyPress space (juce::KeyPress::spaceKey);
    check (editor.keyPressed (space) && valueOf (state, params::listen) > 0.5f, "Space listens to the reference");
    check (editor.keyPressed (space) && valueOf (state, params::listen) > 0.5f, "held down, its repeats change nothing");
    editor.keyStateChanged (false);
    check (editor.keyPressed (space) && valueOf (state, params::listen) < 0.5f, "pressed again, the mix");
    editor.keyStateChanged (false);
    {
        auto& header = editor.getHeader();
        auto leavesSpace = true;
        for (auto* b : std::initializer_list<wb::HelpedButton*> { &editor.getMixPanel(), &editor.getReferencePanel(),
                                                                       &editor.getReferenceButton(), &editor.getMatchSwitch(),
                                                                       &editor.getPlacementButton(), &header.getBypass(),
                                                                       &header.getSettings() })
            leavesSpace = leavesSpace && ! b->keyPressed (space);
        pump (20);
        check (leavesSpace && valueOf (state, params::listen) < 0.5f && valueOf (state, params::match) > 0.5f
                   && valueOf (state, params::bypass) < 0.5f,
               "Switch's buttons leave Space to Listen (none clicks)");
    }

    editor.getMatchSwitch().triggerClick();
    pump (20);
    frames (editor, 1);
    check (valueOf (state, params::match) < 0.5f && ! editor.getMatchSwitch().getToggleState(), "the switch turns Match off");
    editor.getMatchSwitch().triggerClick();
    pump (20);
    frames (editor, 1);
    check (valueOf (state, params::match) > 0.5f && editor.getMatchSwitch().getToggleState(), "and on");

    tools::setParam (state, params::match, 0.0f);
    frames (editor, 1);
    check (! editor.getMatchSwitch().getToggleState(), "Match set by the host shows on the switch");
    tools::setParam (state, params::match, 1.0f);

    auto& trim = editor.getTrim();
    trim.openTextEntry();
    trim.commitEntryForTest (wb::withMinus ("-3"));
    check (std::abs (valueOf (state, params::trim) + 3.0f) < 1.0e-4f, "Trim takes a typed -3");
    trim.keyPressed (juce::KeyPress (juce::KeyPress::upKey));
    trim.endBurst();
    check (std::abs (valueOf (state, params::trim) + 2.9f) < 1.0e-4f, "an arrow key steps Trim by 0.1 dB");
    trim.keyPressed (juce::KeyPress (juce::KeyPress::deleteKey));
    check (std::abs (valueOf (state, params::trim)) < 1.0e-6f, "Delete resets Trim to 0 dB");

    editor.getHeader().getBypass().triggerClick();
    pump (20);
    frames (editor, 1);
    check (valueOf (state, params::bypass) > 0.5f && editor.getHeader().getBypass().isOn(), "Bypass engages, in its caution colour");
    editor.getHeader().getBypass().triggerClick();
    pump (20);

    check (editor.getMixPanel().isToggleable() && editor.getReferencePanel().isToggleable() && editor.getMatchSwitch().isToggleable(),
           "the panels and Match's switch report on or off to accessibility");

    // Every help sentence shows whole in the status line of the smallest window: the whole line, which
    // Placement gives up while another control's help shows; Placement's own beside it.
    juce::SharedResourcePointer<wb::Fonts> fonts;
    juce::StringArray cut;
    for (const auto* id : { params::listen, params::match, params::trim, params::bypass, "mix", "reference", "tap", "settings", "placement" })
    {
        const auto room = (float) (SwitchEditor::minWidth - 24) - (juce::String (id) == "placement" ? (float) editor.getPlacementButton().getWidth() + 8.0f : 0.0f);
        const auto h = editor.getController().help (id);
        if (wb::textWidth (fonts->sansSemiBold (wb::type::control), h.title) + 7.0f + wb::textWidth (fonts->sans (wb::type::control), h.text) > room)
            cut.add (id);
    }
    check (cut.isEmpty(), ("every help sentence fits the status line at 420 px" + (cut.isEmpty() ? juce::String() : ": not " + cut.joinIntoString (", "))).toRawUTF8());
}

//==============================================================================
void checkReference()
{
    std::printf ("Reference and status\n");

    {
        Bench bench (false, true);
        SwitchEditor editor (*bench.sw);
        frames (editor, 2);
        check (editor.getReferenceButton().shownText() == "No Tap" && editor.getStatusLine().shown().title == "No Tap",
               "no Tap running: the drop-down and the status say so");
        check (menuTexts (editor.referenceMenu()) == juce::StringArray ("No Tap is running"), "and the menu offers nothing to choose");
        check (editor.matchText() == juce::String (juce::CharPointer_UTF8 ("\xe2\x80\x94")), "nothing measured: no match figure");
    }

    Bench bench;
    auto& sw = *bench.sw;
    SwitchEditor editor (sw);
    frames (editor, 2);
    check (editor.getStatusLine().shown().title == "No signal" && ! editor.getStatusLine().shown().lit,
           "a Tap that has not run: No signal, the lamp hollow");
    check (editor.getReferenceButton().shownText() == "Reference", "the only Tap is chosen, by its name");

    bench.play (4.0);
    frames (editor, 2);
    const auto& shown = editor.getStatusLine().shown();
    check (shown.title == "Linked" && shown.lit && shown.text.contains ("Reference"), "linked once it plays: the lamp lit, the name");

    const auto matchDb = sw.getReadouts().matchDb.load();
    check (editor.matchShownApplied() && editor.matchText().contains (juce::String (std::abs (matchDb), 1)), "the match figure, applied");
    check (editor.getMixPanel().shownLoudness().isNotEmpty() && editor.getReferencePanel().shownLoudness().isNotEmpty(),
           "both panels show their loudness");

    tools::setParam (sw.getState(), params::match, 0.0f);
    bench.play (0.2);
    frames (editor, 1);
    check (! editor.matchShownApplied() && editor.matchText().contains (juce::String (std::abs (sw.getReadouts().matchDb.load()), 1))
               && std::abs (sw.getReadouts().matchDb.load()) > 1.0f,
           "Match off still shows the difference, as not applied");
    tools::setParam (sw.getState(), params::match, 1.0f);

    // A second Tap with the same name: the menu tells them apart; choosing one stores its link ID.
    TapProcessor second;
    second.prepareToPlay (Bench::rate, Bench::block);
    editor.refreshTaps();
    const auto texts = menuTexts (editor.referenceMenu());
    check (texts == juce::StringArray ("Reference", "Reference (2)"), ("two Taps of one name: " + texts.joinIntoString (", ")).toRawUTF8());
    check (menuItemTicked (editor.referenceMenu(), 1) == 1 && menuItemTicked (editor.referenceMenu(), 2) == 0, "the chosen one is ticked");

    editor.performReferenceItem (2);
    check (sw.getReferenceId() == second.getLinkId(), "choosing the second stores its link ID");
    check (menuItemTicked (editor.referenceMenu(), 2) == 1, "and ticks it");

    second.setTapName ("Album master");
    editor.refreshTaps();
    frames (editor, 1);
    check (editor.getReferenceButton().shownText() == "Album master", "a renamed Tap shows its new name");

    editor.performReferenceItem (1);
    check (sw.getReferenceId() == bench.tap->getLinkId(), "and back to the first");

    // Rendering: the mix is passed whatever Listen says.
    tools::setParam (sw.getState(), params::listen, 1.0f);
    sw.setNonRealtime (true);
    bench.play (0.1);
    frames (editor, 1);
    check (editor.getStatusLine().shown().title == "Rendering", "an offline render says so");
    sw.setNonRealtime (false);
    tools::setParam (sw.getState(), params::listen, 0.0f);

    // Placement: the button at the status line's right end names it, its menu changes it; the session keeps it.
    check (editor.getPlacementButton().shownText() == "Master bus" && menuItemTicked (editor.placementMenu(), SwitchEditor::masterBusItem) == 1
               && menuItemTicked (editor.placementMenu(), SwitchEditor::anyTrackItem) == 0 && sw.getLatencySamples() == 0,
           "Placement: the button says Master bus, its menu ticks it, no latency");
    check (! menuTexts (editor.settingsMenu()).joinIntoString ("|").contains ("track"), "and the settings menu keeps to theme, size and help");
    check (menuTexts (editor.placementMenu()).contains ("Any track, +20 ms latency"), "Any track names its delay");
    {
        const auto& l = editor.getLayout();
        const auto b = editor.getPlacementButton().getBounds();
        check (l.status.contains (b) && b.getRight() == l.status.getRight() - 12, "the button sits inside the status line, 12 px from the edge");
    }
    editor.performPlacementItem (SwitchEditor::anyTrackItem);
    bench.play (0.1);
    frames (editor, 1);
    check (sw.isAnyTrack() && sw.getLatencySamples() == 960 && menuItemTicked (editor.placementMenu(), SwitchEditor::anyTrackItem) == 1,
           "choosing Any track reports 20 ms of latency and ticks it");
    check (editor.getPlacementButton().shownText() == "Any track +20 ms", "the button says so");
    check (stateXml (sw).contains ("anyTrack=\"1\""), "and the session keeps it");
    sw.setAnyTrack (false);
    bench.play (0.1);
    frames (editor, 1);
    check (! sw.isAnyTrack() && sw.getLatencySamples() == 0 && editor.getPlacementButton().shownText() == "Master bus",
           "a change from outside the editor (a session) reaches the button");

    // Switch running before its Tap (two plain tracks): Tap late, pointing at Any track.
    bench.playSwitchFirst (0.5);
    frames (editor, 1);
    {
        const auto& late = editor.getStatusLine().shown();
        check (late.title == "Tap late" && late.text.contains ("Any track") && late.lamp && ! late.lit,
               "Switch ahead of its Tap: Tap late, the lamp hollow, Any track named");
        const auto room = (float) (SwitchEditor::minWidth - 24 - editor.getPlacementButton().getWidth() - 8) - 14.0f;
        juce::SharedResourcePointer<wb::Fonts> fonts;
        check (wb::textWidth (fonts->sansSemiBold (wb::type::control), late.title) + 7.0f + wb::textWidth (fonts->sans (wb::type::control), late.text) <= room,
               "and the line fits at 420 px");
    }
    editor.performPlacementItem (SwitchEditor::anyTrackItem);
    bench.playSwitchFirst (0.5);
    juce::Thread::sleep (1100);
    bench.playSwitchFirst (0.2);
    frames (editor, 1);
    check (editor.getStatusLine().shown().title == "Linked", "with Any track, the same order plays: Linked");
    editor.performPlacementItem (SwitchEditor::masterBusItem);
    bench.play (0.1);

    // Help under the pointer takes the status line, and gives it back.
    auto& m = editor.getMatchSwitch();
    m.mouseEnter (makeEvent (m, m.getLocalBounds().toFloat().getCentre(), {}));
    check (editor.getStatusLine().shown().title == "Match" && ! editor.getStatusLine().shown().lamp, "hovering Match explains it");
    check (! editor.getPlacementButton().isVisible(), "and Placement gives it the whole line");
    m.mouseExit (makeEvent (m, {}, {}));
    bench.play (0.1);
    frames (editor, 1);
    check (editor.getStatusLine().shown().title == "Linked" && editor.getPlacementButton().isVisible(), "leaving it, the link's state and Placement are back");
    {
        auto& pb = editor.getPlacementButton();
        pb.mouseEnter (makeEvent (pb, pb.getLocalBounds().toFloat().getCentre(), {}));
        check (editor.getStatusLine().shown().title == "Placement" && pb.isVisible(), "hovering Placement explains it, and it stays");
        pb.mouseExit (makeEvent (pb, {}, {}));
    }
}

//==============================================================================
void checkTap()
{
    std::printf ("Tap\n");
    Bench bench (true, false);
    auto& tap = *bench.tap;
    TapEditor editor (tap);
    editor.setVisible (true);
    frames (editor, 2);

    check (editor.getNameField().getText() == "Reference", "the field shows the Tap's name");
    check (editor.lampTitle() == "Waiting", "no Switch: Waiting");

    auto& field = editor.getNameField();
    auto type = [&] (const juce::String& text)
    {
        field.setText (text, true);
        pump (20);
    };
    type ("Album master");
    field.onReturnKey();
    check (tap.getTapName() == "Album master", "Return stores a typed name");

    type ("   ");
    field.onReturnKey();
    check (tap.getTapName() == "Reference" && field.getText() == "Reference", "an empty name falls back to Reference");

    type ("Something");
    field.onEscapeKey();
    check (tap.getTapName() == "Reference" && field.getText() == "Reference", "Escape leaves the name as it was");

    tap.setTapName ("From a session");
    frames (editor, 1);
    check (field.getText() == "From a session", "a name restored by the host shows in the field");
    field.onFocusLost();
    check (tap.getTapName() == "From a session", "leaving the field untouched keeps the restored name");

    {
        TapEditor closing (tap);
        auto& f = closing.getNameField();
        f.setText ("Typed, never confirmed", true);
        pump (20);
    }
    check (tap.getTapName() == "Typed, never confirmed", "a name typed and not confirmed is kept when the window closes");
    tap.setTapName ("From a session");
    frames (editor, 1);

    SwitchProcessor sw;
    sw.prepareToPlay (Bench::rate, Bench::block);
    sw.refreshLink();
    juce::AudioBuffer<float> buffer (2, Bench::block);
    juce::MidiBuffer midi;
    for (int b = 0; b < 20; ++b)
    {
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < Bench::block; ++i)
                buffer.setSample (ch, i, (i % 2 == 0 ? 0.5f : -0.5f));
        tap.processBlock (buffer, midi);
        buffer.clear();
        sw.processBlock (buffer, midi);
    }
    frames (editor, 1);
    check (editor.lampTitle() == "Linked", "a Switch reading it: Linked");
    check (std::abs (editor.shownPeakDb (0) + 6.02f) < 0.2f && std::abs (editor.shownPeakDb (1) + 6.02f) < 0.2f,
           "the meter's peak reads the -6 dBFS sent");
    for (int i = 0; i < 90; ++i)
        frames (editor, 1);
    check (std::abs (editor.shownRmsDb (0) + 6.02f) < 0.3f, "its RMS settles on the -6 dB sent, frames without a block included");
    tap.takeSendLevels();

    for (int i = 0; i < 120; ++i)
        frames (editor, 1);
    check (editor.shownPeakDb (0) <= TapEditor::meterFloorDb + 0.01f, "with nothing sent the peak falls to the floor");
}

//==============================================================================
void checkThemeAndContrast()
{
    std::printf ("Theme and contrast\n");
    Bench bench;
    SwitchEditor editor (*bench.sw);
    TapEditor tapEditor (*bench.tap);

    editor.performSettingsItem (ui::themeItem + (int) wb::ThemeChoice::light);
    check (wb::userSettings::theme() == wb::ThemeChoice::light && wb::theme::currentName() == wb::ThemeName::light,
           "Light from Switch's menu");
    check (menuItemTicked (tapEditor.settingsMenu(), ui::themeItem + (int) wb::ThemeChoice::light) == 1, "and Tap's menu ticks it");
    tapEditor.performSettingsItem (ui::themeItem + (int) wb::ThemeChoice::dark);
    check (wb::theme::currentName() == wb::ThemeName::dark, "Dark from Tap's");

    // The other plugin is another binary: its choice arrives only through the settings file.
    wb::userSettings::setTheme (wb::ThemeChoice::light);
    for (int i = 0; i < 70; ++i)
        frames (tapEditor, 1);
    check (wb::theme::currentName() == wb::ThemeName::light, "a theme the other plugin chose reaches an open window within a second");
    wb::userSettings::setTheme (wb::ThemeChoice::dark);
    for (int i = 0; i < 70; ++i)
        frames (editor, 1);

    const auto& brand = wb::brand();
    check (brand.name == "Calcite", "one brand, Calcite, for both");

    for (const auto name : { wb::ThemeName::dark, wb::ThemeName::light })
    {
        const auto& t = wb::theme::tokens (name);
        const auto label = juce::String (name == wb::ThemeName::dark ? "Dark" : "Light");
        constexpr double text = 4.5, graphic = 3.0;

        const std::vector<wb::theme::ContrastPair> pairs {
            { "text on background", t.text, t.background, text },
            { "text on surface", t.text, t.surface, text },
            { "text on raised", t.text, t.raised, text },
            { "text on canvas", t.text, t.canvas, text },
            { "text on the lit panel", t.text, t.selectedTint, text },
            { "secondary on background", t.secondary, t.background, text },
            { "secondary on surface", t.secondary, t.surface, text },
            { "secondary on raised", t.secondary, t.raised, text },
            { "secondary on canvas", t.secondary, t.canvas, text },
            { "secondary on the lit panel", t.secondary, t.selectedTint, text },
            { "the accent's ink on the lit panel (title)", t.accentText, t.selectedTint, text },
            { "the lit panel's edge on background", t.accentText, t.background, graphic },
            { "the lamp lit on canvas", t.accentText, t.canvas, graphic },
            { "the lamp lit on raised", t.accentText, t.raised, graphic },
            { "Match on, the switch on background", t.accentText, t.background, graphic },
            { "the meter's RMS on its track", t.meterRms, t.track, graphic },
            { "caution on surface (Bypass)", t.caution, t.surface, text },
        };

        auto failed = 0;
        juce::String worst;
        auto lowest = 99.0;
        for (const auto& p : pairs)
        {
            const auto ratio = wb::theme::contrast (p.foreground, p.background);
            if (ratio < p.minimum)
                ++failed;
            if (ratio / p.minimum < lowest)
            {
                lowest = ratio / p.minimum;
                worst = juce::String (p.what) + " " + juce::String (ratio, 2) + ":1";
            }
        }
        check (failed == 0, (label + ": " + juce::String ((int) pairs.size()) + " pairs at 4.5:1 (text) or 3:1 (marks); closest " + worst).toRawUTF8());
    }
}

//==============================================================================
void checkLifetime()
{
    std::printf ("Lifetime\n");
    Bench bench;
    for (int i = 0; i < 4; ++i)
    {
        auto a = std::unique_ptr<juce::AudioProcessorEditor> (bench.sw->createEditorAndMakeActive());
        auto b = std::unique_ptr<juce::AudioProcessorEditor> (bench.tap->createEditorAndMakeActive());
        a->setVisible (true);
        b->setVisible (true);
        bench.play (0.05);
        bench.sw->editorBeingDeleted (a.get());
        bench.tap->editorBeingDeleted (b.get());
    }
    {
        // A host closes a showing editor with Trim in focus (JUCE's VST3 removed()).
        auto closing = std::unique_ptr<juce::AudioProcessorEditor> (bench.sw->createEditorAndMakeActive());
        closing->addToDesktop (0);
        closing->setVisible (true);
        auto& trim = dynamic_cast<SwitchEditor&> (*closing).getTrim();
        trim.grabKeyboardFocus();
        const auto focused = trim.hasKeyboardFocus (false);
        bench.sw->editorBeingDeleted (closing.get());
        closing.reset();
        check (focused && juce::Component::getCurrentlyFocusedComponent() == nullptr,
               "Switch on the desktop closes with Trim in keyboard focus, and the focus goes with it");
    }
    check (dynamic_cast<SwitchEditor*> (std::unique_ptr<juce::AudioProcessorEditor> (bench.sw->createEditor()).get()) != nullptr
               && dynamic_cast<TapEditor*> (std::unique_ptr<juce::AudioProcessorEditor> (bench.tap->createEditor()).get()) != nullptr,
           "both plugins open their workbench editors, again and again, between blocks");
}

} // namespace

int runUiSelfTest (const myzel::testing::ScratchSession&)
{
    failures = 0;

    checkWindows();
    checkLayout();
    checkInteraction();
    checkReference();
    checkTap();
    checkThemeAndContrast();
    checkLifetime();

    std::printf ("%s: %d failure%s\n", failures == 0 ? "PASS" : "FAIL", failures, failures == 1 ? "" : "s");
    return failures;
}

} // namespace calcite::tools
