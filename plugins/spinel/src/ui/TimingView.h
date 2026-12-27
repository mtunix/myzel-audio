#pragma once

#include "common/ui/workbench/Widgets.h"
#include "ui/SpinelController.h"

namespace spinel::ui
{

/**
    The double's display (DESIGN.md, Timing): the lead's level above, the double's below, over the song's
    time, a line from each match to its partner. Points are dragged on either side; a drag across the
    double's lane chooses a part to leave alone. Everything also works from the keyboard. Aligned, the double is
    drawn where it is heard, for looking: points are then chosen and nudged, not dragged.
*/
class TimingView final : public wb::Control
{
public:
    explicit TimingView (SpinelController&);

    void update() override;
    /** Shows everything learned, or the song's first seconds. */
    void fit();
    void setAligned (bool);
    /** Too many matches to a pixel to draw or grab: their lateness is drawn as a curve. */
    bool isDense() const noexcept { return getWidth() / length < 40.0; }
    void zoom (double factor);
    void step (bool forward);
    void keepSelected();
    void removeSelected();
    void toggleAlone();
    void checkNext() { selectNextToCheck(); }
    const std::optional<edit::Protected>& chosenSpan() const noexcept { return span; }
    void setSpan (double from, double to);
    bool isAligned() const noexcept { return aligned; }
    bool isDragging() const noexcept { return drag != Drag::none; }

    void paint (juce::Graphics&) override;
    void resized() override { repaint(); }
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseMagnify (const juce::MouseEvent&, float) override;
    bool keyPressed (const juce::KeyPress&) override;
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

    std::function<void (juce::PopupMenu, std::function<void (int)>)> showMenu;

    // For the editor's words and the self-test.
    int selectedPoint() const noexcept;
    int selectedSection() const noexcept;
    juce::String selectionText() const;
    double viewStart() const noexcept { return start; }
    double viewLength() const noexcept { return length; }
    float xOf (double seconds) const noexcept;
    double timeAt (float x) const noexcept;
    juce::Rectangle<float> leadLane() const noexcept;
    juce::Rectangle<float> doubleLane() const noexcept;
    juce::Rectangle<float> ruler() const noexcept;
    juce::Point<float> handle (int point, bool ofLead) const noexcept;

    static constexpr float rulerHeight = 18.0f, titleHeight = 16.0f, overviewHeight = 16.0f;
    static constexpr double shortestView = 0.25, longestView = 3600.0;

private:
    enum class Drag { none, leadEnd, doubleEnd, section, scroll, overview };
    struct Hit { int point = -1; bool lead = false; };

    Hit pointNear (juce::Point<float>) const;
    int sectionAt (double seconds) const;
    juce::String textOf (int point) const;
    void setView (double newStart, double newLength);
    void select (int point, int newSection = -1);
    void changed();
    void endDrag();
    /** What a lane shows: a take as recorded, the double as heard, or the lead's outline over that. */
    enum class Take { lead, dbl, heard, outline };
    void drawLane (juce::Graphics&, juce::Rectangle<float>, Take) const;
    void drawLateness (juce::Graphics&) const;
    void drawOverview (juce::Graphics&) const;
    void drawLegend (juce::Graphics&) const;
    void drawHearing (juce::Graphics&) const;
    void drawChanged (juce::Graphics&) const;
    juce::Rectangle<float> overview() const noexcept;
    std::pair<double, double> songSpan() const;
    void openMenu (juce::Point<float>);
    void deleteSelected();
    void nudge (double seconds);
    /** Grows or shrinks the chosen part by one match. */
    void extendSpan (bool forward);
    float overviewX (double seconds) const;
    void selectNextToCheck();
    /** Adds a match on the line through a spot, or chooses the one already there. */
    void addMatch (double seconds, double down);
    double downAt (float y) const noexcept;
    void followPlayhead (double seconds);
    void bringIntoView();

    SpinelController& controller;
    double start = 0.0, length = 10.0;
    bool fitted = false;
    // By what they are, not by index: the lists change with every edit, undo and Learn.
    std::optional<match::Point> chosen;
    std::optional<edit::Protected> chosenSection, span;
    double spanAnchor = 0.0, spanHead = 0.0;    // the chosen part's edge that stands and the one the keys move
    std::shared_ptr<const Engine::Hearing> hearing;
    Hit hover;
    Drag drag = Drag::none;
    ShownPoint dragged;
    double dragTime = 0.0, dragNow = 0.0;
    float playheadX = -1.0f, overviewPlayheadX = -1.0f;
    bool wentCloser = false;    // the click before did: the double-click it became adds nothing
    double lastSeconds = -1.0;
    bool following = false;     // the playhead has been in the view since the user last moved it
    bool aligned = false;
    float shownTightness = -1.0f;
    bool moved = false;
    juce::String shownHint;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TimingView)
};

} // namespace spinel::ui
