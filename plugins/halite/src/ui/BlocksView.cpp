#include "ui/BlocksView.h"

#include "common/ui/workbench/Widgets.h"
#include "plugin/PluginProcessor.h"
#include "ui/SidebarParts.h"

#include <algorithm>
#include <cmath>

namespace halite::ui
{

namespace
{
    namespace blocks = dsp::blocks;

    constexpr float chipHeight = 14.0f, chipGap = 5.0f;
    constexpr float roomForText = 56.0f;        // of plot height, as the Timeline's tags
    constexpr float roomForChips = 90.0f;       // lower, chips would cover the song: only what the hand is or was on has one
    constexpr float chipSpacing = 30.0f;        // px a block has on average before the chips drop out
    constexpr float roomForSibilance = 40.0f;   // px a second: with less, an ess's S is a spike of a pixel or two
    constexpr float coarsestDrag = 2.5f;        // px a dB at least, in a plot too low for its own scale

    /** The linear peak of a column's byte. */
    float amplitude (std::uint8_t peak)
    {
        static const auto table = []
        {
            std::array<float, 256> t {};
            for (size_t i = 1; i < t.size(); ++i)
                t[i] = juce::Decibels::decibelsToGain (blocks::toDb ((std::uint8_t) i), -200.0f);
            return t;
        }();
        return table[peak];
    }

    /** Diagonal lines over a column of a stretch nobody scanned; `pixel` counts from the song's start, so they move with it. */
    void hatch (juce::Image::BitmapData& bits, int x, std::int64_t pixel, float scale, juce::PixelARGB colour)
    {
        const auto period = std::max (4, juce::roundToInt (8.0f * scale)), width = std::max (1, juce::roundToInt (scale));
        const auto phase = (int) (((pixel % period) + period) % period);
        for (int y = -phase; y < bits.height; y += period)
            myzel::workbench::raster::blendSpan (bits, x, (float) y, (float) (y + width), colour);
    }

    /** What a block's tick in the overview is coloured by. */
    enum class Look
    {
        quiet,      // under the threshold
        off,
        cutting,
        touched     // cutting, with the user's hand on it
    };

    Look lookOf (const blocks::Block& b, float cutDb)
    {
        if (b.off)
            return Look::off;
        if (! BlocksModel::cuts (cutDb))
            return Look::quiet;
        return std::abs (b.trimDb) >= 0.05f ? Look::touched : Look::cutting;
    }

    juce::Colour inkOf (Look look)
    {
        const auto& t = theme::current();
        switch (look)
        {
            case Look::quiet:   return t.signal;
            case Look::off:     return t.secondary;
            case Look::cutting: return t.accentText;
            case Look::touched: return t.text;
        }
        return t.signal;
    }

    juce::String trimText (float db) { return scales::signedDb (db); }
}

BlocksView::BlocksView (HaliteController& c, BlocksModel& m)
    : controller (c), model (m), thresholds (*this, c)
{
    setTitle ("Blocks");
    setDescription (helpFor ("blocksView").text);
    setOpaque (true);
    setWantsKeyboardFocus (true);
    setMouseClickGrabsKeyboardFocus (false);    // a press takes the focus itself, without the ring
    thresholds.setEssOnly (true);
    thresholds.unitOf = [this] { return model.detection(); };
}

BlocksView::~BlocksView() = default;

//==============================================================================
scales::BlocksGeometry BlocksView::geometry() const
{
    return scales::BlocksGeometry::forBounds (getLocalBounds().toFloat(), model.detection());
}

scales::SongMap BlocksView::mapFor (float scale) const
{
    return scales::SongMap::make (model.start(), model.span(), geometry().timeline.plot.getWidth(), scale);
}

float BlocksView::cutBottom (const Block& b) const
{
    const auto geo = geometry().timeline;
    const auto shown = b.off ? model.automaticCutOf (b) - b.trimDb : model.cutOf (b);
    return geo.plot.getY() + juce::jlimit (0.0f, blocks::deepestCutDb, shown) * geo.cutPxPerDb;
}

template <typename Fn>
void BlocksView::forEachVisible (Fn&& fn, double beyondSeconds) const
{
    const auto& all = model.blocks();
    const auto width = (float) getWidth();
    const auto from = map.secondsAt (-edgeGrab - 2.0f) - beyondSeconds, to = map.secondsAt (width + edgeGrab + 2.0f) + beyondSeconds;
    for (auto b = std::partition_point (all.begin(), all.end(), [=] (const Block& x) { return x.end < from; }); b != all.end() && b->start <= to; ++b)
        fn (Item { &*b, map.xOf (b->start), map.xOf (b->end) });
}

std::optional<BlocksView::Item> BlocksView::itemAt (float x) const
{
    std::optional<Item> best;
    auto nearest = edgeGrab;
    forEachVisible ([&] (const Item& i)
    {
        const auto distance = std::max ({ i.x0 - x, x - i.x1, 0.0f });
        if (distance < nearest || (distance <= nearest && ! best.has_value()))
        {
            nearest = distance;
            best = i;
        }
    });
    return best;
}

BlocksView::Target BlocksView::targetAt (juce::Point<float> p) const
{
    const auto geo = geometry();
    if (geo.overview.contains (p))
        return { model.extent().isEmpty() ? Grab::none : Grab::overview, 0 };
    if (model.song().empty() || p.y > geo.timeline.plot.getBottom())
        return {};
    if (thresholds.chipArea (Band::ess).expanded (2.0f).contains (p))
        return { Grab::threshold, 0 };

    const auto item = itemAt (p.x);
    if (item.has_value())
    {
        // A block under 10 px wide has no room for edges to aim at: all of it is the body.
        const auto width = item->x1 - item->x0;
        const auto inside = std::min (edgeGrab, width * 0.25f);
        const auto edges = width >= 10.0f;
        const auto id = item->block->id;
        if (edges && p.x < item->x0 + inside)
            return { Grab::startEdge, id };
        if (edges && p.x > item->x1 - inside)
            return { Grab::endEdge, id };
        // The cut's own edge is the block's even where the threshold line crosses it.
        if (std::abs (p.y - cutBottom (*item->block)) <= edgeGrab)
            return { Grab::body, id };
    }

    if (thresholds.hit (p).has_value())
        return { Grab::threshold, 0 };
    return item.has_value() ? Target { Grab::body, item->block->id } : Target {};
}

float BlocksView::overviewX (double seconds) const
{
    const auto whole = model.extent();
    const auto area = geometry().overview;
    return area.getX() + (whole.isEmpty() ? 0.0f : (float) ((seconds - whole.getStart()) / whole.getLength()) * area.getWidth());
}

//==============================================================================
void BlocksView::ask (juce::Rectangle<int> area)
{
    if (area.isEmpty())
        area = getLocalBounds();
    ++repaintsAsked;
    repaint (area);
    askedArea.add (area);
}

void BlocksView::askPlayhead (float x, float overview)
{
    const auto geo = geometry();
    auto strip = [this] (float at, juce::Rectangle<float> part)
    {
        const auto area = juce::Rectangle<float> (at - 3.0f, part.getY(), 7.0f, part.getHeight()).getSmallestIntegerContainer().getIntersection (getLocalBounds());
        if (! area.isEmpty() && ! part.isEmpty())
            ask (area);
    };
    strip (x, geo.timeline.plot);
    strip (overview, geo.overview);
}

void BlocksView::tick (double dt)
{
    if (warningLeft > 0.0 && (warningLeft -= dt) <= 0.0)
    {
        warning.clear();
        ask();
    }
}

void BlocksView::showWarning (const juce::String& text)
{
    warning = text;
    warningLeft = 3.0;
    ask();
}

void BlocksView::update()
{
    // A drag whose edit something else ended (a session restored) has nothing left to do.
    if ((drag == Drag::trim || drag == Drag::edge) && ! model.isDragging())
        drag = Drag::dropped;

    const auto next = mapFor (imageKey.scale > 0.0f ? imageKey.scale : 1.0f);
    const auto& head = model.playhead();
    const std::array<float, 2> at { head.known ? next.xOf (head.seconds) : -100.0f,
                                    head.known && ! model.extent().isEmpty() ? overviewX (head.seconds) : -100.0f };
    const auto state = model.scan().state();
    const auto selectionMoved = model.selectionGeneration() != shownSelection;
    const auto changed = next != shownMap || model.generation() != shownGeneration || selectionMoved || state != shownState
                      || theme::currentName() != shownTheme || head.playing != shownPlaying;

    if (! changed && at == shownHead)
        return;

    const auto before = std::exchange (shownHead, at);
    map = shownMap = next;
    shownGeneration = model.generation();
    shownSelection = model.selectionGeneration();
    shownState = state;
    shownTheme = theme::currentName();
    shownPlaying = head.playing;

    if (changed)
    {
        ask();
        if (selectionMoved)
            if (auto* handler = getAccessibilityHandler())
                handler->notifyAccessibilityEvent (juce::AccessibilityEvent::valueChanged);
        return;
    }

    // Whole pixels: under one the line stands where it was drawn, near enough.
    askPlayhead (before[0], before[1]);
    askPlayhead (at[0], at[1]);
}

namespace
{
    bool sameColumn (const WaveColumn& a, const WaveColumn& b)
    {
        const auto same = [] (float x, float y) { return juce::exactlyEqual (x, y) || (std::isnan (x) && std::isnan (y)); };
        return a.any == b.any && same (a.in, b.in) && same (a.out, b.out) && same (a.core, b.core) && same (a.cut, b.cut) && same (a.harsh, b.harsh) && same (a.s, b.s);
    }
}

//==============================================================================
std::vector<WaveColumn> BlocksView::readColumns() const
{
    const auto& song = model.song();
    const auto low = geometry().timeline.sibilance.lowDb;
    const auto perPixel = map.secondsPerPixel, perColumn = blocks::columnSeconds;
    std::vector<WaveColumn> out ((size_t) map.pixels + 1);

    auto stretch = song.stretches.begin();
    auto known = [&] (std::int64_t c) -> const blocks::Column*
    {
        while (stretch != song.stretches.end() && stretch->endColumn() <= c)
            ++stretch;
        return stretch != song.stretches.end() && c >= stretch->firstColumn ? &stretch->columns[(size_t) (c - stretch->firstColumn)] : nullptr;
    };
    auto otherUnit = [&] (std::int64_t c)
    {
        return std::any_of (song.outdated.begin(), song.outdated.end(),
                            [=] (const blocks::Outdated& o) { return o.otherUnit && c >= o.firstColumn && c < o.endColumn; });
    };

    // The cut a column gets, itself drawn at its own place: where a pixel holds many, only an ess louder than what lies
    // around it shows as removed.
    auto block = song.blocks.begin();
    auto fadesNow = [&] { return blocks::fadesOf (song.blocks, (size_t) (block - song.blocks.begin()), song.options.fadeMs); };
    auto gainAt = [&] (std::int64_t c)
    {
        const auto t = ((double) c + 0.5) * perColumn;
        while (block != song.blocks.end() && block->end + 0.5 * fadesNow().out < t)
            ++block;
        if (block == song.blocks.end() || t < block->start - 0.5 * fadesNow().in)
            return 1.0f;
        return juce::Decibels::decibelsToGain (-scales::fadedCutDb (model.cutOf (*block), blocks::shareOf (*block, fadesNow(), song.options.curve, t)), -200.0f);
    };
    const auto withS = map.pixelsPerSecond() >= (double) roomForSibilance;

    for (size_t i = 0; i < out.size(); ++i)
    {
        auto& col = out[i];
        const auto t0 = (double) (map.firstPixel - 1 + (std::int64_t) i) * perPixel, t1 = t0 + perPixel;
        auto sum = 0.0f;
        auto n = 0;
        auto s = 0.0f;

        if (perPixel >= perColumn)
        {
            const auto a = (std::int64_t) std::floor (t0 / perColumn), b = std::max (a + 1, (std::int64_t) std::floor (t1 / perColumn));
            for (auto c = a; c < b; ++c)
                if (const auto* k = known (c))
                {
                    const auto peak = amplitude (k->peak), left = peak * gainAt (c);
                    col.in = std::max (col.in, peak);
                    col.out = std::max (col.out, left);
                    sum += left;
                    ++n;
                    s = std::max (s, (float) k->sibilance);
                }
        }
        else
        {
            // Zoomed in past the columns: straight lines between their middles.
            const auto at = 0.5 * (t0 + t1) / perColumn - 0.5;
            const auto a = (std::int64_t) std::floor (at);
            const auto f = (float) (at - (double) a);
            const auto* ka = known (a);
            const auto valueA = ka != nullptr ? amplitude (ka->peak) : 0.0f, levelA = ka != nullptr ? (float) ka->sibilance : 0.0f;
            const auto* kb = known (a + 1);
            const auto valueB = kb != nullptr ? amplitude (kb->peak) : 0.0f, levelB = kb != nullptr ? (float) kb->sibilance : 0.0f;
            const auto here = f < 0.5f ? ka : kb;
            if (here != nullptr)
            {
                n = 1;
                col.in = ka == nullptr ? valueB : kb == nullptr ? valueA : valueA + f * (valueB - valueA);
                s = levelA > 0.0f && levelB > 0.0f ? levelA + f * (levelB - levelA) : (f < 0.5f ? levelA : levelB);
            }
            // `known` only walks forward, and the next pixel may ask for this column again.
            if (stretch != song.stretches.begin() && (stretch == song.stretches.end() || a + 1 < stretch->firstColumn))
                --stretch;
        }

        col.any = n > 0;
        if (! col.any)
            continue;
        const auto db = 0.5f * s - 96.0f;
        if (withS && s > 0.0f && db >= low && (song.outdated.empty() || ! otherUnit ((std::int64_t) std::floor (0.5 * (t0 + t1) / perColumn))))
            col.s = db;
        col.core = perPixel >= perColumn ? sum / (float) n : col.in;
    }

    // The core is the level around a place, the peaks' average over some 40 ms: it runs calm inside the peak.
    const auto reach = std::max (1, juce::roundToInt (0.02 / perPixel));
    std::vector<float> levels (out.size() + 1, 0.0f);
    for (size_t i = 0; i < out.size(); ++i)
        levels[i + 1] = levels[i] + out[i].core;
    for (int i = 0; i < (int) out.size(); ++i)
    {
        const auto a = std::max (0, i - reach), b = std::min ((int) out.size(), i + reach + 1);
        out[(size_t) i].core = 0.62f * std::max (0.0f, levels[(size_t) b] - levels[(size_t) a]) / (float) (b - a);
    }

    // Each block's cut over the pixels it touches, at the point of each nearest the block's middle: a block narrower
    // than a pixel shows its whole cut.
    const auto thinnest = std::max (1.0, 1.5 * (double) map.scale) * perPixel;
    forEachVisible ([&] (const Item& item)
    {
        const auto& b = *item.block;
        const auto cut = model.cutOf (b);
        if (cut <= 0.0f)
            return;
        const auto length = b.end - b.start, middle = 0.5 * (b.start + b.end);
        const auto narrow = length < thinnest;
        const auto fades = blocks::fadesOf (song.blocks, (size_t) (item.block - song.blocks.data()), song.options.fadeMs);
        const auto reachOut = narrow ? 0.5 * thinnest : 0.5 * length + 0.5 * std::max (fades.in, fades.out);
        const auto first = (std::int64_t) std::floor ((middle - reachOut) / perPixel) - map.firstPixel + 1;
        const auto last = (std::int64_t) std::ceil ((middle + reachOut) / perPixel) - map.firstPixel + 1;
        for (auto i = std::max<std::int64_t> (0, first); i < std::min ((std::int64_t) out.size(), last); ++i)
        {
            const auto t0 = (double) (map.firstPixel - 1 + i) * perPixel;
            const auto t = juce::jlimit (t0, t0 + perPixel, middle);
            auto& col = out[(size_t) i];
            col.cut = std::max (col.cut, narrow ? cut : scales::fadedCutDb (cut, blocks::shareOf (b, fades, song.options.curve, t)));
        }
    }, 0.5 * song.options.fadeMs / 1000.0);

    // Zoomed out, the columns brought their own.
    for (auto& col : out)
    {
        if (perPixel >= perColumn)
            break;
        const auto gain = col.cut > 0.0f ? juce::Decibels::decibelsToGain (-col.cut, -200.0f) : 1.0f;
        col.out = col.in * gain;
        col.core *= gain;
    }
    return out;
}

std::vector<BlocksView::Ground> BlocksView::groundOf (const std::vector<WaveColumn>& columns) const
{
    const auto& outdated = model.song().outdated;
    std::vector<Ground> ground ((size_t) map.pixels, Ground::scanned);
    for (int i = 0; i < map.pixels; ++i)
    {
        const auto column = (std::int64_t) std::floor (((double) (map.firstPixel + i) + 0.5) * map.secondsPerPixel / blocks::columnSeconds);
        if (! columns[(size_t) i + 1].any)
            ground[(size_t) i] = Ground::unknown;
        else if (std::any_of (outdated.begin(), outdated.end(), [=] (const auto& o) { return o.otherUnit && column >= o.firstColumn && column < o.endColumn; }))
            ground[(size_t) i] = Ground::otherUnit;
    }
    return ground;
}

void BlocksView::drawPlot (bool sameView)
{
    const auto& t = theme::current();
    const auto geo = geometry();
    const auto scale = map.scale;
    const auto top = geo.overview.getBottom(), bottom = (float) getHeight();
    auto px = [scale] (float v) { return juce::roundToInt (v * scale); };

    const auto& plot = geo.timeline.plot;
    const auto empty = model.song().empty();
    const auto state = model.scan().state();
    auto columns = empty ? std::vector<WaveColumn> {} : readColumns();
    auto ground = empty ? std::vector<Ground> {} : groundOf (columns);

    // While the hand drags a block or the threshold only the columns it moves change: the rest of the image stands.
    const auto partly = sameView && ! empty && state == drawnState && ground == drawnGround && columns.size() == drawnColumns.size();
    if (! partly)
    {
        if (const auto height = px (bottom - top); plotImage.getWidth() != map.pixels || plotImage.getHeight() != height)
            plotImage = opaque::make (map.pixels, height, scale);
        juce::Graphics g (plotImage);
        g.fillAll (t.background);
    }

    const auto pps = map.pixelsPerSecond();
    const auto step = scales::timeStep (pps, 64.0f);
    const auto firstMark = (std::int64_t) std::ceil (map.secondsAt (0.0f) / step), lastMark = (std::int64_t) std::floor (map.secondsAt (plot.getWidth()) / step);
    std::vector<std::pair<Ground, juce::Range<float>>> gaps;    // the stretches in view where Auto works

    if (! empty)
    {
        std::vector<bool> marks ((size_t) map.pixels, false);
        const auto markWidth = std::max (1, juce::roundToInt (scale));
        for (auto k = firstMark; k <= lastMark; ++k)
        {
            const auto p = std::llround ((double) k * step / map.secondsPerPixel) - map.firstPixel;
            for (auto i = p; i < p + markWidth; ++i)
                if (i >= 0 && i < map.pixels)
                    marks[(size_t) i] = true;
        }

        juce::Image::BitmapData bits (plotImage, 0, px (plot.getY() - top), map.pixels, std::min (px (plot.getHeight()), plotImage.getHeight() - px (plot.getY() - top)),
                                      juce::Image::BitmapData::readWrite);
        WavePainter painter (bits, geo.timeline, scale);
        const auto lines = t.line.withAlpha (0.8f).getPixelARGB(), border = t.zeroLine.getPixelARGB();
        auto stands = [&] (size_t i) { return partly && sameColumn (columns[i], drawnColumns[i]); };

        for (int i = 0; i < map.pixels; ++i)
        {
            const auto& col = columns[(size_t) i + 1];
            if (stands ((size_t) i + 1) && stands ((size_t) i))
                continue;
            painter.startAfter (columns[(size_t) i]);
            painter.draw (i, col, marks[(size_t) i]);

            const auto pixel = map.firstPixel + i;
            if (const auto kind = ground[(size_t) i]; kind != Ground::scanned)
            {
                hatch (bits, i, pixel, scale, lines);
                if (gaps.empty() || gaps.back().first != kind || gaps.back().second.getEnd() < (float) i)
                    gaps.push_back ({ kind, { (float) i, (float) (i + 1) } });
                else
                    gaps.back().second.setEnd ((float) (i + 1));
            }
            if (i > 0 && col.any != columns[(size_t) i].any)
                myzel::workbench::raster::blendSpan (bits, i, 0.0f, (float) bits.height, border);
        }
    }

    juce::Graphics g (plotImage);
    g.addTransform (juce::AffineTransform::translation (0.0f, -top).scaled (scale));

    g.setColour (t.zeroLine);
    g.fillRect (0.0f, plot.getY(), (float) getWidth(), 1.0f);

    drawnColumns = std::move (columns);
    drawnGround = std::move (ground);
    drawnState = state;
    if (partly)
        return;
    ++rebuilds;

    // What works in the hatched stretches, where there is room to say it.
    const auto font = fonts->sans (type::label);
    g.setFont (font);
    for (const auto& [kind, gap] : gaps)
    {
        // Under a scan the hatching is what the playhead is about to fill.
        if (state == ScanState::scanning)
            break;
        const auto area = juce::Rectangle<float> (gap.getStart() / scale, plot.getCentreY() - 9.0f, gap.getLength() / scale, 18.0f);
        for (const auto* text : { kind == Ground::unknown ? "Not scanned: Auto works here" : "Other Detection: Auto works here", kind == Ground::unknown ? "Not scanned" : "Other Detection", "Auto" })
        {
            const auto w = textWidth (font, text) + 16.0f;
            if (w + 12.0f > area.getWidth())
                continue;
            const auto box = area.withSizeKeepingCentre (w, 18.0f);
            g.setColour (t.background);
            g.fillRoundedRectangle (box, 9.0f);
            g.setColour (t.secondary);
            g.drawText (text, box, juce::Justification::centred, false);
            break;
        }
    }

    // The time axis: song positions.
    g.setFont (fonts->mono (type::axis));
    g.setColour (t.secondary);
    for (auto k = firstMark; k <= lastMark && ! empty; ++k)
    {
        const auto text = scales::songTimeLabel ((double) k * step, step);
        const auto w = textWidth (g.getCurrentFont(), text) + 2.0f;
        const auto x = map.xOf ((double) k * step) - 0.5f * w;
        if (x >= 4.0f && x + w <= (float) getWidth() - 4.0f)
            g.drawText (text, juce::Rectangle<float> (x, bottom - 16.0f, w, 12.0f), juce::Justification::centred, false);
    }
}

void BlocksView::drawOverview (float scale)
{
    const auto& t = theme::current();
    const auto area = geometry().overview;
    const auto width = juce::roundToInt (area.getWidth() * scale), height = juce::roundToInt (area.getHeight() * scale);
    overviewImage = opaque::make (width, height, scale);
    {
        juce::Graphics g (overviewImage);
        g.fillAll (t.canvas);
    }

    const auto whole = model.extent();
    if (! whole.isEmpty())
    {
        juce::Image::BitmapData bits (overviewImage, juce::Image::BitmapData::readWrite);
        const auto perPixel = whole.getLength() / width;
        const auto centre = 0.5f * (float) height, half = centre - 3.0f * scale;
        const auto wave = t.signal.withAlpha (0.6f).getPixelARGB(), lines = t.line.withAlpha (0.8f).getPixelARGB();
        auto s = model.song().stretches.begin();
        const auto end = model.song().stretches.end();

        for (int x = 0; x < width; ++x)
        {
            const auto a = (std::int64_t) std::floor ((whole.getStart() + x * perPixel) / blocks::columnSeconds);
            const auto b = std::max (a + 1, (std::int64_t) std::floor ((whole.getStart() + (x + 1) * perPixel) / blocks::columnSeconds));
            while (s != end && s->endColumn() <= a)
                ++s;
            auto peak = 0.0f;
            auto any = false;
            for (auto c = a; s != end && c < b; ++c)
                if (c >= s->firstColumn && c < s->endColumn())
                {
                    peak = std::max (peak, amplitude (s->columns[(size_t) (c - s->firstColumn)].peak));
                    any = true;
                }
            if (any)
                myzel::workbench::raster::blendSpan (bits, x, centre - std::max (0.5f, std::min (peak, 1.0f) * half), centre + std::max (0.5f, std::min (peak, 1.0f) * half), wave);
            else
                hatch (bits, x, x, scale, lines);
        }

        // Every block as a tick as deep as its cut; the quiet ones first, so what cuts lies on top.
        for (const auto look : { Look::quiet, Look::off, Look::cutting, Look::touched })
        {
            const auto ink = inkOf (look).getPixelARGB();
            for (const auto& block : model.blocks())
            {
                const auto cut = model.cutOf (block);
                if (lookOf (block, cut) != look)
                    continue;
                const auto depth = look == Look::quiet || look == Look::off ? 4.0f * scale
                                                                              : 4.0f * scale + cut / blocks::deepestCutDb * ((float) height - 6.0f * scale);
                const auto x = (int) ((block.start - whole.getStart()) / perPixel);
                const auto wide = std::max (std::max (1, juce::roundToInt (scale)), juce::roundToInt ((block.end - block.start) / perPixel));
                for (int i = std::max (0, x); i < std::min (width, x + wide); ++i)
                    myzel::workbench::raster::blendSpan (bits, i, 0.0f, depth, ink);
            }
        }

        const auto caution = t.caution.getPixelARGB();
        for (const auto& place : model.olderPlaces())
            for (int i = std::max (0, (int) ((place.getStart() - whole.getStart()) / perPixel)); i < std::min (width, (int) ((place.getEnd() - whole.getStart()) / perPixel)); ++i)
                if (i % juce::roundToInt (6.0f * scale) < juce::roundToInt (3.0f * scale))
                    myzel::workbench::raster::blendSpan (bits, i, (float) height - 3.0f * scale, (float) height - scale, caution);
        for (const auto& place : model.scan().changedPlaces())
        {
            const auto x = (int) ((place.start - whole.getStart()) / perPixel);
            const auto wide = std::max (juce::roundToInt (3.0f * scale), juce::roundToInt ((place.end - place.start) / perPixel));
            for (int i = std::max (0, x); i < std::min (width, x + wide); ++i)
                myzel::workbench::raster::blendSpan (bits, i, (float) height - 4.0f * scale, (float) height - scale, caution);
        }
    }

    juce::Graphics g (overviewImage);
    g.setColour (t.lineSoft);
    g.fillRect (0, height - std::max (1, juce::roundToInt (scale)), width, std::max (1, juce::roundToInt (scale)));
}

void BlocksView::bringUpToDate (float scale)
{
    map = mapFor (scale);
    const ImageKey key { getWidth(), getHeight(), scale, map, theme::currentName(), model.generation() };
    if (! (key == imageKey) || ! plotImage.isValid())
    {
        auto before = imageKey;
        before.generation = key.generation;
        drawPlot (plotImage.isValid() && before == key);
        imageKey = key;
    }

    // The strip shows the whole song: scrolling and zooming leave it as it is.
    const auto overview = std::tuple (getWidth(), getHeight(), scale, theme::currentName(), model.generation());
    if (! geometry().overview.isEmpty() && (overview != overviewKey || ! overviewImage.isValid()))
    {
        drawOverview (scale);
        overviewKey = overview;
    }
}

//==============================================================================
void BlocksView::layOutChips()
{
    const auto threshold = thresholds.chipArea (Band::ess);
    const auto key = std::tuple (imageKey, model.selectionGeneration(), hovered.id, threshold.getY());
    if (key == chipKey)
        return;
    chipKey = key;
    chips.clear();

    const auto geo = geometry().timeline;
    const auto& plot = geo.plot;
    const auto font = fonts->monoMedium (10.0f), small = fonts->mono (type::axis);
    const auto& totals = model.totals();
    const auto crowded = totals.blocks > 0 && map.pixelsPerSecond() * totals.scannedSeconds / totals.blocks < (double) chipSpacing;
    const auto few = model.selection().size() <= 8;

    auto place = [&] (const Item& i, bool wanted)
    {
        const auto& b = *i.block;
        const auto cut = model.cutOf (b);
        Chip c;
        c.id = b.id;
        c.off = b.off;
        c.quiet = ! b.off && ! BlocksModel::cuts (cut);
        c.cutText = b.off ? juce::String ("off") : scales::signedDb (-cut);
        const auto w = std::max (chipHeight, chipImages.widthOf (c.cutText, font) + 10.0f);
        const auto trimmed = ! b.off && std::abs (b.trimDb) >= 0.05f;
        const auto trimWidth = trimmed ? chipImages.widthOf (trimText (b.trimDb), small) + 8.0f : 0.0f;

        // The cut's chip centred on the block, the trim's to its right.
        auto x = 0.5f * (i.x0 + i.x1) - 0.5f * w;
        const auto y = std::min (cutBottom (b) + chipGap, plot.getBottom() - chipHeight - 2.0f);
        const auto whole = w + (trimmed ? 2.0f + trimWidth : 0.0f);
        if (x + whole < 0.0f || x > plot.getRight())
            return;
        x = juce::jlimit (0.0f, std::max (0.0f, plot.getRight() - whole), x);
        c.cut = { x, y, w, chipHeight };
        if (trimmed)
        {
            c.trim = { x + w + 2.0f, y, trimWidth, chipHeight };
            c.trimText = trimText (b.trimDb);
        }

        const auto area = c.area().expanded (1.5f);
        if (area.intersects (threshold.expanded (2.0f)) && ! wanted)
            return;
        for (const auto& other : chips)
            if (area.intersects (other.area()))
                return;
        chips.push_back (c);
    };

    // The one under the hand first, then the selected, the touched, the rest: what matters more keeps its chip.
    auto pass = [&] (bool wanted, auto&& takes)
    {
        forEachVisible ([&] (const Item& i)
        {
            if (takes (*i.block) && std::none_of (chips.begin(), chips.end(), [&] (const Chip& c) { return c.id == i.block->id; }))
                place (i, wanted);
        });
    };
    const auto* primary = model.primary();
    pass (true, [&] (const Block& b) { return primary != nullptr && b.id == primary->id; });
    pass (true, [&] (const Block& b) { return b.id == hovered.id; });
    if (plot.getHeight() < roomForText)
        return;
    if (few)
        pass (true, [&] (const Block& b) { return model.isSelected (b.id); });
    if (crowded)
        return;
    pass (false, [&] (const Block& b) { return b.off || std::abs (b.trimDb) >= 0.05f; });
    if (plot.getHeight() >= roomForChips)
        pass (false, [&] (const Block& b) { return BlocksModel::cuts (model.cutOf (b)); });
}

void BlocksView::paintOverview (juce::Graphics& g, float scale)
{
    const auto area = geometry().overview;
    if (area.isEmpty())
        return;
    opaque::draw (g, overviewImage, 0, 0, scale);
    if (model.extent().isEmpty())
        return;

    const auto& t = theme::current();
    const auto x0 = juce::jlimit (area.getX(), area.getRight(), overviewX (model.window().getStart()));
    const auto x1 = juce::jlimit (area.getX(), area.getRight(), overviewX (model.window().getEnd()));
    if (! model.isFitted())
    {
        g.setColour (t.canvas.withAlpha (0.55f));
        g.fillRect (area.withRight (x0).withTrimmedBottom (1.0f));
        g.fillRect (area.withLeft (x1).withTrimmedBottom (1.0f));

        const auto wide = std::max (6.0f, x1 - x0);
        const auto window = juce::Rectangle<float> (juce::jlimit (area.getX(), area.getRight() - wide, x0), area.getY(), wide, area.getHeight() - 1.0f);
        const auto taken = hovered.grab == Grab::overview || drag == Drag::overview;
        g.setColour (taken ? t.text : t.secondary);
        g.drawRoundedRectangle (window.reduced (0.5f), 2.0f, 1.0f);
    }
}

void BlocksView::paintBlocks (juce::Graphics& g)
{
    const auto& t = theme::current();
    const auto geo = geometry().timeline;
    const auto& plot = geo.plot;
    const auto clip = g.getClipBounds().toFloat().expanded (8.0f);

    forEachVisible ([&] (const Item& i)
    {
        if (i.x1 < clip.getX() || i.x0 > clip.getRight())
            return;

        const auto& b = *i.block;
        const auto chosen = model.isSelected (b.id), under = hovered.id == b.id;
        const auto cut = model.cutOf (b), y = cutBottom (b);
        const auto quiet = ! b.off && ! BlocksModel::cuts (cut);
        const auto wide = std::max (2.0f, i.x1 - i.x0);
        const auto body = juce::Rectangle<float> (i.x0, plot.getY(), wide, plot.getHeight());

        if (chosen || under)
        {
            g.setColour (t.accentFill.withAlpha (chosen ? 0.15f : 0.08f));
            g.fillRect (body);
        }

        if (b.off)
        {
            // Hollow: the outline of the cut it would take.
            juce::Path p;
            const auto depth = std::max (y, plot.getY() + 4.0f);
            p.startNewSubPath (body.getX() + 0.5f, plot.getY() + 1.0f);
            p.lineTo (body.getX() + 0.5f, depth);
            p.lineTo (body.getRight() - 0.5f, depth);
            p.lineTo (body.getRight() - 0.5f, plot.getY() + 1.0f);
            g.setColour (t.secondary);
            g.strokePath (p, juce::PathStrokeType (1.0f));
        }
        else if (quiet)
        {
            g.setColour (t.signal);
            g.fillRect (body.withHeight (3.0f));
        }
        else
        {
            // The lower edge, the thing to grab: solid over the fill.
            g.setColour (t.accentText);
            g.fillRect (i.x0, y - 1.0f, wide, 2.0f);

            // Trimmed: a line where the cut would be without the user's hand.
            const auto automatic = juce::jlimit (0.0f, blocks::deepestCutDb, model.automaticCutOf (b));
            if (std::abs (b.trimDb) >= 0.05f && std::abs (automatic - cut) * geo.cutPxPerDb >= 2.0f && wide >= 4.0f)
            {
                // Let into the fill, which is too light for it in Dark.
                const auto line = juce::Rectangle<float> (i.x0 - 2.0f, plot.getY() + automatic * geo.cutPxPerDb - 0.5f, wide + 4.0f, 1.0f);
                g.setColour (t.background);
                g.fillRect (line.expanded (0.0f, 1.0f));
                g.setColour (t.text);
                g.fillRect (line);
            }
        }

        if (! chosen && ! under)
            return;

        const auto holds = [&] (Grab grab) { return (isDragging() && drag != Drag::marquee ? held : hovered) == Target { grab, b.id }; };
        if (wide >= 10.0f)
        {
            for (const auto& [x, grab] : { std::pair (i.x0, Grab::startEdge), std::pair (i.x1, Grab::endEdge) })
            {
                const auto held2 = holds (grab);
                if (! chosen && ! held2)
                    continue;
                g.setColour (t.accentText.withMultipliedAlpha (held2 ? 1.0f : 0.6f));
                const auto w = held2 ? 2.0f : 1.0f;
                g.fillRect (x - 0.5f * w, plot.getY(), w, plot.getHeight());
            }
        }

        const auto handle = juce::Rectangle<float> (std::max (14.0f, wide + 4.0f), 4.0f).withCentre ({ i.x0 + 0.5f * wide, std::max (y, plot.getY() + 2.0f) });
        g.setColour (t.background);
        g.fillRoundedRectangle (handle.expanded (1.0f), 3.0f);
        g.setColour (holds (Grab::body) ? t.text : t.accentText);
        g.fillRoundedRectangle (handle, 2.0f);
    });
}

void BlocksView::paintChips (juce::Graphics& g)
{
    const auto& t = theme::current();
    const auto font = fonts->monoMedium (10.0f), small = fonts->mono (type::axis);
    const auto clip = g.getClipBounds().toFloat().expanded (3.0f);

    for (const auto& c : chips)
    {
        if (! c.area().intersects (clip))
            continue;
        const auto corner = 0.5f * chipHeight;
        const auto plain = c.off || c.quiet;
        chipImages.draw (g, c.cut, c.cutText, c.off ? t.background : c.quiet ? t.raised : t.accentFill, c.off ? t.secondary : c.quiet ? t.text : t.onAccent, font, corner);
        if (plain)
        {
            g.setColour (c.off ? t.secondary : t.zeroLine);
            g.drawRoundedRectangle (c.cut.reduced (0.5f), corner - 0.5f, 1.0f);
        }
        if (! c.trim.isEmpty())
        {
            chipImages.draw (g, c.trim, c.trimText, t.raised, t.text, small, corner);
            g.setColour (t.zeroLine);
            g.drawRoundedRectangle (c.trim.reduced (0.5f), corner - 0.5f, 1.0f);
        }
        if (model.isSelected (c.id))
        {
            g.setColour (t.text);
            g.drawRoundedRectangle (c.cut.expanded (1.0f), corner + 1.0f, 1.2f);
        }
    }
}

void BlocksView::paintMarks (juce::Graphics& g)
{
    const auto& t = theme::current();
    const auto plot = geometry().timeline.plot;
    const auto font = fonts->sansMedium (type::label);

    auto part = [&] (double start, double end)
    {
        const auto x0 = std::max (0.0f, map.xOf (start)), x1 = std::min (plot.getRight(), map.xOf (end));
        return x1 <= 0.0f || x0 >= plot.getRight() ? juce::Rectangle<float>() : juce::Rectangle<float> (x0, plot.getY(), std::max (3.0f, x1 - x0), plot.getHeight());
    };
    auto say = [&] (const juce::String& text, juce::Rectangle<float> area, juce::Colour fill, juce::Colour ink)
    {
        const auto w = textWidth (font, text) + 16.0f;
        if (plot.getHeight() < roomForText || w + 8.0f > area.getWidth())
            return;
        const auto box = juce::Rectangle<float> (area.getX() + 6.0f, area.getBottom() - 24.0f, w, 18.0f);
        g.setColour (fill);
        g.fillRoundedRectangle (box, 9.0f);
        g.setColour (ink);
        g.drawRoundedRectangle (box.reduced (0.5f), 8.5f, 1.0f);
        g.setFont (font);
        g.drawText (text, box, juce::Justification::centred, false);
    };

    // Scanned with other settings: the blocks work on, so a dashed line over the axis and no wash.
    for (const auto& place : model.olderPlaces())
    {
        const auto area = part (place.getStart(), place.getEnd());
        if (area.isEmpty())
            continue;
        g.setColour (t.caution);
        // From the song's start, so the dashes move with it.
        const auto origin = map.xOf (0.0);
        for (auto x = origin + 10.0f * std::floor ((area.getX() - origin) / 10.0f); x < area.getRight(); x += 10.0f)
            g.fillRect (juce::Rectangle<float> (x, area.getBottom() - 2.0f, 6.0f, 2.0f).getIntersection (area));
        say ("Other settings: scan again", area, t.background, t.caution);
    }

    // Other audio than was scanned: a solid one and a wash.
    for (const auto& place : model.scan().changedPlaces())
    {
        const auto area = part (place.start, place.end);
        if (area.isEmpty())
            continue;
        g.setColour (t.caution.withAlpha (0.10f));
        g.fillRect (area);
        g.setColour (t.caution);
        g.fillRect (area.withTop (area.getBottom() - 2.0f));
        say ("Audio changed: scan again", area, t.surface.interpolatedWith (t.caution, 0.14f), t.caution);
    }
}

juce::String BlocksView::emptyText() const
{
    if (! model.song().empty())
        return {};
    switch (model.scan().state())
    {
        case ScanState::ready:    return "Press Scan, then play the song: every ess becomes a block you can drag up or down.";
        case ScanState::armed:    return model.lacksPosition() ? noPosition : "Play the song: every ess becomes a block you can drag up or down.";
        case ScanState::scanning: return "Listening: the first blocks appear in a moment.";
    }
    return {};
}

void BlocksView::paintNotice (juce::Graphics& g)
{
    const auto& t = theme::current();
    const auto plot = geometry().timeline.plot;

    if (const auto text = emptyText(); text.isNotEmpty())
    {
        const auto font = fonts->sansMedium (type::preset);
        g.setFont (font);
        g.setColour (t.text);
        g.drawText (fitted (text, font, plot.getWidth() - 32.0f), plot, juce::Justification::centred, false);
    }

    if (warning.isNotEmpty())
    {
        const auto font = fonts->sansMedium (type::control);
        const auto w = std::min (plot.getWidth() - 16.0f, textWidth (font, warning) + 24.0f);
        const auto box = juce::Rectangle<float> (w, 24.0f).withCentre ({ plot.getCentreX(), plot.getBottom() - 20.0f });
        g.setColour (t.surface.interpolatedWith (t.caution, 0.14f));
        g.fillRoundedRectangle (box, 12.0f);
        g.setColour (t.caution);
        g.drawRoundedRectangle (box.reduced (0.5f), 11.5f, 1.0f);
        g.setFont (font);
        g.drawText (fitted (warning, font, w - 20.0f), box, juce::Justification::centred, false);
    }
}

void BlocksView::paintPlayhead (juce::Graphics& g)
{
    if (! model.playhead().known)
        return;
    const auto& t = theme::current();
    const auto geo = geometry();
    const auto scanning = model.scan().state() == ScanState::scanning;
    const auto w = scanning ? 2.0f : 1.0f;
    g.setColour (scanning ? t.accentText : t.text);
    for (const auto& [x, part] : { std::pair (shownHead[0], geo.timeline.plot), std::pair (shownHead[1], geo.overview) })
        if (! part.isEmpty() && x >= -1.0f && x <= part.getRight())
            g.fillRect (std::floor (x), part.getY(), w, part.getHeight());
}

void BlocksView::paint (juce::Graphics& g)
{
    ++paints;
    const auto scale = std::max (0.25f, g.getInternalContext().getPhysicalPixelScaleFactor());
    bringUpToDate (scale);

    const auto geo = geometry();
    const auto& plot = geo.timeline.plot;
    opaque::draw (g, plotImage, 0, (int) std::round (geo.overview.getBottom() * scale), scale);
    paintOverview (g, scale);

    {
        juce::Graphics::ScopedSaveState state (g);
        g.reduceClipRegion (plot.withTop (geo.overview.getBottom()).getSmallestIntegerContainer());
        if (! model.song().empty())
        {
            paintMarks (g);
            paintBlocks (g);
            thresholds.paint (g, geo.timeline.sibilance, plot.getX(), plot.getRight());
            layOutChips();
            paintChips (g);

            if (drag == Drag::marquee)
            {
                const auto& t = theme::current();
                const auto area = juce::Rectangle<float>::leftTopRightBottom (std::min (pressedAt.x, marqueeTo), plot.getY(), std::max (pressedAt.x, marqueeTo), plot.getBottom());
                g.setColour (t.text.withAlpha (0.08f));
                g.fillRect (area);
                g.setColour (t.secondary);
                g.fillRect (area.withWidth (1.0f));
                g.fillRect (area.withLeft (area.getRight() - 1.0f));
            }
        }
        paintNotice (g);
    }
    paintPlayhead (g);

    if (ringShown && hasKeyboardFocus (false))
        draw::focusRing (g, getLocalBounds().toFloat().reduced (3.0f), 4.0f);
}

void BlocksView::resized()
{
    chipKey = decltype (chipKey) {};
}

//==============================================================================
void BlocksView::report (const HelpText& h)
{
    reportHelp (*this, h, true, false);
    helpShown = true;
}

void BlocksView::hideHelp()
{
    if (helpShown)
        reportHelp (*this, {}, false, false);
    helpShown = false;
}

void BlocksView::showTargetHelp (Target t)
{
    auto help = helpFor ("blocksView");
    switch (t.grab)
    {
        case Grab::none:       break;
        case Grab::overview:   help = helpFor ("blocksOverview"); break;
        case Grab::threshold:  help = thresholds.helpFor (Band::ess); break;
        case Grab::body:
        case Grab::startEdge:
        case Grab::endEdge:
            help = helpFor (t.grab == Grab::body ? "block" : "blockEdge");
            if (const auto* b = model.find (t.id))
                help.title = "Block " + scales::clockText (b->start);
            break;
    }
    report (help);
}

void BlocksView::point (Target t)
{
    switch (t.grab)
    {
        case Grab::none:       setMouseCursor (juce::MouseCursor::NormalCursor); break;
        case Grab::overview:   setMouseCursor (juce::MouseCursor::DraggingHandCursor); break;
        case Grab::threshold:
        case Grab::body:       setMouseCursor (juce::MouseCursor::UpDownResizeCursor); break;
        case Grab::startEdge:
        case Grab::endEdge:    setMouseCursor (juce::MouseCursor::LeftRightResizeCursor); break;
    }
    if (hovered == t)
        return;
    hovered = t;
    ask();
}

void BlocksView::mouseMove (const juce::MouseEvent& e)
{
    if (isDragging() || thresholds.isDragging())
        return;
    const auto t = targetAt (e.position);
    point (t);
    showTargetHelp (t);
}

void BlocksView::mouseExit (const juce::MouseEvent&)
{
    if (isDragging() || thresholds.isDragging())
        return;
    point ({});
    hideHelp();
}

//==============================================================================
void BlocksView::mouseDown (const juce::MouseEvent& e)
{
    if (press.blocks (e) || thresholds.blocks (e))
        return;

    // A press whose release got lost ends first, then a held key's step.
    finishDrag();
    model.closeBurst();
    if (isEntryOpen())
        finishEntry (true);
    if (! hasKeyboardFocus (false) && isShowing())
    {
        grabKeyboardFocus();
        ringShown = false;
    }

    held = targetAt (e.position);
    if (e.mods.isPopupMenu())
    {
        if (held.id != 0 && ! model.isSelected (held.id))
            model.select ({ held.id }, held.id);
        const auto seconds = map.secondsAt (e.position.x);
        menuFor (held, seconds).showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(),
                                               [safe = juce::Component::SafePointer<BlocksView> (this), seconds] (int result)
                                               {
                                                   if (safe != nullptr && result > 0)
                                                       safe->performMenuItem (result, seconds);
                                               });
        return;
    }

    if (held.grab == Grab::threshold)
    {
        thresholds.mouseDown (e);
        return;
    }

    press.take (e);
    pressedAt = e.position;
    fine = e.mods.isShiftDown();
    if (held.grab == Grab::overview)
    {
        // Inside the window it is taken where it was gripped; elsewhere it comes to the pointer first.
        const auto x0 = overviewX (model.window().getStart()), x1 = overviewX (model.window().getEnd());
        const auto inside = e.position.x >= x0 && e.position.x <= x1;
        overviewGrab = inside ? e.position.x - x0 : 0.5f * (x1 - x0);
        drag = Drag::overview;
        if (! inside)
            scrollOverview (e.position.x);
        ask();
        return;
    }

    drag = Drag::pressed;
    if (held.id != 0 && ! model.isSelected (held.id) && ! e.mods.isShiftDown() && ! e.mods.isCommandDown())
        model.select ({ held.id }, held.id);
    ask();
}

void BlocksView::startDrag (const juce::MouseEvent& e)
{
    dragValue = 0.0f;
    if (held.grab == Grab::body)
    {
        drag = model.beginTrim (held.id) ? Drag::trim : Drag::dropped;
        dragFrom = pressedAt.y;
        dragBase = 0.0f;
        return;
    }
    if (held.grab == Grab::startEdge || held.grab == Grab::endEdge)
    {
        const auto* b = model.find (held.id);
        if (b == nullptr || ! model.beginEdges (held.id))
        {
            drag = Drag::dropped;
            return;
        }
        heldStart = b->start;
        heldEnd = b->end;
        drag = Drag::edge;
        dragFrom = pressedAt.x;
        dragBase = 0.0f;
        return;
    }

    if (model.song().empty())
    {
        drag = Drag::dropped;
        return;
    }
    drag = Drag::marquee;
    selectionBefore = model.selection();
    if (! e.mods.isShiftDown() && ! e.mods.isCommandDown())
        model.clearSelection();
}

void BlocksView::dragTo (const juce::MouseEvent& e)
{
    // Shift going down or up moves nothing: the drag goes on from where the block stands.
    const auto along = drag == Drag::trim ? e.position.y : e.position.x;
    if (e.mods.isShiftDown() != fine)
    {
        fine = e.mods.isShiftDown();
        dragBase = dragValue;
        dragFrom = along;
    }
    const auto way = (along - dragFrom) * (fine ? interaction::fineFactor : 1.0f);

    if (drag == Drag::trim)
    {
        dragValue = model.trimDrag (dragBase - way / std::max (coarsestDrag, geometry().timeline.cutPxPerDb));
        return;
    }

    const auto shift = dragBase + way / (float) map.pixelsPerSecond();
    if (held.grab == Grab::startEdge)
        model.dragEdges (held.id, std::min (heldStart + (double) shift, heldEnd - blocks::minBlockSeconds), heldEnd);
    else
        model.dragEdges (held.id, heldStart, std::max (heldEnd + (double) shift, heldStart + blocks::minBlockSeconds));
    if (const auto* b = model.find (held.id))
        dragValue = (float) (held.grab == Grab::startEdge ? b->start - heldStart : b->end - heldEnd);
}

void BlocksView::selectBetween (float xa, float xb)
{
    const auto from = map.secondsAt (std::min (xa, xb)), to = map.secondsAt (std::max (xa, xb));
    auto ids = selectionBefore;
    for (const auto& b : model.blocks())
        if (b.end > from && b.start < to)
            ids.push_back (b.id);
    model.select (std::move (ids));
}

void BlocksView::scrollOverview (float x)
{
    const auto whole = model.extent();
    const auto width = geometry().overview.getWidth();
    if (! whole.isEmpty() && width > 0.0f)
        model.scrollTo (whole.getStart() + (double) ((x - overviewGrab) / width) * whole.getLength());
}

void BlocksView::showDragValue (const juce::MouseEvent&)
{
    const auto* b = model.find (held.id);
    if (b == nullptr)
        return;

    if (drag == Drag::edge)
    {
        report ({ "Block " + scales::clockText (b->start), "to " + scales::clockText (b->end) + ", " + juce::String (juce::roundToInt ((b->end - b->start) * 1000.0)) + " ms long." });
        return;
    }
    if (model.selection().size() > 1)
        report ({ "Trim " + scales::signedDb (dragValue) + " dB", "on " + juce::String ((int) model.selection().size()) + " blocks; the one you hold cuts "
                                                                        + juce::String (model.cutOf (*b), 1) + " dB." });
    else
        report ({ "Trim " + scales::signedDb (b->trimDb) + " dB", "cuts " + juce::String (model.cutOf (*b), 1) + " dB, " + juce::String (juce::jlimit (0.0f, blocks::deepestCutDb, model.automaticCutOf (*b)), 1)
                                                                      + " dB without it." });
}

void BlocksView::mouseDrag (const juce::MouseEvent& e)
{
    if (thresholds.isDragging())
    {
        thresholds.mouseDrag (e);
        return;
    }
    if (! press.owns (e))
        return;

    if (drag == Drag::pressed && e.position.getDistanceFrom (pressedAt) >= 3.0f)
    {
        startDrag (e);
        // Where Shift was held at the press the drag is fine from the start.
        fine = e.mods.isShiftDown();
    }

    if (drag == Drag::trim || drag == Drag::edge)
    {
        if (! model.isDragging())
        {
            drag = Drag::dropped;
            return;
        }
        dragTo (e);
        showDragValue (e);
        ask();
    }
    else if (drag == Drag::marquee)
    {
        marqueeTo = juce::jlimit (0.0f, (float) getWidth(), e.position.x);
        if (! e.mods.isShiftDown() && ! e.mods.isCommandDown())
        {
            const auto kept = std::exchange (selectionBefore, {});
            selectBetween (pressedAt.x, marqueeTo);
            selectionBefore = kept;
        }
        else
        {
            selectBetween (pressedAt.x, marqueeTo);
        }
        const auto n = (int) model.selection().size();
        report ({ "Select", juce::String (n) + (n == 1 ? " block." : " blocks.") });
        ask();
    }
    else if (drag == Drag::overview)
    {
        scrollOverview (e.position.x);
    }
}

void BlocksView::finishDrag()
{
    if (drag == Drag::trim || drag == Drag::edge)
        model.endDrag();
    if (drag != Drag::none)
        ask();
    drag = Drag::none;
    press.release();
}

void BlocksView::mouseUp (const juce::MouseEvent& e)
{
    if (thresholds.isDragging())
    {
        thresholds.mouseUp (e);
        return;
    }
    if (! press.owns (e))
        return;

    if (drag == Drag::pressed)
    {
        // A click: the block alone, with Ctrl in or out of the selection, with Shift up to it.
        if (held.id == 0)
        {
            if (! e.mods.isShiftDown() && ! e.mods.isCommandDown())
                model.clearSelection();
        }
        else if (e.mods.isCommandDown())
            model.toggle (held.id);
        else if (e.mods.isShiftDown())
            model.selectTo (held.id);
        else
            model.select ({ held.id }, held.id);
    }

    finishDrag();
    const auto t = targetAt (e.position);
    point (getLocalBounds().toFloat().contains (e.position) ? t : Target {});
    showTargetHelp (t);
}

bool BlocksView::cancelDrag()
{
    if (drag == Drag::none || drag == Drag::dropped)
        return false;
    if (drag == Drag::trim || drag == Drag::edge)
        model.cancelDrag();
    else if (drag == Drag::marquee)
        model.select (selectionBefore);
    // The pointer is still down: nothing more until it lets go.
    drag = Drag::dropped;
    hideHelp();
    ask();
    return true;
}

void BlocksView::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (press.blocks (e) || thresholds.blocks (e) || e.mods.isAnyModifierKeyDown() || e.mods.isPopupMenu())
        return;

    const auto t = targetAt (e.position);
    if (t.grab == Grab::threshold)
        thresholds.mouseDoubleClick (e);
    else if (t.id != 0)
    {
        model.select ({ t.id }, t.id);
        model.resetSelected();
    }
    else if (t.grab == Grab::none && ! model.song().empty() && geometry().timeline.plot.contains (e.position))
        performMenuItem (addItem, map.secondsAt (e.position.x));
}

void BlocksView::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    // Under a drag the view stands: its edges are counted in pixels.
    if (drag != Drag::none || thresholds.isDragging() || model.song().empty())
        return;

    if (e.mods.isCommandDown() || e.mods.isCtrlDown())
        model.zoomAt (map.secondsAt (e.position.x), std::pow (2.0, -2.0 * (double) wheel.deltaY));
    else
    {
        // Up and left go back in the song; a notch is an eighth of the view.
        const auto delta = std::abs (wheel.deltaX) > std::abs (wheel.deltaY) ? wheel.deltaX : wheel.deltaY;
        model.scrollTo (model.start() - 0.5 * (double) delta * model.span());
    }
    update();
}

void BlocksView::mouseMagnify (const juce::MouseEvent& e, float scaleFactor)
{
    if (drag != Drag::none || model.song().empty() || scaleFactor <= 0.0f)
        return;
    model.zoomAt (map.secondsAt (e.position.x), 1.0 / (double) scaleFactor);
    update();
}

//==============================================================================
bool BlocksView::keyPressed (const juce::KeyPress& key)
{
    const auto escape = key == juce::KeyPress::escapeKey;
    if (drag != Drag::none)
        return escape && cancelDrag();
    if (escape && thresholds.isDragging())
        return false;

    const auto code = key.getKeyCode();
    const auto mods = key.getModifiers();
    if (! mods.isCommandDown() && ! mods.isCtrlDown() && ! mods.isAltDown())
    {
        if (code == juce::KeyPress::leftKey || code == juce::KeyPress::rightKey)
            return model.step (code == juce::KeyPress::rightKey ? 1 : -1);

        if (code == juce::KeyPress::upKey || code == juce::KeyPress::downKey)
        {
            if (model.selection().empty())
                return false;
            // As the drag: down takes more out.
            const auto step = mods.isShiftDown() ? 0.1f : 0.5f;
            model.nudgeTrim (code == juce::KeyPress::upKey ? step : -step);
            return true;
        }

        const auto c = key.getTextCharacter();
        if (! model.selection().empty() && (juce::CharacterFunctions::isDigit (c) || c == '-' || c == '+'))
        {
            openTrimEntry (juce::String::charToString (c));
            return true;
        }
    }
    return model.keyPressed (key);
}

void BlocksView::focusGained (FocusChangeType cause)
{
    ringShown = cause != focusChangedByMouseClick;
    reportHelp (*this, helpFor ("blockKeys"), true, true);
    ask();
}

void BlocksView::focusLost (FocusChangeType)
{
    reportHelp (*this, {}, false, true);
    ask();
}

//==============================================================================
juce::PopupMenu BlocksView::menuFor (Target t, double seconds) const
{
    juce::PopupMenu m;
    if (t.id != 0 && ! model.selection().empty())
    {
        auto allOff = true, byHand = true, touched = false;
        for (const auto id : model.selection())
            if (const auto* b = model.find (id))
            {
                allOff = allOff && b->off;
                byHand = byHand && b->byHand;
                touched = touched || b->off || b->edgesByHand || std::abs (b->trimDb) >= 0.05f;
            }

        const auto n = (int) model.selection().size();
        m.addSectionHeader (n == 1 && model.primary() != nullptr ? "Block " + scales::clockText (model.primary()->start) : juce::String (n) + " blocks");
        m.addItem (trimItem, "Trim...");
        m.addItem (allOff ? onItem : offItem, allOff ? "Turn on" : "Turn off");
        m.addItem (resetItem, "Reset", touched);
        if (byHand)
            m.addItem (removeItem, "Delete");
        m.addSeparator();
    }
    else
    {
        const auto column = (std::int64_t) std::floor (seconds / blocks::columnSeconds);
        const auto& stretches = model.song().stretches;
        const auto scanned = std::any_of (stretches.begin(), stretches.end(), [=] (const auto& s) { return column >= s.firstColumn && column < s.endColumn(); });
        m.addItem (addItem, "Add a block here", t.grab == Grab::none && scanned);
    }
    m.addItem (selectAllItem, "Select all blocks", ! model.blocks().empty());
    m.addItem (forgetItem, "Forget the scan", ! model.song().empty());
    addManualItem (m, *const_cast<BlocksView*> (this), helpFor ("blocksView"));
    return m;
}

void BlocksView::performMenuItem (int id, double seconds)
{
    switch (id)
    {
        case offItem:
        case onItem:        model.setSelectedOff (id == offItem); break;
        case trimItem:      openTrimEntry(); break;
        case resetItem:     model.resetSelected(); break;
        case removeItem:    model.removeSelected(); break;
        case selectAllItem: model.selectAll(); break;
        case forgetItem:
            model.closeBurst();
            model.scan().clearAll();
            controller.flash ("Blocks", "The scan and its blocks are forgotten; Undo brings them back.");
            break;
        case addItem:
            if (model.addAt (seconds))
                controller.flash ("Block added", "Drag it up or down for its cut, an edge for its length.");
            else
                controller.flash ("Blocks", "No room for a block there.");
            break;
        default: break;
    }
}

void BlocksView::openTrimEntry (const juce::String& initial)
{
    const auto* b = model.primary();
    if (b == nullptr)
        return;

    const auto& t = theme::current();
    if (entry == nullptr)
    {
        entry = std::make_unique<juce::TextEditor> ("trim");
        entry->setIndents (6, 0);
        entry->setBorder ({ 1, 1, 1, 1 });
        entry->setJustification (juce::Justification::centred);
        entry->onReturnKey = [this] { finishEntry (true); };
        entry->onEscapeKey = [this] { finishEntry (false); };
        entry->onFocusLost = [this] { finishEntry (true); };
        addChildComponent (*entry);
    }

    auto& f = *entry;
    f.setColour (juce::TextEditor::backgroundColourId, t.raised);
    f.setColour (juce::TextEditor::textColourId, t.text);
    f.setColour (juce::TextEditor::highlightColourId, t.accentFill.withAlpha (0.35f));
    f.setColour (juce::TextEditor::highlightedTextColourId, t.text);
    f.setColour (juce::TextEditor::outlineColourId, t.focus);
    f.setColour (juce::TextEditor::focusedOutlineColourId, t.focus);
    f.setColour (juce::CaretComponent::caretColourId, t.focus);
    f.setFont (fonts->mono (type::control));
    f.setTitle ("Trim value");
    f.setText (initial.isNotEmpty() ? initial : trimText (b->trimDb), false);

    model.reveal (*b);
    map = mapFor (map.scale);
    const auto middle = map.xOf (0.5 * (b->start + b->end));
    const auto plot = geometry().timeline.plot;
    const auto area = juce::Rectangle<float> (72.0f, 20.0f).withCentre ({ middle, std::min (cutBottom (*b) + 14.0f, plot.getBottom() - 12.0f) });
    f.setBounds (area.withX (juce::jlimit (2.0f, std::max (2.0f, (float) getWidth() - 74.0f), area.getX())).toNearestInt());
    f.setVisible (true);
    f.toFront (false);
    if (initial.isEmpty())
        f.selectAll();
    else
        f.moveCaretToEnd();
    if (isShowing())
        f.grabKeyboardFocus();
}

void BlocksView::finishEntry (bool commit)
{
    if (! isEntryOpen())
        return;

    const auto typed = entry->getText().replaceCharacter (0x2212, '-').replaceCharacter (',', '.').trim();
    const auto hadFocus = entry->hasKeyboardFocus (true);
    entry->setVisible (false);
    if (commit && typed.containsAnyOf ("0123456789"))
        model.setSelectedTrim (typed.getFloatValue());

    // The arrow keys go on where the typing was.
    if (hadFocus && isShowing())
    {
        grabKeyboardFocus();
        ringShown = false;
    }
    ask();
}

void BlocksView::commitEntryForTest (const juce::String& text)
{
    if (isEntryOpen())
    {
        entry->setText (text, false);
        finishEntry (true);
    }
}

std::unique_ptr<juce::AccessibilityHandler> BlocksView::createAccessibilityHandler()
{
    return parts::textHandler (*this, juce::AccessibilityRole::list, [this] { return emptyText().isNotEmpty() ? emptyText() : model.describeSelection(); });
}

} // namespace halite::ui
