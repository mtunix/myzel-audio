#include "ui/LevelPanel.h"

#include "plugin/LearnControl.h"
#include "plugin/Parameters.h"

namespace basalt::ui
{

LevelPanel::LevelPanel (BasaltController& c, DisplayModel& m, LearnControl& l)
    : controller (c), model (m), learn (l), edit (c)
{
    setOpaque (true);
    setTitle ("Levels");
    setDescription (helpFor ("levels").text);
}

std::unique_ptr<juce::AccessibilityHandler> LevelPanel::createAccessibilityHandler()
{
    return std::make_unique<juce::AccessibilityHandler> (*this, juce::AccessibilityRole::image);
}

LevelPanel::~LevelPanel() = default;

Ruler LevelPanel::ruler() const
{
    return Ruler::forHeight ((float) (getHeight() - titleHeight));
}

juce::Point<float> LevelPanel::inPlot (juce::Point<float> p) const
{
    return p.translated (0.0f, (float) -titleHeight);
}

bool LevelPanel::hasFailed() const noexcept
{
    const auto s = learn.state();
    return s == LearnState::tooQuiet || s == LearnState::outOfReach || s == LearnState::tooMuch;
}

std::array<float, DisplayModel::numBins> LevelPanel::countBars (bool ofCapture) const
{
    std::array<float, DisplayModel::numBins> next {};
    if (ofCapture)
    {
        // The capture's frames are 1 ms: smoothed as the live histogram's columns are.
        auto smoothed = 0.0;
        for (const auto level : learn.capturedLevels())
        {
            DisplayModel::follow (smoothed, 0.5 * std::pow (10.0, level / 10.0), 0.001);
            if (const auto bin = DisplayModel::binOf (DisplayModel::levelOf (smoothed)); bin >= 0)
                next[(size_t) bin] += 1.0f;
        }
    }
    else
    {
        for (size_t i = 0; i < next.size(); ++i)
            next[i] = (float) model.histogram()[i];
    }

    // The tallest bar fills the width; a few stray levels do not.
    const auto tallest = std::max (*std::max_element (next.begin(), next.end()), 60.0f);
    for (auto& b : next)
        b = std::round (200.0f * b / tallest) / 200.0f;
    return next;
}

void LevelPanel::update (double dt)
{
    const auto state = learn.state();
    const auto showCapture = state == LearnState::learned;

    // Half a minute of levels moves slowly: ten looks a second. A capture is counted once.
    sinceBars += dt;
    const auto keep = showCapture == capture && (showCapture || sinceBars < 0.1 - 0.002);
    if (! keep)
        sinceBars = 0.0;
    const auto next = keep ? bars : countBars (showCapture);

    auto text = juce::String ("last 30 s");
    switch (state)
    {
        case LearnState::listening:  text = learn.isWaitingForAudio() ? "no audio yet" : "learning"; break;
        case LearnState::solving:    text = "learning"; break;
        case LearnState::learned:    text = "learned"; break;
        case LearnState::tooQuiet:   text = "too quiet"; break;
        case LearnState::outOfReach:
        case LearnState::tooMuch:    text = "out of reach"; break;
        case LearnState::idle:       break;
    }

    const auto params = controller.modelParams();
    const auto which = controller.engine();
    const auto sameModel = which == shownEngine && sameSettings (params, shownParams);
    if (next == bars && showCapture == capture && text == shownCaption && sameModel && theme::currentName() == shownTheme)
        return;

    if (! sameModel)
        for (size_t i = 0; i < reductions.size(); ++i)
            reductions[i] = std::abs (controller.settledChange (Ruler::lowDb + (float) i + 0.5f));

    bars = next;
    capture = showCapture;
    shownCaption = text;
    shownParams = params;
    shownEngine = which;
    shownTheme = theme::currentName();
    ++repaintsAsked;
    repaint();
}

void LevelPanel::paint (juce::Graphics& g)
{
    const auto& t = theme::current();
    const auto w = (float) getWidth();
    g.fillAll (t.background);

    g.setFont (capsFont (*fonts));
    g.setColour (t.secondary);
    const auto title = juce::Rectangle<float> (12.0f, 0.0f, w - 20.0f, (float) titleHeight);
    g.drawText ("LEVELS", title, juce::Justification::centredLeft, false);
    g.setFont (fonts->mono (type::axis));
    g.setColour (capture || hasFailed() ? t.accentText : t.secondary);
    g.drawText (shownCaption, title, juce::Justification::centredRight, false);

    const auto r = ruler();
    juce::Graphics::ScopedSaveState state (g);
    g.addTransform (juce::AffineTransform::translation (0.0f, (float) titleHeight));
    g.setColour (t.canvas);
    g.fillRect (0.0f, 0.0f, w, (float) (getHeight() - titleHeight));
    for (auto db = -r.gridStep(); db > (int) Ruler::lowDb; db -= r.gridStep())
    {
        g.setColour (t.lineSoft);
        g.fillRect (0.0f, std::round (r.yOf ((float) db)), w, 1.0f);
    }

    // The bars grow from the timeline's edge.
    const auto lifts = controller.lifts();
    const auto room = w - 10.0f;
    for (int i = 0; i < DisplayModel::numBins; ++i)
    {
        const auto top = r.yOf (Ruler::lowDb + (float) i + 1.0f), bottom = r.yOf (Ruler::lowDb + (float) i);
        const auto bar = bars[(size_t) i] * room;
        if (bar < 0.5f)
            continue;
        g.setColour (acts (i) ? (lifts ? t.secondFill : t.accentFill) : t.signal);
        g.fillRect (w - bar, top + 0.5f, bar, std::max (0.5f, bottom - top - 1.0f));
    }

    if (capture)
    {
        // What each level is changed by, 24 dB across the panel.
        juce::Path p;
        for (int i = 0; i < DisplayModel::numBins; ++i)
        {
            const juce::Point<float> at { w - std::min (reductions[(size_t) i] / 24.0f, 1.0f) * room, r.yOf (Ruler::lowDb + (float) i + 0.5f) };
            if (i == 0)
                p.startNewSubPath (at);
            else
                p.lineTo (at);
        }
        g.setColour (t.text);
        g.strokePath (p, juce::PathStrokeType (1.5f));
    }

    g.setColour (t.zeroLine);
    g.fillRect (0.0f, std::round (r.top), w, 1.0f);
    g.fillRect (0.0f, std::round (r.bottom), w, 1.0f);
    line.draw (g, r, 0.0f, w, (float) shownParams.curve.thresholdDb, {}, *fonts, false);
}

void LevelPanel::mouseMove (const juce::MouseEvent& e)
{
    const auto over = line.grabs (inPlot (e.position));
    setMouseCursor (over ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::NormalCursor);
    auto help = controller.help ("levels");
    if (over)
        help = withHint (controller.help (params::threshold), "drag the line, double-click to reset");
    else if (capture)
        help = { help.title, controller.lifts() ? "What Learn heard; the line is the lift each level gets, 24 dB across the panel. Click for the last 30 seconds."
                                                : "What Learn heard; the line is the reduction each level gets, 24 dB across the panel. Click for the last 30 seconds.", help.id };
    reportHelp (*this, help, true, false);
    helpShown = true;
}

void LevelPanel::mouseExit (const juce::MouseEvent&)
{
    if (! edit.isPressed() && std::exchange (helpShown, false))
        reportHelp (*this, {}, false, false);
}

void LevelPanel::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu() || edit.blocks (e))
        return;
    if (const auto p = inPlot (e.position); line.grabs (p))
    {
        if (edit.press (e, params::threshold))
            grabOffset = line.y() - p.y;
    }
    else if (capture || hasFailed())
    {
        learn.dismiss();
        update (0.0);
    }
}

void LevelPanel::mouseDrag (const juce::MouseEvent& e)
{
    edit.drag (e, ruler().dbAt (inPlot (e.position).y + grabOffset));
}

void LevelPanel::mouseUp (const juce::MouseEvent& e)
{
    edit.release (e);
}

void LevelPanel::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (! e.mods.isPopupMenu() && ! edit.blocks (e) && line.grabs (inPlot (e.position)))
        controller.resetToDefault (params::threshold);
}

} // namespace basalt::ui
