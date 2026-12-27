#pragma once

#include "common/ui/workbench/Bindings.h"
#include "ui/HaliteController.h"

namespace halite::ui
{

/** More: opens the Advanced row above the bar. Tall and lettered upright in one row, a word when the bar wraps. */
class MoreButton final : public HelpedButton
{
public:
    MoreButton();

    void setOpen (bool o) { if (open != o) { open = o; repaint(); } }
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

private:
    bool open = false;
};

/**
    Scan, in Learn's place in Blocks (PLAN.md, Blocks, The view). What it is doing reads from its face: the filled Scan
    before the first one, a quiet one once the song is known, "Play the song" while it waits for the host, the time
    heard so far while it listens (a click stops it), "Scan again" in caution when the scan no longer fits.
*/
class ScanButton final : public HelpedButton
{
public:
    ScanButton();

    enum class Face
    {
        scan,
        scanned,
        armed,
        scanning,
        again
    };

    void show (Face, const juce::String& text);
    Face getFace() const noexcept { return face; }
    const juce::String& getText() const noexcept { return text; }
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

private:
    Face face = Face::scan;
    juce::String text { "Scan" };
};

/**
    The control bar (PLAN.md, Parts): the band selector, the selected band's controls, Shape and
    Detection, Learn (Scan in Blocks) and Listen, More. Three arrangements by width (DESIGN.md, Breakpoints): wide
    (labels beside the segmented controls), medium (labels above, tighter gaps) and wrapped (two rows,
    below about 900 px).
*/
class ControlBar final : public juce::Component
{
public:
    explicit ControlBar (HaliteController&);

    enum class Mode
    {
        wide,
        medium,
        wrapped
    };

    void setCompact (bool c);
    Mode modeFor (int width) const;
    int preferredHeight (int width) const;
    Mode getMode() const noexcept { return mode; }

    void update();
    void paint (juce::Graphics&) override;
    void resized() override;

    /** The Listen menu, and what choosing an item does (the self-test calls both). */
    juce::PopupMenu listenMenu() const;
    void chooseListen (int itemId);
    static constexpr int listenItemBase = 1;

    BandPill& getEssPill() noexcept { return essPill; }
    BandPill& getHarshPill() noexcept { return harshPill; }
    RingKnob& getThreshold (Band b) noexcept { return b == Band::ess ? essThreshold : harshThreshold; }
    RingKnob& getRange (Band b) noexcept { return b == Band::ess ? essRange : harshRange; }
    RingKnob& getVowelGuard() noexcept { return vowelGuard; }
    RingKnob& getHarshSpeed() noexcept { return harshSpeed; }
    ValueField& getDetectLow() noexcept { return low; }
    ValueField& getDetectHigh() noexcept { return high; }
    ValueField& getHarshFreq() noexcept { return freq; }
    ValueField& getHarshWidth() noexcept { return width; }
    Segmented& getShape() noexcept { return shape; }
    Segmented& getDetection() noexcept { return detection; }
    FilledButton& getLearn() noexcept { return learn; }
    ScanButton& getScan() noexcept { return scan; }
    MenuButton& getListen() noexcept { return listen; }
    MoreButton& getMore() noexcept { return more; }

    /** Every value control of both bands, shown or not. */
    std::vector<ValueControl*> valueControls();

private:
    struct Sizes
    {
        float large, small;
        int largeCell, smallCell;
    };

    Sizes sizes() const;
    int widthFor (Mode) const;
    void showBand (Band);
    void updateScan();

    HaliteController& controller;

    ParameterBinding essThresholdValue, essRangeValue, vowelGuardValue, lowValue, highValue;
    ParameterBinding harshThresholdValue, harshRangeValue, freqValue, widthValue;
    SpeedBinding harshSpeedValue;

    BandPill essPill { "Ess", false }, harshPill { "Harsh", true };
    RingKnob essThreshold, essRange, vowelGuard;
    RingKnob harshThreshold, harshRange, harshSpeed;
    ValueField low, high, freq, width;
    Segmented shape, detection;
    FilledButton learn { "Learn" };
    ScanButton scan;
    MenuButton listen { "Listen" };
    MoreButton more;

    Mode mode = Mode::wide;
    bool compact = false;
    Band shownBand = Band::ess;
    std::vector<juce::Rectangle<int>> dividers;

    int pillsWidth() const { return std::max (essPill.idealWidth(), harshPill.idealWidth()); }

    static constexpr int fieldsWidth = 120, fieldLabelWidth = 40, fieldBoxWidth = 72;
    static constexpr int scanWidth = 110;
};

/** One of Blocks' options in milliseconds as a field's value: the song's, not a parameter (ScanControl::options). */
class BlockOptionBinding final : public ValueBinding
{
public:
    enum class Option
    {
        fade,
        guard
    };

    BlockOptionBinding (HaliteController&, Option);

    HelpText help() const override;
    float position() const override { return travelOf (value()); }
    float defaultPosition() const override;
    void begin() override;
    void setPosition (float) override;
    void end() override;
    juce::String text() const override;
    void setFromText (const juce::String&) override;
    float step() const override { return (float) unit / (float) (highest - lowest); }
    float stepFrom (float position, float travel) const override;
    juce::StringArray parameterIds() const override { return {}; }

private:
    float travelOf (int ms) const noexcept { return (float) (ms - lowest) / (float) (highest - lowest); }
    int value() const;
    void set (int ms);

    HaliteController& controller;
    const Option option;
    const int lowest, highest, unit;
};

/**
    The Advanced row (PLAN.md, Parts; More): Ess Speed, Look-ahead, Stereo, Key with Key HPF, Output; in Blocks its
    Fade, Curve and Burst Guard before them. The items flow left to right into a second row when the window is
    narrow; where Blocks' would need a third, Ess Speed and Look-ahead, which its blocks do not use, give way.
*/
class AdvancedRow final : public juce::Component
{
public:
    explicit AdvancedRow (HaliteController&);

    void setCompact (bool c) { compact = c; }
    int preferredHeight (int width) const;

    void update();
    void paint (juce::Graphics&) override;
    void resized() override;

    ValueField& getSpeed() noexcept { return speed; }
    ValueField& getLookahead() noexcept { return lookahead; }
    ValueField& getKeyHpf() noexcept { return keyHpf; }
    ValueField& getOutput() noexcept { return output; }
    Segmented& getStereo() noexcept { return stereo; }
    Segmented& getKey() noexcept { return key; }
    ValueField& getFade() noexcept { return fade; }
    ValueField& getBurstGuard() noexcept { return guard; }
    Segmented& getCurve() noexcept { return curve; }

    std::vector<ValueControl*> valueControls() { return { &speed, &lookahead, &keyHpf, &output }; }

private:
    std::vector<juce::Component*> items (int width);
    int itemWidth (juce::Component*) const;
    int rowHeight() const noexcept { return compact ? 30 : 34; }
    int rowsFor (const std::vector<juce::Component*>&, int width) const;

    HaliteController& controller;
    SpeedBinding speedValue;
    ParameterBinding lookaheadValue, keyHpfValue, outputValue;
    BlockOptionBinding fadeValue, guardValue;

    ValueField speed, lookahead, keyHpf, output, fade, guard;
    Segmented stereo, key, curve;
    bool compact = false, inBlocks = false;

    static constexpr int pad = 16, gap = 20, boxWidth = 72;
};

} // namespace halite::ui
