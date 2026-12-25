#pragma once

#include "dsp/dynamics/Model.h"
#include "ui/DisplayModel.h"
#include "ui/DisplayParts.h"

namespace basalt
{
class LearnControl;
}

namespace basalt::ui
{

/**
    The levels (PLAN.md, UI: the sidebar's histogram): how often each level occurred in the last
    30 s, on the display's ruler, so its threshold line is the timeline's. What the model acts on is
    in the accent: where the settled change is at least actsFromDb, since a knee or a model's own
    threshold starts it away from the line. After a Learn it holds the captured levels, with the
    reduction each one gets as a line, until the next edit or a click; a Learn that found nothing
    says so in the caption as long.
*/
class LevelPanel final : public juce::Component
{
public:
    LevelPanel (BasaltController&, DisplayModel&, LearnControl&);
    ~LevelPanel() override;

    void update (double dt);

    void paint (juce::Graphics&) override;
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

    /** The strip over the ruler, level with the toolbar. */
    void setTitleHeight (int h) { titleHeight = h; }

    Ruler ruler() const;
    bool showsCapture() const noexcept { return capture; }
    const juce::String& caption() const noexcept { return shownCaption; }
    std::uint32_t frameRepaints() const noexcept { return repaintsAsked; }

    /** Whether a level (its 1 dB bin) is drawn as acted on (the self-test). */
    bool acts (int bin) const noexcept { return reductions[(size_t) bin] >= actsFromDb; }

    static constexpr int width = 148;
    static constexpr float actsFromDb = 0.1f;

private:
    std::array<float, DisplayModel::numBins> countBars (bool ofCapture) const;
    juce::Point<float> inPlot (juce::Point<float>) const;
    bool hasFailed() const noexcept;     // Learn's last outcome left Threshold alone

    BasaltController& controller;
    DisplayModel& model;
    LearnControl& learn;
    juce::SharedResourcePointer<Fonts> fonts;

    std::array<float, DisplayModel::numBins> bars {}, reductions {};
    int shownEngine = -1;
    dynamics::ModelParams shownParams;
    ThemeName shownTheme = ThemeName::dark;
    juce::String shownCaption;
    bool capture = false;
    double sinceBars = 1.0;
    std::uint32_t repaintsAsked = 0;

    int titleHeight = 32;
    ThresholdLine line;
    ChipCache labels;
    DisplayDrag edit;
    float grabOffset = 0.0f;
    bool helpShown = false;
};

} // namespace basalt::ui
