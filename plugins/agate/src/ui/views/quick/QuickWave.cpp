#include "ui/views/quick/QuickWave.h"

#include "ui/Help.h"
#include "ui/Theme.h"
#include "ui/views/quick/QuickParts.h"

#include <utility>

namespace agate::ui::quick
{

using namespace myzel::workbench;

namespace
{
    constexpr float grabPixels = 5.0f, handleWidth = 10.0f, handleHeight = 7.0f;
    constexpr int auditionMs = 300;

    bool isFade (QuickWave::Marker m) noexcept { return m == QuickWave::Marker::fadeIn || m == QuickWave::Marker::fadeOut; }
}

QuickWave::QuickWave()
{
    setHelp (helpFor ("quickWave"));
    setTitle ("Waveform");
    setWantsKeyboardFocus (true);
    setOpaque (true);
}

QuickWave::~QuickWave()
{
    if (auditioning && onAudition != nullptr)
        onAudition (auditionSlice, false);
}

void QuickWave::setContent (Content c)
{
    if (c == shown)
        return;
    const auto soundChanged = c.frames != shown.frames || c.mode != shown.mode || c.message != shown.message;
    const auto selectionMoved = c.selected != shown.selected;
    shown = std::move (c);
    if (soundChanged || (selectionMoved && zoom > 1))
        fitView();
    repaint();
}

void QuickWave::setPeaks (const QuickPeaks::Summary* p, std::uint64_t revision)
{
    if (p == peaks && revision == peaksRevision)
        return;
    peaks = p;
    peaksRevision = revision;
    displayGain = 1.0f;
    if (p != nullptr && ! p->high.empty())
    {
        // Drawn to the sound's own peak, at most 24 dB up: a quiet take reads as clearly as a loud one.
        float lo = 0.0f, hi = 0.0f, rms = 0.0f;
        p->range (0, p->frames, lo, hi, rms);
        displayGain = 1.0f / std::max (0.0625f, std::max (std::abs (lo), std::abs (hi)));
    }
    repaint();
}

void QuickWave::setPlayheads (std::vector<std::int64_t> frames, std::vector<int> litSlices)
{
    if (frames == playheads && litSlices == lit)
        return;
    playheads = std::move (frames);
    lit = std::move (litSlices);
    repaint();
}

void QuickWave::setZoom (int factor)
{
    factor = juce::jlimit (1, 8, factor);
    if (factor == zoom)
        return;
    zoom = factor;
    fitView();
    repaint();
}

void QuickWave::setDropHighlight (bool on)
{
    if (on != dropHighlight)
    {
        dropHighlight = on;
        repaint();
    }
}

void QuickWave::fitView()
{
    const auto frames = std::max<std::int64_t> (1, shown.frames);
    const auto span = std::max<std::int64_t> (1, frames / zoom);

    // A zoomed view is centred on what is in focus: the selected slice, else the loop, else the start.
    auto centre = frames / 2;
    if (zoom > 1)
    {
        if (shown.mode == engine::QuickMode::slice && shown.selected >= 0 && shown.selected + 1 < (int) shown.markers.size())
            centre = (shown.markers[(size_t) shown.selected] + shown.markers[(size_t) shown.selected + 1]) / 2;
        else if (shown.loopMode != engine::LoopMode::off)
            centre = (shown.loopStart + shown.loopEnd) / 2;
        else
            centre = shown.start + span / 2;
    }

    viewFrom = juce::jlimit<std::int64_t> (0, frames - span, centre - span / 2);
    viewTo = viewFrom + span;
}

void QuickWave::resized()
{
    cache.invalidate();
}

//==============================================================================
juce::Rectangle<float> QuickWave::canvasArea() const
{
    auto area = getLocalBounds().toFloat();
    area.removeFromTop ((float) tagsHeight);
    area.removeFromBottom ((float) rulerHeight);
    return area;
}

float QuickWave::xOf (std::int64_t frame) const
{
    const auto c = canvasArea();
    return c.getX() + (float) ((double) (frame - viewFrom) * c.getWidth() / (double) std::max<std::int64_t> (1, viewTo - viewFrom));
}

std::int64_t QuickWave::frameAt (float x) const
{
    const auto c = canvasArea();
    const auto f = viewFrom + (std::int64_t) std::llround ((double) (x - c.getX()) / std::max (1.0f, c.getWidth()) * (double) (viewTo - viewFrom));
    return juce::jlimit<std::int64_t> (0, std::max<std::int64_t> (0, shown.frames), f);
}

std::vector<std::pair<QuickWave::Marker, int>> QuickWave::markers() const
{
    std::vector<std::pair<Marker, int>> list;
    if (shown.message.isNotEmpty() || shown.frames <= 0)
        return list;

    switch (shown.mode)
    {
        case engine::QuickMode::slice:
            for (int i = 1; i + 1 < (int) shown.markers.size(); ++i)
                list.emplace_back (Marker::slice, i);
            break;
        case engine::QuickMode::classic:
            list.emplace_back (Marker::start, 0);
            list.emplace_back (Marker::end, 0);
            if (shown.loopMode != engine::LoopMode::off)
            {
                list.emplace_back (Marker::loopStart, 0);
                list.emplace_back (Marker::loopEnd, 0);
            }
            break;
        case engine::QuickMode::oneShot:
            list.emplace_back (Marker::start, 0);
            list.emplace_back (Marker::end, 0);
            list.emplace_back (Marker::fadeIn, 0);
            list.emplace_back (Marker::fadeOut, 0);
            break;
        case engine::QuickMode::record:
            break;
    }
    return list;
}

std::int64_t QuickWave::frameOf (Marker m, int index) const
{
    switch (m)
    {
        case Marker::slice:     return shown.markers[(size_t) index];
        case Marker::start:     return shown.start;
        case Marker::end:       return shown.end;
        case Marker::loopStart: return shown.loopStart;
        case Marker::loopEnd:   return shown.loopEnd;
        case Marker::fadeIn:    return shown.start + shown.fadeIn;
        case Marker::fadeOut:   return shown.end - shown.fadeOut;
    }
    return 0;
}

std::optional<std::pair<QuickWave::Marker, int>> QuickWave::markerAt (juce::Point<float> p) const
{
    const auto canvas = canvasArea();
    if (p.y < canvas.getY() - (float) tagsHeight || p.y > canvas.getBottom())
        return std::nullopt;

    std::optional<std::pair<Marker, int>> best;
    auto bestDistance = grabPixels + 0.5f;
    for (const auto& m : markers())
    {
        // A fade's handle sits at the canvas's top: it is grabbed there, so the region's edges stay reachable below it.
        if (isFade (m.first) && p.y > canvas.getY() + 16.0f)
            continue;
        const auto d = std::abs (xOf (frameOf (m.first, m.second)) - p.x);
        if (d < bestDistance || (juce::approximatelyEqual (d, bestDistance) && isFade (m.first)))
        {
            bestDistance = d;
            best = m;
        }
    }
    return best;
}

int QuickWave::sliceAt (float x) const
{
    if (shown.mode != engine::QuickMode::slice || shown.markers.size() < 2)
        return -1;
    const auto f = frameAt (x);
    for (int i = 0; i + 1 < (int) shown.markers.size(); ++i)
        if (f >= shown.markers[(size_t) i] && f < shown.markers[(size_t) i + 1])
            return i;
    return -1;
}

//==============================================================================
void QuickWave::renderWave (juce::Graphics& g, juce::Rectangle<float> canvas, float scale) const
{
    const auto& t = theme::current();
    g.setColour (t.canvas);
    g.fillRect (canvas);

    const auto mid = canvas.getCentreY();
    const auto half = canvas.getHeight() * 0.5f - 2.0f;
    g.setColour (t.zeroLine);
    g.fillRect (canvas.getX(), mid - 0.5f, canvas.getWidth(), 1.0f);

    if (peaks == nullptr || peaks->high.empty() || shown.frames <= 0)
        return;

    // One physical column at a time: each spans the frames under it, never fewer than one bucket.
    const auto columns = juce::roundToInt (canvas.getWidth() * scale);
    const auto span = (double) (viewTo - viewFrom);
    const auto column = 1.0f / scale;
    for (int c = 0; c < columns; ++c)
    {
        const auto from = viewFrom + (std::int64_t) (span * c / columns);
        const auto to = std::max (from + 1, viewFrom + (std::int64_t) (span * (c + 1) / columns));
        float lo = 0.0f, hi = 0.0f, rms = 0.0f;
        peaks->range (from, to, lo, hi, rms);
        const auto x = canvas.getX() + (float) c * column;

        lo *= displayGain;
        hi *= displayGain;
        rms *= displayGain;
        const auto top = mid - juce::jlimit (-1.0f, 1.0f, hi) * half;
        const auto bottom = mid - juce::jlimit (-1.0f, 1.0f, lo) * half;
        g.setColour (t.signal);
        g.fillRect (x, top, column, std::max (column, bottom - top));

        const auto r = std::min (rms, std::max (std::abs (hi), std::abs (lo))) * half;
        g.setColour (t.signalCore);
        g.fillRect (x, mid - r, column, std::max (column, 2.0f * r));
    }
}

void QuickWave::paint (juce::Graphics& g)
{
    const auto& t = theme::current();
    g.fillAll (t.background);

    const auto canvas = canvasArea();
    const auto scale = std::max (0.25f, g.getInternalContext().getPhysicalPixelScaleFactor());

    if (shown.message.isNotEmpty())
    {
        g.setColour (t.canvas);
        g.fillRect (canvas);
        g.setColour (t.secondary);
        g.setFont (fonts->sans (type::control));
        g.drawFittedText (shown.message, canvas.reduced (24.0f).toNearestInt(), juce::Justification::centred, 3, 1.0f);
    }
    else
    {
        const auto key = juce::String (getWidth()) + "x" + juce::String (getHeight()) + "@" + juce::String (scale) + "/"
                         + juce::String ((int) theme::currentName()) + "/" + juce::String ((juce::pointer_sized_int) peaks) + "."
                         + juce::String ((juce::int64) peaksRevision) + "/" + juce::String (viewFrom) + "-" + juce::String (viewTo);
        const auto area = canvas.toNearestInt();
        cache.draw (g, key, area, scale, [&] (juce::Graphics& ig)
                    { renderWave (ig, area.withPosition (0, 0).toFloat(), scale); });

        if (peaks == nullptr)
        {
            g.setColour (t.faint);
            g.setFont (fonts->sans (type::control));
            g.drawText ("Reading the sound", canvas, juce::Justification::centred, false);
        }
        else if (peaks->error.isNotEmpty())
        {
            g.setColour (t.secondary);
            g.setFont (fonts->sans (type::control));
            g.drawText (peaks->error, canvas, juce::Justification::centred, false);
        }

        paintMarks (g, canvas);
        paintTags (g);
        paintRuler (g);
    }

    if (dropHighlight)
    {
        g.setColour (t.accentText);
        g.drawRect (canvas, 2.0f);
    }
    if (hasKeyboardFocus (false))
        draw::focusRing (g, *this, canvas.reduced (1.0f), 2.0f);
}

void QuickWave::paintMarks (juce::Graphics& g, juce::Rectangle<float> canvas)
{
    const auto& t = theme::current();
    g.saveState();
    g.reduceClipRegion (canvas.toNearestInt());

    const auto band = [&] (std::int64_t from, std::int64_t to, juce::Colour c)
    {
        const auto x0 = std::max (canvas.getX(), xOf (from)), x1 = std::min (canvas.getRight(), xOf (to));
        if (x1 > x0)
        {
            g.setColour (c);
            g.fillRect (x0, canvas.getY(), x1 - x0, canvas.getHeight());
        }
    };

    if (shown.mode == engine::QuickMode::slice)
    {
        for (int i = 0; i + 1 < (int) shown.markers.size(); ++i)
        {
            const auto playing = std::find (lit.begin(), lit.end(), i) != lit.end();
            if (i == shown.selected)
                band (shown.markers[(size_t) i], shown.markers[(size_t) i + 1], t.accentFill.withAlpha (0.22f));
            else if (playing)
                band (shown.markers[(size_t) i], shown.markers[(size_t) i + 1], t.accentFill.withAlpha (0.12f));
            else if (i % 2 == 1)
                band (shown.markers[(size_t) i], shown.markers[(size_t) i + 1], t.signal.withAlpha (0.08f));
        }
    }
    else if (shown.mode != engine::QuickMode::record)
    {
        // What the zone does not play fades back into the canvas.
        band (0, shown.start, t.canvas.withAlpha (0.7f));
        band (shown.end, shown.frames, t.canvas.withAlpha (0.7f));

        if (shown.mode == engine::QuickMode::classic && shown.loopMode != engine::LoopMode::off)
        {
            band (shown.loopStart, shown.loopEnd, t.accentFill.withAlpha (0.10f));
            band (shown.loopEnd - shown.crossfade, shown.loopEnd, t.accentFill.withAlpha (0.14f));
        }
        if (! lit.empty())
            band (shown.start, shown.end, t.accentFill.withAlpha (0.06f));
    }

    // Fades: a ramp from the region's edge to the handle.
    if (shown.mode == engine::QuickMode::oneShot)
    {
        g.setColour (t.accentText);
        const auto inX = xOf (shown.start + shown.fadeIn), outX = xOf (shown.end - shown.fadeOut);
        g.drawLine (xOf (shown.start), canvas.getBottom(), inX, canvas.getY() + 4.0f, 1.25f);
        g.drawLine (outX, canvas.getY() + 4.0f, xOf (shown.end), canvas.getBottom(), 1.25f);
        for (const auto x : { inX, outX })
            g.fillRect (juce::Rectangle<float> (8.0f, 8.0f).withCentre ({ x, canvas.getY() + 4.0f }));
    }

    for (const auto& [kind, index] : markers())
    {
        if (isFade (kind))
            continue;
        const auto x = xOf (frameOf (kind, index));
        g.setColour (t.accentText);
        g.fillRect (x - 0.75f, canvas.getY(), 1.5f, canvas.getHeight());

        juce::Path handle;
        handle.addTriangle (x - handleWidth * 0.5f, canvas.getY(), x + handleWidth * 0.5f, canvas.getY(), x, canvas.getY() + handleHeight);
        g.fillPath (handle);
    }

    g.setColour (t.text.withAlpha (0.55f));
    for (const auto f : playheads)
        if (f >= viewFrom && f < viewTo)
            g.fillRect (xOf (f) - 0.5f, canvas.getY(), 1.0f, canvas.getHeight());

    g.restoreState();
}

void QuickWave::paintTags (juce::Graphics& g)
{
    const auto& t = theme::current();
    const auto font = fonts->mono (type::axis);
    g.setFont (font);
    const auto row = getLocalBounds().toFloat().removeFromTop ((float) tagsHeight - 4.0f);

    const auto chip = [&] (float x, float right, const juce::String& text, bool chosen)
    {
        auto w = textWidth (font, text) + 12.0f;
        if (x + w > right)
            return false;
        const auto r = juce::Rectangle<float> (x, row.getY(), w, row.getHeight());
        g.setColour (chosen ? t.accentFill : t.raised);
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (chosen ? t.onAccent : t.secondary);
        g.drawText (text, r, juce::Justification::centred, false);
        return true;
    };

    const auto canvas = canvasArea();
    if (shown.mode == engine::QuickMode::slice)
    {
        for (int i = 0; i + 1 < (int) shown.markers.size(); ++i)
        {
            const auto x0 = std::max (canvas.getX(), xOf (shown.markers[(size_t) i]) + 2.0f);
            const auto x1 = std::min (canvas.getRight(), xOf (shown.markers[(size_t) i + 1]) - 2.0f);
            if (x1 <= canvas.getX() || x0 >= canvas.getRight())
                continue;
            const auto key = i < (int) shown.keys.size() ? keyName (shown.keys[(size_t) i]) : juce::String();
            // The whole tag where it fits, else the number alone.
            if (! chip (x0, x1, juce::String (i + 1) + " " + key, i == shown.selected))
                chip (x0, x1, juce::String (i + 1), i == shown.selected);
        }
        return;
    }

    if (shown.mode == engine::QuickMode::record)
        return;

    std::vector<std::pair<float, juce::String>> tags { { xOf (shown.start), "Start" } };
    if (shown.mode == engine::QuickMode::classic && shown.loopMode != engine::LoopMode::off)
        tags.emplace_back (xOf (shown.loopStart), "Loop");
    if (shown.reverse)
        tags.emplace_back (xOf (shown.start) + 52.0f, "Reverse");
    auto right = canvas.getRight();
    const auto endText = juce::String ("End");
    const auto endX = xOf (shown.end) - textWidth (font, endText) - 14.0f;
    chip (std::max (canvas.getX(), endX), right, endText, false);
    right = endX - 4.0f;
    for (auto it = tags.rbegin(); it != tags.rend(); ++it)
    {
        const auto x = std::max (canvas.getX(), it->first + 2.0f);
        if (chip (x, right, it->second, false))
            right = x - 4.0f;
    }
}

void QuickWave::paintRuler (juce::Graphics& g)
{
    const auto& t = theme::current();
    const auto font = fonts->mono (type::axis);
    g.setFont (font);
    g.setColour (t.secondary);
    const auto canvas = canvasArea();
    const auto row = juce::Rectangle<float> (canvas.getX(), canvas.getBottom() + 2.0f, canvas.getWidth(), (float) rulerHeight - 2.0f);

    // Beats from the sound's first slice (bar.beat in 4/4) where it has a tempo; else seconds.
    const auto origin = shown.mode == engine::QuickMode::slice && ! shown.markers.empty() ? shown.markers.front() : std::int64_t (0);
    auto unit = shown.beatFrames > 0.0 ? shown.beatFrames : shown.rate;
    if (unit <= 0.0)
        return;

    // Steps of a beat (or a second), doubled until labels sit at least 44 px apart.
    auto every = 1.0;
    while ((double) canvas.getWidth() * unit * every / (double) std::max<std::int64_t> (1, viewTo - viewFrom) < 44.0 && every < 4096.0)
        every *= 2.0;

    const auto first = std::ceil ((double) (viewFrom - origin) / (unit * every));
    for (auto n = first; origin + (std::int64_t) (n * unit * every) < viewTo; n += 1.0)
    {
        const auto at = origin + (std::int64_t) std::llround (n * unit * every);
        if (at < viewFrom)
            continue;
        const auto step = (std::int64_t) std::llround (n * every);
        const auto text = shown.beatFrames > 0.0 ? juce::String (step / 4 + 1) + "." + juce::String (step % 4 + 1)
                                                  : juce::String (step) + " s";
        const auto x = xOf (at) + 3.0f;
        if (x + textWidth (font, text) > canvas.getRight())
            break;
        g.drawText (text, row.withX (x).withWidth (60.0f), juce::Justification::centredLeft, false);
    }
}

//==============================================================================
void QuickWave::audition (int slice)
{
    if (auditioning && onAudition != nullptr)
        onAudition (auditionSlice, false);
    auditioning = onAudition != nullptr;
    auditionSlice = slice;
    if (auditioning)
        onAudition (slice, true);
}

void QuickWave::endAudition()
{
    if (! std::exchange (auditioning, false))
        return;
    if (onAudition != nullptr)
        onAudition (auditionSlice, false);
}

void QuickWave::endPress()
{
    if (dragging && pressedMarker.has_value() && onMarker != nullptr)
        onMarker (pressedMarker->first, pressedMarker->second, frameOf (pressedMarker->first, pressedMarker->second), Phase::end);
    dragging = false;
    pressedMarker.reset();
    press.release();
    pressSource.reset();
    if (! isTimerRunning())
        endAudition();
}

void QuickWave::frame()
{
    if (pressSource.has_value() && ! pressSource->isDragging())
        endPress();
}

void QuickWave::mouseDown (const juce::MouseEvent& e)
{
    if (press.blocks (e))
        return;
    endPress();

    if (shown.message.isNotEmpty() || shown.frames <= 0)
        return;

    if (e.mods.isPopupMenu())
    {
        showMenu (e.position);
        return;
    }

    press.take (e);
    if (e.source.isDragging())
        pressSource = e.source;
    pressedMarker = markerAt (e.position);

    if (pressedMarker.has_value() && e.mods.isAltDown() && pressedMarker->first == Marker::slice)
    {
        if (onDelete != nullptr)
            onDelete (pressedMarker->second);
        pressedMarker.reset();
        return;
    }

    if (pressedMarker.has_value() || ! canvasArea().contains (e.position))
        return;

    const auto slice = sliceAt (e.position.x);
    if (slice >= 0 && onSelect != nullptr)
        onSelect (slice);
    audition (shown.mode == engine::QuickMode::slice ? slice : -1);
}

void QuickWave::mouseDrag (const juce::MouseEvent& e)
{
    if (! pressedMarker.has_value() || ! press.owns (e) || onMarker == nullptr)
        return;

    if (! dragging)
    {
        if (e.getDistanceFromDragStart() < 3)
            return;
        dragging = true;
        onMarker (pressedMarker->first, pressedMarker->second, frameOf (pressedMarker->first, pressedMarker->second), Phase::begin);
    }

    auto f = frameAt (e.position.x);
    if (snap != nullptr && ! isFade (pressedMarker->first))
        f = snap (f);
    onMarker (pressedMarker->first, pressedMarker->second, f, Phase::move);
}

void QuickWave::mouseUp (const juce::MouseEvent& e)
{
    if (! press.owns (e))
        return;

    if (! dragging && pressedMarker.has_value() && pressedMarker->first == Marker::slice && onSelect != nullptr)
        onSelect (pressedMarker->second);
    endPress();
}

void QuickWave::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (press.blocks (e) || shown.mode != engine::QuickMode::slice || e.mods.isPopupMenu() || ! canvasArea().contains (e.position) || markerAt (e.position).has_value())
        return;
    auto f = frameAt (e.position.x);
    if (snap != nullptr)
        f = snap (f);
    if (onAdd != nullptr)
        onAdd (f);
}

void QuickWave::mouseMove (const juce::MouseEvent& e)
{
    const auto over = markerAt (e.position);
    setMouseCursor (over.has_value() ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
}

void QuickWave::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    if (zoom <= 1 || shown.frames <= 0)
    {
        Component::mouseWheelMove (e, wheel);
        return;
    }
    const auto delta = std::abs (wheel.deltaX) > std::abs (wheel.deltaY) ? wheel.deltaX : wheel.deltaY;
    const auto span = viewTo - viewFrom;
    const auto move = (std::int64_t) ((double) -delta * (double) span * 0.5);
    viewFrom = juce::jlimit<std::int64_t> (0, shown.frames - span, viewFrom + move);
    viewTo = viewFrom + span;
    repaint();
}

bool QuickWave::keyPressed (const juce::KeyPress& key)
{
    const auto code = key.getKeyCode();
    const auto slices = (int) shown.markers.size() - 1;

    if (shown.mode == engine::QuickMode::slice && slices > 0)
    {
        if (code == juce::KeyPress::leftKey || code == juce::KeyPress::rightKey)
        {
            const auto from = shown.selected < 0 ? 0 : shown.selected;
            const auto next = juce::jlimit (0, slices - 1, from + (code == juce::KeyPress::leftKey ? -1 : 1));
            if (onSelect != nullptr)
                onSelect (next);
            return true;
        }
        if ((code == juce::KeyPress::deleteKey || code == juce::KeyPress::backspaceKey) && shown.selected >= 1)
        {
            if (onDelete != nullptr)
                onDelete (shown.selected);
            return true;
        }
    }

    if (code == juce::KeyPress::returnKey && shown.frames > 0 && shown.message.isEmpty())
    {
        audition (shown.mode == engine::QuickMode::slice ? std::max (0, shown.selected) : -1);
        startTimer (auditionMs);
        return true;
    }
    return false;
}

void QuickWave::timerCallback()
{
    stopTimer();
    endAudition();
}

void QuickWave::showMenu (juce::Point<float> at)
{
    if (shown.mode != engine::QuickMode::slice)
        return;

    const auto marker = markerAt (at);
    const auto frame = snap != nullptr ? snap (frameAt (at.x)) : frameAt (at.x);
    juce::PopupMenu menu;
    menu.addItem (1, "Add a marker here", ! marker.has_value());
    menu.addItem (2, "Delete this marker", marker.has_value() && marker->first == Marker::slice);

    juce::Component::SafePointer<QuickWave> safe (this);
    const auto index = marker.has_value() ? marker->second : -1;
    myzel::workbench::openMenu (menu, juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (
                                    juce::Rectangle<int> (1, 1).withPosition (localPointToGlobal (at.toInt()))),
                                [safe, frame, index] (int item)
                                {
                                    if (safe == nullptr)
                                        return;
                                    if (item == 1 && safe->onAdd != nullptr)
                                        safe->onAdd (frame);
                                    else if (item == 2 && safe->onDelete != nullptr)
                                        safe->onDelete (index);
                                });
}

} // namespace agate::ui::quick
