#pragma once

#include "common/testing/UiTestKit.h"
#include "ui/HaliteEditor.h"

#include <map>

/** What the self-test's files share: frames of the editor, a pointer by hand, pictures compared. */
namespace halite::selftest
{

using namespace myzel::testing;

inline void frames (HaliteEditor& editor, int n)
{
    static double t = 0.0;
    for (int i = 0; i < n; ++i)
        editor.animateFrame (t += 1.0 / 60.0);
}

inline void pump (int ms)
{
    juce::MessageManager::getInstance()->runDispatchLoopUntil (ms);
}

inline bool near (float a, float b, float tolerance = 0.002f) { return std::abs (a - b) <= tolerance; }

/** A mouse event whose drag started at `start` (the kit's makeEvent starts every event where it is). */
inline juce::MouseEvent dragEvent (juce::Component& c, juce::Point<float> start, juce::Point<float> pos, juce::ModifierKeys mods, bool dragged)
{
    const auto now = juce::Time::getCurrentTime();
    return { juce::Desktop::getInstance().getMainMouseSource(), pos, mods, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
             &c, &c, now, start, now, 1, dragged };
}

inline void dragBy (juce::Component& c, juce::Point<float> delta, juce::ModifierKeys mods = {})
{
    const auto from = c.getLocalBounds().toFloat().getCentre();
    c.mouseDown (dragEvent (c, from, from, mods, false));
    for (int i = 1; i <= 4; ++i)
        c.mouseDrag (dragEvent (c, from, from + delta * ((float) i / 4.0f), mods, true));
    c.mouseUp (dragEvent (c, from, from + delta, mods, true));
}

inline void wheel (juce::Component& c, float deltaY, juce::ModifierKeys mods = {})
{
    juce::MouseWheelDetails w {};
    w.deltaY = deltaY;
    c.mouseWheelMove (makeEvent (c, c.getLocalBounds().toFloat().getCentre(), mods), w);
}

inline void click (juce::Button& b)
{
    b.triggerClick();
    pump (20);
}

/** A drag from one point to another in four steps, as one press. */
inline void dragFromTo (juce::Component& c, juce::Point<float> from, juce::Point<float> to, juce::ModifierKeys mods = {})
{
    c.mouseDown (dragEvent (c, from, from, mods, false));
    for (int i = 1; i <= 4; ++i)
        c.mouseDrag (dragEvent (c, from, from + (to - from) * ((float) i / 4.0f), mods, true));
    c.mouseUp (dragEvent (c, from, to, mods, true));
}

inline void clickAt (juce::Component& c, juce::Point<float> at)
{
    c.mouseDown (dragEvent (c, at, at, {}, false));
    c.mouseUp (dragEvent (c, at, at, {}, false));
}

inline juce::Image snapshotOf (juce::Component& c)
{
    return c.createComponentSnapshot (c.getLocalBounds(), true, 1.0f);
}

/** Pixels whose channels differ by more than `tolerance` levels. */
inline int pixelsApart (const juce::Image& a, const juce::Image& b, int tolerance = 2)
{
    if (a.getBounds() != b.getBounds())
        return a.getWidth() * a.getHeight() + 1;

    auto apart = 0;
    for (int y = 0; y < a.getHeight(); ++y)
        for (int x = 0; x < a.getWidth(); ++x)
        {
            const auto p = a.getPixelAt (x, y), q = b.getPixelAt (x, y);
            if (std::abs (p.getRed() - q.getRed()) > tolerance || std::abs (p.getGreen() - q.getGreen()) > tolerance
                || std::abs (p.getBlue() - q.getBlue()) > tolerance || std::abs (p.getAlpha() - q.getAlpha()) > tolerance)
                ++apart;
        }
    return apart;
}

/**
    A part repainted only where the frame clock asked, frame after frame, as JUCE's Linux window does (each asked
    rectangle's physical pixels cleared, then painted under a clip of them), against the same part painted whole at
    the end. The part sits a point in from the image's corner, on a half pixel at 150 %, as a part of the editor can.
    Returns the pixels apart (exactly, or by more than `tolerance` levels) and the share of the part the frames asked for.
*/
template <typename Part>
std::pair<int, double> repaintedWhereAsked (Part& part, int n, const std::function<void()>& frame, float scale, int tolerance = 0)
{
    const auto bounds = part.getLocalBounds();
    const auto toImage = juce::AffineTransform::translation (1.0f, 1.0f).scaled (scale);
    juce::Image shown (juce::Image::ARGB, juce::roundToInt ((float) (bounds.getWidth() + 2) * scale),
                       juce::roundToInt ((float) (bounds.getHeight() + 2) * scale), true);

    auto paint = [&] (juce::Image& into, const juce::RectangleList<int>& area)
    {
        juce::RectangleList<int> pixels;
        for (const auto& r : area)
            pixels.add (r.toFloat().transformedBy (toImage).getSmallestIntegerContainer());
        for (const auto& r : pixels)
            into.clear (r);
        juce::Graphics g (into);
        g.reduceClipRegion (pixels);
        g.addTransform (toImage);
        part.paintEntireComponent (g, true);
    };

    // Twice whole first: a paint that builds a part's cached layers is followed by a whole repaint.
    for (int i = 0; i < 2; ++i)
    {
        frame();
        part.takeAskedArea();
        paint (shown, bounds);
    }

    auto asked = 0.0;
    for (int i = 0; i < n; ++i)
    {
        frame();
        const auto area = part.takeAskedArea();
        for (const auto& r : area)
            asked += (double) r.getWidth() * r.getHeight();
        paint (shown, area);
    }

    juce::Image whole (juce::Image::ARGB, shown.getWidth(), shown.getHeight(), true);
    paint (whole, bounds);
    return { pixelsApart (shown, whole, tolerance), asked / ((double) n * bounds.getWidth() * bounds.getHeight()) };
}

/** Collects pass or fail per invariant over many cases, and prints one line per invariant. */
struct Invariants
{
    struct Result
    {
        int cases = 0, failed = 0;
        juce::String first;
    };

    void expect (const char* what, bool ok, const juce::String& where)
    {
        auto& r = results[what];
        ++r.cases;
        if (! ok && r.failed++ == 0)
            r.first = where;
    }

    void report()
    {
        for (const auto& [what, r] : results)
        {
            const auto line = what + juce::String (" (") + juce::String (r.cases) + " cases"
                            + (r.failed > 0 ? ", " + juce::String (r.failed) + " failed, first: " + r.first : juce::String()) + ")";
            check (r.failed == 0, line.toRawUTF8());
        }
    }

    std::map<juce::String, Result> results;
};

inline std::vector<juce::Component*> directChildren (juce::Component& c)
{
    std::vector<juce::Component*> v;
    for (auto* child : c.getChildren())
        if (child->isVisible() && ! child->getBounds().isEmpty())
            v.push_back (child);
    return v;
}

inline bool overlaps (juce::Rectangle<int> a, juce::Rectangle<int> b)
{
    return a.getIntersection (b).getWidth() > 0 && a.getIntersection (b).getHeight() > 0;
}

inline void checkPart (Invariants& inv, const char* what, juce::Component& part, const juce::String& where)
{
    const auto local = part.getLocalBounds();
    const auto kids = directChildren (part);
    auto inside = true, apart = true;
    juce::String detail;

    for (size_t i = 0; i < kids.size(); ++i)
    {
        if (! local.contains (kids[i]->getBounds()))
        {
            inside = false;
            detail = kids[i]->getTitle() + " " + kids[i]->getBounds().toString();
        }

        for (size_t j = i + 1; j < kids.size(); ++j)
            if (overlaps (kids[i]->getBounds(), kids[j]->getBounds()))
            {
                apart = false;
                detail = kids[i]->getTitle() + " / " + kids[j]->getTitle();
            }
    }

    inv.expect ((juce::String (what) + ": every control inside, none overlapping").toRawUTF8(), inside && apart, where + " " + detail);
}

} // namespace halite::selftest
