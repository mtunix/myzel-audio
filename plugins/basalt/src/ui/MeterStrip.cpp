#include "ui/MeterStrip.h"

#include "common/ui/workbench/Widgets.h"

namespace basalt::ui
{

MeterStrip::MeterStrip (DisplayModel& m)
    : model (m)
{
    setOpaque (true);
    setTitle ("Meters: input, reduction and output");
    setDescription ("The input's and output's peak, hold and RMS in dBFS, and how much the level is changed. Click a meter to reset its hold.");
}

std::unique_ptr<juce::AccessibilityHandler> MeterStrip::createAccessibilityHandler()
{
    return std::make_unique<juce::AccessibilityHandler> (*this, juce::AccessibilityRole::image);
}

juce::Rectangle<float> MeterStrip::track (Meter meter, int channel) const
{
    const auto r = ruler();
    const auto cell = (float) getWidth() / 3.0f;
    const auto centre = std::round (cell * ((float) static_cast<int> (meter) + 0.5f));
    const auto top = (float) titleHeight + r.top;
    if (meter == gr)
        return { centre - 6.0f, top, 12.0f, r.height() };
    if (channels() < 2)
        return { centre - 5.0f, top, 10.0f, r.height() };
    return { channel == 0 ? centre - 9.0f : centre + 1.0f, top, 8.0f, r.height() };
}

juce::Rectangle<float> MeterStrip::readoutArea (Meter meter) const
{
    const auto cell = (float) getWidth() / 3.0f;
    return { cell * (float) static_cast<int> (meter), (float) titleHeight + ruler().bottom + 4.0f, cell, 14.0f };
}

juce::String MeterStrip::levelText (const LevelMeter& m) const
{
    const auto db = m.holdMax();
    if (db < Ruler::lowDb)
        return juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x92\xe2\x88\x9e"));
    return (db >= 0.05f ? "+" : "") + figure (db);
}

juce::String MeterStrip::reductionText() const
{
    return shownLifts ? (model.liftHoldDb() >= 0.05f ? "+" : "") + figure (model.liftHoldDb()) : figure (-model.reductionHoldDb());
}

MeterStrip::Positions MeterStrip::positions() const
{
    // In half pixels: a change under half a pixel does not repaint.
    const auto r = ruler();
    const auto level = [&r] (float db) { return std::round (r.yOf (db) * 2.0f); };
    Positions p {};
    size_t i = 0;
    for (const auto* m : { &model.in(), &model.out() })
        for (size_t c = 0; c < 2; ++c)
        {
            p[i++] = level (m->peak[c]);
            p[i++] = level (m->rms[c]);
            p[i++] = level (m->hold[c]);
        }
    p[i++] = level (-model.reductionDb());
    p[i++] = level (-model.reductionHoldDb());
    p[i++] = level (Ruler::lowDb + model.liftDb());
    p[i] = level (Ruler::lowDb + model.liftHoldDb());
    return p;
}

void MeterStrip::update (double dt, bool bypassed, bool lifts)
{
    // Thirty times a second is as fast as a level can be read; the figures ten times.
    sinceRepaint += dt;
    sinceReadout += dt;
    const auto restyled = theme::currentName() != shownTheme || bypassed != shownBypassed || lifts != shownLifts || model.channels() != shownChannels;
    if (sinceRepaint < 1.0 / 30.0 - 0.002 && ! restyled)
        return;
    sinceRepaint = 0.0;
    shownTheme = theme::currentName();
    shownBypassed = bypassed;
    shownLifts = lifts;
    shownChannels = model.channels();

    auto text = shownText;
    if (sinceReadout >= 0.1 || restyled)
    {
        text = { levelText (model.in()), reductionText(), levelText (model.out()) };
        sinceReadout = 0.0;
    }

    if (const auto now = positions(); now != shown || text != shownText || restyled)
    {
        shown = now;
        shownText = text;
        ++repaintsAsked;
        repaint();
    }
}

void MeterStrip::paintStatic (juce::Graphics& g)
{
    const auto& t = theme::current();
    g.fillAll (t.background);

    g.setFont (capsFont (*fonts));
    g.setColour (t.secondary);
    const auto cell = (float) getWidth() / 3.0f;
    for (const auto& [meter, name] : { std::pair (in, "IN"), std::pair (gr, "GR"), std::pair (out, "OUT") })
        g.drawText (name, juce::Rectangle<float> (cell * (float) static_cast<int> (meter), 0.0f, cell, (float) titleHeight),
                    juce::Justification::centred, false);

    g.setColour (t.track);
    for (const auto meter : { in, gr, out })
        for (int c = 0; c < (meter == gr ? 1 : channels()); ++c)
            g.fillRect (track (meter, c));
}

void MeterStrip::paintLevel (juce::Graphics& g, Meter meter, const LevelMeter& m)
{
    const auto& t = theme::current();
    const auto r = ruler();
    for (int c = 0; c < channels(); ++c)
    {
        const auto area = track (meter, c);
        const auto from = [&] (float db) { return area.withTop (std::min (area.getBottom(), std::max (area.getY(), (float) titleHeight + r.yOf (db)))); };
        const auto i = (size_t) c;
        if (m.peak[i] > Ruler::lowDb)
        {
            g.setColour (t.meterPeak);
            g.fillRect (from (m.peak[i]));
        }
        if (m.rms[i] > Ruler::lowDb)
        {
            g.setColour (t.meterRms);
            g.fillRect (from (m.rms[i]));
        }
        if (m.hold[i] > Ruler::lowDb)
        {
            g.setColour (t.text);
            g.fillRect (area.getX(), std::round (from (m.hold[i]).getY()) - 1.0f, area.getWidth(), 2.0f);
        }
    }
}

void MeterStrip::paint (juce::Graphics& g)
{
    const auto& t = theme::current();
    const auto scale = std::max (0.25f, g.getInternalContext().getPhysicalPixelScaleFactor());
    if (const auto key = std::tuple (getWidth(), getHeight() * 256 + titleHeight, scale, theme::currentName(), channels()); ! cached.isValid() || cachedFor != key)
    {
        cached = opaque::make (juce::roundToInt ((float) getWidth() * scale), juce::roundToInt ((float) getHeight() * scale), scale);
        juce::Graphics sg (cached);
        sg.addTransform (juce::AffineTransform::scale (scale));
        paintStatic (sg);
        cachedFor = key;
    }
    opaque::draw (g, cached, 0, 0, scale);

    paintLevel (g, in, model.in());
    paintLevel (g, out, model.out());

    const auto r = ruler();
    const auto area = track (gr, 0);
    const auto alpha = shownBypassed ? theme::bypassedAlpha : 1.0f;
    const auto y = [&] (float db) { return juce::jlimit (area.getY(), area.getBottom(), (float) titleHeight + r.yOf (db)); };
    const auto mark = [&] (float at) { g.fillRect (area.getX(), std::round (at) - 1.0f, area.getWidth(), 2.0f); };

    g.setColour (t.accentText.withMultipliedAlpha (alpha));
    if (model.reductionDb() >= 0.05f)
        g.fillRect (area.withBottom (std::max (area.getY() + 1.0f, y (-model.reductionDb()))));
    if (model.reductionHoldDb() >= 0.05f)
        mark (y (-model.reductionHoldDb()));
    g.setColour (t.secondText.withMultipliedAlpha (alpha));
    if (model.liftDb() >= 0.05f)
        g.fillRect (area.withTop (std::min (area.getBottom() - 1.0f, y (Ruler::lowDb + model.liftDb()))));
    if (model.liftHoldDb() >= 0.05f)
        mark (y (Ruler::lowDb + model.liftHoldDb()));

    // The chips are images: they would take the dimmed marks' opacity.
    g.setOpacity (1.0f);
    const auto font = fonts->mono (type::axis);
    const auto working = shownLifts ? model.liftHoldDb() >= 0.05f : model.reductionHoldDb() >= 0.05f;
    readouts.draw (g, readoutArea (in), shownText[0], juce::Colours::transparentBlack, t.text, font, 0.0f);
    readouts.draw (g, readoutArea (gr), shownText[1], juce::Colours::transparentBlack,
                   working && ! shownBypassed ? (shownLifts ? t.secondText : t.accentText) : t.secondary, font, 0.0f);
    readouts.draw (g, readoutArea (out), shownText[2], juce::Colours::transparentBlack, t.text, font, 0.0f);
}

void MeterStrip::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu())
        return;
    switch (meterAt (e.position.x))
    {
        case in:  model.in().resetHold(); break;
        case gr:  model.resetReductionHold(); break;
        case out: model.out().resetHold(); break;
    }
    sinceReadout = sinceRepaint = 1.0;
    update (0.0, shownBypassed, shownLifts);
}

void MeterStrip::mouseMove (const juce::MouseEvent& e)
{
    static constexpr const char* ids[] { "meterIn", "meterReduction", "meterOut" };
    reportHelp (*this, withHint (helpFor (ids[meterAt (e.position.x)]), "click to reset it"), true, false);
}

void MeterStrip::mouseExit (const juce::MouseEvent&)
{
    reportHelp (*this, {}, false, false);
}

} // namespace basalt::ui
