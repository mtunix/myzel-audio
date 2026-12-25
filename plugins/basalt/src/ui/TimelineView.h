#pragma once

#include "ui/DisplayModel.h"
#include "ui/DisplayParts.h"

namespace basalt::ui
{

/**
    The timeline (PLAN.md, UI): the input's peak and RMS level scrolling right to left on the ruler,
    the output's peak as a line over it, the reduction hanging from the top on the same scale (a
    lift standing on the bottom), the threshold as a dashed line that drags. Drawn column by column
    into an opaque ring image (the kit's raster::), so a scroll draws only its new columns.
*/
class TimelineView final : public juce::Component
{
public:
    TimelineView (BasaltController&, DisplayModel&);

    /** The frame clock: repaints when the newest column moved or what lies over it changed. */
    void update();

    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

    Ruler ruler() const { return Ruler::forHeight ((float) getHeight()); }
    const ThresholdLine& threshold() const noexcept { return line; }

    // The self-test
    int fullRedraws() const noexcept { return rebuilds; }
    std::uint32_t frameRepaints() const noexcept { return repaintsAsked; }
    const juce::Image& cachedImage() const noexcept { return image; }
    void invalidate() { cached = {}; }

private:
    struct CacheKey
    {
        int width = 0, height = 0;
        float scale = 0.0f;
        ColumnMap map;
        ThemeName theme = ThemeName::dark;
        std::uint32_t generation = 0;
        bool keyLine = false;
        bool operator== (const CacheKey&) const = default;
    };

    /** What a column of pixels summarises, levels in dB. */
    struct Column
    {
        bool any = false, live = false;
        float in = floorDb, rms = floorDb, out = floorDb, key = floorDb;
        float reduction = 0.0f, lift = 0.0f;
    };

    CacheKey keyFor (float scale) const;
    Column summarise (const ColumnMap&, std::int64_t column) const;
    void bringUpToDate (float scale);
    void drawColumns (juce::Image::BitmapData&, const CacheKey&, std::int64_t first, std::int64_t last);
    void paintOverlay (juce::Graphics&);
    void showHelp (bool overLine);

    BasaltController& controller;
    DisplayModel& model;
    juce::SharedResourcePointer<Fonts> fonts;

    juce::Image image;
    CacheKey cached, asked;
    std::int64_t drawnEnd = 0, askedEnd = 0;
    int rebuilds = 0;
    std::uint32_t repaintsAsked = 0;

    float shownThreshold = 1.0f;
    ThresholdLine line;
    ChipCache labels;
    DisplayDrag edit;
    float grabOffset = 0.0f;
    bool helpShown = false;
};

} // namespace basalt::ui
