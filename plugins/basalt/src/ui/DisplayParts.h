#pragma once

#include "common/ui/PressOwner.h"
#include "common/ui/workbench/DrawCache.h"
#include "common/ui/workbench/Widgets.h"
#include "ui/BasaltController.h"
#include "ui/DisplayScales.h"

namespace basalt::ui
{

/**
    One parameter dragged on a display: nothing happens for the first 3 px (a click is no edit),
    then it is one gesture and one undo step; Shift moves a fifth as far, and pressing it or letting
    go moves nothing. One pointer at a time (PressOwner).
    A part that closes mid-drag ends the gesture.
*/
class DisplayDrag
{
public:
    explicit DisplayDrag (BasaltController& c) : controller (c) {}
    ~DisplayDrag() { end(); }

    /** False while another pointer holds a handle. */
    bool press (const juce::MouseEvent&, const char* parameterId);
    bool blocks (const juce::MouseEvent& e) const { return owner.blocks (e); }
    bool isFrom (const juce::MouseEvent& e) const { return owner.owns (e); }
    bool isPressed() const noexcept { return id != nullptr; }
    bool isEditing() const noexcept { return editing; }
    const char* parameter() const noexcept { return id; }

    /** The value the pointer asks for, in the parameter's own units. */
    void drag (const juce::MouseEvent&, float wanted);
    void end();
    void release (const juce::MouseEvent& e) { if (isFrom (e)) end(); }

private:
    BasaltController& controller;
    const char* id = nullptr;
    bool editing = false, fine = false;
    float valueFrom = 0.0f, wantedFrom = 0.0f;      // where Shift last changed: the value then, and what the pointer asked for
    myzel::ui::PressOwner owner;
};

/** Whether two settings give a model the same curve and ballistics. */
bool sameSettings (const dynamics::ModelParams&, const dynamics::ModelParams&);

/** The threshold's line across a part and, where there is room, its value in a chip. */
class ThresholdLine
{
public:
    void draw (juce::Graphics&, const Ruler&, float left, float right, float db, const juce::String& text, const Fonts&, bool withChip);

    /** Whether a point grabs the line or the chip, as last drawn. */
    bool grabs (juce::Point<float>) const noexcept;
    float y() const noexcept { return lineY; }
    juce::Rectangle<float> chipArea() const noexcept { return chip; }

    static constexpr float grab = 5.0f;

private:
    float lineY = -1000.0f;
    juce::Rectangle<float> chip;
    ChipCache chips;
    DashCache dash;
};

/** The ruler's figures at the right end of a part, on a backing of the canvas; `every` dB. */
void drawRulerLabels (juce::Graphics&, ChipCache&, const Fonts&, const Ruler&, float right, int every);

/** "−18.0", with U+2212, to one decimal. */
juce::String figure (float db);

/** Part titles in tracked capitals. */
juce::Font capsFont (const Fonts&);

} // namespace basalt::ui
