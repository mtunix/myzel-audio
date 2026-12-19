#pragma once

#include "common/ui/workbench/Controller.h"
#include "ui/Help.h"
#include "ui/Theme.h"

namespace agate
{
class AgateProcessor;
}

namespace agate::ui
{

class EditorModel;

/**
    The workbench's controller (common/ui/workbench/Controller.h) with Agate's meanings: the help texts of every
    registered table (Help.h), the steps, the status line's summary, and undo and redo over the one history of
    parameter gestures and instrument edits (src/ui/DESIGN.md, Undo). Owned by the editor; message thread only.
*/
class AgateController final : public myzel::workbench::Controller
{
public:
    explicit AgateController (AgateProcessor&);

    AgateProcessor& getProcessor() noexcept { return processor; }

    /** The model the editor made; set once, before any part asks. */
    void setModel (EditorModel* m) noexcept { model = m; }

    HelpText help (const juce::String& id) const override;
    float step (const juce::String& id) const override;

    /** The active view's summary where it has one, else: quality · voices · underruns · samples. */
    juce::String modeSummary() const override;

    /** The view's summary, set by the editor each frame (empty: the default). */
    void setViewSummary (const juce::String& s) { viewSummary = s; }

    /** A drag on instrument data still open ends first, so its step is in the history before undo or redo acts on it. */
    void undo() override;
    void redo() override;
    bool canUndo() override;
    bool canRedo() override;

    /** "23 / 64 · 412 MB": the header's voices and memory read-out (src/ui/DESIGN.md, Header). */
    juce::String voicesText() const;
    static juce::String voicesText (int active, int polyphony, std::int64_t memoryBytes);

    /** "Standard · 0 underruns · all samples found" (or "3 samples missing"). */
    juce::String defaultSummary() const;

private:
    AgateProcessor& processor;
    EditorModel* model = nullptr;
    juce::String viewSummary;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AgateController)
};

} // namespace agate::ui
