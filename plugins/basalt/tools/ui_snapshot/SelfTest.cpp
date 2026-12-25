#include "SelfTest.h"

#include "Capture.h"
#include "Programme.h"

#include "common/testing/EditorSelfTest.h"
#include "common/testing/UiTestKit.h"
#include "common/testing/WorkbenchSelfTest.h"
#include "common/ui/workbench/UserSettings.h"
#include "plugin/PluginProcessor.h"
#include "ui/BasaltEditor.h"
#include "ui/UiState.h"

#include <set>

namespace
{
using namespace myzel::testing;
using namespace basalt;
namespace wb = myzel::workbench;
using Bar = ui::ControlBar;

double frameTime = 1.0e7;       // ahead of the vblank clock's own times

void frames (BasaltEditor& editor, int n)
{
    for (int i = 0; i < n; ++i)
        editor.animateFrame (frameTime += 1.0 / 60.0);
}

/** Audio and frames together, as a host runs them. */
void playFrames (BasaltEditor& editor, Programme& programme, BasaltProcessor& p, int n)
{
    for (int i = 0; i < n; ++i)
    {
        programme.play (p, 1.0 / 60.0);
        p.getLearn().service();
        editor.animateFrame (frameTime += 1.0 / 60.0);
    }
}

void pump (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

// The names are UTF-8: never through juce::String's ASCII constructor.
juce::String str (const char* text, const juce::String& detail) { return juce::String::fromUTF8 (text) + " (" + detail + ")"; }
void check (bool ok, const juce::String& what) { myzel::testing::check (ok, what.toRawUTF8()); }
void check (bool ok, const char* what) { myzel::testing::check (ok, what); }

juce::MouseEvent mouseAt (juce::Component& c, juce::Point<float> start, juce::Point<float> pos, juce::ModifierKeys mods, bool dragged, int clicks = 1)
{
    const auto now = juce::Time::getCurrentTime();
    return { juce::Desktop::getInstance().getMainMouseSource(), pos, mods, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, now, start, now, clicks, dragged };
}

void dragFromTo (juce::Component& c, juce::Point<float> from, juce::Point<float> to, juce::ModifierKeys mods = {})
{
    c.mouseDown (mouseAt (c, from, from, mods, false));
    for (int i = 1; i <= 4; ++i)
        c.mouseDrag (mouseAt (c, from, from + (to - from) * ((float) i / 4.0f), mods, true));
    c.mouseUp (mouseAt (c, from, to, mods, true));
}

void paintOnce (juce::Component& c, float scale = 1.0f)
{
    juce::ignoreUnused (c.createComponentSnapshot (c.getLocalBounds(), true, scale));
}

/** The most gestures open on a parameter at once: a host wants one. */
struct Nesting final : juce::AudioProcessorParameter::Listener
{
    Nesting (BasaltProcessor& p, const char* id) : param (p.getState().getParameter (id)) { param->addListener (this); }
    ~Nesting() override { param->removeListener (this); }
    void parameterValueChanged (int, float) override {}
    void parameterGestureChanged (int, bool starting) override { most = std::max (most, open += starting ? 1 : -1); }
    juce::AudioProcessorParameter* param;
    int open = 0, most = 0;
};

const juce::ModifierKeys rightButton { juce::ModifierKeys::rightButtonModifier };

struct Gestures
{
    Gestures (BasaltProcessor& p, const char* id) : param (p.getState().getParameter (id)) { param->addListener (&recorder); }
    ~Gestures() { param->removeListener (&recorder); }
    bool one() const { return recorder.begins == 1 && recorder.ends == 1; }
    juce::AudioProcessorParameter* param;
    GestureRecorder recorder;
};

bool disjoint (const std::vector<juce::Rectangle<int>>& areas)
{
    for (size_t i = 0; i < areas.size(); ++i)
        for (size_t j = i + 1; j < areas.size(); ++j)
            if (areas[i].intersects (areas[j]))
                return false;
    return true;
}

juce::String listed (const juce::StringArray& bad, const char* good) { return bad.isEmpty() ? juce::String (good) : bad.joinIntoString (", "); }

bool near (float a, float b, float margin) { return std::abs (a - b) <= margin; }

//==============================================================================
void checkContrast()
{
    workbench::checkContrast ([] (const wb::Tokens& t)
    {
        // The peaks' tone alone is a shade of the level; its core and the output line carry the reading.
        return std::vector<wb::theme::ContrastPair> {
            { "the RMS core on the canvas", t.signal, t.canvas, 3.0f },
            { "the output line on the RMS core", t.text, t.signal, 3.0f },
            { "the reduction's edge on the canvas", t.accentText, t.canvas, 3.0f },
            { "the lift's edge on the canvas", t.secondText, t.canvas, 3.0f },
        };
    });
}

void checkLayout (BasaltEditor& editor)
{
    std::printf ("Layout\n");
    struct Size { int w, h; };
    const Size sizes[] { { BasaltEditor::minWidth, BasaltEditor::minHeight }, { 1000, 560 }, { 1129, 700 }, { 1130, 700 }, { 1240, 700 },
                         { 1600, 900 }, { BasaltEditor::minWidth, 1000 }, { 2400, BasaltEditor::minHeight }, { 3840, 2400 } };
    auto& c = editor.getController();
    juce::StringArray overlapping, tight, toolbarBad, barBad, advancedBad, keyBad, rulers;

    for (const auto levels : { true, false })
        for (const auto advanced : { false, true })
            for (const auto& s : sizes)
            {
                c.setLevelsShown (levels);
                c.setAdvancedOpen (advanced);
                editor.setSize (s.w, s.h);
                frames (editor, 1);
                const auto& l = editor.getLayout();
                const auto where = juce::String (s.w) + "x" + juce::String (s.h) + (levels ? "" : " no levels") + (advanced ? " advanced" : "");
                const auto inside = [] (juce::Component& parent, const std::vector<juce::Rectangle<int>>& parts)
                {
                    for (const auto& r : parts)
                        if (! parent.getLocalBounds().contains (r) || r.isEmpty())
                            return false;
                    return disjoint (parts);
                };

                std::vector<juce::Rectangle<int>> parts { l.header, l.toolbar, l.timeline, l.curve, l.meters, l.controlBar, l.status };
                if (levels)
                    parts.push_back (l.levels);
                if (advanced)
                    parts.push_back (l.advanced);
                if (! inside (editor, parts))
                    overlapping.add (where);
                if (l.timeline.getWidth() < 390 || l.timeline.getHeight() < 200 || l.curve.getWidth() < BasaltEditor::minCurve)
                    tight.add (where + " timeline " + juce::String (l.timeline.getWidth()) + "x" + juce::String (l.timeline.getHeight()));

                // One ruler: the threshold stands at one height in every part.
                const auto y = editor.getTimeline().ruler().yOf (-18.0f) + (float) l.timeline.getY();
                if (! near (editor.getCurve().ruler().yOf (-18.0f) + (float) l.curve.getY(), y, 0.01f)
                    || ! near (editor.getMeters().ruler().yOf (-18.0f) + (float) (l.meters.getY() + l.toolbar.getHeight()), y, 0.01f)
                    || (levels && ! near (editor.getLevels().ruler().yOf (-18.0f) + (float) (l.levels.getY() + l.toolbar.getHeight()), y, 0.01f)))
                    rulers.add (where);

                auto& tb = editor.getToolbar();
                std::vector<juce::Rectangle<int>> tools { tb.getSidebar().getBounds(), tb.getZoom().getBounds(), tb.getFreeze().getBounds(), tb.getTabs().getBounds() };
                for (const auto& item : tb.legend())
                    tools.push_back (item.area.getSmallestIntegerContainer().withTrimmedRight (2));
                if (! inside (tb, tools) || tb.legend().size() < 3)
                    toolbarBad.add (where);

                auto& bar = editor.getControlBar();
                std::vector<juce::Rectangle<int>> controls;
                for (auto* control : bar.controls())
                    controls.push_back (control->getBounds());
                if (! inside (bar, controls))
                    barBad.add (where);
                if (advanced)
                {
                    std::vector<juce::Rectangle<int>> items;
                    for (auto* item : editor.getAdvanced().items())
                        items.push_back (item->getBounds());
                    if (! inside (editor.getAdvanced(), items))
                        advancedBad.add (where);
                }
                std::vector<juce::Rectangle<int>> fields;
                for (auto* f : editor.getKeyEq().fields())
                    fields.push_back (f->getBounds());
                if (! inside (editor.getKeyEq(), fields))
                    keyBad.add (where);
            }

    c.setLevelsShown (true);
    c.setAdvancedOpen (false);
    check (overlapping.isEmpty(), str ("the parts fill the window without overlapping", listed (overlapping, "9 sizes, with and without the levels and the Advanced row")));
    check (tight.isEmpty(), str ("the timeline and the curve keep their minimum", listed (tight, "390 x 200, 290")));
    check (rulers.isEmpty(), str ("a level stands at one height in the levels, the timeline, the curve and the meters", listed (rulers, "every size")));
    check (toolbarBad.isEmpty(), str ("the toolbar's controls and its legend fit", listed (toolbarBad, "every size")));
    check (barBad.isEmpty(), str ("the control bar's 22 controls fit without overlapping", listed (barBad, "every size")));
    check (advancedBad.isEmpty(), str ("the Advanced row's items fit", listed (advancedBad, "every size")));
    check (keyBad.isEmpty(), str ("the key EQ's fields fit", listed (keyBad, "every size")));
    editor.setSize (BasaltEditor::defaultWidth, BasaltEditor::defaultHeight);
    frames (editor, 1);
}

/** Every value a field can show fits its box, at the smallest window. */
void checkFieldText (BasaltProcessor& p, BasaltEditor& editor)
{
    auto& c = editor.getController();
    editor.setSize (BasaltEditor::minWidth, BasaltEditor::minHeight);
    c.setAdvancedOpen (true);
    c.setKeyEqShown (true);
    frames (editor, 1);

    juce::SharedResourcePointer<wb::Fonts> fonts;
    const auto font = fonts->mono (wb::type::control);
    juce::StringArray cut;
    auto count = 0;
    std::vector<ui::ValueControl*> all;
    for (auto* v : editor.getControlBar().valueControls())
        all.push_back (v);
    for (auto* v : editor.getAdvanced().valueControls())
        all.push_back (v);
    for (auto* v : editor.getKeyEq().fields())
        all.push_back (v);
    for (auto* v : all)
    {
        auto* field = dynamic_cast<ui::ValueField*> (v);
        if (field == nullptr)
            continue;
        ++count;
        const auto id = field->getBinding().parameterIds()[0];
        auto& param = c.parameter (id.toRawUTF8());
        auto widest = 0.0f;
        juce::String text;
        for (int i = 0; i <= 200; ++i)
        {
            param.setValueNotifyingHost ((float) i / 200.0f);
            if (const auto w = wb::textWidth (font, field->getBinding().text()); w > widest)
            {
                widest = w;
                text = field->getBinding().text();
            }
        }
        if (widest > field->boxArea().getWidth() - 14.0f)
            cut.add (id + " \"" + text + "\" " + juce::String (widest, 1) + " in " + juce::String (field->boxArea().getWidth() - 14.0f, 1));
    }
    resetParams (p);
    c.setAdvancedOpen (false);
    c.setKeyEqShown (false);
    editor.setSize (BasaltEditor::defaultWidth, BasaltEditor::defaultHeight);
    frames (editor, 1);
    check (cut.isEmpty() && count >= 8, str ("every value of every field fits its box at the smallest window", juce::String (count) + " fields; " + listed (cut, "all")));
}

void checkFocusAndAccessibility (BasaltEditor& editor)
{
    std::printf ("Keyboard focus and accessibility\n");
    auto& c = editor.getController();
    c.setAdvancedOpen (true);
    c.setKeyEqShown (true);
    frames (editor, 1);

    auto traverser = editor.createKeyboardFocusTraverser();
    const auto order = traverser->getAllComponents (&editor);
    const auto indexOf = [&] (juce::Component& comp)
    {
        const auto it = std::find (order.begin(), order.end(), &comp);
        return it == order.end() ? -1 : (int) std::distance (order.begin(), it);
    };
    auto& bar = editor.getControlBar();
    auto& adv = editor.getAdvanced();
    std::vector<juce::Component*> stops { &editor.getHeader().getPresetName(), &editor.getHeader().getSettings(), &editor.getToolbar().getSidebar(),
                                          &editor.getToolbar().getZoom() };
    for (auto* f : editor.getKeyEq().fields())
        stops.push_back (f);
    for (auto* item : adv.items())
        stops.push_back (item == &adv.getStereo() ? &adv.getStereo().segment (0) : (item == &adv.getKey() ? &adv.getKey().segment (0) : item));
    for (auto* control : bar.controls())
        stops.push_back (dynamic_cast<ui::Segmented*> (control) != nullptr ? &dynamic_cast<ui::Segmented*> (control)->segment (0) : control);

    juce::StringArray missing, unordered;
    auto last = -1;
    for (auto* stop : stops)
    {
        const auto at = indexOf (*stop);
        if (at < 0)
            missing.add (stop->getTitle());
        else if (at <= last)
            unordered.add (stop->getTitle());
        last = std::max (last, at);
    }
    check (missing.isEmpty(), str ("every control is reachable with Tab", juce::String ((int) order.size()) + " in the order; missing: " + listed (missing, "none")));
    check (unordered.isEmpty(), str ("Tab runs the window from the top, the bar from left to right", listed (unordered, "in order")));

    juce::StringArray untitled, unexplained;
    for (auto* comp : order)
    {
        if (comp->getTitle().isEmpty())
            untitled.add (comp->getName());
        if (comp->getDescription().isEmpty())
            unexplained.add (comp->getTitle());
    }
    check (untitled.isEmpty(), str ("every focusable control has an accessible title", listed (untitled, "all")));
    check (unexplained.isEmpty(), str ("every focusable control carries its help as its description", listed (unexplained, "all")));

    juce::StringArray notOneSentence, unhelped;
    for (const auto& id : ui::helpIds())
    {
        const auto help = ui::helpFor (id);
        const auto body = help.text.trimEnd();
        if (help.title.isEmpty() || ! body.endsWithChar ('.') || body.dropLastCharacters (1).contains (". "))
            notOneSentence.add (id);
    }
    for (const auto& id : params::allParameterIds())
        if (ui::helpFor (id).title.isEmpty())
            unhelped.add (id);
    check (notOneSentence.isEmpty(), str ("every help text is a name and one sentence", juce::String (ui::helpIds().size()) + " texts; " + listed (notOneSentence, "all")));
    check (unhelped.isEmpty(), str ("every parameter has its help", listed (unhelped, "all 30")));

    // Every parameter has a control: a knob's or a field's binding, or a control that carries its help.
    std::set<juce::String> covered;
    for (auto* v : bar.valueControls())
        for (const auto& id : v->getBinding().parameterIds())
            covered.insert (id);
    for (auto* v : adv.valueControls())
        for (const auto& id : v->getBinding().parameterIds())
            covered.insert (id);
    for (auto* v : editor.getKeyEq().fields())
        for (const auto& id : v->getBinding().parameterIds())
            covered.insert (id);
    workbench::detail::forEachKitControl (editor, [&] (juce::Component&, const wb::HelpText& h) { covered.insert (h.id); });
    juce::StringArray uncontrolled;
    for (const auto& id : params::allParameterIds())
        if (! covered.contains (id))
            uncontrolled.add (id);
    check (uncontrolled.isEmpty(), str ("every parameter has a control", listed (uncontrolled, "all 30")));

    for (juce::Component* picture : std::initializer_list<juce::Component*> { &editor.getTimeline(), &editor.getCurve(), &editor.getLevels(), &editor.getMeters() })
        check (picture->getAccessibilityHandler() != nullptr && picture->getAccessibilityHandler()->getRole() == juce::AccessibilityRole::image,
               str ("assistive tech reads it as a picture", picture->getTitle()));
    c.setAdvancedOpen (false);
    c.setKeyEqShown (false);
    frames (editor, 1);
}

void checkThresholdLine (BasaltProcessor& p, BasaltEditor& editor)
{
    std::printf ("The threshold's line\n");
    auto& undo = editor.getController().getUndoManager();
    auto& line = editor.getTimeline();
    resetParams (p);
    frames (editor, 1);
    paintOnce (line);
    const auto r = line.ruler();
    check (near (line.threshold().y(), r.yOf (-18.0f), 1.0f), "it lies at the threshold's height");

    undo.clearUndoHistory();
    {
        Gestures g (p, params::threshold);
        const juce::Point<float> from (300.0f, line.threshold().y());
        dragFromTo (line, from, { 300.0f, from.y + 12.0f * r.pxPerDb() });
        check (g.one() && near (valueOf (p, params::threshold), -30.0f, 0.15f),
               str ("dragged 12 dB down the ruler it sets -30 dB in one gesture", juce::String (valueOf (p, params::threshold), 2)));
    }
    undo.undo();
    check (near (valueOf (p, params::threshold), -18.0f, 0.01f) && ! undo.canUndo(), "and one undo step");

    frames (editor, 1);
    paintOnce (line);
    {
        const juce::Point<float> from (300.0f, line.threshold().y());
        dragFromTo (line, from, { 300.0f, from.y + 10.0f * r.pxPerDb() }, juce::ModifierKeys::shiftModifier);
        check (near (valueOf (p, params::threshold), -20.0f, 0.6f), str ("Shift drags a fifth as far", juce::String (valueOf (p, params::threshold), 2)));
        frames (editor, 1);
        paintOnce (line);
        const juce::Point<float> on (300.0f, line.threshold().y());
        line.mouseDoubleClick (mouseAt (line, on, on, {}, false, 2));
        check (near (valueOf (p, params::threshold), -18.0f, 0.01f), "a double-click resets it");
    }
    {
        frames (editor, 1);
        paintOnce (line);
        Gestures g (p, params::threshold);
        dragFromTo (line, { 300.0f, r.yOf (-40.0f) }, { 300.0f, r.yOf (-50.0f) });
        const juce::Point<float> on (300.0f, line.threshold().y());
        dragFromTo (line, on, on.translated (1.0f, 1.0f));
        check (g.recorder.begins == 0, "a drag away from the line, or a click on it, is no edit");
        check (line.threshold().grabs (line.threshold().chipArea().getCentre()), "the chip grabs as the line does");
    }

    {
        resetParams (p);
        frames (editor, 1);
        paintOnce (line);
        Nesting n (p, params::threshold);
        juce::MouseWheelDetails notch {};
        notch.deltaY = 0.2f;
        auto* knob = editor.getControlBar().valueControls().front();
        knob->mouseWheelMove (mouseAt (*knob, {}, {}, {}, false), notch);
        const auto open = n.open;
        const juce::Point<float> on (300.0f, line.threshold().y());
        dragFromTo (line, on, on.translated (0.0f, 30.0f));
        check (open == 1 && n.open == 0 && n.most == 1, "a drag right after a wheel step on the knob ends that step's gesture first");
        frames (editor, 1);
        paintOnce (line);
        const auto before = valueOf (p, params::threshold);
        const juce::Point<float> there (300.0f, line.threshold().y());
        line.mouseDoubleClick (mouseAt (line, there, there, rightButton, false, 2));
        check (juce::exactlyEqual (valueOf (p, params::threshold), before), "a double right-click resets nothing");
        resetParams (p);
        frames (editor, 1);
    }

    // The levels panel carries the same line.
    auto& levels = editor.getLevels();
    paintOnce (levels);
    const auto top = (float) editor.getLayout().toolbar.getHeight();
    const juce::Point<float> from (70.0f, top + levels.ruler().yOf (-18.0f));
    dragFromTo (levels, from, { 70.0f, top + levels.ruler().yOf (-24.0f) });
    check (near (valueOf (p, params::threshold), -24.0f, 0.15f), str ("the levels panel's line is the same parameter", juce::String (valueOf (p, params::threshold), 2)));
    resetParams (p);
}

void checkCurve (BasaltProcessor& p, BasaltEditor& editor)
{
    std::printf ("The curve\n");
    using H = ui::CurveView::Handle;
    auto& curve = editor.getCurve();
    auto& undo = editor.getController().getUndoManager();
    const auto r = curve.ruler();
    resetParams (p);
    frames (editor, 1);

    check (near (curve.outputFor (-40.0f), -40.0f, 0.001f) && near (curve.outputFor (0.0f), -13.5f, 0.01f),
           str ("Clean at 4:1 from -18 dB: unity below, -13.5 dB at 0", juce::String (curve.outputFor (0.0f), 2)));

    undo.clearUndoHistory();
    {
        Gestures g (p, params::threshold);
        const auto from = curve.positionOf (H::threshold);
        dragFromTo (curve, from, { curve.xOf (-30.0f), from.y });
        check (g.one() && near (valueOf (p, params::threshold), -30.0f, 0.2f), str ("its point drags Threshold", juce::String (valueOf (p, params::threshold), 2)));
        frames (editor, 1);
        undo.undo();
        frames (editor, 1);
        check (near (valueOf (p, params::threshold), -18.0f, 0.01f) && ! undo.canUndo(), "one undo step");
    }
    {
        Gestures g (p, params::ratio);
        const auto from = curve.positionOf (H::ratio);
        dragFromTo (curve, from, { from.x, r.yOf (-9.0f) });
        check (g.one() && near (valueOf (p, params::ratio), 2.0f, 0.03f), str ("the far end drags Ratio: to -9 dB is 2:1", juce::String (valueOf (p, params::ratio), 2)));
        frames (editor, 1);
        const auto again = curve.positionOf (H::ratio);
        dragFromTo (curve, again, { again.x, r.yOf (-18.0f) });
        frames (editor, 1);
        check (params::isRatioInfinite (valueOf (p, params::ratio)) && near (curve.outputFor (0.0f), -18.0f, 0.01f), "level with the threshold it is infinity");
        const auto flat = curve.positionOf (H::ratio);
        curve.mouseDoubleClick (mouseAt (curve, flat, flat, {}, false, 2));
        frames (editor, 1);
        check (near (valueOf (p, params::ratio), 4.0f, 0.01f), "a double-click resets it");
    }
    for (const auto h : { H::kneeLow, H::kneeHigh })
    {
        resetParams (p);
        frames (editor, 1);
        const auto from = curve.positionOf (h);
        dragFromTo (curve, from, { curve.xOf (h == H::kneeLow ? -24.0f : -12.0f), from.y });
        check (near (valueOf (p, params::knee), 12.0f, 0.4f), str (h == H::kneeLow ? "the knee's lower end drags Knee" : "and its upper end", juce::String (valueOf (p, params::knee), 2)));
    }

    resetParams (p);
    setParam (p, params::model, (float) static_cast<int> (Model::upward));
    setParam (p, params::floor, -50.0f);
    frames (editor, 1);
    check (curve.isShown (H::floor) && curve.outputFor (-30.0f) > -30.0f && near (curve.outputFor (-55.0f), -55.0f, 0.01f), "Upward lifts between Floor and Threshold, and shows its Floor");
    {
        const auto from = curve.positionOf (H::floor);
        dragFromTo (curve, from, { curve.xOf (-40.0f), from.y });
        check (near (valueOf (p, params::floor), -40.0f, 0.3f), str ("Floor drags", juce::String (valueOf (p, params::floor), 2)));
    }
    {
        frames (editor, 1);
        const auto before = valueOf (p, params::ratio);
        const auto from = curve.positionOf (H::ratio);
        dragFromTo (curve, from, from.translated (0.0f, -20.0f));
        check (valueOf (p, params::ratio) > before, str ("Upward's Ratio drags up for more lift", juce::String (before, 2) + " to " + juce::String (valueOf (p, params::ratio), 2)));
    }

    {
        setParam (p, params::floor, -80.0f);
        frames (editor, 1);
        const auto from = curve.positionOf (H::floor);
        check (curve.isShown (H::floor) && near (from.x, curve.xOf (ui::Ruler::lowDb), 0.5f), "a Floor below the plot waits at its left edge");
        dragFromTo (curve, from, from.translated (-6.0f, 0.0f));
        check (near (valueOf (p, params::floor), -80.0f, 0.01f), "pushed outwards there it stays");
        dragFromTo (curve, from, { curve.xOf (-45.0f), from.y });
        check (near (valueOf (p, params::floor), -45.0f, 0.3f), str ("and drags in", juce::String (valueOf (p, params::floor), 2)));
    }

    // Ratio's handle stays where it is grabbed and goes where it is dragged, whatever bends the curve.
    juce::StringArray jumps, misses;
    for (int m = 0; m < numOfferedModels; ++m)
        for (const auto range : { 60.0f, 8.0f })
            for (const auto ratio : { 2.0f, 6.0f, params::ratioInfinity })
            {
                resetParams (p);
                setParam (p, params::model, (float) m);
                setParam (p, params::threshold, m == static_cast<int> (Model::upward) ? -14.0f : -20.0f);
                setParam (p, params::knee, 24.0f);
                setParam (p, params::range, range);
                setParam (p, params::ratio, ratio);
                frames (editor, 1);
                const auto where = params::modelNames()[m] + " " + juce::String (ratio, 0) + ":1, Range " + juce::String (range, 0);
                const auto from = curve.positionOf (H::ratio);
                dragFromTo (curve, from, from.translated (8.0f, 0.0f));
                if (! near (valueOf (p, params::ratio), ratio, 0.03f * ratio))
                    jumps.add (where + " to " + juce::String (valueOf (p, params::ratio), 2));

                const auto unity = curve.positionOf (H::ratio).withY (r.yOf (curve.dbAtX (from.x)));
                const auto to = from + (unity - from) * 0.5f;
                dragFromTo (curve, from, to);
                frames (editor, 1);
                if (m != static_cast<int> (Model::fet) && ! near (curve.positionOf (H::ratio).y, to.y, 1.5f))
                    misses.add (where + " by " + juce::String (curve.positionOf (H::ratio).y - to.y, 1) + " px");
            }
    check (jumps.isEmpty(), str ("Ratio does not jump when its handle is taken", listed (jumps, "six models, knee 24 dB, two Ranges")));
    check (misses.isEmpty(), str ("and the handle follows the pointer", listed (misses, "within 1.5 px")));

    // FET's threshold rises with Ratio, so its curve folds: the handle moves Ratio's own travel there, never by a jump.
    juce::StringArray leaps, backwards;
    const auto position = [&p] { return p.getState().getParameter (params::ratio)->getValue(); };
    for (int m = 0; m < numOfferedModels; ++m)
        for (const auto threshold : { -30.0f, -18.0f })
            for (const auto ratio : { 2.0f, 4.0f, 8.0f, 12.0f, 20.0f, params::ratioInfinity })
                for (const auto dy : { -20.0f, -8.0f, -3.0f, 3.0f, 8.0f, 20.0f })
                {
                    resetParams (p);
                    setParam (p, params::model, (float) m);
                    setParam (p, params::threshold, threshold);
                    setParam (p, params::ratio, ratio);
                    frames (editor, 1);
                    const auto where = params::modelNames()[m] + " " + juce::String (threshold, 0) + " dBFS " + juce::String (ratio, 0) + ":1 by " + juce::String (dy, 0) + " px";
                    const auto before = position();
                    const auto from = curve.positionOf (H::ratio);
                    dragFromTo (curve, from, from.translated (0.0f, dy));
                    const auto moved = position() - before, more = (m == static_cast<int> (Model::upward) ? -dy : dy) > 0.0f ? moved : -moved;
                    if (more < -0.001f)
                        backwards.add (where);
                    if (m == static_cast<int> (Model::fet) && std::abs (moved) > std::abs (dy) / ui::CurveView::ratioTravel + 0.01f)
                        leaps.add (where + " to " + juce::String (valueOf (p, params::ratio), 1));
                }
    check (backwards.isEmpty(), str ("dragging Ratio's handle towards more never gives less", listed (backwards, "six models")));
    check (leaps.isEmpty(), str ("and on FET a small drag is a small change", listed (leaps, "3 to 20 px")));

    // The knee's ends stand around the point where the model's curve bends, and follow the pointer.
    juce::StringArray knees;
    for (int m = 0; m < numOfferedModels; ++m)
        for (const auto h : { H::kneeLow, H::kneeHigh })
        {
            resetParams (p);
            setParam (p, params::model, (float) m);
            setParam (p, params::threshold, -30.0f);
            setParam (p, params::knee, 12.0f);
            frames (editor, 1);
            if (! curve.isShown (h))
                continue;
            const auto from = curve.positionOf (h);
            dragFromTo (curve, from, from.translated (h == H::kneeLow ? -15.0f : 15.0f, 0.0f));
            frames (editor, 1);
            if (! near (curve.positionOf (h).x, from.x + (h == H::kneeLow ? -15.0f : 15.0f), 1.5f))
                knees.add (params::modelNames()[m] + " by " + juce::String (curve.positionOf (h).x - from.x, 1) + " px");
            if (h == H::kneeLow && (m == static_cast<int> (Model::clean) || m == static_cast<int> (Model::vca) || m == static_cast<int> (Model::fet))
                && std::abs (editor.getController().settledChange (curve.dbAtX (curve.positionOf (h).x) - 0.2f)) > 0.01f)
                knees.add (params::modelNames()[m] + " bends before its lower end");
        }
    check (knees.isEmpty(), str ("the knee's ends stand where the curve bends and ends", listed (knees, "six models, within 1.5 px")));

    // A drag's value holds still when Shift goes down or up, and a second finger never takes it over.
    resetParams (p);
    frames (editor, 1);
    {
        const juce::ModifierKeys shift (juce::ModifierKeys::shiftModifier);
        const auto from = curve.positionOf (H::threshold);
        const auto at = [from] (float dx) { return from.translated (dx, 0.0f); };
        curve.mouseDown (mouseAt (curve, from, from, {}, false));
        curve.mouseDrag (mouseAt (curve, from, at (-60.0f), {}, true));
        const auto coarse = valueOf (p, params::threshold);
        curve.mouseDrag (mouseAt (curve, from, at (-60.0f), shift, true));
        const auto pressed = valueOf (p, params::threshold);
        curve.mouseDrag (mouseAt (curve, from, at (-90.0f), shift, true));
        const auto fine = valueOf (p, params::threshold);
        curve.mouseDrag (mouseAt (curve, from, at (-90.0f), {}, true));
        const auto released = valueOf (p, params::threshold);
        curve.mouseUp (mouseAt (curve, from, at (-90.0f), {}, true));
        check (near (pressed, coarse, 0.02f) && near (released, fine, 0.02f) && fine < coarse - 0.1f && fine - coarse > 0.5f * (coarse + 18.0f),
               str ("Shift in the middle of a drag goes fine from where it is, and back", juce::String (coarse, 2) + ", " + juce::String (fine, 2)));
    }
    {
        const auto finger = secondPointer();
        check (finger != juce::Desktop::getInstance().getMainMouseSource(), "there is a second pointer to test with");
        resetParams (p);
        frames (editor, 1);
        Gestures t (p, params::threshold), r2 (p, params::ratio);
        const auto from = curve.positionOf (H::threshold), other = curve.positionOf (H::ratio);
        curve.mouseDown (mouseAt (curve, from, from, {}, false));
        curve.mouseDrag (mouseAt (curve, from, from.translated (-20.0f, 0.0f), {}, true));
        const auto held = valueOf (p, params::threshold);
        curve.mouseDown (pointerAt (finger, curve, other, other, false));
        curve.mouseDrag (pointerAt (finger, curve, other, other.translated (0.0f, 30.0f), true));
        curve.mouseUp (pointerAt (finger, curve, other, other.translated (0.0f, 30.0f), true));
        check (near (valueOf (p, params::threshold), held, 0.001f) && near (valueOf (p, params::ratio), 4.0f, 0.001f) && t.recorder.ends == 0 && r2.recorder.begins == 0,
               "a second finger on the curve moves nothing");
        curve.mouseDrag (mouseAt (curve, from, from.translated (-40.0f, 0.0f), {}, true));
        curve.mouseUp (mouseAt (curve, from, from.translated (-40.0f, 0.0f), {}, true));
        check (valueOf (p, params::threshold) < held && t.one(), "and the first goes on, one gesture");
    }

    resetParams (p);
    frames (editor, 1);
    {
        auto& threshold = editor.getController().parameter (params::threshold);
        auto& timeline = editor.getTimeline();
        auto& levels = editor.getLevels();
        paintOnce (timeline);
        paintOnce (levels);
        checkOnePointer (curve, threshold, curve.positionOf (H::threshold), { -4.0f, 0.0f }, "Curve's handle");
        checkOnePointer (timeline, threshold, { 300.0f, timeline.threshold().y() }, { 0.0f, 4.0f }, "Timeline's line");
        checkOnePointer (levels, threshold, { 70.0f, (float) editor.getToolbar().getHeight() + levels.ruler().yOf (-18.0f) }, { 0.0f, 4.0f }, "Levels' line");
    }

    // Every engine's curve is the one the audio settles on.
    juce::StringArray off;
    for (int m = 0; m < numOfferedModels; ++m)
        for (int d = 0; d < (m == static_cast<int> (Model::vca) ? 2 : 1); ++d)
        {
            auto owned = std::make_unique<BasaltProcessor>();
            auto& q = *owned;
            setParam (q, params::model, (float) m);
            setParam (q, params::vcaDetector, (float) d);
            setParam (q, params::threshold, -20.0f);
            setParam (q, params::autoRelease, 0.0f);
            auto e = std::make_unique<BasaltEditor> (q);
            Programme sine;
            sine.setTone (1500.0);
            sine.setLevel (juce::Decibels::decibelsToGain (m == static_cast<int> (Model::upward) ? -30.0f : -10.0f));
            sine.prepare (q);
            sine.play (q, 3.0);
            frames (*e, 1);
            sine.play (q, 0.2);
            frames (*e, 1);
            const auto dot = e->getModel().dot();
            if (! near (dot.outDb, e->getCurve().outputFor (dot.inDb), 0.35f))
                off.add (juce::String (m) + "/" + juce::String (d) + ": " + juce::String (dot.inDb, 2) + " -> " + juce::String (dot.outDb, 2)
                         + " for " + juce::String (e->getCurve().outputFor (dot.inDb), 2));
        }
    check (off.isEmpty(), str ("a steady tone's dot settles on the curve, every model", listed (off, "within 0.35 dB")));
    resetParams (p);
    frames (editor, 1);
}

void checkKeyEq (BasaltProcessor& p, BasaltEditor& editor)
{
    std::printf ("The key EQ\n");
    using H = ui::KeyEqView::Handle;
    auto& c = editor.getController();
    auto& eq = editor.getKeyEq();
    resetParams (p);
    check (! p.getChain().feed().keyWanted(), "the feed keeps no raw key while the panel is shut");
    c.setKeyEqShown (true);
    frames (editor, 1);
    check (eq.isVisible() && ! editor.getCurve().isVisible() && p.getChain().feed().keyWanted(), "it opens in the curve's place and asks for the key");

    {
        Gestures f (p, params::keyBellFreq), g (p, params::keyBellGain);
        eq.mouseDown (mouseAt (eq, eq.positionOf (H::bell), eq.positionOf (H::bell), {}, false));
        const auto from = eq.positionOf (H::bell);
        const juce::Point<float> to { eq.xOf (3000.0), eq.yOfGain (6.0f) };
        eq.mouseDrag (mouseAt (eq, from, to, {}, true));
        check (c.listen() == Listen::key, "dragging a handle plays the key");
        eq.mouseUp (mouseAt (eq, from, to, {}, true));
        check (c.listen() == Listen::output, "letting go plays the output again");
        check (f.one() && g.one() && near (valueOf (p, params::keyBellFreq), 3000.0f, 60.0f) && near (valueOf (p, params::keyBellGain), 6.0f, 0.2f),
               str ("the bell drags its frequency and gain, one gesture each", juce::String (valueOf (p, params::keyBellFreq), 0) + " Hz, " + juce::String (valueOf (p, params::keyBellGain), 1) + " dB"));
    }
    {
        const juce::ModifierKeys shift (juce::ModifierKeys::shiftModifier);
        const auto finger = secondPointer();
        Gestures f (p, params::keyBellFreq), g (p, params::keyBellGain), h (p, params::keyHpf);
        const auto before = valueOf (p, params::keyBellGain);
        const auto from = eq.positionOf (H::bell), hpf = eq.positionOf (H::highPass);
        eq.mouseDown (mouseAt (eq, from, from, shift, false));
        eq.mouseDrag (mouseAt (eq, from, from.translated (0.0f, 50.0f), shift, true));
        check (near (eq.positionOf (H::bell).y, from.y + 10.0f, 0.6f), str ("with Shift a handle moves a fifth as far", juce::String (eq.positionOf (H::bell).y - from.y, 1) + " of 50 px"));
        eq.mouseDown (pointerAt (finger, eq, hpf, hpf, false));
        eq.mouseDrag (pointerAt (finger, eq, hpf, hpf.translated (60.0f, 0.0f), true));
        eq.mouseUp (pointerAt (finger, eq, hpf, hpf.translated (60.0f, 0.0f), true));
        check (h.recorder.begins == 0 && f.recorder.ends == 0 && g.recorder.ends == 0 && c.listen() == Listen::key, "a second finger on the key EQ moves nothing");
        eq.mouseDrag (mouseAt (eq, from, from, shift, true));
        eq.mouseUp (mouseAt (eq, from, from, shift, true));
        check (f.one() && g.one() && near (valueOf (p, params::keyBellGain), before, 0.01f), "and the first pointer's drag ends as one gesture");
        c.getUndoManager().undo();
    }
    c.getUndoManager().undo();
    check (near (valueOf (p, params::keyBellGain), 0.0f, 0.01f) && near (valueOf (p, params::keyBellFreq), 1000.0f, 1.0f), "and one undo step takes both back");

    c.setPlain (params::listen, (float) static_cast<int> (Listen::delta));
    dragFromTo (eq, eq.positionOf (H::highPass), { eq.xOf (200.0), eq.positionOf (H::highPass).y });
    check (c.listen() == Listen::delta, "a Listen the user chose stays through a drag");
    c.setPlain (params::listen, 0.0f);
    check (near (valueOf (p, params::keyHpf), 200.0f, 5.0f), str ("the high-pass drags", juce::String (valueOf (p, params::keyHpf), 1) + " Hz"));
    eq.mouseDoubleClick (mouseAt (eq, eq.positionOf (H::highPass), eq.positionOf (H::highPass), {}, false, 2));
    check (params::isKeyHpfOff (valueOf (p, params::keyHpf)), "a double-click turns it off");

    // Shift pressed, or let go, with the pointer past the range's end: the handle moves as soon as the pointer turns back.
    for (const auto handle : { H::highPass, H::lowPass, H::bell })
    {
        resetParams (p);
        const juce::String name (handle == H::highPass ? "the high-pass: " : (handle == H::lowPass ? "the low-pass: " : "the bell: "));
        const juce::ModifierKeys shift (juce::ModifierKeys::shiftModifier);
        const auto from = eq.positionOf (handle);
        // The high-pass ends at 2 kHz going up, the low-pass going down; the bell at 16 kHz and 18 dB.
        const juce::Point<float> out (handle == H::lowPass ? -1.0f : 1.0f, handle == H::bell ? -1.0f : 0.0f);
        const auto past = from + out * 2000.0f;
        const auto to = [&] (float back, juce::ModifierKeys mods)
        {
            eq.mouseDrag (mouseAt (eq, from, past - out * back, mods, true));
            return eq.positionOf (handle);
        };
        const auto movedBy = [&] (juce::Point<float> a, juce::Point<float> b, float px)
        { return near (b.x, a.x - out.x * px, 0.6f) && near (b.y, a.y - out.y * px, 0.6f); };
        eq.mouseDown (mouseAt (eq, from, from, {}, false));
        const auto end = to (0.0f, {}), pressed = to (0.0f, shift), fine = to (40.0f, shift);
        check (movedBy (end, pressed, 0.0f) && movedBy (end, fine, 8.0f),
               str ((name + "Shift pressed past the range's end, it moves as the pointer turns back").toRawUTF8(), (end - fine).toString() + " px for 40"));
        to (40.0f, {});
        to (-1000.0f, {});
        to (-1000.0f, shift);
        const auto let = to (-1000.0f, {}), back = to (-980.0f, {});
        check (movedBy (end, let, 0.0f) && movedBy (end, back, 20.0f), str ((name + "and let go there").toRawUTF8(), (end - back).toString() + " px for 20"));
        eq.mouseUp (mouseAt (eq, from, past, {}, true));
    }
    resetParams (p);
    setParam (p, params::keyHpf, 200.0f);
    checkOnePointer (eq, c.parameter (params::keyHpf), eq.positionOf (H::highPass), { 4.0f, 0.0f }, "Key EQ's handle");
    check (c.listen() == Listen::output, "and Listen is back at the output");
    resetParams (p);

    // Closed in the middle of a drag, nothing stays open.
    {
        Gestures g (p, params::keyLpf);
        const auto from = eq.positionOf (H::lowPass);
        eq.mouseDown (mouseAt (eq, from, from, {}, false));
        eq.mouseDrag (mouseAt (eq, from, from.translated (-40.0f, 0.0f), {}, true));
        c.setKeyEqShown (false);
        check (g.one() && c.listen() == Listen::output && ! p.getChain().feed().keyWanted(), "closing the panel mid-drag ends the gesture and Listen");
    }

    // The drawn response is what the filters do: the key played through Listen, tone by tone.
    juce::StringArray off;
    auto owned = std::make_unique<BasaltProcessor>();
    auto& q = *owned;
    setParam (q, params::keyHpf, 150.0f);
    setParam (q, params::keyLpf, 6000.0f);
    setParam (q, params::keyBellFreq, 900.0f);
    setParam (q, params::keyBellGain, -9.0f);
    setParam (q, params::keyBellQ, 2.0f);
    setParam (q, params::listen, (float) static_cast<int> (Listen::key));
    auto e = std::make_unique<BasaltEditor> (q);
    for (const auto hz : { 60.0, 150.0, 400.0, 900.0, 1500.0, 6000.0, 14000.0 })
    {
        Programme sine;
        sine.setTone (hz);
        sine.setLevel (0.5f);
        sine.prepare (q);
        sine.play (q, 0.6);
        frames (*e, 60);
        e->getModel().out().resetHold();
        sine.play (q, 0.3);
        frames (*e, 1);
        const auto measured = e->getModel().out().holdMax() + 6.02f, drawn = (float) e->getKeyEq().responseDb (hz);
        if (! near (measured, drawn, 0.35f))
            off.add (juce::String (hz, 0) + " Hz: " + juce::String (measured, 2) + " for " + juce::String (drawn, 2));
    }
    check (off.isEmpty(), str ("the response drawn is what the filters do", listed (off, "7 tones within 0.35 dB")));
    resetParams (p);
    frames (editor, 1);
}

void checkTimeline (BasaltEditor& editor, BasaltProcessor& p, Programme& programme)
{
    std::printf ("Timeline drawing\n");
    auto& line = editor.getTimeline();
    resetParams (p);
    playFrames (editor, programme, p, 420);

    for (const auto scale : { 1.0f, 2.0f })
    {
        paintOnce (line, scale);
        const auto rebuilds = line.fullRedraws();
        for (int i = 0; i < 40; ++i)
        {
            playFrames (editor, programme, p, 1);
            paintOnce (line, scale);
        }
        const auto redraws = line.fullRedraws() - rebuilds;
        const auto scrolled = line.cachedImage().createCopy();
        line.invalidate();
        paintOnce (line, scale);
        const auto& fresh = line.cachedImage();

        // The ring turns: compare the pictures as shown, column by column from the newest.
        auto differing = scrolled.getBounds() == fresh.getBounds() ? 0 : -1;
        if (differing == 0)
        {
            juce::Image::BitmapData a (scrolled, juce::Image::BitmapData::readOnly), b (fresh, juce::Image::BitmapData::readOnly);
            for (int y = 0; y < fresh.getHeight(); ++y)
                for (int x = 0; x < fresh.getWidth(); ++x)
                    differing += a.getPixelColour (x, y) != b.getPixelColour (x, y) ? 1 : 0;
        }
        check (redraws == 0 && differing == 0, str ("scrolling draws only new columns and lands on a full redraw", juce::String (scale, 0) + "x: " + juce::String (redraws)
                                                                                                                       + " full redraws, " + juce::String (differing) + " pixels differ"));
    }

    // Freeze holds the picture; the sound and the meters go on.
    editor.getToolbar().getFreeze().triggerClick();
    pump (20);
    frames (editor, 1);
    const auto held = editor.getModel().newest(), repaints = (std::int64_t) line.frameRepaints();
    playFrames (editor, programme, p, 60);
    check (editor.getToolbar().getFreeze().isOn() && editor.getModel().newest() == held && (std::int64_t) line.frameRepaints() == repaints, "Freeze holds the timeline still");
    {
        line.invalidate();
        paintOnce (line, 1.0f);
        const auto before = line.cachedImage().createCopy();
        playFrames (editor, programme, p, 60 * 45);
        line.invalidate();
        paintOnce (line, 1.0f);
        const auto& after = line.cachedImage();
        auto differing = before.getBounds() == after.getBounds() ? 0 : -1;
        if (differing == 0)
        {
            juce::Image::BitmapData a (before, juce::Image::BitmapData::readOnly), b (after, juce::Image::BitmapData::readOnly);
            for (int y = 0; y < after.getHeight(); ++y)
                for (int x = 0; x < after.getWidth(); ++x)
                    differing += a.getPixelColour (x, y) != b.getPixelColour (x, y) ? 1 : 0;
        }
        check (differing == 0, str ("for longer than the history lasts", juce::String (differing) + " pixels differ after 45 s"));
    }
    editor.getToolbar().getFreeze().triggerClick();
    pump (20);
    playFrames (editor, programme, p, 1);
    check (editor.getModel().newest() > held + 1400, "and lets it catch up");

    // The zoom: UI state, no undo step.
    auto& undo = editor.getController().getUndoManager();
    undo.clearUndoHistory();
    editor.performZoomItem (5);
    frames (editor, 1);
    check (near (editor.getController().getZoom(), 10.0f, 0.001f) && editor.getToolbar().getZoom().getText() == "10 s" && ! undo.canUndo(), "the zoom is UI state: 10 s chosen, shown, no undo step");
    p.getUiState().setProperty (ui::uistate::timelineZoom, "garbage", nullptr);
    const auto odd = editor.getController().getZoom();
    p.getUiState().setProperty (ui::uistate::timelineZoom, 99.0f, nullptr);
    check (odd >= 2.0f && odd <= 10.0f && near (editor.getController().getZoom(), 10.0f, 0.001f), "a stored zoom out of range reads as one in it");
    editor.performZoomItem (3);
    frames (editor, 1);
}

/** Paints only what each frame asked for, as a window does, and compares with the whole part painted afresh. */
template <typename View>
void checkPartialRepaints (BasaltEditor& editor, BasaltProcessor& p, Programme& programme, View& view, const char* what)
{
    constexpr auto scale = 2.0f;
    juce::Image kept (juce::Image::ARGB, juce::roundToInt ((float) view.getWidth() * scale), juce::roundToInt ((float) view.getHeight() * scale), true);
    const auto paintInto = [&] (juce::Image& image, juce::Rectangle<int> area)
    {
        juce::Graphics g (image);
        g.addTransform (juce::AffineTransform::scale (scale));
        g.reduceClipRegion (area);
        view.paintEntireComponent (g, true);
    };
    playFrames (editor, programme, p, 30);
    paintInto (kept, view.getLocalBounds());

    auto asked = view.frameRepaints();
    auto partial = 0;
    for (int i = 0; i < 120; ++i)
    {
        playFrames (editor, programme, p, 1);
        if (std::exchange (asked, view.frameRepaints()) == view.frameRepaints())
            continue;
        partial += view.askedArea() != view.getLocalBounds() ? 1 : 0;
        paintInto (kept, view.askedArea());
    }

    juce::Image fresh (juce::Image::ARGB, kept.getWidth(), kept.getHeight(), true);
    paintInto (fresh, view.getLocalBounds());
    juce::Image::BitmapData a (kept, juce::Image::BitmapData::readOnly), b (fresh, juce::Image::BitmapData::readOnly);
    auto differing = 0;
    for (int y = 0; y < fresh.getHeight(); ++y)
        for (int x = 0; x < fresh.getWidth(); ++x)
            differing += a.getPixelColour (x, y) != b.getPixelColour (x, y) ? 1 : 0;
    check (partial >= 25 && differing == 0, str (what, juce::String (partial) + " partial repaints, " + juce::String (differing) + " pixels differ"));
}

void checkMeters (BasaltEditor& editor, BasaltProcessor& p)
{
    std::printf ("Meters\n");
    auto& meters = editor.getMeters();
    auto& model = editor.getModel();
    resetParams (p);
    setParam (p, params::threshold, -30.0f);
    Programme sine;
    sine.setTone (1500.0);
    sine.setLevel (0.25f);
    sine.prepare (p);
    playFrames (editor, sine, p, 120);
    model.in().resetHold();
    model.out().resetHold();
    model.resetReductionHold();
    playFrames (editor, sine, p, 60);

    const auto minus = juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x92"));
    check (meters.levelText (model.in()) == minus + "12.0", str ("In reads a -12 dBFS tone", meters.levelText (model.in())));
    check (meters.reductionText().startsWith (minus + "13."), str ("GR reads what the curve takes", meters.reductionText()));
    check (near (model.out().holdMax(), model.in().holdMax() - model.reductionHoldDb(), 0.2f), str ("Out is In less GR", meters.levelText (model.out())));

    const auto click = [&] (float x) { meters.mouseDown (makeEvent (meters, { x, 100.0f }, {})); };
    click (meters.getWidth() * 0.5f);
    check (model.reductionHoldDb() < 0.01f && model.in().holdMax() > -13.0f, "a click on GR resets its hold alone");
    click (3.0f);
    check (model.in().holdMax() <= ui::floorDb && model.out().holdMax() > -40.0f, "a click on In resets In's");

    // Mono: one bar each.
    {
        auto owned = std::make_unique<BasaltProcessor>();
        Programme mono;
        mono.prepare (*owned, 512, 1);
        mono.play (*owned, 0.5);
        auto e = std::make_unique<BasaltEditor> (*owned);
        frames (*e, 3);
        check (e->getModel().channels() == 1 && e->getMeters().track (ui::MeterStrip::in, 0).getWidth() > 8.0f, "a mono bus has one bar a meter");
    }
    resetParams (p);
}

void checkControls (BasaltProcessor& p, BasaltEditor& editor)
{
    std::printf ("Controls\n");
    auto& c = editor.getController();
    auto& bar = editor.getControlBar();
    auto& undo = c.getUndoManager();
    resetParams (p);
    frames (editor, 1);
    undo.clearUndoHistory();

    check (bar.getModel().numSegments() == numOfferedModels, "Model offers the six models of this version");
    bar.getModel().setIndex (static_cast<int> (Model::opto));
    frames (editor, 1);
    check ((int) valueOf (p, params::model) == static_cast<int> (Model::opto) && c.modeSummary().startsWith ("Opto") && undo.canUndo(), "a segment sets the model, one undo step");
    undo.undo();
    {
        frames (editor, 1);
        Gestures g (p, params::model);
        bar.getModel().setIndex (static_cast<int> (Model::clean));
        check (g.recorder.begins == 0, "the segment already chosen is no edit");
    }
    {
        setParam (p, params::key, 1.0f);
        const auto off = c.modeSummary();
        const auto differs = c.keyDiffers();
        const auto layout = p.getBusesLayout();
        auto with = layout;
        with.inputBuses.getReference (1) = juce::AudioChannelSet::stereo();
        const auto taken = p.setBusesLayout (with);
        check (off.contains ("side chain is off") && ! differs && taken && c.modeSummary().contains ("side-chain key") && c.keyDiffers(),
               str ("an External key the host sends nothing for is named as off", off));
        p.setBusesLayout (layout);
        resetParams (p);
    }

    // A model a host set from the 1.1 list runs as Clean, and the status line says so.
    setParam (p, params::model, (float) static_cast<int> (Model::pwm));
    frames (editor, 1);
    check (c.model() == Model::clean && c.modeSummary().startsWith ("Clean (") && c.modeSummary().contains ("not in this version"), str ("a 1.1 model runs as Clean and the status line says so", c.modeSummary()));
    resetParams (p);

    struct Lit { ui::ToolButton* button; const char* id; };
    juce::StringArray stuck;
    for (const auto& [button, id] : { Lit { &bar.getAutoRelease(), params::autoRelease }, Lit { &bar.getAutoGain(), params::autoGain }, Lit { &bar.getDriveLink(), params::driveLink } })
    {
        const auto before = valueOf (p, id) > 0.5f;
        button->triggerClick();
        pump (20);
        frames (editor, 1);
        if ((valueOf (p, id) > 0.5f) == before || button->isOn() == before || button->getToggleState() == before)
            stuck.add (id);
    }
    check (stuck.isEmpty(), str ("Auto Release, Auto Gain and Link to Threshold toggle and light", listed (stuck, "all three")));
    resetParams (p);

    // What the model does not read is dimmed, and stays editable.
    juce::StringArray wrong;
    for (int m = 0; m < numOfferedModels; ++m)
    {
        setParam (p, params::model, (float) m);
        frames (editor, 1);
        const auto model = (Model) m;
        if (bar.getFloor().isDimmed() != (model != Model::upward) || (bar.getDetector().getAlpha() > 0.9f) != (model == Model::vca)
            || (bar.getAutoRelease().getAlpha() > 0.9f) != (model != Model::fet))
            wrong.add (juce::String (m));
    }
    resetParams (p);
    check (wrong.isEmpty(), str ("Floor, Peak/RMS and Auto Release dim where the model does not read them", listed (wrong, "six models")));

    bar.chooseListen (Bar::listenItemBase + 2);
    undo.clearUndoHistory();
    frames (editor, 1);
    check (c.listen() == Listen::delta && ! undo.canUndo(), "Listen's menu sets Delta");
    bar.chooseListen (Bar::listenItemBase);

    bar.getMixLock().triggerClick();
    pump (20);
    setParam (p, params::mix, 40.0f);
    p.getPresets().load (1);
    frames (editor, 1);
    const auto kept = near (valueOf (p, params::mix), 40.0f, 0.01f) && bar.getMixLock().getToggleState();
    bar.getMixLock().triggerClick();
    pump (20);
    p.getPresets().load (0);
    frames (editor, 1);
    check (kept && near (valueOf (p, params::mix), 100.0f, 0.01f), "the padlock keeps Mix through a preset, and lets it go when opened");
    undo.clearUndoHistory();

    bar.getMore().triggerClick();
    pump (20);
    frames (editor, 1);
    check (editor.getAdvanced().isVisible() && c.isAdvancedOpen(), "More opens the Advanced row, UI state");
    bar.getMore().triggerClick();
    pump (20);

    auto& knob = bar.getThreshold();
    knob.keyPressed (juce::KeyPress (juce::KeyPress::downKey));
    check (near (valueOf (p, params::threshold), -18.5f, 0.02f), str ("an arrow is half a dB of Threshold", juce::String (valueOf (p, params::threshold), 2)));
    knob.endBurst();

    // The latency: a session setting, and Live dims Look-ahead.
    editor.performSettingsItem (BasaltEditor::latencyItem + 1);
    c.setAdvancedOpen (true);
    frames (editor, 1);
    check (p.getLatencyMode() == LatencyMode::live && editor.getAdvanced().getLookahead().isDimmed() && c.latencyText() == "Live", "Settings sets Live, which dims Look-ahead");
    editor.performSettingsItem (BasaltEditor::latencyItem);
    c.setAdvancedOpen (false);
    frames (editor, 1);
    check (c.latencyText().endsWith (" ms"), str ("and Normal, whose latency the header reads", c.latencyText()));
    resetParams (p);
}

void checkLearn (BasaltProcessor& p, BasaltEditor& editor, Programme& programme)
{
    std::printf ("Learn\n");
    auto& c = editor.getController();
    auto& undo = c.getUndoManager();
    auto& levels = editor.getLevels();
    resetParams (p);
    programme.prepare (p);
    playFrames (editor, programme, p, 30);
    undo.clearUndoHistory();
    {
        Gestures g (p, params::threshold);
        editor.getControlBar().getLearn().triggerClick();
        pump (20);
        playFrames (editor, programme, p, 120);
        check (p.getLearn().state() == LearnState::listening && levels.caption() == "learning", "Learn listens, and the levels say so");
        playFrames (editor, programme, p, 60 * 8);
        check (p.getLearn().state() == LearnState::learned && g.one(), str ("after 8 s Threshold is set, one gesture", juce::String (valueOf (p, params::threshold), 2) + " dBFS"));
    }
    check (levels.showsCapture() && levels.caption() == "learned", "the learned levels stay, marked");
    check (c.currentHelp().title == "Learn" && c.currentHelp().text.contains ("Threshold set to"), str ("the status line says what it did", c.currentHelp().text));
    {
        paintOnce (levels);
        const auto finger = secondPointer();
        const juce::Point<float> line (70.0f, (float) editor.getToolbar().getHeight() + levels.ruler().yOf (valueOf (p, params::threshold)));
        const auto away = line.translated (0.0f, 40.0f);
        levels.mouseDown (mouseAt (levels, line, line, {}, false));
        check (levels.showsCapture(), "pressing the line keeps the learned levels");
        levels.mouseDown (pointerAt (finger, levels, away, away, false));
        levels.mouseUp (pointerAt (finger, levels, away, away, false));
        check (levels.showsCapture(), "a second finger beside the held line does not dismiss them");
        levels.mouseUp (mouseAt (levels, line, line, {}, false));
    }
    undo.undo();
    frames (editor, 1);
    check (near (valueOf (p, params::threshold), -18.0f, 0.01f) && ! undo.canUndo() && ! levels.showsCapture(), "one undo step takes it back, and the levels run again");

    setParam (p, params::model, (float) static_cast<int> (Model::upward));
    p.getLearn().start();
    playFrames (editor, programme, p, 60 * 10);
    check (p.getLearn().state() == LearnState::learned && c.currentHelp().text.contains ("quiet half"), str ("for Upward it names the quiet half", c.currentHelp().text));
    resetParams (p);

    // Pressed again it stops; with the transport stopped it says that it waits.
    programme.prepare (p);
    auto& button = editor.getControlBar().getLearn();
    button.triggerClick();
    pump (20);
    playFrames (editor, programme, p, 60);
    const auto listening = p.getLearn().isWorking();
    juce::Thread::sleep ((int) LearnControl::waitingAfterMs + 50);
    p.getLearn().service();
    frames (editor, 1);
    check (listening && levels.caption() == "no audio yet" && c.currentHelp().text.contains ("start playback"), "with the audio stopped Learn says that it waits for it");
    button.triggerClick();
    pump (20);
    playFrames (editor, programme, p, 60 * 9);
    check (p.getLearn().state() == LearnState::idle && near (valueOf (p, params::threshold), -18.0f, 0.01f) && levels.caption() == "last 30 s",
           str ("pressed again it stops and leaves Threshold alone", juce::String (valueOf (p, params::threshold), 2) + " dBFS, caption \"" + levels.caption() + "\""));

    // The levels colour what is acted on: VCA at 4:1 bends below the Threshold it shows.
    setParam (p, params::model, (float) static_cast<int> (Model::vca));
    setParam (p, params::knee, 0.0f);
    frames (editor, 1);
    const auto binAt = [] (float db) { return (int) std::floor (db - ui::Ruler::lowDb); };
    check (levels.acts (binAt (-18.5f)) && ! levels.acts (binAt (-24.5f)) && levels.acts (binAt (-6.5f)), "the levels' colour starts where VCA's curve does, below the line");
    setParam (p, params::ratio, 1.0f);
    frames (editor, 1);
    check (! levels.acts (binAt (-6.5f)), "and at 1:1 nothing is coloured");
    resetParams (p);

    // Auto Gain's amount stands under its button.
    auto& controls = editor.getControlBar();
    frames (editor, 1);
    const auto without = controls.shownAutoGain();
    setParam (p, params::autoGain, 1.0f);
    frames (editor, 1);
    programme.play (p, 0.2);
    check (without.isEmpty() && near (controls.shownAutoGain().getFloatValue(), p.getChain().status().autoGainDb.load(), 0.06f),
           str ("Auto Gain shows what it adds", controls.shownAutoGain()));
    resetParams (p);

    // Silence learns nothing.
    Programme silence;
    silence.setLevel (0.0f);
    silence.prepare (p);
    p.getLearn().start();
    playFrames (editor, silence, p, 60 * 9);
    check (p.getLearn().state() == LearnState::tooQuiet && near (valueOf (p, params::threshold), -18.0f, 0.01f) && c.currentHelp().text.contains ("Too little signal") && levels.caption() == "too quiet",
           "silence leaves Threshold where it was and says why");
    p.getLearn().dismiss();
    resetParams (p);
    programme.prepare (p);
}

void checkSessionAndTheme (BasaltProcessor& p, BasaltEditor& editor)
{
    std::printf ("Session, presets and theme\n");
    auto& c = editor.getController();
    c.setZoom (10.0f);
    c.setLevelsShown (false);
    c.setKeyEqShown (true);
    juce::MemoryBlock saved;
    p.getStateInformation (saved);
    c.setZoom (2.0f);
    c.setLevelsShown (true);
    c.setKeyEqShown (false);
    p.setStateInformation (saved.getData(), (int) saved.getSize());
    pump (50);
    frames (editor, 1);
    check (near (c.getZoom(), 10.0f, 0.001f) && ! editor.getLevels().isVisible() && editor.getKeyEq().isVisible(), "a restored session brings its zoom, its panels and the editor follows");
    c.setZoom (6.0f);
    c.setLevelsShown (true);
    c.setKeyEqShown (false);

    auto& line = editor.getTimeline();
    paintOnce (line);
    const auto before = line.fullRedraws();
    editor.setThemeChoice (wb::ThemeChoice::light);
    frames (editor, 1);
    paintOnce (line);
    check (wb::theme::currentName() == wb::ThemeName::light && line.fullRedraws() == before + 1, "Light: the timeline redraws once");
    editor.setThemeChoice (wb::ThemeChoice::dark);
    frames (editor, 1);
}

void checkIdle (BasaltProcessor& p)
{
    std::printf ("Idle\n");
    auto editor = std::make_unique<BasaltEditor> (p);
    editor->setVisible (true);
    const auto asked = [&] { return editor->getTimeline().frameRepaints() + editor->getCurve().frameRepaints() + editor->getMeters().frameRepaints() + editor->getLevels().frameRepaints(); };
    frames (*editor, 60 * 6);
    const auto idle = asked();
    frames (*editor, 120);
    check (asked() == idle, str ("with no audio, two seconds of frames repaint nothing", juce::String (asked() - idle)));

    Programme silence;
    silence.setLevel (0.0f);
    silence.prepare (p);
    playFrames (*editor, silence, p, 60 * 33);
    const auto quiet = asked();
    playFrames (*editor, silence, p, 120);
    check (asked() == quiet, str ("nor with silence playing, once the levels have emptied", juce::String (asked() - quiet)));

    Programme music;
    music.prepare (p);
    playFrames (*editor, music, p, 30);
    check (asked() > quiet, "and it moves again when audio returns");
}

void checkLifetime (BasaltProcessor& p)
{
    std::printf ("Editor lifetime\n");
    Programme programme;
    programme.prepare (p);
    auto following = true;
    for (int i = 0; i < 6; ++i)
    {
        auto editor = std::make_unique<BasaltEditor> (p);
        editor->setVisible (true);
        const auto first = editor->getModel().newest();
        playFrames (*editor, programme, p, 5);
        following = following && editor->getModel().newest() > first;
        if (i == 3)
            programme.prepare (p, 256);
        editor.reset();
        programme.play (p, 0.05);
    }
    check (following, "the editor opens and closes between blocks, reading on each time");

    {
        // Closed in the middle of a drag: the gesture ends with it.
        Gestures g (p, params::threshold);
        auto editor = std::make_unique<BasaltEditor> (p);
        frames (*editor, 1);
        auto& curve = editor->getCurve();
        const auto from = curve.positionOf (ui::CurveView::Handle::threshold);
        curve.mouseDown (mouseAt (curve, from, from, {}, false));
        curve.mouseDrag (mouseAt (curve, from, from.translated (-30.0f, 0.0f), {}, true));
        editor.reset();
        check (g.one(), "closing the editor in the middle of a drag ends its gesture");
        resetParams (p);
    }

    auto editor = std::make_unique<BasaltEditor> (p);
    editor->setVisible (true);
    playFrames (*editor, programme, p, 5);
    const auto generation = editor->getModel().generation();
    Programme slower (44100.0);
    slower.prepare (p);
    playFrames (*editor, slower, p, 30);
    paintOnce (editor->getTimeline());
    const auto& model = editor->getModel();
    check (model.generation() != generation && std::abs (model.recordsPerSecond() - 44100.0 / 32.0) < 0.01 && model.newest() > 0,
           str ("44.1 kHz with the editor open: the history restarts at the new rate", juce::String (model.recordsPerSecond(), 1) + " columns a second"));
}

} // namespace

int runUiSelfTest (const ScratchSession&)
{
    failures = 0;
    wb::userSettings::setTheme (wb::ThemeChoice::dark);

    auto processor = std::make_unique<BasaltProcessor>();
    auto& p = *processor;
    Programme programme;
    programme.prepare (p);
    programme.play (p, 2.0);

    workbench::checkShell<BasaltEditor> (p, { "Window, theme and keys (the kit's shell)", {}, BasaltEditor::defaultWidth, BasaltEditor::defaultHeight,
                                              BasaltEditor::minWidth, BasaltEditor::minHeight, true, params::output });
    workbench::checkManualCard<BasaltEditor> (p, { "The grown help card (F1)", {}, "learn", params::ratio, params::threshold, params::autoGain,
                                                   { "timeline", "curve", "keyEq", "levels", "meterIn", "meterReduction", "meterOut" },
                                                   { { BasaltEditor::minWidth, BasaltEditor::minHeight }, { BasaltEditor::defaultWidth, BasaltEditor::defaultHeight } } });

    // On the desktop: assistive tech's handlers exist only for a component in a window.
    auto editor = std::make_unique<BasaltEditor> (p);
    parkPointer (*editor);
    editor->addToDesktop (0);
    editor->setVisible (true);
    frames (*editor, 2);

    checkContrast();
    checkLayout (*editor);
    checkFieldText (p, *editor);
    checkFocusAndAccessibility (*editor);
    checkThresholdLine (p, *editor);
    checkCurve (p, *editor);
    checkKeyEq (p, *editor);
    checkTimeline (*editor, p, programme);
    programme.prepare (p);
    checkPartialRepaints (*editor, p, programme, editor->getCurve(), "the curve's small repaints add up to a whole one");
    editor->getController().setKeyEqShown (true);
    frames (*editor, 1);
    checkPartialRepaints (*editor, p, programme, editor->getKeyEq(), "the key EQ's small repaints add up to a whole one");
    editor->getController().setKeyEqShown (false);
    frames (*editor, 1);
    checkMeters (*editor, p);
    checkControls (p, *editor);
    checkLearn (p, *editor, programme);
    checkSessionAndTheme (p, *editor);
    editor->removeFromDesktop();
    editor.reset();

    checkIdle (p);
    checkLifetime (p);

    std::printf ("%s: %d failure%s\n", failures == 0 ? "PASS" : "FAIL", failures, failures == 1 ? "" : "s");
    return failures;
}
