#include "ui/CurveDisplay.h"

#include "common/ui/StudioTheme.h"
#include "dsp/EqParams.h"
#include "ui/SlotFace.h"
#include "ui/Texts.h"

#include <melatonin_blur/melatonin_blur.h>

#include <algorithm>
#include <cmath>

namespace viridian::ui
{

namespace
{
    constexpr float nodeRadius = 9.0f, nodeReach = 15.0f;
    constexpr float spectrumTopDb = 0.0f, spectrumSpanDb = 84.0f;
    constexpr int wheelGestureMs = 450;

    juce::String hzText (float hz)
    {
        return hz < 1000.0f ? juce::String (juce::roundToInt (hz)) + " Hz" : juce::String (hz / 1000.0f, 2) + " kHz";
    }

    juce::String dbText (float db)
    {
        if (std::abs (db) < 0.05f)
            return "0.0 dB";
        return (db > 0.0f ? "+" : juce::String::fromUTF8 ("\xe2\x88\x92")) + juce::String (std::abs (db), 1) + " dB";
    }

    /** On a 0 ... 10 dial, up is more boost and down is more cut. */
    float dialDirection (Model m, Slot s) noexcept
    {
        return m == Model::passive && (s == Slot::lowMid || s == Slot::high) ? -1.0f : 1.0f;
    }

    /** The ends of a frequency control's travel, Off left out. */
    std::pair<float, float> frequencyRange (const ControlInfo& c) noexcept
    {
        if (c.kind == Kind::stepped)
            return { c.detents.front(), c.detents.back() };
        return { c.min, c.kind == Kind::fixed ? c.min : c.max };
    }
}

CurveDisplay::CurveDisplay (PanelController& c, Look l)
    : controller (c), look (l)
{
    setOpaque (false);
    setTitle ("Curve");
    setTip (*this, isEditable() ? tips::curveGraph() : tips::curveWindow());

    // mouseDown opens the one undo transaction a drag of two parameters shares.
    if (isEditable())
        for (int i = 0; i < numControls; ++i)
            attachments[(size_t) i] = std::make_unique<juce::ParameterAttachment> (controller.parameter (static_cast<Control> (i)), [] (float) {}, nullptr);

    shownMeanings = controller.readMeanings();
    rangeDb = chooseRange();
    updateDescription();
}

CurveDisplay::~CurveDisplay()
{
    endEdit();
}

//==============================================================================
juce::Rectangle<float> CurveDisplay::screenArea() const
{
    const auto a = getLocalBounds().toFloat();
    return isGlass() ? a.reduced (bezelWidth) : a;
}

juce::Rectangle<float> CurveDisplay::plotArea() const
{
    return screenArea().withTrimmedLeft (32.0f).withTrimmedRight (10.0f).withTrimmedTop (22.0f).withTrimmedBottom (18.0f);
}

float CurveDisplay::xFor (float hz) const noexcept
{
    const auto a = plotArea();
    return a.getX() + a.getWidth() * CurveModel::proportionOf (hz);
}

float CurveDisplay::hzFor (float x) const noexcept
{
    const auto a = plotArea();
    return CurveModel::hzAt (juce::jlimit (0.0f, 1.0f, (x - a.getX()) / a.getWidth()));
}

float CurveDisplay::yFor (float db) const noexcept
{
    const auto a = plotArea();
    return a.getCentreY() - 0.5f * a.getHeight() * db / rangeDb;
}

float CurveDisplay::dbFor (float y) const noexcept
{
    const auto a = plotArea();
    return (a.getCentreY() - y) / (0.5f * a.getHeight()) * rangeDb;
}

float CurveDisplay::chooseRange() const noexcept
{
    const auto& curve = controller.getCurve();
    auto peak = 0.0f;
    for (int i = 0; i <= curve.lastPoint(); ++i)
    {
        // A filter's slope may run off the bottom, the bands' cuts may not.
        auto bands = curve.getSum()[(size_t) i];
        peak = std::max (peak, bands);
        for (const auto filter : { Slot::hpf, Slot::lpf })
            if (curve.isActive (filter))
                bands -= curve.getSlot (filter)[(size_t) i];
        peak = std::max (peak, -bands);
    }

    for (int s = 0; s < numSlots; ++s)
    {
        const auto slot = static_cast<Slot> (s);
        if (gainControl (slot) == noControl || ! curve.isActive (slot))
            continue;
        const auto& c = curve.getSlot (slot);
        for (int i = 0; i <= curve.lastPoint(); ++i)
            peak = std::max (peak, std::abs (c[(size_t) i]));
    }

    for (const auto range : { 18.0f, 30.0f })
        if (peak <= range - 0.5f)
            return range;
    return 48.0f;
}

//==============================================================================
std::optional<juce::Point<float>> CurveDisplay::getNodePosition (Slot slot) const
{
    const auto m = shownMeanings;
    const auto fc = frequencyControl (slot);
    const auto& c = controlInfo (m.model, m.alt, fc);
    if (c.kind == Kind::dim)
        return std::nullopt;

    const auto& curve = controller.getCurve();
    const auto a = plotArea();
    const auto inside = [&a] (juce::Point<float> p)
    {
        return juce::Point<float> (juce::jlimit (a.getX(), a.getRight(), p.x), juce::jlimit (a.getY(), a.getBottom(), p.y));
    };

    const auto f = map (c, positionNow (fc));
    if (gainControl (slot) == noControl)
    {
        if (f.off)
            return inside ({ slot == Slot::hpf ? a.getX() : a.getRight(), yFor (0.0f) });
        return inside ({ xFor (f.value), yFor (curve.isActive (slot) ? -3.0f : 0.0f) });
    }

    const auto gc = gainControl (slot);
    const auto& g = controlInfo (m.model, m.alt, gc);
    if (g.unit == Unit::db)
        return inside ({ xFor (f.value), yFor (map (g, positionNow (gc)).value) });

    // A dial's gain is the network's: the node sits on its slot's own curve.
    auto db = 0.0f;
    if (curve.isActive (slot))
    {
        const auto at = CurveModel::proportionOf (f.value) * (float) (CurveModel::numPoints - 1);
        db = curve.getSlot (slot)[(size_t) juce::jlimit (0, CurveModel::numPoints - 1, juce::roundToInt (at))];
    }
    return inside ({ xFor (f.value), yFor (db) });
}

std::optional<Slot> CurveDisplay::nodeAt (juce::Point<float> p) const
{
    std::optional<Slot> best;
    auto nearest = nodeReach;
    for (int s = 0; s < numSlots; ++s)
        if (const auto at = getNodePosition (static_cast<Slot> (s)))
            if (const auto d = at->getDistanceFrom (p); d < nearest)
            {
                nearest = d;
                best = static_cast<Slot> (s);
            }
    return best;
}

std::optional<Slot> CurveDisplay::getActiveSlot() const noexcept
{
    if (drag.has_value())
        return drag->slot;
    if (wheelSlot.has_value())
        return wheelSlot;
    return isEditable() && hover.has_value() ? nodeAt (*hover) : std::nullopt;
}

juce::String CurveDisplay::getReadout() const
{
    if (const auto slot = getActiveSlot())
    {
        juce::StringArray parts;
        const auto m = shownMeanings;
        for (const auto control : { frequencyControl (*slot), gainControl (*slot), qControl (*slot) })
        {
            if (control == noControl || controlInfo (m.model, m.alt, control).kind == Kind::dim)
                continue;
            auto text = params::controlText (m.model, m.alt, control, positionNow (control));
            const auto& c = controlInfo (m.model, m.alt, control);
            if (c.unit == Unit::q || c.unit == Unit::dial)
                text = slotface::legend (m.model, m.alt, control).upToFirstOccurrenceOf (" ", false, false) + " " + text;
            parts.add (text);
        }
        return slotface::slotName (*slot) + "   " + parts.joinIntoString ("   ");
    }

    if (hover.has_value() && plotArea().contains (*hover))
    {
        const auto hz = hzFor (hover->x);
        if (hz < CurveModel::frequencyAt (controller.getCurve().lastPoint()))
            return hzText (hz) + "   " + dbText (controller.getCurve().sumAt (hz));
    }
    return {};
}

void CurveDisplay::updateDescription()
{
    const auto m = shownMeanings;
    juce::StringArray parts { info (m.model).name };
    if (! controller.getCurve().getState().eqIn)
        parts.add ("EQ out");
    for (int s = 0; s < numSlots; ++s)
    {
        const auto slot = static_cast<Slot> (s);
        if (! controller.getCurve().isActive (slot))
            continue;
        auto text = slotface::slotName (slot).toLowerCase();
        if (gainControl (slot) != noControl)
            text << " " << params::controlText (m.model, m.alt, gainControl (slot), positionNow (gainControl (slot)));
        parts.add (text + " at " + params::controlText (m.model, m.alt, frequencyControl (slot), positionNow (frequencyControl (slot))));
    }
    if (parts.size() == 1)
        parts.add ("flat");
    setDescription (parts.joinIntoString (", "));
}

//==============================================================================
void CurveDisplay::tick (float, bool curveChanged)
{
    const auto m = controller.readMeanings();
    const auto bypass = controller.flag (params::bypass);
    const auto eqIn = controller.flag (params::eqIn);
    const auto mode = controller.getAnalyserMode();
    const auto stereo = static_cast<StereoMode> (controller.choice (params::stereo));
    auto changed = curveChanged || m != shownMeanings || bypass != shownBypass || eqIn != shownEqIn || mode != shownMode || stereo != shownStereo;

    // The knobs mean something else now: what the drag holds is the old model's.
    if (m != shownMeanings)
    {
        endEdit();
        endDrag();
    }

    if (changed)
    {
        shownMeanings = m;
        shownBypass = bypass;
        shownEqIn = eqIn;
        shownMode = mode;
        shownStereo = stereo;
    }

    if (changed || rangeIsStale)
    {
        // The scale holds still while a node moves on it.
        rangeIsStale = drag.has_value();
        if (const auto range = drag.has_value() ? rangeDb : chooseRange(); ! juce::exactlyEqual (range, rangeDb))
        {
            rangeDb = range;
            screenLayer.invalidate();
            changed = true;
        }
        updateDescription();
    }

    if (const auto active = getActiveSlot(); active != shownActive)
    {
        shownActive = active;
        changed = true;
        if (onActiveSlotChanged != nullptr)
            onActiveSlotChanged();
    }

    if (changed)
        repaint();
}

void CurveDisplay::resized()
{
    bezelLayer.invalidate();
    screenLayer.invalidate();
    glassLayer.invalidate();
}

bool CurveDisplay::hitTest (int x, int y)
{
    return screenArea().contains ((float) x, (float) y);
}

//==============================================================================
juce::Path CurveDisplay::pathFor (const CurveModel::Curve& c, bool closed) const
{
    const auto a = plotArea();
    juce::Path p;
    const auto last = controller.getCurve().lastPoint();
    const auto low = a.getBottom() + 40.0f;     // clipped: a slope leaves the plot straight
    for (int i = 0; i <= last; ++i)
    {
        const juce::Point<float> point (a.getX() + a.getWidth() * (float) i / (float) (CurveModel::numPoints - 1), juce::jlimit (a.getY() - 40.0f, low, yFor (c[(size_t) i])));
        if (i == 0)
            p.startNewSubPath (point);
        else
            p.lineTo (point);
    }
    if (closed)
    {
        p.lineTo (p.getCurrentPosition().x, yFor (0.0f));
        p.lineTo (a.getX(), yFor (0.0f));
        p.closeSubPath();
    }
    return p;
}

juce::Path CurveDisplay::spectrumPath (const CurveModel::Curve& c, bool closed) const
{
    const auto a = plotArea();
    juce::Path p;
    const auto last = controller.getCurve().lastPoint();
    for (int i = 0; i <= last; ++i)
    {
        const auto t = juce::jlimit (0.0f, 1.0f, (spectrumTopDb - c[(size_t) i]) / spectrumSpanDb);
        const juce::Point<float> point (a.getX() + a.getWidth() * (float) i / (float) (CurveModel::numPoints - 1), a.getY() + t * a.getHeight());
        if (i == 0)
            p.startNewSubPath (point);
        else
            p.lineTo (point);
    }
    if (closed)
    {
        p.lineTo (p.getCurrentPosition().x, a.getBottom());
        p.lineTo (a.getX(), a.getBottom());
        p.closeSubPath();
    }
    return p;
}

void CurveDisplay::renderBezel (juce::Graphics& g) const
{
    const auto& ext = Theme::extras();
    const auto outer = getLocalBounds().toFloat().reduced (1.0f);

    juce::Path frame;
    frame.addRoundedRectangle (outer, 9.0f);
    drawing::drawContactShadow (g, frame, 4.0f, 0.8f);
    g.setGradientFill (juce::ColourGradient (ext.bezel.brighter (0.6f), outer.getX(), outer.getY(),
                                             ext.bezel, outer.getX() + outer.getWidth() * 0.4f, outer.getBottom(), false));
    g.fillPath (frame);

    juce::Path edge;
    edge.addRoundedRectangle (outer.reduced (0.5f), 8.5f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0x70ffffff), outer.getX(), outer.getY(),
                                             juce::Colour (0x00ffffff), outer.getX() + 60.0f, outer.getY() + 60.0f, false));
    g.strokePath (edge, juce::PathStrokeType (1.0f));

    const auto opening = screenArea();
    juce::Path chamfer;
    chamfer.addRoundedRectangle (opening.expanded (2.5f), 5.5f);
    g.setGradientFill (juce::ColourGradient (ext.bezelInner, opening.getX(), opening.getY(),
                                             ext.bezel.brighter (1.2f), opening.getRight(), opening.getBottom(), false));
    g.fillPath (chamfer);
}

void CurveDisplay::renderScreen (juce::Graphics& g) const
{
    const auto& ext = Theme::extras();
    const auto screen = screenArea();
    const auto plot = plotArea();

    if (isGlass())
    {
        g.setGradientFill (juce::ColourGradient (ext.screenTop, 0.0f, screen.getY(), ext.screenBottom, 0.0f, screen.getBottom(), false));
        g.fillRect (screen);
    }
    else
    {
        g.setColour (Theme::studio().inset);
        g.fillRoundedRectangle (screen, 4.0f);
    }

    const auto grid = isGlass() ? ext.screenGrid : Theme::studio().grid;
    const auto text = isGlass() ? ext.screenTextDim : Theme::studio().gridText;
    const auto font = drawing::tracked (fonts->label (isGlass() ? 9.5f : studio::smallSize), 0.02f);
    g.setFont (font);

    for (float decade = 10.0f; decade < 1.0e5f; decade *= 10.0f)
        for (int k = 1; k < 10; ++k)
        {
            const auto hz = decade * (float) k;
            if (hz <= CurveModel::minHz || hz >= CurveModel::maxHz)
                continue;
            g.setColour (grid.withMultipliedAlpha (k == 1 ? 1.6f : 0.55f));
            g.fillRect (juce::Rectangle<float> (1.0f, plot.getHeight()).withPosition (std::round (xFor (hz)), plot.getY()));
            if (k == 1 || k == 2 || k == 5)
            {
                g.setColour (text);
                const auto label = hz < 1000.0f ? juce::String (juce::roundToInt (hz)) : juce::String (juce::roundToInt (hz / 1000.0f)) + "k";
                g.drawText (label, juce::Rectangle<float> (36.0f, 14.0f).withCentre ({ xFor (hz), plot.getBottom() + 9.0f }), juce::Justification::centred, false);
            }
        }

    const auto stepDb = rangeDb > 40.0f ? 12.0f : 6.0f;
    for (float db = -stepDb * std::floor (rangeDb / stepDb); db <= rangeDb; db += stepDb)
    {
        const auto zero = std::abs (db) < 0.1f;
        g.setColour (zero ? ext.screenGridZero : grid);
        g.fillRect (juce::Rectangle<float> (plot.getWidth(), 1.0f).withPosition (plot.getX(), std::round (yFor (db))));
        const auto labelled = zero || juce::roundToInt (std::abs (db) / stepDb) % 2 == (rangeDb < 20.0f ? 0 : 1) || rangeDb < 20.0f;
        if (labelled)
        {
            g.setColour (text);
            const auto n = juce::roundToInt (db);
            g.drawText (n == 0 ? juce::String ("0") : (n > 0 ? "+" : juce::String::fromUTF8 ("\xe2\x88\x92")) + juce::String (std::abs (n)),
                        juce::Rectangle<float> (26.0f, 12.0f).withCentre ({ screen.getX() + 16.0f, juce::jlimit (screen.getY() + 26.0f, screen.getBottom() - 14.0f, yFor (db)) }),
                        juce::Justification::centredRight, false);
        }
    }
}

void CurveDisplay::renderGlass (juce::Graphics& g) const
{
    const auto area = screenArea();
    juce::Path screenPath;
    screenPath.addRectangle (area);
    melatonin::InnerShadow recess ({
        { juce::Colour (0xc0000000), 10, { 2, 4 }, 0 },
        { juce::Colour (0x70000000), 2, { 0, 1 }, 0 },
    });
    recess.render (g, screenPath);

    juce::ColourGradient sheen (juce::Colour (0x18ffffff), area.getX(), area.getY(), juce::Colour (0x00ffffff),
                                area.getX() + area.getWidth() * 0.30f, area.getY() + area.getHeight() * 0.90f, false);
    sheen.addColour (0.45, juce::Colour (0x09ffffff));
    g.setGradientFill (sheen);
    g.fillRect (area);
}

void CurveDisplay::drawNodes (juce::Graphics& g) const
{
    const auto& cc = Theme::curveOnCard();
    const auto& sp = Theme::studio();
    const auto active = getActiveSlot();
    const auto bright = ! shownBypass && shownEqIn;
    g.setFont (drawing::tracked (fonts->legend (9.0f), 0.0f));

    for (int s = 0; s < numSlots; ++s)
    {
        const auto slot = static_cast<Slot> (s);
        const auto at = getNodePosition (slot);
        if (! at.has_value())
            continue;

        const auto working = controller.getCurve().isActive (slot);
        const auto isUnderMouse = active == slot;
        const auto disc = juce::Rectangle<float> (2.0f * nodeRadius, 2.0f * nodeRadius).withCentre (*at);
        if (isUnderMouse)
        {
            g.setColour (cc.node.withAlpha (0.22f));
            g.fillEllipse (disc.expanded (5.0f));
        }
        g.setColour (working ? sp.card.interpolatedWith (cc.node, bright ? 1.0f : 0.45f) : sp.card);
        g.fillEllipse (disc);
        g.setColour (working && bright ? cc.node.brighter (0.3f) : isUnderMouse ? cc.node : cc.nodeIdle);
        g.drawEllipse (disc.reduced (0.6f), 1.2f);
        g.setColour (working ? cc.nodeText : sp.textDim);
        g.drawText (slotface::slotLetters (slot), disc.expanded (4.0f, 0.0f), juce::Justification::centred, false);
    }
}

void CurveDisplay::drawTexts (juce::Graphics& g) const
{
    const auto& ext = Theme::extras();
    const auto screen = screenArea();
    const auto line = screen.withHeight (20.0f).reduced (10.0f, 0.0f).translated (0.0f, 1.0f);
    const auto bright = isGlass() ? ext.screenText : Theme::studio().text;
    const auto dim = isGlass() ? ext.screenTextDim : Theme::studio().textDim;

    if (isGlass())
    {
        auto name = juce::String (info (shownMeanings.model).name).toUpperCase();
        if (const auto& a = info (shownMeanings.model).alt; a.active && shownMeanings.alt)
            name << juce::String::fromUTF8 (" \xc2\xb7 ") << a.legend;
        if (shownStereo != StereoMode::stereo)
            name << juce::String::fromUTF8 (" \xc2\xb7 ") << (shownStereo == StereoMode::mid ? "MID" : "SIDE");
        g.setColour (bright);
        g.setFont (drawing::tracked (fonts->legend (10.5f), 0.16f));
        g.drawText (name, line, juce::Justification::centredLeft, false);
    }

    if (const auto readout = getReadout(); readout.isNotEmpty())
    {
        g.setColour (bright);
        g.setFont (drawing::tracked (fonts->label (11.0f), 0.02f));
        g.drawText (readout, line, juce::Justification::centredRight, false);
    }
    else if (isEditable())
    {
        g.setColour (dim);
        g.setFont (drawing::tracked (fonts->label (studio::smallSize), 0.02f));
        g.drawText (info (shownMeanings.model).tagline, line, juce::Justification::centredRight, false);
    }

    if (shownBypass || ! shownEqIn)
    {
        const auto text = juce::String (shownBypass ? "BYPASSED" : "EQ OUT");
        const auto colour = shownBypass ? Theme::palette().caution : bright;
        const auto font = drawing::tracked (fonts->legend (11.0f), 0.18f);
        const auto box = juce::Rectangle<float> (juce::GlyphArrangement::getStringWidth (font, text) + 24.0f, 24.0f).withCentre ({ screen.getCentreX(), screen.getY() + 36.0f });
        g.setColour (ext.screenBottom.withAlpha (0.92f));
        g.fillRoundedRectangle (box, 4.0f);
        g.setColour (colour);
        g.drawRoundedRectangle (box, 4.0f, 1.2f);
        g.setFont (font);
        g.drawText (text, box, juce::Justification::centred, false);
    }
}

void CurveDisplay::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    const auto& cc = isGlass() ? Theme::curveOnGlass() : Theme::curveOnCard();
    const auto& curve = controller.getCurve();

    if (isGlass())
        bezelLayer.draw (g, bounds, [this] (juce::Graphics& lg, juce::Rectangle<float>, float) { renderBezel (lg); });
    screenLayer.draw (g, bounds, [this] (juce::Graphics& lg, juce::Rectangle<float>, float) { renderScreen (lg); });

    {
        juce::Graphics::ScopedSaveState clip (g);
        g.reduceClipRegion (plotArea().getSmallestIntegerContainer());

        using Mode = PanelController::AnalyserMode;
        const auto& analyser = controller.getAnalyser();
        if (shownMode != Mode::off)
        {
            const auto& post = analyser.get (AnalyserFeed::post);
            g.setColour (cc.postFill);
            g.fillPath (spectrumPath (post, true));
            g.setColour (cc.postLine);
            g.strokePath (spectrumPath (post, false), juce::PathStrokeType (1.0f));
        }
        if (shownMode == Mode::prePost)
        {
            g.setColour (cc.preLine);
            g.strokePath (spectrumPath (analyser.get (AnalyserFeed::pre), false), juce::PathStrokeType (1.0f));
        }

        const auto strength = curveStrength();
        const auto active = getActiveSlot();
        for (int s = 0; s < numSlots; ++s)
        {
            const auto slot = static_cast<Slot> (s);
            if (! curve.isActive (slot))
                continue;
            const auto lift = active == slot ? 2.0f : 1.0f;
            g.setColour (cc.slotFill.withMultipliedAlpha (strength * lift));
            g.fillPath (pathFor (curve.getSlot (slot), true));
            g.setColour (cc.slot.withMultipliedAlpha (std::min (1.0f, strength * lift * 0.75f)));
            g.strokePath (pathFor (curve.getSlot (slot), false), juce::PathStrokeType (1.0f));
        }

        const auto sum = pathFor (curve.getSum(), false);
        if (! cc.sumGlow.isTransparent())
        {
            g.setColour (cc.sumGlow.withAlpha (0.10f * strength));
            g.strokePath (sum, juce::PathStrokeType (8.0f, juce::PathStrokeType::curved));
            g.setColour (cc.sumGlow.withAlpha (0.20f * strength));
            g.strokePath (sum, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved));
        }
        g.setColour (cc.sum.withMultipliedAlpha (strength));
        g.strokePath (sum, juce::PathStrokeType (1.9f, juce::PathStrokeType::curved));

        if (hover.has_value() && ! getActiveSlot().has_value() && plotArea().contains (*hover))
        {
            const auto hz = hzFor (hover->x);
            if (hz < CurveModel::frequencyAt (curve.lastPoint()))
            {
                g.setColour (cc.sum.withAlpha (0.35f));
                g.fillRect (juce::Rectangle<float> (1.0f, plotArea().getHeight()).withPosition (std::round (hover->x), plotArea().getY()));
                g.setColour (cc.sum);
                g.fillEllipse (juce::Rectangle<float> (6.0f, 6.0f).withCentre ({ hover->x, yFor (curve.sumAt (hz)) }));
            }
        }
    }

    if (isEditable())
        drawNodes (g);
    drawTexts (g);

    if (isGlass())
        glassLayer.draw (g, bounds, [this] (juce::Graphics& lg, juce::Rectangle<float>, float) { renderGlass (lg); });
}

//==============================================================================
void CurveDisplay::setHover (std::optional<juce::Point<float>> position)
{
    hover = position;
    setMouseCursor (getActiveSlot().has_value() ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    repaint();
}

void CurveDisplay::setHoverForSnapshot (juce::Point<float> position) { setHover (position); }
void CurveDisplay::mouseMove (const juce::MouseEvent& e) { setHover (e.position); }
void CurveDisplay::mouseExit (const juce::MouseEvent&) { setHover (std::nullopt); }

float CurveDisplay::positionNow (Control c) const { return controller.parameter (c).getValue(); }

void CurveDisplay::beginEdit()
{
    endEdit();
    controller.getUndoManager().beginNewTransaction();
}

void CurveDisplay::endEdit()
{
    stopTimer();
    wheelSlot.reset();
    for (const auto control : openGestures)
        attachments[(size_t) control]->endGesture();
    openGestures.clear();
}

void CurveDisplay::endDrag()
{
    if (drag.has_value())
        endEdit();
    drag.reset();
    press.release();
}

void CurveDisplay::setPosition (Control c, float position)
{
    if (std::abs (positionNow (c) - position) <= 1.0e-6f)
        return;
    if (std::find (openGestures.begin(), openGestures.end(), c) == openGestures.end())
    {
        openGestures.push_back (c);
        attachments[(size_t) c]->beginGesture();
    }
    attachments[(size_t) c]->setValueAsPartOfGesture (position);
}

void CurveDisplay::mouseDown (const juce::MouseEvent& e)
{
    if (press.blocks (e))
        return;
    endDrag();

    // A right-click is the manual's entry (TipManual): it moves no node.
    if (! isEditable() || e.mods.isPopupMenu())
        return;

    setHover (e.position);
    const auto slot = nodeAt (e.position);
    if (! slot.has_value())
        return;

    const auto m = shownMeanings;
    const auto& f = controlInfo (m.model, m.alt, frequencyControl (*slot));
    Drag d;
    d.slot = *slot;
    d.last = e.position;
    d.movesFrequency = ! slotface::isUnused (f);
    const auto now = map (f, positionNow (frequencyControl (*slot)));
    d.wasOff = now.off;
    d.hz = now.off ? (*slot == Slot::hpf ? CurveModel::minHz : CurveModel::maxHz) : now.value;

    d.movesGain = gainControl (*slot) != noControl;
    if (d.movesGain)
    {
        const auto& g = controlInfo (m.model, m.alt, gainControl (*slot));
        d.movesGain = ! slotface::isUnused (g);
        d.gainIsDb = g.unit == Unit::db;
        d.gain = d.gainIsDb ? map (g, positionNow (gainControl (*slot))).value : positionNow (gainControl (*slot));
    }

    d.fine = e.mods.isShiftDown();
    beginEdit();
    drag = d;
    press.take (e);
}

void CurveDisplay::mouseDrag (const juce::MouseEvent& e)
{
    if (press.blocks (e))
        return;
    hover = e.position;
    if (! drag.has_value())
        return;

    auto& d = *drag;
    const auto m = shownMeanings;
    if (e.mods.isShiftDown() != d.fine)
    {
        // Pressing Shift or letting go moves nothing: the drag goes on from where the node stands.
        d.fine = ! d.fine;
        d.last = e.position;
        const auto& f = controlInfo (m.model, m.alt, frequencyControl (d.slot));
        if (d.movesFrequency && ! map (f, positionNow (frequencyControl (d.slot))).off)
        {
            const auto [lowest, highest] = frequencyRange (f);
            d.hz = juce::jlimit (lowest, highest, d.hz);
        }
        if (d.caught)
            d.gain = 0.0f;
        d.catches = false;
        return;
    }

    const auto delta = (e.position - d.last) * (d.fine ? 0.125f : 1.0f);
    d.last = e.position;
    const auto plot = plotArea();

    if (d.movesFrequency && std::abs (delta.x) > 0.0f)
    {
        const auto control = frequencyControl (d.slot);
        const auto& f = controlInfo (m.model, m.alt, control);
        const auto [lowest, highest] = frequencyRange (f);
        d.hz = CurveModel::hzAt (CurveModel::proportionOf (d.hz) + delta.x / plot.getWidth());

        // A filter goes Off a little way past its last frequency, and comes in once clear of the window's edge.
        constexpr auto past = 1.15f, clear = 1.04f;
        const auto lowOff = d.wasOff ? std::max (lowest / past, CurveModel::minHz * clear) : lowest / past;
        const auto highOff = d.wasOff ? std::min (highest * past, CurveModel::maxHz / clear) : highest * past;
        const auto off = (f.off == OffAt::start && d.hz < lowOff) || (f.off == OffAt::end && d.hz > highOff);
        setPosition (control, off ? offPosition (f) : positionOf (f, juce::jlimit (lowest, highest, d.hz)));
        d.wasOff = d.wasOff && off;
        d.hz = juce::jlimit (f.off == OffAt::start ? std::min (lowOff, CurveModel::minHz) : lowest,
                             f.off == OffAt::end ? std::max (highOff, CurveModel::maxHz) : highest, d.hz);
    }

    if (d.movesGain)
    {
        const auto control = gainControl (d.slot);
        const auto& g = controlInfo (m.model, m.alt, control);
        if (d.gainIsDb)
        {
            const auto limit = g.kind == Kind::stepped ? g.detents.back() : g.max;
            d.gain = juce::jlimit (-limit, limit, d.gain - delta.y / (0.5f * plot.getHeight()) * rangeDb);
            // The middle catches, as the panel's knob does.
            const auto atZero = std::abs (d.gain) < 0.25f;
            d.catches = d.catches || ! atZero;
            d.caught = atZero && d.catches && ! d.fine;
            setPosition (control, positionOf (g, d.caught ? 0.0f : d.gain));
        }
        else
        {
            d.gain = juce::jlimit (0.0f, 1.0f, d.gain - dialDirection (m.model, d.slot) * delta.y / (0.6f * plot.getHeight()));
            setPosition (control, snap (g, d.gain));
        }
    }
    repaint();
}

void CurveDisplay::mouseUp (const juce::MouseEvent& e)
{
    if (! drag.has_value() || ! press.owns (e))
        return;
    endDrag();
    setHover (e.position);
}

void CurveDisplay::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (! isEditable() || e.mods.isPopupMenu() || press.blocks (e))
        return;
    const auto slot = nodeAt (e.position);
    if (! slot.has_value())
        return;

    endDrag();
    beginEdit();
    // Everything that keeps the slot at work: Passive's Low has two such dials.
    for (const auto control : { frequencyControl (*slot), gainControl (*slot), qControl (*slot) })
        if (control != noControl)
            if (const auto& c = controlInfo (shownMeanings.model, shownMeanings.alt, control); ! slotface::isUnused (c) && c.flat >= 0.0f)
                setPosition (control, c.flat);
    endEdit();
}

void CurveDisplay::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    // Passive's nodes ride on their curves, which the wheel moves: a turn keeps the node it began on.
    const auto goesOn = wheelSlot.has_value() && e.position.getDistanceFrom (wheelAt) < 4.0f;
    const auto slot = ! isEditable() || drag.has_value() ? std::nullopt : goesOn ? wheelSlot : nodeAt (e.position);
    const auto control = slot.has_value() ? qControl (*slot) : noControl;
    if (control == noControl || slotface::isUnused (controlInfo (shownMeanings.model, shownMeanings.alt, control)))
    {
        juce::Component::mouseWheelMove (e, wheel);
        return;
    }

    if (wheelSlot != slot)
    {
        beginEdit();
        wheelSlot = slot;
        wheelAt = e.position;
    }
    startTimer (wheelGestureMs);
    const auto amount = (wheel.isReversed ? -wheel.deltaY : wheel.deltaY) * (e.mods.isShiftDown() ? 0.05f : 0.25f);
    const auto& q = controlInfo (shownMeanings.model, shownMeanings.alt, control);
    setPosition (control, snap (q, juce::jlimit (0.0f, 1.0f, positionNow (control) + amount)));
}

void CurveDisplay::timerCallback()
{
    endEdit();
}

} // namespace viridian::ui
