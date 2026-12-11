#pragma once

#include "common/ui/workbench/Bindings.h"
#include "common/ui/workbench/Widgets.h"
#include "ui/GalenaController.h"

namespace galena::ui
{

/** A pill with a lamp and its name (Auto Gain): the lamp lit in the accent's ink while on. A toggle to assistive tech. */
class LampButton final : public HelpedButton
{
public:
    explicit LampButton (const juce::String& name);

    void setLit (bool lit) { if (getToggleState() != lit) setToggleState (lit, juce::dontSendNotification); }
    bool isLit() const noexcept { return getToggleState(); }
    int idealWidth() const;

    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

    static constexpr int height = 32;
    static constexpr float lamp = 8.0f;
};

/**
    The control bar (PLAN.md, UI), left to right as the keyboard moves through it: Ceiling (the large disc), Mode,
    Auto Gain with the gain it adds under it, Output (the small disc, its arc from 0 dB), Delta with its caption.
    The cells spread across the bar, the discs and the other controls centred on one line.
*/
class ControlBar final : public juce::Component
{
public:
    explicit ControlBar (GalenaController&);

    void update();
    void paint (juce::Graphics&) override;
    void resized() override;

    void setCompact (bool c);
    bool isCompact() const noexcept { return compact; }
    int preferredHeight() const noexcept { return compact ? 112 : 136; }

    RingKnob& getCeiling() noexcept { return ceilingKnob; }
    Segmented& getMode() noexcept { return mode; }
    LampButton& getAutoGain() noexcept { return autoGain; }
    RingKnob& getOutput() noexcept { return outputKnob; }
    ToolButton& getDelta() noexcept { return delta; }

    /** The read-out under Auto Gain and the captions, where they are drawn. */
    juce::Rectangle<float> autoGainReadoutArea() const noexcept { return autoGainReadout; }
    juce::Rectangle<float> modeCaptionArea() const noexcept { return modeCaption; }
    juce::Rectangle<float> deltaCaptionArea() const noexcept { return deltaCaption; }
    const juce::String& autoGainShown() const noexcept { return shownAutoGain; }

    /** Every control in the bar, in keyboard order. */
    std::vector<juce::Component*> controls();

    static constexpr const char* deltaCaptionText = "hear what's clipped";

private:
    GalenaController& controller;
    juce::SharedResourcePointer<Fonts> fonts;

    ParameterBinding ceilingBinding, outputBinding;
    RingKnob ceilingKnob, outputKnob;
    Segmented mode;
    LampButton autoGain { "Auto Gain" };
    ToolButton delta { "Delta", Icon::none, "Delta" };

    juce::Rectangle<float> autoGainReadout, modeCaption, deltaCaption;
    juce::String shownAutoGain;
    float shownAutoGainFor = 1.0f;     // the Ceiling it was formatted for (never a Ceiling: they run 0 … −24)
    bool shownAutoGainOn = true, compact = false;
};

} // namespace galena::ui
