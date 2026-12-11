#include "ui/MeterStrip.h"

#include "common/ui/workbench/Widgets.h"
#include "ui/Help.h"

namespace galena::ui
{

namespace
{
    constexpr float top = 26.0f, belowTracks = 26.0f, corner = 6.0f;

    float levelPosition (float db) { return juce::jlimit (0.0f, 1.0f, db / MeterStrip::outLowDb); }
    float clipPosition (float db)  { return juce::jlimit (0.0f, 1.0f, db / MeterStrip::clipRangeDb); }

    // A rounded bar as a rectangle and two short rounded ends (Halite's MeterStrip: a tall rounded path is costly).
    void fillBar (juce::Graphics& g, juce::Rectangle<float> r, float radius)
    {
        const auto end = 2.0f * radius;
        if (r.getHeight() <= 2.0f * end)
        {
            g.fillRoundedRectangle (r, radius);
            return;
        }
        g.fillRoundedRectangle (r.withHeight (end), radius);
        g.fillRect (r.reduced (0.0f, radius));
        g.fillRoundedRectangle (r.withTop (r.getBottom() - end), radius);
    }

    juce::Font capsFont (const Fonts& fonts)
    {
        return fonts.sansMedium (type::caps).withExtraKerningFactor (0.1f);
    }
}

MeterStrip::MeterStrip (ScopeModel& m)
    : model (m)
{
    setTitle ("Meters: clip and output");
    setDescription ("How much the clip takes off the peaks, and the output's peak, hold and RMS in dBFS. Click a meter to reset its hold.");
    setOpaque (true);
}

juce::Rectangle<float> MeterStrip::track (int which) const
{
    const auto h = std::max (1.0f, (float) getHeight() - top - belowTracks);
    const auto half = (float) getWidth() * 0.5f;
    if (which == 0)
        return { std::round (half * 0.5f - 7.0f), top, 14.0f, h };

    const auto centre = std::round (half * 1.5f);
    if (model.channels() < 2)
        return { centre - 6.0f, top, 12.0f, h };
    return which == 1 ? juce::Rectangle<float> (centre - 10.0f, top, 8.0f, h) : juce::Rectangle<float> (centre + 2.0f, top, 8.0f, h);
}

juce::Rectangle<float> MeterStrip::readoutArea (int meter) const
{
    const auto half = (float) getWidth() * 0.5f;
    return { meter == 0 ? 0.0f : half, (float) getHeight() - belowTracks + 6.0f, half, 14.0f };
}

juce::String MeterStrip::clipText() const
{
    const auto db = model.clipHoldDb();
    return db >= 0.05f ? withMinus ("-" + juce::String (db, 1)) : juce::String ("0.0");
}

juce::String MeterStrip::outText() const
{
    const auto db = model.outHoldMaxDb();
    if (db <= outLowDb - 12.0f)
        return juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x92\xe2\x88\x9e"));
    return withMinus ((db > 0.05f ? "+" : "") + juce::String (db, 1));
}

std::array<float, 9> MeterStrip::shownPositions() const
{
    // In half pixels down the track: a change under half a pixel does not repaint.
    const auto h = track (0).getHeight() * 2.0f;
    auto at = [h] (float p) { return std::round (p * h); };
    return { at (clipPosition (model.clipDb())), at (clipPosition (model.clipHoldDb())),
             at (levelPosition (model.outPeakDb (0))), at (levelPosition (model.outRmsDb (0))), at (levelPosition (model.outHoldDb (0))),
             at (levelPosition (model.outPeakDb (1))), at (levelPosition (model.outRmsDb (1))), at (levelPosition (model.outHoldDb (1))),
             (float) model.channels() };
}

void MeterStrip::update (double dt, bool bypassed)
{
    // Thirty times a second is as fast as a level can be read; the figures ten times.
    sinceRepaint += dt;
    sinceReadout += dt;
    const auto restyled = theme::currentName() != shownTheme || bypassed != shownBypassed;
    if (sinceRepaint < 1.0 / 30.0 - 0.002 && ! restyled)
        return;
    sinceRepaint = 0.0;

    auto clip = shownClip, out = shownOut;
    if (sinceReadout >= 0.1)
    {
        clip = clipText();
        out = outText();
        sinceReadout = 0.0;
    }

    const auto positions = shownPositions();
    if (positions != shown || clip != shownClip || out != shownOut || restyled)
    {
        shown = positions;
        shownClip = clip;
        shownOut = out;
        shownTheme = theme::currentName();
        shownBypassed = bypassed;
        ++repaintsAsked;
        repaint();
    }
}

void MeterStrip::paintStatic (juce::Graphics& g)
{
    const auto& t = theme::current();
    const auto bounds = getLocalBounds().toFloat();
    g.fillAll (t.background);
    g.setColour (t.panel);
    g.fillRoundedRectangle (bounds, corner);

    for (int i = 0; i < (model.channels() < 2 ? 2 : 3); ++i)
    {
        g.setColour (t.track);
        g.fillRoundedRectangle (track (i), 2.0f);
    }

    g.setFont (capsFont (*fonts));
    g.setColour (t.secondary);
    const auto half = bounds.getWidth() * 0.5f;
    g.drawText ("CLIP", juce::Rectangle<float> (0.0f, 8.0f, half, 12.0f), juce::Justification::centred, false);
    g.drawText ("OUT", juce::Rectangle<float> (half, 8.0f, half, 12.0f), juce::Justification::centred, false);
}

void MeterStrip::paint (juce::Graphics& g)
{
    const auto& t = theme::current();
    const auto scale = std::max (0.25f, g.getInternalContext().getPhysicalPixelScaleFactor());

    if (const auto key = std::tuple (getWidth(), getHeight(), scale, theme::currentName(), model.channels());
        ! cached.isValid() || cachedFor != key)
    {
        cached = opaque::make (juce::roundToInt ((float) getWidth() * scale), juce::roundToInt ((float) getHeight() * scale), scale);
        juce::Graphics sg (cached);
        sg.addTransform (juce::AffineTransform::scale (scale));
        paintStatic (sg);
        cachedFor = key;
    }
    opaque::draw (g, cached, 0, 0, scale);

    // Clip: from the top down, the most since the reset as a line in the full ink (3:1 on the track).
    const auto clipTrack = track (0);
    const auto clipColour = shownBypassed ? t.accentText.withMultipliedAlpha (theme::bypassedRemovedAlpha) : t.accentText;
    if (const auto db = model.clipDb(); db >= 0.05f)
    {
        g.setColour (clipColour);
        fillBar (g, clipTrack.withHeight (std::max (2.0f, clipPosition (db) * clipTrack.getHeight())), 2.0f);
    }
    if (const auto hold = model.clipHoldDb(); hold >= 0.05f)
    {
        g.setColour (clipColour);
        g.fillRect (clipTrack.getX(), std::round (clipTrack.getY() + clipPosition (hold) * clipTrack.getHeight()) - 1.0f, clipTrack.getWidth(), 2.0f);
    }

    // Out: peak, RMS over it, the hold as a line.
    const auto bars = model.channels() < 2 ? 1 : 2;
    for (int ch = 0; ch < bars; ++ch)
    {
        const auto r = track (1 + ch);
        auto barFrom = [&] (float db) { return r.withTop (r.getY() + levelPosition (db) * r.getHeight()); };

        if (model.outPeakDb (ch) > outLowDb)
        {
            g.setColour (t.meterPeak);
            fillBar (g, barFrom (model.outPeakDb (ch)), 2.0f);
        }
        if (model.outRmsDb (ch) > outLowDb)
        {
            g.setColour (t.meterRms);
            g.fillRect (barFrom (model.outRmsDb (ch)));
        }
        if (model.outHoldDb (ch) > outLowDb)
        {
            g.setColour (t.text);
            g.fillRect (r.getX(), std::round (r.getY() + levelPosition (model.outHoldDb (ch)) * r.getHeight()) - 1.0f, r.getWidth(), 2.0f);
        }
    }

    const auto font = fonts->mono (type::control);
    const auto clip = shownClip.isEmpty() ? clipText() : shownClip;
    const auto out = shownOut.isEmpty() ? outText() : shownOut;
    readouts.draw (g, readoutArea (0), clip, juce::Colours::transparentBlack, clip == "0.0" || shownBypassed ? t.secondary : t.accentText, font, 0.0f);
    readouts.draw (g, readoutArea (1), out, juce::Colours::transparentBlack, t.text, font, 0.0f);
}

void MeterStrip::mouseDown (const juce::MouseEvent& e)
{
    if (meterAt (e.position.x) == 0)
        model.resetClipHold();
    else
        model.resetOutHold();

    sinceReadout = 1.0;
    sinceRepaint = 1.0;
    update (0.0, shownBypassed);
}

void MeterStrip::mouseEnter (const juce::MouseEvent& e)
{
    mouseMove (e);
}

void MeterStrip::mouseMove (const juce::MouseEvent& e)
{
    reportHelp (*this, withHint (helpFor (meterAt (e.position.x) == 0 ? "meterClip" : "meterOut"), "click to reset it"), true, false);
}

void MeterStrip::mouseExit (const juce::MouseEvent&)
{
    reportHelp (*this, {}, false, false);
}

} // namespace galena::ui
