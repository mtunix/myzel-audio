#pragma once

#include "common/plugin/SessionSnapshot.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace myzel::plugin
{

/** What presets and A/B need from a plugin's processor. */
class PresetHost
{
public:
    virtual ~PresetHost() = default;

    virtual juce::AudioProcessorValueTreeState& getState() noexcept = 0;
    virtual juce::UndoManager& getUndoManager() noexcept = 0;

    /** The processor's snapshot, which takes in a session the host restored on another thread; none in a bare test host. */
    virtual SessionSnapshot* getSession() noexcept { return nullptr; }

    /** Message thread: the state tree to read and write, such a session taken in first. Never getState().state for that. */
    juce::ValueTree liveState()
    {
        auto* session = getSession();
        return session != nullptr ? session->tree() : getState().state;
    }

    /** The session's UI state (see UiState.h), a child of liveState(). */
    virtual juce::ValueTree getUiState() = 0;

    /** Called after a preset or A/B slot was applied (e.g. start a fresh engine so the old sound rings out). */
    virtual void presetApplied() {}

    /** The current preset changed (e.g. report it to the host as the current program). */
    virtual void currentPresetChanged (const juce::String& /*name*/, bool /*isUser*/) {}

    /** The mix lock was switched. The UI state holds the setting; this tells the audio side. */
    virtual void mixLockChanged (bool /*isLocked*/) {}

    /** PresetFormat::document only: the document child is about to be replaced (a preset, an A/B recall, or the undo or redo of either). */
    virtual void presetDocumentChanging() {}

    /** PresetFormat::document only: the document child was replaced; rebuild the sound from it, never blocking on disk. */
    virtual void presetDocumentChanged() {}

    /**
        PresetFormat::document only: true while the sound is still being rebuilt from a document. The
        undo and redo of a document swap refuse then (the history is cleared, as JUCE does for a step
        that fails), so an undo never mixes the old document with the new preset's parameters.
    */
    virtual bool presetDocumentBusy() { return false; }

    /**
        PresetFormat::document only: changes whenever the document child changes and is the same for the
        same document (a hash of its text, say), so isModified() never compares documents and a reloaded
        session still knows its preset's document. Message thread.
    */
    virtual std::uint64_t documentRevision() { return 0; }

    /** PresetFormat::document only: no document was ever loaded or edited here, so with every parameter at its default nothing is unsaved. */
    virtual bool documentIsNew() { return false; }
};

/** A factory preset as plain parameter values: parameter ID -> value in the parameter's own units. */
struct FactorySnapshot
{
    juce::String name, category;
    juce::NamedValueSet values;
};

/**
    Sound that is not a host parameter (Inkcap's seed): a property of the APVTS state tree, which
    presets and A/B store beside the parameters and restore in the same undo step.
*/
struct PresetStateProperty
{
    juce::Identifier id;               // the property in the state tree and in preset files: never rename
    juce::var defaultValue;            // what a preset that does not mention it loads
    juce::Identifier lockId {};        // a bool in the UI state; while it is on, presets and A/B keep the property
};

/** What a document preset's file says about itself without being read whole: PresetDocument::readHeader. */
struct PresetFileHeader
{
    juce::String category, info;
};

/**
    Presets that are files holding a document (Agate's instruments, `.agate`): the sound is the
    parameters plus a child of the state tree, which presets, A/B and undo carry whole. The file is
    read on a thread of the manager's, never on the message thread (common/DESIGN.md, Presets, A/B,
    session).
*/
struct PresetDocument
{
    juce::Identifier childType;        // the state-tree child that is part of the sound: never rename
    juce::String fileExtension;        // with the dot
    juce::String userFolderName { "Presets" };   // <app data>/Myzel Audio/<pluginName>/<this>
    juce::File factoryFolder;          // read-only, listed beside the user folder; none when it does not exist

    /** Any thread: the category and info line from the file's head; nullopt when the file is not a preset of this kind. */
    std::function<std::optional<PresetFileHeader> (const juce::File&)> readHeader;

    /** The manager's reader thread: the preset as a snapshot, its parameters as properties and the document as a childType child. */
    std::function<juce::Result (const juce::File&, juce::ValueTree& snapshot)> read;

    /** Message thread: writes the live sound to the file, as the host plays it (which may be newer than the state tree). */
    std::function<juce::Result (const juce::File&)> write;
};

/** Everything a plugin's presets differ in. */
struct PresetFormat
{
    juce::String pluginName;           // user presets live in <app data>/Myzel Audio/<pluginName>/Presets
    juce::Identifier presetType;       // XML root tag of a preset file: never rename, files use it
    int version = 1;                   // stored in saved presets
    juce::StringArray parameterIds;    // what a preset stores (not session settings like Bypass)
    juce::StringArray lockableIds;     // kept as they are while the mix lock is on
    std::vector<PresetStateProperty> stateProperties;   // non-parameter sound, if any
    std::vector<FactorySnapshot> factory;
    std::optional<PresetDocument> document;             // presets that are files with a document child, if any
};

/**
    Factory and user presets.

    A preset is a snapshot of the sound parameters (PresetFormat::parameterIds) and of any
    non-parameter sound in the state tree (PresetFormat::stateProperties). Factory presets
    are compiled in; user presets are XML files in userApplicationDataDirectory/Myzel Audio/<plugin>/Presets.
    Loading is one undoable transaction, every parameter change is sent to the host as a gesture,
    and the host is told afterwards (PresetHost::presetApplied).

    Mix lock (a per-session setting): loading a preset or switching A/B keeps the lockable
    parameters (the mix) as they are, so browsing sounds on a send never brings the dry back, and
    on an insert never changes the balance. The modified dot ignores them too. A state property
    with a lockId is kept the same way while its own lock is on (Inkcap's seed Lock).

    With PresetFormat::document, a preset is a file: factory ones from a read-only folder, user ones
    anywhere (the user folder by default). Scanning reads headers only; loading reads the file on the
    manager's thread and applies it on the message thread; the document child swaps inside the load's
    undo transaction; isModified() compares the parameters and PresetHost::documentRevision() with
    the baseline the load or save left in the UI state.

    Message thread only.
*/
class PresetManager
{
public:
    struct Entry
    {
        juce::String name, category;
        bool isFactory = true;
        juce::File file;
        juce::ValueTree values;             // invalid for a document preset, which is read on load
        juce::String info;                  // a document preset's info line
    };

    PresetManager (PresetHost& host, PresetFormat format);
    ~PresetManager();

    const juce::StringArray& parameterIds() const noexcept { return format.parameterIds; }
    const juce::String& getPluginName() const noexcept { return format.pluginName; }
    juce::File getUserPresetDirectory() const;

    /** Tests: redirect user presets to a scratch folder (an empty File restores the default). */
    static void setUserPresetDirectoryOverride (const juce::File& directory);
    static inline const juce::String fileExtension { ".xml" };

    void scanUserPresets();
    const std::vector<Entry>& getEntries() const noexcept { return entries; }

    /** Current values of the preset parameters. */
    juce::ValueTree capture() const;

    /** Applies a snapshot as one undo transaction and host gestures, then calls presetApplied(). */
    void apply (const juce::ValueTree& snapshot, const juce::String& undoName);

    /** A document preset's load returns at once; the preset applies when its file is read (isLoading()). */
    void load (int index);
    void step (int delta);

    bool hasDocument() const noexcept { return format.document.has_value(); }
    juce::File getFactoryDirectory() const;

    /** Document presets: opens any file of the kind as the current preset, read off the message thread; the newest request wins. */
    void loadFile (const juce::File& file);

    /** A document preset's file is being read or waits to apply. */
    bool isLoading() const;

    /** Why the last document load failed; ok once one applied. */
    juce::Result getLastLoadResult() const { return lastLoadResult; }

    /** Waits for the reader and applies what it read, where no message loop runs (tests, tools); true if a preset applied. */
    bool deliverPendingLoads();

    /** Document presets: the current preset's file; none for a factory snapshot or an unsaved sound. */
    juce::File getCurrentFile() const;

    int getCurrentIndex() const;
    juce::String getCurrentName() const;
    juce::String getCurrentCategory() const;
    bool isCurrentUserPreset() const;
    void setCurrent (const juce::String& name, bool isUser);

    /** Document presets: the host has loaded a sound of its own accord (one instrument of a bank); it is the current one under this name, unmodified, with no file to save over. */
    void setOpened (const juce::String& name);
    bool isModified() const;

    /** False when the plugin has nothing to lock. */
    bool canLockMix() const noexcept { return ! format.lockableIds.isEmpty(); }
    bool isMixLocked() const;
    void setMixLocked (bool shouldLock);

    /** True for the lockable parameters while the mix lock is on: presets and A/B leave them alone. */
    bool isLockedParameter (const juce::String& parameterId) const;

    /** A state property's lock (PresetStateProperty::lockId), kept in the UI state like the mix lock. */
    bool isStateLocked (const juce::Identifier& lockId) const;
    void setStateLocked (const juce::Identifier& lockId, bool shouldLock);

    bool userPresetExists (const juce::String& name) const;
    juce::Result saveUserPreset (const juce::String& name);

    /** Document presets: Save over the current preset's file; refused for a factory preset or an unsaved sound. */
    juce::Result saveCurrent();

    /** Document presets: Save as, anywhere; the file becomes the current preset. */
    juce::Result saveAs (const juce::File& file);

    /** A/B: what a slot keeps of the current preset beside its snapshot, and its recall. */
    void describeCurrent (juce::ValueTree& slot) const;
    void recallCurrent (const juce::ValueTree& slot);
    juce::Result renameUserPreset (int index, const juce::String& newName);
    juce::Result deleteUserPreset (int index);

    /** Called after the list or the current preset changed. */
    std::function<void()> onChange;

private:
    class Reader;

    void notify();
    void sessionAdopted (bool replacedAnEdit);
    juce::File fileFor (const juce::String& name) const;
    juce::ValueTree readPresetFile (const juce::File& file) const;
    juce::ValueTree snapshotFromFactory (const FactorySnapshot& preset) const;

    void scanDocuments();
    bool documentDiffers (const juce::ValueTree& snapshot) const;
    void replaceDocument (const juce::ValueTree& snapshot);
    void setCurrentDocument (const juce::String& name, bool isUser, const juce::File& file);
    void setBaseline (const juce::ValueTree& parameters);
    bool isFactoryFile (const juce::File& file) const;
    juce::Result writeDocument (const juce::File& file);
    bool deliver();

    PresetHost& host;
    const PresetFormat format;
    std::vector<Entry> entries;
    std::unique_ptr<Reader> reader;
    std::uint64_t requestedGeneration = 0;      // the newest load asked for; older reads never apply
    juce::File pendingFile;
    bool delivering = false;
    juce::Result lastLoadResult = juce::Result::ok();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PresetManager)
};

} // namespace myzel::plugin
