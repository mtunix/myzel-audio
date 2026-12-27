#include "ui/views/wave/WavePlot.h"

#include "common/ui/workbench/Widgets.h"
#include "ui/Help.h"
#include "ui/Theme.h"
#include "ui/views/wave/WaveView.h"

#include <cmath>

namespace agate::ui
{

using wave::Marker;

namespace
{
    constexpr int sideMargin = 16, chipRow = 26, axisHeight = 20;
    constexpr float chipHeight = 18.0f, handleSize = 7.0f, grabPixels = 5.0f;
    constexpr int keyBurstMs = 400;

    /** A raised-cosine fade's curve from (x0, y0) to (x1, y1), as the player fades (../../../dsp/engine/NOTES.md). */
    juce::Path fadeCurve (float x0, float y0, float x1, float y1)
    {
        juce::Path p;
        p.startNewSubPath (x0, y0);
        for (int i = 1; i <= 16; ++i)
        {
            const auto a = (float) i / 16.0f;
            const auto w = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * a);
            p.lineTo (x0 + (x1 - x0) * a, y0 + (y1 - y0) * w);
        }
        return p;
    }
}

WavePlot::WavePlot (WaveView& v) : view (v)
{
    setOpaque (true);
    setTitle ("Waveform");
    setDescription (helpFor ("waveDisplay").text);
    setWantsKeyboardFocus (true);
    setMouseClickGrabsKeyboardFocus (false);

    relink.setHelp (helpFor ("waveRelink"));
    relink.onClick = [this] { view.getModel().requestRelink(); };
    addChildComponent (relink);
}

void WavePlot::placeRelink()
{
    // Under the note that says the sample is missing, centred in the waveform's area.
    const auto wa = waveArea();
    const auto w = (int) std::ceil (relink.idealWidth());
    relink.setBounds (juce::Rectangle<int> (w, 24).withCentre ({ wa.getCentreX(), wa.getCentreY() + 18 }));
}

WavePlot::~WavePlot()
{
    endKeyBurst();
}

//==============================================================================
juce::Rectangle<int> WavePlot::waveArea() const noexcept
{
    return getLocalBounds().withTrimmedTop (chipRow).withTrimmedBottom (axisHeight).reduced (sideMargin, 0);
}

double WavePlot::xOf (std::int64_t frame) const noexcept
{
    const auto wa = waveArea();
    const auto vis = view.visibleRange();
    if (vis.isEmpty())
        return wa.getX();
    return wa.getX() + (double) (frame - vis.getStart()) * wa.getWidth() / (double) vis.getLength();
}

std::int64_t WavePlot::frameAt (float x) const noexcept
{
    const auto wa = waveArea();
    const auto vis = view.visibleRange();
    if (wa.getWidth() <= 0)
        return vis.getStart();
    return vis.getStart() + (std::int64_t) std::llround ((double) (x - (float) wa.getX()) * (double) vis.getLength() / wa.getWidth());
}

std::int64_t WavePlot::snapped (Marker m, std::int64_t frame, bool allowSnap) const
{
    const auto* data = view.peakData();
    if (! allowSnap || ! view.snapOn() || ! wave::snaps (m) || data == nullptr)
        return frame;

    // The nearest crossing within 8 px, at least a millisecond: close enough to land where the hand is.
    const auto wa = waveArea();
    const auto fpp = wa.getWidth() > 0 ? (double) view.visibleRange().getLength() / wa.getWidth() : 1.0;
    const auto radius = (std::int64_t) std::max (8.0 * fpp, 0.001 * data->rate);
    const auto c = data->nearestCrossing (frame, radius);
    return c >= 0 ? c : frame;
}

//==============================================================================
std::vector<WavePlot::Chip> WavePlot::chips() const
{
    std::vector<Chip> out;
    const auto* z = view.zone();
    const auto frames = view.fileFrames();
    const auto rate = view.fileRate();
    if (z == nullptr || frames <= 0 || view.visibleRange().isEmpty())
        return out;

    const auto wa = waveArea().toFloat();
    auto font = fonts->mono (type::label);
    const auto widthOf = [&] (const juce::String& s) { return juce::GlyphArrangement::getStringWidth (font, s) + 14.0f; };
    const auto inView = [&] (double x) { return x >= wa.getX() - 1.0 && x <= wa.getRight() + 1.0; };
    const auto add = [&] (Marker m, double x, const juce::String& text, bool filled, bool rightAligned)
    {
        if (! inView (x))
            return;
        const auto w = widthOf (text);
        out.push_back ({ m, { rightAligned ? (float) x - w : (float) x, 4.0f, w, chipHeight }, text, filled });
    };

    const auto start = wave::markerFrame (*z, Marker::start, frames);
    add (Marker::start, xOf (start), start > 0 ? "Start " + wave::timeText (start, rate) : juce::String ("Start"), false, false);

    if (wave::loops (*z))
    {
        const auto ls = wave::markerFrame (*z, Marker::loopStart, frames);
        const auto le = wave::markerFrame (*z, Marker::loopEnd, frames);
        add (Marker::loop, xOf (ls), "Loop " + wave::timeText (ls, rate), true, false);
        if (z->loop.crossfade > 0 && ! out.empty() && out.back().marker == Marker::loop)
        {
            const auto text = juce::String::fromUTF8 ("\xc3\x97 ") + wave::lengthText (z->loop.crossfade, rate);
            out.push_back ({ Marker::crossfade, { out.back().area.getRight() + 4.0f, 4.0f, widthOf (text), chipHeight }, text, true });
        }
        add (Marker::loopEnd, xOf (le), wave::timeText (le, rate), true, false);
    }

    const auto end = wave::markerFrame (*z, Marker::end, frames);
    add (Marker::end, xOf (end), "End " + wave::timeText (end, rate), false, true);

    // Ordered by the markers' places, the crossfade's chip right after the loop's.
    const auto keyOf = [&] (const Chip& c)
    {
        const auto m = c.marker == Marker::crossfade || c.marker == Marker::loop ? Marker::loopStart : c.marker;
        return xOf (wave::markerFrame (*z, m, frames)) + (c.marker == Marker::crossfade ? 0.5 : 0.0);
    };
    std::stable_sort (out.begin(), out.end(), [&keyOf] (const Chip& a, const Chip& b) { return keyOf (a) < keyOf (b); });

    // Left to right, each clear of the one before; then back from the right edge.
    for (size_t i = 0; i < out.size(); ++i)
    {
        auto& a = out[i].area;
        if (a.getX() < wa.getX())
            a.setX (wa.getX());
        if (i > 0)
            a.setX (std::max (a.getX(), out[i - 1].area.getRight() + 4.0f));
    }
    for (size_t i = out.size(); i-- > 0;)
    {
        auto& a = out[i].area;
        const auto limit = i + 1 < out.size() ? out[i + 1].area.getX() - 4.0f : wa.getRight();
        if (a.getRight() > limit)
            a.setX (limit - a.getWidth());
    }
    return out;
}

Marker WavePlot::markerAt (juce::Point<float> p) const
{
    const auto* z = view.zone();
    const auto frames = view.fileFrames();
    if (z == nullptr || frames <= 0 || view.visibleRange().isEmpty())
        return Marker::none;

    for (const auto& c : chips())
        if (c.area.expanded (2.0f).contains (p))
            return c.marker;

    const auto wa = waveArea().toFloat();
    if (! wa.expanded (grabPixels, 0.0f).contains (p))
        return Marker::none;

    const auto handle = [&] (Marker m, float y)
    {
        const auto x = (float) xOf (wave::markerFrame (*z, m, frames));
        return juce::Rectangle<float> (handleSize, handleSize).withCentre ({ x, y }).expanded (3.0f).contains (p);
    };
    if (handle (Marker::fadeIn, wa.getY() + 6.0f))
        return Marker::fadeIn;
    if (handle (Marker::fadeOut, wa.getY() + 6.0f))
        return Marker::fadeOut;
    if (wave::loops (*z) && handle (Marker::crossfade, wa.getBottom() - 6.0f))
        return Marker::crossfade;
    if (handle (Marker::anchor, wa.getBottom() - 5.0f))
        return Marker::anchor;

    auto best = Marker::none;
    auto bestDistance = grabPixels + 0.5f;
    for (const auto m : { Marker::start, Marker::end, Marker::loopStart, Marker::loopEnd })
    {
        if (! wave::shows (*z, m))
            continue;
        const auto d = std::abs ((float) xOf (wave::markerFrame (*z, m, frames)) - p.x);
        if (d < bestDistance)
        {
            best = m;
            bestDistance = d;
        }
    }
    return best;
}

//==============================================================================
juce::String WavePlot::signature() const
{
    juce::String s;
    s << getWidth() << "x" << getHeight() << "/" << (int) theme::currentName() << "/" << view.zoneId() << "/"
      << (juce::pointer_sized_int) view.peakData() << "/" << (juce::pointer_sized_int) detail.get() << "/"
      << view.visibleRange().getStart() << "-" << view.visibleRange().getEnd() << "/" << view.audioStatus() << "/"
      << (int) hover << (int) pressed << (int) keyed << (hasKeyboardFocus (false) ? "f" : "") << "/"
      << view.chosenCandidate() << "," << view.previewCandidate() << ","
      << (view.candidates() != nullptr ? (int) view.candidates()->candidates.size() : -1);

    if (const auto* z = view.zone())
        s << "/" << z->start << "," << z->end << "," << z->fadeIn << "," << z->fadeOut << "," << z->anchor << ","
          << (int) z->loop.mode << "," << (z->oneShot ? 1 : 0) << "," << z->loop.start << "," << z->loop.end << ","
          << z->loop.crossfade;
    return s;
}

void WavePlot::frame()
{
    const auto wa = waveArea();
    const auto vis = view.visibleRange();
    const auto* data = view.peakData();

    // Closer than a base bin to a pixel: the frames themselves, read off the message thread.
    std::shared_ptr<const WaveExcerpt> wanted;
    if (data != nullptr && wa.getWidth() > 0 && ! vis.isEmpty()
        && (double) vis.getLength() / wa.getWidth() < (double) data->levels.front().binFrames)
        if (const auto src = view.source())
            wanted = view.peaks().excerpt (*src, vis.getStart(), (int) vis.getLength(), 2);
    if (wanted != nullptr || detail == nullptr || detail->start != vis.getStart() || (std::int64_t) detail->mono.size() != vis.getLength())
        detail = wanted;

    std::vector<int> heads;
    for (const auto f : view.playheads())
    {
        const auto x = (int) std::floor (xOf (f));
        if (x >= wa.getX() && x <= wa.getRight())
            heads.push_back (x);
    }
    std::sort (heads.begin(), heads.end());

    if (const auto unavailable = view.sampleUnavailable(); unavailable != relink.isVisible())
    {
        placeRelink();
        relink.setVisible (unavailable);
    }

    const auto sig = signature();
    if (sig != shown)
    {
        shown = sig;
        shownHeads = heads;
        repaint();
        return;
    }

    if (heads != shownHeads)
    {
        for (const auto x : shownHeads)
            repaint (x - 2, wa.getY(), 5, wa.getHeight());
        for (const auto x : heads)
            repaint (x - 2, wa.getY(), 5, wa.getHeight());
        shownHeads = heads;
        ++headRepaints;
    }
}

void WavePlot::resized()
{
    shown.clear();
    placeRelink();
}

//==============================================================================
void WavePlot::renderWave (juce::Graphics& g, juce::Rectangle<int> area)
{
    const auto& t = theme::current();
    g.fillAll (t.canvas);

    const auto w = area.getWidth(), h = area.getHeight();
    const auto centre = (float) h * 0.5f;
    g.setColour (t.zeroLine);
    g.fillRect (0.0f, std::floor (centre), (float) w, 1.0f);

    const auto* data = view.peakData();
    const auto vis = view.visibleRange();
    if (data == nullptr || vis.isEmpty() || w <= 0)
        return;

    // Drawn to the file's peak, at most 24 dB up, so a quiet sample still shows its shape.
    const auto whole = data->column (0, data->frames);
    const auto peak = juce::jlimit (1.0f / 16.0f, 1.0f, std::max (std::abs (whole.lo), std::abs (whole.hi)));
    const auto amp = std::max (1.0f, centre - 4.0f) / peak;

    const auto fpp = (double) vis.getLength() / w;
    const auto frameOf = [&] (int x) { return vis.getStart() + (std::int64_t) std::floor (x * fpp); };

    if (detail != nullptr && fpp < 1.0)
    {
        // Fewer frames than pixels: the frames as a line through them.
        juce::Path p;
        for (size_t i = 0; i < detail->mono.size(); ++i)
        {
            const auto frame = detail->start + (std::int64_t) i;
            if (frame >= data->frames)
                break;
            const auto x = (float) (((double) (frame - vis.getStart()) + 0.5) / fpp);
            const auto y = centre - juce::jlimit (-peak, peak, detail->mono[i]) * amp;
            if (i == 0)
                p.startNewSubPath (x, y);
            else
                p.lineTo (x, y);
        }
        g.setColour (t.signalCore);
        g.strokePath (p, juce::PathStrokeType (1.4f));
        return;
    }

    for (int x = 0; x < w; ++x)
    {
        const auto f0 = frameOf (x);
        const auto f1 = std::max (f0 + 1, frameOf (x + 1));
        if (f0 >= data->frames)
            break;

        WavePeakData::Column c;
        if (detail != nullptr)
        {
            const auto a = (size_t) std::clamp<std::int64_t> (f0 - detail->start, 0, (std::int64_t) detail->mono.size());
            const auto b = (size_t) std::clamp<std::int64_t> (std::min (f1, data->frames) - detail->start, 0, (std::int64_t) detail->mono.size());
            double ms = 0.0;
            for (auto i = a; i < b; ++i)
            {
                const auto v = detail->mono[i];
                c.lo = i == a ? v : std::min (c.lo, v);
                c.hi = i == a ? v : std::max (c.hi, v);
                ms += (double) v * v;
            }
            c.any = b > a;
            c.rms = c.any ? (float) std::sqrt (ms / (double) (b - a)) : 0.0f;
        }
        else
            c = data->column (f0, f1);

        if (! c.any)
            continue;

        const auto top = centre - juce::jlimit (-peak, peak, c.hi) * amp;
        const auto bottom = centre - juce::jlimit (-peak, peak, c.lo) * amp;
        g.setColour (t.signal);
        g.fillRect ((float) x, top, 1.0f, std::max (1.0f, bottom - top));

        const auto rTop = std::max (top, centre - std::min (c.rms, peak) * amp);
        const auto rBottom = std::min (bottom, centre + std::min (c.rms, peak) * amp);
        if (rBottom > rTop)
        {
            g.setColour (t.signalCore);
            g.fillRect ((float) x, rTop, 1.0f, rBottom - rTop);
        }
    }
}

void WavePlot::paint (juce::Graphics& g)
{
    const auto& t = theme::current();
    g.fillAll (t.background);

    const auto wa = waveArea();
    if (view.zoneId().isEmpty())
    {
        g.setColour (t.canvas);
        g.fillRect (wa);
        g.setColour (t.secondary);
        g.setFont (fonts->sans (type::control));
        g.drawFittedText ("No zone is selected: choose one on the Map or in the sidebar's zone list.", wa.reduced (24), juce::Justification::centred, 2);
        return;
    }

    const auto scale = std::max (0.25f, g.getInternalContext().getPhysicalPixelScaleFactor());
    const auto vis = view.visibleRange();
    const auto key = juce::String (wa.getWidth()) + "x" + juce::String (wa.getHeight()) + "@" + juce::String (scale) + "/"
                   + juce::String ((int) theme::currentName()) + "/" + juce::String ((juce::pointer_sized_int) view.peakData()) + "/"
                   + juce::String ((juce::pointer_sized_int) detail.get()) + "/" + juce::String (vis.getStart()) + "-" + juce::String (vis.getEnd());
    waveCache.draw (g, key, wa, scale, [this, wa] (juce::Graphics& ig) { renderWave (ig, wa.withZeroOrigin()); });

    if (const auto status = view.audioStatus(); status.isNotEmpty())
    {
        g.setColour (t.secondary);
        g.setFont (fonts->sans (type::control));
        g.drawFittedText (status, wa.reduced (24).withTrimmedBottom (wa.getHeight() / 2), juce::Justification::centredBottom, 2);
    }

    if (view.zone() != nullptr && view.fileFrames() > 0 && ! vis.isEmpty())
    {
        g.saveState();
        g.reduceClipRegion (wa.withTop (0));
        drawMarkers (g);
        g.restoreState();
        drawPlayheads (g);
    }
    drawAxis (g);
}

void WavePlot::drawMarkers (juce::Graphics& g)
{
    const auto& t = theme::current();
    const auto* z = view.zone();
    const auto frames = view.fileFrames();
    const auto wa = waveArea().toFloat();
    const auto x = [&] (Marker m) { return (float) xOf (wave::markerFrame (*z, m, frames)); };

    const auto xs = x (Marker::start), xe = x (Marker::end);

    if (wave::loops (*z))
    {
        const auto ls = x (Marker::loopStart), le = x (Marker::loopEnd), xf = x (Marker::crossfade);
        g.setColour (t.accentFill.withAlpha (0.07f));
        g.fillRect (juce::Rectangle<float>::leftTopRightBottom (ls, wa.getY(), le, wa.getBottom()));
        g.setColour (t.accentFill.withAlpha (0.18f));
        g.fillRect (juce::Rectangle<float>::leftTopRightBottom (xf, wa.getY(), le, wa.getBottom()));
    }

    // Outside the region: what the zone never plays, under a wash of the window's ground.
    g.setColour (t.background.withAlpha (0.62f));
    g.fillRect (juce::Rectangle<float>::leftTopRightBottom (wa.getX(), wa.getY(), std::max (wa.getX(), xs), wa.getBottom()));
    g.fillRect (juce::Rectangle<float>::leftTopRightBottom (std::min (wa.getRight(), xe), wa.getY(), wa.getRight(), wa.getBottom()));

    // The candidates as faint seams: short ticks at both ends of each; the one under the list's pointer at full height.
    if (const auto* result = view.candidates())
    {
        for (int i = 0; i < (int) result->candidates.size(); ++i)
        {
            const auto& c = result->candidates[(size_t) i];
            for (const auto f : { c.start, c.end })
            {
                const auto cx = std::floor ((float) xOf (f)) + 0.5f;
                if (i == view.previewCandidate())
                {
                    g.setColour (t.accentText.withAlpha (0.8f));
                    const float dashes[] { 4.0f, 3.0f };
                    g.drawDashedLine ({ cx, wa.getY(), cx, wa.getBottom() }, dashes, 2, 1.0f);
                }
                else
                {
                    g.setColour (t.accentText.withAlpha (0.45f));
                    g.fillRect (cx - 0.5f, wa.getY(), 1.0f, 6.0f);
                    g.fillRect (cx - 0.5f, wa.getBottom() - 6.0f, 1.0f, 6.0f);
                }
            }
        }
    }

    const auto active = [this] (Marker m) { return m == hover || (dragging && m == pressed); };
    const auto line = [&] (Marker m)
    {
        const auto lx = std::floor (x (m)) + 0.5f;
        const auto width = active (m) ? 2.5f : 1.5f;
        g.setColour (t.accentText);
        g.fillRect (lx - width * 0.5f, wa.getY(), width, wa.getHeight());
    };

    // Fades: the raised-cosine ramp and its handle at the top, where a zero fade can be pulled out.
    g.setColour (t.accentText.withAlpha (0.7f));
    const auto xfi = x (Marker::fadeIn), xfo = x (Marker::fadeOut);
    if (z->fadeIn > 0)
        g.strokePath (fadeCurve (xs, wa.getBottom(), xfi, wa.getY()), juce::PathStrokeType (1.0f));
    if (z->fadeOut > 0)
        g.strokePath (fadeCurve (xfo, wa.getY(), xe, wa.getBottom()), juce::PathStrokeType (1.0f));

    line (Marker::start);
    line (Marker::end);
    if (wave::loops (*z))
    {
        line (Marker::loopStart);
        line (Marker::loopEnd);
    }

    const auto handle = [&] (Marker m, float y)
    {
        const auto r = juce::Rectangle<float> (handleSize, handleSize).withCentre ({ std::floor (x (m)) + 0.5f, y });
        g.setColour (active (m) ? t.accentText : t.canvas);
        g.fillRect (r);
        g.setColour (t.accentText);
        g.drawRect (r, 1.2f);
    };
    handle (Marker::fadeIn, wa.getY() + 6.0f);
    handle (Marker::fadeOut, wa.getY() + 6.0f);
    if (wave::loops (*z))
        handle (Marker::crossfade, wa.getBottom() - 6.0f);

    {
        const auto ax = std::floor (x (Marker::anchor)) + 0.5f;
        juce::Path tri;
        tri.addTriangle (ax - 5.0f, wa.getBottom(), ax + 5.0f, wa.getBottom(), ax, wa.getBottom() - 9.0f);
        g.setColour (t.accentText);
        if (active (Marker::anchor))
            g.fillPath (tri);
        else
            g.strokePath (tri, juce::PathStrokeType (1.2f));
    }

    // The chips over the waveform, in the row above it (the clip leaves it open).
    const auto font = fonts->mono (type::label);
    const auto focused = hasKeyboardFocus (false);
    for (const auto& c : chips())
    {
        if (c.filled)
            chipCache.draw (g, c.area, c.text, t.accentFill, t.onAccent, font, 4.0f);
        else
        {
            chipCache.draw (g, c.area, c.text, t.raised, t.accentText, font, 4.0f);
            g.setColour (active (c.marker) ? t.accentText : t.line);
            g.drawRoundedRectangle (c.area.reduced (0.5f), 4.0f, 1.0f);
        }
        if (focused && (c.marker == keyed || (keyed == Marker::loopStart && c.marker == Marker::loop)))
            myzel::workbench::draw::focusRing (g, *this, c.area.expanded (2.0f), 5.0f);
    }

    if (focused && (keyed == Marker::fadeIn || keyed == Marker::fadeOut || keyed == Marker::anchor
                    || (keyed == Marker::crossfade && z->loop.crossfade == 0)))
    {
        const auto y = keyed == Marker::anchor ? wa.getBottom() - 5.0f : keyed == Marker::crossfade ? wa.getBottom() - 6.0f : wa.getY() + 6.0f;
        myzel::workbench::draw::focusRing (g, *this, juce::Rectangle<float> (14.0f, 14.0f).withCentre ({ x (keyed), y }), 3.0f);
    }
}

void WavePlot::drawPlayheads (juce::Graphics& g)
{
    if (shownHeads.empty())
        return;

    const auto& t = theme::current();
    const auto wa = waveArea().toFloat();
    const float dashes[] { 3.0f, 3.0f };
    g.setColour (t.text.withAlpha (0.6f));
    for (const auto x : shownHeads)
        g.drawDashedLine ({ (float) x + 0.5f, wa.getY() + 14.0f, (float) x + 0.5f, wa.getBottom() }, dashes, 2, 1.0f);
}

void WavePlot::drawAxis (juce::Graphics& g)
{
    const auto vis = view.visibleRange();
    const auto rate = view.fileRate();
    const auto wa = waveArea();
    if (vis.isEmpty() || rate <= 0.0 || wa.getWidth() <= 0)
        return;

    const auto pxPerSecond = wa.getWidth() * rate / (double) vis.getLength();
    static const double steps[] { 0.0005, 0.001, 0.002, 0.005, 0.01, 0.02, 0.05, 0.1, 0.2, 0.5, 1, 2, 5, 10, 15, 30, 60, 120, 300, 600 };
    auto step = steps[std::size (steps) - 1];
    for (const auto s : steps)
        if (s * pxPerSecond >= 70.0)
        {
            step = s;
            break;
        }

    const auto decimals = step >= 1.0 ? 0 : (int) std::ceil (-std::log10 (step) - 1.0e-9);
    const auto& t = theme::current();
    g.setColour (t.secondary);
    g.setFont (fonts->mono (type::axis));
    const auto first = std::ceil ((double) vis.getStart() / rate / step) * step;
    for (auto s = first; s * rate <= (double) vis.getEnd(); s += step)
    {
        const auto x = (float) xOf ((std::int64_t) std::llround (s * rate));
        const auto text = (s >= 60.0 ? wave::timeText ((std::int64_t) std::llround (s * rate), rate, decimals)
                                     : wave::fixed (s, decimals) + " s");
        auto r = juce::Rectangle<float> (80.0f, 14.0f).withCentre ({ x, (float) wa.getBottom() + 11.0f });
        // Half the side margin keeps the end labels off the window's edge and the column rule.
        const auto edge = (float) sideMargin * 0.5f;
        if (r.getX() < edge)
            r.setX (edge);
        if (r.getRight() > (float) getWidth() - edge)
            r.setX ((float) getWidth() - edge - r.getWidth());
        g.drawText (text, r, x - r.getX() < 30.0f ? juce::Justification::centredLeft
                                 : r.getRight() - x < 30.0f ? juce::Justification::centredRight : juce::Justification::centred, false);
    }
}

//==============================================================================
void WavePlot::setHover (Marker m)
{
    if (m == hover)
        return;
    hover = m;
    setMouseCursor (m == Marker::none ? juce::MouseCursor::NormalCursor : juce::MouseCursor::LeftRightResizeCursor);
    showHelpFor (m, false);
}

void WavePlot::showHelpFor (Marker m, bool fromFocus)
{
    myzel::workbench::reportHelp (*this, helpFor (wave::helpId (m)), true, fromFocus);
}

void WavePlot::mouseMove (const juce::MouseEvent& e)
{
    if (! dragging)
        setHover (markerAt (e.position));
}

void WavePlot::mouseExit (const juce::MouseEvent&)
{
    if (dragging)
        return;
    hover = Marker::none;
    setMouseCursor (juce::MouseCursor::NormalCursor);
    myzel::workbench::reportHelp (*this, helpFor ("waveDisplay"), false, false);
}

void WavePlot::endPress()
{
    if (dragging)
        view.getModel().endGesture();
    dragging = panning = false;
    pressed = Marker::none;
    press.release();
}

void WavePlot::mouseDown (const juce::MouseEvent& e)
{
    if (press.blocks (e))
        return;
    endPress();
    if (e.mods.isPopupMenu())
        return;
    endKeyBurst();
    press.take (e);
    pressed = markerAt (e.position);
    pressAt = lastAt = e.position;
    dragging = false;
    panning = pressed == Marker::none && waveArea().toFloat().contains (e.position) && ! view.visibleRange().isEmpty();
    panFrom = view.visibleRange();
}

void WavePlot::mouseDrag (const juce::MouseEvent& e)
{
    const auto wa = waveArea();
    if (wa.getWidth() <= 0 || ! press.owns (e))
        return;
    const auto fpp = (double) view.visibleRange().getLength() / wa.getWidth();

    if (pressed != Marker::none)
    {
        const auto* z = view.zone();
        if (z == nullptr)
            return;

        if (! dragging)
        {
            if (e.position.getDistanceFrom (pressAt) < 3.0f)
                return;
            dragFrame = (double) wave::markerFrame (*z, pressed, view.fileFrames());
            if (! view.beginZoneGesture (wave::editName (pressed)))
            {
                pressed = Marker::none;
                return;
            }
            dragging = true;
            fineDrag = e.mods.isShiftDown();
            lastAt = pressAt;
        }

        // A change of Shift goes on from where the marker stands, not from as far past its end as the hand went.
        if (e.mods.isShiftDown() != fineDrag)
        {
            fineDrag = ! fineDrag;
            dragFrame = (double) wave::markerFrame (*z, pressed, view.fileFrames());
            lastAt = e.position;
            return;
        }

        dragFrame += (double) (e.position.x - lastAt.x) * fpp * (fineDrag ? 0.2 : 1.0);
        lastAt = e.position;

        const auto frames = view.fileFrames();
        const auto target = snapped (pressed, (std::int64_t) std::llround (dragFrame), ! e.mods.isAltDown());
        view.zoneGestureEdit ([m = pressed, target, frames] (engine::Zone& zone) { wave::moveMarker (zone, m, target, frames); });
        return;
    }

    if (panning && ! panFrom.isEmpty())
    {
        const auto shift = (std::int64_t) std::llround ((double) (e.position.x - pressAt.x) * (double) panFrom.getLength() / wa.getWidth());
        view.setVisibleRange (panFrom - shift);
    }
}

void WavePlot::mouseUp (const juce::MouseEvent& e)
{
    if (! press.owns (e))
        return;
    endPress();
    setHover (markerAt (e.position));
}

void WavePlot::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (press.blocks (e) || markerAt (e.position) != Marker::none || view.zone() == nullptr)
        return;

    // A double-click on the audio fits the zone's region, a second one the whole file.
    const auto frames = view.fileFrames();
    const auto* z = view.zone();
    const juce::Range<std::int64_t> region (z->start, wave::regionEnd (*z, frames));
    view.setVisibleRange (view.visibleRange() == region ? juce::Range<std::int64_t> (0, frames) : region);
}

void WavePlot::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const auto vis = view.visibleRange();
    if (vis.isEmpty())
        return;

    if (e.mods.isCommandDown() || e.mods.isCtrlDown())
    {
        const auto dy = std::abs (w.deltaY) > 0.0f ? w.deltaY : w.deltaX;
        if (std::abs (dy) > 0.0f)
            view.zoomAround (frameAt (e.position.x), dy > 0.0f ? 0.8 : 1.25);
        return;
    }

    const auto d = std::abs (w.deltaX) > 0.0f ? -w.deltaX : -w.deltaY;
    view.setVisibleRange (vis + (std::int64_t) std::llround ((double) d * 0.5 * (double) vis.getLength()));
}

bool WavePlot::keyPressed (const juce::KeyPress& key)
{
    const auto* z = view.zone();
    const auto frames = view.fileFrames();
    if (z == nullptr || frames <= 0)
        return false;

    const auto code = key.getKeyCode();
    if (code == juce::KeyPress::upKey || code == juce::KeyPress::downKey)
    {
        endKeyBurst();
        std::vector<Marker> shownMarkers;
        for (const auto m : wave::keyboardMarkers)
            if (wave::shows (*z, m))
                shownMarkers.push_back (m);
        const auto it = std::find (shownMarkers.begin(), shownMarkers.end(), keyed);
        auto i = it == shownMarkers.end() ? 0 : (int) (it - shownMarkers.begin());
        i = (i + (code == juce::KeyPress::downKey ? 1 : -1) + (int) shownMarkers.size()) % (int) shownMarkers.size();
        keyed = shownMarkers[(size_t) i];
        showHelpFor (keyed, true);
        repaint();
        return true;
    }

    if (code == juce::KeyPress::leftKey || code == juce::KeyPress::rightKey)
    {
        if (! wave::shows (*z, keyed))
            keyed = Marker::start;

        if (! keyBurst)
        {
            if (! view.beginZoneGesture (wave::editName (keyed)))
                return true;
            keyBurst = true;
            burstZone = *z;
            keyFrame = wave::markerFrame (burstZone, keyed, frames);
        }

        const auto dir = code == juce::KeyPress::rightKey ? 1 : -1;
        const auto wa = waveArea();
        const auto fpp = wa.getWidth() > 0 ? (double) view.visibleRange().getLength() / wa.getWidth() : 1.0;
        auto target = keyFrame + dir * (key.getModifiers().isShiftDown() ? 1 : std::max<std::int64_t> (1, (std::int64_t) std::llround (fpp)));
        if (view.snapOn() && wave::snaps (keyed) && ! key.getModifiers().isShiftDown() && view.peakData() != nullptr)
            if (const auto c = view.peakData()->nextCrossing (keyFrame, dir, (std::int64_t) (0.05 * view.fileRate())); c >= 0)
                target = c;

        auto moved = burstZone;
        wave::moveMarker (moved, keyed, target, frames);
        keyFrame = wave::markerFrame (moved, keyed, frames);
        view.zoneGestureEdit ([m = keyed, f = keyFrame, frames] (engine::Zone& zone) { wave::moveMarker (zone, m, f, frames); });
        startTimer (keyBurstMs);
        return true;
    }

    if (key.getTextCharacter() == '+' || key.getTextCharacter() == '=' || key.getTextCharacter() == '-')
    {
        view.zoomAround (wave::markerFrame (*z, keyed, frames), key.getTextCharacter() == '-' ? 2.0 : 0.5);
        return true;
    }

    if (code == juce::KeyPress::homeKey)
    {
        view.setVisibleRange ({ 0, frames });
        return true;
    }
    return false;
}

void WavePlot::timerCallback()
{
    endKeyBurst();
}

void WavePlot::endKeyBurst()
{
    stopTimer();
    if (keyBurst)
    {
        keyBurst = false;
        view.getModel().endGesture();
    }
}

void WavePlot::focusGained (FocusChangeType)
{
    showHelpFor (keyed, true);
    repaint();
}

void WavePlot::focusLost (FocusChangeType)
{
    endKeyBurst();
    myzel::workbench::reportHelp (*this, helpFor (wave::helpId (keyed)), false, true);
    repaint();
}

} // namespace agate::ui
