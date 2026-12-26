#include "ModFixture.h"
#include "OnePointer.h"
#include "Programme.h"

#include "common/testing/UiTestKit.h"
#include "common/ui/workbench/UserSettings.h"
#include "plugin/Parameters.h"
#include "plugin/Presets.h"
#include "ui/Theme.h"
#include "ui/views/mod/ModMenus.h"
#include "ui/views/mod/ModText.h"

#include <cstdlib>

namespace
{
using namespace agate;
using namespace agate::snapshot;
namespace uistate = agate::ui::uistate;
using ui::mod::EnvelopeEditor;

int steps (juce::UndoManager& h)
{
    return h.getUndoDescriptions().size();
}

void settle (Rig& rig)
{
    auto& host = rig.processor().getInstrumentHost();
    for (int i = 0; i < 2000 && ! host.isSettled(); ++i)
    {
        host.service();
        juce::Thread::sleep (1);
    }
    Rig::pump (10);
    rig.frames (2);
}

ui::ModView& openMod (Rig& rig)
{
    rig.model().setView (engine::UiView::mod);
    rig.model().setUiValue (uistate::sidebarOpen, true);
    rig.frames (2);
    auto& v = mod::modView (rig.editor());
    v.frame (0.0);
    return v;
}

/** Runs the item whose text starts with `text`, submenus included; false when there is none or it is greyed. */
bool runItem (const std::shared_ptr<ui::mod::ActionMenu>& menu, const juce::String& text)
{
    for (juce::PopupMenu::MenuItemIterator it (menu->menu, true); it.next();)
    {
        const auto& item = it.getItem();
        if (item.itemID > 0 && item.isEnabled && item.text.startsWith (text))
        {
            menu->run (item.itemID);
            return true;
        }
    }
    return false;
}

bool near (float a, float b, float tolerance = 1.0e-4f)
{
    return std::abs (a - b) <= tolerance;
}

void drag (juce::Component& c, juce::Point<float> from, juce::Point<float> by, juce::ModifierKeys extra = {})
{
    const auto mods = extra.withFlags (juce::ModifierKeys::leftButtonModifier);
    c.mouseMove (myzel::testing::makeEvent (c, from, {}));
    c.mouseDown (myzel::testing::makeEvent (c, from, mods));
    for (int i = 1; i <= 4; ++i)
        c.mouseDrag (myzel::testing::makeEvent (c, from + by * ((float) i / 4.0f), mods, 1, true));
    c.mouseUp (myzel::testing::makeEvent (c, from + by, extra, 1, true));
}

//==============================================================================
void checkSlotEdits (Rig& rig)
{
    std::printf ("Mod: every slot edit is one undo step\n");
    auto& m = rig.model();
    auto& c = rig.editor().getController();
    auto& history = rig.processor().getUndoManager();
    auto& v = openMod (rig);
    mod::boardMatrix (m);
    settle (rig);
    v.frame (0.0);
    history.clearUndoHistory();
    const auto start = m.instrument().matrix;
    const auto& slot = [&m] () -> const engine::MatrixSlot& { return *ui::mod::findSlot (m.instrument(), "m00000103"); };

    check (v.numRows() == 9 && v.selectedSlot() == "m00000103", "the board's nine slots show, slot 3 in focus (" + juce::String (v.numRows()) + " rows)");

    struct Step
    {
        const char* what;
        std::function<bool()> act;
        std::function<bool()> done;
    };
    const auto rowAgain = [&v] { return v.rowFor ("m00000103"); };
    const std::vector<Step> edits {
        { "bypass", [&] { rowAgain()->getBypass().triggerClick(); Rig::pump (20); return true; }, [&] { return slot().bypass; } },
        { "source", [&] { return runItem (rowAgain()->sourceMenu(), "Random"); }, [&] { return slot().source.source == engine::ModSource::random; } },
        { "invert source", [&] { return runItem (rowAgain()->slotMenu(), "Invert source"); }, [&] { return slot().source.invert; } },
        { "source curve", [&] { return runItem (rowAgain()->slotMenu(), ui::mod::curveName (engine::CurvePreset::slowStart)); },
          [&] { return slot().source.curve == engine::CurvePreset::slowStart; } },
        { "target", [&] { return runItem (rowAgain()->targetMenu(), "Pitch"); }, [&] { return slot().target == engine::ModTarget::pitch; } },
        { "Via", [&] { return runItem (rowAgain()->viaMenu(), "Mod wheel"); }, [&] { return slot().via.source == engine::ModSource::modWheel; } },
        { "invert Via", [&] { return runItem (rowAgain()->slotMenu(), "Invert Via"); }, [&] { return slot().via.invert; } },
        { "scope", [&] { return runItem (rowAgain()->slotMenu(), "2 "); }, [&] { return slot().scopeGroupId == "g00000002"; } },
        { "typed amount", [&] { rowAgain()->getAmount().getBinding().setFromText ("-7 st"); return true; }, [&] { return near (slot().amount, -7.0f); } },
        { "amount drag", [&]
          {
              auto& b = rowAgain()->getAmount().getBinding();
              b.begin();
              for (int i = 1; i <= 6; ++i)
              {
                  b.setPosition (0.5f + 0.06f * (float) i);
                  rig.frames (1);
              }
              b.end();
              return true;
          }, [&] { return slot().amount > 1.0f; } },
        { "Via amount", [&] { rowAgain()->getViaAmount().getBinding().setFromText ("+2 st"); return true; }, [&] { return near (slot().amountAtViaMin, 2.0f); } },
        { "duplicate", [&] { return runItem (rowAgain()->slotMenu(), "Duplicate slot"); }, [&] { return m.instrument().matrix.size() == 10; } },
        { "add", [&] { v.getAddButton().triggerClick(); Rig::pump (20); return true; }, [&] { return m.instrument().matrix.size() == 11; } },
        { "clear", [&] { return runItem (v.row (0).slotMenu(), "Clear slot"); }, [&] { return m.instrument().matrix.size() == 10; } },
    };

    juce::StringArray bad;
    for (const auto& e : edits)
    {
        const auto before = steps (history);
        const auto ran = e.act();
        settle (rig);
        v.frame (0.0);
        if (! ran || ! e.done() || steps (history) != before + 1)
            bad.add (juce::String (e.what) + (ran ? "" : " (no item)") + " " + juce::String (steps (history) - before) + " steps");
    }
    check (bad.isEmpty(), "bypass, source, inverts, curve, target, Via, scope, amounts, duplicate, add, clear: one step each"
                              + (bad.isEmpty() ? juce::String() : ": " + bad.joinIntoString (", ")));
    check (v.numRows() == 10 && v.rowFor ("m00000101") == nullptr, "the rows follow the matrix (" + juce::String (v.numRows()) + " rows)");

    for (size_t i = 0; i < edits.size() && c.canUndo(); ++i)
    {
        c.undo();
        settle (rig);
    }
    check (m.instrument().matrix == start, "undoing them all gives the board back");

    // Selecting is UI state, never a step.
    history.clearUndoHistory();
    v.selectSlot (v.row (4).slot());
    rig.frames (1);
    check (! history.canUndo() && v.selectedSlot() == "m00000105", "choosing a slot is not a step");
    check (v.getPanel().page() == ui::mod::ModPanel::numPages - 4, "a slot with LFO 1 as its source shows LFO 1 in the panel");
}

//==============================================================================
void checkAddModulation (Rig& rig)
{
    std::printf ("Mod: Add modulation from a control\n");
    auto& m = rig.model();
    auto& history = rig.processor().getUndoManager();
    m.setView (engine::UiView::quick);
    rig.frames (1);
    history.clearUndoHistory();
    const auto before = m.instrument().matrix.size();

    const auto target = ui::modTargetFor (params::filter1Cutoff);
    check (target == engine::ModTarget::filter1Cutoff && ui::modTargetFor (params::ampRelease) == engine::ModTarget::env1Release
               && ui::modTargetFor ("nothing") == engine::ModTarget::none,
           "the controls map to their targets (cutoff, release, none for others)");

    juce::PopupMenu menu;
    ui::addModulationItem (menu, m, target, 7);
    juce::PopupMenu::MenuItemIterator it (menu);
    check (it.next() && it.getItem().itemID == 7 && it.getItem().text == "Add modulation to Filter 1 cutoff", "the item names the target");

    const auto added = ui::addModulation (m, target);
    settle (rig);
    const auto& matrix = m.instrument().matrix;
    check (added && matrix.size() == before + 1 && matrix.back().target == target && matrix.back().source.source == engine::ModSource::none,
           "it adds a slot with the target and no source yet");
    check (m.view() == engine::UiView::mod && mod::modView (rig.editor()).selectedSlot() == matrix.back().id,
           "and opens the Mod view on that slot");
    check (steps (history) == 1 && history.getUndoDescriptions()[0] == "Add modulation", "one step, \"Add modulation\"");

    m.edit ("Fill", [] (engine::Instrument& i)
    {
        while ((int) i.matrix.size() < engine::numMatrixSlots)
        {
            auto s = mod::slotOf ("", engine::ModSource::key, engine::ModTarget::pan, 0.1f);
            s.id = "m" + juce::String::toHexString (0x900 + (int) i.matrix.size()).paddedLeft ('0', 8);
            i.matrix.push_back (s);
        }
    });
    settle (rig);
    juce::PopupMenu full;
    ui::addModulationItem (full, m, target, 7);
    juce::PopupMenu::MenuItemIterator fullIt (full);
    check (fullIt.next() && ! fullIt.getItem().isEnabled && ! ui::addModulation (m, target)
               && (int) m.instrument().matrix.size() == engine::numMatrixSlots,
           "with 24 slots the item is greyed and nothing is added");
    auto& v = openMod (rig);
    check (! v.getAddButton().isEnabled(), "and Add slot is off");
}

//==============================================================================
void checkEnvelopes (Rig& rig)
{
    std::printf ("Mod: envelope drags\n");
    auto& m = rig.model();
    auto& c = rig.editor().getController();
    auto& history = rig.processor().getUndoManager();
    auto& v = openMod (rig);
    auto& panel = v.getPanel();

    // ENV 2: instrument data, a drag is one gesture and one step.
    panel.showPage (1);
    rig.frames (2);
    auto& graph = panel.getEnvelope (1).getGraph();
    check (graph.isShowing() && graph.getWidth() > 300, "Env 2's picture shows (" + juce::String (graph.getWidth()) + " px wide)");
    history.clearUndoHistory();
    const auto env0 = m.instrument().voice.env[1];
    drag (graph, graph.handlePosition (EnvelopeEditor::Handle::attack), { 40.0f, 0.0f });
    settle (rig);
    const auto& env = m.instrument().voice.env[1];
    check (env.attack > env0.attack && near (env.decay, env0.decay) && steps (history) == 1,
           "dragging Env 2's attack right lengthens it, one step (" + juce::String (env0.attack, 3) + " to " + juce::String (env.attack, 3) + " s)");

    history.clearUndoHistory();
    drag (graph, graph.handlePosition (EnvelopeEditor::Handle::decay), { 0.0f, 30.0f });
    settle (rig);
    check (m.instrument().voice.env[1].sustain < env0.sustain && steps (history) == 1, "dragging the decay handle down lowers the sustain, one step");

    history.clearUndoHistory();
    const auto curve0 = m.instrument().voice.env[1].decayCurve;
    drag (graph, graph.handlePosition (EnvelopeEditor::Handle::decayCurve), { 0.0f, -25.0f });
    settle (rig);
    check (! near (m.instrument().voice.env[1].decayCurve, curve0) && steps (history) == 1, "dragging the decay's dot bends its curve, one step");

    history.clearUndoHistory();
    const auto attackNow = m.instrument().voice.env[1].attack;
    graph.mouseDoubleClick (myzel::testing::makeEvent (graph, graph.handlePosition (EnvelopeEditor::Handle::attack), juce::ModifierKeys::leftButtonModifier, 2));
    settle (rig);
    check (! near (m.instrument().voice.env[1].attack, attackNow) && steps (history) == 1, "a double-click resets a handle, one step");

    // Fine: the same drag with Shift moves a fifth as far.
    const auto fineFrom = m.instrument().voice.env[1].release;
    drag (graph, graph.handlePosition (EnvelopeEditor::Handle::release), { 40.0f, 0.0f });
    settle (rig);
    const auto coarse = m.instrument().voice.env[1].release - fineFrom;
    c.undo();
    settle (rig);
    drag (graph, graph.handlePosition (EnvelopeEditor::Handle::release), { 40.0f, 0.0f }, juce::ModifierKeys::shiftModifier);
    settle (rig);
    const auto fine = m.instrument().voice.env[1].release - fineFrom;
    check (coarse > 0.0f && fine > 0.0f && fine < coarse * 0.5f, "Shift drags finely (" + juce::String (fine, 4) + " against " + juce::String (coarse, 4) + " s)");

    // ENV 1: attack, decay, sustain and release are the host's parameters.
    panel.showPage (0);
    rig.frames (2);
    auto& env1 = panel.getEnvelope (0).getGraph();
    history.clearUndoHistory();
    const auto plain = [&c] (const char* id) { return c.plain (id); };
    const auto decay0 = plain (params::ampDecay), sustain0 = plain (params::ampSustain);
    const auto envData = m.instrument().voice.env[0];
    // The default sustain is full: drag the decay handle down and right.
    drag (env1, env1.handlePosition (EnvelopeEditor::Handle::decay), { 30.0f, 40.0f });
    Rig::pump (20);
    rig.frames (2);
    check (plain (params::ampDecay) > decay0 && plain (params::ampDecay) < 5000.0f && plain (params::ampSustain) < sustain0, "dragging Env 1's decay sets Amp Decay and Sustain ("
           + juce::String (plain (params::ampDecay), 0) + " ms, " + juce::String (plain (params::ampSustain), 0) + " %)");
    check (m.instrument().voice.env[0] == envData, "and leaves the instrument's Env 1 alone");
    check (steps (history) == 1, "one step for both parameters (" + juce::String (steps (history)) + ")");
    c.undo();
    rig.frames (2);
    check (near (plain (params::ampDecay), decay0, 0.01f) && near (plain (params::ampSustain), sustain0, 0.01f), "one undo takes both back");

    history.clearUndoHistory();
    const auto attack0 = plain (params::ampAttack);
    drag (env1, env1.handlePosition (EnvelopeEditor::Handle::attack), { 25.0f, 0.0f });
    rig.frames (2);
    check (plain (params::ampAttack) > attack0 && steps (history) == 1, "dragging Env 1's attack sets Amp Attack, one step");
    check (panel.getEnvelope (0).getKnob (1).getBinding().parameterIds().contains (params::ampAttack),
           "Env 1's Attack knob is the Amp Attack parameter");

    // The picture renders when the values change, never in idle frames.
    Rig::pump (50);
    const auto renders = env1.renderCount();
    rig.frames (20);
    Rig::pump (50);
    check (env1.renderCount() == renders, "idle frames do not draw the envelope again");
    c.undo();
    rig.frames (2);
    Rig::pump (50);
    check (env1.renderCount() > renders, "a change does");
}

//==============================================================================
void checkUnits (Rig&)
{
    std::printf ("Mod: amounts in the target's unit\n");
    using engine::TargetUnit;
    juce::StringArray bad;
    for (int i = 1; i < engine::numModTargets; ++i)
    {
        const auto t = (engine::ModTarget) i;
        const auto info = engine::infoOf (t);
        const auto a = 0.5f * ui::mod::amountLimit (t);
        const auto text = ui::mod::amountText (t, a);
        juce::String want;
        switch (info.unit)
        {
            case TargetUnit::semitones:     want = "st"; break;
            case TargetUnit::velocitySteps: want = "vel"; break;
            case TargetUnit::loopLengths:   want = "loops"; break;
            case TargetUnit::decibels:      want = "dB"; break;
            case TargetUnit::reachFraction:
            case TargetUnit::unit:
            case TargetUnit::gainFactor:    want = "%"; break;
            case TargetUnit::octaves:       want = juce::String::fromUTF8 ("\xc3\x97"); break;
            case TargetUnit::pan:           want = "R "; break;
            case TargetUnit::none:          break;
        }
        const auto back = ui::mod::parseAmount (t, text);
        const auto tolerance = 0.02f * ui::mod::amountLimit (t);
        if (want.isEmpty() || ! text.contains (want) || ! back.has_value() || ! near (*back, a, tolerance))
            bad.add (ui::mod::targetName (t) + " \"" + text + "\"");
    }
    check (bad.isEmpty(), "every target's amount reads in its unit and types back" + (bad.isEmpty() ? juce::String() : ": " + bad.joinIntoString (", ")));
    check (ui::mod::amountText (engine::ModTarget::pitch, 0.08f) == "+8 ct" && ui::mod::amountText (engine::ModTarget::pitch, -2.0f).contains ("2.00 st")
               && ui::mod::amountText (engine::ModTarget::pan, -0.5f) == "L 50" && ui::mod::amountText (engine::ModTarget::pan, 0.0f) == "C",
           "pitch in cents below a semitone, pan as L, C or R");
}

//==============================================================================
void checkReadOuts (Rig& rig)
{
    std::printf ("Mod: the rows' read-outs\n");
    auto& v = openMod (rig);
    mod::boardMatrix (rig.model());
    settle (rig);
    v.frame (0.0);
    juce::StringArray texts;
    for (int i = 0; i < v.numRows(); ++i)
        texts.add (v.row (i).getAmount().getBinding().text());
    const juce::StringArray want { "+100 %", "+24.0 st", "+36.0 st", "+60.0 st", "+8 ct", "+12 %", "+12.0 st", "+18.0 st" };
    auto ok = texts.size() == 9;
    for (int i = 0; ok && i < want.size(); ++i)
        ok = texts[i] == want[i];
    check (ok, "the board's amounts read " + texts.joinIntoString (" | "));
    check (! v.row (0).getViaAmount().isVisible() && v.row (2).getViaAmount().isVisible()
               && v.row (2).getViaAmount().getBinding().text().contains ("7.2 st"),
           "the amount at Via's minimum shows only with a Via, in the target's unit");
    check (v.row (5).getAmount().getAlpha() < 1.0f, "a bypassed slot's cells are dimmed");
    check (v.zoomText() == "9 of 24 slots" && v.modeSummary().contains ("1 bypassed"), "the toolbar counts the slots (" + v.modeSummary() + ")");

    // Help and titles for every shown control in the view and its panel.
    juce::StringArray missing;
    std::function<void (juce::Component&)> walk = [&] (juce::Component& parent)
    {
        for (auto* child : parent.getChildren())
        {
            if (! child->isShowing())
                continue;
            const wb::HelpText* help = nullptr;
            if (auto* control = dynamic_cast<wb::Control*> (child))
                help = &control->getHelp();
            else if (auto* button = dynamic_cast<wb::HelpedButton*> (child))
                help = &button->getHelp();
            if (help != nullptr && (help->title.isEmpty() || help->text.isEmpty() || child->getTitle().isEmpty()))
                missing.add (child->getTitle().isEmpty() ? juce::String (typeid (*child).name()) : child->getTitle());
            walk (*child);
        }
    };
    walk (v);
    for (int page = 0; page < ui::mod::ModPanel::numPages; ++page)
    {
        v.getPanel().showPage (page);
        rig.frames (1);
        walk (v.getPanel());
    }
    check (missing.isEmpty(), "every shown control has a title and help, all seven pages" + (missing.isEmpty() ? juce::String() : ": " + missing.joinIntoString (", ")));

    // Tab order in a row: the dot, source, target, amount, Via, its amount, the menu.
    auto& row = v.row (2);
    const auto order = juce::KeyboardFocusTraverser().getAllComponents (&row);
    const std::vector<juce::Component*> want2 { &row.getBypass(), &row.getSource(), &row.getTarget(), &row.getAmount(), &row.getVia(),
                                                &row.getViaAmount(), &row.getMenuButton() };
    check (order == want2, "Tab walks a row left to right (" + juce::String ((int) order.size()) + " stops)");
}

//==============================================================================
juce::Colour pixel (juce::Component& c, int x, int y)
{
    return c.createComponentSnapshot ({ x, y, 1, 1 }, true, 1.0f).getPixelAt (0, 0);
}

bool closeTo (juce::Colour a, juce::Colour b)
{
    return std::abs (a.getRed() - b.getRed()) <= 3 && std::abs (a.getGreen() - b.getGreen()) <= 3 && std::abs (a.getBlue() - b.getBlue()) <= 3;
}

void checkThemes (Rig&)
{
    std::printf ("Mod: both themes\n");
    for (const auto choice : { wb::ThemeChoice::dark, wb::ThemeChoice::light })
    {
        wb::userSettings::setTheme (choice);
        Rig rig;
        auto& v = openMod (rig);
        mod::boardMatrix (rig.model());
        settle (rig);
        v.frame (0.0);
        const auto& t = ui::theme::current();
        const juce::String name = choice == wb::ThemeChoice::dark ? "dark" : "light";

        auto& selected = *v.rowFor ("m00000103");
        auto& other = *v.rowFor ("m00000104");
        const auto x = selected.getAmount().getRight() + 3;
        check (closeTo (pixel (selected, x, 4), t.selectedTint) && closeTo (pixel (other, x, 4), t.canvas),
               name + ": the slot in focus is tinted, the others on the canvas");

        auto& bar = selected.getAmount();
        const auto image = bar.createComponentSnapshot (bar.getLocalBounds(), true, 1.0f);
        auto filled = false;
        for (int px = 0; px < image.getWidth() && ! filled; ++px)
            for (int py = 0; py < image.getHeight() && ! filled; ++py)
                filled = closeTo (image.getPixelAt (px, py), t.accentText);
        check (filled, name + ": the amount bar fills in the accent");

        auto& graph = v.getPanel().getEnvelope (1).getGraph();
        const auto handle = graph.handlePosition (EnvelopeEditor::Handle::attack).roundToInt();
        const auto around = graph.createComponentSnapshot (juce::Rectangle<int> (handle.x - 8, handle.y - 8, 16, 16), true, 1.0f);
        auto ring = false;
        for (int px = 0; px < around.getWidth() && ! ring; ++px)
            for (int py = 0; py < around.getHeight() && ! ring; ++py)
                ring = closeTo (around.getPixelAt (px, py), t.accentText);
        check (ring, name + ": the envelope's handles draw in the accent");
        check (closeTo (pixel (v.getPanel(), 2, v.getPanel().getHeight() - 2), t.panel), name + ": the panel is on the panel colour");
    }
    wb::userSettings::setTheme (wb::ThemeChoice::dark);
}

//==============================================================================
void checkCost (Rig& rig)
{
    std::printf ("Mod: cost\n");
    auto& v = openMod (rig);
    mod::boardMatrix (rig.model());
    settle (rig);
    v.frame (0.0);
    auto& panel = v.getPanel();
    panel.showPage (1);
    rig.frames (2);

    // The view and its panel together, as the editor paints them.
    const auto paintAt = [&] (float scale)
    {
        auto total = 0.0;
        for (auto* c : std::initializer_list<juce::Component*> { &v, &panel })
        {
            juce::Image image (juce::Image::ARGB, juce::roundToInt ((float) c->getWidth() * scale), juce::roundToInt ((float) c->getHeight() * scale), true);
            juce::Graphics g (image);
            g.addTransform (juce::AffineTransform::scale (scale));
            const auto start = juce::Time::getMillisecondCounterHiRes();
            c->paintEntireComponent (g, false);
            total += juce::Time::getMillisecondCounterHiRes() - start;
        }
        return total;
    };
    const auto cold1 = paintAt (1.0f);
    auto warm1 = 0.0;
    for (int i = 0; i < 10; ++i)
        warm1 += paintAt (1.0f) / 10.0;
    const auto cold2 = paintAt (2.0f);
    auto warm2 = 0.0;
    for (int i = 0; i < 10; ++i)
        warm2 += paintAt (2.0f) / 10.0;
    const auto renders = panel.getEnvelope (1).getGraph().renderCount();
    paintAt (2.0f);
    check (panel.getEnvelope (1).getGraph().renderCount() == renders, "a warm repaint draws the envelope from its cache");

    // The view's frame work with the phrase playing: the rows compare, the panel's page compares.
    auto frameMs = 0.0;
    for (int i = 0; i < 600; ++i)
    {
        rig.audio (1.0 / 60.0);
        const auto start = juce::Time::getMillisecondCounterHiRes();
        v.frame (1.0 / 60.0);
        frameMs += juce::Time::getMillisecondCounterHiRes() - start;
    }
    frameMs /= 600.0;
    double loads[3] { -1.0, -1.0, -1.0 };
#if defined(__unix__) || defined(__APPLE__)
    getloadavg (loads, 3);
#endif
    std::printf ("  Mod: frame %.4f ms; full repaint (view and panel) cold %.2f ms, warm %.2f ms at 1x; cold %.2f ms, warm %.2f ms at 2x; "
                 "load average %.2f%s\n",
                 frameMs, cold1, warm1, cold2, warm2, loads[0], loads[0] > 2.0 ? " (void: above 2)" : "");
    check (frameMs < 0.5, "a frame of the Mod view costs under half a millisecond");
}

//==============================================================================
void checkPointers (Rig& rig)
{
    std::printf ("Mod: one pointer at a time on an envelope\n");
    using Handle = EnvelopeEditor::Handle;
    auto& m = rig.model();
    auto& history = rig.processor().getUndoManager();
    auto& panel = openMod (rig).getPanel();

    panel.showPage (1);
    rig.frames (2);
    auto& graph = panel.getEnvelope (1).getGraph();
    const auto attack = [&m] { return (double) m.instrument().voice.env[1].attack; };
    checkOnePointer (rig, { graph, graph.handlePosition (Handle::attack), { 6.0f, 0.0f }, attack, nullptr }, "Env 2's attack");

    // Shift in mid-drag moves nothing by itself, and past the range's end the handle moves as soon as the pointer turns back.
    const juce::ModifierKeys shift (juce::ModifierKeys::shiftModifier);
    const auto from = graph.handlePosition (Handle::attack);
    const auto to = [&] (float dx, juce::ModifierKeys mods)
    {
        graph.mouseDrag (myzel::testing::makeEvent (graph, from.translated (dx, 0.0f), mods, 1, true));
        return attack();
    };
    const auto same = [] (double a, double b) { return std::abs (a - b) < 1.0e-4 * std::max (std::abs (a), 1.0e-3); };
    graph.mouseDown (myzel::testing::makeEvent (graph, from, {}));
    const auto plain = to (40.0f, {}), pressed = to (40.0f, shift), fine = to (60.0f, shift), let = to (60.0f, {}), on = to (70.0f, {});
    check (same (pressed, plain) && same (let, fine), "pressing Shift in mid-drag and letting go move nothing (" + juce::String (plain, 4) + " to "
                                                          + juce::String (pressed, 4) + ", " + juce::String (fine, 4) + " to " + juce::String (let, 4) + " s)");
    check (fine > plain && on > let, "and the handle goes on either way");
    const auto end = to (-900.0f, {}), there = to (-900.0f, shift), back = to (-840.0f, shift);
    check (same (end, there) && back > end, "Shift pressed past the range's end, the handle moves as the pointer turns back (" + juce::String (end, 4) + " to "
                                                + juce::String (back, 4) + " s)");
    graph.mouseUp (myzel::testing::makeEvent (graph, from, {}, 1, true));
    settle (rig);
    history.clearUndoHistory();

    // Env 1's handles are host parameters: an editor closed in mid-drag ends their gestures.
    AgateProcessor p;
    myzel::testing::resetParams (p.getPresets());
    p.prepareToPlay (48000.0, 512);
    check (loadTestInstrument (p), "the test instrument loads");
    for (const auto handle : { Handle::attack, Handle::decay })
    {
        myzel::testing::GestureRecorder gestures;
        auto& parameter = *p.getState().getParameter (handle == Handle::attack ? params::ampAttack : params::ampSustain);
        parameter.addListener (&gestures);
        {
            AgateEditor editor (p);
            editor.stopVBlankClock();
            editor.addToDesktop (0);
            editor.setVisible (true);
            editor.animateFrame (0.0);
            editor.getModel().setView (engine::UiView::mod);
            editor.animateFrame (0.1);
            auto& env1Panel = mod::modView (editor).getPanel();
            env1Panel.showPage (0);
            editor.animateFrame (0.2);
            auto& env1 = env1Panel.getEnvelope (0).getGraph();
            const auto at = env1.handlePosition (handle);
            env1.mouseDown (myzel::testing::makeEvent (env1, at, {}));
            env1.mouseDrag (myzel::testing::makeEvent (env1, at.translated (12.0f, 12.0f), {}, 1, true));
            editor.removeFromDesktop();
        }
        parameter.removeListener (&gestures);
        check (gestures.begins == 1 && gestures.ends == 1, juce::String (handle == Handle::attack ? "Env 1's attack" : "Env 1's decay and sustain")
                                                               + ", the editor closed in mid-drag: the gesture ends (" + juce::String (gestures.begins) + " begun, "
                                                               + juce::String (gestures.ends) + " ended)");
    }
}

const CheckRegistration modChecks { "mod", [] (Rig& rig)
{
    checkUnits (rig);
    checkReadOuts (rig);
    checkSlotEdits (rig);
    checkEnvelopes (rig);
    checkAddModulation (rig);
    checkCost (rig);
    checkThemes (rig);
    checkPointers (rig);
} };

} // namespace
