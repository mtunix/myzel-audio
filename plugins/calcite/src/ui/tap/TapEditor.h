#pragma once

#include "common/ui/workbench/WorkbenchLook.h"
#include "ui/common/CalciteUi.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace calcite
{

class TapProcessor;

/**
    Calcite Tap's editor (src/ui/DESIGN.md): the name Switch lists it under, the link lamp and a meter of
    what it sends. Free resizing from 320 × 140; the window size and the theme are the user's settings.
*/
class TapEditor final : public juce::AudioProcessorEditor,
                        private juce::ChangeListener,
                        private juce::DarkModeSettingListener,
                        private juce::Timer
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
    static constexpr ui::WindowSize windowSizes[] { { "S", 320, 140 }, { "M", 400, 176 }, { "L", 480, 210 } };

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

    juce::PopupMenu settingsMenu() const;
    void performSettingsItem (int itemId);
    void setWindowSize (int width, int height);

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void darkModeSettingChanged() override;
    void timerCallback() override;

    void applyTheme();
    void followTheme (double dt);
    void commitName();
    void followMeters (float dt);

    TapProcessor& processor;
    ui::wb::WorkbenchLook look;     // declared first: outlives every child

    ui::MiniHeader header { "Tap", false };
    juce::TextEditor nameField;

    juce::SharedResourcePointer<ui::ThemeEvents> themeEvents;
    juce::SharedResourcePointer<ui::wb::Fonts> fonts;
    Layout layout;
    int barHeight = 6;
    bool nameEdited = false;
    double themeAge = 0.0;

    juce::String shownTitle, shownText;
    bool shownLit = false;
    float peakDb[2] { meterFloorDb, meterFloorDb }, rmsDb[2] { meterFloorDb, meterFloorDb };
    float meanSquare[2] {};

    juce::VBlankAttachment vblank;
    double lastFrameTime = -1.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TapEditor)
};

} // namespace calcite
