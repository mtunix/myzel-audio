#pragma once

#include "common/ui/workbench/DrawCache.h"
#include "ui/ScopeModel.h"
#include "ui/Theme.h"

#include <array>
#include <tuple>

namespace galena::ui
{

/**
    Clip and Out beside the scope (PLAN.md, UI; the mock's 84 px panel). Clip hangs from the top in the accent,
    what the clip takes off the peaks over 24 dB, with the most since the last reset as a line. Out: left and right,
    the peak bar with the RMS bar over it and the hold line, 0 … −48 dBFS; one bar for a mono bus. Under each, the
    hold in figures. A click on a meter resets its hold.
*/
class MeterStrip final : public juce::Component
{
public:
    explicit MeterStrip (ScopeModel&);

    /** In Bypass the Clip meter dims as the scope's removed part does: what Galena would take, not taking now. */
    void update (double dt, bool bypassed);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

    /** The tracks: 0 Clip, 1 Out left (or the one mono bar), 2 Out right. */
    juce::Rectangle<float> track (int which) const;
    juce::Rectangle<float> readoutArea (int meter) const;     // 0 Clip, 1 Out

    /** Which meter a point belongs to (0 Clip, 1 Out). */
    int meterAt (float x) const noexcept { return x < (float) getWidth() * 0.5f ? 0 : 1; }

    juce::String clipText() const;
    juce::String outText() const;

    std::uint32_t frameRepaints() const noexcept { return repaintsAsked; }

    static constexpr int width = 84;
    static constexpr float clipRangeDb = 24.0f, outLowDb = -48.0f;

private:
    std::array<float, 9> shownPositions() const;
    void paintStatic (juce::Graphics&);

    ScopeModel& model;
    juce::SharedResourcePointer<Fonts> fonts;
    std::array<float, 9> shown {};
    juce::String shownClip, shownOut;
    double sinceReadout = 1.0, sinceRepaint = 1.0;
    std::uint32_t repaintsAsked = 0;
    juce::Image cached;
    ChipCache readouts;
    std::tuple<int, int, float, ThemeName, int> cachedFor {};
    ThemeName shownTheme = ThemeName::dark;
    bool shownBypassed = false;
};

} // namespace galena::ui
