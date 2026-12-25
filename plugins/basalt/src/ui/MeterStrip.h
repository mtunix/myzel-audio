#pragma once

#include "common/ui/workbench/DrawCache.h"
#include "ui/DisplayModel.h"
#include "ui/DisplayParts.h"

#include <array>
#include <tuple>

namespace basalt::ui
{

/**
    In, GR and Out beside the curve (PLAN.md, UI), on the display's ruler, so a level stands at the
    height it has in the timeline and a dB of reduction is as long. Levels: the peak bar with the RMS
    bar over it and the hold line, one bar for a mono bus. GR hangs from 0 dB in the accent (a lift
    stands on the bottom in the second accent). Under each, the hold in figures; a click resets it.
*/
class MeterStrip final : public juce::Component
{
public:
    explicit MeterStrip (DisplayModel&);

    /** In Bypass the GR meter dims as the timeline's reduction does. */
    void update (double dt, bool bypassed, bool lifts);

    void paint (juce::Graphics&) override;
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent& e) override { mouseMove (e); }
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

    enum Meter
    {
        in = 0,
        gr,
        out
    };

    Meter meterAt (float x) const noexcept { return (Meter) juce::jlimit (0, 2, (int) (x * 3.0f / (float) std::max (1, getWidth()))); }
    juce::Rectangle<float> track (Meter, int channel) const;
    juce::Rectangle<float> readoutArea (Meter) const;

    juce::String levelText (const LevelMeter&) const;
    juce::String reductionText() const;

    /** The strip over the ruler, level with the toolbar. */
    void setTitleHeight (int h) { titleHeight = h; }
    Ruler ruler() const { return Ruler::forHeight ((float) (getHeight() - titleHeight)); }

    std::uint32_t frameRepaints() const noexcept { return repaintsAsked; }

    static constexpr int width = 114;

private:
    using Positions = std::array<float, 16>;

    int channels() const noexcept { return shownChannels; }
    Positions positions() const;
    void paintStatic (juce::Graphics&);
    void paintLevel (juce::Graphics&, Meter, const LevelMeter&);

    DisplayModel& model;
    juce::SharedResourcePointer<Fonts> fonts;
    Positions shown {};
    std::array<juce::String, 3> shownText;
    double sinceReadout = 1.0, sinceRepaint = 1.0;
    std::uint32_t repaintsAsked = 0;
    juce::Image cached;
    std::tuple<int, int, float, ThemeName, int> cachedFor {};
    ChipCache readouts;
    ThemeName shownTheme = ThemeName::dark;
    int titleHeight = 32, shownChannels = 2;
    bool shownBypassed = false, shownLifts = false;
};

} // namespace basalt::ui
