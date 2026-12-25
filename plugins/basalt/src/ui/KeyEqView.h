#pragma once

#include "common/ui/workbench/Bindings.h"
#include "dsp/dynamics/KeyPath.h"
#include "dsp/feed/DisplayFeed.h"
#include "ui/DisplayParts.h"

#include <juce_dsp/juce_dsp.h>

#include <memory>
#include <optional>
#include <vector>

namespace basalt::ui
{

/**
    The key's spectrum before the key EQ, from the feed's raw key: 171 ms windows, each display point
    the power of a sixth of an octave around it, fast up and slow down. Message thread; allocates in
    its constructor and on a new rate only.
*/
class KeySpectrum
{
public:
    static constexpr int numPoints = 180;
    static constexpr float lowDb = -90.0f;
    static constexpr double lowestHz = 20.0, highestHz = 20000.0;

    /** Reads the newest window. False when nothing new came in or no level moved. */
    bool update (const dsp::DisplayFeed&);

    /** The points' levels, dB of mean square with a sine reading its peak. */
    const std::array<float, numPoints>& levels() const noexcept { return shown; }

    static double hzAt (double proportion) noexcept;
    static double proportionOf (double hz) noexcept;

private:
    void prepare (double sampleRate);

    double rate = 0.0;
    std::unique_ptr<juce::dsp::FFT> fft;
    std::vector<dsp::KeySample> samples;
    std::vector<float> window;
    std::vector<juce::dsp::Complex<float>> frame, bins;
    std::vector<double> cumulative;
    std::array<std::pair<double, double>, numPoints> bands {};     // each point's sixth of an octave, in bins
    std::array<double, numPoints> power {};
    std::array<float, numPoints> shown {};
    std::int64_t last = -1;
    std::uint32_t epoch = 0;
};

/**
    The key EQ in the curve's place (PLAN.md, UI): the key's spectrum, the filters' response over it
    and a handle each for the high-pass, the low-pass and the bell, with all five values as fields
    under it. Dragging a handle plays the key (Listen) until it is let go.
*/
class KeyEqView final : public juce::Component, private juce::Timer
{
public:
    enum class Handle
    {
        none,
        highPass,
        lowPass,
        bell
    };

    KeyEqView (BasaltController&, dsp::DisplayFeed&);
    ~KeyEqView() override;

    void update (double dt);

    void paint (juce::Graphics&) override;
    void resized() override;
    void visibilityChanged() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    float xOf (double hz) const noexcept;
    double hzAt (float x) const noexcept;
    float yOfGain (float db) const noexcept;
    float yOfLevel (float db) const noexcept;    // the spectrum's scale
    float gainAt (float y) const noexcept;

    /** The filters' gain at a frequency, dB, as the plugin's own filters have it at this rate. */
    double responseDb (double hz) const { return responseDb (eqSettings(), hz); }

    juce::Point<float> positionOf (Handle) const;
    Handle handleAt (juce::Point<float>) const;
    std::vector<ValueField*> fields() { return { &highPass, &lowPass, &bellFreq, &bellGain, &bellQ }; }
    juce::Rectangle<float> plotArea() const noexcept { return plot; }
    std::uint32_t frameRepaints() const noexcept { return repaintsAsked; }
    juce::Rectangle<int> askedArea() const noexcept { return asked; }    // what the last frame's repaint covers

    static constexpr float gainSpan = 24.0f;    // dB either way over the plot
    static constexpr float grab = 10.0f;

private:
    void timerCallback() override;
    void endWheel();
    void releaseHandle();
    dynamics::KeyEqSettings eqSettings() const;
    double responseDb (const dynamics::KeyEqSettings&, double hz) const;
    std::array<float, 5> settings() const;
    void paintGrid (juce::Graphics&);
    void traceResponse();

    BasaltController& controller;
    dsp::DisplayFeed& feed;
    juce::SharedResourcePointer<Fonts> fonts;
    KeySpectrum spectrum;

    ParameterBinding highPassBinding, lowPassBinding, bellFreqBinding, bellGainBinding, bellQBinding;
    ValueField highPass, lowPass, bellFreq, bellGain, bellQ;

    juce::Rectangle<float> plot;
    std::array<float, 5> shownSettings {};
    ThemeName shownTheme = ThemeName::dark;
    double shownRate = 0.0;
    juce::Path response, responseOutline;
    juce::Image grid;
    float gridScale = 0.0f;
    double sinceSpectrum = 1.0;
    std::uint32_t repaintsAsked = 0;
    juce::Rectangle<int> asked;

    Handle hovered = Handle::none, dragged = Handle::none;
    bool editing = false, wheeling = false, helpShown = false;
    std::optional<juce::MouseInputSource> source;       // the pointer that holds the handle
    bool fine = false;
    juce::Point<float> placeFrom, pointerFrom;          // where Shift last changed: the handle then, and the pointer
    std::optional<int> listenBefore;
};

} // namespace basalt::ui
