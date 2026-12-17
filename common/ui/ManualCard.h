#pragma once

#include "common/manual/Manual.h"
#include "common/ui/ManualSectionView.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <optional>

namespace myzel::ui
{

/**
    Where a grown help card goes (common/DESIGN.md, Manual, The card): at a fixed width, or the window's less 32 px;
    at most 60 % of the window tall; beside its control (above it, else below; or right of it, else left), inside
    the window and off the control. Where neither side holds the card whole, the roomier side that holds minHeight
    does, with the height it has (the content scrolls); where none holds minHeight, the roomier side at minHeight,
    moved into the window: the one case it overlaps the control.
*/
namespace cardPlacement
{
    inline constexpr int margin = 16, gap = 8;
    inline constexpr int edge = 24;     // a display the card may cover: it keeps clear of its top edge

    enum class Axis
    {
        vertical,    // above the control, else below (the workbench)
        horizontal   // right of the control, else left (the family's panels)
    };

    int widthFor (int preferred, int windowWidth);
    int maxHeightFor (int windowHeight);
    juce::Rectangle<int> place (juce::Rectangle<int> window, juce::Rectangle<int> control, int width, int height,
                                int minHeight, Axis);
}

/** A key's name drawn as a keycap (F1): a rounded box, its edge, the name centred. Width for its text: keycapWidth. */
void drawKeycap (juce::Graphics&, juce::Rectangle<float>, const juce::String& key, const juce::Font&, juce::Colour fill,
                 juce::Colour edge, juce::Colour ink, float height = 15.0f);
float keycapWidth (const juce::Font&, const juce::String& key, float height = 15.0f);

/**
    The grown help card (#65): a control's name, value and sentence; under a hairline "From the manual", the
    section's heading and the section itself (ManualSectionView), the current choice's row marked; a footer with the
    map's See also links, which swap the section, and Full manual ↗ with its F1 keycap. Where the window is too low,
    the sentence goes first, then the section (compact: the name, the value and the footer). Kit-neutral: each kit
    gives its Look (workbench::manualCardLook; the family's Tip look for #75), and may draw its own header
    (headerHeight, paintHeader). ManualHelp places it, opens and closes it.
*/
class ManualCard : public juce::Component
{
public:
    struct Look
    {
        ManualLook section;
        juce::Colour fill, edge, title, text, dim, link, hairline, focus, hover;
        juce::Colour keycapFill, keycapEdge, keycapText;
        juce::Font titleFont { juce::FontOptions {} }, tagFont { juce::FontOptions {} };
        juce::Font textFont { juce::FontOptions {} };
        juce::Font labelFont { juce::FontOptions {} }, headingFont { juce::FontOptions {} };
        juce::Font linkFont { juce::FontOptions {} }, keycapFont { juce::FontOptions {} };
        float corner = 8.0f;
        int padX = 14, padY = 12;

        // Line pitches, and the labels as the kit writes them (the workbench's capitals; the Tip's own case).
        int titleLine = 18, fromLine = 16, footerLine = 20, closeSize = 18;
        float keycapHeight = 15.0f;
        juce::String fromLabel { "FROM THE MANUAL" }, seeAlsoLabel { "SEE ALSO" };

        /** Every text and mark the card draws around the section (the section's own: section.contrastPairs()). */
        std::vector<ManualLook::ContrastPair> contrastPairs() const;
    };

    struct Content
    {
        juce::String title, tag, text;  // the control's name, its value now, its sentence
        manual::ManualLink link;
    };

    explicit ManualCard (Look);
    ~ManualCard() override;

    void setLook (Look);
    const Look& getLook() const noexcept { return look; }

    /** Shows the control's own link; false, and nothing changes, when the manual lacks its section or row. */
    bool setContent (Content);
    const Content& getContent() const noexcept { return content; }

    /** The control's value changed while the card is open: the tag, and the section's marked row, follow it. */
    void setTag (const juce::String&);

    /** Shows another section (a See also link); the control's own section is offered back the same way. */
    bool showSection (const std::string& anchor);
    const std::string& shownAnchor() const noexcept { return anchor; }
    const juce::String& shownHeading() const noexcept { return heading; }
    bool showsRow() const noexcept { return rowShown; }

    /** The card's height at this width, laid out to fit in maxHeight where it can (the section scrolls). */
    int heightFor (int width, int maxHeight);

    /** The lowest card that still shows its section (two lines, no sentence), and the lowest at all (compact). */
    int minimumHeight (int width) const;
    int compactHeight (int width) const;

    /** Sizes the card: the section view takes what the header and the footer leave. */
    void setCardBounds (juce::Rectangle<int>);

    ManualSectionView& getSectionView() noexcept { return section; }
    std::vector<juce::Button*> getSeeAlsoLinks();
    juce::Button& getFullManualLink();
    juce::Button& getCloseButton();
    bool showsSentence() const noexcept { return shown == Shown::full; }
    bool showsSection() const noexcept { return shown != Shown::compact; }

    /** The shown section online (PluginManual::url) through openUrl. */
    void openFullManual();
    juce::String fullManualUrl() const;

    /** Opens a link in the browser; set by a test to record it instead. */
    std::function<void (const juce::String& url)> openUrl;
    std::function<void()> onClose;
    std::function<void()> onSizeChanged;    // a See also link swapped the section: the owner places the card again

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

protected:
    /** The header over the hairline: the control's name with its value, and its sentence (left out in a window too
        low for it). A kit may draw its own. */
    virtual int headerHeight (int width, bool withSentence) const;
    virtual void paintHeader (juce::Graphics&, juce::Rectangle<int> area, bool withSentence) const;
    juce::TextLayout sentenceLayout (float width) const;

private:
    class Link;
    enum class Shown
    {
        full,
        noSentence,
        compact
    };
    struct Areas
    {
        juce::Rectangle<int> header, from, section, footer;
    };

    void rebuildLinks();
    int fixedHeight (int width, Shown) const;
    int footerHeight (int width) const;
    void layOutFooter (juce::Rectangle<int> area);
    Areas areasFor (juce::Rectangle<int> inner) const;
    void showLevel (Shown);
    int innerWidth (int width) const { return width - 2 * look.padX; }

    Look look;
    Content content;
    std::string anchor;
    juce::String heading;
    bool rowShown = false;
    Shown shown = Shown::full;
    ManualSectionView section;
    std::vector<std::unique_ptr<Link>> seeAlso;
    std::unique_ptr<Link> fullManual, close;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ManualCard)
};

/**
    The behaviour around a ManualCard in an editor (common/DESIGN.md, Manual, The card), for either kit: it follows
    the help under the pointer and in keyboard focus; F1 grows that help into the card and F1 again opens the full
    manual; Escape, the card's × or a press anywhere else closes it, and the press still reaches what it landed on
    (a drag turns the knob); the pointer leaving does not. It listens to every press in the editor and to the keys
    of the window around it, so F1 works with nothing in focus, where the host passes the key on. While it is open,
    the pointer resting on another control with help for the follow delay moves the card there, or closes it where
    that control has no entry; passing over a control moves nothing.
*/
class ManualHelp final : private juce::MouseListener,
                         private juce::KeyListener,
                         private juce::ComponentListener,
                         private juce::Timer
{
public:
    struct Topic
    {
        juce::String id, title, text;
    };

    ManualHelp (juce::Component& editor, ManualCard&, int cardWidth,
                cardPlacement::Axis = cardPlacement::Axis::vertical);
    ~ManualHelp() override;

    /** The help under the pointer or in focus; under the pointer while the card is open, another control's starts
        the follow delay. */
    void shown (const juce::Component* source, const Topic&, bool fromFocus);
    void hidden (const juce::Component* source, bool fromFocus);

    /** The pointer left this control, though its help lingers (the workbench's status line): it no longer waits to
        take the card. */
    void cancelFollow (const juce::Component* source);

    /** How long the pointer rests on another control before the open card follows it (the kit's tip delay). */
    void setFollowDelay (int milliseconds) noexcept { followDelayMs = milliseconds; }
    int getFollowDelay() const noexcept { return followDelayMs; }

    /** Whether a control waits to take the card; finishFollow() ends the wait now, as the timer would (tests). */
    bool isFollowPending() const noexcept { return following != nullptr; }
    void finishFollow();

    /** The map's entry for a control's ID in this binary's manual, if any. */
    static std::optional<manual::ManualLink> linkFor (const juce::String& id);

    /** Grows this help into the card; false when its ID has no entry. From the keyboard, the card takes the focus
        and gives it back when it closes. */
    bool open (const juce::Component* source, const Topic&, bool fromKeyboard);

    /** F1: the help under the pointer, else the one in keyboard focus. */
    bool openCurrent();
    bool hasCurrent() const;

    void close();
    bool isOpen() const noexcept { return card.isVisible(); }
    const juce::Component* source() const noexcept { return opened.getComponent(); }

    /** F1 (grow, or open the full manual while open) and Escape (close), unmodified; true when the key was used. */
    bool handleKey (const juce::KeyPress&);

    /** A press anywhere in the editor: one outside the card closes it and goes on to its target. */
    void pointerPressed (const juce::Component& target);

    /** Places the card again from its control's bounds now (a resize, a rescale, a swapped section); closes it
        when the control is gone or hidden. */
    void place();

    /** The value tag again, while open (the editor's frame clock): the card follows the control. */
    void refreshValue();

    /** The value tag for a control's help (its read-out, its choice); empty for none. */
    std::function<juce::String (const juce::Component* source, const Topic&)> valueOf;

    /** Called as a help is about to grow into the card, before its link is looked up: the kit may bring the topic up
        to date (the family's Tip card reads the control's tip as it is now, whichever path delivered F1). */
    std::function<void (const juce::Component* source, Topic&)> onOpening;

    /** Opt-in (the workbench's displays): the card may cover this part's body, off the pointer's spot or, from the
        keyboard, its top edge, where nothing outside it holds a card with its section. Unset: never. */
    std::function<bool (const juce::Component& source)> mayCover;

    std::function<void (bool isOpen)> onOpenChanged;

    /** Off: no key and no call opens the card (an editor without one, Calcite Tap's). */
    void setEnabled (bool e)
    {
        enabled = e;
        if (! e)
            close();
    }
    bool isEnabled() const noexcept { return enabled; }

    /** Whether the card covers its control now (the cover above, or the last resort in a tiny window). */
    bool coversControl() const;

private:
    void mouseDown (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&, juce::Component*) override;
    void timerCallback() override;
    void follow();
    void componentParentHierarchyChanged (juce::Component&) override;
    void componentMovedOrResized (juce::Component&, bool wasMoved, bool wasResized) override;
    void listenToWindow();
    bool sourceShown() const;
    juce::Rectangle<int> controlArea() const;

    juce::Component& editor;
    ManualCard& card;
    const int width;
    const cardPlacement::Axis axis;
    juce::Component::SafePointer<juce::Component> hoverSource, focusSource, opened, window;
    Topic hoverTopic, focusTopic, openedTopic, followingTopic;
    juce::Component::SafePointer<juce::Component> following;
    int followDelayMs = 900;
    std::optional<juce::Rectangle<int>> pointerSpot;  // in the control's coordinates, where it was opened by pointer
    bool enabled = true;
};

} // namespace myzel::ui
