#pragma once

#include "common/ui/workbench/Controller.h"
#include "dsp/Modes.h"
#include "ui/Help.h"
#include "ui/Theme.h"

namespace halite
{
class HaliteProcessor;
}

namespace halite::ui
{

enum class DisplayView
{
    timeline = 0,
    cloud
};

enum class Band
{
    ess = 0,
    harsh
};

/**
    The workbench's controller (common/ui/workbench/Controller.h) with Halite's meanings: the help texts and
    steps, the modes, the solos, the latency and the session's UI state (src/ui/UiState.h). Bypass and Listen
    edits are host gestures but no undo steps. Owned by the editor; message thread only.
*/
class HaliteController final : public myzel::workbench::Controller
{
public:
    explicit HaliteController (HaliteProcessor&);

    HaliteProcessor& getProcessor() noexcept { return processor; }

    HelpText help (const juce::String& id) const override;
    float step (const juce::String& id) const override;

    /** Detection · Shape · Stereo · look-ahead, for the status line's right side. */
    juce::String modeSummary() const override;

    /** Undo and redo close an edit of the blocks that is still open first (a held key), so they take back a whole one. */
    void undo() override;
    void redo() override;
    bool canUndo() override;
    std::function<void()> closeBlockEdit;       // the editor's: Blocks' model holds it

    // The modes, as the controls read them
    Detection detection() const;

    /** Of the mode on: Auto's is a parameter, Blocks' a session setting of its own. */
    Shape shape() const;
    void setShape (Shape);

    /** Auto | Blocks, a session setting (PLAN.md, Blocks). Turned on with nothing scanned while the song plays, it starts to scan. */
    bool isBlocks() const;
    void setBlocks (bool);

    bool harshOn() const;
    LatencyMode latency() const;

    /** A band's solo (the pills' and the spectrum's "S"): Listen to the band's trigger, or back to Output when it already is. */
    void toggleSolo (Band);
    bool isSoloed (Band) const;

    /** The threshold the band's Threshold control edits: relative in Voice, absolute in Allround. */
    const char* thresholdId (Band b) const { return thresholdId (b, detection()); }
    const char* thresholdId (Band, Detection) const;

    /** "10.7 ms" or "Live": the latency the host is told. */
    juce::String latencyText() const;

    void setLatency (LatencyMode);

    // UI state (stored in the session; never undoable)
    DisplayView getDisplayView() const;
    void setDisplayView (DisplayView);
    Band getBand() const;
    void setBand (Band);
    bool isEventsShown() const;
    void setEventsShown (bool);
    bool isAdvancedOpen() const;
    void setAdvancedOpen (bool);
    float getZoom (DisplayView) const;       // seconds
    void setZoom (DisplayView, float seconds);

    /** Seconds Blocks' view shows, 0: the whole scanned song. Read each frame, so changing it notifies nobody. */
    float getBlocksZoom() const;
    void setBlocksZoom (float seconds);
    bool isFollowing() const;
    void setFollowing (bool);

    static constexpr float timelineZooms[] { 2.0f, 4.0f, 6.0f, 8.0f, 10.0f };
    static constexpr float cloudZooms[] { 10.0f, 20.0f, 30.0f, 45.0f, 60.0f };
    static constexpr float blocksZooms[] { 0.0f, 2.0f, 4.0f, 6.0f, 10.0f, 30.0f, 60.0f };
    static constexpr float minBlocksZoom = 0.5f, maxBlocksZoom = 36000.0f;

private:
    juce::ValueTree ui() const;

    HaliteProcessor& processor;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HaliteController)
};

} // namespace halite::ui
