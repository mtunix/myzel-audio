#pragma once

#include "ui/EditorModel.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace agate::ui
{

/** The display's views (the toolbar's tabs) and the sidebar beside them; each is one builder's folder under views/. */
enum class ViewKind
{
    quick,
    map,
    wave,
    mod,
    sidebar
};

/**
    What the editor asks of a view (src/ui/DESIGN.md, Views): a component the editor places in the display (the sidebar
    in the right column), sharing the EditorModel with every other part. The editor owns every view for its lifetime and
    shows one tab at a time; a hidden view gets no frames.

    - Bounds: the editor sets them (setBounds), the view lays itself out in resized().
    - frame (dt): once per frame of the editor's frame clock while shown, after the model's tick; compare, then
      repaint only what changed (common/DESIGN.md, Workbench, Rendering).
    - modelChanged (changes): the model's coalesced changes (EditorModel::Change bits), once per frame at most, while
      shown; and allChanged when the view is shown again, since it heard nothing while hidden.
    - The selection and the scope: read and set them on the model (selectZones, setScope), never keep a copy that
      outlives a frame.
    - Focus: the view is a focus container the editor places after the toolbar in Tab order; its children's own
      order (explicit focus orders, else their places) is the view's to set.
*/
class View : public juce::Component
{
public:
    explicit View (EditorModel& m) : model (m) {}
    ~View() override = default;

    virtual ViewKind kind() const noexcept = 0;

    virtual void frame (double /*dt*/) {}
    virtual void modelChanged (unsigned /*changes*/) {}

    /** The toolbar's zoom button for this view: its text ("C1 – C7", "0 – 6 s"); empty hides the button. */
    virtual juce::String zoomText() const { return {}; }

    /** The zoom button's menu, and what its item IDs (1 and up) do. */
    virtual juce::PopupMenu zoomMenu() { return {}; }
    virtual void zoomChosen (int /*itemId*/) {}

    /** The zoom button's help ID, where the button means something else in this view (Mod's slot list). */
    virtual juce::String zoomHelpId() const { return "zoom"; }

    /** Whether the toolbar's Snap applies here (dimmed, still editable, where it does not). */
    virtual bool usesSnap() const { return false; }

    /** The keyboard strip under the view, and its keys (the strip widens them to whole octaves); none: an empty range.
        A view that aligns with the strip lays its key columns out with KeyboardStrip::Geometry over its width less
        keyboardInset(), from that inset, so a key and its column share their x. */
    virtual juce::Range<int> keyboardKeys() const { return { 0, -1 }; }

    /** The strip starts this far from the view's left edge (the Map's velocity axis, 40 in the mock); the editor leaves
        the strip's row there blank in the display's colour. */
    virtual int keyboardInset() const { return 0; }

    /** A panel of the view's own in the right column instead of the sidebar (Wave's zone inspector, Mod's envelope
        editor), and its width; none: the sidebar shows there. The sidebar toggle shows and hides either. */
    virtual juce::Component* ownPanel() noexcept { return nullptr; }
    virtual int ownPanelWidth (int displayWidth) const { return juce::jlimit (280, 460, displayWidth * 3 / 8); }

    /** The status line's right side while this view shows; empty: the controller's summary (quality, voices,
        underruns, missing samples). */
    virtual juce::String modeSummary() const { return {}; }

protected:
    EditorModel& model;
};

/** Makes the view of a kind (views/ViewFactory.cpp: one line per view, its class from its own folder). */
std::unique_ptr<View> makeView (ViewKind, EditorModel&);

} // namespace agate::ui
