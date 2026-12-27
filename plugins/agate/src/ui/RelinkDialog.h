#pragma once

#include "common/ui/FocusReturn.h"
#include "common/ui/workbench/Widgets.h"
#include "formats/Relink.h"
#include "ui/EditorModel.h"

#include <memory>
#include <vector>

namespace agate::ui
{

/**
    Relink (src/ui/DESIGN.md, Relink; PLAN.md, Formats, Missing samples): a card over the editor in the kit Dialog's look
    that lists the folders to search (the ones relink remembered, the instrument's own), searches them on the relink
    job's thread with its progress on the primary button and Stop to cancel, fixes every zone of every sample found as
    one undo step, and lists the *changed* files the search offers, each taken only on Use. Opened from wherever a
    missing sample shows: the status line's count, the Map's and the zone list's menus, Wave's note.
*/
class RelinkDialog final : public juce::Component
{
public:
    explicit RelinkDialog (EditorModel&);
    ~RelinkDialog() override;

    enum class Phase { choose, searching, done };

    /** Shows the card with the folders to search; a search still running keeps going. */
    void open();
    void close();
    bool isOpen() const noexcept { return isVisible(); }

    /** The folders to search; addFolder is what the folder chooser's answer does. */
    const juce::Array<juce::File>& folders() const noexcept { return searchFolders; }
    void addFolder (const juce::File&);
    void removeFolder (int index);

    /** Search: runs the relink operation on the folders; Stop cancels it (nothing changes). */
    void search();
    void stop();
    void useOffer (int index);

    /** The frame clock: the search's progress and its end. */
    void frame();

    Phase phase() const noexcept { return state; }
    juce::String messageText() const;
    const juce::String& primaryText() const noexcept { return primaryLabel; }
    const formats::relink::Outcome& outcome() const noexcept { return result; }
    juce::Button& getPrimary() noexcept { return primary; }
    juce::Button& getAddFolder() noexcept { return addButton; }
    juce::Button& getClose() noexcept { return closeButton; }

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;

    static constexpr int maxFolderRows = 4, maxOfferRows = 4;

private:
    struct Counts
    {
        int missing = 0, changed = 0;
    };
    Counts counts() const;
    juce::Rectangle<int> card() const;
    juce::TextLayout messageLayout (float width) const;
    void chooseFolder();
    void finished (const formats::relink::Outcome&);
    void refresh();

    EditorModel& model;
    juce::SharedResourcePointer<myzel::workbench::Fonts> fonts;

    Phase state = Phase::choose;
    juce::Array<juce::File> searchFolders;
    std::shared_ptr<formats::relink::Progress> progress;
    std::weak_ptr<build::Operation> running;
    formats::relink::Outcome result;
    std::vector<bool> used;
    myzel::ui::FocusReturn focus;
    std::shared_ptr<RelinkDialog*> alive;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::String shownMessage, primaryLabel;

    myzel::workbench::FilledButton primary { "Search" };
    myzel::workbench::ToolButton addButton { "Add folder", myzel::workbench::Icon::none, "Add folder..." };
    myzel::workbench::ToolButton closeButton { "Close", myzel::workbench::Icon::none, "Close" };
    std::vector<std::unique_ptr<myzel::workbench::ToolButton>> removeButtons, useButtons;
    juce::Rectangle<int> messageArea, foldersArea, offersArea;
};

} // namespace agate::ui
