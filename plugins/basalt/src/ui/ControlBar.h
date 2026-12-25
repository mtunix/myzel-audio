#pragma once

#include "common/ui/workbench/Bindings.h"
#include "ui/BasaltController.h"

namespace basalt::ui
{

/** More: opens the Advanced row above the bar. */
class MoreButton final : public HelpedButton
{
public:
    MoreButton();

    void setOpen (bool);
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

private:
    bool open = false;
};

/** The padlock beside Mix: while it is on, presets and A/B leave Mix as it is. */
class LockButton final : public HelpedButton
{
public:
    LockButton();

    void setLocked (bool);
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

    static constexpr int width = 18;

private:
    bool locked = false;
};

/**
    The control bar (PLAN.md, UI), two rows. Above, what the sound is made by: the model with the
    VCA's detector, and Character with Drive, its placement and the link. Below, the compressor as
    the signal meets it: Learn and Target, Threshold (the large disc), Ratio, Knee, Attack, Release
    with Auto, Range, Upward's Floor, Gain with Auto, Mix; at the right Listen and More. A control
    the model does not read stays editable, drawn quieter.
*/
class ControlBar final : public juce::Component
{
public:
    explicit ControlBar (BasaltController&);

    void setCompact (bool);
    bool isCompact() const noexcept { return compact; }
    int preferredHeight() const noexcept { return compact ? 134 : 162; }

    /** Narrower than this, the discs are the compact ones whatever the height. */
    static constexpr int wideDiscs = 1130;

    void update();
    void paint (juce::Graphics&) override;
    void resized() override;

    juce::PopupMenu listenMenu() const;
    void chooseListen (int itemId);
    static constexpr int listenItemBase = 1;

    Segmented& getModel() noexcept { return model; }
    Segmented& getDetector() noexcept { return detector; }
    Segmented& getCharacter() noexcept { return character; }
    ValueField& getDrive() noexcept { return drive; }
    Segmented& getPlacement() noexcept { return placement; }
    ToolButton& getDriveLink() noexcept { return driveLink; }
    FilledButton& getLearn() noexcept { return learn; }
    ValueField& getTarget() noexcept { return target; }
    RingKnob& getThreshold() noexcept { return threshold; }
    RingKnob& getFloor() noexcept { return floor; }
    ToolButton& getAutoRelease() noexcept { return autoRelease; }
    ToolButton& getAutoGain() noexcept { return autoGain; }
    LockButton& getMixLock() noexcept { return mixLock; }
    MenuButton& getListen() noexcept { return listen; }
    MoreButton& getMore() noexcept { return more; }
    const juce::String& shownAutoGain() const noexcept { return autoGainText; }

    std::vector<ValueControl*> valueControls();

    /** Every control, in keyboard order. */
    std::vector<juce::Component*> controls();

private:
    std::vector<RingKnob*> smallKnobs() { return { &ratio, &knee, &attack, &release, &range, &floor, &gain, &mix }; }
    static void setLit (ToolButton&, bool);

    BasaltController& controller;
    juce::SharedResourcePointer<Fonts> fonts;

    ParameterBinding thresholdValue, ratioValue, kneeValue, attackValue, releaseValue, rangeValue, floorValue, gainValue, mixValue, driveValue, targetValue;

    Segmented model, detector, character, placement;
    ValueField drive;
    ToolButton driveLink { "Link to Threshold", Icon::none, "Link" };
    FilledButton learn { "Learn" };
    ValueField target;
    RingKnob threshold, ratio, knee, attack, release, range, floor, gain, mix;
    ToolButton autoRelease { "Auto Release", Icon::none, "Auto" }, autoGain { "Auto Gain", Icon::none, "Auto" };
    LockButton mixLock;
    MenuButton listen { "Listen" };
    MoreButton more;

    juce::Rectangle<float> characterLabel, autoGainFigure;
    juce::String autoGainText;          // what Auto Gain adds, under its button while it is on
    std::vector<juce::Rectangle<int>> dividers;
    bool compact = false;
};

/** The Advanced row (More): Look-ahead, Stereo, Link, Key, Output; it wraps on a narrow window. */
class AdvancedRow final : public juce::Component
{
public:
    explicit AdvancedRow (BasaltController&);

    void setCompact (bool c) { compact = c; }
    int preferredHeight (int width) const;

    void update();
    void paint (juce::Graphics&) override;
    void resized() override;

    ValueField& getLookahead() noexcept { return lookahead; }
    ValueField& getLink() noexcept { return link; }
    ValueField& getOutput() noexcept { return output; }
    Segmented& getStereo() noexcept { return stereo; }
    Segmented& getKey() noexcept { return key; }

    std::vector<ValueControl*> valueControls() { return { &lookahead, &link, &output }; }
    std::vector<juce::Component*> items() { return { &lookahead, &stereo, &link, &key, &output }; }

private:
    int itemWidth (juce::Component*) const;
    int rowHeight() const noexcept { return compact ? 30 : 34; }

    /** Runs the flow, handing each item its row and x; returns the rows. */
    int flow (int width, const std::function<void (juce::Component*, int row, int x, int width)>&) const;

    BasaltController& controller;
    ParameterBinding lookaheadValue, linkValue, outputValue;
    ValueField lookahead, link, output;
    Segmented stereo, key;
    bool compact = false;

    static constexpr int pad = 16, gap = 22, boxWidth = 72;
};

} // namespace basalt::ui
