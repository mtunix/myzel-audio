#include "ui/views/mod/EnvelopeEditor.h"

#include "plugin/Parameters.h"
#include "ui/Help.h"
#include "ui/InstrumentBinding.h"
#include "ui/Theme.h"
#include "ui/views/mod/ModMenus.h"

#include <cmath>

namespace agate::ui::mod
{

using myzel::workbench::MenuButton;
using myzel::workbench::ParameterBinding;
using myzel::workbench::RingKnob;
using myzel::workbench::ValueField;

namespace
{
    constexpr float knee = 0.005f;                  // s: times under it take little room, times over it a log scale
    constexpr float maxTimes[] { 10.0f, 20.0f, 10.0f, 20.0f, 20.0f };   // delay, attack, hold, decay, release (engine NOTES)
    const char* const stageNames[] { "delay", "attack", "hold", "decay", "sustain", "release" };

    juce::String envName (int env) { return "Env " + juce::String (env + 1); }

    juce::String themeKey() { return juce::String::toHexString ((juce::pointer_sized_int) &theme::current()); }
}

float segmentLevel (float a, float b, float c, float u)
{
    u = juce::jlimit (0.0f, 1.0f, u);
    const auto kappa = c * std::log (1001.0f);
    if (std::abs (kappa) < 1.0e-4f)
        return a + (b - a) * u;
    return a + (b - a) * (1.0f - std::exp (-kappa * u)) / (1.0f - std::exp (-kappa));
}

//==============================================================================
EnvelopeEditor::EnvelopeEditor (EditorModel& m, int envelope) : model (m), controller (m.controller()), env (envelope)
{
    setOpaque (true);
    setHelp (helpFor ("modEnvGraph"));
    setTitle (envName (env) + " picture");
    // The knobs under it are the keyboard's way to these values; the picture is the mouse's.
    setWantsKeyboardFocus (false);
}

EnvelopeEditor::~EnvelopeEditor()
{
    endPress();
}

bool EnvelopeEditor::isParameter (Handle h) const noexcept
{
    return env == 0 && (h == Handle::attack || h == Handle::decay || h == Handle::release);
}

EnvelopeValues EnvelopeEditor::read() const
{
    const auto& instrument = model.instrument();
    const auto& e = instrument.voice.env[(size_t) env];
    EnvelopeValues v;
    v.delay = e.delay;
    v.hold = e.hold;
    v.attackCurve = e.attackCurve;
    v.decayCurve = e.decayCurve;
    v.releaseCurve = e.releaseCurve;
    v.velocity = e.velocity;
    if (env == 0)
    {
        // ENV 1's attack, decay, sustain and release are the host parameters (engine NOTES, Envelopes).
        v.attack = controller.plain (params::ampAttack) / 1000.0f;
        v.decay = controller.plain (params::ampDecay) / 1000.0f;
        v.sustain = controller.plain (params::ampSustain) / 100.0f;
        v.release = controller.plain (params::ampRelease) / 1000.0f;
        v.velocityCurve = instrument.voice.velocityCurve.preset;
        v.customVelocityCurve = ! instrument.voice.velocityCurve.points.empty();
    }
    else
    {
        v.attack = e.attack;
        v.decay = e.decay;
        v.sustain = e.sustain;
        v.release = e.release;
    }
    return v;
}

void EnvelopeEditor::update()
{
    const auto v = read();
    if (v != shown)
    {
        shown = v;
        repaint();
    }
}

void EnvelopeEditor::resized()
{
    cache.invalidate();
}

float EnvelopeEditor::timeWidth (float seconds, float maximum) const
{
    const auto segment = ((float) getWidth() - 20.0f) * 0.17f;
    return segment * std::log1p (std::max (0.0f, seconds) / knee) / std::log1p (maximum / knee);
}

float EnvelopeEditor::widthToTime (float width, float maximum) const
{
    const auto segment = std::max (1.0f, ((float) getWidth() - 20.0f) * 0.17f);
    const auto t = knee * std::expm1 (std::max (0.0f, width) / segment * std::log1p (maximum / knee));
    return juce::jlimit (0.0f, maximum, t);
}

EnvelopeEditor::Geometry EnvelopeEditor::geometry (const EnvelopeValues& v, float frozenScale) const
{
    Geometry g;
    g.plot = getLocalBounds().toFloat().reduced (10.0f, 0.0f).withTrimmedTop (18.0f).withTrimmedBottom (8.0f);
    g.sustainWidth = std::max (36.0f, g.plot.getWidth() * 0.14f);

    // Times on a log scale per segment, so 2 ms and 4 s both read; the whole fitted to the width, never past 3× (and
    // frozen while a handle moves, so the handle stays under the pointer).
    const auto segment = g.plot.getWidth() * 0.17f;
    const auto w = [segment] (float t, float maximum) { return segment * std::log1p (std::max (0.0f, t) / knee) / std::log1p (maximum / knee); };
    const float widths[] { w (v.delay, maxTimes[0]), w (v.attack, maxTimes[1]), w (v.hold, maxTimes[2]), w (v.decay, maxTimes[3]), w (v.release, maxTimes[4]) };
    const auto natural = widths[0] + widths[1] + widths[2] + widths[3] + widths[4];
    g.scale = frozenScale > 0.0f ? frozenScale : juce::jlimit (1.0f, 3.0f, (g.plot.getWidth() - g.sustainWidth) * 0.97f / std::max (1.0e-3f, natural));

    g.x[0] = g.plot.getX();
    g.x[1] = g.x[0] + widths[0] * g.scale;
    g.x[2] = g.x[1] + widths[1] * g.scale;
    g.x[3] = g.x[2] + widths[2] * g.scale;
    g.x[4] = g.x[3] + widths[3] * g.scale;
    g.x[5] = g.x[4] + g.sustainWidth;
    g.x[6] = g.x[5] + widths[4] * g.scale;
    return g;
}

juce::Point<float> EnvelopeEditor::handlePosition (Handle h) const
{
    const auto g = geometry (shown, dragging != Handle::none ? dragScale : 0.0f);
    const auto& p = g.plot;
    const auto y = [&p] (float level) { return p.getBottom() - juce::jlimit (0.0f, 1.0f, level) * p.getHeight(); };
    switch (h)
    {
        case Handle::delay:        return { g.x[1], y (0.0f) };
        case Handle::attack:       return { g.x[2], y (1.0f) };
        case Handle::hold:         return { g.x[3], y (1.0f) };
        case Handle::decay:        return { g.x[4], y (shown.sustain) };
        case Handle::release:      return { g.x[6], y (0.0f) };
        case Handle::attackCurve:  return { 0.5f * (g.x[1] + g.x[2]), y (segmentLevel (0.0f, 1.0f, shown.attackCurve, 0.5f)) };
        case Handle::decayCurve:   return { 0.5f * (g.x[3] + g.x[4]), y (segmentLevel (1.0f, shown.sustain, shown.decayCurve, 0.5f)) };
        case Handle::releaseCurve: return { 0.5f * (g.x[5] + g.x[6]), y (segmentLevel (shown.sustain, 0.0f, shown.releaseCurve, 0.5f)) };
        case Handle::none:         break;
    }
    return {};
}

engine::ModTarget EnvelopeEditor::targetOf (int envelope, Handle h)
{
    switch (h)
    {
        case Handle::delay:        return engine::envTimeTarget (envelope, 0);
        case Handle::attack:
        case Handle::attackCurve:  return engine::envTimeTarget (envelope, 1);
        case Handle::hold:         return engine::envTimeTarget (envelope, 2);
        case Handle::decay:
        case Handle::decayCurve:   return engine::envTimeTarget (envelope, 3);
        case Handle::release:
        case Handle::releaseCurve: return engine::envTimeTarget (envelope, 4);
        case Handle::none:         break;
    }
    return engine::ModTarget::none;
}

EnvelopeEditor::Handle EnvelopeEditor::hit (juce::Point<float> at) const
{
    const auto g = geometry (shown, 0.0f);
    // The main handles first, then the curves' dots; a hold of 0 hides under the attack's handle.
    const Handle order[] { Handle::decay, Handle::attack, Handle::release, Handle::hold, Handle::delay,
                           Handle::attackCurve, Handle::decayCurve, Handle::releaseCurve };
    Handle best = Handle::none;
    auto bestDistance = 9.0f;
    for (auto h : order)
    {
        if (h == Handle::hold && shown.hold <= 0.0f)
            continue;
        if ((h == Handle::attackCurve && g.x[2] - g.x[1] < 14.0f) || (h == Handle::decayCurve && g.x[4] - g.x[3] < 14.0f)
            || (h == Handle::releaseCurve && g.x[6] - g.x[5] < 14.0f))
            continue;
        const auto d = handlePosition (h).getDistanceFrom (at);
        if (d < bestDistance)
        {
            bestDistance = d;
            best = h;
        }
    }
    return best;
}

juce::Path EnvelopeEditor::curvePath (const EnvelopeValues& v, const Geometry& g, float gain, bool closed) const
{
    const auto& p = g.plot;
    const auto y = [&p, gain] (float level) { return p.getBottom() - juce::jlimit (0.0f, 1.0f, level * gain) * p.getHeight(); };
    juce::Path path;
    path.startNewSubPath (g.x[0], y (0.0f));
    path.lineTo (g.x[1], y (0.0f));

    const auto segment = [&] (float x0, float x1, float a, float b, float c)
    {
        const auto n = juce::jlimit (2, 48, (int) ((x1 - x0) / 3.0f));
        for (int i = 1; i <= n; ++i)
        {
            const auto u = (float) i / (float) n;
            path.lineTo (x0 + u * (x1 - x0), y (segmentLevel (a, b, c, u)));
        }
    };

    segment (g.x[1], g.x[2], 0.0f, 1.0f, v.attackCurve);
    path.lineTo (g.x[3], y (1.0f));
    segment (g.x[3], g.x[4], 1.0f, v.sustain, v.decayCurve);
    path.lineTo (g.x[5], y (v.sustain));
    segment (g.x[5], g.x[6], v.sustain, 0.0f, v.releaseCurve);
    path.lineTo (std::max (g.x[6], p.getRight()), y (0.0f));
    if (closed)
        path.closeSubPath();
    return path;
}

void EnvelopeEditor::renderPicture (juce::Graphics& g, const EnvelopeValues& v, const Geometry& geo)
{
    const auto& t = theme::current();
    const auto bounds = getLocalBounds().toFloat();
    g.fillAll (t.panel);
    g.setColour (t.canvas);
    g.fillRoundedRectangle (bounds, 4.0f);

    const auto& p = geo.plot;
    g.setColour (t.grid);
    for (auto level : { 0.25f, 0.5f, 0.75f })
        g.fillRect (juce::Rectangle<float> (bounds.getX(), p.getBottom() - level * p.getHeight(), bounds.getWidth(), 1.0f));
    for (int i = 1; i <= 4; ++i)
        if (geo.x[(size_t) i] - geo.x[(size_t) i - 1] > 1.0f)
            g.fillRect (juce::Rectangle<float> (geo.x[(size_t) i], bounds.getY(), 1.0f, bounds.getHeight()));

    g.setColour (t.signalFill);
    g.fillPath (curvePath (v, geo, 1.0f, true));

    // Where the key is let go: the held part is a fixed share of the width, since it lasts as long as the key does.
    g.setColour (t.secondary);
    const float dashes[] { 3.0f, 4.0f };
    g.drawDashedLine (juce::Line<float> (geo.x[5], bounds.getY() + 2.0f, geo.x[5], bounds.getBottom()), dashes, 2, 1.0f);

    // At velocity 64 the envelope peaks where its velocity sensitivity puts it (ENV 1: the instrument's velocity curve).
    float gain = 1.0f;
    if (env == 0 && ! v.customVelocityCurve && v.velocityCurve != engine::VelocityPreset::sf2Concave)
        gain = std::pow (v.velocityCurve == engine::VelocityPreset::square ? 0.25f : 0.5f, v.velocity);
    else if (env != 0)
        gain = 1.0f - v.velocity * 0.5f;
    const auto mono = juce::SharedResourcePointer<myzel::workbench::Fonts>()->mono (myzel::workbench::type::axis);
    g.setFont (mono);
    if (gain < 0.98f && (env != 0 || ! v.customVelocityCurve))
    {
        juce::Path dashed;
        juce::PathStrokeType (1.0f).createDashedStroke (dashed, curvePath (v, geo, gain, false), dashes, 2);
        g.setColour (t.secondary);
        g.fillPath (dashed);
        // On the held part, clear of the curves: under the ghost where it has room, else over the envelope.
        const auto ghostY = p.getBottom() - gain * v.sustain * p.getHeight();
        const auto mainY = p.getBottom() - v.sustain * p.getHeight();
        const auto width = geo.x[5] - geo.x[4];
        const auto label = juce::Rectangle<float> (geo.x[4] + 4.0f, 0.0f, std::min (60.0f, width - 6.0f), 12.0f);
        if (label.getWidth() >= 30.0f)
        {
            if (p.getBottom() - ghostY >= 16.0f)
                g.drawText ("vel 64", label.withY (ghostY + 3.0f), juce::Justification::centredLeft, false);
            else if (mainY - p.getY() >= 16.0f)
                g.drawText ("vel 64", label.withY (mainY - 15.0f), juce::Justification::centredLeft, false);
        }
    }

    g.setColour (t.signalLine);
    g.strokePath (curvePath (v, geo, 1.0f, false), juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    g.setColour (t.secondary);
    const char* letters[] { "D", "A", "H", "D", "S", "R" };
    const float edges[][2] { { geo.x[0], geo.x[1] }, { geo.x[1], geo.x[2] }, { geo.x[2], geo.x[3] }, { geo.x[3], geo.x[4] },
                             { geo.x[4], geo.x[5] }, { geo.x[5], geo.x[6] } };
    for (size_t i = 0; i < 6; ++i)
        if (edges[i][1] - edges[i][0] >= 12.0f)
            g.drawText (letters[i], juce::Rectangle<float> (edges[i][0], bounds.getY() + 3.0f, edges[i][1] - edges[i][0], 12.0f),
                        juce::Justification::centred, false);
    if (bounds.getRight() - geo.x[5] > 50.0f)
        g.drawText ("key up", juce::Rectangle<float> (geo.x[5] + 4.0f, p.getY() + 2.0f, 50.0f, 12.0f), juce::Justification::centredLeft, false);
}

void EnvelopeEditor::paint (juce::Graphics& g)
{
    const auto& t = theme::current();
    const auto geo = geometry (shown, dragging != Handle::none ? dragScale : 0.0f);

    const auto scale = std::max (0.25f, g.getInternalContext().getPhysicalPixelScaleFactor());
    const auto v = shown;
    juce::String key;
    key << getWidth() << "x" << getHeight() << "@" << scale << themeKey() << "s" << geo.scale << "|" << v.delay << "," << v.attack << ","
        << v.hold << "," << v.decay << "," << v.sustain << "," << v.release << "," << v.attackCurve << "," << v.decayCurve << ","
        << v.releaseCurve << "," << v.velocity << "," << (int) v.velocityCurve << (v.customVelocityCurve ? "c" : "");
    cache.draw (g, key, getLocalBounds(), scale, [this, &v, &geo] (juce::Graphics& ig) { renderPicture (ig, v, geo); });

    const auto active = [this] (Handle h) { return h == hovered || h == dragging; };
    for (auto h : { Handle::delay, Handle::attack, Handle::hold, Handle::decay, Handle::release })
    {
        if (h == Handle::hold && shown.hold <= 0.0f && dragging != Handle::hold)
            continue;
        const auto at = handlePosition (h);
        const auto r = active (h) ? 6.0f : 5.0f;
        const auto circle = juce::Rectangle<float> (2.0f * r, 2.0f * r).withCentre (at);
        g.setColour (active (h) ? t.accentText : t.canvas);
        g.fillEllipse (circle);
        g.setColour (t.accentText);
        g.drawEllipse (circle, 2.0f);
    }

    const std::pair<Handle, float> curves[] { { Handle::attackCurve, geo.x[2] - geo.x[1] }, { Handle::decayCurve, geo.x[4] - geo.x[3] },
                                              { Handle::releaseCurve, geo.x[6] - geo.x[5] } };
    for (const auto& [h, width] : curves)
    {
        if (width < 14.0f)
            continue;
        const auto r = active (h) ? 4.5f : 3.5f;
        g.setColour (t.accentText);
        g.fillEllipse (juce::Rectangle<float> (2.0f * r, 2.0f * r).withCentre (handlePosition (h)));
    }
}

//==============================================================================
void EnvelopeEditor::mouseMove (const juce::MouseEvent& e)
{
    const auto h = hit (e.position);
    if (h != hovered)
    {
        hovered = h;
        setMouseCursor (h == Handle::none ? juce::MouseCursor::NormalCursor : juce::MouseCursor::DraggingHandCursor);
        repaint();
    }
}

void EnvelopeEditor::mouseExit (const juce::MouseEvent& e)
{
    Control::mouseExit (e);
    if (hovered != Handle::none)
    {
        hovered = Handle::none;
        repaint();
    }
}

void EnvelopeEditor::endPress()
{
    if (dragStarted)
        endDrag();
    dragStarted = false;
    dragging = Handle::none;
    dragScale = 0.0f;
    press.release();
}

void EnvelopeEditor::mouseDown (const juce::MouseEvent& e)
{
    if (press.blocks (e))
        return;

    endPress();
    update();
    downAt = e.position;

    if (e.mods.isPopupMenu())
    {
        auto menu = std::make_shared<ActionMenu>();
        menu->menu.addSectionHeader (envName (env));
        const auto room = (int) model.instrument().matrix.size() < engine::numMatrixSlots;
        for (int stage = 0; stage < 6; ++stage)
        {
            const auto target = stage == 4 ? engine::envSustainTarget (env) : engine::envTimeTarget (env, stage < 4 ? stage : 4);
            menu->add (menu->menu, "Add modulation to " + envName (env) + " " + stageNames[stage],
                       [this, target] { addModulation (model, target); }, room);
        }
        showActionMenu (*this, menu);
        return;
    }

    press.take (e);
    dragging = hit (e.position);
    dragStart = shown;
    // The scale as drawn now, whether or not a paint has run since the values changed.
    dragScale = geometry (shown, 0.0f).scale;
}

void EnvelopeEditor::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging == Handle::none || ! press.owns (e) || e.mods.isPopupMenu())
        return;

    // Pressing Shift or letting go moves nothing: the drag goes on from where the handle stands.
    if (dragStarted && e.mods.isShiftDown() != fineDrag)
    {
        fineDrag = ! fineDrag;
        dragStart = read();
        downAt = e.position;
        return;
    }

    const auto delta = e.position - downAt;
    // A click that wanders a pixel or two is not an edit (the kit's rule).
    if (! dragStarted)
    {
        if (delta.getDistanceFromOrigin() < 3.0f)
            return;
        beginDrag (dragging);
        dragStarted = true;
        fineDrag = e.mods.isShiftDown();
    }

    dragTo (dragging, dragStart, delta, fineDrag ? myzel::workbench::interaction::fineFactor : 1.0f);
    update();
}

void EnvelopeEditor::mouseUp (const juce::MouseEvent& e)
{
    if (! press.owns (e))
        return;

    endPress();
    update();
    repaint();
}

void EnvelopeEditor::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (! e.mods.isPopupMenu() && ! press.blocks (e))
        resetHandle (hit (e.position));
}

void EnvelopeEditor::beginDrag (Handle h)
{
    model.endGesture();
    if (isParameter (h))
    {
        const auto* id = h == Handle::attack ? params::ampAttack : h == Handle::decay ? params::ampDecay : params::ampRelease;
        controller.beginEdit (id, true);
        if (h == Handle::decay)
            controller.beginEdit (params::ampSustain, false);
        return;
    }

    juce::String what;
    switch (h)
    {
        case Handle::delay:        what = "delay"; break;
        case Handle::attack:       what = "attack"; break;
        case Handle::hold:         what = "hold"; break;
        case Handle::decay:        what = "decay and sustain"; break;
        case Handle::release:      what = "release"; break;
        case Handle::attackCurve:  what = "attack curve"; break;
        case Handle::decayCurve:   what = "decay curve"; break;
        case Handle::releaseCurve: what = "release curve"; break;
        case Handle::none:         break;
    }
    model.beginGesture ("Set " + envName (env) + " " + what);
}

void EnvelopeEditor::writeParameter (const char* id, float plain)
{
    auto& p = controller.parameter (id);
    p.setValueNotifyingHost (p.convertTo0to1 (plain));
}

void EnvelopeEditor::dragTo (Handle h, const EnvelopeValues& start, juce::Point<float> delta, float fine)
{
    const auto g = geometry (start, dragScale);
    const auto dx = delta.x * fine, dy = delta.y * fine;
    const auto time = [&] (int boundary, float maximum)
    {
        // The handle's new x, less where its segment starts (which this drag does not move), on the frozen scale.
        return widthToTime ((g.x[(size_t) boundary] + dx - g.x[(size_t) boundary - 1]) / g.scale, maximum);
    };
    const auto curve = [&] (float c0, bool rising)
    {
        const auto change = -dy / std::max (20.0f, g.plot.getHeight() * 0.5f);
        return juce::jlimit (-1.0f, 1.0f, c0 + (rising ? change : -change));
    };

    if (isParameter (h))
    {
        if (h == Handle::attack)
            writeParameter (params::ampAttack, 1000.0f * time (2, maxTimes[1]));
        else if (h == Handle::release)
            writeParameter (params::ampRelease, 1000.0f * time (6, maxTimes[4]));
        else
        {
            writeParameter (params::ampDecay, 1000.0f * time (4, maxTimes[3]));
            writeParameter (params::ampSustain, 100.0f * juce::jlimit (0.0f, 1.0f, start.sustain - dy / std::max (1.0f, g.plot.getHeight())));
        }
        return;
    }

    const auto e = (size_t) env;
    switch (h)
    {
        case Handle::delay:
        {
            const auto v = time (1, maxTimes[0]);
            model.gestureEdit ([e, v] (engine::Instrument& i) { i.voice.env[e].delay = v; });
            break;
        }
        case Handle::attack:
        {
            const auto v = time (2, maxTimes[1]);
            model.gestureEdit ([e, v] (engine::Instrument& i) { i.voice.env[e].attack = v; });
            break;
        }
        case Handle::hold:
        {
            const auto v = time (3, maxTimes[2]);
            model.gestureEdit ([e, v] (engine::Instrument& i) { i.voice.env[e].hold = v; });
            break;
        }
        case Handle::decay:
        {
            const auto d = time (4, maxTimes[3]);
            const auto s = juce::jlimit (0.0f, 1.0f, start.sustain - dy / std::max (1.0f, g.plot.getHeight()));
            model.gestureEdit ([e, d, s] (engine::Instrument& i)
            {
                i.voice.env[e].decay = d;
                i.voice.env[e].sustain = s;
            });
            break;
        }
        case Handle::release:
        {
            const auto v = time (6, maxTimes[4]);
            model.gestureEdit ([e, v] (engine::Instrument& i) { i.voice.env[e].release = v; });
            break;
        }
        case Handle::attackCurve:
        {
            const auto c = curve (start.attackCurve, true);
            model.gestureEdit ([e, c] (engine::Instrument& i) { i.voice.env[e].attackCurve = c; });
            break;
        }
        case Handle::decayCurve:
        {
            const auto c = curve (start.decayCurve, false);
            model.gestureEdit ([e, c] (engine::Instrument& i) { i.voice.env[e].decayCurve = c; });
            break;
        }
        case Handle::releaseCurve:
        {
            const auto c = curve (start.releaseCurve, false);
            model.gestureEdit ([e, c] (engine::Instrument& i) { i.voice.env[e].releaseCurve = c; });
            break;
        }
        case Handle::none: break;
    }
}

void EnvelopeEditor::endDrag()
{
    if (isParameter (dragging))
    {
        const auto* id = dragging == Handle::attack ? params::ampAttack : dragging == Handle::decay ? params::ampDecay : params::ampRelease;
        controller.endEdit (id);
        if (dragging == Handle::decay)
            controller.endEdit (params::ampSustain);
        return;
    }
    model.endGesture();
}

void EnvelopeEditor::resetHandle (Handle h)
{
    if (h == Handle::none)
        return;

    if (isParameter (h))
    {
        // Decay's handle carries the sustain too: both back to their defaults as one step.
        const auto* id = h == Handle::attack ? params::ampAttack : h == Handle::decay ? params::ampDecay : params::ampRelease;
        model.endGesture();
        controller.beginEdit (id, true);
        if (h == Handle::decay)
            controller.beginEdit (params::ampSustain, false);
        controller.parameter (id).setValueNotifyingHost (controller.parameter (id).getDefaultValue());
        if (h == Handle::decay)
            controller.parameter (params::ampSustain).setValueNotifyingHost (controller.parameter (params::ampSustain).getDefaultValue());
        controller.endEdit (id);
        if (h == Handle::decay)
            controller.endEdit (params::ampSustain);
        update();
        return;
    }

    const auto e = (size_t) env;
    const engine::EnvelopeSettings defaults = env == 0 ? engine::VoiceSettings::ampEnvelopeDefaults() : engine::EnvelopeSettings {};
    model.edit ("Reset " + envName (env) + " handle", [e, h, defaults] (engine::Instrument& i)
    {
        auto& x = i.voice.env[e];
        switch (h)
        {
            case Handle::delay:        x.delay = defaults.delay; break;
            case Handle::attack:       x.attack = defaults.attack; break;
            case Handle::hold:         x.hold = defaults.hold; break;
            case Handle::decay:        x.decay = defaults.decay; x.sustain = defaults.sustain; break;
            case Handle::release:      x.release = defaults.release; break;
            case Handle::attackCurve:  x.attackCurve = defaults.attackCurve; break;
            case Handle::decayCurve:   x.decayCurve = defaults.decayCurve; break;
            case Handle::releaseCurve: x.releaseCurve = defaults.releaseCurve; break;
            case Handle::none:         break;
        }
    });
    update();
}

//==============================================================================
EnvelopePage::EnvelopePage (EditorModel& m, int envelope) : model (m), env (envelope), graph (m, envelope)
{
    addAndMakeVisible (graph);
    auto& controller = m.controller();
    const auto e = (size_t) env;
    const auto name = envName (env);

    const auto timeRange = [] (float maximum)
    {
        juce::NormalisableRange<float> r (0.0f, maximum, 0.0001f);
        r.setSkewForCentre (0.3f);
        return r;
    };
    const auto percent = [] (float v) { return juce::String (juce::roundToInt (v * 100.0f)) + " %"; };

    using Field = float engine::EnvelopeSettings::*;
    const auto voiceValue = [&] (const char* helpId, const juce::String& what, juce::NormalisableRange<float> range, float defaultValue, Field field,
                                 std::function<juce::String (float)> format, std::function<std::optional<float> (const juce::String&)> parse)
    {
        bindings.push_back (std::make_unique<VoiceValueBinding> (model, VoiceValueBinding::Spec {
            helpId, "Set " + name + " " + what, range, defaultValue, 1.0f / 40.0f,
            [e, field] (const engine::Instrument& i) { return i.voice.env[e].*field; },
            [e, field] (engine::Instrument& i, float v) { i.voice.env[e].*field = v; },
            std::move (format), std::move (parse) }));
        return bindings.back().get();
    };

    const engine::EnvelopeSettings defaults = env == 0 ? engine::VoiceSettings::ampEnvelopeDefaults() : engine::EnvelopeSettings {};
    const Field timeFields[] { &engine::EnvelopeSettings::delay, &engine::EnvelopeSettings::attack, &engine::EnvelopeSettings::hold,
                               &engine::EnvelopeSettings::decay, &engine::EnvelopeSettings::sustain, &engine::EnvelopeSettings::release };
    const char* helpIds[] { "modEnvDelay", "modEnvAttack", "modEnvHold", "modEnvDecay", "modEnvSustain", "modEnvRelease" };
    const char* ampIds[] { nullptr, params::ampAttack, nullptr, params::ampDecay, params::ampSustain, params::ampRelease };
    const char* labels[] { "Delay", "Attack", "Hold", "Decay", "Sustain", "Release" };
    const float maxima[] { 10.0f, 20.0f, 10.0f, 20.0f, 1.0f, 20.0f };

    for (size_t i = 0; i < 6; ++i)
    {
        myzel::workbench::ValueBinding* b = nullptr;
        if (env == 0 && ampIds[i] != nullptr)
        {
            bindings.push_back (std::make_unique<ParameterBinding> (controller, ampIds[i]));
            b = bindings.back().get();
        }
        else if (i == 4)
            b = voiceValue (helpIds[i], "sustain", { 0.0f, 1.0f, 0.001f }, defaults.*timeFields[i], timeFields[i], percent, parsePercent);
        else
            b = voiceValue (helpIds[i], stageNames[i], timeRange (maxima[i]), defaults.*timeFields[i], timeFields[i],
                            [] (float v) { return secondsText (v); }, parseSeconds);

        knobs[i] = std::make_unique<RingKnob> (*b, labels[i]);
        knobs[i]->setTitle (name + " " + juce::String (labels[i]).toLowerCase());
        addAndMakeVisible (*knobs[i]);
    }

    velocity = std::make_unique<ValueField> (*voiceValue ("modEnvVelocity", "velocity", { 0.0f, 1.0f, 0.001f }, defaults.velocity,
                                                          &engine::EnvelopeSettings::velocity, percent, parsePercent),
                                             "Velocity");
    velocity->setTitle (name + " velocity");
    addAndMakeVisible (*velocity);

    const Field curveFields[] { &engine::EnvelopeSettings::attackCurve, &engine::EnvelopeSettings::decayCurve, &engine::EnvelopeSettings::releaseCurve };
    const char* curveHelp[] { "modEnvAttackCurve", "modEnvDecayCurve", "modEnvReleaseCurve" };
    const char* curveLabels[] { "Attack curve", "Decay curve", "Release curve" };
    for (size_t i = 0; i < 3; ++i)
    {
        auto* b = voiceValue (curveHelp[i], juce::String (curveLabels[i]).toLowerCase(), { -1.0f, 1.0f, 0.001f }, defaults.*curveFields[i],
                              curveFields[i], [] (float c) { return curveText (c); }, parseCurve);
        curves[i] = std::make_unique<ValueField> (*b, curveLabels[i]);
        curves[i]->setTitle (name + " " + juce::String (curveLabels[i]).toLowerCase());
        addAndMakeVisible (*curves[i]);
    }

    if (env == 0)
    {
        velocityCurve = std::make_unique<MenuButton> ("Velocity curve");
        velocityCurve->setHelp (helpFor ("modVelocityCurve"));
        velocityCurve->onClick = [this]
        {
            auto menu = std::make_shared<ActionMenu>();
            const auto& curve = model.instrument().voice.velocityCurve;
            const std::pair<engine::VelocityPreset, const char*> presets[] { { engine::VelocityPreset::square, "Square (the usual)" },
                                                                             { engine::VelocityPreset::linear, "Linear" },
                                                                             { engine::VelocityPreset::sf2Concave, "SoundFont concave" } };
            for (const auto& [preset, text] : presets)
            {
                const auto p = preset;
                menu->add (menu->menu, text, [this, p]
                           {
                               model.edit ("Set velocity curve", [p] (engine::Instrument& i)
                               {
                                   i.voice.velocityCurve.preset = p;
                                   i.voice.velocityCurve.points.clear();
                               });
                           },
                           true, curve.points.empty() && curve.preset == p);
            }
            if (! curve.points.empty())
                menu->menu.addItem (-1, "Custom (imported breakpoints)", false, true);
            showActionMenu (*velocityCurve, menu);
        };
        addAndMakeVisible (*velocityCurve);
    }

    // Tab order: the knobs left to right, then the fields as they read.
    int order = 1;
    for (auto& k : knobs)
        k->setExplicitFocusOrder (order++);
    velocity->setExplicitFocusOrder (order++);
    if (velocityCurve != nullptr)
        velocityCurve->setExplicitFocusOrder (order++);
    for (auto& c : curves)
        c->setExplicitFocusOrder (order++);
}

EnvelopePage::~EnvelopePage() = default;

void EnvelopePage::setCompact (bool c)
{
    if (c != compact)
    {
        compact = c;
        resized();
    }
}

void EnvelopePage::update()
{
    graph.update();
    for (auto& k : knobs)
        k->update();
    velocity->update();
    for (auto& c : curves)
        c->update();
    if (velocityCurve != nullptr)
    {
        const auto& curve = model.instrument().voice.velocityCurve;
        velocityCurve->setText (! curve.points.empty() ? "Custom"
                                : curve.preset == engine::VelocityPreset::square ? "Square"
                                : curve.preset == engine::VelocityPreset::linear ? "Linear" : "SoundFont");
    }
}

void EnvelopePage::resized()
{
    auto area = getLocalBounds();
    const auto diameter = compact ? 40.0f : 46.0f;
    for (auto& k : knobs)
        k->setDiameter (diameter, true);
    const auto knobHeight = RingKnob::heightFor (diameter, true);

    // Fields: two columns; ENV 1 has the velocity curve beside its velocity, so a third row.
    const auto rows = env == 0 ? 3 : 2;
    const auto rowHeight = (int) ValueField::height, rowGap = 6, columnGap = 14;
    auto fields = area.removeFromBottom (rows * rowHeight + (rows - 1) * rowGap);
    area.removeFromBottom (compact ? 6 : 10);
    auto knobRow = area.removeFromBottom (knobHeight);
    area.removeFromBottom (compact ? 6 : 10);
    graph.setBounds (area);

    const auto cell = knobRow.getWidth() / 6;
    for (size_t i = 0; i < 6; ++i)
        knobs[i]->setBounds (knobRow.getX() + (int) i * cell, knobRow.getY(), cell, knobHeight);

    const auto columnWidth = (fields.getWidth() - columnGap) / 2;
    // The value first: "Fast 100 %" whole in its box, the label takes what is left, short ("Attack") when narrow.
    const auto mono = juce::SharedResourcePointer<myzel::workbench::Fonts>()->mono (myzel::workbench::type::control);
    const auto valueNeed = std::ceil (myzel::workbench::textWidth (mono, "Fast 100 %")) + 18.0f;
    const auto labelWidth = juce::jlimit (48.0f, 82.0f, (float) columnWidth - ValueField::gap - valueNeed);
    const auto shortLabels = labelWidth < 78.0f;
    const char* longNames[] { "Attack curve", "Decay curve", "Release curve" };
    const char* shortNames[] { "Attack", "Decay", "Release" };
    for (size_t i = 0; i < 3; ++i)
    {
        const auto title = curves[i]->getTitle();
        curves[i]->setLabel (shortLabels ? shortNames[i] : longNames[i]);
        curves[i]->setTitle (title);
    }
    std::vector<juce::Rectangle<int>> cells;
    for (int r = 0; r < rows; ++r)
        for (int c = 0; c < 2; ++c)
            cells.push_back ({ fields.getX() + c * (columnWidth + columnGap), fields.getY() + r * (rowHeight + rowGap), columnWidth, rowHeight });

    const auto place = [&] (ValueField& f, juce::Rectangle<int> r)
    {
        f.setWidths (labelWidth, (float) r.getWidth() - labelWidth - ValueField::gap);
        f.setBounds (r);
    };

    place (*velocity, cells[0]);
    if (env == 0)
    {
        velocityCurveLabel = cells[1].withWidth ((int) labelWidth);
        velocityCurve->setBounds (cells[1].withTrimmedLeft ((int) (labelWidth + ValueField::gap)));
        place (*curves[0], cells[2]);
        place (*curves[1], cells[3]);
        place (*curves[2], cells[4]);
    }
    else
    {
        place (*curves[0], cells[1]);
        place (*curves[1], cells[2]);
        place (*curves[2], cells[3]);
    }
}

void EnvelopePage::paint (juce::Graphics& g)
{
    if (velocityCurve == nullptr)
        return;
    const auto& t = theme::current();
    g.setColour (t.secondary);
    g.setFont (juce::SharedResourcePointer<myzel::workbench::Fonts>()->sans (myzel::workbench::type::label));
    g.drawText ("Velocity curve", velocityCurveLabel, juce::Justification::centredLeft, false);
}

} // namespace agate::ui::mod
