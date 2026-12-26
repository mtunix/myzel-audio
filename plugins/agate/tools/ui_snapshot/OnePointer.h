#pragma once

#include "Registry.h"

#include "common/testing/EditorSelfTest.h"

/**
    One pointer at a time on Agate's displays (common/DESIGN.md): as the kit's checkOnePointer, but on what a display
    edits instead of a host parameter, with the undo history as the count of gestures.
*/
namespace agate::snapshot
{

struct PointerCheck
{
    juce::Component& display;
    juce::Point<float> from, step;          // `from` grabs the handle; each step changes the value, the same way, with room for four
    std::function<double()> read;           // the value the handle moves
    std::function<void()> settle;           // after a gesture: until the next press can find the handle
};

inline void checkOnePointer (Rig& rig, const PointerCheck& on, const juce::String& name)
{
    using myzel::testing::pointerAt;
    auto& c = on.display;
    auto& model = rig.model();
    auto& history = rig.processor().getUndoManager();
    const auto from = on.from, step = on.step;
    const auto mouse = juce::Desktop::getInstance().getMainMouseSource(), finger = myzel::testing::secondPointer();
    const auto settle = [&]
    {
        // An edit applies once the host has placed its samples.
        auto& host = rig.processor().getInstrumentHost();
        for (int i = 0; i < 2000 && ! host.isSettled(); ++i)
        {
            host.service();
            juce::Thread::sleep (1);
        }
        Rig::pump (10);
        if (on.settle != nullptr)
            on.settle();
        rig.frames (2);
    };
    const auto steps = [&] { return history.getUndoDescriptions().size(); };
    const auto figures = [&] (double a, double b)
    {
        return " (" + juce::String (a, 3) + ", " + juce::String (b, 3) + "; " + juce::String (steps()) + " undo steps)";
    };
    const auto same = [] (double a, double b) { return std::abs (a - b) < 1.0e-9; };

    check (finger != mouse, name + ": there is a second pointer to test with");
    settle();
    history.clearUndoHistory();
    const auto original = on.read();

    c.mouseDown (pointerAt (mouse, c, from, from, false));
    c.mouseDrag (pointerAt (mouse, c, from, from + step, true));
    const auto held = on.read();
    myzel::testing::pointerDrag (finger, c, from + step, from - step * 2.0f);
    check (! same (held, original) && same (on.read(), held) && steps() == 0, name + ": a second finger changes nothing" + figures (held, on.read()));

    for (const auto clicks : { 1, 2 })
    {
        c.mouseDown (pointerAt (finger, c, from + step, from + step, false, clicks));
        c.mouseUp (pointerAt (finger, c, from + step, from + step, false, clicks));
    }
    c.mouseDoubleClick (pointerAt (finger, c, from + step, from + step, false, 2));
    check (same (on.read(), held) && steps() == 0, name + ": nor does its double tap" + figures (held, on.read()));

    c.mouseDrag (pointerAt (mouse, c, from, from + step * 2.0f, true));
    const auto further = on.read();
    c.mouseUp (pointerAt (mouse, c, from, from + step * 2.0f, true));
    Rig::pump (10);
    check ((further - held) * (held - original) > 0.0 && steps() == 1 && ! model.inGesture(), name + ": and the first goes on, one gesture" + figures (held, further));

    for (const auto& next : { mouse, finger })
    {
        while (history.canUndo())
            rig.editor().getController().undo();
        settle();
        history.clearUndoHistory();

        myzel::testing::pressAndLoseRelease ([&]
        {
            c.mouseDown (pointerAt (mouse, c, from, from, false));
            c.mouseDrag (pointerAt (mouse, c, from, from + step, true));
        });
        const auto left = on.read();
        myzel::testing::pointerDrag (next, c, from + step, from + step * 2.0f);
        Rig::pump (10);
        check ((on.read() - left) * (left - original) > 0.0 && steps() == 2 && ! model.inGesture(),
               name + ": a press whose release got lost blocks no later one, " + (next == mouse ? "the mouse's" : "a finger's") + figures (left, on.read()));
    }

    while (history.canUndo())
        rig.editor().getController().undo();
    settle();
    history.clearUndoHistory();
}

} // namespace agate::snapshot
