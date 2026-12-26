#pragma once

#include "common/ui/Drawing.h"
#include "common/ui/PressOwner.h"
#include "common/ui/Tip.h"
#include "ui/PanelController.h"
#include "ui/Theme.h"

#include <array>
#include <optional>

namespace viridian::ui
{

/**
    The curve window: the response of the EQ (the sum, and each working slot faintly behind it) over
    the live spectrum. On the panel it is a glass window to look at; in the studio view it is flat
    and its nodes are dragged: sideways for the frequency, up and down for the gain, the wheel for Q.

    A node lands where the model can go: on a switch's positions, inside a control's range, at a
    filter's Off past the end of its range. One drag is one undo step. The band cards are the nodes'
    keyboard and screen-reader equivalent.
*/
class CurveDisplay final : public juce::Component,
                           public juce::SettableTooltipClient,
                           private juce::Timer
{
public:
    enum class Look
    {
        glass,
        card
    };

    CurveDisplay (PanelController& controller, Look look);
    ~CurveDisplay() override;

    /** One frame: follows the curve, the analyser and the settings, and repaints when something moved. */
    void tick (float dtSeconds, bool curveChanged);

    /** The slot under the mouse or being dragged. */
    std::optional<Slot> getActiveSlot() const noexcept;
    std::function<void()> onActiveSlotChanged;

    // Tests and the snapshot tool.
    /** A slot's node (local); none where the model has no such slot. */
    std::optional<juce::Point<float>> getNodePosition (Slot) const;
    float getRangeDb() const noexcept { return rangeDb; }
    juce::String getReadout() const;
    void setHoverForSnapshot (juce::Point<float> position);

    void paint (juce::Graphics& g) override;
    void resized() override;
    bool hitTest (int x, int y) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    static constexpr float bezelWidth = 8.0f;

private:
    bool isGlass() const noexcept { return look == Look::glass; }
    bool isEditable() const noexcept { return look == Look::card; }

    juce::Rectangle<float> screenArea() const;
    juce::Rectangle<float> plotArea() const;
    float xFor (float hz) const noexcept;
    float hzFor (float x) const noexcept;
    float yFor (float db) const noexcept;
    float dbFor (float y) const noexcept;
    float chooseRange() const noexcept;
    float curveStrength() const noexcept { return shownBypass || ! shownEqIn ? 0.35f : 1.0f; }

    void timerCallback() override;
    void updateDescription();
    void setHover (std::optional<juce::Point<float>> position);
    std::optional<Slot> nodeAt (juce::Point<float>) const;

    juce::Path pathFor (const CurveModel::Curve&, bool closed) const;
    juce::Path spectrumPath (const CurveModel::Curve&, bool closed) const;

    void renderBezel (juce::Graphics&) const;
    void renderScreen (juce::Graphics&) const;
    void renderGlass (juce::Graphics&) const;
    void drawNodes (juce::Graphics&) const;
    void drawTexts (juce::Graphics&) const;

    /** A new undo step; each control's host gesture opens when the edit first moves it. */
    void beginEdit();
    void endEdit();
    void endDrag();
    void setPosition (Control, float position);
    float positionNow (Control) const;

    struct Drag
    {
        Slot slot = Slot::low;
        juce::Point<float> last;
        float hz = 1000.0f;             // where the node would be without detents, beyond the window too
        bool wasOff = false;            // a filter dragged in from the window's edge
        float gain = 0.0f;              // dB, or the knob position on a 0 ... 10 dial
        bool gainIsDb = true;
        bool movesFrequency = true, movesGain = true;
        bool fine = false;
        bool catches = true, caught = false;    // 0 dB holds the gain; after a change of Shift only once it has left it
    };

    PanelController& controller;
    const Look look;
    juce::SharedResourcePointer<Fonts> fonts;

    std::array<std::unique_ptr<juce::ParameterAttachment>, (size_t) numControls> attachments;
    std::vector<Control> openGestures;
    std::optional<Drag> drag;
    myzel::ui::PressOwner press;
    std::optional<Slot> wheelSlot;
    juce::Point<float> wheelAt;
    std::optional<juce::Point<float>> hover;
    std::optional<Slot> shownActive;

    float rangeDb = 18.0f;
    bool rangeIsStale = false;      // a drag held it
    Meanings shownMeanings;
    bool shownBypass = false, shownEqIn = true;
    StereoMode shownStereo = StereoMode::stereo;
    PanelController::AnalyserMode shownMode = PanelController::AnalyserMode::post;

    drawing::CachedLayer bezelLayer, screenLayer, glassLayer;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CurveDisplay)
};

} // namespace viridian::ui
