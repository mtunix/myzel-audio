#include "ui/CurveView.h"

#include "dsp/chain/Engines.h"
#include "plugin/Parameters.h"

namespace basalt::ui
{

namespace
{
    using Handle = CurveView::Handle;
    constexpr std::array handles { Handle::threshold, Handle::ratio, Handle::kneeLow, Handle::kneeHigh, Handle::floor };
}

CurveView::CurveView (BasaltController& c, DisplayModel& m)
    : controller (c), model (m), edit (c)
{
    setOpaque (true);
    setTitle ("Curve");
    setDescription (helpFor ("curve").text);
    follow();
}

CurveView::~CurveView() = default;

std::unique_ptr<juce::AccessibilityHandler> CurveView::createAccessibilityHandler()
{
    // A picture: every handle is a knob's parameter, which the knob alone offers.
    return std::make_unique<juce::AccessibilityHandler> (*this, juce::AccessibilityRole::image);
}

float CurveView::xOf (float inDb) const noexcept
{
    const auto w = std::max (1.0f, (float) getWidth() - 2.0f * side);
    return side + juce::jlimit (0.0f, 1.0f, 1.0f - inDb / Ruler::lowDb) * w;
}

float CurveView::dbAtX (float x) const noexcept
{
    const auto w = std::max (1.0f, (float) getWidth() - 2.0f * side);
    return juce::jlimit (Ruler::lowDb, 0.0f, Ruler::lowDb * (1.0f - (x - side) / w));
}

float CurveView::outputFor (float inDb) const
{
    return inDb - (float) engine->staticReduction (shown.params, inDb);
}

bool CurveView::follow()
{
    const auto params = controller.modelParams();
    const auto which = controller.engine();
    if (engine != nullptr && which == shown.engine && sameSettings (params, shown.params) && controller.bypassed() == shown.bypassed
        && theme::currentName() == shown.theme)
        return false;

    if (engine == nullptr || which != shown.engine)
    {
        engine = dsp::makeEngine (static_cast<dsp::Engine> (which));
        engine->prepare (48000.0);
    }
    shown = { which, static_cast<int> (controller.model()), params, controller.bypassed(), theme::currentName() };
    bend = (float) engine->bendDb (shown.params);
    curveValid = false;
    return true;
}

juce::Rectangle<float> CurveView::dotsArea() const
{
    juce::Rectangle<float> area;
    const auto r = ruler();
    for (const auto& d : model.trail())
        if (d.inDb > Ruler::lowDb)
        {
            const auto p = juce::Rectangle<float> (xOf (d.inDb), r.yOf (d.outDb), 0.0f, 0.0f).expanded (8.0f);
            area = area.isEmpty() ? p : area.getUnion (p);
        }
    return area;
}

void CurveView::redraw()
{
    curveValid = false;
    repaint();
}

void CurveView::update (double dt)
{
    sinceDots += dt;
    if (follow())
    {
        asked = getLocalBounds();
        ++repaintsAsked;
        repaint();
    }

    // The dot thirty times a second, like the meters.
    if (sinceDots < 1.0 / 30.0 - 0.002)
        return;
    sinceDots = 0.0;

    const auto dots = dotsArea();
    if (dots.isEmpty() && shownDots.isEmpty())
        return;
    if (dots == shownDots && model.trail().front().inDb <= Ruler::lowDb && model.dot().inDb <= Ruler::lowDb)
        return;
    asked = (dots.isEmpty() ? shownDots : dots.getUnion (shownDots.isEmpty() ? dots : shownDots)).getSmallestIntegerContainer().getIntersection (getLocalBounds());
    repaint (asked);
    ++repaintsAsked;
    shownDots = dots;
}

//==============================================================================
float CurveView::ratioInput() const
{
    if (! controller.lifts())
        return 0.0f;
    // Upward's ratio acts between Floor and Threshold: its handle sits half way down.
    const auto low = std::max ((float) shown.params.floorDb + 6.0f, Ruler::lowDb);
    return 0.5f * (low + (float) shown.params.curve.thresholdDb);
}

float CurveView::ratioFor (float outDb) const
{
    const auto in = ratioInput();
    const auto sign = controller.lifts() ? -1.0f : 1.0f;
    const auto changeAt = [&] (float ratio) { return sign * (float) engine->staticReduction (controller.modelParams (ratio), in); };

    // Where Range or the model ends the change, the Ratio that is already there stays.
    constexpr auto same = 0.01f;
    const auto now = controller.plain (params::ratio);
    const auto most = changeAt (params::ratioInfinity), highest = changeAt (params::ratioMax);
    const auto wanted = juce::jlimit (changeAt (params::ratioMin), most, sign * (in - outDb));
    if (std::abs (changeAt (now) - wanted) <= same)
        return now;
    if (wanted > highest)
        return wanted > 0.5f * (highest + most) ? params::ratioInfinity : params::ratioMax;

    // In 1/Ratio, in which the curve is close to straight.
    auto low = 1.0f / params::ratioMax, high = 1.0f / params::ratioMin;
    for (int i = 0; i < 24; ++i)
    {
        const auto middle = 0.5f * (low + high);
        (changeAt (1.0f / middle) >= wanted - 0.1f * same ? low : high) = middle;
    }
    return 1.0f / low;
}

bool CurveView::ratioFolds() const
{
    const auto in = ratioInput();
    const auto sign = controller.lifts() ? -1.0f : 1.0f;
    auto before = 0.0f;
    for (const auto ratio : { 1.5f, 2.0f, 3.0f, 4.0f, 6.0f, 8.0f, 10.0f, 12.0f, 16.0f, params::ratioMax, params::ratioInfinity })
    {
        const auto change = sign * (float) engine->staticReduction (controller.modelParams (ratio), in);
        if (change < before - 0.01f)
            return true;
        before = change;
    }
    return false;
}

bool CurveView::isShown (Handle h) const
{
    const auto threshold = (float) shown.params.curve.thresholdDb;
    const auto lifts = controller.lifts();
    switch (h)
    {
        case Handle::threshold: return true;
        // Within 3 dB of the threshold there is no slope left to take hold of.
        case Handle::ratio:     return std::abs (ratioInput() - threshold) >= 3.0f;
        case Handle::kneeLow:   return shown.params.curve.kneeDb >= 1.0 && bend - 0.5f * (float) shown.params.curve.kneeDb > Ruler::lowDb;
        case Handle::kneeHigh:  return shown.params.curve.kneeDb >= 1.0 && bend + 0.5f * (float) shown.params.curve.kneeDb < 0.0f;
        case Handle::floor:     return lifts;
        case Handle::none:      break;
    }
    return false;
}

juce::Point<float> CurveView::positionOf (Handle h) const
{
    const auto threshold = (float) shown.params.curve.thresholdDb;
    const auto half = 0.5f * (float) shown.params.curve.kneeDb;
    auto in = threshold;
    switch (h)
    {
        case Handle::ratio:    in = ratioInput(); break;
        case Handle::kneeLow:  in = bend - half; break;
        case Handle::kneeHigh: in = bend + half; break;
        case Handle::floor:    in = std::max (Ruler::lowDb, (float) shown.params.floorDb); break;   // below the plot it waits at its edge
        case Handle::threshold:
        case Handle::none:     break;
    }
    return { xOf (in), ruler().yOf (outputFor (in)) };
}

CurveView::Handle CurveView::handleAt (juce::Point<float> p) const
{
    auto best = Handle::none;
    auto nearest = grab;
    for (const auto h : handles)
        if (isShown (h))
            if (const auto d = positionOf (h).getDistanceFrom (p); d < nearest)
            {
                nearest = d;
                best = h;
            }
    return best;
}

const char* CurveView::parameterOf (Handle h) noexcept
{
    switch (h)
    {
        case Handle::threshold: return params::threshold;
        case Handle::ratio:     return params::ratio;
        case Handle::kneeLow:
        case Handle::kneeHigh:  return params::knee;
        case Handle::floor:     return params::floor;
        case Handle::none:      break;
    }
    return nullptr;
}

//==============================================================================
void CurveView::paintStatic (juce::Graphics& g)
{
    const auto& t = theme::current();
    const auto r = ruler();
    const auto right = xOf (0.0f), left = xOf (Ruler::lowDb);
    const auto lifts = controller.lifts();
    const auto alpha = shown.bypassed ? theme::bypassedAlpha : 1.0f;

    g.fillAll (t.canvas);
    const auto step = r.gridStep();
    for (auto db = 0; db >= (int) Ruler::lowDb; db -= step)
    {
        g.setColour (db == 0 || db == (int) Ruler::lowDb ? t.zeroLine : t.lineSoft);
        g.fillRect (left, std::round (r.yOf ((float) db)), right - left, 1.0f);
        g.fillRect (std::round (xOf ((float) db)), r.top, 1.0f, r.height());
    }

    g.setColour (t.zeroLine);
    g.drawLine (left, r.yOf (Ruler::lowDb), right, r.yOf (0.0f), 1.0f);

    juce::Path curve, area;
    const auto points = std::max (2, (int) (right - left));
    for (int i = 0; i <= points; ++i)
    {
        const auto in = Ruler::lowDb * (1.0f - (float) i / (float) points);
        const juce::Point<float> p { xOf (in), r.yOf (outputFor (in)) };
        if (i == 0)
            curve.startNewSubPath (p);
        else
            curve.lineTo (p);
    }
    area = curve;
    area.lineTo (right, r.yOf (0.0f));
    area.lineTo (left, r.yOf (Ruler::lowDb));
    area.closeSubPath();
    g.setColour ((lifts ? t.secondFill : t.accentFill).withMultipliedAlpha (0.18f * alpha));
    g.fillPath (area);
    g.setColour ((lifts ? t.secondText : t.accentText).withMultipliedAlpha (alpha));
    g.strokePath (curve, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved));

    const auto font = fonts->mono (type::axis);
    g.setFont (font);
    g.setColour (t.secondary);
    for (auto db = 0; db > (int) Ruler::lowDb; db -= 12)
    {
        const auto x = xOf ((float) db);
        g.drawText (db == 0 ? juce::String ("0") : withMinus (juce::String (db)), juce::Rectangle<float> (x - 16.0f, r.bottom + 5.0f, 32.0f, 12.0f),
                    juce::Justification::centred, false);
    }
    g.setFont (fonts->sans (type::axis));
    g.drawText ("in", juce::Rectangle<float> (left - 4.0f, r.bottom + 5.0f, 20.0f, 12.0f), juce::Justification::centredLeft, false);
}

void CurveView::paintHandles (juce::Graphics& g)
{
    const auto& t = theme::current();
    // The threshold's line comes in from the timeline and ends on its point.
    const auto r = ruler();
    const auto point = positionOf (Handle::threshold);
    const auto level = std::round (r.yOf ((float) shown.params.curve.thresholdDb)) + 0.5f;
    g.setColour (t.accentText);
    const float dashes[] { 6.0f, 4.0f };
    g.drawDashedLine ({ 0.0f, level, point.x, level }, dashes, 2, 1.5f);
    g.setColour (t.accentText.withMultipliedAlpha (0.5f));
    g.fillRect (std::round (point.x), point.y, 1.0f, std::max (0.0f, r.bottom - point.y));

    for (const auto h : handles)
    {
        if (! isShown (h))
            continue;
        const auto p = positionOf (h);
        const auto active = h == hovered || h == dragged;
        const auto ink = h == Handle::floor || (controller.lifts() && h == Handle::ratio) ? t.secondText : t.accentText;
        const auto radius = (h == Handle::threshold ? 5.0f : (h == Handle::kneeLow || h == Handle::kneeHigh ? 3.0f : 4.5f)) + (active ? 1.5f : 0.0f);
        const auto disc = juce::Rectangle<float> (p.x, p.y, 0.0f, 0.0f).expanded (radius);
        g.setColour (h == Handle::threshold ? ink : t.canvas);
        g.fillEllipse (disc);
        g.setColour (h == Handle::threshold ? t.canvas : ink);
        g.drawEllipse (disc, 1.5f);
    }
}

void CurveView::paint (juce::Graphics& g)
{
    const auto& t = theme::current();
    const auto scale = std::max (0.25f, g.getInternalContext().getPhysicalPixelScaleFactor());
    if (! curveValid || ! cached.isValid() || ! juce::exactlyEqual (scale, cachedScale))
    {
        cached = opaque::make (juce::roundToInt ((float) getWidth() * scale), juce::roundToInt ((float) getHeight() * scale), scale);
        juce::Graphics sg (cached);
        sg.addTransform (juce::AffineTransform::scale (scale));
        paintStatic (sg);
        paintHandles (sg);
        cachedScale = scale;
        curveValid = true;
    }
    opaque::draw (g, cached, 0, 0, scale);

    const auto r = ruler();
    // Where the level has been, fading, and where it is.
    const auto& trail = model.trail();
    for (size_t i = 0; i < trail.size(); ++i)
        if (const auto& d = trail[i]; d.inDb > Ruler::lowDb)
        {
            const auto last = i + 1 == trail.size();
            const auto age = (float) (i + 1) / (float) trail.size();
            g.setColour (t.text.withMultipliedAlpha (last ? 1.0f : 0.35f * age * age));
            g.fillEllipse (juce::Rectangle<float> (xOf (d.inDb), r.yOf (d.outDb), 0.0f, 0.0f).expanded (last ? 4.0f : 2.0f));
        }

    if (hovered != Handle::none || dragged != Handle::none)
    {
        const auto h = dragged != Handle::none ? dragged : hovered;
        const auto text = controller.text (parameterOf (h));
        const auto font = fonts->monoMedium (type::control);
        const auto w = labels.widthOf (text, font) + 14.0f;
        const auto p = positionOf (h);
        const auto x = p.x + 12.0f + w > (float) getWidth() ? p.x - 12.0f - w : p.x + 12.0f;
        labels.draw (g, { x, juce::jlimit (2.0f, r.bottom - 20.0f, p.y + 8.0f), w, 18.0f }, text, t.accentFill, t.onAccent, font, 9.0f);
    }
}

//==============================================================================
void CurveView::mouseMove (const juce::MouseEvent& e)
{
    const auto h = handleAt (e.position);
    if (h != hovered)
    {
        hovered = h;
        redraw();
    }
    const auto vertical = h == Handle::ratio;
    setMouseCursor (h == Handle::none ? juce::MouseCursor::NormalCursor
                                      : (vertical ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::LeftRightResizeCursor));

    const auto* id = parameterOf (h);
    reportHelp (*this, id == nullptr ? controller.help ("curve") : withHint (controller.help (id), "drag the handle, double-click to reset"), true, false);
    helpShown = true;
}

void CurveView::mouseExit (const juce::MouseEvent&)
{
    if (edit.isPressed())
        return;
    if (std::exchange (hovered, Handle::none) != Handle::none)
        redraw();
    if (std::exchange (helpShown, false))
        reportHelp (*this, {}, false, false);
}

void CurveView::mouseDown (const juce::MouseEvent& e)
{
    const auto h = e.mods.isPopupMenu() ? Handle::none : handleAt (e.position);
    if (h == Handle::none || ! edit.press (e, parameterOf (h)))
        return;
    dragged = h;
    grabOffset = positionOf (dragged) - e.position;
    ratioByTravel = h == Handle::ratio && ratioFolds();
    ratioFrom = controller.parameter (params::ratio).getValue();
}

void CurveView::mouseDrag (const juce::MouseEvent& e)
{
    const auto p = e.position + grabOffset;
    switch (dragged)
    {
        case Handle::threshold:
            edit.drag (e, dbAtX (p.x));
            break;
        case Handle::floor:
            if (dbAtX (p.x) > Ruler::lowDb || shown.params.floorDb > (double) Ruler::lowDb)
                edit.drag (e, dbAtX (p.x));
            break;
        case Handle::kneeLow:
            edit.drag (e, 2.0f * std::max (0.0f, bend - dbAtX (p.x)));
            break;
        case Handle::kneeHigh:
            edit.drag (e, 2.0f * std::max (0.0f, dbAtX (p.x) - bend));
            break;
        case Handle::ratio:
            if (ratioByTravel)
            {
                const auto travel = (e.position.y - e.mouseDownPosition.y) / ratioTravel;
                edit.drag (e, controller.parameter (params::ratio).convertFrom0to1 (juce::jlimit (0.0f, 1.0f, ratioFrom + travel)));
            }
            else
            {
                edit.drag (e, ratioFor (ruler().dbAt (p.y)));
            }
            break;
        case Handle::none:
            break;
    }
}

void CurveView::mouseUp (const juce::MouseEvent& e)
{
    if (! edit.isFrom (e))
        return;
    edit.end();
    dragged = Handle::none;
    hovered = handleAt (e.position);
    redraw();
}

void CurveView::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (const auto h = handleAt (e.position); h != Handle::none && ! e.mods.isPopupMenu() && ! edit.blocks (e))
        controller.resetToDefault (parameterOf (h));
}

} // namespace basalt::ui
