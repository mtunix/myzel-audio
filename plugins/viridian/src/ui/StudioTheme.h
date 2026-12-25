#pragma once

#include "common/ui/StudioTheme.h"
#include "ui/Theme.h"

namespace viridian::ui
{

/** Viridian's studio layout, in base (100 %) editor coordinates. Same base size as the panel. */
namespace studio
{
    using namespace myzel::ui::studio;
    using R = juce::Rectangle<float>;

    inline constexpr float top = 62.0f, bottom = (float) metrics::baseHeight - 12.0f, topRowHeight = 322.0f;

    inline R modelCard()  { return { 12.0f, top, 196.0f, topRowHeight }; }
    inline R graphCard()  { return { 220.0f, top, 628.0f, topRowHeight }; }
    inline R outputCard() { return { 860.0f, top, 216.0f, bottom - top }; }

    inline constexpr float modelRowPitch = 32.0f;
    inline R modelRow (int index)
    {
        const auto c = modelCard();
        return { c.getX() + 6.0f, c.getY() + cardTitleHeight + 2.0f + (float) index * modelRowPitch, c.getWidth() - 12.0f, modelRowPitch - 2.0f };
    }

    // Under the models: Alt and EQ In as rows with a switch, Stereo as three segments.
    inline R switchRow (int row)
    {
        const auto c = modelCard();
        return { c.getX() + cardPad, c.getY() + 204.0f + (float) row * 30.0f, c.getWidth() - 2.0f * cardPad, 22.0f };
    }
    inline R switchFor (int row) { return switchRow (row).withTrimmedLeft (switchRow (row).getWidth() - 58.0f); }
    inline R stereoKey (int index)
    {
        const auto r = switchRow (2).translated (0.0f, 14.0f);
        const auto w = r.getWidth() / 3.0f;
        return { r.getX() + (float) index * w, r.getY(), w, 24.0f };
    }

    // The graph card's head: the analyser's mode and speed on the right.
    inline constexpr float headHeight = 36.0f;
    inline R headChip (float right, float width) { const auto c = graphCard(); return { c.getRight() - cardPad - right - width, c.getY() + 8.0f, width, 20.0f }; }
    inline R speedChip (int index) { return headChip ((float) (2 - index) * 46.0f, 44.0f); }
    inline R modeChip (int index)
    {
        constexpr std::array widths { 40.0f, 46.0f, 78.0f };
        auto right = 3.0f * 46.0f + 8.0f;
        for (int i = 2; i > index; --i)
            right += widths[(size_t) i] + 2.0f;
        return headChip (right, widths[(size_t) index]);
    }
    inline R graph()
    {
        const auto c = graphCard();
        return { c.getX() + 8.0f, c.getY() + headHeight, c.getWidth() - 16.0f, c.getHeight() - headHeight - 8.0f };
    }

    // One card per slot under the models and the graph: the filters narrower than the bands.
    inline constexpr float slotCardsTop = top + topRowHeight + gutter, slotGap = 8.0f, filterWidth = 104.0f;
    inline R slotCard (Slot s)
    {
        constexpr auto total = 836.0f;
        constexpr auto band = (total - 2.0f * filterWidth - 5.0f * slotGap) / 4.0f;
        const auto i = (int) s;
        const auto x = 12.0f + (i == 0 ? 0.0f : filterWidth + slotGap + (float) (i - 1) * (band + slotGap));
        return { x, slotCardsTop, s == Slot::hpf || s == Slot::lpf ? filterWidth : band, bottom - slotCardsTop };
    }
    inline constexpr float slotRowPitch = 60.0f;
    inline R slotRow (Slot s, int row)
    {
        const auto c = slotCard (s);
        return { c.getX() + 10.0f, c.getY() + cardTitleHeight + 8.0f + (float) row * slotRowPitch, c.getWidth() - 20.0f, rowHeight };
    }
    inline R shapeChip (Slot s)
    {
        const auto c = slotCard (s);
        return { c.getRight() - 8.0f - 48.0f, c.getY() + 7.0f, 48.0f, 18.0f };
    }

    // Right: the meters over Drive with its Auto Gain switch, Output, Tolerance and Noise.
    inline constexpr int outputRows = 4;
    inline constexpr float outputRowPitch = 56.0f, driveCaptionHeight = 14.0f, autoGainPitch = 28.0f;
    inline R meters()
    {
        const auto c = outputCard();
        // Two bars, centred in a card as wide as the siblings' three need.
        constexpr auto inset = 30.0f;
        return { c.getX() + cardPad + inset, c.getY() + cardTitleHeight + 4.0f, c.getWidth() - 2.0f * cardPad - inset,
                 c.getHeight() - cardTitleHeight - 4.0f - 16.0f - (float) outputRows * outputRowPitch - driveCaptionHeight - autoGainPitch };
    }
    inline R outputRow (int row)
    {
        const auto c = outputCard();
        // Drive's row is taller: its caption prints the level in the circuit.
        return { c.getX() + cardPad, meters().getBottom() + 16.0f + (float) row * outputRowPitch + (row > 0 ? driveCaptionHeight + autoGainPitch : 0.0f), c.getWidth() - 2.0f * cardPad, rowHeight + (row == 0 ? 10.0f : 0.0f) };
    }
    inline R autoGainRow()    { return outputRow (0).translated (0.0f, outputRowPitch + driveCaptionHeight - 8.0f).withHeight (22.0f); }
    inline R autoGainSwitch() { return autoGainRow().withTrimmedLeft (autoGainRow().getWidth() - 58.0f); }
}

} // namespace viridian::ui
