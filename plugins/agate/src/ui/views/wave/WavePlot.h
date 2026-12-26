#pragma once

#include "common/ui/PressOwner.h"
#include "common/ui/workbench/DrawCache.h"
#include "common/ui/workbench/Widgets.h"
#include "ui/ImageCache.h"
#include "ui/views/wave/WavePeaks.h"
#include "ui/views/wave/WaveMarkers.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace agate::ui
{

class WaveView;

/**
    The waveform with its markers (src/ui/DESIGN.md, Wave): the marker chips over it, the time axis under it, the voices'
    play positions on it. The waveform is one cached opaque image per size, scale, theme, range and data; the markers,
    tints and playheads draw over it, and a frame repaints only the strips the playheads left and reached.
*/
class WavePlot final : public juce::Component, private juce::Timer
{
public:
    explicit WavePlot (WaveView&);
    ~WavePlot() override;

    /** Once per frame: compares what it shows (the zone's markers, the range, the data, the playheads) and repaints what changed. */
    void frame();

    /** The waveform's area inside the plot, and the frame at an x and back. */
    juce::Rectangle<int> waveArea() const noexcept;
    double xOf (std::int64_t frame) const noexcept;
    std::int64_t frameAt (float x) const noexcept;

    /** The marker under a point (a chip, a handle, then a line within 5 px), none elsewhere. */
    wave::Marker markerAt (juce::Point<float>) const;

    /** The marker Up and Down chose for the keys, and where a drag or a key would move one (snap included). */
    wave::Marker keyMarker() const noexcept { return keyed; }
    std::int64_t snapped (wave::Marker, std::int64_t frame, bool allowSnap) const;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;
    void focusGained (FocusChangeType) override;
    void focusLost (FocusChangeType) override;

    int waveformRenders() const noexcept { return waveCache.renderCount(); }
    juce::Button& getRelink() noexcept { return relink; }
    int playheadRepaintsForTest() const noexcept { return headRepaints; }

private:
    struct Chip
    {
        wave::Marker marker;
        juce::Rectangle<float> area;
        juce::String text;
        bool filled;
    };

    void timerCallback() override;
    std::vector<Chip> chips() const;
    juce::String signature() const;
    void renderWave (juce::Graphics&, juce::Rectangle<int> area);
    void drawMarkers (juce::Graphics&);
    void drawPlayheads (juce::Graphics&);
    void drawAxis (juce::Graphics&);
    void setHover (wave::Marker);
    void showHelpFor (wave::Marker, bool fromFocus);
    void endKeyBurst();
    void endPress();

    WaveView& view;
    juce::SharedResourcePointer<myzel::workbench::Fonts> fonts;
    ImageCache waveCache;
    myzel::workbench::ChipCache chipCache;
    std::shared_ptr<const WaveExcerpt> detail;
    juce::String shown;
    std::vector<int> shownHeads;
    int headRepaints = 0;

    wave::Marker hover = wave::Marker::none, pressed = wave::Marker::none, keyed = wave::Marker::start;
    bool dragging = false, panning = false, keyBurst = false;
    bool fineDrag = false;
    myzel::ui::PressOwner press;
    juce::Point<float> pressAt, lastAt;
    double dragFrame = 0.0;
    std::int64_t keyFrame = 0;
    engine::Zone burstZone;
    juce::Range<std::int64_t> panFrom;
    myzel::workbench::ToolButton relink { "Relink", myzel::workbench::Icon::none, "Relink..." };
    void placeRelink();
};

} // namespace agate::ui
