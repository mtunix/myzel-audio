#include "ui/ScopeView.h"

#include "common/ui/workbench/Raster.h"
#include "common/ui/workbench/Widgets.h"
#include "dsp/chain/GalenaChain.h"
#include "plugin/Parameters.h"

namespace galena::ui
{

namespace
{
    std::int64_t floorDiv (std::int64_t a, std::int64_t b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }
    std::int64_t ceilDiv (std::int64_t a, std::int64_t b) { return -floorDiv (-a, b); }

    int ringIndex (std::int64_t column, int columns)
    {
        return (int) (((column % columns) + columns) % columns);
    }

    float dbToLinear (float db) { return std::pow (10.0f, db / 20.0f); }
}

//==============================================================================
ColumnMap ColumnMap::make (float seconds, double recordsPerSecond, int columns)
{
    ColumnMap m;
    m.columns = std::max (1, columns);
    m.span = std::max<std::int64_t> (1, (std::int64_t) std::llround (seconds * recordsPerSecond));
    m.minRecords = std::max (1, (int) std::lround (envelopeSeconds * recordsPerSecond));
    return m;
}

std::int64_t ColumnMap::columnOf (std::int64_t record) const noexcept
{
    return floorDiv (record * columns, span);
}

std::int64_t ColumnMap::firstRecordOf (std::int64_t column) const noexcept
{
    return ceilDiv (column * span, columns);
}

std::pair<std::int64_t, std::int64_t> ColumnMap::recordsOf (std::int64_t column) const noexcept
{
    // Narrower than the envelope: the window reaches back from the column's end, so an attack is not drawn early.
    const auto a = firstRecordOf (column), b = firstRecordOf (column + 1);
    return { std::min (a, b - minRecords), b };
}

std::int64_t ColumnMap::endColumn (std::int64_t newestRecord) const noexcept
{
    return columnOf (newestRecord + 1) - 1;
}

//==============================================================================
ScopeGeometry ScopeGeometry::forBounds (juce::Rectangle<float> area)
{
    ScopeGeometry g;
    const auto half = area.getHeight() * 0.5f;
    // 0 dBFS 10 px inside the edges (the mock), less on a low scope; an over shows in what is left.
    const auto margin = juce::jlimit (4.0f, 10.0f, half * 0.08f);
    g.mid = area.getY() + std::round (half);
    g.amplitude = std::max (1.0f, std::round (half - margin));
    return g;
}

ScopeGeometry::Levels ScopeGeometry::levels() const
{
    Levels shown { { 0.0f, -6.0f, -12.0f, -18.0f, -24.0f }, 3 };
    while (shown.count < 5)
    {
        const auto db = shown.db[(size_t) shown.count];
        if ((dbToLinear (db + 6.0f) - dbToLinear (db)) * amplitude < 13.0f)
            break;
        ++shown.count;
    }
    return shown;
}

//==============================================================================
ScopeView::ScopeView (GalenaController& c, ScopeModel& m)
    : controller (c), model (m)
{
    setOpaque (true);
    setTitle ("Scope");
    setDescription (helpFor ("scope").text);
}

ScopeView::~ScopeView()
{
    if (editing)
        controller.endEdit (params::ceiling);
}

std::unique_ptr<juce::AccessibilityHandler> ScopeView::createAccessibilityHandler()
{
    // A picture: the Ceiling's lines are the knob's parameter, which the knob alone offers (PLAN.md, UI).
    return std::make_unique<juce::AccessibilityHandler> (*this, juce::AccessibilityRole::image);
}

float ScopeView::ceilingLinear() const
{
    return dsp::GalenaChain::ceilingFor (controller.plain (params::ceiling));
}

ScopeView::CacheKey ScopeView::keyFor (float scale) const
{
    const auto columns = std::max (1, juce::roundToInt ((float) getWidth() * scale));
    const auto map = ColumnMap::make (controller.getScopeWindow(), model.recordsPerSecond(), columns);
    return { getWidth(), getHeight(), columns, scale, map, theme::currentName(), model.generation() };
}

void ScopeView::ask()
{
    ++repaintsAsked;
    repaint();
}

void ScopeView::update()
{
    const auto scale = cached.scale > 0.0f ? cached.scale : 1.0f;
    const auto key = keyFor (scale);
    const auto end = key.map.endColumn (model.newest());
    const auto ceiling = controller.plain (params::ceiling);

    // A window of silence scrolling over silence draws the same picture: a stopped transport repaints nothing.
    const auto blank = model.lastAudible() < std::max (key.map.recordsOf (askedEnd - key.columns + 1).first, model.oldest());
    const auto moved = end != askedEnd && ! blank;

    // Against what was last asked for: a repaint still pending covers it.
    if (! (key == asked) || moved || ! juce::exactlyEqual (ceiling, shownCeiling))
    {
        asked = key;
        askedEnd = end;
        shownCeiling = ceiling;
        ask();
    }
}

void ScopeView::bringUpToDate (float scale)
{
    const auto key = keyFor (scale);
    const auto rows = std::max (1, juce::roundToInt ((float) getHeight() * scale));
    const auto end = key.map.endColumn (model.newest());
    const auto shift = end - drawnEnd;

    auto draw = [&] (std::int64_t from, std::int64_t to)
    {
        juce::Image::BitmapData bits (image, juce::Image::BitmapData::readWrite);
        drawColumns (bits, key, from, to);
    };

    if (! (key == cached) || ! image.isValid() || shift < 0 || shift >= key.columns)
    {
        image = opaque::make (key.columns, rows, scale);
        draw (end - key.columns + 1, end);
        cached = key;
        ++rebuilds;
    }
    else if (shift > 0)
    {
        // A ring: column c lives at c mod columns, each whole in itself, so a scroll draws only the new ones.
        draw (drawnEnd + 1, end);
    }

    drawnEnd = end;
}

void ScopeView::drawColumns (juce::Image::BitmapData& bits, const CacheKey& key, std::int64_t firstColumn, std::int64_t lastColumn)
{
    const auto& t = theme::current();
    const auto& map = key.map;
    const auto scale = key.scale;
    const auto geo = geometry();

    // In the image's physical rows.
    const auto mid = geo.mid * scale, amp = geo.amplitude * scale, line = scale;
    auto row = [&] (float linear) { return mid - linear * amp; };

    const auto canvas = t.canvas.getPixelARGB(), grid = t.lineSoft.getPixelARGB(), zero = t.zeroLine.getPixelARGB();
    const auto signal = t.signal.getPixelARGB(), core = t.signalCore.getPixelARGB();
    const std::array<juce::PixelARGB, 2> removed { t.accentFill.withMultipliedAlpha (0.9f).getPixelARGB(),
                                                   t.accentFill.withMultipliedAlpha (theme::bypassedRemovedAlpha).getPixelARGB() };
    const std::array<juce::PixelARGB, 2> edge { t.removedEdge.getPixelARGB(),
                                                t.removedEdge.withMultipliedAlpha (theme::bypassedRemovedAlpha).getPixelARGB() };
    const auto edged = t.removedEdge.getAlpha() > 0;
    const auto coreFrom = 4.0f * scale;     // under 4 px the core and the peak merge: one tone

    std::array<float, 8> gridRows {};
    auto gridCount = 0;
    for (const auto db : geo.levels())
        if (db < 0.0f)
            for (const auto sign : { 1.0f, -1.0f })
                gridRows[(size_t) gridCount++] = row (sign * dbToLinear (db));

    auto span = [&] (int x, float y0, float y1, juce::PixelARGB colour) { raster::blendSpan (bits, x, y0, y1, colour); };

    struct Column
    {
        bool any = false;
        float keptUp = 0.0f, keptDown = 0.0f, rms = 0.0f;      // the kept signal's extent above and below the centre, its RMS
        float removedUp = 0.0f, removedDown = 0.0f;            // the input's, where it reached the knee and passed the kept
        bool cutLive = false;                                  // a record that cut was read with Bypass off
    };

    auto summarise = [&] (std::int64_t c)
    {
        Column col;
        auto [a, b] = map.recordsOf (c);
        a = std::max (a, model.oldest());
        b = std::min (b, model.newest() + 1);
        auto power = 0.0f;
        for (auto r = a; r < b; ++r)
        {
            const auto& rec = model.record (r);
            col.any = true;
            col.keptUp = std::max (col.keptUp, rec.keptTop);
            col.keptDown = std::max (col.keptDown, -rec.keptBottom);
            power += rec.keptRms * rec.keptRms;
            // Only an input past the knee of the mode it was clipped in can have lost anything.
            if (rec.cutTop)
                col.removedUp = std::max (col.removedUp, rec.inTop);
            if (rec.cutBottom)
                col.removedDown = std::max (col.removedDown, -rec.inBottom);
            col.cutLive = col.cutLive || ((rec.cutTop || rec.cutBottom) && ! rec.bypassed);
        }
        // The core is the RMS over the column's records, as one window, not the loudest record's.
        col.rms = b > a ? std::sqrt (power / (float) (b - a)) : 0.0f;
        col.removedUp = col.removedUp > col.keptUp ? col.removedUp : 0.0f;
        col.removedDown = col.removedDown > col.keptDown ? col.removedDown : 0.0f;
        return col;
    };

    // The removed part's outer edge (Light: its fill reads too faint on the paper), joined to the column before so a
    // steep flank stays outlined; none on a removed part thinner than the edge.
    auto edgeOf = [&] (float outer, float inner) { return edged && outer > 0.0f && (outer - inner) * amp >= line ? outer : -1.0f; };
    const auto before = summarise (firstColumn - 1);
    auto previousUp = edgeOf (before.removedUp, before.keptUp), previousDown = edgeOf (before.removedDown, before.keptDown);

    for (auto c = firstColumn; c <= lastColumn; ++c)
    {
        const auto x = ringIndex (c, key.columns);
        raster::fillColumn (bits, x, canvas);
        for (int i = 0; i < gridCount; ++i)
            span (x, gridRows[(size_t) i] - line * 0.5f, gridRows[(size_t) i] + line * 0.5f, grid);
        for (const auto y : { row (1.0f), row (-1.0f) })
            span (x, y - line * 0.5f, y + line * 0.5f, zero);

        const auto col = summarise (c);
        const auto edgeUp = edgeOf (col.removedUp, col.keptUp), edgeDown = edgeOf (col.removedDown, col.keptDown);
        const auto upBefore = std::exchange (previousUp, edgeUp), downBefore = std::exchange (previousDown, edgeDown);

        if (col.any)
        {
            // Bypass dims what was read while it was on: what Galena would have taken.
            const size_t dim = col.cutLive ? 0 : 1;
            if (col.removedUp > 0.0f)
                span (x, row (col.removedUp), row (col.keptUp), removed[dim]);
            if (col.removedDown > 0.0f)
                span (x, row (-col.keptDown), row (-col.removedDown), removed[dim]);

            if (edgeUp > 0.0f)
            {
                const auto outer = std::max (edgeUp, upBefore), inner = upBefore > 0.0f ? std::min (edgeUp, upBefore) : edgeUp;
                span (x, row (outer), row (inner) + line, edge[dim]);
            }
            if (edgeDown > 0.0f)
            {
                const auto outer = std::max (edgeDown, downBefore), inner = downBefore > 0.0f ? std::min (edgeDown, downBefore) : edgeDown;
                span (x, row (-inner) - line, row (-outer), edge[dim]);
            }

            // The peak around its RMS core, each pixel drawn once but for the two the core's edges share.
            const auto up = col.keptUp * amp, down = col.keptDown * amp;
            const auto coreUp = up >= coreFrom ? std::min (col.rms * amp, up) : 0.0f;
            const auto coreDown = down >= coreFrom ? std::min (col.rms * amp, down) : 0.0f;
            span (x, mid - up, std::ceil (mid - coreUp), signal);
            span (x, std::floor (mid + coreDown), mid + down, signal);
            if (coreUp + coreDown > 0.0f)
                span (x, mid - coreUp, mid + coreDown, core);
        }

        span (x, mid - line * 0.5f, mid + line * 0.5f, zero);
    }
}

void ScopeView::paint (juce::Graphics& g)
{
    ++paints;
    const auto scale = std::max (0.25f, g.getInternalContext().getPhysicalPixelScaleFactor());
    bringUpToDate (scale);

    // The ring, drawn in two pieces from the left edge's column.
    const auto columns = cached.columns;
    const auto p0 = ringIndex (drawnEnd - columns + 1, columns);
    auto blit = [&] (int from, int width, int at)
    {
        if (width > 0)
            opaque::draw (g, image.getClippedImage ({ from, 0, width, image.getHeight() }), at, 0, scale);
    };
    blit (p0, columns - p0, 0);
    blit (0, p0, columns - p0);

    paintOverlay (g, scale);
}

void ScopeView::paintOverlay (juce::Graphics& g, float)
{
    const auto& t = theme::current();
    const auto geo = geometry();
    const auto bounds = getLocalBounds().toFloat();

    // The level labels at the right: 0 under the top line, the others over theirs.
    const auto labelFont = fonts->mono (type::axis);
    for (const auto db : geo.levels())
    {
        const auto top = db > -0.5f;
        const auto text = top ? juce::String ("0") : withMinus (juce::String (juce::roundToInt (db)));
        const auto w = labels.widthOf (text, labelFont) + 6.0f;
        const auto y = geo.yOf (dbToLinear (db));
        const auto area = top ? juce::Rectangle<float> (bounds.getRight() - 6.0f - w, y + 2.0f, w, 12.0f)
                              : juce::Rectangle<float> (bounds.getRight() - 6.0f - w, y - 13.0f, w, 12.0f);
        // On a backing of the canvas: the newest signal runs under the labels.
        labels.draw (g, area, text, t.canvas.withAlpha (0.85f), t.secondary, labelFont, 3.0f);
    }

    // The Ceiling: a dashed line at +c and at −c, the chip on the upper one.
    const auto c = ceilingLinear();
    lineYs = { std::round (geo.yOf (c)) + 0.5f, std::round (geo.yOf (-c)) + 0.5f };
    for (size_t i = 0; i < 2; ++i)
        dashes[i].draw (g, 0.0f, bounds.getRight(), lineYs[i], 1.5f, t.accentText);

    const auto text = controller.text (params::ceiling);
    const auto font = fonts->monoMedium (type::control);
    const auto w = chips.widthOf (text, font) + 14.0f;
    chip = { bounds.getRight() - 40.0f - w, lineYs[0] - 9.0f, w, 18.0f };
    chip.setY (juce::jlimit (2.0f, std::max (2.0f, bounds.getBottom() - 20.0f), chip.getY()));
    chips.draw (g, chip, text, t.accentFill, t.onAccent, font, chip.getHeight() * 0.5f);

    // Round corners (the mock's card), the window's ground behind them.
    if (cornersFor != getLocalBounds())
    {
        cornersFor = getLocalBounds();
        corners.clear();
        const auto r = corner;
        const auto box = bounds;
        for (const auto& [x, y, sx, sy] : { std::tuple (box.getX(), box.getY(), 1.0f, 1.0f), std::tuple (box.getRight(), box.getY(), -1.0f, 1.0f),
                                            std::tuple (box.getX(), box.getBottom(), 1.0f, -1.0f),
                                            std::tuple (box.getRight(), box.getBottom(), -1.0f, -1.0f) })
        {
            juce::Path p;
            p.startNewSubPath (x, y);
            p.lineTo (x + sx * r, y);
            p.quadraticTo (x, y, x, y + sy * r);
            p.closeSubPath();
            corners.addPath (p);
        }
    }
    g.setColour (t.background);
    g.fillPath (corners);
}

//==============================================================================
bool ScopeView::grabs (juce::Point<float> p) const
{
    if (chip.expanded (2.0f).contains (p))
        return true;
    return std::abs (p.y - lineYs[0]) <= grab || std::abs (p.y - lineYs[1]) <= grab;
}

void ScopeView::showHelp (bool overLine)
{
    const auto h = overLine ? withHint (controller.help (params::ceiling), "drag either line, double-click to reset") : controller.help ("scope");
    reportHelp (*this, h, true, false);
    helpShown = true;
}

void ScopeView::mouseMove (const juce::MouseEvent& e)
{
    const auto over = grabs (e.position);
    setMouseCursor (over ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::NormalCursor);
    showHelp (over);
}

void ScopeView::mouseExit (const juce::MouseEvent&)
{
    if (helpShown && ! dragging)
    {
        reportHelp (*this, {}, false, false);
        helpShown = false;
    }
}

void ScopeView::mouseDown (const juce::MouseEvent& e)
{
    if (press.blocks (e))
        return;

    endDrag();
    if (! grabs (e.position) || e.mods.isPopupMenu())
        return;

    // The gesture begins once the pointer moves (a click or a double-click is no edit).
    const auto upper = chip.expanded (2.0f).contains (e.position) || std::abs (e.position.y - lineYs[0]) <= std::abs (e.position.y - lineYs[1]);
    dragging = true;
    press.take (e);
    dragUpper = upper;
    grabOffset = (upper ? lineYs[0] : lineYs[1]) - e.position.y;
    fine = false;
}

void ScopeView::mouseDrag (const juce::MouseEvent& e)
{
    if (! dragging || ! press.owns (e))
        return;

    if (! editing)
    {
        if (e.getDistanceFromDragStart() < 3)
            return;
        editing = true;
        controller.beginEdit (params::ceiling);
    }

    const auto geo = geometry();

    // Shift going down or up moves nothing: the drag goes on from where the line is, which a fine drag or the range's end
    // has parted from the pointer.
    if (e.mods.isShiftDown() != fine)
    {
        fine = e.mods.isShiftDown();
        fineStartDb = controller.plain (params::ceiling);
        const auto linear = dbToLinear (fineStartDb);
        grabOffset = geo.yOf (dragUpper ? linear : -linear) - e.position.y;
        return;
    }

    // Held at the Ceiling's lowest: near the centre line the dB run off to minus infinity, which a fine drag would follow.
    const auto y = e.position.y + grabOffset;
    const auto linear = (dragUpper ? geo.mid - y : y - geo.mid) / geo.amplitude;
    const auto wanted = std::max (params::ceilingMinDb, linear > 0.0f ? 20.0f * std::log10 (linear) : params::ceilingMinDb);
    const auto db = fine ? fineStartDb + (wanted - fineStartDb) * interaction::fineFactor : wanted;
    auto& p = controller.parameter (params::ceiling);
    p.setValueNotifyingHost (p.convertTo0to1 (juce::jlimit (params::ceilingMinDb, 0.0f, db)));
    repaint();
}

void ScopeView::mouseUp (const juce::MouseEvent& e)
{
    if (press.owns (e))
        endDrag();
}

void ScopeView::endDrag()
{
    if (editing)
        controller.endEdit (params::ceiling);

    editing = false;
    dragging = false;
    press.release();
}

void ScopeView::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (! press.blocks (e) && grabs (e.position))
        controller.resetToDefault (params::ceiling);
}

} // namespace galena::ui
