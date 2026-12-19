#pragma once

#include "dsp/analysis/AnalysisJobs.h"
#include "dsp/build/Drop.h"
#include "formats/BrowserCache.h"
#include "formats/BrowserInfo.h"
#include "formats/BrowserListing.h"
#include "plugin/BrowserPreview.h"

#include <juce_data_structures/juce_data_structures.h>
#include <juce_events/juce_events.h>

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <vector>

namespace agate
{

class AgateProcessor;

/**
    The browser's back end for the M4 sidebar (PLAN.md, Browser; ../formats/NOTES.md, Browser back
    end): places kept in the user's settings, a folder's list or a search filled a few batches per frame,
    the info line read for the rows on screen, the preview, Load and Send to. Message thread; one per
    editor. Its 16 ms timer takes the listing's batches and the header reads' results and tells the
    listener; tests call service() themselves.
*/
class Browser final : private juce::Timer
{
public:
    struct Listener
    {
        virtual ~Listener() = default;
        virtual void entriesAdded (const std::vector<formats::browser::Entry>&) {}
        virtual void infoRead (const formats::browser::Info&) {}
        virtual void listingFinished (bool truncated) { juce::ignoreUnused (truncated); }
    };

    /** The user's browser settings, kept with the places (never in the session). */
    struct Settings
    {
        bool autoPreview = false;
        PreviewOptions::Pitch pitch = PreviewOptions::Pitch::original;
        bool followTempo = false;
        float levelDb = BrowserPreview::defaultLevelDb;
        bool middleCIsC3 = true;
    };

    explicit Browser (AgateProcessor&);
    ~Browser() override;

    void setListener (Listener* l) { listener = l; }

    //==============================================================================
    const formats::browser::Places& places() const noexcept { return placeList; }
    void addFavourite (const juce::File& folder);
    void removeFavourite (const juce::File& folder);
    void setFactoryFolder (const juce::File& folder);

    const Settings& settings() const noexcept { return userSettings; }
    void setSettings (const Settings&);

    //==============================================================================
    /** A folder's entries, folders first, in natural order; the list grows by what service() takes per frame. */
    void open (const juce::File& folder);

    /** The places searched by name, type and root key (formats::browser::parseQuery). */
    void search (const juce::String& text);

    const std::vector<formats::browser::Entry>& entries() const noexcept { return list; }
    bool finished() const { return listing.finished(); }
    const juce::File& folder() const noexcept { return currentFolder; }

    /** The rows on screen: their info lines are read first. */
    void setVisibleRows (int first, int count);

    /** The info line, once read. */
    std::optional<formats::browser::Info> info (const juce::File&) const;

    /** Whether the current instrument plays this file (the list's dot). */
    bool usedByInstrument (const juce::File&) const;

    //==============================================================================
    /** The selection: previews it with Auto-preview on; an audio file whose root key is unknown gets the pitch job, cached. */
    void select (const juce::File&);

    /** A click: plays the file, or an instrument's middle-C zone (`item`: one of a bank's, library's or pack's, Info::presets). */
    void preview (const juce::File&, const juce::String& item = {});
    void stopPreview();

    /**
        Enter or a double-click on an instrument: opens it, or the one `item` names, as
        AgateProcessor::openInstrument (the editor asks first when the current one is modified).
        Refuses a file that is not an instrument.
    */
    juce::Result load (const juce::File&, const juce::String& item = {}, const juce::String& name = {});

    /** Enter or a double-click on an audio file: into the selected group at its detected root (an Optimized drop into that group). */
    std::shared_ptr<build::Operation> addToGroup (const juce::File&, const juce::String& groupId);

    /** Send to: the M2 drop targets, with the analysis a drop does (../plugin/OPERATIONS.md). */
    std::shared_ptr<build::Operation> sendTo (std::vector<juce::File>, build::DropTarget);

    /** Takes the listing's batches for at most serviceBudgetMs (one at least) and the header reads, delivers the
        selected file's analysis. The timer calls it. */
    void service();
    // A frame waits for a drain on the one message thread: 16.7 ms and the drain stay under Gate 13 (a)'s 20.
    static constexpr double serviceBudgetMs = 1.0;

    /** Tests: the settings file is re-read. */
    void reloadSettings();

    /** Writes the files used since the last write to the recent lists; the timer does it a second after a use, the destructor at the end. */
    void flushPlaces();

private:
    void timerCallback() override { service(); }
    void writeSettings (const std::function<void (juce::PropertiesFile&)>& change) { writeSettingsFile (change); }

public:
    /** Any thread: Agate's settings file changed as it is now, under a lock shared by every thread and process. */
    static void writeSettingsFile (const std::function<void (juce::PropertiesFile&)>&);

private:
    void changePlaces (const std::function<void (formats::browser::Places&)>&);
    void noteUsed (const std::vector<juce::File>&);
    PreviewOptions optionsFor (const juce::File&) const;
    std::map<juce::String, int> knownRoots() const;

    AgateProcessor& processor;
    Listener* listener = nullptr;

    formats::browser::Places placeList;
    Settings userSettings;
    std::vector<juce::File> pendingUsed;
    juce::uint32 pendingSince = 0;

    std::shared_ptr<formats::browser::TieredCache> cache;
    formats::browser::Listing listing;
    std::unique_ptr<formats::browser::InfoReader> infoReader;
    analysis::Client analysisClient;

    juce::File currentFolder;
    std::vector<formats::browser::Entry> list;
    std::map<juce::String, formats::browser::Info> infos;
    std::uint64_t listedGeneration = 0;
    bool reportedFinished = true;
    int visibleFirst = 0, visibleCount = 0;

    JUCE_DECLARE_NON_COPYABLE (Browser)
};

} // namespace agate
