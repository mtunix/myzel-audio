#include "SelfTest.h"

#include "common/testing/EditorSelfTest.h"

#include "plugin/PluginProcessor.h"
#include "ui/FactoryPresets.h"
#include "ui/SlotFace.h"
#include "ui/Texts.h"
#include "ui/UiState.h"
#include "ui/ViridianEditor.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace
{
using namespace myzel::testing;
using namespace viridian;
using myzel::ui::tipOf;

void frames (ViridianEditor& editor, int count)
{
    for (int i = 0; i < count; ++i)
        editor.animateFrame ((double) i / 60.0);
}

void setModel (ViridianProcessor& p, Model m, bool alt = false)
{
    setParam (p, params::model, (float) m);
    setParam (p, params::alt, alt ? 1.0f : 0.0f);
}

float positionOfControl (ViridianProcessor& p, Control c) { return p.getState().getParameter (params::controlId (c))->getValue(); }

/** WCAG contrast of two opaque colours. */
float contrast (juce::Colour a, juce::Colour b)
{
    auto luminance = [] (juce::Colour c)
    {
        auto linear = [] (float v) { return v <= 0.03928f ? v / 12.92f : std::pow ((v + 0.055f) / 1.055f, 2.4f); };
        return 0.2126f * linear (c.getFloatRed()) + 0.7152f * linear (c.getFloatGreen()) + 0.0722f * linear (c.getFloatBlue());
    };
    const auto x = luminance (a), y = luminance (b);
    return (std::max (x, y) + 0.05f) / (std::min (x, y) + 0.05f);
}

void dragNode (ui::CurveDisplay& graph, juce::Point<float> from, juce::Point<float> by)
{
    graph.mouseDown (makeEvent (graph, from, juce::ModifierKeys::leftButtonModifier));
    graph.mouseDrag (makeEvent (graph, from + by * 0.5f, juce::ModifierKeys::leftButtonModifier));
    graph.mouseDrag (makeEvent (graph, from + by, juce::ModifierKeys::leftButtonModifier));
    graph.mouseUp (makeEvent (graph, from + by, {}));
}

// The studio view closed or switched away from in mid-drag ends the drag's gesture.
void checkGoneMidDrag (ViridianProcessor& processor)
{
    std::printf ("Curve gone in mid-drag\n");
    resetParams (processor);
    auto& gain = *processor.getState().getParameter (params::lmGain);

    for (const auto switched : { false, true })
    {
        GestureRecorder r;
        gain.addListener (&r);
        {
            ViridianEditor editor (processor);
            editor.setView (ui::ViewMode::studio);
            frames (editor, 8);
            auto& graph = editor.getStudioPanel().getGraph();
            const auto from = *graph.getNodePosition (Slot::lowMid);
            graph.mouseDown (makeEvent (graph, from, juce::ModifierKeys::leftButtonModifier));
            graph.mouseDrag (makeEvent (graph, from + juce::Point<float> (0.0f, -20.0f), juce::ModifierKeys::leftButtonModifier));
            if (switched)
                editor.setView (ui::ViewMode::panel);
        }
        gain.removeListener (&r);
        check (r.begins == 1 && r.ends == 1, switched ? "the view switched in mid-drag: the gesture ends" : "the editor closed in mid-drag: the gesture ends");
    }
    resetParams (processor);
}
}

int runUiSelfTest (const ScratchSession& scratch)
{
    failures = 0;
    ViridianProcessor processor;
    auto editor = std::make_unique<ViridianEditor> (processor);
    editor->setVisible (true);
    auto& panel = editor->getMainPanel();
    auto& undo = processor.getUndoManager();

    std::printf ("Colours\n");
    {
        const auto& pal = ui::Theme::palette();
        check (contrast (pal.legend, pal.panelTop) >= 7.0f, "legends reach 7:1 on the lightest part of the panel");
        check (contrast (pal.legendDim, pal.panelTop) >= 4.5f, "dim legends reach 4.5:1");
        check (contrast (pal.focus, pal.panelTop) >= 3.0f, "the focus ring reaches 3:1");
        check (contrast (juce::Colours::white, ui::Theme::studio().accentDeep) >= 4.5f, "white on a lit chip reaches 4.5:1");
        check (contrast (ui::Theme::studio().textDim, ui::Theme::studio().card) >= 4.5f, "the studio's dim text reaches 4.5:1");
        check (std::abs (pal.caution.getHue() - pal.accent.getHue()) > 0.07f, "Bypass's caution is clearly not the accent");
    }

    std::printf ("Knobs\n");
    {
        auto& drive = *panel.findKnob (params::drive);
        GestureRecorder rec;
        processor.getState().getParameter (params::drive)->addListener (&rec);
        drag (drive, -60.0f);
        check (valueOf (processor, params::drive) > 5.0f, "dragging up raises Drive");
        check (rec.begins == 1 && rec.ends == 1, "one host gesture for the drag");
        undo.undo();
        check (std::abs (valueOf (processor, params::drive)) < 0.01f, "and one undo step");
        processor.getState().getParameter (params::drive)->removeListener (&rec);
    }

    std::printf ("Auto Gain\n");
    {
        auto& key = panel.getAutoGainKey();
        check (key.getToggleState(), "Auto Gain is lit by default");
        key.triggerClick();
        frames (*editor, 2);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
        check (valueOf (processor, params::autoGain) < 0.5f && ! key.getToggleState(), "a click lets Drive get louder");
        undo.undo();
        check (valueOf (processor, params::autoGain) > 0.5f && key.getToggleState(), "and undo brings it back");
    }

    std::printf ("Models relabel the panel\n");
    {
        std::vector<float> before;
        for (int i = 0; i < numControls; ++i)
        {
            const auto c = static_cast<Control> (i);
            setParam (processor, params::controlId (c), c == Control::lowShape || c == Control::highShape ? 1.0f : 0.31f + 0.02f * (float) i);
            before.push_back (positionOfControl (processor, c));
        }

        for (const auto& m : modelInfos())
            for (const auto alt : { false, true })
            {
                panel.getModelKey (m.model).onClick();
                setParam (processor, params::alt, alt ? 1.0f : 0.0f);
                frames (*editor, 2);
                auto right = true;
                for (int i = 0; i < numControls; ++i)
                {
                    const auto c = static_cast<Control> (i);
                    const auto& table = controlInfo (m.model, alt, c);
                    const auto unused = ui::slotface::isUnused (table);
                    if (c == Control::lowShape || c == Control::highShape)
                    {
                        right = right && panel.getShapeKey (slotOf (c)).isEnabled() == ! unused;
                        continue;
                    }
                    auto& k = *panel.findKnob (params::controlId (c));
                    right = right && k.isEnabled() == ! unused && k.getStyle().title == ui::slotface::legend (m.model, alt, c)
                            && k.getValueText() == params::controlText (m.model, alt, c, k.getNormalisedValue())
                            && k.getStyle().steps == (table.kind == Kind::stepped ? numPositions (table) : 0)
                            && tipOf (k).tag == m.name;
                }
                check (right, (juce::String (m.name) + (alt ? ", Alt" : "") + ": legends, positions, read-outs and tips are the model's").toRawUTF8());
                check (panel.getAltKey().isEnabled() == m.alt.active, "the Alt key works where the model has one");
            }

        auto unmoved = true;
        for (int i = 0; i < numControls; ++i)
            unmoved = unmoved && positionOfControl (processor, static_cast<Control> (i)) == before[(size_t) i];
        check (unmoved, "no model change moves a knob");
    }

    std::printf ("Printed scales\n");
    {
        auto inOrder = true, inRange = true;
        for (const auto& m : modelInfos())
            for (const auto alt : { false, true })
                for (int i = 0; i < numControls; ++i)
                {
                    const auto style = ui::slotface::knobStyle (m.model, alt, static_cast<Control> (i));
                    for (size_t k = 0; k < style.marks.size(); ++k)
                    {
                        inRange = inRange && style.marks[k].position >= 0.0f && style.marks[k].position <= 1.0f;
                        inOrder = inOrder && (k == 0 || style.marks[k].position - style.marks[k - 1].position > 0.09f);
                    }
                }
        check (inOrder && inRange, "every scale's marks run upwards and keep clear of each other");
    }

    std::printf ("Double-click and Delete\n");
    {
        resetParams (processor);
        setModel (processor, Model::passive);
        frames (*editor, 2);
        auto& boost = *panel.findKnob (params::lowGain);
        const auto c = boost.getLocalBounds().toFloat().getCentre();
        setParam (processor, params::lowGain, 0.7f);
        boost.mouseDoubleClick (makeEvent (boost, c, {}, 2));
        check (positionOfControl (processor, Control::lowGain) == 0.0f, "Passive's Boost returns to 0");
        setModel (processor, Model::console);
        frames (*editor, 2);
        setParam (processor, params::lowGain, 0.7f);
        boost.mouseDoubleClick (makeEvent (boost, c, {}, 2));
        check (positionOfControl (processor, Control::lowGain) == 0.5f, "Console's gain returns to 0 dB");
    }

    std::printf ("Curve window\n");
    {
        resetParams (processor);
        setModel (processor, Model::mastering);
        frames (*editor, 8);
        auto& window = panel.getCurveDisplay();
        check (window.getDescription().contains ("flat") && window.getRangeDb() == 18.0f, "flat is announced as flat");
        setParam (processor, params::lmGain, 0.9f);
        frames (*editor, 8);
        check (window.getDescription().contains ("low-mid +12.0 dB at"), "a working band is announced with its gain and frequency");
        const auto at = window.getNodePosition (Slot::lowMid);
        check (at.has_value(), "the window knows where the band is");
        window.mouseDown (makeEvent (window, *at, juce::ModifierKeys::leftButtonModifier));
        window.mouseDrag (makeEvent (window, *at + juce::Point<float> (40.0f, 40.0f), juce::ModifierKeys::leftButtonModifier));
        check (std::abs (positionOfControl (processor, Control::lmGain) - 0.9f) < 1.0e-6f, "the panel's window is to look at: a drag edits nothing");
        setParam (processor, params::hmGain, 1.0f);
        setParam (processor, params::lmGain, 1.0f);
        setParam (processor, params::lmFreq, positionOf (controlInfo (Model::mastering, false, Control::lmFreq), 1000.0f));
        setParam (processor, params::hmFreq, positionOf (controlInfo (Model::mastering, false, Control::hmFreq), 1000.0f));
        frames (*editor, 8);
        check (window.getRangeDb() > 18.0f, "a tall curve widens the scale");
    }

    std::printf ("Analyser\n");
    {
        constexpr int block = 512;
        processor.setRateAndBufferSizeDetails (48000.0, block);
        processor.prepareToPlay (48000.0, block);
        juce::AudioBuffer<float> buffer (2, block);
        juce::MidiBuffer midi;
        for (int n = 0; n < 40; ++n)
        {
            for (int i = 0; i < block; ++i)
                for (int ch = 0; ch < 2; ++ch)
                    buffer.setSample (ch, i, 0.25f * std::sin (0.1309f * (float) (n * block + i)));     // 1 kHz
            processor.processBlock (buffer, midi);
        }
        frames (*editor, 14);
        const auto& post = editor->getController().getAnalyser().get (AnalyserFeed::post);
        const auto top = std::max_element (post.begin(), post.end());
        check (*top > -18.0f && std::abs (ui::CurveModel::frequencyAt ((int) (top - post.begin())) - 1000.0f) < 40.0f,
               "a tone played through the plugin stands in the window at its frequency");
        // More than a quarter of a second without samples: a stopped transport.
        frames (*editor, 600);
        check (*std::max_element (post.begin(), post.end()) < -100.0f, "and falls away when the sound stops");
    }

    std::printf ("Advanced deck\n");
    {
        const auto height = editor->getHeight();
        panel.getAdvancedTab().onClick();
        check (panel.isAdvancedOpen() && editor->getHeight() > height, "the deck opens below the panel and the editor grows");
        using Mode = ui::PanelController::AnalyserMode;
        panel.getDrawer().getModeKey (Mode::prePost).onClick();
        panel.getDrawer().getSpeedKey (ui::AnalyserSpeed::fast).onClick();
        check (editor->getController().getAnalyserMode() == Mode::prePost && (int) processor.getUiState().getProperty (ui::uistate::analyserSpeed) == 2,
               "the analyser's keys store its mode and speed in the session");
        check (! undo.canUndo() || editor->getController().getAnalyserMode() == Mode::prePost, "outside the undo history");
        check (panel.findKnob (params::tolerance) != nullptr && panel.findKnob (params::noise) != nullptr, "Tolerance and Noise are on it");
        panel.getAdvancedTab().onClick();
        check (! panel.isAdvancedOpen() && editor->getHeight() == height, "and closes again");
    }

    std::printf ("Studio view\n");
    {
        resetParams (processor);
        editor->setView (ui::ViewMode::studio);
        auto& studio = editor->getStudioPanel();
        auto& graph = studio.getGraph();

        auto all = true;
        for (const auto& id : params::soundParameterIds())
            all = all && (studio.findSlider (id) != nullptr || id == params::model || id == params::alt || id == params::eqIn || id == params::autoGain
                          || id == params::stereo || id == params::lowShape || id == params::highShape);
        check (all, "every sound parameter has a control");

        studio.getModelRow (Model::mastering).onClick();
        frames (*editor, 8);
        check (juce::roundToInt (valueOf (processor, params::model)) == (int) Model::mastering, "a model row selects the model");

        // A node moves both of its parameters, as one step.
        const auto freq = positionOfControl (processor, Control::lmFreq), gain = positionOfControl (processor, Control::lmGain);
        GestureRecorder onFreq, onGain;
        processor.getState().getParameter (params::lmFreq)->addListener (&onFreq);
        processor.getState().getParameter (params::lmGain)->addListener (&onGain);
        dragNode (graph, *graph.getNodePosition (Slot::lowMid), { 60.0f, -50.0f });
        check (positionOfControl (processor, Control::lmFreq) > freq && positionOfControl (processor, Control::lmGain) > gain, "dragging a node right and up raises its frequency and gain");
        check (onFreq.begins == 1 && onFreq.ends == 1 && onGain.begins == 1 && onGain.ends == 1, "one host gesture for each");
        undo.undo();
        check (positionOfControl (processor, Control::lmFreq) == freq && positionOfControl (processor, Control::lmGain) == gain, "and one undo takes both back");
        processor.getState().getParameter (params::lmFreq)->removeListener (&onFreq);
        processor.getState().getParameter (params::lmGain)->removeListener (&onGain);
        frames (*editor, 8);

        const auto before = *graph.getNodePosition (Slot::lowMid);
        dragNode (graph, before, { 60.0f, -50.0f });
        frames (*editor, 8);
        check (graph.getNodePosition (Slot::lowMid)->getDistanceFrom (before + juce::Point<float> (60.0f, -50.0f)) < 1.5f, "the node stays under the mouse");

        // A filter comes in from the edge, and leaves over it.
        dragNode (graph, *graph.getNodePosition (Slot::hpf), { 120.0f, 0.0f });
        check (params::controlText (Model::mastering, false, Control::hpfFreq, positionOfControl (processor, Control::hpfFreq)) != "Off", "dragging the high-pass in switches it on");
        frames (*editor, 8);
        dragNode (graph, *graph.getNodePosition (Slot::hpf), { -400.0f, 0.0f });
        check (params::controlText (Model::mastering, false, Control::hpfFreq, positionOfControl (processor, Control::hpfFreq)) == "Off", "dragging it out switches it off");

        graph.mouseDoubleClick (makeEvent (graph, *graph.getNodePosition (Slot::lowMid), juce::ModifierKeys::leftButtonModifier, 2));
        check (positionOfControl (processor, Control::lmGain) == 0.5f, "a double-click takes the band out");

        // Only what an edit moves is touched: a host in touch or latch mode writes over the rest.
        {
            GestureRecorder onQ, onGain2;
            processor.getState().getParameter (params::lmQ)->addListener (&onQ);
            processor.getState().getParameter (params::lmGain)->addListener (&onGain2);
            dragNode (graph, *graph.getNodePosition (Slot::lowMid), { 30.0f, 0.0f });
            check (onQ.begins == 0 && onGain2.begins == 0, "a sideways drag opens no gesture on gain and Q");
            processor.getState().getParameter (params::lmQ)->removeListener (&onQ);
            processor.getState().getParameter (params::lmGain)->removeListener (&onGain2);
        }

        // Mastering's low-pass reaches beyond the window: a touch leaves it, a push past its end takes it out.
        const auto& lpf = controlInfo (Model::mastering, false, Control::lpfFreq);
        const auto lpfText = [&] { return params::controlText (Model::mastering, false, Control::lpfFreq, positionOfControl (processor, Control::lpfFreq)); };
        setParam (processor, params::lpfFreq, positionOf (lpf, 35000.0f));
        frames (*editor, 8);
        dragNode (graph, *graph.getNodePosition (Slot::lpf), { 0.0f, 12.0f });
        check (std::abs (positionOfControl (processor, Control::lpfFreq) - positionOf (lpf, 35000.0f)) < 1.0e-6f, "a low-pass above the window keeps its frequency when its node is touched");
        dragNode (graph, *graph.getNodePosition (Slot::lpf), { -2.0f, 0.0f });
        check (lpfText() != "Off", "and stays in when the node moves a little");
        dragNode (graph, *graph.getNodePosition (Slot::lpf), { 300.0f, 0.0f });
        check (lpfText() == "Off", "a push past its end switches it off");
        frames (*editor, 8);
        dragNode (graph, *graph.getNodePosition (Slot::lpf), { 1.0f, 0.0f });
        check (lpfText() == "Off", "a touch at the edge does not switch it in");

        // The scale waits for the drag to end.
        resetParams (processor);
        setModel (processor, Model::mastering);
        setParam (processor, params::lmGain, 1.0f);
        for (const auto* id : { params::lmFreq, params::hmFreq })
            setParam (processor, id, positionOf (controlInfo (Model::mastering, false, id == params::lmFreq ? Control::lmFreq : Control::hmFreq), 1000.0f));
        frames (*editor, 8);
        {
            const auto from = *graph.getNodePosition (Slot::highMid);
            graph.mouseDown (makeEvent (graph, from, juce::ModifierKeys::leftButtonModifier));
            const auto grabbed = graph.getActiveSlot();
            graph.mouseDrag (makeEvent (graph, from + juce::Point<float> (0.0f, -90.0f), juce::ModifierKeys::leftButtonModifier));
            frames (*editor, 8);
            check (grabbed == Slot::highMid && graph.getRangeDb() == 18.0f, "the scale holds still while a node moves");
            graph.mouseUp (makeEvent (graph, from + juce::Point<float> (0.0f, -90.0f), {}));
            frames (*editor, 8);
            check (graph.getRangeDb() > 18.0f, "and widens after it");
        }
        setParam (processor, params::lmGain, 0.0f);
        setParam (processor, params::hmGain, 0.0f);
        frames (*editor, 8);
        check (graph.getRangeDb() > 18.0f, "two deep cuts on one frequency widen it too");

        // The host changes the model under a drag: the old model's positions reach no knob.
        resetParams (processor);
        setModel (processor, Model::console);
        frames (*editor, 8);
        {
            const auto from = *graph.getNodePosition (Slot::highMid);
            graph.mouseDown (makeEvent (graph, from, juce::ModifierKeys::leftButtonModifier));
            setModel (processor, Model::inductor);
            frames (*editor, 8);
            graph.mouseDrag (makeEvent (graph, from + juce::Point<float> (30.0f, 30.0f), juce::ModifierKeys::leftButtonModifier));
            graph.mouseUp (makeEvent (graph, from + juce::Point<float> (30.0f, 30.0f), {}));
            check (positionOfControl (processor, Control::hmFreq) == 0.5f && positionOfControl (processor, Control::hmGain) == 0.5f, "a model change ends a drag");
        }

        // A dimmed control takes no mouse.
        {
            auto& dimmed = *studio.findSlider (params::hmFreq);
            const auto middle = dimmed.getLocalBounds().toFloat().getCentre();
            const juce::MouseWheelDetails notch { 0.0f, 0.2f, false, false, false };
            dimmed.mouseDown (makeEvent (dimmed, middle, juce::ModifierKeys::leftButtonModifier));
            dimmed.mouseDrag (makeEvent (dimmed, middle + juce::Point<float> (60.0f, 0.0f), juce::ModifierKeys::leftButtonModifier));
            dimmed.mouseUp (makeEvent (dimmed, middle + juce::Point<float> (60.0f, 0.0f), {}));
            dimmed.mouseWheelMove (makeEvent (dimmed, middle, {}), notch);
            check (positionOfControl (processor, Control::hmFreq) == 0.5f, "a dimmed slider does not answer the mouse");
            check (studio.findSlider (params::lowFreq)->getTitle() == "Low frequency", "a slider's accessible name says its band");
        }

        // One pointer at a time.
        resetParams (processor);
        setModel (processor, Model::console);
        frames (*editor, 8);
        checkOnePointer (graph, *processor.getState().getParameter (params::lmGain), *graph.getNodePosition (Slot::lowMid), { 0.0f, -4.0f }, "Curve's node");

        // Shift in mid-drag moves nothing by itself, not on the 0 dB catch either.
        {
            const auto from = *graph.getNodePosition (Slot::lowMid);
            const auto to = [&] (float dy, juce::ModifierKeys mods)
            {
                graph.mouseDrag (makeEvent (graph, from + juce::Point<float> (0.0f, dy), mods.withFlags (juce::ModifierKeys::leftButtonModifier)));
                return positionOfControl (processor, Control::lmGain);
            };
            const juce::ModifierKeys shift (juce::ModifierKeys::shiftModifier);
            graph.mouseDown (makeEvent (graph, from, juce::ModifierKeys::leftButtonModifier));
            const auto caught = to (-1.0f, {}), pressed = to (-1.0f, shift), fine = to (-2.0f, shift), let = to (-2.0f, {});
            check (caught == 0.5f && pressed == caught, "on the 0 dB catch, pressing Shift moves nothing");
            check (fine > pressed && let == fine, "nor does letting go of it");
            check (to (-20.0f, {}) > let && to (-2.0f, {}) == 0.5f, "and 0 dB catches again after that");
            graph.mouseUp (makeEvent (graph, from, {}));
        }
        // Pushed a little past its last frequency, not yet to Off, a filter moves as soon as the pointer turns back.
        resetParams (processor);
        setModel (processor, Model::mastering);
        setParam (processor, params::lpfFreq, positionOf (lpf, 12000.0f));
        frames (*editor, 8);
        {
            const auto from = *graph.getNodePosition (Slot::lpf);
            const auto last = positionOf (lpf, lpf.max);
            const auto to = [&] (float dx, juce::ModifierKeys mods)
            {
                graph.mouseDrag (makeEvent (graph, from + juce::Point<float> (dx, 0.0f), mods.withFlags (juce::ModifierKeys::leftButtonModifier)));
                return positionOfControl (processor, Control::lpfFreq);
            };
            const juce::ModifierKeys shift (juce::ModifierKeys::shiftModifier);
            graph.mouseDown (makeEvent (graph, from, juce::ModifierKeys::leftButtonModifier));
            auto dx = 0.0f;
            while (dx < 600.0f && ! juce::approximatelyEqual (to (dx, {}), last))
                dx += 1.0f;
            const auto past = to (dx + 6.0f, {}), pressed = to (dx + 6.0f, shift), back = to (dx - 14.0f, shift);
            check (juce::approximatelyEqual (past, last) && juce::approximatelyEqual (pressed, last) && back < last,
                   ("Shift pressed past the low-pass's end, it moves as the pointer turns back (" + juce::String (last, 4) + " to " + juce::String (back, 4) + ")").toRawUTF8());
            graph.mouseUp (makeEvent (graph, from, {}));
        }

        // On a switched model the node lands on the switch's positions.
        resetParams (processor);
        setModel (processor, Model::proportional);
        frames (*editor, 8);
        dragNode (graph, *graph.getNodePosition (Slot::lowMid), { 37.0f, -43.0f });
        const auto& steps = controlInfo (Model::proportional, false, Control::lmGain);
        const auto at = positionOfControl (processor, Control::lmGain);
        check (at > 0.5f && std::abs (at - snap (steps, at)) < 1.0e-6f, "a stepped model's node lands on its positions");

        // Passive's dials: up is more boost, down is more dip.
        setModel (processor, Model::passive);
        setParam (processor, params::lowGain, 0.0f);
        setParam (processor, params::lmGain, 0.0f);
        frames (*editor, 8);
        dragNode (graph, *graph.getNodePosition (Slot::lowMid), { 0.0f, 40.0f });
        check (positionOfControl (processor, Control::lmGain) > 0.1f, "pulling Passive's dip down deepens it");
        check (! graph.getNodePosition (Slot::hpf).has_value(), "a slot the model lacks has no node");

        // Low is two dials: a double-click zeroes both. The wheel keeps hold of a node it moves.
        setParam (processor, params::lowGain, 0.5f);
        setParam (processor, params::lowQ, 0.0f);
        frames (*editor, 8);
        {
            const auto grip = *graph.getNodePosition (Slot::low);
            for (int i = 0; i < 12; ++i)
            {
                graph.mouseWheelMove (makeEvent (graph, grip, {}), { 0.0f, 0.2f, false, false, false });
                frames (*editor, 2);
            }
            check (positionOfControl (processor, Control::lowQ) > 0.55f, "the wheel turns Atten all the way under a still mouse");
        }
        graph.mouseDoubleClick (makeEvent (graph, *graph.getNodePosition (Slot::low), juce::ModifierKeys::leftButtonModifier, 2));
        check (positionOfControl (processor, Control::lowGain) == 0.0f && positionOfControl (processor, Control::lowQ) == 0.0f, "a double-click takes Passive's Low out, Boost and Atten");
        frames (*editor, 8);

        // A click without a move changes nothing.
        undo.clearUndoHistory();
        const auto still = positionOfControl (processor, Control::lmGain);
        frames (*editor, 8);
        dragNode (graph, *graph.getNodePosition (Slot::lowMid), {});
        check (positionOfControl (processor, Control::lmGain) == still && ! undo.canUndo(), "a click on a node changes nothing");

        auto& slider = *studio.findSlider (params::lmFreq);
        check (slider.commitText ("3k") && slider.getValueText() == "3 kHz", "a typed value lands on the model's position");
        studio.getMeters().setLevelsForSnapshot ({ -12.0f, -6.0f });
        check (studio.getMeters().getReadoutText().startsWith ("In "), "the meters read out In and Out");

        // One sample that is no signal: the caption, the meters and the spectrum go on with the tone.
        {
            constexpr int block = 800;      // a frame at 48 kHz
            processor.setRateAndBufferSizeDetails (48000.0, block);
            processor.prepareToPlay (48000.0, block);
            juce::AudioBuffer<float> buffer (2, block);
            juce::MidiBuffer midi;
            int frame = 0;
            const auto play = [&] (int count, float first)
            {
                for (int n = 0; n < count; ++n, ++frame)
                {
                    for (int i = 0; i < block; ++i)
                        for (int ch = 0; ch < 2; ++ch)
                            buffer.setSample (ch, i, 0.25f * std::sin (0.1308997f * (float) i));     // 1 kHz, whole periods
                    if (n == 0)
                        buffer.setSample (0, 0, first);
                    processor.processBlock (buffer, midi);
                    editor->animateFrame ((double) frame / 60.0);
                }
            };
            auto& drive = *studio.findSlider (params::drive);
            play (480, 0.0f);
            const auto caption = drive.getCaption(), levels = studio.getMeters().getReadoutText();
            check (caption.contains ("dBu"), "Drive's caption tells the level in the circuit");
            for (const auto bad : { std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN(), 1.0e25f })
            {
                play (240, bad);
                const auto& post = editor->getController().getAnalyser().get (AnalyserFeed::post);
                check (drive.getCaption() == caption && studio.getMeters().getReadoutText() == levels && *std::max_element (post.begin(), post.end()) < 0.0f,
                       ("four seconds after a sample of " + juce::String (bad) + ": " + drive.getCaption() + ", " + studio.getMeters().getReadoutText()).toRawUTF8());
            }
        }
        editor->setView (ui::ViewMode::panel);
        {
            resetParams (processor);
            setModel (processor, Model::inductor);
            frames (*editor, 8);
            auto& knob = *editor->getMainPanel().findKnob (params::hmFreq);
            const auto centre = knob.getLocalBounds().toFloat().getCentre();
            knob.mouseDown (makeEvent (knob, centre, juce::ModifierKeys::leftButtonModifier));
            knob.mouseDrag (makeEvent (knob, centre + juce::Point<float> (0.0f, -60.0f), juce::ModifierKeys::leftButtonModifier));
            knob.mouseUp (makeEvent (knob, centre + juce::Point<float> (0.0f, -60.0f), {}));
            knob.mouseWheelMove (makeEvent (knob, centre, {}), { 0.0f, 0.2f, false, false, false });
            check (positionOfControl (processor, Control::hmFreq) == 0.5f, "a dimmed knob does not answer the mouse");
        }
    }

    std::printf ("Presets\n");
    {
        auto& presets = processor.getPresets();
        auto flat = true;
        for (size_t i = 0; i < ui::factoryPresets().size(); ++i)
            if (juce::String (ui::factoryPresets()[i].name).startsWith ("Init"))
            {
                presets.load ((int) i);
                frames (*editor, 8);
                flat = flat && editor->getMainPanel().getCurveDisplay().getDescription().contains ("flat");
            }
        check (flat, "every Init preset is flat");
        check (! presets.canLockMix(), "there is no Mix to lock");
    }

    // The shared checks, all but the mix lock's: Viridian has no Mix.
    const EditorCheckSpec spec { .pluginName = "Viridian", .parameter = params::drive, .lockableIds = {},
                                 .setDeckOpen = [&] (bool open) { editor->getMainPanel().setAdvancedOpen (open); } };
    resetParams (processor);
    checkUserPresets (processor, *editor, scratch, spec);
    checkAbCompare (processor, *editor, spec);
    // Console has every key in use; one a model lacks is disabled and rightly ignores Space.
    setModel (processor, Model::console);
    frames (*editor, 2);
    checkLampKeys (*editor);
    resetParams (processor);
    frames (*editor, 2);
    checkPlainTooltipsInViews (*editor);
    checkTipManualInViews (*editor, spec);
    checkTwoViews (processor, *editor, spec);
    checkManualContrast();
    editor.reset();
    checkKeyboardInHost<ViridianProcessor, ViridianEditor> (processor);
    checkGoneMidDrag (processor);

    std::printf ("%s: %d failure(s)\n", failures == 0 ? "PASSED" : "FAILED", failures);
    return failures;
}
