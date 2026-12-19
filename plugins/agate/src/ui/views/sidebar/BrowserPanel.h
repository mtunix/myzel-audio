#pragma once

#include "common/ui/workbench/Dialog.h"
#include "plugin/Browser.h"
#include "ui/DisabledCover.h"
#include "ui/EditorModel.h"
#include "ui/views/sidebar/SidebarList.h"
#include "ui/views/sidebar/SidebarParts.h"
#include "ui/views/wave/WavePeaks.h"

#include <set>

namespace agate::ui
{

/**
    The sidebar's Browser mode (src/ui/DESIGN.md, Sidebar; PLAN.md, Browser), on M3's back end (`Browser`): places,
    search, the path, the file list tagged by type with the dots of files the instrument uses, the info line, the
    preview strip, Load, Add to the selected group and Send to a drop target. Listing, header reads, analysis and the
    preview's reads run on the back end's threads; the panel takes their results once per frame and draws only the rows
    on screen. Made the first time the sidebar shows the browser.
*/
class BrowserPanel final : public juce::Component,
                           private Browser::Listener,
                           private juce::Timer
{
public:
    explicit BrowserPanel (EditorModel&);
    ~BrowserPanel() override;

    void modelChanged (unsigned changes);
    void frame();

    std::function<void (juce::Component&, juce::PopupMenu, std::function<void (int)>)> showMenu;
    std::function<void (myzel::workbench::Dialog::Options)> openDialog;

    /** Where the list comes from. */
    enum class Source { folder, search, recent };

    void openFolder (const juce::File&);
    void showRecent();
    void setSearch (const juce::String& text);      // as typed, at once (the field waits 200 ms after a key)
    void addPlace();

    /** The rows as the list shows them, and the selection by path (the focus first). */
    const std::vector<formats::browser::Entry>& rows() const;
    std::vector<juce::File> selectedFiles() const;
    void selectRows (const std::vector<int>& rows);
    int cursorRow() const;

    /** What the buttons and keys do. */
    void activate (int row);                        // Return, a double-click: open, load or add
    void addToGroup();
    void sendTo (build::DropTarget);
    void togglePreview();

    juce::PopupMenu sendMenu();
    juce::PopupMenu placeMenu (int placeRow);

    /** The texts as shown (the self-test). */
    juce::String infoText() const;
    juce::String sendText() const;
    juce::String pathText() const;
    juce::String previewText() const;

    /** The preview strip's file (the one previewing, else the one audio file selected) and whether its waveform shows
        there now; the levels come from the Wave view's peak cache, read off the message thread. */
    juce::File previewWaveFile() const;
    bool showsPreviewWave();
    juce::String summary() const;                   // "Previewing x · −12 dB · outside the polyphony", or empty

    RowList& getFiles() noexcept { return files; }
    RowList& getPlaces() noexcept { return places; }
    juce::TextEditor& getSearch() noexcept { return search; }
    PreviewButton& getPreviewButton() noexcept { return play; }
    ValueField& getLevel() noexcept { return level; }
    LabelledSwitch& getAutoPreview() noexcept { return autoPreview; }
    FilledButton& getSendButton() noexcept { return send; }
    ToolButton& getAddButton() noexcept { return add; }

    enum FileColumn { fMark, fName, fType, fRoot, fLength };

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseEnter (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

private:
    struct Place
    {
        enum class Kind { favourite, factory, recent } kind;
        juce::File folder;
        juce::String name, hint;
    };

    void entriesAdded (const std::vector<formats::browser::Entry>&) override { listDirty = true; }
    void infoRead (const formats::browser::Info&) override { infoDirty = true; }
    void listingFinished (bool truncated) override;
    void timerCallback() override;

    void rebuildPlaces();
    void rebuildUsed();
    void paintFile (juce::Graphics&, int row, juce::Rectangle<int>);
    void paintPlace (juce::Graphics&, int row, juce::Rectangle<int>);
    void clickFile (int row, const juce::ModifierKeys&);
    void cursorFile (int row, bool extend);
    struct Selected
    {
        juce::String path;
        formats::browser::FileKind kind;
    };
    void select (std::vector<Selected>, int focusRow);
    void refreshControls();
    juce::String emptyText() const;
    void loadInstrument (const juce::File&);
    std::vector<juce::File> sendable() const;
    std::vector<juce::File> audioSelected() const;
    int rowOfPath (const juce::String&) const;

    EditorModel& model;
    Browser& browser;
    juce::SharedResourcePointer<Fonts> fonts;

    /** The search field: its help in the status line while it has the keyboard focus, as every other stop has. */
    struct SearchField final : juce::TextEditor
    {
        std::function<void (bool)> onFocus;
        void focusGained (FocusChangeType cause) override { juce::TextEditor::focusGained (cause); if (onFocus != nullptr) onFocus (true); }
        void focusLost (FocusChangeType cause) override { juce::TextEditor::focusLost (cause); if (onFocus != nullptr) onFocus (false); }
    };
    SearchField search;
    RowList places { "Places" }, files { "Files" };
    ToolButton up { "Up", Icon::caretUp };

    struct LevelBinding;
    std::unique_ptr<LevelBinding> levelBinding;
    PreviewButton play;
    ValueField level;
    LabelledSwitch autoPreview { "Auto-preview" }, hostTempo { "Host tempo" }, lastKey { "Last key" };
    ToolButton add { "Add to group", Icon::none, "Add" };
    FilledButton send { "Send to" };

    std::vector<Place> placeRows;
    std::vector<formats::browser::Entry> recentRows;
    Source source = Source::folder;
    juce::File shownFolder;
    juce::String query;
    bool truncated = false, finishedListing = true;

    std::vector<Selected> selected;         // full paths, the focus first
    std::set<juce::String> selectedSet;
    int anchor = -1;
    std::set<juce::String> used;
    std::uint64_t usedRevision = 0;

    bool listDirty = false, infoDirty = false;
    juce::File previewing;
    bool previewSounding = false;
    build::DropTarget target = build::DropTarget::optimized;
    std::weak_ptr<build::Operation> running;
    juce::String shownInfo, shownSend, shownPath, shownAdd;
    std::unique_ptr<DisabledCover> sendCover;
    const char* shownHelp = nullptr;
    formats::browser::Places shownPlaces;
    int shownTheme = -1;

    juce::Rectangle<int> placesCaption, pathArea, nameArea, infoArea, strip;

    juce::SharedResourcePointer<WavePeaks> peakCache;
    ImageCache waveCache;
    std::uint64_t waveGeneration = 0;      // the peak cache's generation when the strip last asked
    bool waveWaiting = false;               // the strip asked for levels that were not ready

    stream::SampleSource previewSource() const;
    void paintPreviewWave (juce::Graphics&, const WavePeakData&);
};

} // namespace agate::ui
