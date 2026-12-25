#pragma once

#include "dsp/dynamics/Model.h"
#include "ui/DisplayModel.h"
#include "ui/DisplayParts.h"

#include <memory>
#include <vector>

namespace basalt::ui
{

/**
    The transfer curve (PLAN.md, UI): input level across, output level up on the display's ruler,
    from the plugin's own model at the settings now, so a feedback model's capped ratio and
    Vari-mu's rising one are what they are. The threshold's line runs in from the timeline to its
    point on the curve. Draggable: that point (Threshold), the curve's far end (Ratio), the knee's
    two ends, and for Upward its Floor. The dot is the level now with a short trail.
*/
class CurveView final : public juce::Component
{
public:
    enum class Handle
    {
        none,
        threshold,
        ratio,
        kneeLow,
        kneeHigh,
        floor
    };

    CurveView (BasaltController&, DisplayModel&);
    ~CurveView() override;

    void update (double dt);

    void paint (juce::Graphics&) override;
    void resized() override { curveValid = false; }
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

    Ruler ruler() const { return Ruler::forHeight ((float) getHeight()); }
    float xOf (float inDb) const noexcept;
    float dbAtX (float x) const noexcept;

    /** The output level the curve shows for an input level. */
    float outputFor (float inDb) const;

    juce::Point<float> positionOf (Handle) const;
    bool isShown (Handle) const;
    Handle handleAt (juce::Point<float>) const;

    std::uint32_t frameRepaints() const noexcept { return repaintsAsked; }
    juce::Rectangle<int> askedArea() const noexcept { return asked; }    // what the last frame's repaint covers

    static constexpr float side = 12.0f, grab = 9.0f, ratioTravel = 200.0f;    // px of drag over all of Ratio, as a knob's

private:
    struct Shown
    {
        int engine = -1, model = -1;
        dynamics::ModelParams params;
        bool bypassed = false;
        ThemeName theme = ThemeName::dark;
    };

    /** The settings changed since the curve was worked out. */
    bool follow();
    void paintStatic (juce::Graphics&);
    void paintHandles (juce::Graphics&);
    void redraw();
    juce::Rectangle<float> dotsArea() const;
    static const char* parameterOf (Handle) noexcept;
    float ratioInput() const;           // the input level the ratio's handle sits at

    /** The Ratio whose curve passes the handle at this output level: the model's own curve, knee and Range included. */
    float ratioFor (float outDb) const;

    /** Whether more Ratio somewhere means less reduction at the handle (FET raises its threshold with it): then no output level names one Ratio. */
    bool ratioFolds() const;

    BasaltController& controller;
    DisplayModel& model;
    juce::SharedResourcePointer<Fonts> fonts;

    std::unique_ptr<dynamics::DynamicsModel> engine;
    Shown shown;
    bool curveValid = false;
    juce::Image cached;
    float cachedScale = 0.0f;
    juce::Rectangle<float> shownDots;
    juce::Rectangle<int> asked;

    ChipCache labels;
    DisplayDrag edit;
    Handle hovered = Handle::none, dragged = Handle::none;
    juce::Point<float> grabOffset;
    bool ratioByTravel = false;         // this drag moves Ratio's own travel, not the point under the pointer
    float ratioFrom = 0.0f;             // its position where the drag began, 0 ... 1
    float bend = 0.0f;                  // where the curve shown bends: VCA and FET move their threshold with Ratio
    bool helpShown = false;
    double sinceDots = 1.0;
    std::uint32_t repaintsAsked = 0;
};

} // namespace basalt::ui
