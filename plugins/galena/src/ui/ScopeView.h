#pragma once

#include "common/ui/PressOwner.h"
#include "common/ui/workbench/DrawCache.h"
#include "ui/GalenaController.h"
#include "ui/ScopeModel.h"

#include <array>
#include <optional>

namespace galena::ui
{

/**
    Records onto the scope's pixel columns in integer arithmetic (Halite's ColumnMap): a column holds the same
    records however it was reached, which is what lets a scrolled image equal a full redraw. A column shows the
    extremes over at least `minRecords` records ending with its own (40 ms, one period of 25 Hz), so a bass reads
    as an envelope rather than a comb of single half-waves, and an attack stays where it happened.
*/
struct ColumnMap
{
    std::int64_t span = 1;      // records in the window
    int columns = 1;
    int minRecords = 1;

    static ColumnMap make (float seconds, double recordsPerSecond, int columns);

    std::int64_t columnOf (std::int64_t record) const noexcept;
    std::int64_t firstRecordOf (std::int64_t column) const noexcept;

    /** The records [first, second) a column summarises. */
    std::pair<std::int64_t, std::int64_t> recordsOf (std::int64_t column) const noexcept;

    /** The newest column all of whose records are in, given the newest record. */
    std::int64_t endColumn (std::int64_t newestRecord) const noexcept;

    bool operator== (const ColumnMap&) const = default;

    static constexpr double envelopeSeconds = 0.040;
};

/** The scope's vertical scale: linear amplitude about the centre line, 0 dBFS `margin` px inside each edge. */
struct ScopeGeometry
{
    float mid = 0.0f, amplitude = 1.0f;     // logical px: the centre line, and 0 dBFS's distance from it

    static ScopeGeometry forBounds (juce::Rectangle<float>);
    float yOf (float linear) const noexcept { return mid - linear * amplitude; }

    struct Levels
    {
        std::array<float, 5> db {};
        int count = 0;
        const float* begin() const noexcept { return db.data(); }
        const float* end() const noexcept { return db.data() + count; }
    };

    /** The dB levels labelled (and gridded) on this height: 0, −6, −12, then −18 and −24 where they keep 13 px apart. */
    Levels levels() const;
};

/**
    The scope (PLAN.md, UI): the input scrolling right to left, mirrored about the centre line, the kept signal in
    the two Navy tones, what the clip removes in the accent, the Ceiling as two dashed lines with a value chip.
    Drawn column by column into an opaque ring image (the kit's raster::), scrolled by drawing only its new columns.
    Either line drags the Ceiling (one gesture, one undo step; Shift a fifth); a double-click on a line or the chip
    resets it. The Ceiling is the knob's parameter: the lines are no accessible control of their own.
*/
class ScopeView final : public juce::Component
{
public:
    ScopeView (GalenaController&, ScopeModel&);
    ~ScopeView() override;

    /** The frame clock: repaints when the newest column moved or what the overlay shows changed. */
    void update();

    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

    ScopeGeometry geometry() const { return ScopeGeometry::forBounds (getLocalBounds().toFloat()); }

    /** Where the Ceiling's lines and chip were last drawn (the upper line, the lower, the chip). */
    float lineY (bool upper) const noexcept { return upper ? lineYs[0] : lineYs[1]; }
    juce::Rectangle<float> chipArea() const noexcept { return chip; }

    /** Whether a point grabs a line or the chip. */
    bool grabs (juce::Point<float>) const;
    bool isDragging() const noexcept { return dragging; }

    /** Full redraws of the image since construction (the self-test checks scrolling does not redraw). */
    int fullRedraws() const noexcept { return rebuilds; }
    std::uint32_t frameRepaints() const noexcept { return repaintsAsked; }
    std::uint32_t paintsDone() const noexcept { return paints; }
    const juce::Image& cachedImage() const noexcept { return image; }
    void invalidate() { cached = {}; }

    static constexpr float grab = 5.0f, corner = 6.0f;

private:
    struct CacheKey
    {
        int width = 0, height = 0, columns = 0;
        float scale = 0.0f;
        ColumnMap map;
        ThemeName theme = ThemeName::dark;
        std::uint32_t generation = 0;
        bool operator== (const CacheKey&) const = default;
    };

    CacheKey keyFor (float scale) const;
    void bringUpToDate (float scale);
    void drawColumns (juce::Image::BitmapData&, const CacheKey&, std::int64_t first, std::int64_t last);
    void paintOverlay (juce::Graphics&, float scale);
    void ask();
    void showHelp (bool overLine);
    void endDrag();
    float ceilingLinear() const;

    GalenaController& controller;
    ScopeModel& model;
    juce::SharedResourcePointer<Fonts> fonts;

    juce::Image image;
    CacheKey cached, asked;
    std::int64_t drawnEnd = 0, askedEnd = 0;
    int rebuilds = 0;
    std::uint32_t repaintsAsked = 0, paints = 0;

    float shownCeiling = -1.0f;
    std::array<float, 2> lineYs { -1000.0f, -1000.0f };
    juce::Rectangle<float> chip;
    ChipCache chips, labels;
    std::array<DashCache, 2> dashes;
    juce::Path corners;
    juce::Rectangle<int> cornersFor;

    myzel::ui::PressOwner press;
    bool dragging = false, editing = false, fine = false, helpShown = false;
    float grabOffset = 0.0f, fineStartDb = 0.0f;    // from the pointer to the line; the Ceiling when Shift last changed
    bool dragUpper = true;
};

} // namespace galena::ui
