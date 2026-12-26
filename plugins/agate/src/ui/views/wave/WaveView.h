#pragma once

#include "dsp/analysis/AnalysisJobs.h"
#include "dsp/build/Operation.h"
#include "dsp/stream/Stream.h"
#include "ui/View.h"
#include "ui/views/wave/WavePeaks.h"

#include <map>
#include <optional>

namespace agate::ui
{

class WavePlot;
class WaveSeamPane;
class WaveCandidateList;
class WaveInspector;

/**
    The Wave view (src/ui/DESIGN.md, Wave; board 03): the shown zone's waveform with its markers and the voices' play
    positions (WavePlot), the loop seam close-up and the Auto-loop candidates under it, and the zone inspector in the
    right column (ownPanel). The zone shown is the focus zone, else the one the session last showed (`waveZone`). Audio is
    read only off the message thread: the levels and excerpts by WavePeaks, the loop candidates by the analysis service.
    The parts read the zone through zone() each time, never keeping a copy beyond a frame.
*/
class WaveView final : public View
{
public:
    explicit WaveView (EditorModel&);
    ~WaveView() override;

    ViewKind kind() const noexcept override { return ViewKind::wave; }
    void frame (double dt) override;
    void modelChanged (unsigned changes) override;
    juce::String zoomText() const override;
    juce::PopupMenu zoomMenu() override;
    void zoomChosen (int itemId) override;
    bool usesSnap() const override { return true; }
    juce::Component* ownPanel() noexcept override;
    int ownPanelWidth (int displayWidth) const override { return juce::jlimit (260, 340, displayWidth * 7 / 30); }

    void paint (juce::Graphics&) override;
    void resized() override;

    //==============================================================================
    /** The zone shown and its group, looked up now; none with no zone to show. */
    const engine::Zone* zone() const noexcept;
    const engine::Group* group() const noexcept;
    const juce::String& zoneId() const noexcept { return shownId; }
    EditorModel& getModel() noexcept { return model; }

    /** Where the zone's sample is (the stream's readers open it); none while it is missing. */
    std::optional<stream::SampleSource> source() const;

    /** The levels once read; the file's length and rate from them, else from the document's sample info. */
    const WavePeakData* peakData() const noexcept { return data.get(); }
    std::int64_t fileFrames() const noexcept;
    double fileRate() const noexcept;
    WavePeaks& peaks() noexcept { return *peakCache; }

    /** What the waveform says in place of audio: "Reading …", the sample missing, a failure; empty once drawn. */
    juce::String audioStatus() const;

    /** Why the zone plays without the Flex it has switched on; empty when it plays with it or has none. */
    juce::String flexStatus() const;

    /** The zone's sample is missing or its file changed: the plot and the inspector offer Relink. */
    bool sampleUnavailable() const;

    /** The frames on screen; the whole file until the user zooms. Kept in the UI state (`waveStart`, `waveEnd`). */
    juce::Range<std::int64_t> visibleRange() const noexcept { return visible; }
    void setVisibleRange (juce::Range<std::int64_t>);
    void zoomAround (std::int64_t frame, double factor);

    bool snapOn() const;

    /** One edit of the shown zone (an undo step); a drag's edits between beginZoneGesture and the model's endGesture. */
    bool editZone (const juce::String& name, const std::function<void (engine::Zone&)>&);
    bool beginZoneGesture (const juce::String& name);
    void zoneGestureEdit (const std::function<void (engine::Zone&)>&);

    //==============================================================================
    /** The Auto-loop candidates for the zone's region as the M2 job ranks them (analysis/NOTES.md, Auto-loop); none yet. */
    const analysis::LoopResult* candidates() const noexcept;
    bool candidatesRunning() const noexcept { return candidateJob != 0; }
    juce::String candidatesStatus() const;

    /** The candidate the zone loops on now (start and end equal), −1 none; and the one the list's pointer is on. */
    int chosenCandidate() const noexcept;
    int previewCandidate() const noexcept { return preview; }
    void setPreviewCandidate (int);

    /** Loops the zone on a candidate: one undo step, its other loop settings (play to end) kept. */
    void chooseCandidate (int index);

    /** The inspector's actions through the M2 operations (src/plugin/OPERATIONS.md): one undo step each, or none. */
    void runZoneJob (int job);              // build::ZoneJob as int
    void cropToNewFile();
    const build::Operation* runningOperation() const noexcept;

    /** The playing voices on this zone, their positions in file frames, as the frame clock last read them. */
    const std::vector<std::int64_t>& playheads() const noexcept { return heads; }

    //==============================================================================
    WavePlot& getPlot() noexcept { return *plot; }
    WaveSeamPane& getSeam() noexcept { return *seam; }
    WaveCandidateList& getCandidateList() noexcept { return *list; }
    WaveInspector& getInspector() noexcept { return *inspector; }

    /** Tests and scenes: polls the reads and the candidate job until both have landed; false on timeout. */
    bool waitForDataForTest (int milliseconds);

    /** Tests: how often the waveform's image was rendered. */
    int waveformRendersForTest() const noexcept;

private:
    void refreshZone();
    void pollAudio();
    void pollCandidates (double dt);
    juce::String candidateKey() const;
    void storeRange();

    juce::SharedResourcePointer<WavePeaks> peakCache;
    std::unique_ptr<WavePlot> plot;
    std::unique_ptr<WaveSeamPane> seam;
    std::unique_ptr<WaveCandidateList> list;
    std::unique_ptr<WaveInspector> inspector;

    juce::String shownId, shownSampleKey;
    std::shared_ptr<const WavePeakData> data;
    std::uint64_t peakGeneration = 0;
    juce::Range<std::int64_t> visible;
    bool rangeFromUser = false;
    std::vector<std::int64_t> heads;

    struct CandidateEntry
    {
        std::optional<analysis::LoopResult> result;
        juce::String why;
    };
    std::unique_ptr<analysis::Client> client;
    std::map<juce::String, CandidateEntry> candidateCache;
    juce::String requestedKey;
    analysis::JobId candidateJob = 0;
    double candidateWait = 0.0;
    int preview = -1;

    std::shared_ptr<build::Operation> operation;

    JUCE_DECLARE_NON_COPYABLE (WaveView)
};

} // namespace agate::ui
