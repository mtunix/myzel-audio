#include "ui/KeyEqView.h"

#include "plugin/Parameters.h"
#include "plugin/PluginProcessor.h"

namespace basalt::ui
{

namespace
{
    using Handle = KeyEqView::Handle;
    constexpr float axisHeight = 20.0f, fieldRows = 58.0f, side = 10.0f;
}

//==============================================================================
double KeySpectrum::hzAt (double proportion) noexcept { return lowestHz * std::pow (highestHz / lowestHz, proportion); }
double KeySpectrum::proportionOf (double hz) noexcept { return std::log (std::max (hz, 1.0) / lowestHz) / std::log (highestHz / lowestHz); }

void KeySpectrum::prepare (double sampleRate)
{
    rate = sampleRate;
    const auto order = 13 + juce::jlimit (0, 2, juce::roundToInt (std::log2 (rate / 48000.0)));
    const auto n = 1 << order;
    fft = std::make_unique<juce::dsp::FFT> (order);
    samples.assign ((size_t) n, {});
    frame.assign ((size_t) n, {});
    bins.assign ((size_t) n, {});
    cumulative.assign ((size_t) n / 2 + 2, 0.0);
    window.resize ((size_t) n);
    for (int i = 0; i < n; ++i)
        window[(size_t) i] = (float) (0.5 - 0.5 * std::cos (juce::MathConstants<double>::twoPi * i / n));
    const auto half = std::exp2 (1.0 / 12.0), binHz = rate / n;
    for (size_t p = 0; p < bands.size(); ++p)
    {
        const auto hz = hzAt ((double) p / (numPoints - 1));
        bands[p] = { hz / half / binHz, hz * half / binHz };
    }
    power = {};
    shown.fill (lowDb);
    last = -1;
}

bool KeySpectrum::update (const dsp::DisplayFeed& feed)
{
    if (feed.sampleRate() <= 0.0)
        return false;
    if (! juce::exactlyEqual (feed.sampleRate(), rate) || feed.epoch() != epoch)
    {
        epoch = feed.epoch();
        prepare (feed.sampleRate());
    }

    const auto& ring = feed.keySamples();
    const auto n = (int) samples.size();
    const auto end = ring.count();
    if (end == last || end < n)
        return false;

    auto cursor = end - n;
    if (ring.read (cursor, samples.data(), n) != n)
        return false;
    const auto seconds = last < 0 ? 1.0 : (double) (end - last) / rate;
    last = end;

    // Left and right as one complex signal: the powers of a bin and its mirror add up to both channels', doubled.
    // One-sided power over the mean square of a Hann window, the channels' mean; twice that, so a sine reads its peak.
    const auto numBins = n / 2 + 1;
    const auto scale = 0.5 * 2.0 * 16.0 / (3.0 * (double) n * (double) n) * 0.5;
    for (size_t i = 0; i < samples.size(); ++i)
    {
        const auto [left, right] = samples[i].value;
        frame[i] = std::isfinite (left) && std::isfinite (right) ? juce::dsp::Complex<float> { left * window[i], right * window[i] }
                                                                 : juce::dsp::Complex<float> {};
    }
    fft->perform (frame.data(), bins.data(), false);
    cumulative[0] = 0.0;
    for (int k = 0; k < numBins; ++k)
        cumulative[(size_t) k + 1] = scale * ((double) std::norm (bins[(size_t) k]) + (double) std::norm (bins[(size_t) ((n - k) % n)]));
    for (size_t k = 1; k < cumulative.size(); ++k)
        cumulative[k] += cumulative[k - 1];

    // A bin holds its power evenly over its width, so a band narrower than one takes its share of it.
    const auto at = [&] (double bin)
    {
        const auto u = std::clamp (bin + 0.5, 0.0, (double) numBins);
        const auto j = std::min ((int) u, numBins - 1);
        return cumulative[(size_t) j] + (u - j) * (cumulative[(size_t) j + 1] - cumulative[(size_t) j]);
    };
    const auto attack = 1.0 - std::exp (-seconds / 0.02), release = 1.0 - std::exp (-seconds / 0.3);
    auto moved = false;
    for (size_t p = 0; p < shown.size(); ++p)
    {
        const auto wanted = std::max (0.0, at (bands[p].second) - at (bands[p].first));
        power[p] += (wanted > power[p] ? attack : release) * (wanted - power[p]);
        const auto db = std::max (powerToDb (power[p]), lowDb);
        moved = moved || ! juce::exactlyEqual (db, shown[p]);
        shown[p] = db;
    }
    return moved;
}

//==============================================================================
KeyEqView::KeyEqView (BasaltController& c, dsp::DisplayFeed& f)
    : controller (c), feed (f),
      highPassBinding (c, params::keyHpf), lowPassBinding (c, params::keyLpf), bellFreqBinding (c, params::keyBellFreq),
      bellGainBinding (c, params::keyBellGain), bellQBinding (c, params::keyBellQ),
      highPass (highPassBinding, "HPF"), lowPass (lowPassBinding, "LPF"), bellFreq (bellFreqBinding, "Bell"),
      bellGain (bellGainBinding, "Gain"), bellQ (bellQBinding, "Q")
{
    setOpaque (true);
    setTitle ("Key EQ");
    setDescription (helpFor ("keyEq").text);
    setFocusContainerType (FocusContainerType::focusContainer);

    auto order = 1;
    for (auto* field : fields())
    {
        field->setHelp (field->getBinding().help());
        addAndMakeVisible (field);
        field->setExplicitFocusOrder (order++);
    }
    highPass.setTitle ("Key high-pass");
    lowPass.setTitle ("Key low-pass");
    bellFreq.setTitle ("Key bell frequency");
    bellGain.setTitle ("Key bell gain");
    bellQ.setTitle ("Key bell Q");
}

KeyEqView::~KeyEqView()
{
    endWheel();
    releaseHandle();
    feed.setKeyWanted (false);
}

void KeyEqView::visibilityChanged()
{
    feed.setKeyWanted (isVisible());
    if (! isVisible())
    {
        endWheel();
        releaseHandle();
    }
}

std::array<float, 5> KeyEqView::settings() const
{
    return { controller.plain (params::keyHpf), controller.plain (params::keyLpf), controller.plain (params::keyBellFreq),
             controller.plain (params::keyBellGain), controller.plain (params::keyBellQ) };
}

void KeyEqView::update (double dt)
{
    for (auto* field : fields())
        field->update();

    // Fifteen times a second: the windows are 171 ms and still overlap by 60 %.
    const auto highest = [this] { return *std::max_element (spectrum.levels().begin(), spectrum.levels().end()); };
    const auto before = highest();
    auto changed = false;
    if ((sinceSpectrum += dt) >= 1.0 / 15.0 - 0.002)
    {
        sinceSpectrum = 0.0;
        changed = spectrum.update (feed);
    }

    const auto now = settings();
    const auto retraced = now != shownSettings || ! juce::exactlyEqual (feed.sampleRate(), shownRate);
    const auto restyled = shownTheme != theme::currentName();
    if (changed || retraced || restyled)
    {
        shownSettings = now;
        shownRate = feed.sampleRate();
        if (retraced)
            traceResponse();
        shownTheme = theme::currentName();
        if (restyled)
            grid = {};

        // A moving spectrum touches nothing above its highest point.
        auto area = plot.expanded (side, 20.0f);
        if (! retraced && ! restyled)
            area = plot.withTop (yOfLevel (std::max (before, highest()))).expanded (2.0f);
        asked = area.getSmallestIntegerContainer().getIntersection (getLocalBounds());
        ++repaintsAsked;
        repaint (asked);
    }
}

void KeyEqView::resized()
{
    plot = getLocalBounds().toFloat().reduced (side, 0.0f).withTop (10.0f);
    plot = plot.withBottom (std::max (plot.getY() + 20.0f, (float) getHeight() - fieldRows - axisHeight));

    grid = {};
    traceResponse();

    const auto row = [this] (std::initializer_list<std::pair<ValueField*, std::pair<float, float>>> items, float y)
    {
        auto total = 0.0f;
        for (const auto& [field, widths] : items)
        {
            field->setWidths (widths.first, widths.second);
            total += field->idealWidth();
        }
        const auto gap = std::max (4.0f, ((float) getWidth() - 2.0f * side - total) / (float) (items.size() - 1));
        auto x = side;
        for (const auto& [field, widths] : items)
        {
            field->setBounds (juce::Rectangle<float> (x, y, field->idealWidth(), ValueField::height).toNearestInt());
            x += field->idealWidth() + gap;
        }
    };
    const auto top = (float) getHeight() - fieldRows + 4.0f;
    row ({ { &highPass, { 27.0f, 72.0f } }, { &lowPass, { 24.0f, 76.0f } } }, top);
    row ({ { &bellFreq, { 20.0f, 70.0f } }, { &bellGain, { 25.0f, 68.0f } }, { &bellQ, { 9.0f, 46.0f } } }, top + 27.0f);
}

float KeyEqView::xOf (double hz) const noexcept { return plot.getX() + (float) std::clamp (KeySpectrum::proportionOf (hz), 0.0, 1.0) * plot.getWidth(); }
float KeyEqView::yOfLevel (float db) const noexcept { return plot.getY() + juce::jlimit (0.0f, 1.0f, db / KeySpectrum::lowDb) * plot.getHeight(); }
double KeyEqView::hzAt (float x) const noexcept { return KeySpectrum::hzAt (std::clamp ((double) ((x - plot.getX()) / plot.getWidth()), 0.0, 1.0)); }
float KeyEqView::yOfGain (float db) const noexcept { return plot.getCentreY() - juce::jlimit (-gainSpan, gainSpan, db) / gainSpan * 0.5f * plot.getHeight(); }
float KeyEqView::gainAt (float y) const noexcept { return (plot.getCentreY() - y) / (0.5f * plot.getHeight()) * gainSpan; }

dynamics::KeyEqSettings KeyEqView::eqSettings() const { return controller.getProcessor().readSettings().keyEq; }

double KeyEqView::responseDb (const dynamics::KeyEqSettings& s, double hz) const
{
    const auto rate = feed.sampleRate() > 0.0 ? feed.sampleRate() : 48000.0;

    // The filters are bilinear, exact at their own frequency: the ratio of the warped frequencies stands in for f/fc.
    const auto warped = [rate] (double f) { return std::tan (juce::MathConstants<double>::pi * std::min (f / rate, 0.4999)); };
    const auto ratio = [&] (double centre) { return warped (hz) / warped (centre); };

    auto db = 0.0;
    if (s.highPass)
    {
        const auto w4 = std::pow (ratio (s.highPassHz), 4.0);
        db += 10.0 * std::log10 (std::max (w4 / (1.0 + w4), 1.0e-12));
    }
    if (s.lowPass)
        db -= 10.0 * std::log10 (1.0 + std::pow (ratio (s.lowPassHz), 4.0));
    if (! juce::exactlyEqual (s.bellDb, 0.0))
    {
        const auto a = std::pow (10.0, s.bellDb / 40.0), w = ratio (s.bellHz);
        const auto flat = (1.0 - w * w) * (1.0 - w * w), boost = w * a / s.bellQ, cut = w / (a * s.bellQ);
        db += 10.0 * std::log10 ((flat + boost * boost) / (flat + cut * cut));
    }
    return db;
}

juce::Point<float> KeyEqView::positionOf (Handle h) const
{
    switch (h)
    {
        case Handle::highPass:
        {
            const auto hz = controller.plain (params::keyHpf);
            return { xOf (hz), yOfGain (params::isKeyHpfOff (hz) ? 0.0f : -3.0f) };
        }
        case Handle::lowPass:
        {
            const auto hz = controller.plain (params::keyLpf);
            return { xOf (hz), yOfGain (params::isKeyLpfOff (hz) ? 0.0f : -3.0f) };
        }
        case Handle::bell: return { xOf (controller.plain (params::keyBellFreq)), yOfGain (controller.plain (params::keyBellGain)) };
        case Handle::none: break;
    }
    return {};
}

KeyEqView::Handle KeyEqView::handleAt (juce::Point<float> p) const
{
    auto best = Handle::none;
    auto nearest = grab;
    for (const auto h : { Handle::bell, Handle::highPass, Handle::lowPass })
        if (const auto d = positionOf (h).getDistanceFrom (p); d < nearest)
        {
            nearest = d;
            best = h;
        }
    return best;
}

//==============================================================================
void KeyEqView::paintGrid (juce::Graphics& g)
{
    const auto& t = theme::current();
    g.fillAll (t.canvas);

    const auto font = fonts->mono (type::axis);
    g.setFont (font);
    for (const auto& [hz, name] : std::initializer_list<std::pair<double, const char*>> { { 50.0, "" }, { 100.0, "100" }, { 200.0, "" }, { 500.0, "" },
                                                                                          { 1000.0, "1k" }, { 2000.0, "" }, { 5000.0, "" }, { 10000.0, "10k" } })
    {
        const auto x = xOf (hz);
        g.setColour (t.lineSoft);
        g.fillRect (std::round (x), plot.getY(), 1.0f, plot.getHeight());
        g.setColour (t.secondary);
        g.drawText (name, juce::Rectangle<float> (x - 16.0f, plot.getBottom() + 4.0f, 32.0f, 12.0f), juce::Justification::centred, false);
    }
    for (const auto db : { 12.0f, 0.0f, -12.0f })
    {
        g.setColour (db > -1.0f && db < 1.0f ? t.zeroLine : t.lineSoft);
        g.fillRect (plot.getX(), std::round (yOfGain (db)), plot.getWidth(), 1.0f);
        g.setColour (t.secondary);
        const auto text = db > 1.0f ? juce::String ("+12") : withMinus (juce::String (juce::roundToInt (db)));
        g.drawText (text, juce::Rectangle<float> (plot.getX() + 10.0f, yOfGain (db) + 1.0f, 24.0f, 12.0f), juce::Justification::centredLeft, false);
    }

    g.setColour (t.zeroLine);
    g.fillRect (0.0f, (float) getHeight() - fieldRows, (float) getWidth(), 1.0f);
}

void KeyEqView::traceResponse()
{
    response.clear();
    const auto s = eqSettings();
    const auto points = std::max (2, (int) plot.getWidth());
    for (int i = 0; i <= points; ++i)
    {
        const auto x = plot.getX() + plot.getWidth() * (float) i / (float) points;
        const juce::Point<float> p { x, yOfGain ((float) responseDb (s, hzAt (x))) };
        if (i == 0)
            response.startNewSubPath (p);
        else
            response.lineTo (p);
    }

    // Outlined once: it stands still while the spectrum moves behind it.
    juce::PathStrokeType (1.75f).createStrokedPath (responseOutline, response, {}, 2.0f);
}

void KeyEqView::paint (juce::Graphics& g)
{
    const auto& t = theme::current();
    const auto scale = std::max (0.25f, g.getInternalContext().getPhysicalPixelScaleFactor());
    if (! grid.isValid() || ! juce::exactlyEqual (scale, gridScale))
    {
        grid = opaque::make (juce::roundToInt ((float) getWidth() * scale), juce::roundToInt ((float) getHeight() * scale), scale);
        juce::Graphics sg (grid);
        sg.addTransform (juce::AffineTransform::scale (scale));
        paintGrid (sg);
        gridScale = scale;
    }
    opaque::draw (g, grid, 0, 0, scale);

    juce::Path top;
    for (size_t p = 0; p < spectrum.levels().size(); ++p)
    {
        const juce::Point<float> at { plot.getX() + (float) p / (float) (KeySpectrum::numPoints - 1) * plot.getWidth(), yOfLevel (spectrum.levels()[p]) };
        if (p == 0)
            top.startNewSubPath (at);
        else
            top.lineTo (at);
    }
    auto area = top;
    area.lineTo (plot.getRight(), plot.getBottom());
    area.lineTo (plot.getX(), plot.getBottom());
    area.closeSubPath();
    // Translucent: the grid stays readable through it.
    g.setColour (t.signal.withMultipliedAlpha (0.3f));
    g.fillPath (area);
    g.setColour (t.signal);
    g.strokePath (top, juce::PathStrokeType (1.0f));

    g.setColour (t.accentText);
    g.fillPath (responseOutline);

    for (const auto h : { Handle::highPass, Handle::lowPass, Handle::bell })
    {
        const auto active = h == hovered || h == dragged;
        const auto off = (h == Handle::highPass && params::isKeyHpfOff (controller.plain (params::keyHpf)))
                      || (h == Handle::lowPass && params::isKeyLpfOff (controller.plain (params::keyLpf)))
                      || (h == Handle::bell && std::abs (controller.plain (params::keyBellGain)) < 0.05f);
        const auto disc = juce::Rectangle<float> (0.0f, 0.0f, 0.0f, 0.0f).withPosition (positionOf (h)).expanded (active ? 7.0f : 5.5f);
        g.setColour (off ? t.canvas : t.accentText);
        g.fillEllipse (disc);
        g.setColour (off ? t.accentText : t.canvas);
        g.drawEllipse (disc, 1.5f);
    }
}

//==============================================================================
void KeyEqView::mouseMove (const juce::MouseEvent& e)
{
    const auto h = handleAt (e.position);
    if (h != hovered)
    {
        hovered = h;
        repaint();
    }
    setMouseCursor (h == Handle::none ? juce::MouseCursor::NormalCursor
                                      : (h == Handle::bell ? juce::MouseCursor::UpDownLeftRightResizeCursor : juce::MouseCursor::LeftRightResizeCursor));

    auto text = controller.help ("keyEq");
    if (h == Handle::bell)
        text = withHint (controller.help (params::keyBellFreq), "drag the handle, turn the wheel for its Q, double-click for 0 dB");
    else if (h != Handle::none)
        text = withHint (controller.help (h == Handle::highPass ? params::keyHpf : params::keyLpf), "drag the handle, double-click for off");
    reportHelp (*this, text, true, false);
    helpShown = true;
}

void KeyEqView::mouseExit (const juce::MouseEvent&)
{
    if (dragged != Handle::none)
        return;
    if (std::exchange (hovered, Handle::none) != Handle::none)
        repaint();
    if (std::exchange (helpShown, false))
        reportHelp (*this, {}, false, false);
}

void KeyEqView::mouseDown (const juce::MouseEvent& e)
{
    if (press.blocks (e))
        return;
    releaseHandle();
    endWheel();
    controller.endBursts();
    dragged = e.mods.isPopupMenu() ? Handle::none : handleAt (e.position);
    if (dragged != Handle::none)
        press.take (e);
    fine = e.mods.isShiftDown();
    placeFrom = positionOf (dragged);
    pointerFrom = e.position;
}

void KeyEqView::mouseDrag (const juce::MouseEvent& e)
{
    if (dragged == Handle::none || ! press.owns (e))
        return;

    const auto* id = dragged == Handle::highPass ? params::keyHpf : (dragged == Handle::lowPass ? params::keyLpf : params::keyBellFreq);
    if (! editing)
    {
        if (e.getDistanceFromDragStart() < 3)
            return;
        editing = true;
        controller.beginEdit (id);
        if (dragged == Handle::bell)
            controller.beginEdit (params::keyBellGain, false);

        // What the detector hears, while its filters move.
        if (controller.listen() == Listen::output)
        {
            listenBefore = static_cast<int> (Listen::output);
            controller.setPlain (params::listen, (float) static_cast<int> (Listen::key));
        }
    }

    // Shift moves a fifth as far; pressing it or letting go moves nothing, and the drag goes on from where the handle stands.
    if (e.mods.isShiftDown() != fine)
    {
        fine = ! fine;
        placeFrom = positionOf (dragged);
        pointerFrom = e.position;
        return;
    }
    const auto p = placeFrom + (e.position - pointerFrom) * (fine ? interaction::fineFactor : 1.0f);
    const auto set = [this] (const char* which, float value)
    {
        auto& param = controller.parameter (which);
        const auto& range = param.getNormalisableRange();
        param.setValueNotifyingHost (param.convertTo0to1 (juce::jlimit (range.start, range.end, value)));
    };
    set (id, (float) hzAt (p.x));
    if (dragged == Handle::bell)
        set (params::keyBellGain, gainAt (p.y));
}

void KeyEqView::releaseHandle()
{
    if (editing)
    {
        if (dragged == Handle::bell)
            controller.endEdit (params::keyBellGain);
        controller.endEdit (dragged == Handle::highPass ? params::keyHpf : (dragged == Handle::lowPass ? params::keyLpf : params::keyBellFreq));
    }
    editing = false;
    dragged = Handle::none;
    press.release();
    if (listenBefore)
        controller.setPlain (params::listen, (float) *std::exchange (listenBefore, std::nullopt));
}

void KeyEqView::mouseUp (const juce::MouseEvent& e)
{
    if (press.blocks (e))
        return;
    releaseHandle();
    hovered = handleAt (e.position);
    repaint();
}

void KeyEqView::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu() || press.blocks (e))
        return;
    switch (handleAt (e.position))
    {
        case Handle::highPass: controller.resetToDefault (params::keyHpf); break;
        case Handle::lowPass:  controller.resetToDefault (params::keyLpf); break;
        case Handle::bell:     controller.resetToDefault (params::keyBellGain); break;
        case Handle::none:     break;
    }
}

void KeyEqView::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    if (dragged != Handle::none || handleAt (e.position) != Handle::bell)
        return;
    if (! wheeling)
    {
        controller.endBursts();
        wheeling = true;
        controller.beginEdit (params::keyBellQ);
    }
    startTimer (interaction::wheelGestureMs);

    auto& p = controller.parameter (params::keyBellQ);
    const auto delta = std::abs (wheel.deltaX) > std::abs (wheel.deltaY) ? -wheel.deltaX : wheel.deltaY;   // Shift turns the axis on macOS
    const auto travel = delta * (wheel.isReversed ? -0.15f : 0.15f) * (e.mods.isShiftDown() ? interaction::fineFactor : 1.0f);
    p.setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, p.getValue() + travel));
}

void KeyEqView::timerCallback()
{
    endWheel();
}

void KeyEqView::endWheel()
{
    stopTimer();
    if (std::exchange (wheeling, false))
        controller.endEdit (params::keyBellQ);
}

} // namespace basalt::ui
