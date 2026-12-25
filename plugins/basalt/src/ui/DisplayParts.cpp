#include "ui/DisplayParts.h"

#include "plugin/Parameters.h"

namespace basalt::ui
{

bool DisplayDrag::press (const juce::MouseEvent& e, const char* parameterId)
{
    if (blocks (e))
        return false;
    end();
    controller.endBursts();
    id = parameterId;
    owner.take (e);
    return true;
}

void DisplayDrag::drag (const juce::MouseEvent& e, float wanted)
{
    if (id == nullptr || ! isFrom (e))
        return;

    if (! editing)
    {
        if (e.getDistanceFromDragStart() < 3)
            return;
        editing = true;
        fine = false;
        valueFrom = wantedFrom = 0.0f;
        controller.beginEdit (id);
    }

    if (e.mods.isShiftDown() != fine)
    {
        fine = e.mods.isShiftDown();
        valueFrom = controller.plain (id);
        wantedFrom = wanted;
    }

    auto& p = controller.parameter (id);
    const auto value = valueFrom + (wanted - wantedFrom) * (fine ? interaction::fineFactor : 1.0f);
    p.setValueNotifyingHost (p.convertTo0to1 (juce::jlimit (p.getNormalisableRange().start, p.getNormalisableRange().end, value)));
}

void DisplayDrag::end()
{
    if (editing)
        controller.endEdit (id);
    editing = false;
    id = nullptr;
    owner.release();
}

bool sameSettings (const dynamics::ModelParams& a, const dynamics::ModelParams& b)
{
    using juce::exactlyEqual;
    return exactlyEqual (a.curve.thresholdDb, b.curve.thresholdDb) && exactlyEqual (a.curve.inverseRatio, b.curve.inverseRatio) && exactlyEqual (a.curve.kneeDb, b.curve.kneeDb)
        && exactlyEqual (a.curve.rangeDb, b.curve.rangeDb) && exactlyEqual (a.floorDb, b.floorDb) && exactlyEqual (a.attackMs, b.attackMs)
        && exactlyEqual (a.releaseMs, b.releaseMs) && a.autoRelease == b.autoRelease;
}

void ThresholdLine::draw (juce::Graphics& g, const Ruler& ruler, float left, float right, float db, const juce::String& text, const Fonts& fonts,
                          bool withChip)
{
    const auto& t = theme::current();
    lineY = std::round (ruler.yOf (db)) + 0.5f;
    dash.draw (g, left, right, lineY, 1.5f, t.accentText);

    chip = {};
    if (withChip)
    {
        const auto font = fonts.monoMedium (type::control);
        const auto w = chips.widthOf (text, font) + 14.0f;
        chip = { left + 10.0f, juce::jlimit (2.0f, std::max (2.0f, ruler.bottom - 18.0f), lineY - 9.0f), w, 18.0f };
        chips.draw (g, chip, text, t.accentFill, t.onAccent, font, 9.0f);
    }
}

bool ThresholdLine::grabs (juce::Point<float> p) const noexcept
{
    return std::abs (p.y - lineY) <= grab || (! chip.isEmpty() && chip.expanded (2.0f).contains (p));
}

void drawRulerLabels (juce::Graphics& g, ChipCache& cache, const Fonts& fonts, const Ruler& ruler, float right, int every)
{
    const auto& t = theme::current();
    const auto font = fonts.mono (type::axis);
    for (int db = 0; db > (int) Ruler::lowDb; db -= every)
    {
        const auto text = db == 0 ? juce::String ("0") : withMinus (juce::String (db));
        const auto w = cache.widthOf (text, font) + 6.0f;
        const auto y = ruler.yOf ((float) db);
        cache.draw (g, { right - 4.0f - w, y + 2.0f, w, 12.0f }, text, t.canvas.withAlpha (0.8f), t.secondary, font, 3.0f);
    }
}

juce::String figure (float db)
{
    return withMinus (std::abs (db) < 0.05f ? juce::String ("0.0") : juce::String (db, 1));
}

juce::Font capsFont (const Fonts& fonts)
{
    return fonts.sansMedium (type::caps).withExtraKerningFactor (0.1f);
}

} // namespace basalt::ui
