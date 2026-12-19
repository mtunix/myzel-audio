#pragma once

#include "common/ui/workbench/Theme.h"
#include "ui/views/wave/WavePeaks.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace agate::ui
{

class WaveView;

/**
    The loop seam close-up (src/ui/DESIGN.md, Wave): 12 ms either side of the seam, the loop's end over its start, the
    crossfade before the seam shaded, and the seam error of the two (1 − NCC over ±10 ms, in dB, the measure Auto-loop
    ranks by). Its two excerpts come from WavePeaks, never read here.
*/
class WaveSeamPane final : public juce::Component
{
public:
    explicit WaveSeamPane (WaveView&);

    void update();
    void paint (juce::Graphics&) override;
    void mouseEnter (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

    /** The seam error shown, in dB; none while the zone does not loop or its excerpts are read. */
    std::optional<float> seamErrorDb() const noexcept { return errorDb; }

private:
    bool current (const WaveExcerpt*, std::int64_t centre) const noexcept;

    WaveView& view;
    juce::SharedResourcePointer<myzel::workbench::Fonts> fonts;
    std::shared_ptr<const WaveExcerpt> endSide, startSide;
    std::int64_t half = 0, loopStart = -1, loopEnd = -1, crossfade = 0;
    std::optional<float> errorDb;
    juce::String shown;
};

/**
    The Auto-loop candidates (board 03): the ranked loops of the M2 job for the zone's region, the one the zone loops on
    marked "chosen". A click, or Return on the row the keys chose, loops on it (one undo step); the row under the pointer
    or the keys shows on the waveform.
*/
class WaveCandidateList final : public juce::Component
{
public:
    explicit WaveCandidateList (WaveView&);

    void update();
    void paint (juce::Graphics&) override;
    void resized() override { shown.clear(); }
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;
    void focusGained (FocusChangeType) override;
    void focusLost (FocusChangeType) override;

    /** The row at a point (its candidate's index), −1 none. */
    int rowAt (juce::Point<float>) const;
    juce::Rectangle<float> rowArea (int candidate) const;

    /** The seam error a candidate's NCC stands for, in dB (1 − NCC). */
    static float errorDbOf (float ncc) noexcept;

private:
    int visibleRows() const;
    void scrollTo (int index);

    WaveView& view;
    juce::SharedResourcePointer<myzel::workbench::Fonts> fonts;
    int first = 0, cursor = 0, hovered = -1;
    juce::String shown;
};

} // namespace agate::ui
