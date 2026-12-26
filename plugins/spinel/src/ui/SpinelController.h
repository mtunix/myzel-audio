#pragma once

#include "common/plugin/PresetManager.h"
#include "common/ui/workbench/Controller.h"
#include "dsp/learn/Learned.h"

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
    SpinelProcessor& processor;
    juce::ValueTree uiState { "SpinelUi" };
    myzel::plugin::PresetManager presets;

    JUCE_DECLARE_NON_COPYABLE (KitHost)
};

/** A matched pair as the display shows it, in seconds of the song. */
struct ShownPoint
{
    match::Point at;
    bool edited = false;
    /** The matcher is unsure, and nobody has decided it by hand. */
    bool toCheck() const noexcept { return at.unsure() && ! edited; }
};

/**
    The workbench's controller with Spinel's meanings: help texts, the learned timing as the display draws
    it, and the user's edits to it, each one undo step. Owned by the editor; message thread only.
*/
class SpinelController final : public wb::Controller
{
public:
    SpinelController (SpinelProcessor&, KitHost&);

    SpinelProcessor& getProcessor() noexcept { return processor; }

    wb::HelpText help (const juce::String& id) const override;
    float step (const juce::String& id) const override;
    juce::String modeSummary() const override;

    /** Re-reads what is learned if it changed; true if it did. */
    bool refresh();
    const learn::Learned& learned() const noexcept { return *known; }
    const std::vector<ShownPoint>& points() const noexcept { return shown; }

    /** A drag previews its edit and ends in one undo step (commit) or none (cancel). */
    void preview (learn::Edits);
    void commit (const juce::String& name);
    void cancel();

    /** The edits with the point moved: from where it stands to where it should, kept in order and in range. */
    learn::Edits withMoved (const ShownPoint& from, match::Point to) const;
    learn::Edits withoutPoint (const ShownPoint&) const;
    learn::Edits withLeftAlone (double from, double to) const;
    learn::Edits withoutLeftAlone (int index) const;
    /** One edit as one undo step. */
    void apply (learn::Edits, const juce::String& name);
    void clearEdits();
    bool hasEdits() const noexcept { return ! known->edits.empty(); }

    static juce::String timeText (double seconds);

private:
    void rebuild();

    SpinelProcessor& processor;
    std::shared_ptr<const learn::Learned> known;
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

/** Every ID the help knows (the self-test). */
juce::StringArray helpIds();

} // namespace spinel::ui
