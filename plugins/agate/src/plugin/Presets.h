#pragma once

#include "common/plugin/AbCompare.h"
#include "common/plugin/PresetManager.h"
#include "dsp/engine/Instrument.h"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <optional>

namespace agate
{

class AgateProcessor;

/** Agate's instruments as the shared kit's document presets (NOTES.md, (i) Presets that are files). */
namespace presets
{
    inline constexpr const char* fileExtension = ".agate";

    /** The user folder, <app data>/Myzel Audio/Agate/<this>: instruments, not parameter presets. */
    inline constexpr const char* userFolderName = "Instruments";

    /** Snapshots' type (A/B, capture); never a file's: an instrument file is the `.agate` document. */
    inline const juce::Identifier presetType { "AgatePreset" };

    /** The session's UI state child, as every sibling's: preset name, file, baseline, A/B. */
    inline const juce::Identifier uiState { "UI" };

    /** The header read's first and largest prefix: meta follows the version keys, so it sits in the first bytes. */
    inline constexpr std::size_t headerFirstRead = 4096;
    inline constexpr std::size_t headerMaxRead = 64 * 1024;

    /**
        The factory instruments' folder (the content pack, M5), read-only: the override, else
        <app data>/Myzel Audio/Agate/Factory. Read when the presets are made.
    */
    juce::File factoryDirectory();

    /** Tests and the content pack's installer seam; an empty File restores the default. */
    void setFactoryDirectoryOverride (const juce::File&);

    /**
        The category and info line from a document's head, never the whole document: at most
        headerMaxRead bytes. nullopt when the head is not an `.agate` document. bytesRead, if given,
        says how much was read.
    */
    std::optional<myzel::plugin::PresetFileHeader> readHeader (const juce::File&, std::size_t* bytesRead = nullptr);

    /** The same over bytes already read; needMore when they end before meta does. */
    std::optional<myzel::plugin::PresetFileHeader> readHeader (const void* data, std::size_t size, bool& needMore);

    /**
        Any thread but the audio thread: an instrument file as a preset snapshot, its globals as the
        parameters and its document in an Instrument child with the file as documentPath: an
        `.agate` verbatim, any other format as its import (formats::importInstrument, the first of
        several instruments).
    */
    juce::Result readPreset (const juce::File&, juce::ValueTree& snapshot, engine::InstrumentUi* openingUi = nullptr);
}

/**
    The processor's presets and A/B (the shared kit's PresetHost): an instrument is a document
    preset. Applying one swaps the session's Instrument child, which the instrument host reads like
    a session's document: on its worker, the parameters keeping the preset's values. Made on first
    use, message thread.
*/
class Presets final : public myzel::plugin::PresetHost,
                      private juce::ValueTree::Listener
{
public:
    explicit Presets (AgateProcessor&);
    ~Presets() override;

    myzel::plugin::PresetManager& manager() noexcept { return *presetManager; }
    myzel::plugin::AbCompare& ab() noexcept { return *abCompare; }

    juce::AudioProcessorValueTreeState& getState() noexcept override;

    /** The processor's one history of every edit, cleared when a document load applies (Settled 34). */
    juce::UndoManager& getUndoManager() noexcept override;
    juce::ValueTree getUiState() override;
    myzel::plugin::SessionSnapshot* getSession() noexcept override;
    void presetDocumentChanging() override;
    void presetDocumentChanged() override;

    /** The instrument host is loading: a document swap's undo or redo refuses (Settled 34). */
    bool presetDocumentBusy() override;

    /** XXH64 of the Instrument child's text, computed again only after the child changed. */
    std::uint64_t documentRevision() override;

    /** A new instance's Instrument child holds no text; any edit or load writes one. */
    bool documentIsNew() override;

private:
    void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override;
    void valueTreeChildAdded (juce::ValueTree&, juce::ValueTree&) override { stale = true; }
    void valueTreeChildRemoved (juce::ValueTree&, juce::ValueTree&, int) override { stale = true; }
    void valueTreeRedirected (juce::ValueTree&) override { stale = true; }

    AgateProcessor& processor;
    std::atomic<bool> stale { true };       // listener callbacks arrive on any thread a restore runs on

    // A file read for a load brings its view, scope and selection, by its path, until its document lands; A/B and
    // undo swap documents without one (src/ui/DESIGN.md, UI state keys).
    std::mutex openingLock;
    std::map<juce::String, engine::InstrumentUi> openingUis;
    std::uint64_t revision = 0;
    std::unique_ptr<myzel::plugin::PresetManager> presetManager;
    std::unique_ptr<myzel::plugin::AbCompare> abCompare;

    JUCE_DECLARE_NON_COPYABLE (Presets)
};

} // namespace agate
