#pragma once

#include "common/ui/PressOwner.h"
#include "common/ui/workbench/Widgets.h"
#include "dsp/engine/Instrument.h"
#include "ui/ImageCache.h"
#include "ui/views/quick/QuickPeaks.h"

#include <functional>

namespace agate::ui::quick
{

/**
    Quick's waveform (src/ui/DESIGN.md, Quick): the sound large, in the two Navy tones, with the mode's markers over it
    in the accent (slices with their tags; Start, End and the loop; the fades), the voices' playheads and the slices
    they light, and a ruler in beats or seconds. The picture of the audio is one cached image; the marks draw over it.
    It edits nothing itself: every press, drag and key goes to the view through the callbacks.
*/
class QuickWave final : public myzel::workbench::Control, private juce::Timer
{
public:
    enum class Marker { slice, start, end, loopStart, loopEnd, fadeIn, fadeOut };
    enum class Phase { begin, move, end };

    /** What the wave shows, from the instrument; the wave repaints when it changes. */
    struct Content
    {
        engine::QuickMode mode = engine::QuickMode::classic;
        juce::String message;                   // instead of a sound (none yet, not a Quick instrument)
        std::int64_t frames = 0;
        double rate = 0.0;
        std::int64_t start = 0, end = 0;        // the zone's region (Classic, One Shot)
        engine::LoopMode loopMode = engine::LoopMode::off;
        std::int64_t loopStart = 0, loopEnd = 0, crossfade = 0;
        std::int64_t fadeIn = 0, fadeOut = 0;
        bool reverse = false;
        std::vector<std::int64_t> markers;      // Slice: each slice's start, then the last one's end
        std::vector<int> keys;                  // Slice: each slice's key
        int selected = -1;                      // Slice: the slice in focus
        double beatFrames = 0.0;                // frames per beat where the sound has a tempo; 0: the ruler in seconds
        bool operator== (const Content&) const = default;
    };

    QuickWave();
    ~QuickWave() override;

    void setContent (Content);
    const Content& content() const noexcept { return shown; }

    /** The sound's picture (none while it is read), and a revision that changes with every new reading. */
    void setPeaks (const QuickPeaks::Summary*, std::uint64_t revision);

    /** Positions of the voices on the sound (file frames) and the slices they play; repaints only on a change. */
    void setPlayheads (std::vector<std::int64_t> frames, std::vector<int> litSlices);

    /** Zoom 1, 2, 4 or 8 times the whole sound, centred on the selection; the wheel scrolls a zoomed view. */
    void setZoom (int factor);
    int getZoom() const noexcept { return zoom; }
    juce::Range<std::int64_t> visibleRange() const noexcept { return { viewFrom, viewTo }; }

    /** Files hovering over the view: the canvas is outlined in the accent. */
    void setDropHighlight (bool);

    std::function<void (Marker, int index, std::int64_t frame, Phase)> onMarker;
    std::function<void (int slice)> onSelect;
    std::function<void (int slice, bool on)> onAudition;    // −1: the sound at its root
    std::function<void (std::int64_t frame)> onAdd;
    std::function<void (int index)> onDelete;
    std::function<std::int64_t (std::int64_t)> snap;        // where a marker lands (Snap), else unchanged

    juce::Rectangle<float> canvasArea() const;
    float xOf (std::int64_t frame) const;
    std::int64_t frameAt (float x) const;

    /** The marker under a point, within 5 px: its kind and index (slice markers from 1). */
    std::optional<std::pair<Marker, int>> markerAt (juce::Point<float>) const;

    /** The slice under an x, −1 outside every slice. */
    int sliceAt (float x) const;

    int imageRenders() const noexcept { return cache.renderCount(); }

    /** Once a frame: a slice held to hear it stops when its release got lost. */
    void frame();

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;

    static constexpr int tagsHeight = 22, rulerHeight = 16;

private:
    void timerCallback() override;
    void fitView();
    void renderWave (juce::Graphics&, juce::Rectangle<float> canvas, float scale) const;
    void paintMarks (juce::Graphics&, juce::Rectangle<float> canvas);
    void paintTags (juce::Graphics&);
    void paintRuler (juce::Graphics&);
    std::vector<std::pair<Marker, int>> markers() const;
    std::int64_t frameOf (Marker, int index) const;
    void showMenu (juce::Point<float>);
    void audition (int slice);
    void endAudition();
    void endPress();

    Content shown;
    const QuickPeaks::Summary* peaks = nullptr;
    std::uint64_t peaksRevision = 0;
    float displayGain = 1.0f;
    std::vector<std::int64_t> playheads;
    std::vector<int> lit;
    int zoom = 1;
    std::int64_t viewFrom = 0, viewTo = 1;
    bool dropHighlight = false;

    std::optional<std::pair<Marker, int>> pressedMarker;
    bool dragging = false, auditioning = false;
    myzel::ui::PressOwner press;
    std::optional<juce::MouseInputSource> pressSource;      // set while a real pointer holds the press
    int auditionSlice = -1;
    ImageCache cache;
};

} // namespace agate::ui::quick
