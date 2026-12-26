#include "ui/TimingView.h"

#include "dsp/edit/Plan.h"
#include "dsp/learn/Status.h"
#include "plugin/Parameters.h"
#include "plugin/PluginProcessor.h"

#include <cmath>

namespace spinel::ui
{

using analysis::framesPerSecond;

namespace
{
    constexpr float grabDistance = 9.0f;
    constexpr double shortestSection = 0.05;
    constexpr float loudestShown = 48.0f;       // dB from a lane's top to its middle line
    enum { resetItem = 1, sectionItem, addItem, checkItem, fitItem };

    /** What the empty display says to do. */
    juce::String hintFor (learn::Status status)
    {
        switch (status)
        {
            case learn::Status::noLead:     return "Put Spinel on the lead vocal first";
            case learn::Status::armed:      return "Now play the part from its start";
            case learn::Status::listening:  return "Listening to both tracks: stop when the part is over";
            case learn::Status::working:    return "Matching the two takes";
            case learn::Status::notLearned:
            case learn::Status::learned:
            case learn::Status::changed:
            case learn::Status::leadSilent:
            case learn::Status::doubleSilent:
            case learn::Status::tooShort:   break;
        }
        return "Press Learn, then play the part once with both tracks";
    }

    struct TimingAccessibility final : juce::AccessibilityHandler
    {
        struct Value final : juce::AccessibilityTextValueInterface
        {
            explicit Value (TimingView& v) : view (v) {}
            bool isReadOnly() const override { return true; }
            juce::String getCurrentValueAsString() const override { return view.selectionText(); }
            void setValueAsString (const juce::String&) override {}
            TimingView& view;
        };
        explicit TimingAccessibility (TimingView& v)
            : AccessibilityHandler (v, juce::AccessibilityRole::slider, {}, Interfaces { std::make_unique<Value> (v) }) {}
    };
}

TimingView::TimingView (SpinelController& c)
    : controller (c)
{
    setTitle ("Timing");
    setHelp (controller.help ("timing"));
    setWantsKeyboardFocus (true);
    setOpaque (true);
}

std::unique_ptr<juce::AccessibilityHandler> TimingView::createAccessibilityHandler() { return std::make_unique<TimingAccessibility> (*this); }

juce::Rectangle<float> TimingView::ruler() const noexcept { return getLocalBounds().toFloat().removeFromTop (rulerHeight); }

juce::Rectangle<float> TimingView::leadLane() const noexcept
{
    auto area = getLocalBounds().toFloat().withTrimmedTop (rulerHeight + titleHeight).withTrimmedBottom (titleHeight);
    return area.withHeight (std::floor (area.getHeight() * 0.36f));
}

juce::Rectangle<float> TimingView::doubleLane() const noexcept
{
    auto area = getLocalBounds().toFloat().withTrimmedTop (rulerHeight + titleHeight).withTrimmedBottom (titleHeight);
    return area.withTop (area.getBottom() - std::floor (area.getHeight() * 0.36f));
}

float TimingView::xOf (double seconds) const noexcept { return static_cast<float> ((seconds - start) / length * getWidth()); }
double TimingView::timeAt (float x) const noexcept { return start + length * x / std::max (1, getWidth()); }

juce::Point<float> TimingView::handle (int point, bool ofLead) const noexcept
{
    const auto& p = controller.points()[static_cast<std::size_t> (point)];
    return ofLead ? juce::Point<float> (xOf (p.at.lead), leadLane().getBottom()) : juce::Point<float> (xOf (aligned ? p.heard : p.at.dbl), doubleLane().getY());
}

int TimingView::selectedPoint() const noexcept
{
    if (! chosen)
        return -1;
    const auto& points = controller.points();
    const auto near = [] (double a, double b) { return std::abs (a - b) < 1.0e-6; };
    // Moved or put back by an undo, a match keeps one of its sides.
    const auto find = [&] (auto&& fits) { const auto it = std::find_if (points.begin(), points.end(), fits); return it == points.end() ? -1 : static_cast<int> (it - points.begin()); };
    if (const auto exact = find ([&] (const ShownPoint& p) { return near (p.at.lead, chosen->lead) && near (p.at.dbl, chosen->dbl); }); exact >= 0)
        return exact;
    return find ([&] (const ShownPoint& p) { return near (p.at.lead, chosen->lead) || near (p.at.dbl, chosen->dbl); });
}

int TimingView::selectedSection() const noexcept
{
    if (! chosenSection)
        return -1;
    const auto& alone = controller.learned().edits.leftAlone;
    const auto it = std::find_if (alone.begin(), alone.end(), [this] (const auto& s) { return std::abs (s.from - chosenSection->from) < 1.0e-6 && std::abs (s.to - chosenSection->to) < 1.0e-6; });
    return it == alone.end() ? -1 : static_cast<int> (it - alone.begin());
}

void TimingView::fit()
{
    const auto& regions = controller.learned().regions;
    if (regions.empty())
        return setView (0.0, 10.0);
    const auto from = regions.front().startSeconds(), to = regions.back().endSeconds();
    const auto edge = 0.03 * (to - from) + 0.1;
    setView (from - edge, to - from + 2.0 * edge);
}

void TimingView::setAligned (bool on)
{
    if (aligned == on)
        return;
    aligned = on;
    hover = {};
    setMouseCursor (juce::MouseCursor::NormalCursor);
    repaint();
}

void TimingView::setView (double newStart, double newLength)
{
    newLength = std::clamp (newLength, shortestView, longestView);
    newStart = std::clamp (newStart, -0.1 * newLength, 1.0e6);
    if (juce::exactlyEqual (newStart, start) && juce::exactlyEqual (newLength, length))
        return;
    start = newStart;
    length = newLength;
    following = lastSeconds >= start && lastSeconds < start + length;
    repaint();
}

void TimingView::update()
{
    const auto hadNothing = ! fitted;
    if (controller.refresh() || hadNothing)
    {
        const auto any = ! controller.learned().regions.empty();
        if (any && hadNothing)
            fit();
        fitted = any;
        repaint();
    }

    if (const auto hint = hintFor (controller.getProcessor().getEngine().status()); hint != shownHint)
    {
        shownHint = hint;
        repaint();
    }

    if (const auto t = controller.plain (params::tightness); ! juce::exactlyEqual (t, shownTightness))
    {
        shownTightness = t;
        repaint();
    }

    const auto seconds = controller.getProcessor().getSongSeconds();
    followPlayhead (seconds);
    const auto x = seconds < 0.0 ? -10.0f : std::round (xOf (seconds));
    if (! juce::exactlyEqual (x, playheadX))
    {
        repaint (static_cast<int> (playheadX) - 1, 0, 3, getHeight());
        playheadX = x;
        repaint (static_cast<int> (playheadX) - 1, 0, 3, getHeight());
    }
}

void TimingView::followPlayhead (double seconds)
{
    lastSeconds = seconds;
    if (seconds < 0.0 || drag != Drag::none)
        return;
    // Whoever has moved the view elsewhere is left there until the playhead comes by.
    if (seconds >= start && seconds < start + length)
        following = true;
    else if (following)
        setView (seconds - 0.05 * length, length);
}

void TimingView::drawLane (juce::Graphics& g, juce::Rectangle<float> lane, Take take) const
{
    const auto& t = wb::theme::current();
    const auto clip = g.getClipBounds();
    const auto middle = lane.getCentreY(), half = lane.getHeight() * 0.5f - 1.0f;
    const auto lead = take == Take::lead || take == Take::outline;
    if (take != Take::outline)
    {
        g.setColour (t.zeroLine);
        g.fillRect (lane.withY (std::floor (middle)).withHeight (1.0f));
    }

    for (const auto& r : controller.learned().regions)
    {
        const auto count = static_cast<int> (r.frames.size());
        const auto levelAt = [&] (int k) { return lead ? static_cast<int> (r.leadLevels[static_cast<std::size_t> (k)]) : static_cast<int> (r.frames[static_cast<std::size_t> (k)].level); };
        int loudest = 0;
        for (int k = 0; k < count; ++k)
            loudest = std::max (loudest, levelAt (k));

        g.setColour (take == Take::outline ? t.text : t.signal);
        auto last = -1.0f;
        const auto from = std::max (clip.getX(), static_cast<int> (std::floor (xOf (r.startSeconds()))));
        const auto to = std::min (clip.getRight(), static_cast<int> (std::ceil (xOf (r.endSeconds()))));
        for (int x = from; x < to; ++x)
        {
            // The loudest frame under the pixel, or between two frames a straight line.
            const auto time = timeAt (static_cast<float> (x)), shift = take == Take::heard ? controller.sourceAt (time) - time : 0.0;
            const auto a = (time + shift - r.startSeconds()) * framesPerSecond, b = a + length / std::max (1, getWidth()) * framesPerSecond;
            auto level = 0.0f;
            if (b - a < 1.0)
            {
                const auto k = std::clamp (static_cast<int> (std::floor (a)), 0, count - 1), next = std::min (count - 1, k + 1);
                const auto f = static_cast<float> (std::clamp (a - std::floor (a), 0.0, 1.0));
                level = static_cast<float> (levelAt (k)) * (1.0f - f) + static_cast<float> (levelAt (next)) * f;
            }
            else
                for (int k = std::clamp (static_cast<int> (a), 0, count - 1); k <= std::clamp (static_cast<int> (b), 0, count - 1); ++k)
                    level = std::max (level, static_cast<float> (levelAt (k)));
            const auto height = std::clamp ((level - static_cast<float> (loudest) + loudestShown) / loudestShown, 0.0f, 1.0f);
            const auto h = std::max (0.5f, half * height * height);
            if (take == Take::outline)
            {
                // From the last height to this one, so a steep start stays one line.
                const auto near = last < 0.0f ? h : std::min (last, h), far = std::max (last, h), tall = std::max (1.0f, far - near);
                last = h;
                if (far < 1.0f)
                    continue;       // nothing but two lines through every pause
                g.fillRect (static_cast<float> (x), middle - near - tall, 1.0f, tall);
                g.fillRect (static_cast<float> (x), middle + near, 1.0f, tall);
            }
            else
                g.fillRect (static_cast<float> (x), middle - h, 1.0f, 2.0f * h);
        }
    }
}

void TimingView::paint (juce::Graphics& g)
{
    const auto& t = wb::theme::current();
    g.fillAll (t.canvas);
    const auto lead = leadLane(), dbl = doubleLane();
    const auto width = static_cast<float> (getWidth());

    // The song's time.
    auto stepSeconds = 0.1;
    for (const auto s : { 0.1, 0.5, 1.0, 5.0, 10.0, 30.0, 60.0, 300.0, 600.0 })
        if (s / length * getWidth() >= 64.0)
        {
            stepSeconds = s;
            break;
        }
    g.setFont (fonts->mono (wb::type::axis));
    for (auto k = static_cast<long> (std::floor (std::max (0.0, start) / stepSeconds)); k * stepSeconds < start + length; ++k)
    {
        const auto x = std::round (xOf (k * stepSeconds));
        g.setColour (t.grid);
        g.fillRect (x, rulerHeight, 1.0f, static_cast<float> (getHeight()) - rulerHeight);
        g.setColour (t.secondary);
        const auto label = stepSeconds < 1.0 ? SpinelController::timeText (k * stepSeconds) : SpinelController::timeText (k * stepSeconds).upToLastOccurrenceOf (".", false, false);
        if (x + 4.0f + wb::textWidth (g.getCurrentFont(), label) <= width)
            g.drawText (label, juce::Rectangle<float> (x + 4.0f, 0.0f, 60.0f, rulerHeight), juce::Justification::centredLeft, false);
    }

    // What is left alone, across the double.
    const auto drawSection = [&] (double from, double to, bool isSelected)
    {
        const auto area = juce::Rectangle<float>::leftTopRightBottom (xOf (from), dbl.getY(), xOf (to), dbl.getBottom());
        g.setColour (t.selectedTint);
        g.fillRect (area);
        g.setColour (isSelected ? t.accentText : t.zeroLine);
        g.drawRect (area, isSelected ? 1.5f : 1.0f);
    };
    const auto& alone = controller.learned().edits.leftAlone;
    const auto selected = selectedPoint(), section = selectedSection();
    for (int i = 0; i < static_cast<int> (alone.size()); ++i)
        drawSection (alone[static_cast<std::size_t> (i)].from, alone[static_cast<std::size_t> (i)].to, i == section);
    if (drag == Drag::section && moved)
        drawSection (std::min (dragTime, dragNow), std::max (dragTime, dragNow), true);

    drawLane (g, lead, Take::lead);
    drawLane (g, dbl, aligned ? Take::heard : Take::dbl);
    if (aligned)
        drawLane (g, dbl, Take::outline);

    g.setFont (fonts->sans (wb::type::label));
    g.setColour (t.secondary);
    g.drawText ("Lead", juce::Rectangle<float> (8.0f, rulerHeight, 200.0f, titleHeight), juce::Justification::centredLeft, false);
    g.drawText (aligned ? "This double as you hear it, the lead's outline over it" : "This double", juce::Rectangle<float> (8.0f, dbl.getBottom(), 340.0f, titleHeight), juce::Justification::centredLeft, false);
    // What the pointer is on or the keyboard has chosen, in words.
    if (const auto words = hover.point >= 0 ? textOf (hover.point) : selected >= 0 || section >= 0 ? selectionText() : juce::String(); words.isNotEmpty())
    {
        g.setColour (t.text);
        g.drawText (words, juce::Rectangle<float> (width - 328.0f, rulerHeight, 320.0f, titleHeight), juce::Justification::centredRight, false);
        g.setColour (t.secondary);
    }
    for (const auto& p : alone)
        if (xOf (p.to) - xOf (p.from) > 64.0f)
            g.drawText ("Left alone", juce::Rectangle<float>::leftTopRightBottom (xOf (p.from), dbl.getBottom(), xOf (p.to), dbl.getBottom() + titleHeight), juce::Justification::centred, false);

    if (controller.learned().regions.empty())
    {
        g.setFont (fonts->sans (wb::type::preset));
        g.setColour (t.text);
        g.drawText (shownHint, getLocalBounds(), juce::Justification::centred, true);
    }

    // The matches: in the accent where Tightness moves the word, quiet where it may stay as sung.
    const auto looseness = edit::allowedLooseness (controller.plain (params::tightness) / 100.0);
    const auto& points = controller.points();
    for (int i = 0; i < static_cast<int> (points.size()); ++i)
    {
        const auto a = handle (i, true), b = handle (i, false);
        if (std::max (a.x, b.x) < -10.0f || std::min (a.x, b.x) > width + 10.0f)
            continue;
        const auto& p = points[static_cast<std::size_t> (i)];
        const auto acts = ! p.alone && std::abs (p.at.late()) > looseness;
        const auto lit = i == selected || i == hover.point;
        const auto ink = acts || p.edited || lit ? t.accentText : t.secondary;
        g.setColour (ink.withMultipliedAlpha (p.alone ? 0.4f : 1.0f));
        const juce::Line<float> line (a.translated (0.0f, 3.0f), b.translated (0.0f, -3.0f));
        constexpr float dashes[] { 4.0f, 4.0f };
        if (p.toCheck())
            g.drawDashedLine (line, dashes, 2, lit ? 2.0f : 1.0f);
        else
            g.drawLine (line, lit ? 2.0f : 1.0f);
        for (const auto& c : { a, b })
        {
            const auto size = lit ? 9.0f : 6.0f;
            const auto dot = juce::Rectangle<float> (size, size).withCentre (c);
            if (p.edited)
            {
                // A square on its corner: moved by hand.
                juce::Path diamond;
                diamond.addRectangle (dot);
                g.fillPath (diamond, juce::AffineTransform::rotation (juce::MathConstants<float>::pi * 0.25f, c.x, c.y));
            }
            else if (p.toCheck())
                g.drawEllipse (dot.reduced (0.5f), 1.5f);
            else
                g.fillEllipse (dot);
        }
    }

    if (playheadX >= 0.0f)
    {
        g.setColour (t.text);
        g.fillRect (playheadX, rulerHeight, 1.0f, static_cast<float> (getHeight()) - rulerHeight);
    }
    if (hasKeyboardFocus (false))
        wb::draw::focusRing (g, getLocalBounds().toFloat().reduced (1.0f), 4.0f);
}

TimingView::Hit TimingView::pointNear (juce::Point<float> at) const
{
    Hit best;
    auto nearest = grabDistance;
    for (int i = 0; i < static_cast<int> (controller.points().size()); ++i)
        for (const auto lead : { true, false })
            if (const auto d = handle (i, lead).getDistanceFrom (at); d < nearest)
            {
                nearest = d;
                best = { i, lead };
            }
    return best;
}

int TimingView::sectionAt (double seconds) const
{
    const auto& alone = controller.learned().edits.leftAlone;
    for (int i = 0; i < static_cast<int> (alone.size()); ++i)
        if (seconds >= alone[static_cast<std::size_t> (i)].from && seconds <= alone[static_cast<std::size_t> (i)].to)
            return i;
    return -1;
}

void TimingView::select (int point, int newSection)
{
    chosen.reset();
    chosenSection.reset();
    if (point >= 0)
        chosen = controller.points()[static_cast<std::size_t> (point)].at;
    if (newSection >= 0)
        chosenSection = controller.learned().edits.leftAlone[static_cast<std::size_t> (newSection)];
    changed();
}

void TimingView::changed()
{
    if (auto* handler = getAccessibilityHandler())
        handler->notifyAccessibilityEvent (juce::AccessibilityEvent::valueChanged);
    repaint();
}

juce::String TimingView::textOf (int point) const
{
    if (point >= static_cast<int> (controller.points().size()))
        return {};
    const auto& p = controller.points()[static_cast<std::size_t> (point)];
    const auto ms = juce::roundToInt (1000.0 * p.at.late());
    return SpinelController::timeText (p.at.lead) + ", sung " + (ms == 0 ? juce::String ("in time") : juce::String (std::abs (ms)) + (ms > 0 ? " ms late" : " ms early"))
         + (p.edited ? ", set by hand" : p.toCheck() ? ", not sure" : "");
}

juce::String TimingView::selectionText() const
{
    if (const auto point = selectedPoint(); point >= 0)
        return textOf (point);
    if (selectedSection() >= 0)
        return "Left alone, " + SpinelController::timeText (chosenSection->from) + " to " + SpinelController::timeText (chosenSection->to);
    return juce::String (controller.points().size()) + " matches";
}

void TimingView::mouseMove (const juce::MouseEvent& e)
{
    const auto hit = pointNear (e.position);
    if (hit.point != hover.point || hit.lead != hover.lead)
    {
        hover = hit;
        setMouseCursor (hit.point >= 0 && ! aligned ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
        repaint();
    }
}

void TimingView::mouseExit (const juce::MouseEvent& e)
{
    Control::mouseExit (e);
    if (hover.point >= 0)
    {
        hover = {};
        repaint();
    }
}

void TimingView::mouseDown (const juce::MouseEvent& e)
{
    grabKeyboardFocus();
    controller.refresh();
    moved = false;
    drag = Drag::none;
    if (e.mods.isPopupMenu())
        return openMenu (e.position);

    dragTime = dragNow = timeAt (e.position.x);
    if (const auto hit = pointNear (e.position); hit.point >= 0)
    {
        select (hit.point);
        dragged = controller.points()[static_cast<std::size_t> (hit.point)];
        drag = aligned ? Drag::none : hit.lead ? Drag::leadEnd : Drag::doubleEnd;
    }
    else if (doubleLane().contains (e.position) && ! controller.learned().regions.empty())
    {
        select (-1, sectionAt (dragTime));
        drag = Drag::section;
    }
    else
    {
        select (-1);
        drag = Drag::scroll;
    }
}

void TimingView::mouseDrag (const juce::MouseEvent& e)
{
    if (drag == Drag::none || (! moved && e.getDistanceFromDragStart() < 3))
        return;
    moved = true;
    dragNow = timeAt (e.position.x);
    if (drag == Drag::scroll)
        return setView (start + dragTime - dragNow, length);
    if (drag == Drag::section)
        return repaint();

    auto to = dragged.at;
    (drag == Drag::leadEnd ? to.lead : to.dbl) += (dragNow - dragTime) * (e.mods.isShiftDown() ? 0.2 : 1.0);
    controller.refresh();
    auto move = controller.withMoved (dragged, to);
    controller.preview (std::move (move.edits));
    chosen = move.at;
    repaint();
}

void TimingView::mouseUp (const juce::MouseEvent&)
{
    const auto was = std::exchange (drag, Drag::none);
    if (! moved)
        return;
    if (was == Drag::leadEnd || was == Drag::doubleEnd)
        controller.commit ("Move point");
    else if (was == Drag::section && std::abs (dragNow - dragTime) >= shortestSection)
    {
        controller.apply (controller.withLeftAlone (dragTime, dragNow), "Leave alone");
        select (-1, sectionAt (0.5 * (dragTime + dragNow)));
    }
    repaint();
}

void TimingView::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (const auto hit = pointNear (e.position); hit.point >= 0)
    {
        select (hit.point);
        deleteSelected();
    }
    else if (ruler().contains (e.position))
        fit();
    else if (! aligned)
        addMatch (timeAt (e.position.x), downAt (e.position.y));
}

void TimingView::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    const auto sideways = std::abs (wheel.deltaX) > std::abs (wheel.deltaY) || e.mods.isShiftDown();
    if (sideways)
        return setView (start - length * 0.4 * (std::abs (wheel.deltaX) > std::abs (wheel.deltaY) ? wheel.deltaX : wheel.deltaY), length);
    const auto at = timeAt (e.position.x);
    const auto next = std::clamp (length * std::pow (2.0, -1.5 * wheel.deltaY), shortestView, longestView);
    setView (at - (at - start) * next / length, next);
}

void TimingView::mouseMagnify (const juce::MouseEvent& e, float scale)
{
    const auto at = timeAt (e.position.x);
    const auto next = std::clamp (length / std::max (0.1f, scale), shortestView, longestView);
    setView (at - (at - start) * next / length, next);
}

void TimingView::openMenu (juce::Point<float> at)
{
    juce::PopupMenu menu;
    const auto hit = pointNear (at);
    const auto here = doubleLane().contains (at) ? sectionAt (timeAt (at.x)) : -1;
    if (hit.point >= 0)
    {
        select (hit.point);
        menu.addItem (resetItem, "Back to what was learned", controller.points()[static_cast<std::size_t> (hit.point)].edited);
    }
    else if (here >= 0)
    {
        select (-1, here);
        menu.addItem (sectionItem, "Follow the lead here again");
    }
    const auto seconds = timeAt (at.x), down = downAt (at.y);
    if (hit.point < 0 && here < 0)
        menu.addItem (addItem, "Add a match here", ! aligned && controller.matchThrough (seconds, down).has_value());
    menu.addItem (checkItem, "Next match to check", controller.numToCheck() > 0);
    menu.addItem (fitItem, "Show everything");
    wb::addManualItem (menu, *this, getHelp());
    if (showMenu)
        showMenu (std::move (menu), [this, seconds, down] (int item)
        {
            if (item == resetItem || item == sectionItem)
                deleteSelected();
            else if (item == addItem)
                addMatch (seconds, down);
            else if (item == checkItem)
                selectNextToCheck();
            else if (item == fitItem)
                fit();
        });
}

void TimingView::deleteSelected()
{
    controller.refresh();
    if (const auto selected = selectedPoint(); selected >= 0)
    {
        if (const auto point = controller.points()[static_cast<std::size_t> (selected)]; point.edited)
            controller.apply (controller.withoutPoint (point), "Reset point");
    }
    else if (const auto section = selectedSection(); section >= 0)
    {
        controller.apply (controller.withoutLeftAlone (section), "Follow again");
        select (-1);
    }
    repaint();
}

void TimingView::bringIntoView()
{
    if (! chosen)
        return;
    const auto at = chosen->dbl;
    if (at < start || at > start + length)
        setView (at - 0.5 * length, length);
}

void TimingView::selectNextToCheck()
{
    const auto& points = controller.points();
    const auto count = static_cast<int> (points.size()), selected = selectedPoint();
    for (int k = 1; k <= count; ++k)
        if (const auto i = (selected + k) % count; points[static_cast<std::size_t> (i)].toCheck())
        {
            select (i);
            return bringIntoView();
        }
}

double TimingView::downAt (float y) const noexcept
{
    const auto top = leadLane().getBottom(), bottom = doubleLane().getY();
    return std::clamp (static_cast<double> ((y - top) / std::max (1.0f, bottom - top)), 0.0, 1.0);
}

void TimingView::addMatch (double seconds, double down)
{
    const auto at = controller.matchThrough (seconds, down);
    if (! at || controller.learned().edits.leavesAlone (at->dbl))
        return;
    // One this near would give way to the new one: that one is meant.
    auto nearest = -1;
    auto distance = learn::replacesWithin;
    const auto find = [&]
    {
        const auto& points = controller.points();
        for (int i = 0; i < static_cast<int> (points.size()); ++i)
            if (const auto d = std::min (std::abs (points[static_cast<std::size_t> (i)].at.lead - at->lead), std::abs (points[static_cast<std::size_t> (i)].at.dbl - at->dbl)); d < distance)
            {
                nearest = i;
                distance = d;
            }
    };
    find();
    if (nearest < 0)
    {
        controller.apply (controller.withAdded (*at), "Add match");
        find();
    }
    select (nearest);
    repaint();
}

void TimingView::nudge (double seconds)
{
    controller.refresh();
    const auto selected = selectedPoint();
    if (selected < 0)
        return;
    const auto point = controller.points()[static_cast<std::size_t> (selected)];
    auto move = controller.withMoved (point, { point.at.lead, point.at.dbl + seconds });
    controller.apply (std::move (move.edits), "Move point");
    chosen = move.at;
    changed();
}

bool TimingView::keyPressed (const juce::KeyPress& key)
{
    const auto code = key.getKeyCode();
    if (drag != Drag::none)
    {
        // The drag has the matches until it ends; an undo under it would take away what it holds.
        if (code == juce::KeyPress::escapeKey)
            endDrag();
        return true;
    }
    const auto count = static_cast<int> (controller.points().size()), selected = selectedPoint();
    if (key.getModifiers().isCommandDown() || key.getModifiers().isAltDown())
        return false;
    if (code == juce::KeyPress::leftKey || code == juce::KeyPress::rightKey)
    {
        if (count == 0)
            return true;
        const auto forward = code == juce::KeyPress::rightKey;
        select (selected < 0 ? (forward ? 0 : count - 1) : std::clamp (selected + (forward ? 1 : -1), 0, count - 1));
        bringIntoView();
        return true;
    }
    if (code == juce::KeyPress::upKey || code == juce::KeyPress::downKey)
    {
        nudge ((code == juce::KeyPress::upKey ? 1.0 : -1.0) * (key.getModifiers().isShiftDown() ? 0.001 : 0.005));
        return true;
    }
    if (code == juce::KeyPress::deleteKey || code == juce::KeyPress::backspaceKey)
    {
        deleteSelected();
        return true;
    }
    if (key.getTextCharacter() == '+' || key.getTextCharacter() == '-')
    {
        const auto next = std::clamp (length * (key.getTextCharacter() == '+' ? 0.7 : 1.0 / 0.7), shortestView, longestView);
        setView (start + 0.5 * (length - next), next);
        return true;
    }
    if (key.getTextCharacter() == 'n' || key.getTextCharacter() == 'N')
    {
        selectNextToCheck();
        return true;
    }
    if (key.getTextCharacter() == 'a' || key.getTextCharacter() == 'A')
    {
        // While it plays, the moment just heard; else the middle of the view.
        const auto now = controller.getProcessor().getSongSeconds();
        addMatch (now >= 0.0 ? now : start + 0.5 * length, 0.0);
        return true;
    }
    if (key.getTextCharacter() == 'v' || key.getTextCharacter() == 'V')
    {
        setAligned (! aligned);
        return true;
    }
    if (code == juce::KeyPress::homeKey)
    {
        fit();
        return true;
    }
    return false;
}

void TimingView::endDrag()
{
    if (moved && (drag == Drag::leadEnd || drag == Drag::doubleEnd))
    {
        controller.cancel();
        chosen = dragged.at;
    }
    drag = Drag::none;
    repaint();
}

} // namespace spinel::ui
