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

/** The Input knob's binding: a hand on the knob ends Learn first, so the two never share a gesture. */
class InputBinding final : public ValueBinding
{
public:
    explicit InputBinding (GalenaController&);

    HelpText help() const override { return binding.help(); }
    float position() const override { return binding.position(); }
    float defaultPosition() const override { return binding.defaultPosition(); }
    void begin() override;
    void setPosition (float travel) override { binding.setPosition (travel); }
    void end() override { binding.end(); }
    juce::String text() const override { return binding.text(); }
    juce::String shortText() const override { return binding.shortText(); }
    void setFromText (const juce::String&) override;
    float step() const override { return binding.step(); }
    juce::StringArray parameterIds() const override { return binding.parameterIds(); }

private:
    GalenaController& controller;
    ParameterBinding binding;
};

/**
    The control bar (PLAN.md, UI), left to right as the signal runs and the keyboard moves: Input (the small disc,
    its arc from 0 dB) with Learn beside it, Ceiling (the large disc), Mode, Auto Gain with the gain it adds under
    it, Output (the small disc, its arc from 0 dB), Delta with its caption. The cells spread across the bar, the
    discs and the other controls centred on one line.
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

    RingKnob& getInput() noexcept { return inputKnob; }
    ToolButton& getLearn() noexcept { return learn; }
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
    static constexpr float learnHeight = 24.0f, learnGap = 2.0f;     // Learn beside the Input knob's cell

private:
    GalenaController& controller;
    juce::SharedResourcePointer<Fonts> fonts;

    InputBinding inputBinding;
    ParameterBinding ceilingBinding, outputBinding;
    RingKnob inputKnob, ceilingKnob, outputKnob;
    ToolButton learn { "Learn", Icon::none, "Learn" };
    Segmented mode;
    LampButton autoGain { "Auto Gain" };
    ToolButton delta { "Delta", Icon::none, "Delta" };

    juce::Rectangle<float> autoGainReadout, modeCaption, deltaCaption;
    juce::String shownAutoGain;
    float shownAutoGainCeiling = 1.0f, shownAutoGainInput = 0.0f;     // what it was formatted for (no Ceiling is 1)
    bool shownAutoGainOn = true, compact = false;
};

} // namespace galena::ui
