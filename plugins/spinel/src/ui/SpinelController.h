#pragma once

#include "common/plugin/PresetManager.h"
#include "common/ui/workbench/Controller.h"
#include "dsp/learn/Learned.h"
#include "plugin/Engine.h"

#include <memory>
#include <optional>
#include <vector>

namespace spinel
{
class SpinelProcessor;
}

namespace spinel::ui
{

namespace wb = myzel::workbench;

/** What the kit's controller asks of a processor. Spinel has no presets and no A/B: the set is empty. */
class KitHost final : public myzel::plugin::PresetHost
{
public:
    explicit KitHost (SpinelProcessor&);

    juce::AudioProcessorValueTreeState& getState() noexcept override;
    juce::UndoManager& getUndoManager() noexcept override;
    juce::ValueTree getUiState() override { return uiState; }
    myzel::plugin::PresetManager& getPresets() noexcept { return presets; }

private:
    // No getSession(): the manager would take the snapshot's onAdopted, which is the processor's, and its tree is no session's.
    SpinelProcessor& processor;
    juce::ValueTree uiState { "SpinelUi" };
    myzel::plugin::PresetManager presets;

    JUCE_DECLARE_NON_COPYABLE (KitHost)
};

/** A matched pair as the display shows it, in seconds of the song. */
struct ShownPoint
{
    match::Point at;
    bool edited = false, alone = false, kept = false;
    double heard = 0.0;     // where the double's side of it sounds, once moved
    /** The matcher is unsure, and nobody has decided it by hand or left it alone. */
    bool toCheck() const noexcept { return at.unsure() && ! edited && ! alone && ! kept; }
};

/**
    The workbench's controller with Spinel's meanings: help texts, the learned timing as the display draws
    it, and the user's edits to it, each one undo step. Owned by the editor; message thread only.
*/
class SpinelController final : public wb::Controller
{
public:
    SpinelController (SpinelProcessor&, KitHost&);
    ~SpinelController() override;

    SpinelProcessor& getProcessor() noexcept { return processor; }

    wb::HelpText help (const juce::String& id) const override;
    float step (const juce::String& id) const override;
    juce::String modeSummary() const override;

    /** Re-reads what is learned and what plays if they changed; true if they did. */
    bool refresh();
    const learn::Learned& learned() const noexcept { return *known; }
    const std::vector<ShownPoint>& points() const noexcept { return shown; }
    /** The matches the user may want to look at. */
    int numToCheck() const noexcept { return unsettled; }
    /** Where a track was heard to be another one than was learned. */
    const Engine::Changes& changes() const noexcept { return *differing; }
    /** The moment of the recorded double that sounds at a time of the song. */
    double sourceAt (double seconds) const noexcept;

    /** A session restored on another thread first: its history is empty, and a lead's old steps would still ask its doubles. */
    void undo() override;
    void redo() override;

    /** A drag previews its edit and ends in one undo step (commit) or none (cancel). A session loaded meanwhile ends it: its edits stand. */
    void preview (learn::Edits);
    void commit (const juce::String& name);
    void cancel();

    struct Move
    {
        learn::Edits edits;
        match::Point at;
    };
    /** The edits with one side of a point moved, kept between its neighbours and in range. While previewing, `from` and the
        neighbours are those from before it, so a drag depends on where it is and not on how it got there. */
    Move withMoved (const ShownPoint& from, match::Point to) const;
    learn::Edits withoutPoint (const ShownPoint&) const;
    /** Whether a learned match comes back once the user's is gone. */
    bool returnsWithout (const ShownPoint&) const;
    /** The removed match about a spot back in; nothing if there is none. */
    std::optional<learn::Edits> withPutBack (match::Point near) const;
    /** The match that lies on the lines through a time, seen `down` of the way from the lead (0) to the double (1);
        none outside what was learned. */
    std::optional<match::Point> matchThrough (double seconds, double down) const;
    learn::Edits withAdded (match::Point) const;
    learn::Edits withKept (const ShownPoint&) const;
    learn::Edits withRemoved (const ShownPoint&) const;
    learn::Edits withLeftAlone (double from, double to) const;
    learn::Edits withoutLeftAlone (int index) const;
    /** One edit as one undo step. */
    void apply (learn::Edits, const juce::String& name);
    void clearEdits();
    bool hasEdits() const noexcept { return ! known->edits.empty(); }

    static juce::String timeText (double seconds);
    /** "0:06 to 0:08", in whole seconds around it. */
    static juce::String spanText (double from, double to);

private:
    bool reread (bool ownEdit);
    void rebuild();
    double heardAt (double source) const noexcept;

    SpinelProcessor& processor;
    std::shared_ptr<const learn::Learned> known;
    std::shared_ptr<const Engine::Playing> plan;
    std::shared_ptr<const Engine::Changes> differing;
    int unsettled = 0;
    std::vector<ShownPoint> shown;
    std::optional<learn::Edits> beforePreview;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SpinelController)
};

/** What a double is doing, in words: "Learned", "Listening…" and what to do about it. */
struct StatusText
{
    juce::String title, detail;
    bool lit = false, warning = false;
};
StatusText describe (std::uint32_t status);
/** The same for a double that has learned and where it, or its lead, has changed since. */
StatusText describe (std::uint32_t status, link::Parts learned, link::Parts changed);
/** Whether it is another take from start to end, not one with edits. */
bool differsThroughout (link::Parts learned, link::Parts changed);

/** Every ID the help knows (the self-test). */
juce::StringArray helpIds();

} // namespace spinel::ui
