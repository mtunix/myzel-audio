#pragma once

#include "plugin/ScanControl.h"
#include "ui/HaliteController.h"

#include <optional>
#include <vector>

namespace halite::ui
{

/**
    What the block view, the blocks sidebar and the toolbar share (src/ui/DESIGN.md, Blocks): the scanned song as
    ScanControl holds it, the cuts it gives with the settings now, the selection, the part of the song in view, and
    the edits both parts offer. The editor updates it first in each frame. Message thread only.
*/
class BlocksModel
{
public:
    using Block = dsp::blocks::Block;
    using Song = dsp::blocks::Song;

    explicit BlocksModel (HaliteController&);
    ~BlocksModel();

    /** Reads the scan, the parameters and the playhead; turns the page while it follows. */
    void update (double dt);

    /** Moves when the song, the cuts or the scan's state changed; the selection and the window have marks of their own. */
    std::uint32_t generation() const noexcept { return changes; }
    std::uint32_t selectionGeneration() const noexcept { return selectionChanges; }

    //==============================================================================
    ScanControl& scan() const noexcept { return control; }
    const Song& song() const noexcept { return control.song(); }
    const std::vector<Block>& blocks() const noexcept { return control.song().blocks; }
    const Block* find (std::uint32_t id) const noexcept;
    int indexOf (std::uint32_t id) const noexcept;

    /** The unit the levels are in: the scan's Detection, which picks the threshold too; Detection's own before a scan. */
    Detection detection() const;
    float thresholdDb() const noexcept { return threshold; }
    float rangeDb() const noexcept { return range; }

    /** Whether the blocks work at this place: scanned, and in the threshold's unit. */
    bool playsAt (double seconds) const noexcept;

    /** dB ≥ 0 a block takes now (dsp::blocks::cutDb), and without the user's trim and off. */
    float cutOf (const Block&) const noexcept;
    float automaticCutOf (const Block&) const noexcept;

    /** False for a block of an earlier scan in the other Detection: its level is not known in this one. */
    static bool hasLevel (const Block& b) noexcept { return b.levelDb > -95.75f; }

    /** Cuts enough to be heard of: what the totals and the overview count as cutting. */
    static bool cuts (float cutDb) noexcept { return cutDb >= 0.05f; }

    struct Totals
    {
        int cutting = 0, blocks = 0, trimmed = 0, off = 0;
        float averageCutDb = 0.0f;
        double scannedSeconds = 0.0;
        bool operator== (const Totals&) const = default;
    };
    const Totals& totals() const noexcept { return sums; }

    bool needsScan() const noexcept { return stale; }

    /** Scanned with other settings than now, in this unit: the blocks there work on, but on an older reading. Sorted. */
    const std::vector<juce::Range<double>>& olderPlaces() const noexcept { return older; }

    /** A Scan has waited for seconds, audio comes in, and the host has never given a song position. */
    bool lacksPosition() const noexcept { return waitedSeconds >= positionSeconds; }

    /** The input's level this frame, for lacksPosition(). */
    void hear (float inputDb, double dt);

    //==============================================================================
    /** The scanned song from its first to its last second; empty with nothing scanned. */
    juce::Range<double> extent() const noexcept { return whole; }

    double start() const noexcept { return windowStart; }
    double span() const noexcept { return windowSpan; }
    juce::Range<double> window() const noexcept { return { windowStart, windowStart + windowSpan }; }
    bool isFitted() const { return controller.getBlocksZoom() <= 0.0f; }

    /** The user moves the window; following lets go when the playhead is left outside. */
    void scrollTo (double startSeconds);
    void setZoom (float seconds);
    /** By a factor of the span, the time `at` staying where it is on screen. */
    void zoomAt (double at, double factor);
    /** Brings a block into view if it is not whole in it. */
    void reveal (const Block&);
    void setFollowing (bool);

    /** The toolbar's read-out: "6 s", "2.4 s", "4:05", "Fit". */
    juce::String zoomText() const;

    const ScanControl::Playhead& playhead() const noexcept { return head; }

    //==============================================================================
    const std::vector<std::uint32_t>& selection() const noexcept { return chosen; }
    bool isSelected (std::uint32_t id) const noexcept;
    /** The one a step goes on from and the read-outs name: the last chosen. */
    const Block* primary() const noexcept;

    void select (std::vector<std::uint32_t> ids, std::uint32_t primaryId = 0);
    void toggle (std::uint32_t id);
    /** From the primary to this one, whole. */
    void selectTo (std::uint32_t id);
    void selectAll();
    void clearSelection() { select ({}); }

    /** The block after (+1) or before (−1) the primary, or the first one in view; into view with it. False with no blocks. */
    bool step (int direction);
    void choose (int index);

    //==============================================================================
    // The selected blocks' edits, one undo step each.
    void removeSelected();
    void resetSelected();
    void setSelectedOff (bool);
    void setSelectedTrim (float db);
    /** Steps of one held key or burst add up to one undo step. */
    void nudgeTrim (float db);

    /** A new block on the ess around this place, or a short one where there is none; selected. False where there is no room. */
    bool addAt (double seconds);

    /** A drag: every selected block's trim moves by what trimDrag() is given, counted from beginTrim(). False with nothing to move. */
    bool beginTrim (std::uint32_t grabbed);
    /** Held to where a block still changes, in tenths of a dB; returns what it moved by. */
    float trimDrag (float deltaDb);
    bool beginEdges (std::uint32_t id);
    void dragEdges (std::uint32_t id, double startSeconds, double endSeconds);
    void endDrag();
    void cancelDrag();
    /** An edit still open: another one closed it meanwhile (a session restored), then a drag has nothing left to do. */
    bool isDragging() const noexcept { return dragging && control.isEditing(); }

    /** Ends a held key's step. */
    void closeBurst();

    /** The keys the view and the list share: Delete, Return, Ctrl + A, Escape, Home, End. */
    bool keyPressed (const juce::KeyPress&);

    /** "1:12.34, level −9.8 dB, cut 8.0 dB, trim −2.0 dB": a block in words. */
    juce::String describe (const Block&) const;
    /** The selection in words, for the accessible value of the view and the list. */
    juce::String describeSelection() const;

private:
    void readTotals();
    void readExtent();
    std::vector<juce::Range<double>> readOlder() const;
    void fitWindow();
    void place (double startSeconds);
    void letGo();
    void prune();
    void openTrim (const juce::String& name);
    float moveTrimBy (float deltaDb);
    juce::String editName (const juce::String& verb) const;

    HaliteController& controller;
    ScanControl& control;

    std::uint32_t changes = 1, selectionChanges = 1, shownRevision = 0;
    float threshold = 0.0f, range = 0.0f;
    bool stale = false;
    std::vector<juce::Range<double>> older;
    double waitedSeconds = 0.0;
    Totals sums;
    juce::Range<double> whole;
    double windowStart = 0.0, windowSpan = 6.0;
    float shownZoom = -1.0f;
    bool placed = false;
    ScanControl::Playhead head;

    std::vector<std::uint32_t> chosen;      // sorted
    std::uint32_t lead = 0;

    // Of the selected blocks where an edit of their trim began: the shallowest and the deepest cut, and a single one's trim.
    float shallowestDb = 0.0f, deepestDb = 0.0f, singleTrimDb = 0.0f;
    bool dragging = false, inBurst = false;
    float burstDb = 0.0f;
    double burstLeft = 0.0;

    static constexpr double positionSeconds = 4.0;
    static constexpr double burstSeconds = 0.4;     // interaction::wheelGestureMs

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BlocksModel)
};

} // namespace halite::ui
