#include "ui/TimelineView.h"

#include "common/ui/workbench/Raster.h"
#include "plugin/Parameters.h"

namespace basalt::ui
{

namespace
{
    int ringIndex (std::int64_t column, int columns) { return (int) (((column % columns) + columns) % columns); }
}

TimelineView::TimelineView (BasaltController& c, DisplayModel& m)
    : controller (c), model (m), edit (c)
{
    setOpaque (true);
    setTitle ("Timeline");
    setDescription (helpFor ("timeline").text);
}

std::unique_ptr<juce::AccessibilityHandler> TimelineView::createAccessibilityHandler()
{
    // A picture: its line is the Threshold knob's parameter, which the knob alone offers.
    return std::make_unique<juce::AccessibilityHandler> (*this, juce::AccessibilityRole::image);
}

TimelineView::CacheKey TimelineView::keyFor (float scale) const
{
    const auto columns = std::max (1, juce::roundToInt ((float) getWidth() * scale));
    return { getWidth(), getHeight(), scale, ColumnMap::make (controller.getZoom(), model.recordsPerSecond(), columns),
             theme::currentName(), model.generation(), controller.keyDiffers() };
}

void TimelineView::update()
{
    const auto key = keyFor (cached.scale > 0.0f ? cached.scale : 1.0f);
    const auto end = key.map.endColumn (model.newest());
    const auto threshold = controller.plain (params::threshold);

    // A window of silence scrolling over silence draws the same picture: a stopped transport repaints nothing.
    const auto blank = model.lastAudible() < std::max (key.map.recordsOf (askedEnd - key.map.columns + 1).first, model.oldest());
    const auto moved = end != askedEnd && ! blank;

    if (! (key == asked) || moved || ! juce::exactlyEqual (threshold, shownThreshold))
    {
        asked = key;
        askedEnd = end;
        shownThreshold = threshold;
        ++repaintsAsked;
        repaint();
    }
}

TimelineView::Column TimelineView::summarise (const ColumnMap& map, std::int64_t c) const
{
    Column col;
    auto [a, b] = map.recordsOf (c);
    a = std::max (a, model.oldest());
    b = std::min (b, model.newest() + 1);
    if (b <= a)
        return col;

    auto in = 0.0f, out = 0.0f, key = 0.0f, power = 0.0f;
    for (auto r = a; r < b; ++r)
    {
        const auto& rec = model.record (r);
        in = std::max (in, rec.inPeak);
        out = std::max (out, rec.outPeak);
        key = std::max (key, rec.keyPeak);
        power += rec.inPower;
        col.reduction = std::max (col.reduction, rec.reductionDb);
        col.lift = std::max (col.lift, rec.liftDb);
        col.live = col.live || ! rec.bypassed;
    }
    col.any = true;
    col.in = toDb (in);
    col.out = toDb (out);
    col.key = toDb (key);
    col.rms = powerToDb (power / (float) (b - a));
    return col;
}

void TimelineView::bringUpToDate (float scale)
{
    const auto key = keyFor (scale);
    const auto columns = key.map.columns;
    const auto end = key.map.endColumn (model.newest());
    const auto shift = end - drawnEnd;

    const auto draw = [&] (std::int64_t from, std::int64_t to)
    {
        juce::Image::BitmapData bits (image, juce::Image::BitmapData::readWrite);
        drawColumns (bits, key, from, to);
    };

    if (! (key == cached) || ! image.isValid() || shift < 0 || shift >= columns)
    {
        image = opaque::make (columns, std::max (1, juce::roundToInt ((float) getHeight() * scale)), scale);
        draw (end - columns + 1, end);
        cached = key;
        ++rebuilds;
    }
    else if (shift > 0)
    {
        draw (drawnEnd + 1, end);
    }
    drawnEnd = end;
}

void TimelineView::drawColumns (juce::Image::BitmapData& bits, const CacheKey& key, std::int64_t firstColumn, std::int64_t lastColumn)
{
    const auto& t = theme::current();
    const auto r = ruler();
    const auto scale = key.scale;
    const auto top = r.top * scale, bottom = r.bottom * scale;
    const auto row = [&] (float db) { return r.yOf (db) * scale; };

    const auto canvas = t.canvas.getPixelARGB(), grid = t.lineSoft.getPixelARGB(), zero = t.zeroLine.getPixelARGB();
    const auto signal = t.signal.withMultipliedAlpha (theme::peakAlpha).getPixelARGB(), core = t.signal.getPixelARGB(), output = t.text.getPixelARGB();
    const auto keyInk = t.category (0).text.getPixelARGB();
    const auto pair = [] (juce::Colour c, float alpha) { return std::array { c.withMultipliedAlpha (alpha).getPixelARGB(),
                                                                            c.withMultipliedAlpha (alpha * theme::bypassedAlpha).getPixelARGB() }; };
    const auto cutFill = pair (t.accentFill, theme::reductionAlpha), cutInk = pair (t.accentText, 1.0f);
    const auto liftFill = pair (t.secondFill, theme::reductionAlpha), liftInk = pair (t.secondText, 1.0f);

    std::array<float, 10> gridRows {};
    auto gridCount = 0;
    for (auto db = -r.gridStep(); db > (int) Ruler::lowDb; db -= r.gridStep())
        gridRows[(size_t) gridCount++] = row ((float) db);

    const auto span = [&] (int x, float y0, float y1, juce::PixelARGB colour) { raster::blendSpan (bits, x, y0, y1, colour); };

    // A line through the columns: each draws from its neighbour's height to its own.
    const auto trace = [&] (int x, float y, float before, float thickness, juce::PixelARGB colour)
    {
        span (x, std::min (y, before) - 0.5f * thickness, std::max (y, before) + 0.5f * thickness, colour);
    };

    auto before = summarise (key.map, firstColumn - 1);
    for (auto c = firstColumn; c <= lastColumn; ++c)
    {
        const auto x = ringIndex (c, key.map.columns);
        raster::fillColumn (bits, x, canvas);
        for (int i = 0; i < gridCount; ++i)
            span (x, gridRows[(size_t) i] - 0.5f * scale, gridRows[(size_t) i] + 0.5f * scale, grid);

        const auto col = summarise (key.map, c);
        if (col.any)
        {
            const auto peakTop = row (col.in), coreTop = std::max (peakTop, row (col.rms));
            span (x, peakTop, coreTop, signal);
            span (x, coreTop, bottom, core);

            const size_t dim = col.live ? 0 : 1;
            if (col.reduction > 0.02f)
                span (x, top, row (-col.reduction), cutFill[dim]);
            if (col.lift > 0.02f)
                span (x, row (Ruler::lowDb + col.lift), bottom, liftFill[dim]);

            const auto known = before.any ? before : col;
            if (key.keyLine && std::max (col.key, known.key) > Ruler::lowDb)
                trace (x, row (col.key), row (known.key), scale, keyInk);
            if (std::max (col.out, known.out) > Ruler::lowDb)
                trace (x, row (col.out), row (known.out), 1.25f * scale, output);
            if (std::max (col.reduction, known.reduction) > 0.02f)
                trace (x, row (-col.reduction), row (-known.reduction), 1.5f * scale, cutInk[dim]);
            if (std::max (col.lift, known.lift) > 0.02f)
                trace (x, row (Ruler::lowDb + col.lift), row (Ruler::lowDb + known.lift), 1.5f * scale, liftInk[dim]);
        }
        before = col;

        span (x, top - 0.5f * scale, top + 0.5f * scale, zero);
        span (x, bottom, (float) bits.height, canvas);
        span (x, bottom - 0.5f * scale, bottom + 0.5f * scale, zero);
    }
}

void TimelineView::paint (juce::Graphics& g)
{
    const auto scale = std::max (0.25f, g.getInternalContext().getPhysicalPixelScaleFactor());
    bringUpToDate (scale);

    const auto columns = cached.map.columns;
    const auto first = ringIndex (drawnEnd - columns + 1, columns);
    const auto blit = [&] (int from, int width, int at)
    {
        if (width > 0)
            opaque::draw (g, image.getClippedImage ({ from, 0, width, image.getHeight() }), at, 0, scale);
    };
    blit (first, columns - first, 0);
    blit (0, first, columns - first);

    paintOverlay (g);
}

void TimelineView::paintOverlay (juce::Graphics& g)
{
    const auto& t = theme::current();
    const auto r = ruler();
    const auto width = (float) getWidth();

    drawRulerLabels (g, labels, *fonts, r, width, r.pxPerDb() * 6.0f >= 24.0f ? 6 : 12);

    // The time axis: a mark every second, or every two on a long or narrow window.
    const auto zoom = controller.getZoom();
    const auto perSecond = width / zoom;
    const auto every = perSecond >= 54.0f ? 1 : 2;
    const auto font = fonts->mono (type::axis);
    for (int s = 0; (float) s < zoom; s += every)
    {
        const auto x = width - (float) s * perSecond;
        const auto text = s == 0 ? juce::String ("now") : withMinus (juce::String (-s) + " s");
        const auto w = labels.widthOf (text, font) + 4.0f;
        if (s > 0)
        {
            g.setColour (t.zeroLine);
            g.fillRect (std::round (x), r.bottom, 1.0f, 4.0f);
        }
        const auto left = s == 0 ? x - w - 2.0f : x - 0.5f * w;
        if (left >= 0.0f)
            labels.draw (g, { left, r.bottom + 5.0f, w, 12.0f }, text, juce::Colours::transparentBlack, t.secondary, font, 0.0f);
    }

    line.draw (g, r, 0.0f, width, controller.plain (params::threshold), controller.text (params::threshold), *fonts, true);
}

//==============================================================================
void TimelineView::showHelp (bool overLine)
{
    reportHelp (*this, overLine ? withHint (controller.help (params::threshold), "drag the line, double-click to reset") : controller.help ("timeline"),
                true, false);
    helpShown = true;
}

void TimelineView::mouseMove (const juce::MouseEvent& e)
{
    const auto over = line.grabs (e.position);
    setMouseCursor (over ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::NormalCursor);
    showHelp (over);
}

void TimelineView::mouseExit (const juce::MouseEvent&)
{
    if (helpShown && ! edit.isPressed())
    {
        reportHelp (*this, {}, false, false);
        helpShown = false;
    }
}

void TimelineView::mouseDown (const juce::MouseEvent& e)
{
    if (! line.grabs (e.position) || e.mods.isPopupMenu())
        return;
    if (edit.press (e, params::threshold))
        grabOffset = line.y() - e.position.y;
}

void TimelineView::mouseDrag (const juce::MouseEvent& e)
{
    edit.drag (e, ruler().dbAt (e.position.y + grabOffset));
}

void TimelineView::mouseUp (const juce::MouseEvent& e)
{
    edit.release (e);
}

void TimelineView::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (! e.mods.isPopupMenu() && ! edit.blocks (e) && line.grabs (e.position))
        controller.resetToDefault (params::threshold);
}

} // namespace basalt::ui
