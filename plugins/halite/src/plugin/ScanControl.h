#pragma once

#include "dsp/blocks/SongEdit.h"
#include "dsp/chain/HaliteChain.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace halite
{

/** What Scan is doing, for the UI (src/dsp/blocks/NOTES.md, Scan, edits, session). */
enum class ScanState
{
    ready = 0,
    armed,   // pressed, waits for the host's transport
    scanning // the song plays and is taken in; blocks appear in song() twice a second
};

/**
    Blocks on the message thread (src/dsp/blocks/NOTES.md, Scan, edits, session): Scan, the Song and every edit of it,
    their undo steps, the plan the audio thread plays, the session. Lives in the processor and works with the editor
    closed. The message thread alone calls it, except what says otherwise.

    A view compares revision() with the last it drew and reads song() again when it moved. The Song it reads stays
    as it is until the next message or the next call that changes it.
*/
class ScanControl final : private juce::Timer,
                          private juce::AsyncUpdater
{
public:
    using Song = dsp::blocks::Song;
    using Block = dsp::blocks::Block;

    /** `settings`: the chain's as the parameters stand now (HaliteProcessor::readSettings). */
    ScanControl (dsp::HaliteChain&, juce::UndoManager&, std::function<dsp::ChainSettings()> settings);
    ~ScanControl() override;

    /** Message thread, after every edit, undo step, scan and session setting: no parameter moves with them, so the host has to be told that there is something to save. */
    std::function<void()> sessionChanged;

    //==============================================================================
    /** Auto | Blocks, a session setting. Any thread reads. */
    bool isOn() const noexcept { return on.load (std::memory_order_relaxed); }
    void setOn (bool);

    /** The shape while Blocks is on, a session setting. Any thread reads. */
    Shape shape() const noexcept { return (Shape) blockShape.load (std::memory_order_relaxed); }
    void setShape (Shape);

    /**
        How every block is cut: the fades and Burst Guard, kept with the song. Heard at once, one undo step each; those
        between beginOptions() and endOptions() are one together (a drag of a control).
    */
    const dsp::blocks::Options& options() const noexcept { return known.options; }
    void beginOptions();
    void setOptions (const dsp::blocks::Options&);
    void endOptions();
    bool isSettingOptions() const noexcept { return optionsFrom.has_value(); }

    //==============================================================================
    /** Listens from now on while the transport plays. Ends by itself when it stops. Pressed again: nothing. */
    void start();

    /** Ends the scan with what it has: one undo step. */
    void stop();

    ScanState state() const noexcept { return current; }
    bool isActive() const noexcept { return current != ScanState::ready; }

    /** Of song taken in by this scan, or by the last one; a place played twice counts twice. */
    double secondsScanned() const noexcept { return scannedSeconds; }

    /** What the running or the last scan did to the blocks the user had touched, all of it together. */
    const dsp::blocks::MergeReport& report() const noexcept { return merged; }

    /** Something is scanned, and some of it with other settings than the detector has now. */
    bool needsScan() const;

    //==============================================================================
    /** Everything known: the scanned stretches (columns for the display) and the blocks, those of a running scan included. */
    const Song& song() const noexcept { return known; }

    /** Moves with every change of what this class shows: the song, state(), report(), isOn(), shape(), changedPlaces(). Not with the playhead, secondsScanned() or needsScan(). */
    std::uint32_t revision() const noexcept { return changeCount; }

    /** The song position, in seconds, of the audio leaving Halite now, up to date at every call. Where it stopped while the transport stands still. */
    struct Playhead
    {
        double seconds = 0.0;
        bool playing = false;
        bool known = false; // the transport has played since Halite was loaded
    };
    Playhead playhead();

    /** 0: the live detector works at the playhead … 1: the blocks do. */
    float following() const noexcept { return chain.blockPlayer().following(); }

    /** At the playhead plays other audio than was scanned. */
    bool hasChanged() const noexcept { return isOn() && chain.blockPlayer().hasChanged(); }

    /** Where that was so when it last played, sorted; a new scan or the old audio takes a place off. Not saved. */
    struct Place
    {
        double start = 0.0, end = 0.0;
    };
    const std::vector<Place>& changedPlaces() const noexcept { return changed; }

    //==============================================================================
    /**
        Edits. Each call is heard at once and is one undo step; those between beginEdit() and endEdit() are one together
        (a drag, a wheel turn, a held key). An id that is gone is passed over. Edits work during a scan too.
    */
    void beginEdit (const juce::String& name);
    void endEdit();
    /** Ends it with everything back as it was at beginEdit(), and no undo step. */
    void cancelEdit();
    bool isEditing() const noexcept { return editing; }

    /** Each block's trim, dB: negative cuts more. */
    void setTrim (std::span<const std::uint32_t> ids, float trimDb);
    /** Moves each block's trim by the same amount, counted from where it stood at beginEdit(): a drag passes its whole way. */
    void moveTrim (std::span<const std::uint32_t> ids, float deltaDb);
    void setOff (std::span<const std::uint32_t> ids, bool off);
    /** False if the block is gone or has no room there. In an edit the neighbours hold it as at every call. */
    bool setEdges (std::uint32_t id, double start, double end);
    /** The new block's id, 0 where there is no room. */
    std::uint32_t add (double start, double end);
    /** Hand-drawn blocks go, found ones turn off. */
    void remove (std::span<const std::uint32_t> ids);
    void reset (std::span<const std::uint32_t> ids);
    /** Forgets everything scanned and every edit; one undo step. A running scan ends. */
    void clearAll();

    //==============================================================================
    /** Reads what the audio thread wrote and works on it: the timer calls it 20 times a second; tests may too. */
    void service();

    /** Not the audio thread, before the audio starts: frees the plan it is done with, message loop or not. */
    void collect();

    /** Any thread: the session properties and the song's child into a state about to be saved. A session that never used Blocks gets none. */
    void save (juce::ValueTree& state) const;

    /** Any thread but the audio thread: takes them out of a restored state. The blocks play when it returns; song() follows in the next message. */
    void restore (juce::ValueTree& state);

    /** One block before and after an edit; id 0: not there. What an undo step holds. */
    struct Change
    {
        Block before, after;
    };

    static constexpr int pollHz = 20;
    static constexpr double settleSeconds = 0.5;    // the detector's, after a transport start (NOTES.md, Scan)

private:
    class BlockEdit;
    class SongReplacement;
    class OptionsEdit;
    friend class OptionsEdit;
    friend class BlockEdit;
    friend class SongReplacement;

    void timerCallback() override { service(); }
    void handleAsyncUpdate() override;

    void adoptRestored();
    bool commit();
    void touched() noexcept { ++changeCount; }

    void readFeed();
    void readTransport();
    void startEpoch (std::uint32_t);
    bool takeRecord (std::int64_t record, const dsp::HistoryRecord&);
    void startRecording (std::int64_t record, const dsp::TransportLog::Entry&);
    void endRecording();
    void mergeRecording (bool all);
    void finish();
    void abandon();
    void followChanges();
    void followAfresh() noexcept;
    void updateReport();
    const dsp::TransportLog::Entry* entryAt (std::int64_t sample) const noexcept;

    void remember (std::uint32_t id);
    std::vector<Change> changesSoFar() const;
    template <typename Edit>
    void edit (const char* name, Edit&&);
    void perform (std::unique_ptr<juce::UndoableAction>, const juce::String& name);
    void apply (const std::vector<Change>&, bool forwards);
    void replaceSong (const Song&);
    void applyOptions (const dsp::blocks::Options&);
    void tellHost() const;

    dsp::HaliteChain& chain;
    juce::UndoManager& undoManager;
    const std::function<dsp::ChainSettings()> settings;

    std::atomic<bool> on { false };
    std::atomic<int> blockShape { (int) Shape::wide };

    // Shared with the threads that save and restore, under `lock`; held only to hand over, never by the audio thread.
    mutable juce::CriticalSection lock;
    std::shared_ptr<const Song> shared;             // what a save reads and a restore writes; never changed once here
    std::uint32_t restores = 0;                     // counts them: an edit made on an older session is lost to it
    mutable juce::CriticalSection saving;
    mutable std::shared_ptr<const Song> savedSong;  // whose child `savedChild` is
    mutable juce::ValueTree savedChild;

    // The message thread's.
    Song known;
    std::uint32_t adopted = 0;
    std::uint32_t changeCount = 1;
    ScanState current = ScanState::ready;
    dsp::blocks::MergeReport merged;
    double scannedSeconds = 0.0;
    std::vector<Place> changed;

    // The scan. `base` is the song without it, the edits made meanwhile included: what undoing it leaves.
    Song base;
    dsp::blocks::ScanConditions conditions;
    std::int64_t conditionsFrom = 0;                    // the feed's clock when they last changed
    std::vector<Place> heard;                           // what this scan has merged

    // An unbroken stretch of the song: merged piece by piece, each piece once, cut where no ess runs.
    bool isRecording = false;
    dsp::blocks::Recording recording;                   // what is not merged yet
    double settle = 0.0;                                // of it, for merge()
    std::int64_t recordingOffset = 0;
    std::vector<dsp::blocks::Stretch> beforeRecording;  // the song's columns when it began
    dsp::blocks::Stretch heardColumns;                  // the merged pieces' columns
    double recordedSeconds = 0.0;
    int pollsSinceMerge = 0, pollsWithoutRecords = 0;
    std::int64_t stoppedRecords = 0;

    // The feed, as far as it is read.
    std::vector<dsp::TransportLog::Entry> transport;    // oldest first
    std::uint64_t transportCursor = 0;
    std::uint32_t epoch = 0;
    std::int64_t cursor = 0, lastCount = 0;
    std::vector<dsp::HistoryRecord> chunk;
    double lastSeconds = 0.0;
    bool hasPlayed = false;
    double followedFrom = 0.0, followedTo = 0.0;        // the song since the comparison last changed its mind
    bool followedChanged = false, isFollowing = false, marksInARow = false;
    bool awaitsPlan = false;                            // what the player says of the audio is still about another scan

    bool editing = false;
    juce::String editName;
    std::map<std::uint32_t, Block> editedFrom;      // the blocks this edit has changed, as they were
    std::optional<dsp::blocks::Options> optionsFrom;    // while they are edited: as they were

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ScanControl)
};

} // namespace halite
