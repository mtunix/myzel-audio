#include "ui/views/sidebar/BrowserPanel.h"

#include "common/plugin/TypedNumber.h"
#include "plugin/InstrumentBuilder.h"
#include "plugin/PluginProcessor.h"
#include "plugin/Presets.h"
#include "ui/AgateController.h"
#include "ui/FileDrag.h"
#include "ui/Help.h"
#include "ui/InstrumentBinding.h"
#include "ui/Theme.h"
#include "ui/views/sidebar/GroupsEdits.h"

#include <algorithm>
#include <numeric>

namespace agate::ui
{

namespace fb = formats::browser;

namespace
{
    const auto midDot = juce::String::fromUTF8 (" \xc2\xb7 ");
    const auto chevron = juce::String::fromUTF8 (" \xe2\x80\xba ");
    const auto caret = juce::String::fromUTF8 (" \xe2\x96\xbe");
    const auto emDash = juce::String::fromUTF8 ("\xe2\x80\x94");
    constexpr int caretWidth = 26;

    juce::String targetName (build::DropTarget t)
    {
        switch (t)
        {
            case build::DropTarget::chromatic:      return "Chromatic";
            case build::DropTarget::velocityStack:  return "Velocity stack";
            case build::DropTarget::slice:          return "Slice";
            case build::DropTarget::zonePerNote:    return "Zone per note";
            case build::DropTarget::optimized:      break;
        }
        return "Optimized";
    }

    juce::String seconds (double s)
    {
        if (s >= 60.0)
        {
            const auto total = (int) std::lround (s);
            return juce::String (total / 60) + ":" + juce::String (total % 60).paddedLeft ('0', 2);
        }
        return (s < 9.95 ? juce::String (s, 1) : juce::String (juce::roundToInt (s))) + " s";
    }

    juce::String rate (double r)
    {
        const auto k = r / 1000.0;
        return (juce::approximatelyEqual (k, std::round (k)) ? juce::String ((int) std::lround (k)) : juce::String (k, 1)) + " kHz";
    }

    juce::String sourceText (fb::Source s)
    {
        switch (s)
        {
            case fb::Source::header:   return "header";
            case fb::Source::name:     return "name";
            case fb::Source::analysis: return "analysis";
            case fb::Source::none:     break;
        }
        return {};
    }

    /** A path's end is what tells folders apart: it stays, the start gives way to an ellipsis. */
    juce::String elideStart (const juce::String& text, const juce::Font& font, float width)
    {
        if (textWidth (font, text) <= width)
            return text;
        const auto ellipsis = juce::String::fromUTF8 ("\xe2\x80\xa6");
        for (int n = text.length() - 1; n > 0; --n)
            if (const auto s = ellipsis + text.getLastCharacters (n); textWidth (font, s) <= width)
                return s;
        return {};
    }

    juce::String homeShort (const juce::File& f)
    {
        const auto home = juce::File::getSpecialLocation (juce::File::userHomeDirectory).getFullPathName();
        const auto path = f.getFullPathName();
        return path.startsWith (home) ? "~" + path.substring (home.length()) : path;
    }
}

//==============================================================================
struct BrowserPanel::LevelBinding final : public ValueBinding
{
    explicit LevelBinding (BrowserPanel& p) : panel (p) {}

    static constexpr float floorDb = -60.0f;

    float db() const { return active ? dragDb : panel.browser.settings().levelDb; }

    HelpText help() const override { return helpFor ("sidebarPreviewLevel"); }
    float position() const override { return (db() - floorDb) / -floorDb; }
    float defaultPosition() const override { return (BrowserPreview::defaultLevelDb - floorDb) / -floorDb; }

    void begin() override
    {
        active = true;
        dragDb = panel.browser.settings().levelDb;
    }

    void setPosition (float travel) override
    {
        dragDb = (float) std::round (juce::jlimit (0.0f, 1.0f, travel) * -floorDb + floorDb);
        // The voice follows the hand; the settings file is written once, when the gesture ends.
        panel.model.processor().getPreview().setLevelDb (dragDb);
    }

    void end() override
    {
        if (! active)
            return;
        active = false;
        auto s = panel.browser.settings();
        if (! juce::approximatelyEqual (s.levelDb, dragDb))
        {
            s.levelDb = dragDb;
            panel.browser.setSettings (s);
        }
    }

    juce::String text() const override { return textAt (db()); }
    static juce::String textAt (float level) { return withMinus (juce::String (juce::roundToInt (level))) + " dB"; }

    void setFromText (const juce::String& t) override
    {
        const auto level = myzel::plugin::numberAnywhereIn (t);
        if (! level)
            return;
        begin();
        setPosition ((*level - floorDb) / -floorDb);
        end();
    }

    float step() const override { return 1.0f / -floorDb; }
    float stepFrom (float p, float travel) const override
    {
        return visibleStep (p, travel, [] (float q) { return textAt (std::round (q * -floorDb + floorDb)); });
    }
    juce::StringArray parameterIds() const override { return {}; }

    BrowserPanel& panel;
    float dragDb = 0.0f;
    bool active = false;
};

//==============================================================================
BrowserPanel::BrowserPanel (EditorModel& m)
    : model (m),
      browser (m.browser()),
      levelBinding (std::make_unique<LevelBinding> (*this)),
      level (*levelBinding, "Level")
{
    setOpaque (true);
    setFocusContainerType (juce::Component::FocusContainerType::focusContainer);
    browser.setListener (this);

    search.setTitle ("Search");
    search.setDescription (helpFor ("sidebarSearch").text);
    search.setFont (fonts->sans (12.0f));
    search.setIndents (8, 6);
    search.setSelectAllWhenFocused (true);
    search.onTextChange = [this] { startTimer (200); };
    search.onReturnKey = [this]
    {
        timerCallback();
        files.grabKeyboardFocus();
    };
    search.onEscapeKey = [this] { search.setText ({}, true); };
    search.addMouseListener (this, false);
    search.onFocus = [this] (bool gained) { reportHelp (search, helpFor ("sidebarSearch"), gained, true); };
    addAndMakeVisible (search);

    places.setHelp (helpFor ("sidebarPlaces"));
    places.setShowsHeader (false);
    places.setRowHeight (22);
    const auto placesHelp = helpFor ("sidebarPlaces");
    places.setColumns ({ { "", 14, false, false, placesHelp }, { "", 0, false, false, placesHelp }, { "", 92, true, false, placesHelp } });
    places.numRows = [this] { return (int) placeRows.size(); };
    places.isSelected = [this] (int r)
    {
        const auto& p = placeRows[(size_t) r];
        return p.kind == Place::Kind::recent ? source == Source::recent : source == Source::folder && shownFolder == p.folder;
    };
    places.paintRow = [this] (juce::Graphics& g, int r, juce::Rectangle<int> a) { paintPlace (g, r, a); };
    places.onClick = [this] (int r, int, const juce::ModifierKeys&)
    {
        const auto& p = placeRows[(size_t) r];
        if (p.kind == Place::Kind::recent)
            showRecent();
        else
            openFolder (p.folder);
    };
    places.onCursor = [this] (int r, bool) { places.onClick (r, 0, {}); };
    places.onPopup = [this] (int r, int)
    {
        if (r >= 0 && showMenu != nullptr)
            showMenu (places, placeMenu (r), [] (int) {});
    };
    addAndMakeVisible (places);

    up.setHelp (helpFor ("sidebarUp"));
    up.onClick = [this]
    {
        if (source == Source::folder && shownFolder != juce::File() && shownFolder.getParentDirectory() != shownFolder)
            openFolder (shownFolder.getParentDirectory());
    };
    addAndMakeVisible (up);

    files.setHelp (helpFor ("sidebarFiles"));
    files.setRowHeight (22);
    files.setColumns ({ { "", 14, false, false, helpFor ("sidebarFiles") },
                        { "Name", 0, false, false, helpFor ("sidebarFiles") },
                        { "Type", 44, false, false, helpFor ("sidebarFileType") },
                        { "Root", 36, false, false, helpFor ("sidebarFileRoot") },
                        { "Length", 46, true, false, helpFor ("sidebarFileLength") } });
    files.numRows = [this] { return (int) rows().size(); };
    files.isSelected = [this] (int r) { return selectedSet.count (rows()[(size_t) r].file.getFullPathName()) > 0; };
    files.paintRow = [this] (juce::Graphics& g, int r, juce::Rectangle<int> a) { paintFile (g, r, a); };
    files.onClick = [this] (int r, int, const juce::ModifierKeys& mods) { clickFile (r, mods); };
    files.onCursor = [this] (int r, bool extend) { cursorFile (r, extend); };
    files.onActivate = [this] (int r) { activate (r); };
    files.onVisibleRows = [this] (int first, int count)
    {
        if (source != Source::recent)
            browser.setVisibleRows (first, count);
    };
    files.onPopup = [this] (int r, int)
    {
        if (r >= 0 && selectedSet.count (rows()[(size_t) r].file.getFullPathName()) == 0)
            clickFile (r, {});
        if (showMenu != nullptr && ! sendable().empty())
            showMenu (files, sendMenu(), [] (int) {});
    };
    files.onDragOut = [this] (int r)
    {
        // As from the file manager: the map (or the host, or the desktop) takes the files.
        juce::StringArray paths;
        if (selectedSet.count (rows()[(size_t) r].file.getFullPathName()) > 0)
            for (const auto& f : selectedFiles())
                paths.add (f.getFullPathName());
        else
            paths.add (rows()[(size_t) r].file.getFullPathName());
        // Inside the editor the Map and Quick take it as their own drag; past the window it becomes the files themselves.
        if (auto* container = juce::DragAndDropContainer::findParentDragContainerFor (this))
            container->startDragging (filedrag::describe (paths), &files, filedrag::image (paths, juce::Component::getApproximateScaleFactorForComponent (this)), true);
        else
            juce::DragAndDropContainer::performExternalDragDropOfFiles (paths, false, this);
    };
    files.onKey = [this] (const juce::KeyPress& k)
    {
        const auto code = k.getKeyCode();
        const auto cmd = k.getModifiers().isCommandDown() || k.getModifiers().isCtrlDown();
        if (code == juce::KeyPress::backspaceKey || code == juce::KeyPress::leftKey)
            up.triggerClick();
        else if (code == juce::KeyPress::rightKey)
        {
            const auto c = files.getCursor();
            if (c >= 0 && c < (int) rows().size() && rows()[(size_t) c].kind == fb::FileKind::folder)
                activate (c);
        }
        else if (cmd && code == 'A')
        {
            std::vector<int> all ((size_t) rows().size());
            std::iota (all.begin(), all.end(), 0);
            selectRows (all);
        }
        else
            return false;
        return true;
    };
    addAndMakeVisible (files);

    play.setHelp (helpFor ("sidebarPreview"));
    play.onClick = [this] { togglePreview(); };
    addAndMakeVisible (play);

    level.setWidths (32.0f, 58.0f);
    level.setHelp (helpFor ("sidebarPreviewLevel"));
    addAndMakeVisible (level);

    autoPreview.getSwitch().setHelp (helpFor ("sidebarAutoPreview"));
    autoPreview.onChange = [this] (bool on)
    {
        auto s = browser.settings();
        s.autoPreview = on;
        browser.setSettings (s);
    };
    hostTempo.getSwitch().setHelp (helpFor ("sidebarHostTempo"));
    hostTempo.onChange = [this] (bool on)
    {
        auto s = browser.settings();
        s.followTempo = on;
        browser.setSettings (s);
    };
    lastKey.getSwitch().setHelp (helpFor ("sidebarLastKey"));
    lastKey.onChange = [this] (bool on)
    {
        auto s = browser.settings();
        s.pitch = on ? PreviewOptions::Pitch::lastKey : PreviewOptions::Pitch::original;
        browser.setSettings (s);
    };
    for (auto* s : { &autoPreview, &hostTempo, &lastKey })
        addAndMakeVisible (s);

    add.setHelp (helpFor ("sidebarAddToGroup"));
    add.onClick = [this] { addToGroup(); };
    addAndMakeVisible (add);

    send.setHelp (helpFor ("sidebarSendTo"));
    send.onClick = [this]
    {
        if (send.getMouseXYRelative().x >= send.getWidth() - caretWidth && send.isMouseOver())
        {
            if (showMenu != nullptr)
                showMenu (send, sendMenu(), [] (int) {});
        }
        else
            sendTo (target);
    };
    addAndMakeVisible (send);

    int order = 1;
    for (auto* c : std::initializer_list<juce::Component*> { &search, &places, &up, &files, &play, &level, &autoPreview, &hostTempo, &lastKey, &add, &send })
        c->setExplicitFocusOrder (order++);
    sendCover = std::make_unique<DisabledCover> (send, [this] { return send.getTitle(); });

    rebuildPlaces();
    rebuildUsed();

    const auto& pl = browser.places();
    openFolder (! pl.favourites.empty() ? pl.favourites.front() : pl.factory);
    refreshControls();
}

BrowserPanel::~BrowserPanel()
{
    search.removeMouseListener (this);
    browser.setListener (nullptr);
}

//==============================================================================
const std::vector<fb::Entry>& BrowserPanel::rows() const
{
    return source == Source::recent ? recentRows : browser.entries();
}

int BrowserPanel::rowOfPath (const juce::String& path) const
{
    const auto& r = rows();
    for (size_t i = 0; i < r.size(); ++i)
        if (r[i].file.getFullPathName() == path)
            return (int) i;
    return -1;
}

std::vector<juce::File> BrowserPanel::selectedFiles() const
{
    std::vector<juce::File> out;
    for (const auto& s : selected)
        out.emplace_back (s.path);
    return out;
}

int BrowserPanel::cursorRow() const { return files.getCursor(); }

std::vector<juce::File> BrowserPanel::sendable() const
{
    std::vector<juce::File> out;
    for (const auto& s : selected)
        if (fb::isAudio (s.kind) || s.kind == fb::FileKind::folder)
            out.emplace_back (s.path);
    return out;
}

std::vector<juce::File> BrowserPanel::audioSelected() const
{
    std::vector<juce::File> out;
    for (const auto& s : selected)
        if (fb::isAudio (s.kind))
            out.emplace_back (s.path);
    return out;
}

//==============================================================================
void BrowserPanel::openFolder (const juce::File& folder)
{
    stopTimer();
    source = Source::folder;
    shownFolder = folder;
    query.clear();
    search.setText ({}, juce::dontSendNotification);
    select ({}, -1);
    anchor = -1;
    truncated = false;
    finishedListing = false;
    if (folder != juce::File())
        browser.open (folder);
    files.setScroll (0);
    files.setCursor (-1, false);
    files.contentChanged();
    places.contentChanged();
    refreshControls();
}

void BrowserPanel::showRecent()
{
    stopTimer();
    source = Source::recent;
    query.clear();
    search.setText ({}, juce::dontSendNotification);
    recentRows.clear();
    const auto& pl = browser.places();
    for (const auto* list : { &pl.recentInstruments, &pl.recentFiles })
        for (const auto& f : *list)
            recentRows.push_back ({ f, f.getFileName(), fb::kindOfName (f.getFileName()), 0, 0, {} });
    select ({}, -1);
    anchor = -1;
    files.setScroll (0);
    files.setCursor (-1, false);
    files.contentChanged();
    places.contentChanged();
    refreshControls();
}

void BrowserPanel::setSearch (const juce::String& text)
{
    stopTimer();
    if (search.getText() != text)
        search.setText (text, juce::dontSendNotification);
    if (text.trim().isEmpty())
    {
        openFolder (shownFolder);
        return;
    }
    source = Source::search;
    query = text.trim();
    select ({}, -1);
    anchor = -1;
    truncated = false;
    finishedListing = false;
    browser.search (query);
    files.setScroll (0);
    files.setCursor (-1, false);
    files.contentChanged();
    places.contentChanged();
    refreshControls();
}

void BrowserPanel::timerCallback()
{
    stopTimer();
    if (search.getText().trim() != query || source != Source::search)
        setSearch (search.getText());
}

void BrowserPanel::listingFinished (bool wasTruncated)
{
    finishedListing = true;
    truncated = wasTruncated;
    listDirty = true;
}

void BrowserPanel::addPlace()
{
    if (source == Source::folder && shownFolder != juce::File())
    {
        browser.addFavourite (shownFolder);
        rebuildPlaces();
        return;
    }

    auto chooser = std::make_shared<juce::FileChooser> ("Add a place", juce::File::getSpecialLocation (juce::File::userHomeDirectory));
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                          [safe = juce::Component::SafePointer<BrowserPanel> (this), chooser] (const juce::FileChooser& fc)
    {
        if (safe == nullptr || fc.getResult() == juce::File())
            return;
        safe->browser.addFavourite (fc.getResult());
        safe->rebuildPlaces();
        safe->openFolder (fc.getResult());
    });
}

void BrowserPanel::rebuildPlaces()
{
    const auto& pl = browser.places();
    shownPlaces = pl;
    placeRows.clear();
    for (const auto& f : pl.favourites)
        placeRows.push_back ({ Place::Kind::favourite, f, f.getFileName().isNotEmpty() ? f.getFileName() : f.getFullPathName(), homeShort (f) });
    placeRows.push_back ({ Place::Kind::factory, pl.factory, "Agate factory", "pack" });
    const auto recent = (int) (pl.recentFiles.size() + pl.recentInstruments.size());
    placeRows.push_back ({ Place::Kind::recent, {}, "Recent", juce::String (recent) + (recent == 1 ? " item" : " items") });
    places.contentChanged();
    resized();
    refreshControls();
}

juce::PopupMenu BrowserPanel::placeMenu (int row)
{
    juce::PopupMenu m;
    if (row < 0 || row >= (int) placeRows.size())
        return m;
    const auto p = placeRows[(size_t) row];
    m.addItem ("Remove from places", p.kind == Place::Kind::favourite, false,
               [safe = juce::Component::SafePointer<BrowserPanel> (this), folder = p.folder]
    {
        if (safe == nullptr)
            return;
        safe->browser.removeFavourite (folder);
        safe->rebuildPlaces();
    });
    return m;
}

void BrowserPanel::rebuildUsed()
{
    used.clear();
    for (const auto& l : model.sampleLocations())
        if (l.status != formats::SampleStatus::missing)
            used.insert (l.file.getFullPathName());
    files.contentChanged();
}

//==============================================================================
void BrowserPanel::select (std::vector<Selected> list, int focusRow)
{
    const auto& r = rows();
    if (focusRow >= 0 && focusRow < (int) r.size())
    {
        const auto focusPath = r[(size_t) focusRow].file.getFullPathName();
        list.erase (std::remove_if (list.begin(), list.end(), [&] (const Selected& s) { return s.path == focusPath; }), list.end());
        list.insert (list.begin(), { focusPath, r[(size_t) focusRow].kind });
    }
    selected = std::move (list);
    selectedSet.clear();
    for (const auto& s : selected)
        selectedSet.insert (s.path);
    files.contentChanged();
    refreshControls();
}

void BrowserPanel::selectRows (const std::vector<int>& rowIndices)
{
    const auto& r = rows();
    std::vector<Selected> list;
    for (const auto i : rowIndices)
        if (i >= 0 && i < (int) r.size())
            list.push_back ({ r[(size_t) i].file.getFullPathName(), r[(size_t) i].kind });
    select (std::move (list), -1);
    if (! rowIndices.empty())
        files.setCursor (rowIndices.front(), true);
}

void BrowserPanel::clickFile (int row, const juce::ModifierKeys& mods)
{
    const auto& r = rows();
    if (row < 0 || row >= (int) r.size())
        return;
    const auto& entry = r[(size_t) row];
    const auto path = entry.file.getFullPathName();
    files.setCursor (row, true);

    if (mods.isShiftDown() && anchor >= 0)
    {
        std::vector<Selected> list;
        for (int i = std::min (anchor, row); i <= std::max (anchor, row) && i < (int) r.size(); ++i)
            list.push_back ({ r[(size_t) i].file.getFullPathName(), r[(size_t) i].kind });
        select (std::move (list), row);
        return;
    }
    if (mods.isCommandDown() || mods.isCtrlDown())
    {
        auto list = selected;
        if (selectedSet.count (path) > 0)
            list.erase (std::remove_if (list.begin(), list.end(), [&] (const Selected& s) { return s.path == path; }), list.end());
        else
            list.insert (list.begin(), { path, entry.kind });
        anchor = row;
        select (std::move (list), -1);
        return;
    }

    anchor = row;
    select ({}, row);
    if (entry.kind == fb::FileKind::folder)
        return;

    // A click plays the file (PLAN.md, Browser); with Auto-preview on, select() already does.
    browser.select (entry.file);
    if (! browser.settings().autoPreview && (fb::isAudio (entry.kind) || fb::isInstrument (entry.kind)))
        browser.preview (entry.file);
    previewing = entry.file;
}

void BrowserPanel::cursorFile (int row, bool extend)
{
    const auto& r = rows();
    if (row < 0 || row >= (int) r.size())
        return;
    if (extend)
    {
        clickFile (row, juce::ModifierKeys (juce::ModifierKeys::shiftModifier));
        return;
    }
    const auto& entry = r[(size_t) row];
    anchor = row;
    select ({}, row);
    if (entry.kind != fb::FileKind::folder)
    {
        browser.select (entry.file);
        if (browser.settings().autoPreview)
            previewing = entry.file;
    }
}

void BrowserPanel::activate (int row)
{
    const auto& r = rows();
    if (row < 0 || row >= (int) r.size())
        return;
    const auto entry = r[(size_t) row];
    if (entry.kind == fb::FileKind::folder)
        openFolder (entry.file);
    else if (fb::isInstrument (entry.kind))
        loadInstrument (entry.file);
    else if (fb::isAudio (entry.kind))
    {
        if (selectedSet.count (entry.file.getFullPathName()) == 0)
            select ({}, row);
        addToGroup();
    }
}

void BrowserPanel::loadInstrument (const juce::File& file)
{
    const auto load = [safe = juce::Component::SafePointer<BrowserPanel> (this), file] (const juce::String& item, const juce::String& name)
    {
        if (safe == nullptr)
            return;
        auto& panel = *safe;
        const auto open = [safe, file, item, name]
        {
            if (safe == nullptr)
                return;
            if (const auto r = safe->browser.load (file, item, name); r.failed())
                safe->model.controller().flash ("Not opened", r.getErrorMessage());
        };

        if (! panel.model.processor().getPresets().manager().isModified() || panel.openDialog == nullptr)
        {
            open();
            return;
        }
        myzel::workbench::Dialog::Options o;
        o.title = "Open " + (name.isNotEmpty() ? name : file.getFileNameWithoutExtension()) + "?";
        o.message = "The instrument open now has changes that are not saved; opening another replaces it.";
        o.confirmLabel = "Open";
        o.onConfirm = [open] (const juce::String&) -> juce::String
        {
            open();
            return {};
        };
        panel.openDialog (std::move (o));
    };

    // A bank of several instruments (an SF2's presets, a library's, a pack's documents): choose one first.
    if (const auto info = browser.info (file); info && info->presets.size() > 1 && showMenu != nullptr)
    {
        juce::PopupMenu m;
        m.addSectionHeader (file.getFileName());
        for (const auto& p : info->presets)
            m.addItem (p.name.isNotEmpty() ? p.name : p.item, [load, p] { load (p.item, p.name); });
        showMenu (files, std::move (m), [] (int) {});
        return;
    }
    load ({}, {});
}

void BrowserPanel::addToGroup()
{
    const auto audio = audioSelected();
    const auto* group = model.focusGroup();
    if (audio.empty() || group == nullptr)
        return;

    if (audio.size() == 1)
    {
        running = model.follow (browser.addToGroup (audio.front(), group->id));
        return;
    }
    // Several files: one drop into the group, so one undo step, as Load of one file is.
    build::DropSettings settings;
    settings.target = build::DropTarget::optimized;
    settings.intoGroup = group->id;
    running = model.follow (model.builder().drop (audio, settings));
}

void BrowserPanel::sendTo (build::DropTarget t)
{
    target = t;
    const auto list = sendable();
    refreshControls();
    if (list.empty())
        return;
    running = model.follow (browser.sendTo (list, t));
}

juce::PopupMenu BrowserPanel::sendMenu()
{
    juce::PopupMenu m;
    const auto list = sendable();
    const auto one = list.size() == 1 && fb::isAudio (fb::kindOfName (list.front().getFileName()));
    m.addSectionHeader (list.size() > 1 ? "Send " + juce::String ((int) list.size()) + " files to" : juce::String ("Send to"));
    for (const auto t : { build::DropTarget::chromatic, build::DropTarget::optimized, build::DropTarget::velocityStack,
                          build::DropTarget::slice, build::DropTarget::zonePerNote })
    {
        const auto single = t == build::DropTarget::slice || t == build::DropTarget::zonePerNote;
        m.addItem (targetName (t), ! list.empty() && (! single || one), t == target,
                   [safe = juce::Component::SafePointer<BrowserPanel> (this), t]
        {
            if (safe != nullptr)
                safe->sendTo (t);
        });
    }
    return m;
}

void BrowserPanel::togglePreview()
{
    if (previewSounding)
    {
        browser.stopPreview();
        return;
    }
    if (selected.empty())
        return;
    const juce::File f (selected.front().path);
    const auto kind = selected.front().kind;
    if (fb::isAudio (kind) || fb::isInstrument (kind))
    {
        browser.preview (f);
        previewing = f;
    }
}

//==============================================================================
juce::String BrowserPanel::infoText() const
{
    if (selected.empty())
        return "Select a file to see its length, rate and root key.";

    const auto middleC3 = browser.settings().middleCIsC3;
    if (selected.size() > 1)
    {
        auto total = 0.0;
        auto known = true;
        for (const auto& s : selected)
            if (const auto i = browser.info (juce::File (s.path)); i && i->ok && fb::isAudio (i->kind))
                total += i->seconds();
            else if (fb::isAudio (s.kind))
                known = false;
        return juce::String ((int) selected.size()) + " files selected" + (total > 0.0 ? midDot + (known ? juce::String() : juce::String ("at least ")) + seconds (total) : juce::String());
    }

    const juce::File f (selected.front().path);
    const auto kind = selected.front().kind;
    if (kind == fb::FileKind::folder)
        return "Folder";

    const auto info = browser.info (f);
    if (! info)
        return source == Source::recent ? fb::tagOf (kind) + midDot + homeShort (f.getParentDirectory()) : juce::String ("Reading the header...");
    if (! info->ok)
        return info->error.isNotEmpty() ? info->error : juce::String ("Not readable");

    juce::StringArray parts;
    if (fb::isAudio (kind))
    {
        parts.add (seconds (info->seconds()));
        parts.add (rate (info->rate));
        if (info->bits > 0)
            parts.add (juce::String (info->bits) + "-bit" + (info->floatingPoint ? " float" : ""));
        parts.add (info->channels == 1 ? juce::String ("mono") : info->channels == 2 ? juce::String ("stereo") : juce::String (info->channels) + " ch");
        if (info->rootKey)
        {
            auto root = "root " + groupsEdit::noteName (*info->rootKey, middleC3);
            if (std::abs (info->fineTune) >= 0.05f)
                root << " " << withMinus ((info->fineTune > 0 ? "+" : "") + juce::String (info->fineTune, 1)) << " ct";
            parts.add (root + " (" + sourceText (info->rootSource) + ")");
        }
        else
            parts.add ("root unknown");
        if (info->tempo)
            parts.add (juce::String (*info->tempo, 1).trimCharactersAtEnd ("0").trimCharactersAtEnd (".") + " BPM (" + sourceText (info->tempoSource) + ")");
        return parts.joinIntoString (midDot);
    }

    parts.add (fb::tagOf (kind));
    if (info->instrumentName.isNotEmpty())
        parts.add (info->instrumentName);
    if (info->presets.size() > 1)
        parts.add (juce::String ((int) info->presets.size()) + " instruments");
    if (info->groups >= 0)
        parts.add (juce::String (info->groups) + (info->groups == 1 ? " group" : " groups"));
    if (info->zones >= 0)
        parts.add (juce::String (info->zones) + (info->zones == 1 ? " zone" : " zones"));
    return parts.joinIntoString (midDot);
}

juce::String BrowserPanel::sendText() const
{
    const auto n = (int) sendable().size();
    return (n > 1 ? "Send " + juce::String (n) + " files to " : juce::String ("Send to ")) + targetName (target) + caret;
}

juce::String BrowserPanel::pathText() const
{
    if (source == Source::recent)
        return "Recent" + midDot + juce::String ((int) recentRows.size()) + " items";
    if (source == Source::search)
    {
        const auto n = (int) browser.entries().size();
        return "\"" + query + "\"" + midDot + juce::String (n) + (n == 1 ? " file" : " files")
             + (truncated ? " (the first)" : finishedListing ? juce::String() : juce::String (" so far"));
    }
    if (shownFolder == juce::File())
        return {};

    // From the place it is under, else the last three folders.
    juce::StringArray parts;
    for (const auto& p : placeRows)
        if (p.kind != Place::Kind::recent && p.folder != juce::File() && (shownFolder == p.folder || shownFolder.isAChildOf (p.folder)))
        {
            parts.add (p.name);
            parts.addTokens (shownFolder.getRelativePathFrom (p.folder).replaceCharacter ('\\', '/'), "/", {});
            parts.removeEmptyStrings();
            parts.removeString (".");
            break;
        }
    if (parts.isEmpty())
    {
        for (auto f = shownFolder; f != juce::File() && parts.size() < 3 && f.getParentDirectory() != f; f = f.getParentDirectory())
            parts.insert (0, f.getFileName());
    }
    return parts.joinIntoString (chevron);
}

juce::String BrowserPanel::previewText() const
{
    if (previewSounding && previewing != juce::File())
        return previewing.getFileName();
    return selected.size() == 1 ? juce::File (selected.front().path).getFileName() : juce::String();
}

juce::File BrowserPanel::previewWaveFile() const
{
    if (previewSounding && previewing != juce::File())
        return fb::isAudio (fb::kindOfName (previewing.getFileName())) ? previewing : juce::File();
    if (selected.size() == 1 && fb::isAudio (selected.front().kind))
        return juce::File (selected.front().path);
    return {};
}

stream::SampleSource BrowserPanel::previewSource() const
{
    stream::SampleSource s;
    s.file = previewWaveFile();
    if (s.file != juce::File())
        if (const auto i = browser.info (s.file); i && i->fingerprint)
            s.fingerprint = *i->fingerprint;
    return s;
}

bool BrowserPanel::showsPreviewWave()
{
    const auto wave = previewSource();
    return wave.file != juce::File() && peakCache->peaks (wave) != nullptr;
}

void BrowserPanel::paintPreviewWave (juce::Graphics& g, const WavePeakData& data)
{
    const auto& t = theme::current();
    g.fillAll (t.panel);
    const auto w = nameArea.getWidth();
    const auto centre = (float) nameArea.getHeight() * 0.5f;
    const auto amp = centre - 2.0f;
    g.setColour (t.lineSoft);
    g.fillRect (0.0f, centre - 0.5f, (float) w, 1.0f);
    if (data.frames <= 0 || w <= 0)
        return;

    // Scaled to the file's own peak, as the Wave view draws: a quiet file still shows its shape.
    const auto whole = data.column (0, data.frames);
    const auto peak = std::max ({ std::abs (whole.lo), std::abs (whole.hi), 1.0e-4f });
    const auto fpp = (double) data.frames / (double) w;
    for (int x = 0; x < w; ++x)
    {
        const auto f0 = (std::int64_t) std::floor (x * fpp);
        const auto f1 = std::max (f0 + 1, (std::int64_t) std::floor ((x + 1) * fpp));
        const auto c = data.column (f0, std::min (f1, data.frames));
        if (! c.any)
            continue;
        const auto top = centre - juce::jlimit (-1.0f, 1.0f, c.hi / peak) * amp;
        const auto bottom = centre - juce::jlimit (-1.0f, 1.0f, c.lo / peak) * amp;
        g.setColour (t.signal);
        g.fillRect ((float) x, top, 1.0f, std::max (1.0f, bottom - top));
        const auto r = std::min (c.rms / peak, 1.0f) * amp;
        g.setColour (t.signalCore);
        g.fillRect ((float) x, std::max (top, centre - r), 1.0f, std::max (0.0f, std::min (bottom, centre + r) - std::max (top, centre - r)));
    }
}

juce::String BrowserPanel::summary() const
{
    if (! previewSounding || previewing == juce::File())
        return {};
    return "Previewing " + previewing.getFileName() + midDot + levelBinding->text() + midDot + "outside the polyphony";
}

//==============================================================================
juce::String BrowserPanel::emptyText() const
{
    if (source == Source::recent)
        return "The files you preview, add or open show here.";
    if (source == Source::search)
        return finishedListing ? "Nothing in your places matches \"" + query + "\"." : juce::String ("Searching your places...");
    if (shownFolder == juce::File())
        return "Add a folder with + Place, or search your places.";
    if (shownFolder == browser.places().factory && (finishedListing || ! shownFolder.isDirectory()))
        return "The factory library is a separate download, beside the installers of a release. Put its .agatepack in "
             + homeShort (shownFolder) + ".";
    if (! shownFolder.isDirectory())
        return "This folder is not there any more.";
    return finishedListing ? juce::String ("No audio files or instruments in this folder.") : juce::String ("Reading the folder...");
}

void BrowserPanel::refreshControls()
{
    files.setEmptyText (emptyText());
    autoPreview.setOn (browser.settings().autoPreview);
    hostTempo.setOn (browser.settings().followTempo);
    lastKey.setOn (browser.settings().pitch == PreviewOptions::Pitch::lastKey);
    level.update();

    const auto* group = model.focusGroup();
    const auto addText = group != nullptr ? "Add to " + group->name : juce::String ("Add to group");
    const auto addChanged = addText != shownAdd;
    shownAdd = addText;
    add.setText (addText);
    add.setTitle (addText);
    add.setEnabled (group != nullptr && ! audioSelected().empty());

    const auto sendNow = sendText();
    send.setEnabled (! sendable().empty());
    if (sendNow != shownSend)
    {
        shownSend = sendNow;
        send.setText (sendNow);
        send.setTitle (sendNow.upToLastOccurrenceOf (caret, false, false));
    }
    play.setEnabled (previewSounding || ! selected.empty());

    const auto info = infoText();
    const auto path = pathText();
    if (info != shownInfo || path != shownPath)
    {
        const auto relayout = info != shownInfo;
        shownInfo = info;
        shownPath = path;
        if (relayout && getWidth() > 0)
            resized();
        repaint();
    }
    if (addChanged && add.getWidth() > 0)
        resized();
}

void BrowserPanel::modelChanged (unsigned changes)
{
    if ((changes & (EditorModel::loadChanged | EditorModel::instrumentChanged)) != 0)
        rebuildUsed();
    if ((changes & (EditorModel::selectionChanged | EditorModel::instrumentChanged)) != 0)
        refreshControls();
}

void BrowserPanel::frame()
{
    if (listDirty)
    {
        listDirty = false;
        files.contentChanged();
        if (! selected.empty())
            files.setCursor (rowOfPath (selected.front().path), false);
        refreshControls();
    }
    if (infoDirty)
    {
        infoDirty = false;
        files.contentChanged();
        refreshControls();
    }

    const auto& preview = model.processor().getPreview();
    const auto sounding = preview.sounding() != 0 || preview.waiting() != 0;
    if (sounding != previewSounding)
    {
        previewSounding = sounding;
        play.setPlaying (sounding);
        files.contentChanged();
        refreshControls();
        repaint (strip);
    }

    if (! (browser.places() == shownPlaces))
        rebuildPlaces();

    if (waveWaiting && peakCache->generation() != waveGeneration)
        repaint (nameArea);

    const auto op = running.lock();
    send.setProgress (op != nullptr && ! op->finished() ? op->progress() : -1.0f);

    if (const auto themeNow = (int) theme::currentName(); themeNow != shownTheme)
    {
        shownTheme = themeNow;
        search.applyColourToAllText (theme::current().text);
        search.setTextToShowWhenEmpty ("Search: name, type, root key", theme::current().secondary);
    }
    level.update();
}

//==============================================================================
void BrowserPanel::paintPlace (juce::Graphics& g, int row, juce::Rectangle<int> area)
{
    const auto& t = theme::current();
    const auto& p = placeRows[(size_t) row];
    const auto selectedPlace = places.isSelected (row);
    const auto glyph = p.kind == Place::Kind::favourite ? sidebarDraw::Glyph::star
                     : p.kind == Place::Kind::factory   ? sidebarDraw::Glyph::pack
                                                         : sidebarDraw::Glyph::clock;
    sidebarDraw::glyph (g, glyph, places.cellArea (area, 0).toFloat(), selectedPlace ? t.accentText : t.secondary);

    const auto font = selectedPlace ? fonts->sansSemiBold (12.0f) : fonts->sans (12.0f);
    const auto name = places.cellArea (area, 1);
    g.setColour (t.text);
    g.setFont (font);
    g.drawText (fitted (p.name, font, (float) name.getWidth()), name, juce::Justification::centredLeft, false);

    const auto hint = places.cellArea (area, 2);
    const auto mono = fonts->mono (type::label);
    g.setColour (t.secondary);
    g.setFont (mono);
    g.drawText (p.kind == Place::Kind::favourite ? elideStart (p.hint, mono, (float) hint.getWidth()) : fitted (p.hint, mono, (float) hint.getWidth()),
                hint, juce::Justification::centredRight, false);
}

void BrowserPanel::paintFile (juce::Graphics& g, int row, juce::Rectangle<int> area)
{
    const auto& t = theme::current();
    const auto& e = rows()[(size_t) row];
    const auto path = e.file.getFullPathName();
    const auto mono = fonts->mono (type::control);

    const auto mark = files.cellArea (area, fMark).toFloat();
    if (previewSounding && e.file == previewing)
        sidebarDraw::glyph (g, sidebarDraw::Glyph::play, mark, t.accentText);
    else if (used.count (path) > 0)
    {
        g.setColour (t.signalCore);
        g.fillEllipse (mark.withSizeKeepingCentre (5.0f, 5.0f));
    }

    auto name = files.cellArea (area, fName);
    if (e.kind == fb::FileKind::folder)
    {
        sidebarDraw::glyph (g, sidebarDraw::Glyph::folder, name.removeFromLeft (14).toFloat(), t.secondary);
        name.removeFromLeft (4);
    }
    g.setColour (t.text);
    g.setFont (mono);
    g.drawText (fitted (e.name, mono, (float) name.getWidth()), name, juce::Justification::centredLeft, false);

    sidebarDraw::tag (g, *fonts, fb::tagOf (e.kind), files.cellArea (area, fType).toFloat());

    if (e.kind == fb::FileKind::folder)
        return;
    const auto info = browser.info (e.file);
    g.setColour (t.secondary);
    g.setFont (mono);
    const auto rootText = info && info->ok && info->rootKey ? groupsEdit::noteName (*info->rootKey, browser.settings().middleCIsC3) : emDash;
    g.drawText (rootText, files.cellArea (area, fRoot), juce::Justification::centredLeft, false);
    const auto lengthText = info && info->ok && fb::isAudio (e.kind) && info->frames > 0 ? seconds (info->seconds()) : emDash;
    g.drawText (lengthText, files.cellArea (area, fLength), juce::Justification::centredRight, false);
}

//==============================================================================
void BrowserPanel::resized()
{
    auto area = getLocalBounds();
    const auto tall = area.getHeight() >= 420;

    search.setBounds (area.removeFromTop (34).reduced (12, 3));

    placesCaption = area.removeFromTop (16).reduced (12, 0);
    const auto placeRowsShown = std::min ((int) placeRows.size(), tall ? 4 : 2);
    places.setBounds (area.removeFromTop (placeRowsShown * places.getRowHeight()));
    area.removeFromTop (6);

    pathArea = area.removeFromTop (28);
    up.setBounds (pathArea.getX() + 12, pathArea.getCentreY() - 10, 20, 20);

    auto buttons = area.removeFromBottom (42).withTrimmedTop (4).withTrimmedBottom (10).reduced (12, 0);
    const auto addWidth = std::min (buttons.getWidth() * 2 / 5, (int) std::ceil (add.idealWidth()));
    add.setBounds (buttons.removeFromLeft (addWidth));
    buttons.removeFromLeft (6);
    send.setBounds (buttons);

    // A second line only for an info line that needs it (a long root and tempo), and only where there is room.
    const auto infoLines = tall && textWidth (fonts->mono (type::label), shownInfo) > (float) (area.getWidth() - 24) ? 2 : 1;
    strip = area.removeFromBottom (8 + 26 + 6 + 16 + 6 + infoLines * 14 + 4);
    auto s = strip.withTrimmedTop (8).reduced (12, 0);
    auto top = s.removeFromTop (26);
    play.setBounds (top.removeFromLeft (26));
    top.removeFromLeft (8);
    const auto levelWidth = (int) std::ceil (level.idealWidth());
    level.setBounds (top.removeFromRight (levelWidth).withSizeKeepingCentre (levelWidth, (int) ValueField::height));
    top.removeFromRight (8);
    nameArea = top;
    s.removeFromTop (6);
    auto switches = s.removeFromTop (16);
    for (auto* sw : { &autoPreview, &hostTempo, &lastKey })
    {
        const auto w = std::min (switches.getWidth(), sw->idealWidth());
        sw->setBounds (switches.removeFromLeft (w));
        switches.removeFromLeft (12);
    }
    s.removeFromTop (6);
    infoArea = s.removeFromTop (infoLines * 14);

    files.setBounds (area);
}

void BrowserPanel::mouseEnter (const juce::MouseEvent& e) { mouseMove (e); }

void BrowserPanel::mouseMove (const juce::MouseEvent& e)
{
    // The search field and the info line have no control of their own to report their help.
    const auto at = e.getEventRelativeTo (this).getPosition();
    const char* id = e.eventComponent == &search ? "sidebarSearch" : infoArea.contains (at) ? "sidebarInfo" : nullptr;
    if (id == shownHelp)
        return;
    if (shownHelp != nullptr)
        reportHelp (*this, helpFor (shownHelp), false, false);
    shownHelp = id;
    if (id != nullptr)
        reportHelp (*this, helpFor (id), true, false);
}

void BrowserPanel::mouseExit (const juce::MouseEvent&)
{
    if (shownHelp != nullptr)
        reportHelp (*this, helpFor (shownHelp), false, false);
    shownHelp = nullptr;
}

void BrowserPanel::paint (juce::Graphics& g)
{
    const auto& t = theme::current();
    g.fillAll (t.panel);

    g.setColour (t.secondary);
    g.setFont (fonts->sans (type::control));
    g.drawText ("Places", placesCaption, juce::Justification::centredLeft, false);

    g.setColour (t.lineSoft);
    g.fillRect (0, pathArea.getY(), getWidth(), 1);
    g.fillRect (0, pathArea.getBottom() - 1, getWidth(), 1);
    g.fillRect (0, strip.getY(), getWidth(), 1);

    // The path: the folders in secondary, the one shown in text.
    const auto mono = fonts->mono (type::control);
    auto path = pathArea.withTrimmedLeft (up.getRight() + 8).withTrimmedRight (12);
    const auto text = shownPath;
    const auto lastSep = text.lastIndexOf (chevron);
    const auto head = lastSep >= 0 ? text.substring (0, lastSep + chevron.length()) : juce::String();
    const auto tail = lastSep >= 0 ? text.substring (lastSep + chevron.length()) : text;
    const auto tailWidth = std::min ((float) path.getWidth(), textWidth (mono, tail) + 1.0f);
    g.setFont (mono);
    if (head.isNotEmpty())
    {
        // Too long: the start gives way, the folder shown stays whole.
        const auto shown = elideStart (head, mono, (float) path.getWidth() - tailWidth);
        g.setColour (t.secondary);
        g.drawText (shown, path.removeFromLeft ((int) std::ceil (textWidth (mono, shown))), juce::Justification::centredLeft, false);
    }
    g.setColour (t.text);
    g.drawText (fitted (tail, mono, (float) path.getWidth()), path, juce::Justification::centredLeft, false);

    // The strip's waveform once the peak cache has it; the file's name until then, and for instruments.
    const auto wave = previewSource();
    const auto data = wave.file != juce::File() ? peakCache->peaks (wave) : nullptr;
    waveWaiting = wave.file != juce::File() && data == nullptr && peakCache->failure (wave).isEmpty();
    waveGeneration = peakCache->generation();
    if (data != nullptr && ! nameArea.isEmpty())
    {
        const auto scale = std::max (0.25f, g.getInternalContext().getPhysicalPixelScaleFactor());
        const auto key = wave.file.getFullPathName() + "|" + juce::String (nameArea.getWidth()) + "x" + juce::String (nameArea.getHeight())
                       + "@" + juce::String (scale) + "|" + juce::String ((int) theme::currentName()) + "|"
                       + juce::String::toHexString ((juce::pointer_sized_int) data.get());
        waveCache.draw (g, key, nameArea, scale, [&] (juce::Graphics& wg) { paintPreviewWave (wg, *data); });
    }
    else
    {
        g.setColour (previewSounding ? t.text : t.secondary);
        g.drawText (fitted (previewText(), mono, (float) nameArea.getWidth()), nameArea, juce::Justification::centredLeft, false);
    }

    g.setColour (t.secondary);
    g.setFont (fonts->mono (type::label));
    g.drawFittedText (shownInfo, infoArea, juce::Justification::topLeft, infoArea.getHeight() / 14, 1.0f);
}

} // namespace agate::ui
