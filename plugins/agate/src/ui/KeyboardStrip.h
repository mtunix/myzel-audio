#pragma once

#include "common/ui/PressOwner.h"
#include "common/ui/workbench/Widgets.h"
#include "ui/EditorModel.h"
#include "ui/ImageCache.h"

#include <optional>

namespace agate::ui
{

/**
    The keyboard under the Map (src/ui/DESIGN.md, Keyboard strip): white and black keys over a key range, keys
    held now lit in the accent, key-switch keys in the second accent, the instrument's playable range as a bar
    over the keys. A click plays the key (lower on the key, louder); a drag plays the keys it crosses. A held key is let
    go however the hand leaves it: the mouse up, the drag off the strip, Space or Return up, the focus moving away,
    the strip hiding or closing.
*/
class KeyboardStrip final : public myzel::workbench::Control
{
public:
    explicit KeyboardStrip (EditorModel&);
    ~KeyboardStrip() override;

    static constexpr int height = 44, rangeBar = 4;

    /** The keys shown, lo … hi (both whole: the strip widens them to C … B). */
    void setKeys (juce::Range<int> keys);
    juce::Range<int> getKeys() const noexcept { return { lo, hi + 1 }; }

    /**
        The key geometry shared with the views that align with the strip (the Map's columns): a key's span along x in
        an area `width` wide showing lo … hi, white keys equal, black keys centred on the line between two whites.
    */
    struct Geometry
    {
        int lo = 0, hi = 127;
        float width = 0.0f;

        int whiteCount() const noexcept;
        float whiteWidth() const noexcept { return width / (float) std::max (1, whiteCount()); }
        juce::Range<float> keySpan (int key) const noexcept;
        int keyAt (float x, bool upperHalf) const noexcept;     // black keys only in the upper part
        static bool isBlack (int key) noexcept;
    };

    Geometry geometry() const noexcept { return { lo, hi, (float) getWidth() }; }

    void frame();
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;
    bool keyStateChanged (bool isKeyDown) override;
    void focusLost (FocusChangeType) override;
    void visibilityChanged() override;

    /** The key under a point and its velocity: lower on a key is louder (src/ui/DESIGN.md, Controls). */
    int keyUnder (juce::Point<float>, float& velocity) const;

    int heldKeyForTest() const noexcept { return playing; }
    int keyRendersForTest() const noexcept { return keysCache.renderCount(); }
    /** Repaints the frames asked for (the timing paints the strip once for each). */
    std::uint32_t frameRepaints() const noexcept { return frameRepaintCount; }

private:
    void play (int key, float velocity);
    void release();
    void stopNote();
    void readKeys();

    EditorModel& model;
    int lo = 24, hi = 107;
    int playing = -1, focusKey = 60;
    myzel::ui::PressOwner press;
    std::optional<juce::MouseInputSource> pressSource;      // set while a real pointer holds the press
    std::array<std::uint64_t, 2> held {};
    std::uint64_t switches[2] {};
    int latched = -1;
    juce::Range<int> playable;
    ImageCache keysCache;
    juce::SharedResourcePointer<myzel::workbench::Fonts> fonts;
    std::uint64_t instrumentSeen = 0;
    std::uint32_t frameRepaintCount = 0;
};

} // namespace agate::ui
