#include "SelfTest.h"

#include "Capture.h"
#include "Programme.h"

#include "common/testing/EditorSelfTest.h"
#include "common/testing/UiTestKit.h"
#include "common/testing/WorkbenchSelfTest.h"
#include "common/ui/workbench/UserSettings.h"
#include "dsp/chain/GalenaChain.h"
#include "dsp/chain/EngineDesign.h"
#include "plugin/PluginProcessor.h"
#include "ui/GalenaEditor.h"
#include "ui/UiState.h"

#include <set>

namespace
{
using namespace myzel::testing;
using namespace galena;
namespace wb = myzel::workbench;

double frameTime = 0.0;

void frames (GalenaEditor& editor, int n)
{
    for (int i = 0; i < n; ++i)
        editor.animateFrame (frameTime += 1.0 / 60.0);
}

/** Audio and frames together, as a host runs them. */
void playFrames (GalenaEditor& editor, Programme& programme, GalenaProcessor& p, int n)
{
    for (int i = 0; i < n; ++i)
    {
        programme.play (p, 1.0 / 60.0);
        editor.animateFrame (frameTime += 1.0 / 60.0);
    }
}

void pump (int ms)
{
    juce::MessageManager::getInstance()->runDispatchLoopUntil (ms);
}

// The names are UTF-8 (×, −, ⚙): never through juce::String's ASCII constructor.
juce::String str (const char* text, const juce::String& detail) { return juce::String::fromUTF8 (text) + " (" + detail + ")"; }
void check (bool ok, const juce::String& what) { myzel::testing::check (ok, what.toRawUTF8()); }
void check (bool ok, const char* what) { myzel::testing::check (ok, what); }

juce::MouseEvent dragEvent (juce::Component& c, juce::Point<float> start, juce::Point<float> pos, juce::ModifierKeys mods, bool dragged, int clicks = 1)
{
    const auto now = juce::Time::getCurrentTime();
    return { juce::Desktop::getInstance().getMainMouseSource(), pos, mods, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
             &c, &c, now, start, now, clicks, dragged };
}

/** A drag in four steps from `from` to `to`, in the component's coordinates. */
void dragFromTo (juce::Component& c, juce::Point<float> from, juce::Point<float> to, juce::ModifierKeys mods = {})
{
    c.mouseDown (dragEvent (c, from, from, mods, false));
    for (int i = 1; i <= 4; ++i)
        c.mouseDrag (dragEvent (c, from, from + (to - from) * ((float) i / 4.0f), mods, true));
    c.mouseUp (dragEvent (c, from, to, mods, true));
}

struct Gestures
{
    Gestures (GalenaProcessor& p, const char* id) : param (p.getState().getParameter (id)) { param->addListener (&recorder); }
    ~Gestures() { param->removeListener (&recorder); }
    juce::AudioProcessorParameter* param;
    GestureRecorder recorder;
};

/** A parameter's gestures in order, "B" for each begin and "E" for each end. */
struct GestureOrder final : juce::AudioProcessorParameter::Listener
{
    GestureOrder (GalenaProcessor& p, const char* id) : param (p.getState().getParameter (id)) { param->addListener (this); }
    ~GestureOrder() override { param->removeListener (this); }
    void parameterValueChanged (int, float) override {}
    void parameterGestureChanged (int, bool starting) override { sequence << (starting ? "B" : "E"); }

    juce::AudioProcessorParameter* param;
    juce::String sequence;
};

/** The distinct values a parameter took while it lived. */
struct ValueRecorder final : juce::AudioProcessorParameter::Listener
{
    ValueRecorder (GalenaProcessor& p, const char* id) : param (p.getState().getParameter (id)) { param->addListener (this); }
    ~ValueRecorder() override { param->removeListener (this); }
    void parameterValueChanged (int, float v) override { values.insert (v); }
    void parameterGestureChanged (int, bool) override {}
    int distinct() const { return (int) values.size(); }

    juce::AudioProcessorParameter* param;
    std::set<float> values;
};

int menuItemTicked (const juce::PopupMenu& menu, int id)
{
    for (juce::PopupMenu::MenuItemIterator it (menu, true); it.next();)
        if (it.getItem().itemID == id)
            return it.getItem().isTicked ? 1 : 0;
    return -1;
}

juce::String menuItemText (const juce::PopupMenu& menu, int id)
{
    for (juce::PopupMenu::MenuItemIterator it (menu, true); it.next();)
        if (it.getItem().itemID == id)
            return it.getItem().text;
    return {};
}

bool disjoint (const std::vector<juce::Rectangle<int>>& areas)
{
    for (size_t i = 0; i < areas.size(); ++i)
        for (size_t j = i + 1; j < areas.size(); ++j)
            if (areas[i].intersects (areas[j]))
                return false;
    return true;
}

juce::Rectangle<int> inParent (juce::Component& c, juce::Component& parent)
{
    return parent.getLocalArea (&c, c.getLocalBounds());
}

/** The highest and lowest top edge of the kept signal's peak over the scope image's columns, in image rows. */
std::pair<int, int> signalTopRange (ui::ScopeView& scope)
{
    const auto signal = wb::theme::current().signal;
    const auto& image = scope.cachedImage();
    juce::Image::BitmapData bits (image, juce::Image::BitmapData::readOnly);
    auto highest = image.getHeight(), lowest = -1;
    for (int x = 0; x < image.getWidth(); ++x)
        for (int y = 0; y < image.getHeight() / 2; ++y)
            if (const auto c = bits.getPixelColour (x, y);
                std::abs (c.getRed() - signal.getRed()) <= 3 && std::abs (c.getGreen() - signal.getGreen()) <= 3 && std::abs (c.getBlue() - signal.getBlue()) <= 3)
            {
                highest = std::min (highest, y);
                lowest = std::max (lowest, y);
                break;
            }
    return { highest, lowest };
}

/** Pixels of the scope's image that carry the removed part's fill (at `alpha`), or its edge. */
int removedPixels (ui::ScopeView& scope, float alpha)
{
    const auto& t = wb::theme::current();
    const auto& image = scope.cachedImage();
    if (! image.isValid())
        return -1;

    const auto fill = t.canvas.overlaidWith (t.accentFill.withMultipliedAlpha (alpha));
    const auto edge = t.removedEdge.getAlpha() > 0 ? t.canvas.overlaidWith (t.removedEdge.withMultipliedAlpha (alpha)) : fill;
    auto close = [] (juce::Colour a, juce::Colour b)
    {
        return std::abs (a.getRed() - b.getRed()) <= 3 && std::abs (a.getGreen() - b.getGreen()) <= 3 && std::abs (a.getBlue() - b.getBlue()) <= 3;
    };

    juce::Image::BitmapData bits (image, juce::Image::BitmapData::readOnly);
    auto n = 0;
    for (int y = 0; y < image.getHeight(); ++y)
        for (int x = 0; x < image.getWidth(); ++x)
            if (const auto c = bits.getPixelColour (x, y); close (c, fill) || close (c, edge))
                ++n;
    return n;
}

//==============================================================================
void checkContrast()
{
    // Every pairing the editor draws is one of the lane palette's.
    workbench::checkContrast ([] (const wb::Tokens&) { return std::vector<wb::theme::ContrastPair>(); });
}

void checkLayout (GalenaEditor& editor)
{
    std::printf ("Layout\n");
    struct Size { int w, h; };
    const Size sizes[] { { GalenaEditor::minWidth, GalenaEditor::minHeight }, { 800, 488 }, { 920, 560 }, { 1150, 700 }, { 1380, 840 },
                         { GalenaEditor::minWidth, 900 }, { 2400, 600 }, { 3840, 2400 } };

    juce::StringArray overlapping, outside, tight, toolbarBad, barBad;
    for (const auto& s : sizes)
    {
        editor.setSize (s.w, s.h);
        frames (editor, 1);
        const auto& l = editor.getLayout();
        const auto where = juce::String (s.w) + "x" + juce::String (s.h);
        const auto bounds = editor.getLocalBounds();

        if (! disjoint ({ l.header, l.toolbar, l.scope, l.meters, l.controlBar }))
            overlapping.add (where);
        for (const auto& r : { l.header, l.toolbar, l.scope, l.meters, l.controlBar })
            if (! bounds.contains (r) || r.isEmpty())
                outside.add (where);
        if (l.scope.getHeight() < 150 || l.scope.getWidth() < 400)
            tight.add (where + " scope " + juce::String (l.scope.getWidth()) + "x" + juce::String (l.scope.getHeight()));

        auto& tb = editor.getToolbar();
        std::vector<juce::Rectangle<int>> tbParts { tb.getWindow().getBounds(), tb.getLive().getBounds(), tb.getRender().getBounds(),
                                                    tb.getFilter().getBounds(), tb.latencyArea(), tb.scopeTitleArea() };
        if (! tb.oversamplingTitleArea().isEmpty())
            tbParts.push_back (tb.oversamplingTitleArea());
        auto tbInside = true;
        for (const auto& r : tbParts)
            tbInside = tbInside && tb.getLocalBounds().contains (r);
        if (! disjoint (tbParts) || ! tbInside)
            toolbarBad.add (where);

        auto& bar = editor.getControlBar();
        std::vector<juce::Rectangle<int>> barParts;
        for (auto* c : bar.controls())
            barParts.push_back (c->getBounds());
        barParts.push_back (bar.autoGainReadoutArea().getSmallestIntegerContainer());
        barParts.push_back (bar.modeCaptionArea().getSmallestIntegerContainer());
        barParts.push_back (bar.deltaCaptionArea().getSmallestIntegerContainer());
        auto barInside = true;
        for (const auto& r : barParts)
            barInside = barInside && bar.getLocalBounds().contains (r);
        if (! disjoint (barParts) || ! barInside)
            barBad.add (where);
    }

    check (overlapping.isEmpty(), str ("header, toolbar, scope, meters and control bar never overlap", overlapping.isEmpty() ? "8 sizes" : overlapping.joinIntoString (", ")));
    check (outside.isEmpty(), str ("every part lies inside the window", outside.isEmpty() ? "8 sizes" : outside.joinIntoString (", ")));
    editor.setSize (GalenaEditor::minWidth, GalenaEditor::minHeight);
    frames (editor, 1);
    const auto smallest = editor.getLayout().scope;
    check (tight.isEmpty(), str ("the scope keeps at least 400 x 150 px", tight.isEmpty() ? "at the minimum " + juce::String (smallest.getWidth()) + " x " + juce::String (smallest.getHeight())
                                                                                        : tight.joinIntoString (", ")));
    check (toolbarBad.isEmpty(), str ("the toolbar's fields, titles and latency fit without overlapping", toolbarBad.isEmpty() ? "8 sizes" : toolbarBad.joinIntoString (", ")));
    check (barBad.isEmpty(), str ("the control bar's controls, read-out and captions fit without overlapping", barBad.isEmpty() ? "8 sizes" : barBad.joinIntoString (", ")));

    check (editor.getLayout().compact && editor.getControlBar().preferredHeight() == 112, "a low window tightens the header and the bar");
    editor.setSize (GalenaEditor::defaultWidth, GalenaEditor::defaultHeight);
    frames (editor, 1);
    const auto& l = editor.getLayout();
    check (! l.compact && l.header.getHeight() == 44 && l.toolbar.getHeight() == 28 && l.meters.getWidth() == ui::MeterStrip::width
               && l.controlBar.getHeight() == 136,
           str ("the default size is the mock's: header 44, toolbar 28, meters 84, bar 136",
                "scope " + juce::String (l.scope.getWidth()) + " x " + juce::String (l.scope.getHeight())));

    // The Ceiling chip and the level labels stay inside the scope at any Ceiling.
    auto& scope = editor.getScope();
    juce::StringArray chipOut;
    for (const auto db : { 0.0f, -0.4f, -6.0f, -18.0f, -24.0f })
    {
        setParam (editor.getController().getProcessor(), params::ceiling, db);
        frames (editor, 1);
        juce::ignoreUnused (scope.createComponentSnapshot (scope.getLocalBounds(), true, 1.0f));
        if (! scope.getLocalBounds().toFloat().contains (scope.chipArea()))
            chipOut.add (juce::String (db, 1));
    }
    check (chipOut.isEmpty(), str ("the Ceiling's chip stays inside the scope", chipOut.isEmpty() ? juce::String::fromUTF8 ("0 … −24 dB") : chipOut.joinIntoString (", ")));
    setParam (editor.getController().getProcessor(), params::ceiling, 0.0f);
}

void checkFocusAndAccessibility (GalenaEditor& editor)
{
    std::printf ("Keyboard focus and accessibility\n");
    frames (editor, 1);
    auto traverser = editor.createKeyboardFocusTraverser();
    const auto order = traverser->getAllComponents (&editor);
    auto indexOf = [&] (juce::Component& c)
    {
        const auto it = std::find (order.begin(), order.end(), &c);
        return it == order.end() ? -1 : (int) std::distance (order.begin(), it);
    };

    auto& h = editor.getHeader();
    auto& tb = editor.getToolbar();
    auto& bar = editor.getControlBar();
    std::vector<juce::Component*> expected { &h.getPresetName(), &h.getNext(), &h.getBypass(), &h.getSettings(), &tb.getWindow(), &tb.getLive(),
                                             &tb.getRender(), &tb.getFilter(), &bar.getInput(), &bar.getLearn(), &bar.getCeiling(),
                                             &bar.getMode().segment (0), &bar.getAutoGain(), &bar.getOutput(), &bar.getDelta() };
    juce::StringArray missing;
    for (auto* c : expected)
        if (indexOf (*c) < 0)
            missing.add (c->getTitle());
    check (missing.isEmpty(), str ("every control is reachable with Tab", juce::String ((int) order.size()) + " in the order"
                                                                             + (missing.isEmpty() ? juce::String() : "; missing " + missing.joinIntoString (", "))));

    const auto preset = indexOf (h.getPresetName()), settings = indexOf (h.getSettings()), window = indexOf (tb.getWindow()),
               live = indexOf (tb.getLive()), filter = indexOf (tb.getFilter()), input = indexOf (bar.getInput()), learn = indexOf (bar.getLearn()),
               ceiling = indexOf (bar.getCeiling()), mode = indexOf (bar.getMode().segment (0)), autoGain = indexOf (bar.getAutoGain()),
               output = indexOf (bar.getOutput()), delta = indexOf (bar.getDelta());
    check (preset < settings && settings < window && window < live && live < filter && filter < input && input < learn && learn < ceiling
               && ceiling < mode && mode < autoGain && autoGain < output && output < delta,
           "Tab runs the header, the toolbar, then the bar as the signal runs: Input, Learn, Ceiling, Mode, Auto Gain, Output, Delta");
    check (indexOf (editor.getScope()) < 0, "the scope is no stop of its own: its lines are the Ceiling knob's");

    juce::StringArray untitled, unexplained;
    for (auto* c : order)
    {
        if (c->getTitle().isEmpty())
            untitled.add (c->getName());
        if (c->getDescription().isEmpty())
            unexplained.add (c->getTitle());
    }
    check (untitled.isEmpty(), str ("every focusable control has an accessible title", untitled.isEmpty() ? "all" : untitled.joinIntoString (", ")));
    check (unexplained.isEmpty(), str ("every focusable control carries its help as its description", unexplained.isEmpty() ? "all" : unexplained.joinIntoString (", ")));

    auto* scopeHandler = editor.getScope().getAccessibilityHandler();
    check (scopeHandler != nullptr && scopeHandler->getRole() == juce::AccessibilityRole::image, "assistive tech reads the scope as a picture");
    auto* deltaHandler = bar.getDelta().getAccessibilityHandler();
    auto* autoGainHandler = bar.getAutoGain().getAccessibilityHandler();
    auto* learnHandler = bar.getLearn().getAccessibilityHandler();
    check (deltaHandler != nullptr && autoGainHandler != nullptr && learnHandler != nullptr && deltaHandler->getCurrentState().isCheckable()
               && autoGainHandler->getCurrentState().isCheckable() && autoGainHandler->getCurrentState().isChecked()
               && learnHandler->getCurrentState().isCheckable() && ! learnHandler->getCurrentState().isChecked(),
           "Learn, Delta and Auto Gain are toggles to assistive tech");
    auto* inputHandler = bar.getInput().getAccessibilityHandler();
    check (inputHandler != nullptr && inputHandler->getTitle() == "Input" && inputHandler->getValueInterface() != nullptr
               && inputHandler->getValueInterface()->getCurrentValueAsString().contains ("0.0"),
           str ("Input is a slider to assistive tech, its value the read-out", inputHandler != nullptr && inputHandler->getValueInterface() != nullptr
                                                                                   ? inputHandler->getValueInterface()->getCurrentValueAsString() : juce::String ("none")));

    // The focus ring stops above the read-out: everything from the read-out down paints as it does unfocused.
    juce::StringArray crossed;
    for (const auto height : { GalenaEditor::defaultHeight, GalenaEditor::minHeight })
    {
        editor.setSize (GalenaEditor::defaultWidth, height);
        frames (editor, 1);
        for (auto* knob : { &bar.getInput(), &bar.getCeiling(), &bar.getOutput() })
            for (const auto scale : { 1.0f, 2.0f })
                if (focusRepaints (*knob, knob->getLocalBounds().withTop ((int) std::ceil (knob->readoutArea().getY())), scale))
                    crossed.add (knob->getTitle() + " at " + juce::String (height) + " px tall, " + juce::String (scale) + "x");
    }
    editor.setSize (GalenaEditor::defaultWidth, GalenaEditor::defaultHeight);
    frames (editor, 1);
    check (crossed.isEmpty(), str ("a knob's focus ring stays clear of its read-out and label",
                                   crossed.isEmpty() ? "Input, Ceiling, Output, both rails, 1x and 2x" : "crosses: " + crossed.joinIntoString (", ")));

    juce::StringArray notOneSentence;
    for (const auto& id : ui::helpIds())
    {
        const auto help = ui::helpFor (id);
        const auto body = help.text.trimEnd();
        if (help.title.isEmpty() || ! body.endsWithChar ('.') || body.dropLastCharacters (1).contains (". "))
            notOneSentence.add (id);
    }
    check (notOneSentence.isEmpty(), str ("every help text is a name and one sentence", juce::String (ui::helpIds().size()) + " texts"
                                                                                           + (notOneSentence.isEmpty() ? juce::String() : "; not: " + notOneSentence.joinIntoString (", "))));
    juce::StringArray headerHelp;
    for (const auto* id : { "preset", "presetPrev", "presetNext", "ab", "undo", "redo", "settings" })
        if (editor.getController().help (id).text.isEmpty())
            headerHelp.add (id);
    check (headerHelp.isEmpty(), "the header's parts have help (the kit's texts)");
}

void checkHelpCard (GalenaEditor& editor)
{
    std::printf ("Help card\n");
    auto& card = editor.getHelpCard();
    auto& knob = editor.getControlBar().getCeiling();
    auto& c = editor.getController();

    editor.showHelp (&knob, c.help (params::ceiling), false);
    frames (editor, 20);
    check (! card.isShowing(), "no card before the pointer has rested a moment (0.33 s)");
    frames (editor, 20);
    check (card.isShowing() && card.help().title == "Ceiling", "after 0.6 s the card shows the control's name and sentence");
    const auto cardArea = card.getBounds();
    const auto knobArea = inParent (knob, editor);
    check (! cardArea.intersects (knobArea) && cardArea.getBottom() <= knobArea.getY() && editor.getLocalBounds().contains (cardArea),
           "over a control in the bar, the card sits above it, inside the window");

    editor.hideHelp (&knob, false);
    check (! card.isShowing(), "leaving the control takes the card away at once");

    auto& live = editor.getToolbar().getLive();
    editor.showHelp (&live, c.help ("osLive"), false);
    frames (editor, 40);
    check (card.isShowing() && card.getY() >= inParent (live, editor).getBottom(), "elsewhere it sits below the control");
    editor.hideHelp (&live, false);

    // The keyboard: the card for the control in focus, after the same moment.
    editor.showHelp (&knob, c.help (params::ceiling), true);
    frames (editor, 40);
    check (card.isShowing() && card.source() == &knob, "the control in keyboard focus gets its card too");
    editor.hideHelp (&knob, true);
    check (! card.isShowing(), "and loses it with the focus");

    bool self = true, children = true;
    card.getInterceptsMouseClicks (self, children);
    check (! self && ! children && ! card.isAccessible(), "the card never takes the mouse, and assistive tech reads the controls' own descriptions");

    // F1 grows it (common/DESIGN.md, Workbench, The manual card): the small card says so, and stands aside meanwhile.
    editor.showHelp (&knob, c.help (params::ceiling), false);
    frames (editor, 40);
    const auto hinted = card.isShowing() && card.showsManualHint();
    const auto small = card.getHeight();
    editor.keyPressed (juce::KeyPress (juce::KeyPress::F1Key));
    frames (editor, 2);
    check (hinted && small > 0 && editor.getManualHelp().isOpen() && ! card.isShowing(),
           "a control with a section: the small card ends in Manual › F1, and F1 grows it in its place");
    editor.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey));
    editor.hideHelp (&knob, false);
    frames (editor, 2);

    // The scope, a display: its card keeps clear of its top edge from the keyboard and of the pointer's spot, and
    // keeps its section; at the minimum size it may cover the scope's body.
    {
        auto& scope = editor.getScope();
        auto& manual = editor.getManualHelp();
        const auto size = editor.getBounds();
        juce::StringArray wrong;
        for (const auto& s : { juce::Rectangle<int> (GalenaEditor::minWidth, GalenaEditor::minHeight), size.withZeroOrigin() })
        {
            editor.setWindowSize (s.getWidth(), s.getHeight());
            frames (editor, 2);
            const auto h = c.help ("scope");
            manual.open (&scope, { h.id, h.title, h.text }, true);
            const auto r = editor.getManualCard().getBounds();
            const auto area = inParent (scope, editor);
            const auto w = std::min (myzel::workbench::manualCardWidth, s.getWidth() - 32);
            if (! manual.isOpen() || r.intersects (area.withHeight (24)) || ! editor.getManualCard().showsSection()
                || r.getHeight() < editor.getManualCard().minimumHeight (w))
                wrong.add (juce::String (s.getWidth()) + " x " + juce::String (s.getHeight()));
            manual.close();
        }
        editor.setWindowSize (size.getWidth(), size.getHeight());
        frames (editor, 2);
        check (wrong.isEmpty(), str ("the scope's card keeps its section and the scope's top edge clear", wrong.joinIntoString (", ")));
    }

    juce::StringArray urls;
    editor.getManualCard().openUrl = [&urls] (const juce::String& u) { urls.add (u); };
    editor.performSettingsItem (myzel::workbench::EditorShell::helpItem);
    auto& link = editor.getDialog().getLink();
    const auto offered = editor.getDialog().isOpen() && link.isVisible();
    link.triggerClick();
    pump (30);
    check (offered && ! editor.getDialog().isOpen() && urls.size() == 1 && urls[0].endsWith ("MANUAL.md"),
           str ("⚙ › Help offers Manual ↗, the manual's top online", urls.joinIntoString (", ")));
    editor.getManualCard().openUrl = nullptr;
}

void checkToolbar (GalenaProcessor& p, GalenaEditor& editor)
{
    std::printf ("Toolbar: oversampling, latency, scope window\n");
    auto& tb = editor.getToolbar();
    auto& c = editor.getController();
    auto& os = p.getOversampling();
    auto& undo = c.getUndoManager();
    const auto times = juce::String (juce::CharPointer_UTF8 ("\xc3\x97"));

    frames (editor, 1);
    check (tb.getLive().getValue() == "4" + times && tb.getRender().getValue() == "16" + times && tb.getFilter().getValue() == "Linear",
           str ("the defaults read Live 4×, Render 16×, Filter Linear", tb.getLive().getValue() + ", " + tb.getRender().getValue() + ", " + tb.getFilter().getValue()));
    check (tb.latencyShown() == "2.0 ms", str ("the latency reads 2.0 ms at the defaults, 48 kHz", tb.latencyShown()));
    const auto expectedMs = 1000.0 * p.getLatencySamples() / 48000.0;
    check (std::abs (tb.latencyShown().getDoubleValue() - expectedMs) < 0.051, str ("the read-out is what the host is told", juce::String (p.getLatencySamples()) + " samples"));

    // A Live choice through the menu: one undo step, the field follows.
    undo.clearUndoHistory();
    const auto liveMenu = tb.factorMenu (false);
    check (menuItemTicked (liveMenu, 3) == 1, "the Live menu ticks the choice (4×)");
    tb.performFactorItem (false, 6);
    frames (editor, 1);
    check (os.current().live == 5 && tb.getLive().getValue() == "32" + times, "choosing 32× sets Live and the field shows it at 48 kHz");
    undo.undo();
    frames (editor, 1);
    check (os.current().live == 2 && tb.getLive().getValue() == "4" + times, "one undo step takes it back");

    tb.performFilterItem (2);
    frames (editor, 2);
    check (os.current().filter == OversamplingFilter::minimum && tb.getFilter().getValue() == "Minimum", "the Filter menu sets Minimum phase");
    const auto minimumMs = ui::GalenaController::latencyText (OversamplingFilter::minimum, 48000.0);
    check (tb.latencyShown() == minimumMs && minimumMs.getDoubleValue() < 0.2, str ("the latency follows the Filter", tb.latencyShown()));
    check (menuItemText (tb.filterMenu(), 1).contains ("2.0 ms"), "the Filter menu gives each filter's latency");
    tb.performFilterItem (1);
    frames (editor, 1);

    // The window: 1 … 10 s, UI state, no undo step.
    const auto steps = undo.getNumActionsInCurrentTransaction() + (undo.canUndo() ? 1 : 0);
    tb.performWindowItem (4);
    frames (editor, 1);
    check (juce::approximatelyEqual (c.getScopeWindow(), 5.0f) && juce::approximatelyEqual ((float) p.getUiState().getProperty (ui::uistate::scopeWindow), 5.0f)
               && tb.getWindow().getText() == "5 s",
           "the scope's window is UI state: 5 s chosen, stored, shown");
    check (undo.getNumActionsInCurrentTransaction() + (undo.canUndo() ? 1 : 0) == steps, "a window change is no undo step");
    p.getUiState().setProperty (ui::uistate::scopeWindow, "garbage", nullptr);
    check (juce::approximatelyEqual (c.getScopeWindow(), 3.0f), "a window that is not a number reads as 3 s");
    p.getUiState().setProperty (ui::uistate::scopeWindow, 40.0f, nullptr);
    check (juce::approximatelyEqual (c.getScopeWindow(), 10.0f), "one past the range reads as 10 s");
    tb.performWindowItem (3);
}

/** The cap: a factor the rate does not allow shows as the one in effect, in the field and the menu. */
void checkCap()
{
    std::printf ("The rate cap in the toolbar\n");
    for (const auto& [rate, expectLive, expectRender] : { std::tuple (96000.0, "16", "16"), std::tuple (192000.0, "8", "8"), std::tuple (44100.0, "32", "16") })
    {
        auto owned = std::make_unique<GalenaProcessor>();
        auto& p = *owned;
        p.getOversampling().setLive (5);
        Programme programme (rate);
        programme.prepare (p);
        programme.play (p, 0.2);

        auto editor = std::make_unique<GalenaEditor> (p);
        frames (*editor, 2);
        auto& tb = editor->getToolbar();
        const auto times = juce::String (juce::CharPointer_UTF8 ("\xc3\x97"));
        const auto khz = juce::String (rate / 1000.0, rate < 45000.0 ? 1 : 0);
        check (tb.getLive().getValue() == expectLive + times && tb.getRender().getValue() == expectRender + times,
               str ("Live 32× and Render 16× show what is in effect", khz + " kHz: " + tb.getLive().getValue() + ", " + tb.getRender().getValue()));
        const auto running = p.getChain().status().liveFactor.load();
        check (ui::GalenaController::factorText (running) == tb.getLive().getValue(), str ("the field shows the factor the chain runs", ui::GalenaController::factorText (running)));

        const auto text = menuItemText (tb.factorMenu (false), 6);
        const auto capped = rate > 50000.0;
        check (capped == text.contains (" at "), str ("the menu notes a choice above the cap", text));
        check (menuItemTicked (tb.factorMenu (false), 6) == 1, "and still ticks the choice the session keeps");
        editor.reset();
    }
}

void checkScopeDrag (GalenaProcessor& p, GalenaEditor& editor)
{
    std::printf ("The Ceiling's lines\n");
    auto& scope = editor.getScope();
    auto& undo = editor.getController().getUndoManager();
    setParam (p, params::ceiling, 0.0f);
    frames (editor, 2);
    juce::ignoreUnused (scope.createComponentSnapshot (scope.getLocalBounds(), true, 1.0f));

    const auto geo = scope.geometry();
    check (std::abs (scope.lineY (true) - geo.yOf (1.0f)) <= 1.0f && std::abs (scope.lineY (false) - geo.yOf (-1.0f)) <= 1.0f,
           "at 0 dB the lines lie on the 0 dBFS lines, mirrored");

    auto dragLine = [&] (bool upper, float toDb, juce::ModifierKeys mods = {})
    {
        juce::ignoreUnused (scope.createComponentSnapshot (scope.getLocalBounds(), true, 1.0f));
        const auto x = scope.getWidth() * 0.4f;
        const auto from = juce::Point<float> (x, scope.lineY (upper));
        const auto linear = std::pow (10.0f, toDb / 20.0f);
        const auto to = juce::Point<float> (x, upper ? geo.yOf (linear) : geo.yOf (-linear));
        dragFromTo (scope, from, to, mods);
    };

    undo.clearUndoHistory();
    {
        Gestures g (p, params::ceiling);
        dragLine (true, -6.0f);
        check (g.recorder.begins == 1 && g.recorder.ends == 1, "dragging the upper line is one gesture");
    }
    check (std::abs (valueOf (p, params::ceiling) + 6.0f) <= 0.15f, str ("the upper line dragged to −6 dB's height sets −6 dB", juce::String (valueOf (p, params::ceiling), 2)));
    undo.undo();
    check (std::abs (valueOf (p, params::ceiling)) <= 0.01f, "and is one undo step");

    dragLine (false, -12.0f);
    check (std::abs (valueOf (p, params::ceiling) + 12.0f) <= 0.2f, str ("the lower line drags the same parameter, mirrored", juce::String (valueOf (p, params::ceiling), 2)));

    // Shift: a fifth as far.
    const auto before = valueOf (p, params::ceiling);
    dragLine (true, -18.0f, juce::ModifierKeys::shiftModifier);
    const auto moved = before - valueOf (p, params::ceiling);
    check (moved > 0.0f && std::abs (moved - 0.2f * 6.0f) < 0.4f, str ("Shift drags a fifth as far", juce::String (moved, 2) + " dB for 6 dB of travel"));

    // Shift going down or up in mid-drag moves nothing, on either line, pressed off its centre; the drag goes on from there.
    for (const auto upper : { true, false })
    {
        const juce::String name (upper ? "the upper line: " : "the lower line: ");
        const juce::ModifierKeys shift (juce::ModifierKeys::shiftModifier);
        setParam (p, params::ceiling, -3.0f);
        frames (editor, 1);
        juce::ignoreUnused (scope.createComponentSnapshot (scope.getLocalBounds(), true, 1.0f));

        // `move` takes the pointer this many px from the press towards the centre line and gives the Ceiling.
        const juce::Point<float> from (scope.getWidth() * 0.4f, scope.lineY (upper) + 3.0f);
        const auto inwards = upper ? 1.0f : -1.0f;
        auto move = [&] (float px, juce::ModifierKeys mods)
        {
            scope.mouseDrag (dragEvent (scope, from, from.translated (0.0f, inwards * px), mods, true));
            return valueOf (p, params::ceiling);
        };
        auto pxOf = [&] (float db) { return (1.0f - std::pow (10.0f, db / 20.0f)) * geo.amplitude; };     // from 0 dBFS inwards
        // Whether the line went this many px from one value to the other, to the parameter's 0.1 dB.
        auto wentBy = [&] (float px, float a, float b)
        { return std::abs (b - 20.0f * std::log10 (1.0f - (pxOf (a) + px) / geo.amplitude)) < 0.06f; };
        auto figures = [] (std::initializer_list<float> values)
        {
            juce::StringArray texts;
            for (const auto v : values)
                texts.add (juce::String (v, 2));
            return texts.joinIntoString (", ") + " dB";
        };

        Gestures g (p, params::ceiling);
        scope.mouseDown (dragEvent (scope, from, from, {}, false));
        const auto coarse = move (20.0f, {}), pressed = move (20.0f, shift), fine = move (50.0f, shift), released = move (50.0f, {}), on = move (60.0f, {});
        check (std::abs (pressed - coarse) < 0.02f && fine < coarse - 0.1f && fine > coarse - 3.0f,
               str ((name + "Shift pressed in mid-drag moves nothing, then finely").toRawUTF8(), figures ({ coarse, pressed, fine })));
        check (std::abs (released - fine) < 0.02f, str ((name + "letting go of Shift moves nothing").toRawUTF8(), figures ({ fine, released })));
        check (wentBy (10.0f, fine, on), str ((name + "and it goes on with the pointer from there").toRawUTF8(), figures ({ released, on })));

        // Past the centre line a fine drag stays where its fifth of the way to the lowest Ceiling ends.
        const auto centre = 60.0f + geo.amplitude - pxOf (on);
        move (60.0f, shift);
        const auto atCentre = move (centre - 1.0f, shift), across = move (centre + 30.0f, shift);
        check (std::abs (across - atCentre) < 0.02f && across < on - 0.1f, str ((name + "a fine drag across the centre line does not turn back").toRawUTF8(), figures ({ atCentre, across })));

        move (centre + 30.0f, {});
        const auto lowest = move (centre + 200.0f, {}), held = move (centre + 200.0f, shift), stayed = move (centre + 200.0f, {}), raised = move (centre + 190.0f, {});
        check (std::abs (lowest - params::ceilingMinDb) < 0.01f && std::abs (held - lowest) < 0.02f && std::abs (stayed - lowest) < 0.02f
                   && wentBy (-10.0f, lowest, raised),
               str ((name + "the same at the lowest Ceiling, the pointer past it").toRawUTF8(), figures ({ lowest, held, stayed, raised })));

        const auto top = move (-150.0f, {}), topHeld = move (-150.0f, shift), topLet = move (-150.0f, {}), lowered = move (-140.0f, {});
        check (std::abs (top) < 0.01f && std::abs (topHeld) < 0.02f && std::abs (topLet) < 0.02f && wentBy (10.0f, top, lowered),
               str ((name + "and at 0 dB").toRawUTF8(), figures ({ top, topHeld, topLet, lowered })));
        scope.mouseUp (dragEvent (scope, from, from.translated (0.0f, inwards * -140.0f), {}, true));
        check (g.recorder.begins == 1 && g.recorder.ends == 1, str ((name + "one gesture").toRawUTF8(), juce::String (g.recorder.begins)));
    }

    // One pointer at a time: a second finger on either line, dragging or tapping twice, changes nothing.
    {
        const auto finger = secondPointer();
        check (finger != juce::Desktop::getInstance().getMainMouseSource(), "there is a second pointer to test with");
        setParam (p, params::ceiling, -6.0f);
        frames (editor, 1);
        juce::ignoreUnused (scope.createComponentSnapshot (scope.getLocalBounds(), true, 1.0f));

        Gestures g (p, params::ceiling);
        const juce::Point<float> from (scope.getWidth() * 0.4f, scope.lineY (true)), other (scope.getWidth() * 0.6f, scope.lineY (false));
        scope.mouseDown (dragEvent (scope, from, from, {}, false));
        scope.mouseDrag (dragEvent (scope, from, from.translated (0.0f, 10.0f), {}, true));
        const auto held = valueOf (p, params::ceiling);
        pointerDrag (finger, scope, other, other.translated (0.0f, -40.0f));
        check (std::abs (valueOf (p, params::ceiling) - held) < 0.001f && g.recorder.begins == 1 && g.recorder.ends == 0,
               str ("a second finger on a line changes nothing", juce::String (held, 2) + ", " + juce::String (valueOf (p, params::ceiling), 2) + " dB, " + juce::String (g.recorder.ends) + " gestures ended"));
        scope.mouseDoubleClick (pointerAt (finger, scope, other, other, false, 2));
        check (std::abs (valueOf (p, params::ceiling) - held) < 0.001f, str ("nor does its double tap", juce::String (valueOf (p, params::ceiling), 2) + " dB"));
        scope.mouseDrag (dragEvent (scope, from, from.translated (0.0f, 20.0f), {}, true));
        scope.mouseUp (dragEvent (scope, from, from.translated (0.0f, 20.0f), {}, true));
        check (valueOf (p, params::ceiling) < held - 0.1f && g.recorder.begins == 1 && g.recorder.ends == 1,
               str ("and the first goes on, one gesture", juce::String (valueOf (p, params::ceiling), 2) + " dB"));
    }

    setParam (p, params::ceiling, -6.0f);
    frames (editor, 1);
    juce::ignoreUnused (scope.createComponentSnapshot (scope.getLocalBounds(), true, 1.0f));
    checkOnePointer (scope, editor.getController().parameter (params::ceiling), { scope.getWidth() * 0.4f, scope.lineY (true) }, { 0.0f, 4.0f }, "Scope's line");

    // A double-click on a line resets it, and a press away from them is no edit.
    juce::ignoreUnused (scope.createComponentSnapshot (scope.getLocalBounds(), true, 1.0f));
    const auto onLine = juce::Point<float> (scope.getWidth() * 0.3f, scope.lineY (true));
    scope.mouseDoubleClick (dragEvent (scope, onLine, onLine, {}, false, 2));
    check (std::abs (valueOf (p, params::ceiling)) <= 0.01f, "a double-click on a line resets the Ceiling");

    setParam (p, params::ceiling, -6.0f);
    frames (editor, 1);
    juce::ignoreUnused (scope.createComponentSnapshot (scope.getLocalBounds(), true, 1.0f));
    {
        Gestures g (p, params::ceiling);
        const auto away = juce::Point<float> (scope.getWidth() * 0.5f, geo.mid);
        dragFromTo (scope, away, away.translated (0.0f, -40.0f));
        check (g.recorder.begins == 0 && std::abs (valueOf (p, params::ceiling) + 6.0f) < 0.01f, "a drag away from the lines changes nothing");
    }
    check (scope.grabs (scope.chipArea().getCentre()), "the chip grabs as its line does");

    // The knob and the lines are one parameter.
    setParam (p, params::ceiling, -9.0f);
    frames (editor, 1);
    juce::ignoreUnused (scope.createComponentSnapshot (scope.getLocalBounds(), true, 1.0f));
    const auto expected = geo.yOf (std::pow (10.0f, -9.0f / 20.0f));
    check (std::abs (scope.lineY (true) - expected) <= 1.0f && editor.getControlBar().getCeiling().getBinding().text().contains ("9.0"),
           "the knob, the lines and the chip show the one Ceiling");
    setParam (p, params::ceiling, 0.0f);
}

void checkScopeDrawing (GalenaEditor& editor, GalenaProcessor& p, Programme& programme)
{
    std::printf ("Scope drawing\n");
    auto& scope = editor.getScope();
    auto& controller = editor.getController();
    resetParams (p);
    controller.setScopeWindow (3.0f);
    playFrames (editor, programme, p, 120);
    juce::ignoreUnused (scope.createComponentSnapshot (scope.getLocalBounds(), true, 1.0f));

    // Scrolling draws only the new columns, and lands on what a full redraw draws.
    const auto rebuilds = scope.fullRedraws();
    for (int i = 0; i < 30; ++i)
    {
        playFrames (editor, programme, p, 1);
        juce::ignoreUnused (scope.createComponentSnapshot (scope.getLocalBounds(), true, 1.0f));
    }
    check (scope.fullRedraws() == rebuilds, str ("scrolling never redraws the whole image", juce::String (scope.fullRedraws() - rebuilds) + " full redraws in 30 frames"));

    auto scrolled = scope.cachedImage().createCopy();
    scope.invalidate();
    juce::ignoreUnused (scope.createComponentSnapshot (scope.getLocalBounds(), true, 1.0f));
    const auto& fresh = scope.cachedImage();
    auto differing = 0;
    {
        juce::Image::BitmapData a (scrolled, juce::Image::BitmapData::readOnly), b (fresh, juce::Image::BitmapData::readOnly);
        for (int y = 0; y < fresh.getHeight(); ++y)
            for (int x = 0; x < fresh.getWidth(); ++x)
                differing += a.getPixelColour (x, y) != b.getPixelColour (x, y) ? 1 : 0;
    }
    check (scrolled.getBounds() == fresh.getBounds() && differing == 0, str ("the scrolled image equals a full redraw, pixel for pixel", juce::String (differing) + " pixels differ"));

    // Removed content only where the clip takes something.
    const auto hot = removedPixels (scope, 0.9f);
    check (hot > 200, str ("a hot programme at the defaults shows what the clip removes", juce::String (hot) + " px"));

    programme.setLevel (0.18f);
    playFrames (editor, programme, p, 60 * 4);
    juce::ignoreUnused (scope.createComponentSnapshot (scope.getLocalBounds(), true, 1.0f));
    const auto quiet = removedPixels (scope, 0.9f);
    check (quiet == 0, str ("a programme under the Ceiling shows nothing removed", juce::String (quiet) + " px"));
    editor.getModel().resetClipHold();
    playFrames (editor, programme, p, 30);
    check (editor.getModel().clipHoldDb() < 0.05f, str ("and the Clip meter stays at 0", juce::String (editor.getModel().clipHoldDb(), 2) + " dB"));

    // Input scales what comes from now on; the history stays as it was read (the feed carries each record's gain).
    const auto inputRedraws = scope.fullRedraws();
    setParam (p, params::input, 12.0f);
    frames (editor, 2);
    juce::ignoreUnused (scope.createComponentSnapshot (scope.getLocalBounds(), true, 1.0f));
    check (scope.fullRedraws() == inputRedraws && removedPixels (scope, 0.9f) == 0, "turning Input up redraws nothing of the past");
    playFrames (editor, programme, p, 60 * 2);
    juce::ignoreUnused (scope.createComponentSnapshot (scope.getLocalBounds(), true, 1.0f));
    const auto pushed = removedPixels (scope, 0.9f);
    check (pushed > 200 && editor.getModel().clipHoldDb() > 3.0f,
           str ("Input +12 dB pushes the quiet programme into the Ceiling", juce::String (pushed) + " px removed, Clip " + juce::String (editor.getModel().clipHoldDb(), 1) + " dB"));
    setParam (p, params::input, 0.0f);

    programme.setLevel (1.0f);
    playFrames (editor, programme, p, 60 * 4);
    setParam (p, params::bypass, 1.0f);
    playFrames (editor, programme, p, 60);
    juce::ignoreUnused (scope.createComponentSnapshot (scope.getLocalBounds(), true, 1.0f));
    const auto liveBefore = removedPixels (scope, 0.9f), dimmedSince = removedPixels (scope, ui::theme::bypassedRemovedAlpha);
    check (liveBefore > 100 && dimmedSince > 50, str ("Bypass dims what comes after it, not what was clipped before", juce::String (liveBefore) + " px as clipped, "
                                                                                                                    + juce::String (dimmedSince) + " px dimmed"));
    playFrames (editor, programme, p, 60 * 3);
    juce::ignoreUnused (scope.createComponentSnapshot (scope.getLocalBounds(), true, 1.0f));
    const auto full = removedPixels (scope, 0.9f), dimmed = removedPixels (scope, ui::theme::bypassedRemovedAlpha);
    check (full == 0 && dimmed > 200, str ("in Bypass the removed part is drawn quieter, what Galena would take", juce::String (dimmed) + " px dimmed"));
    setParam (p, params::bypass, 0.0f);
    playFrames (editor, programme, p, 30);

    // The history keeps the knee it was clipped with: a Mode switch redraws nothing of the past.
    setParam (p, params::mode, 2.0f);
    playFrames (editor, programme, p, 60 * 4);
    juce::ignoreUnused (scope.createComponentSnapshot (scope.getLocalBounds(), true, 1.0f));
    const auto smoothCut = removedPixels (scope, 0.9f);
    const auto redraws = scope.fullRedraws();
    setParam (p, params::mode, 0.0f);
    frames (editor, 2);
    juce::ignoreUnused (scope.createComponentSnapshot (scope.getLocalBounds(), true, 1.0f));
    check (scope.fullRedraws() == redraws && removedPixels (scope, 0.9f) == smoothCut && smoothCut > 200,
           str ("Smooth to Hard leaves what Smooth cut on the scope", juce::String (smoothCut) + " px, " + juce::String (scope.fullRedraws() - redraws) + " full redraws"));
    setParam (p, params::mode, 1.0f);

    // A steady low sine draws a flat top at any window: the envelope spans a period of 25 Hz.
    juce::StringArray combs;
    programme.setTone (30.0);
    programme.setLevel (0.56f);       // −5 dBFS, clear of the −6 dB grid line
    setParam (p, params::mode, 0.0f);
    for (const auto seconds : { 1.0f, 3.0f })
    {
        controller.setScopeWindow (seconds);
        playFrames (editor, programme, p, juce::roundToInt (60.0f * (seconds + 1.0f)));
        juce::ignoreUnused (scope.createComponentSnapshot (scope.getLocalBounds(), true, 1.0f));
        const auto [highest, lowest] = signalTopRange (scope);
        if (lowest < 0 || lowest - highest > 1)
            combs.add (juce::String (seconds, 0) + " s: rows " + juce::String (highest) + " to " + juce::String (lowest));
    }
    check (combs.isEmpty(), str ("a steady 30 Hz sine draws its top edge flat, within 1 px", combs.isEmpty() ? "1 s and 3 s windows" : combs.joinIntoString (", ")));
    programme.setTone (0.0);
    programme.setLevel (1.0f);
    setParam (p, params::mode, 1.0f);
    controller.setScopeWindow (3.0f);
    playFrames (editor, programme, p, 60 * 4);

    // The window: a longer one shows more records per column.
    const auto before = ui::ColumnMap::make (3.0f, editor.getModel().recordsPerSecond(), 100);
    const auto after = ui::ColumnMap::make (10.0f, editor.getModel().recordsPerSecond(), 100);
    check (after.span > 3 * before.span, "a 10 s window holds over three times the records of 3 s");

    // A column covers at least 40 ms ending with its own records, so an attack is drawn where it happened.
    const auto map = ui::ColumnMap::make (1.0f, 1500.0, 2000);
    const auto [a, b] = map.recordsOf (1000);
    check (b - a >= 60 && b == map.firstRecordOf (1001), str ("a column shows the 40 ms of records up to its own end", juce::String (b - a) + " records at 1 s over 2000 px"));
}

void checkMeters (GalenaEditor& editor, GalenaProcessor& p, Programme& programme)
{
    std::printf ("Meters and the control bar's read-outs\n");
    auto& meters = editor.getMeters();
    auto& model = editor.getModel();
    resetParams (p);
    setParam (p, params::ceiling, -6.0f);
    programme.setLevel (1.0f);
    playFrames (editor, programme, p, 30);
    model.resetClipHold();
    model.resetOutHold();
    playFrames (editor, programme, p, 120);

    check (model.clipHoldDb() > 3.0f, str ("Clip reads the cut of a hot programme 6 dB under its peaks", juce::String (model.clipHoldDb(), 1) + " dB"));
    check (meters.clipText().startsWith (juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x92"))), str ("its read-out is negative, with the minus sign", meters.clipText()));
    check (model.outHoldMaxDb() > -1.0f && model.outHoldMaxDb() < 1.0f, str ("Out holds the output's peak: Auto Gain puts it back near 0 dBFS", juce::String (model.outHoldMaxDb(), 2) + " dBFS"));
    check (model.outRmsDb (0) < model.outPeakDb (0) && model.outRmsDb (0) > -40.0f, "Out's RMS sits under its peak");

    meters.mouseDown (makeEvent (meters, { 5.0f, 40.0f }, {}));
    check (model.clipHoldDb() < 0.05f && model.outHoldMaxDb() > -1.0f, "a click on Clip resets its hold, not Out's");
    meters.mouseDown (makeEvent (meters, { (float) meters.getWidth() - 5.0f, 40.0f }, {}));
    check (model.outHoldMaxDb() <= ui::ScopeModel::floorDb, "a click on Out resets Out's");

    auto& bar = editor.getControlBar();
    frames (editor, 1);
    check (bar.autoGainShown() == "+6.0 dB", str ("Auto Gain reads what it adds at a −6 dB Ceiling", bar.autoGainShown()));
    setParam (p, params::autoGain, 0.0f);
    frames (editor, 1);
    check (! bar.getAutoGain().isLit() && bar.autoGainShown() == "+6.0 dB", "off, the lamp goes dark and the read-out stays, quieter");
    setParam (p, params::autoGain, 1.0f);

    // −Ceiling − Input dB: the user's −10 dBFS bus brought up 10 dB into a −6 dB Ceiling comes back down 4 dB.
    const auto minus = juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x92"));
    setParam (p, params::input, 10.0f);
    frames (editor, 1);
    check (bar.autoGainShown() == minus + "4.0 dB", str ("at Input +10 dB and Ceiling −6 dB Auto Gain reads −4.0 dB", bar.autoGainShown()));
    setParam (p, params::ceiling, 0.0f);
    setParam (p, params::input, -3.0f);
    frames (editor, 1);
    check (bar.autoGainShown() == "+3.0 dB", str ("at Input −3 dB and Ceiling 0 dB, +3.0 dB", bar.autoGainShown()));
    setParam (p, params::input, 6.0f);
    setParam (p, params::ceiling, -6.0f);
    frames (editor, 1);
    check (bar.autoGainShown() == "0.0 dB", str ("Input +6 dB into a −6 dB Ceiling: 0.0 dB, no sign", bar.autoGainShown()));
    juce::StringArray misread;
    for (auto ceilingDb = 0.0f; ceilingDb >= -24.0f; ceilingDb -= 1.7f)
        for (auto inputDb = -24.0f; inputDb <= 24.0f; inputDb += 2.3f)
        {
            const auto text = ui::GalenaController::autoGainText (ceilingDb, inputDb);
            const auto shown = text.replace (minus, "-").upToFirstOccurrenceOf (" ", false, false).getFloatValue();
            if (std::abs (shown - params::autoGainDb (ceilingDb, inputDb)) > 0.051f || ! text.endsWith (" dB"))
                misread.add (juce::String (ceilingDb, 1) + "/" + juce::String (inputDb, 1) + ": " + text);
        }
    check (misread.isEmpty(), str ("the read-out is −Ceiling − Input dB to 0.1 dB over both ranges", misread.isEmpty() ? "15 x 21 pairs" : misread.joinIntoString (", ")));
    setParam (p, params::input, 0.0f);

    check (juce::approximatelyEqual (bar.getOutput().getArcOrigin(), 0.5f) && juce::approximatelyEqual (bar.getCeiling().getArcOrigin(), 0.0f),
           "Output's arc grows from 0 dB at the top, Ceiling's from the start");

    // Mono: one Out bar.
    {
        auto owned = std::make_unique<GalenaProcessor>();
        auto& mp = *owned;
        Programme mono;
        mono.prepare (mp, 512, 1);
        mono.play (mp, 0.5);
        auto e = std::make_unique<GalenaEditor> (mp);
        frames (*e, 3);
        auto& m = e->getMeters();
        check (e->getModel().channels() == 1 && m.track (1).getWidth() > 8.0f, "a mono bus has one Out bar");
        e.reset();
    }
    resetParams (p);
}

void checkControls (GalenaProcessor& p, GalenaEditor& editor)
{
    std::printf ("Controls\n");
    auto& bar = editor.getControlBar();
    auto& undo = editor.getController().getUndoManager();
    resetParams (p);
    frames (editor, 1);
    undo.clearUndoHistory();

    bar.getMode().setIndex (0);
    frames (editor, 1);
    check ((int) valueOf (p, params::mode) == 0 && undo.canUndo(), "a Mode segment sets the mode, one undo step");
    undo.undo();
    check ((int) valueOf (p, params::mode) == 1, "Soft is the default and undo brings it back");

    {
        Gestures g (p, params::delta);
        bar.getDelta().triggerClick();
        pump (20);
        frames (editor, 1);
        check (valueOf (p, params::delta) > 0.5f && bar.getDelta().isOn() && bar.getDelta().getToggleState() && g.recorder.begins == 1,
               "Delta latches on as one host gesture");
    }
    const auto undoable = undo.canUndo();
    bar.getDelta().triggerClick();
    pump (20);
    check (valueOf (p, params::delta) < 0.5f && ! undoable, "and off again; Delta is no undo step");

    bar.getAutoGain().triggerClick();
    pump (20);
    frames (editor, 1);
    check (valueOf (p, params::autoGain) < 0.5f && ! bar.getAutoGain().isLit() && undo.canUndo(), "Auto Gain switches off, an undo step");
    undo.undo();
    frames (editor, 1);
    check (bar.getAutoGain().isLit(), "and undo lights it again");

    // The buttons' keyboard (common/DESIGN.md, Workbench, Controls): Space and Return click once per press, a held
    // key's repeats change nothing.
    auto& delta = bar.getDelta();
    for (const auto code : { juce::KeyPress::spaceKey, juce::KeyPress::returnKey })
    {
        const auto taken = delta.keyPressed (juce::KeyPress (code));
        delta.keyPressed (juce::KeyPress (code));
        pump (20);
        const auto latched = valueOf (p, params::delta) > 0.5f;
        delta.keyStateChanged (false);
        delta.keyPressed (juce::KeyPress (code));
        pump (20);
        delta.keyStateChanged (false);
        check (taken && latched && valueOf (p, params::delta) < 0.5f,
               code == juce::KeyPress::spaceKey ? "Space latches Delta once while held, and releases it"
                                                : "Return latches Delta once while held, and releases it");
    }
    delta.keyPressed (juce::KeyPress (juce::KeyPress::spaceKey));
    pump (150);
    delta.keyPressed (juce::KeyPress (juce::KeyPress::spaceKey));
    pump (20);
    delta.keyStateChanged (false);
    check (valueOf (p, params::delta) < 0.5f, "a release the button never saw (a menu took it) still ends the press");
    auto& autoGainButton = bar.getAutoGain();
    const auto spaceTaken = autoGainButton.keyPressed (juce::KeyPress (juce::KeyPress::spaceKey));
    autoGainButton.keyPressed (juce::KeyPress (juce::KeyPress::spaceKey));
    pump (20);
    autoGainButton.keyStateChanged (false);
    frames (editor, 1);
    check (spaceTaken && valueOf (p, params::autoGain) < 0.5f && ! autoGainButton.isLit(), "a held Space switches Auto Gain off once");
    undo.undo();
    frames (editor, 1);
    check (autoGainButton.isLit(), "and one undo lights it again");

    // The knob's keyboard: an arrow is half a dB, Shift a fifth.
    auto& knob = bar.getCeiling();
    knob.keyPressed (juce::KeyPress (juce::KeyPress::downKey));
    check (std::abs (valueOf (p, params::ceiling) + 0.5f) < 0.01f, str ("Down takes the Ceiling down 0.5 dB", juce::String (valueOf (p, params::ceiling), 2)));
    knob.keyPressed (juce::KeyPress (juce::KeyPress::downKey, juce::ModifierKeys::shiftModifier, 0));
    check (std::abs (valueOf (p, params::ceiling) + 0.6f) < 0.01f, "Shift-Down 0.1 dB");

    // Ctrl/Cmd+Z in the editor: the two keys were one burst, one undo step.
    knob.endBurst();
    editor.keyPressed (juce::KeyPress ('z', juce::ModifierKeys::commandModifier, 0));
    check (std::abs (valueOf (p, params::ceiling)) < 0.01f, str ("Ctrl/Cmd+Z undoes the last edit, the burst of arrow keys", juce::String (valueOf (p, params::ceiling), 2)));
    resetParams (p);
}

void checkInputAndLearn (GalenaProcessor& p, GalenaEditor& editor, Programme& programme)
{
    std::printf ("Input and Learn\n");
    auto& bar = editor.getControlBar();
    auto& c = editor.getController();
    auto& undo = c.getUndoManager();
    auto& knob = bar.getInput();
    auto& learn = bar.getLearn();
    resetParams (p);
    frames (editor, 1);

    check (juce::approximatelyEqual (knob.getArcOrigin(), 0.5f) && knob.getBinding().text().contains ("0.0"), "Input's arc grows from 0 dB at the top; it reads 0.0 dB");

    // The keyboard: half a dB an arrow, Shift a fifth, the burst one gesture and one undo step.
    undo.clearUndoHistory();
    {
        Gestures g (p, params::input);
        knob.keyPressed (juce::KeyPress (juce::KeyPress::upKey));
        knob.keyPressed (juce::KeyPress (juce::KeyPress::upKey, juce::ModifierKeys::shiftModifier, 0));
        knob.endBurst();
        check (std::abs (valueOf (p, params::input) - 0.6f) < 0.01f && g.recorder.begins == 1 && g.recorder.ends == 1,
               str ("Up raises Input 0.5 dB, Shift-Up 0.1 dB, one gesture", juce::String (valueOf (p, params::input), 2) + " dB"));
    }
    frames (editor, 1);
    check (knob.getBinding().text().contains ("+0.6"), str ("the read-out shows the sign", knob.getBinding().text()));
    undo.undo();
    check (std::abs (valueOf (p, params::input)) < 0.01f && ! undo.canUndo(), "and one undo step takes it back");

    // A drag is one gesture and one undo step.
    {
        Gestures g (p, params::input);
        const auto centre = knob.ringArea().getCentre();
        dragFromTo (knob, centre, centre.translated (0.0f, -24.0f));
        check (valueOf (p, params::input) > 1.0f && g.recorder.begins == 1 && g.recorder.ends == 1, "dragging Input up is one gesture");
    }
    undo.undo();
    check (std::abs (valueOf (p, params::input)) < 0.01f, "and one undo step");

    // Learn: a sine peaking at exactly −10 dBFS sets Input to +10.0 dB.
    programme.setTone (1000.0);
    programme.setLevel (juce::Decibels::decibelsToGain (-10.0f));
    playFrames (editor, programme, p, 20);
    undo.clearUndoHistory();
    {
        Gestures g (p, params::input);
        learn.triggerClick();
        pump (20);
        frames (editor, 1);
        check (c.isLearning() && learn.isOn() && learn.getToggleState() && g.recorder.begins == 1,
               "Learn latches on and opens one gesture on Input");
        playFrames (editor, programme, p, 30);
        check (std::abs (valueOf (p, params::input) - 10.0f) < 0.051f,
               str ("a programme peaking at −10 dBFS: Learn sets Input to +10.0 dB", juce::String (valueOf (p, params::input), 2) + " dB"));
        playFrames (editor, programme, p, 60);
        check (c.isLearning() && std::abs (valueOf (p, params::input) - 10.0f) < 0.051f, "it listens on, Input steady, until pressed again");
        learn.triggerClick();
        pump (20);
        frames (editor, 1);
        check (! c.isLearning() && ! learn.isOn() && ! learn.getToggleState() && g.recorder.begins == 1 && g.recorder.ends == 1,
               "pressed again it stops, closing its one gesture");
    }
    playFrames (editor, programme, p, 30);
    check (std::abs (valueOf (p, params::input) - 10.0f) < 0.051f, "nothing moves Input afterwards");
    undo.undo();
    check (std::abs (valueOf (p, params::input)) < 0.01f && ! undo.canUndo(), "the Learn is one undo step");

    // The groove: Input follows the louder hits as they come, still one undo step for the whole Learn.
    programme.setTone (0.0);
    programme.setLevel (0.18f);
    playFrames (editor, programme, p, 20);
    undo.clearUndoHistory();
    {
        ValueRecorder values (p, params::input);
        learn.triggerClick();
        pump (20);
        for (int i = 0; i < 8; ++i)
        {
            playFrames (editor, programme, p, 30);
            pump (5);
        }
        learn.triggerClick();
        pump (20);
        const auto learned = valueOf (p, params::input);
        check (values.distinct() >= 2 && learned > 6.0f && learned < 14.0f,
               str ("a quiet groove: Input follows its louder hits", juce::String (values.distinct()) + " values, ending at " + juce::String (learned, 1) + " dB"));
    }
    undo.undo();
    check (std::abs (valueOf (p, params::input)) < 0.01f && ! undo.canUndo(), "and the whole Learn is still one undo step");

    // Bypass on: Learn still listens to the input.
    programme.setTone (1000.0);
    programme.setLevel (juce::Decibels::decibelsToGain (-16.0f));
    setParam (p, params::bypass, 1.0f);
    playFrames (editor, programme, p, 20);
    c.startLearn();
    playFrames (editor, programme, p, 30);
    c.stopLearn();
    check (std::abs (valueOf (p, params::input) - 16.0f) < 0.051f, str ("in Bypass Learn still reads the input: −16 dBFS sets +16.0 dB", juce::String (valueOf (p, params::input), 2) + " dB"));
    setParam (p, params::bypass, 0.0f);

    // Silence sets nothing.
    setParam (p, params::input, 2.0f);
    programme.setLevel (0.0f);
    playFrames (editor, programme, p, 20);
    undo.clearUndoHistory();
    c.startLearn();
    playFrames (editor, programme, p, 60);
    c.stopLearn();
    check (std::abs (valueOf (p, params::input) - 2.0f) < 0.01f && ! undo.canUndo(), "silence changes nothing and leaves no undo step");

    // The knob, an undo, or anything else moving Input takes it back from Learn.
    programme.setLevel (juce::Decibels::decibelsToGain (-10.0f));
    setParam (p, params::input, 0.0f);
    {
        Gestures g (p, params::input);
        c.startLearn();
        playFrames (editor, programme, p, 20);
        knob.keyPressed (juce::KeyPress (juce::KeyPress::downKey));
        knob.endBurst();
        frames (editor, 1);
        check (! c.isLearning() && g.recorder.begins == 2 && g.recorder.ends == 2 && std::abs (valueOf (p, params::input) - 9.5f) < 0.051f,
               "a hand on the Input knob ends Learn first: two gestures, one after the other");
    }
    c.startLearn();
    playFrames (editor, programme, p, 10);
    setParam (p, params::input, -4.0f);
    frames (editor, 1);
    check (! c.isLearning() && std::abs (valueOf (p, params::input) + 4.0f) < 0.01f, "Input set from elsewhere (the host, a preset) ends Learn");

    // Another control edited while Learn listens: Learn goes on, and stops as a step of its own, after the edit.
    setParam (p, params::input, 0.0f);
    setParam (p, params::mode, 1.0f);
    frames (editor, 1);
    undo.clearUndoHistory();
    c.startLearn();
    playFrames (editor, programme, p, 10);
    bar.getMode().setIndex (0);
    playFrames (editor, programme, p, 10);
    check (c.isLearning() && (int) valueOf (p, params::mode) == 0, "a Mode change while Learn listens leaves it listening");
    c.stopLearn();
    undo.undo();
    const auto inputBack = std::abs (valueOf (p, params::input)) < 0.01f, modeKept = (int) valueOf (p, params::mode) == 0;
    undo.undo();
    check (inputBack && modeKept && (int) valueOf (p, params::mode) == 1 && ! undo.canUndo(),
           "Learn with a Mode change inside it is two undo steps: Learn's Input first, then Mode");

    // An arrow-key burst on Input, then Learn at once: the knob's gesture closes before Learn's opens.
    setParam (p, params::input, 0.0f);
    frames (editor, 1);
    undo.clearUndoHistory();
    {
        GestureOrder order (p, params::input);
        knob.keyPressed (juce::KeyPress (juce::KeyPress::upKey));
        learn.triggerClick();
        pump (20);
        playFrames (editor, programme, p, 20);
        learn.triggerClick();
        pump (20);
        check (order.sequence == "BEBE", "a key burst on Input and then Learn are two gestures, never nested: " + order.sequence);
    }
    undo.undo();
    const auto afterLearnUndo = valueOf (p, params::input);
    undo.undo();
    check (std::abs (afterLearnUndo - 0.5f) < 0.01f && std::abs (valueOf (p, params::input)) < 0.01f && ! undo.canUndo(),
           str ("and two undo steps: Learn's, then the key's", juce::String (afterLearnUndo, 2) + " dB between"));

    // Ctrl/Cmd+Z while Learn listens ends it and takes back what it set; redo brings it again.
    setParam (p, params::ceiling, 0.0f);
    setParam (p, params::input, 0.0f);
    frames (editor, 1);
    undo.clearUndoHistory();
    c.setPlain (params::ceiling, -6.0f);
    c.startLearn();
    playFrames (editor, programme, p, 20);
    editor.keyPressed (juce::KeyPress ('z', juce::ModifierKeys::commandModifier, 0));
    frames (editor, 1);
    check (! c.isLearning() && std::abs (valueOf (p, params::input)) < 0.01f && std::abs (valueOf (p, params::ceiling) + 6.0f) < 0.01f,
           str ("Ctrl/Cmd+Z while Learn listens ends it and undoes its Input, not the Ceiling before it",
                juce::String (valueOf (p, params::input), 2) + " dB, Ceiling " + juce::String (valueOf (p, params::ceiling), 2)));
    editor.keyPressed (juce::KeyPress ('z', juce::ModifierKeys::commandModifier | juce::ModifierKeys::shiftModifier, 0));
    check (std::abs (valueOf (p, params::input) - 10.0f) < 0.051f, "and redo sets it again");
    undo.undo();
    undo.undo();
    check (std::abs (valueOf (p, params::ceiling)) < 0.01f && ! undo.canUndo(), "the Ceiling's step is still there below it");

    // The header's Undo does the same, and is offered while the first Learn of an empty history listens, though
    // Learn's step reaches the history only when it ends; Redo, which would find nothing after it, is not.
    auto& headerUndo = editor.getHeader().getUndo();
    auto& headerRedo = editor.getHeader().getRedo();
    undo.clearUndoHistory();
    c.setPlain (params::ceiling, -3.0f);
    undo.undo();
    c.startLearn();
    frames (editor, 1);
    check (c.isLearning() && ! headerUndo.isEnabled() && headerRedo.isEnabled(),
           "Learn listening with nothing set yet and nothing to undo: Undo greyed, Redo offered");
    playFrames (editor, programme, p, 20);
    frames (editor, 1);
    check (c.isLearning() && std::abs (valueOf (p, params::input) - 10.0f) < 0.051f && headerUndo.isEnabled() && ! headerRedo.isEnabled(),
           "once it sets Input, Undo is offered and Redo greyed");
    headerUndo.triggerClick();
    pump (20);
    frames (editor, 1);
    check (! c.isLearning() && std::abs (valueOf (p, params::input)) < 0.01f && std::abs (valueOf (p, params::ceiling)) < 0.01f,
           "the header's Undo ends Learn and undoes it, as Ctrl/Cmd+Z does");
    check (! headerUndo.isEnabled() && headerRedo.isEnabled() && ! undo.canUndo(), "then Undo is greyed again and Redo offered");
    headerRedo.triggerClick();
    pump (20);
    frames (editor, 1);
    check (std::abs (valueOf (p, params::input) - 10.0f) < 0.051f && headerUndo.isEnabled(), "and the header's Redo brings Learn's Input back");

    // A Learn back at the Input it started from holds no step (the recorder keeps only a gesture that moved its
    // parameter): nothing for Undo, and Redo stays. Input is put back under the listening Learn and the header read
    // before the frame clock's Learn would notice and stop.
    undo.clearUndoHistory();
    setParam (p, params::input, 0.0f);
    c.setPlain (params::ceiling, -3.0f);
    undo.undo();
    c.startLearn();
    playFrames (editor, programme, p, 20);
    const auto learnMoved = std::abs (valueOf (p, params::input) - 10.0f) < 0.051f;
    setParam (p, params::input, 0.0f);
    editor.getHeader().update();
    check (learnMoved && c.isLearning() && ! headerUndo.isEnabled() && headerRedo.isEnabled(),
           "a listening Learn back where it started: Undo greyed, Redo offered");
    c.stopLearn();
    check (! undo.canUndo() && undo.canRedo(), "and it ends leaving no step, the redo still there");
    undo.redo();
    frames (editor, 1);
    check (std::abs (valueOf (p, params::ceiling) + 3.0f) < 0.01f, "which redoes the Ceiling");
    setParam (p, params::ceiling, 0.0f);

    // The editor closing ends Learn and its gesture.
    {
        Gestures g (p, params::input);
        auto other = std::make_unique<GalenaEditor> (p);
        other->getController().startLearn();
        playFrames (*other, programme, p, 10);
        other.reset();
        check (g.recorder.begins == 1 && g.recorder.ends == 1, "closing the editor ends Learn's gesture");
    }

    check (params::inputForPeak (juce::Decibels::decibelsToGain (-70.0f)) == std::nullopt
               && params::inputForPeak (juce::Decibels::decibelsToGain (-30.0f)) == std::optional<float> (24.0f)
               && params::inputForPeak (juce::Decibels::decibelsToGain (6.04f)) == std::optional<float> (-6.1f),
           "Learn's Input: nothing under −60 dBFS, clamped to +24 dB, rounded down to 0.1 dB");

    programme.setTone (0.0);
    programme.setLevel (1.0f);
    resetParams (p);
    undo.clearUndoHistory();
    frames (editor, 1);
}

void checkSessionAndTheme (GalenaProcessor& p, GalenaEditor& editor)
{
    std::printf ("Session, presets and theme\n");
    auto& c = editor.getController();

    // A restored session brings its window; the editor follows.
    c.setScopeWindow (10.0f);
    juce::MemoryBlock saved;
    p.getStateInformation (saved);
    c.setScopeWindow (2.0f);
    p.setStateInformation (saved.getData(), (int) saved.getSize());
    pump (50);
    frames (editor, 1);
    check (juce::approximatelyEqual (c.getScopeWindow(), 10.0f) && editor.getToolbar().getWindow().getText() == "10 s", "a restored session brings the scope's window");
    c.setScopeWindow (3.0f);

    // The preset menu: Default, then Save as…
    const auto menu = editor.getPresetMenus().presetMenu();
    check (menuItemText (menu, 1) == "Default" && menuItemTicked (menu, 1) >= 0, "the preset menu lists Default");

    // Theme: every editor follows; the scope redraws in the new colours.
    auto& scope = editor.getScope();
    juce::ignoreUnused (scope.createComponentSnapshot (scope.getLocalBounds(), true, 1.0f));
    const auto before = scope.fullRedraws();
    editor.setThemeChoice (wb::ThemeChoice::light);
    frames (editor, 1);
    juce::ignoreUnused (scope.createComponentSnapshot (scope.getLocalBounds(), true, 1.0f));
    check (wb::theme::currentName() == wb::ThemeName::light && scope.fullRedraws() == before + 1, "Light: the scope redraws once, in Light's colours");
    editor.setThemeChoice (wb::ThemeChoice::dark);
    frames (editor, 1);
}

void checkIdle (GalenaProcessor& p)
{
    std::printf ("Idle\n");
    auto editor = std::make_unique<GalenaEditor> (p);
    editor->setVisible (true);
    frames (*editor, 60 * 8);        // the meters fall to rest

    auto& scope = editor->getScope();
    auto& meters = editor->getMeters();
    const auto s0 = scope.frameRepaints(), m0 = meters.frameRepaints();
    frames (*editor, 120);
    check (scope.frameRepaints() == s0 && meters.frameRepaints() == m0,
           str ("with no audio, two seconds of frames repaint nothing", juce::String (scope.frameRepaints() - s0) + " scope, "
                                                                           + juce::String (meters.frameRepaints() - m0) + " meter repaints"));

    // A host feeding silence (a stopped transport): once the window has scrolled clear, nothing repaints either.
    Programme silence;
    silence.setLevel (0.0f);
    silence.prepare (p);
    playFrames (*editor, silence, p, 60 * 6);
    const auto s1 = scope.frameRepaints(), m1 = meters.frameRepaints();
    playFrames (*editor, silence, p, 120);
    check (scope.frameRepaints() == s1 && meters.frameRepaints() == m1,
           str ("with silence playing, two seconds of frames repaint nothing", juce::String (scope.frameRepaints() - s1) + " scope, "
                                                                                 + juce::String (meters.frameRepaints() - m1) + " meter repaints"));
    Programme music;
    music.prepare (p);
    playFrames (*editor, music, p, 30);
    check (scope.frameRepaints() > s1, "and the scope moves again when audio returns");
    editor.reset();
}

void checkLifetime (GalenaProcessor& p)
{
    std::printf ("Editor lifetime\n");
    Programme programme;
    programme.prepare (p);
    auto following = true;
    for (int i = 0; i < 6; ++i)
    {
        auto editor = std::make_unique<GalenaEditor> (p);
        editor->setVisible (true);
        const auto first = editor->getModel().newest();
        playFrames (*editor, programme, p, 5);
        following = following && editor->getModel().newest() > first;
        if (i == 3)
            programme.prepare (p, 256);          // a new block size: the feed keeps counting
        editor.reset();
        programme.play (p, 0.05);
    }
    check (following, "the editor opens and closes between blocks, again and again, reading on each time");

    {
        // A host closes a showing editor with a knob in focus (JUCE's VST3 removed()).
        auto closing = std::make_unique<GalenaEditor> (p);
        closing->addToDesktop (0);
        closing->setVisible (true);
        auto& knob = closing->getControlBar().getCeiling();
        knob.grabKeyboardFocus();
        const auto focused = knob.hasKeyboardFocus (false);
        closing.reset();
        check (focused && juce::Component::getCurrentlyFocusedComponent() == nullptr,
               "an editor on the desktop closes with a knob in keyboard focus, and the focus goes with it");
    }

    // A new rate with the editor open restarts the feed, and the history with it.
    auto editor = std::make_unique<GalenaEditor> (p);
    editor->setVisible (true);
    playFrames (*editor, programme, p, 5);
    const auto generation = editor->getModel().generation();
    Programme slower (44100.0);
    slower.prepare (p);
    playFrames (*editor, slower, p, 30);
    juce::ignoreUnused (editor->getScope().createComponentSnapshot (editor->getScope().getLocalBounds(), true, 1.0f));
    const auto& model = editor->getModel();
    check (model.generation() != generation && std::abs (model.recordsPerSecond() - 44100.0 / 32.0) < 0.01 && model.newest() > 0,
           str ("44.1 kHz with the editor open: the history restarts at the new rate", juce::String (model.recordsPerSecond(), 1) + " records a second"));
    editor.reset();
}

} // namespace

int runUiSelfTest (const ScratchSession&)
{
    failures = 0;
    wb::userSettings::setTheme (wb::ThemeChoice::dark);

    auto processor = std::make_unique<GalenaProcessor>();
    auto& p = *processor;
    Programme programme;
    programme.prepare (p);
    programme.play (p, 2.0);

    workbench::checkShell<GalenaEditor> (p, { "Window, theme and keys (the kit's shell)", {}, GalenaEditor::defaultWidth, GalenaEditor::defaultHeight,
                                              GalenaEditor::minWidth, GalenaEditor::minHeight, true, params::output });
    workbench::checkManualCard<GalenaEditor> (p, { "The grown help card (F1)", {}, params::autoGain, params::ceiling, params::output, params::delta,
                                                   { "scope", "meterClip", "meterOut", "oversampling", "latency" },
                                                   { { GalenaEditor::minWidth, GalenaEditor::minHeight }, { GalenaEditor::defaultWidth, GalenaEditor::defaultHeight } } });

    // On the desktop: assistive tech's handlers exist only for a component in a window.
    auto editor = std::make_unique<GalenaEditor> (p);
    editor->stopVBlankClock();
    parkPointer (*editor);
    editor->addToDesktop (0);
    editor->setVisible (true);
    frames (*editor, 2);

    checkContrast();
    checkLayout (*editor);
    checkFocusAndAccessibility (*editor);
    checkHelpCard (*editor);
    checkToolbar (p, *editor);
    checkScopeDrag (p, *editor);
    checkScopeDrawing (*editor, p, programme);
    checkMeters (*editor, p, programme);
    checkControls (p, *editor);
    checkInputAndLearn (p, *editor, programme);
    checkSessionAndTheme (p, *editor);
    editor->removeFromDesktop();
    editor.reset();

    checkCap();
    checkIdle (p);
    checkLifetime (p);

    std::printf ("%s: %d failure%s\n", failures == 0 ? "PASS" : "FAIL", failures, failures == 1 ? "" : "s");
    return failures;
}
