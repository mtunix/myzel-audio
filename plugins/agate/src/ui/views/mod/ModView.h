#pragma once

#include "ui/View.h"
#include "ui/views/mod/ModPanel.h"
#include "ui/views/mod/ModRow.h"

namespace agate::ui
{

/**
    The Mod view (src/ui/DESIGN.md, Mod; board 05): the matrix's slots as rows, an Add slot button under them, and in the
    right column its own panel with the envelopes and LFOs drawn. The slot in focus is the `modSlot` UI key; choosing a slot
    whose source, Via or target is an envelope or an LFO shows that one in the panel.
*/
class ModView final : public View, private mod::SlotRow::Host
{
public:
    explicit ModView (EditorModel&);
    ~ModView() override;

    ViewKind kind() const noexcept override { return ViewKind::mod; }
    void frame (double dt) override;
    void modelChanged (unsigned changes) override;

    juce::String zoomText() const override;
    juce::PopupMenu zoomMenu() override;
    juce::String zoomHelpId() const override { return "modSlotList"; }
    void zoomChosen (int itemId) override;

    juce::Component* ownPanel() noexcept override { return &panel; }
    juce::String modeSummary() const override;

    void paint (juce::Graphics&) override;
    void resized() override;

    /** The rows in matrix order, the slot in focus, the panel, Add slot (the self-test and the scenes). */
    int numRows() const noexcept { return (int) rows.size(); }
    mod::SlotRow& row (int i) noexcept { return *rows[(size_t) i]; }
    mod::SlotRow* rowFor (const juce::String& slotId) noexcept;
    juce::String selectedSlot() const;
    mod::ModPanel& getPanel() noexcept { return panel; }
    juce::Button& getAddButton() noexcept;
    juce::Viewport& getViewport() noexcept { return viewport; }

    void selectSlot (const juce::String& id) override;

private:
    class Content;
    class AddButton;

    void showActionMenu (juce::Component&, std::shared_ptr<mod::ActionMenu>) override;
    void syncRows();
    void layoutContent();
    void themeScrollBar();
    void scrollToSelected();
    juce::String summaryCounts() const;

    /** Scrolls in whole rows, so no row sits half under the column header. */
    struct RowViewport final : juce::Viewport
    {
        void visibleAreaChanged (const juce::Rectangle<int>&) override;
        int shownY = 0;
    };

    mod::ModPanel panel;
    RowViewport viewport;
    juce::Rectangle<int> matrixArea;    // where the viewport may go: it takes whole rows of it when the rows scroll
    std::unique_ptr<Content> content;
    std::unique_ptr<AddButton> addButton;
    std::vector<std::unique_ptr<mod::SlotRow>> rows;
    mod::Columns columns;
    juce::String shownSelection;
    std::uint64_t shownRevision = 0;
    juce::Rectangle<int> headerArea;
};

} // namespace agate::ui
