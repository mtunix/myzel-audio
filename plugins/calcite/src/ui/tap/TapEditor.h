#pragma once

#include "common/ui/workbench/EditorShell.h"
#include "ui/common/CalciteUi.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace calcite
{

class TapProcessor;

/**
    Calcite Tap's editor (src/ui/DESIGN.md): the name Switch lists it under, the link lamp and a meter of
    what it sends. Free resizing from 320 × 140, on the kit's EditorShell (its size under the name "tap"; no Help and
    no grown help card: no room for either; ⚙ › Manual ↗ opens Tap's section online).
*/
class TapEditor final : public ui::wb::EditorShell
{
public:
    explicit TapEditor (TapProcessor&);
    ~TapEditor() override;

    struct Layout
    {
        juce::Rectangle<int> header, nameLabel, name, lamp, meter;
    };

    const Layout& getLayout() const noexcept { return layout; }

    static constexpr int minWidth = 320, minHeight = 140, maxWidth = 960, maxHeight = 420;
    static constexpr int headerHeight = 32;
    static constexpr ui::wb::WindowSize windowSizes[] { { "S", 320, 140 }, { "M", 400, 176 }, { "L", 480, 210 } };

    /** The meter's scale, dB at its left end (its right end is 0 dBFS). */
    static constexpr float meterFloorDb = -48.0f;

    void animateFrame (double timeSeconds);

    ui::MiniHeader& getHeader() noexcept { return header; }
    juce::TextEditor& getNameField() noexcept { return nameField; }

    /** The lamp's words as drawn ("Linked", "a Switch reads it"). */
    const juce::String& lampTitle() const noexcept { return shownTitle; }

    /** The meter's bars as drawn, in dB: peak and RMS for L and R. */
    float shownPeakDb (int channel) const noexcept { return peakDb[channel]; }
    float shownRmsDb (int channel) const noexcept { return rmsDb[channel]; }

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void themeApplied() override;
    void commitName();
    void followMeters (float dt);

    TapProcessor& processor;

    ui::MiniHeader header { "Tap", false };
    juce::TextEditor nameField;

    juce::SharedResourcePointer<ui::wb::Fonts> fonts;
    Layout layout;
    int barHeight = 6;
    bool nameEdited = false;

    juce::String shownTitle, shownText;
    bool shownLit = false;
    float peakDb[2] { meterFloorDb, meterFloorDb }, rmsDb[2] { meterFloorDb, meterFloorDb };
    float meanSquare[2] {};

    juce::VBlankAttachment vblank;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TapEditor)
};

} // namespace calcite
