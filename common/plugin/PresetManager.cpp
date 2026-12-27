#include "common/plugin/PresetManager.h"

#include "common/plugin/UiState.h"

#include <mutex>
#include <utility>

namespace myzel::plugin
{

namespace
{
    const juce::Identifier nameId { "name" };
    const juce::Identifier categoryId { "category" };
    const juce::Identifier versionId { "presetVersion" };

    juce::File& directoryOverride()
    {
        static juce::File dir;
        return dir;
    }

    /** Normalised value a snapshot asks for. Parameters a (older) snapshot does not mention go
        to their defaults, so loading it never keeps a stray value from the current sound. */
    float targetFor (const juce::ValueTree& snapshot, const juce::Identifier& key, juce::RangedAudioParameter& p)
    {
        return snapshot.hasProperty (key) ? p.convertTo0to1 ((float) snapshot.getProperty (key))
                                          : p.getDefaultValue();
    }

    juce::String revisionText (std::uint64_t revision)
    {
        return juce::String::toHexString ((juce::int64) revision);
    }

    /** The document child's swap as an undo step: every way it happens (the load, undo, redo) tells the host. */
    class DocumentSwap final : public juce::UndoableAction
    {
    public:
        DocumentSwap (PresetHost& h, juce::Identifier t, juce::ValueTree b, juce::ValueTree a)
            : host (h), type (std::move (t)), before (std::move (b)), after (std::move (a)) {}

        // The first perform is the load itself and always goes ahead; a redo or undo over a rebuild in flight refuses.
        bool perform() override
        {
            if (std::exchange (performed, true) && host.presetDocumentBusy())
                return false;
            return swapTo (after);
        }

        bool undo() override { return ! host.presetDocumentBusy() && swapTo (before); }
        int getSizeInUnits() override { return 1; }

    private:
        bool swapTo (const juce::ValueTree& document)
        {
            auto child = host.liveState().getOrCreateChildWithName (type, nullptr);
            host.presetDocumentChanging();
            child.copyPropertiesAndChildrenFrom (document, nullptr);
            host.presetDocumentChanged();
            return true;
        }

        PresetHost& host;
        const juce::Identifier type;
        const juce::ValueTree before, after;
        bool performed = false;
    };

    /** Opens a load's transaction, so a redo refuses before any parameter moves (an undo meets the swap first). */
    class DocumentGate final : public juce::UndoableAction
    {
    public:
        explicit DocumentGate (PresetHost& h) : host (h) {}

        bool perform() override { return ! (std::exchange (performed, true) && host.presetDocumentBusy()); }
        bool undo() override { return ! host.presetDocumentBusy(); }
        int getSizeInUnits() override { return 1; }

    private:
        PresetHost& host;
        bool performed = false;
    };

    void sortNatural (juce::Array<juce::File>& files, const juce::File& root)
    {
        std::sort (files.begin(), files.end(), [&root] (const juce::File& a, const juce::File& b)
        {
            return a.getRelativePathFrom (root).compareNatural (b.getRelativePathFrom (root)) < 0;
        });
    }
}

/** Reads document presets on its own thread, the newest request only, and hands the result to the message thread. */
class PresetManager::Reader final : private juce::Thread,
                                    private juce::AsyncUpdater
{
public:
    struct Request
    {
        std::uint64_t generation = 0;
        juce::File file;
        juce::String name;
        bool isUser = true;
    };

    struct Done
    {
        Request request;
        juce::Result result = juce::Result::ok();
        juce::ValueTree snapshot;
    };

    explicit Reader (PresetManager& o) : juce::Thread ("Preset reader"), owner (o) {}

    ~Reader() override
    {
        signalThreadShouldExit();
        notify();
        stopThread (10000);
        cancelPendingUpdate();
    }

    void request (Request r)
    {
        {
            const std::lock_guard<std::mutex> guard (lock);
            pending = std::move (r);
        }

        if (! isThreadRunning())
            startThread();

        notify();
    }

    /** Message thread: waits until nothing is waiting or being read; false after the timeout. */
    bool waitUntilRead (int timeoutMs) const
    {
        const auto until = juce::Time::getMillisecondCounter() + (juce::uint32) timeoutMs;

        for (;;)
        {
            {
                const std::lock_guard<std::mutex> guard (lock);
                if (! pending.has_value() && ! reading)
                    return true;
            }

            if (juce::Time::getMillisecondCounter() > until)
                return false;

            juce::Thread::sleep (1);
        }
    }

    std::optional<Done> take()
    {
        const std::lock_guard<std::mutex> guard (lock);
        return std::exchange (done, std::nullopt);
    }

private:
    void run() override
    {
        while (! threadShouldExit())
        {
            std::optional<Request> next;
            {
                const std::lock_guard<std::mutex> guard (lock);
                next = std::exchange (pending, std::nullopt);
                reading = next.has_value();
            }

            if (! next.has_value())
            {
                wait (-1);
                continue;
            }

            Done d;
            d.request = std::move (*next);

            try
            {
                d.result = owner.format.document->read (d.request.file, d.snapshot);
            }
            catch (const std::exception& e)
            {
                d.result = juce::Result::fail (e.what());
            }

            if (d.result.wasOk() && ! d.snapshot.isValid())
                d.result = juce::Result::fail ("The preset could not be read.");

            {
                const std::lock_guard<std::mutex> guard (lock);
                reading = false;
                done = std::move (d);
            }

            triggerAsyncUpdate();
        }
    }

    void handleAsyncUpdate() override { owner.deliver(); }

    PresetManager& owner;
    mutable std::mutex lock;
    std::optional<Request> pending;
    std::optional<Done> done;
    bool reading = false;
};

PresetManager::PresetManager (PresetHost& h, PresetFormat f)
    : host (h),
      format (std::move (f))
{
    scanUserPresets();

    if (auto* session = host.getSession())
        session->onAdopted = [this] (bool replacedAnEdit) { sessionAdopted (replacedAnEdit); };
}

PresetManager::~PresetManager()
{
    if (auto* session = host.getSession())
        session->onAdopted = nullptr;
    reader.reset();
}

juce::ValueTree PresetManager::snapshotFromFactory (const FactorySnapshot& preset) const
{
    juce::ValueTree t (format.presetType);
    t.setProperty (nameId, preset.name, nullptr);
    t.setProperty (categoryId, preset.category, nullptr);
    t.setProperty (versionId, format.version, nullptr);

    for (const auto& v : preset.values)
        t.setProperty (v.name, v.value, nullptr);

    return t;
}

juce::File PresetManager::getUserPresetDirectory() const
{
    if (directoryOverride() != juce::File())
        return directoryOverride();

    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
        .getChildFile ("Myzel Audio")
        .getChildFile (format.pluginName)
        .getChildFile (format.document.has_value() ? format.document->userFolderName : juce::String ("Presets"));
}

juce::File PresetManager::getFactoryDirectory() const
{
    return format.document.has_value() ? format.document->factoryFolder : juce::File();
}

void PresetManager::setUserPresetDirectoryOverride (const juce::File& directory)
{
    directoryOverride() = directory;
}

juce::ValueTree PresetManager::readPresetFile (const juce::File& file) const
{
    if (auto xml = juce::XmlDocument::parse (file))
    {
        auto tree = juce::ValueTree::fromXml (*xml);

        if (tree.hasType (format.presetType))
            return tree;
    }

    return {};
}

void PresetManager::scanUserPresets()
{
    entries.clear();

    for (const auto& f : format.factory)
        entries.push_back ({ f.name, f.category, true, {}, snapshotFromFactory (f), {} });

    if (format.document.has_value())
    {
        scanDocuments();
        return;
    }

    std::vector<Entry> user;
    const auto dir = getUserPresetDirectory();

    if (dir.isDirectory())
    {
        for (const auto& entry : juce::RangedDirectoryIterator (dir, false, "*" + fileExtension))
        {
            const auto file = entry.getFile();
            auto values = readPresetFile (file);

            if (! values.isValid())
                continue;

            auto name = values.getProperty (nameId, file.getFileNameWithoutExtension()).toString();
            user.push_back ({ name, "User", false, file, values, {} });
        }
    }

    std::sort (user.begin(), user.end(), [] (const Entry& a, const Entry& b)
    {
        return a.name.compareNatural (b.name) < 0;
    });

    for (auto& e : user)
        entries.push_back (std::move (e));
}

void PresetManager::scanDocuments()
{
    const auto& doc = *format.document;

    const auto list = [&] (const juce::File& root, bool isFactory)
    {
        if (root == juce::File() || ! root.isDirectory())
            return;

        juce::Array<juce::File> files;
        for (const auto& entry : juce::RangedDirectoryIterator (root, true, "*" + doc.fileExtension, juce::File::findFiles,
                                                                juce::File::FollowSymlinks::noCycles))
            files.add (entry.getFile());

        sortNatural (files, root);

        std::vector<Entry> found;
        for (const auto& file : files)
        {
            // The user folder inside the factory folder, or the reverse, lists each file once.
            if (isFactory == false && isFactoryFile (file))
                continue;

            if (const auto header = doc.readHeader (file))
                found.push_back ({ file.getFileNameWithoutExtension(),
                                   header->category.isNotEmpty() ? header->category : juce::String (isFactory ? "" : "User"),
                                   isFactory, file, {}, header->info });
        }

        if (! isFactory)
            std::stable_sort (found.begin(), found.end(), [] (const Entry& a, const Entry& b) { return a.name.compareNatural (b.name) < 0; });

        for (auto& e : found)
            entries.push_back (std::move (e));
    };

    list (getFactoryDirectory(), true);
    list (getUserPresetDirectory(), false);
}

bool PresetManager::isFactoryFile (const juce::File& file) const
{
    const auto factory = getFactoryDirectory();
    return factory != juce::File() && file.isAChildOf (factory);
}

juce::ValueTree PresetManager::capture() const
{
    auto& apvts = host.getState();
    juce::ValueTree t (format.presetType);
    t.setProperty (versionId, format.version, nullptr);

    for (const auto& id : parameterIds())
        if (auto* p = apvts.getParameter (id))
            t.setProperty (juce::Identifier (id), p->convertFrom0to1 (p->getValue()), nullptr);

    for (const auto& s : format.stateProperties)
        t.setProperty (s.id, host.liveState().getProperty (s.id, s.defaultValue), nullptr);

    if (format.document.has_value())
    {
        const auto child = host.liveState().getChildWithName (format.document->childType);
        t.appendChild (child.isValid() ? child.createCopy() : juce::ValueTree (format.document->childType), nullptr);
    }

    return t;
}

bool PresetManager::documentDiffers (const juce::ValueTree& snapshot) const
{
    const auto& type = format.document->childType;
    const auto wanted = snapshot.getChildWithName (type);
    const auto current = host.liveState().getChildWithName (type);
    return ! (current.isValid() && current.isEquivalentTo (wanted.isValid() ? wanted : juce::ValueTree (type)));
}

void PresetManager::replaceDocument (const juce::ValueTree& snapshot)
{
    const auto& type = format.document->childType;
    const auto wanted = snapshot.getChildWithName (type);
    auto after = wanted.isValid() ? wanted.createCopy() : juce::ValueTree (type);
    const auto current = host.liveState().getChildWithName (type);

    // An A/B switch between two sounds of one instrument rebuilds nothing.
    if (current.isValid() && current.isEquivalentTo (after))
        return;

    auto before = current.isValid() ? current.createCopy() : juce::ValueTree (type);
    host.getUndoManager().perform (new DocumentSwap (host, type, std::move (before), std::move (after)));
}

void PresetManager::sessionAdopted (bool replacedAnEdit)
{
    // What the host was told of an edit the restore ran into, told again from the session.
    host.mixLockChanged (isMixLocked());
    host.currentPresetChanged (getCurrentName(), isCurrentUserPreset());

    if (replacedAnEdit && format.document.has_value())
    {
        host.presetDocumentChanging();
        host.presetDocumentChanged();
    }
}

void PresetManager::apply (const juce::ValueTree& snapshot, const juce::String& undoName)
{
    const SessionSnapshot::Edit edit (host.getSession());

    // A sound applied meanwhile (A/B, a compiled preset) wins over a document still being read.
    if (! delivering)
    {
        ++requestedGeneration;
        pendingFile = juce::File();
    }

    auto& apvts = host.getState();
    host.getUndoManager().beginNewTransaction (undoName);

    if (format.document.has_value() && documentDiffers (snapshot))
        host.getUndoManager().perform (new DocumentGate (host));

    for (const auto& id : parameterIds())
    {
        const juce::Identifier key (id);

        if (isLockedParameter (id))
            continue;

        if (auto* p = apvts.getParameter (id))
        {
            const auto target = targetFor (snapshot, key, *p);

            if (std::abs (target - p->getValue()) > 1.0e-6f)
            {
                p->beginChangeGesture();
                p->setValueNotifyingHost (target);
                p->endChangeGesture();
            }
        }
    }

    for (const auto& s : format.stateProperties)
    {
        if (isStateLocked (s.lockId))
            continue;

        if (const auto target = snapshot.getProperty (s.id, s.defaultValue); host.liveState().getProperty (s.id) != target)
            host.liveState().setProperty (s.id, target, &host.getUndoManager());
    }

    if (format.document.has_value())
        replaceDocument (snapshot);

    host.presetApplied();
}

void PresetManager::load (int index)
{
    if (! juce::isPositiveAndBelow (index, (int) entries.size()))
        return;

    const SessionSnapshot::Edit edit (host.getSession());
    const auto e = entries[(size_t) index];

    if (format.document.has_value() && e.file != juce::File())
    {
        loadFile (e.file);
        return;
    }

    apply (e.values, "Load preset " + e.name);

    if (format.document.has_value())
    {
        setBaseline (e.values);
        setCurrentDocument (e.name, ! e.isFactory, {});
        return;
    }

    setCurrent (e.name, ! e.isFactory);
}

void PresetManager::loadFile (const juce::File& file)
{
    if (! format.document.has_value() || file == juce::File())
        return;

    if (reader == nullptr)
        reader = std::make_unique<Reader> (*this);

    pendingFile = file;
    reader->request ({ ++requestedGeneration, file, file.getFileNameWithoutExtension(), ! isFactoryFile (file) });
}

bool PresetManager::isLoading() const
{
    return pendingFile != juce::File();
}

bool PresetManager::deliverPendingLoads()
{
    if (reader == nullptr || ! reader->waitUntilRead (30000))
        return false;

    return deliver();
}

bool PresetManager::deliver()
{
    if (reader == nullptr)
        return false;

    auto done = reader->take();

    if (! done.has_value() || done->request.generation != requestedGeneration)
        return false;

    pendingFile = juce::File();

    if (done->result.failed())
    {
        lastLoadResult = done->result;
        notify();
        return false;
    }

    const SessionSnapshot::Edit edit (host.getSession());
    const auto& r = done->request;
    {
        const juce::ScopedValueSetter<bool> guard (delivering, true);
        apply (done->snapshot, "Load preset " + r.name);
    }
    setBaseline (done->snapshot);
    lastLoadResult = juce::Result::ok();
    setCurrentDocument (r.name, r.isUser, r.file);
    return true;
}

juce::File PresetManager::getCurrentFile() const
{
    if (! format.document.has_value())
        return {};

    const auto path = host.getUiState().getProperty (uistate::presetFile).toString();
    return juce::File::isAbsolutePath (path) ? juce::File (path) : juce::File();
}

void PresetManager::setCurrentDocument (const juce::String& name, bool isUser, const juce::File& file)
{
    auto ui = host.getUiState();
    ui.setProperty (uistate::presetName, name, nullptr);
    ui.setProperty (uistate::presetUser, isUser, nullptr);

    if (file != juce::File())
        ui.setProperty (uistate::presetFile, file.getFullPathName(), nullptr);
    else
        ui.removeProperty (uistate::presetFile, nullptr);

    host.currentPresetChanged (name, isUser);
    notify();
}

void PresetManager::setBaseline (const juce::ValueTree& snapshot)
{
    juce::ValueTree baseline (uistate::presetBaseline);

    for (const auto& id : parameterIds())
        if (const juce::Identifier key (id); snapshot.hasProperty (key))
            baseline.setProperty (key, snapshot.getProperty (key), nullptr);

    for (const auto& s : format.stateProperties)
        if (snapshot.hasProperty (s.id))
            baseline.setProperty (s.id, snapshot.getProperty (s.id), nullptr);

    baseline.setProperty (uistate::documentRevision, revisionText (host.documentRevision()), nullptr);

    auto ui = host.getUiState();
    if (auto existing = ui.getChildWithName (uistate::presetBaseline); existing.isValid())
        ui.removeChild (existing, nullptr);
    ui.appendChild (baseline, nullptr);
}

void PresetManager::step (int delta)
{
    const auto count = (int) entries.size();

    if (count == 0)
        return;

    auto index = getCurrentIndex();

    // A step while a document preset is still being read steps on from that one.
    if (pendingFile != juce::File())
        for (size_t i = 0; i < entries.size(); ++i)
            if (entries[i].file == pendingFile)
                index = (int) i;

    index = index < 0 ? (delta > 0 ? 0 : count - 1) : (index + delta + count) % count;
    load (index);
}

int PresetManager::getCurrentIndex() const
{
    const auto name = getCurrentName();
    const auto isUser = isCurrentUserPreset();

    // A document preset is its file: names repeat across folders.
    if (format.document.has_value())
    {
        const auto file = getCurrentFile();

        for (size_t i = 0; i < entries.size(); ++i)
            if (file != juce::File() ? entries[i].file == file
                                     : entries[i].file == juce::File() && entries[i].name == name && entries[i].isFactory != isUser)
                return (int) i;

        return -1;
    }

    for (size_t i = 0; i < entries.size(); ++i)
        if (entries[i].name == name && entries[i].isFactory != isUser)
            return (int) i;

    return -1;
}

juce::String PresetManager::getCurrentName() const
{
    // A new document instance is no preset yet, whatever file the list starts with.
    const auto fallback = entries.empty() || (format.document.has_value() && entries.front().file != juce::File())
                              ? juce::String (format.document.has_value() ? "Untitled" : "")
                              : entries.front().name;
    return host.getUiState().getProperty (uistate::presetName, fallback);
}

juce::String PresetManager::getCurrentCategory() const
{
    const auto index = getCurrentIndex();
    return index >= 0 ? entries[(size_t) index].category : juce::String();
}

bool PresetManager::isCurrentUserPreset() const
{
    return host.getUiState().getProperty (uistate::presetUser, false);
}

void PresetManager::setCurrent (const juce::String& name, bool isUser)
{
    auto ui = host.getUiState();
    ui.setProperty (uistate::presetName, name, nullptr);
    ui.setProperty (uistate::presetUser, isUser, nullptr);

    // Named without a file or a baseline, a document sound is no saved preset.
    if (format.document.has_value())
    {
        ui.removeProperty (uistate::presetFile, nullptr);
        if (auto baseline = ui.getChildWithName (uistate::presetBaseline); baseline.isValid())
            ui.removeChild (baseline, nullptr);
    }

    host.currentPresetChanged (name, isUser);
    notify();
}

void PresetManager::setOpened (const juce::String& name)
{
    if (! format.document.has_value())
        return;

    setBaseline (capture());
    setCurrentDocument (name, false, {});
}

void PresetManager::describeCurrent (juce::ValueTree& slot) const
{
    if (! format.document.has_value())
        return;

    const auto ui = host.getUiState();

    if (ui.hasProperty (uistate::presetFile))
        slot.setProperty (uistate::presetFile, ui.getProperty (uistate::presetFile), nullptr);

    if (const auto baseline = ui.getChildWithName (uistate::presetBaseline); baseline.isValid())
        slot.appendChild (baseline.createCopy(), nullptr);
}

void PresetManager::recallCurrent (const juce::ValueTree& slot)
{
    const auto name = slot.getProperty (uistate::presetName).toString();
    const auto isUser = (bool) slot.getProperty (uistate::presetUser, false);

    if (! format.document.has_value())
    {
        setCurrent (name, isUser);
        return;
    }

    auto ui = host.getUiState();
    if (auto existing = ui.getChildWithName (uistate::presetBaseline); existing.isValid())
        ui.removeChild (existing, nullptr);
    if (const auto baseline = slot.getChildWithName (uistate::presetBaseline); baseline.isValid())
        ui.appendChild (baseline.createCopy(), nullptr);

    const auto path = slot.getProperty (uistate::presetFile).toString();
    setCurrentDocument (name, isUser, juce::File::isAbsolutePath (path) ? juce::File (path) : juce::File());
}

bool PresetManager::isMixLocked() const
{
    return canLockMix() && (bool) host.getUiState().getProperty (uistate::mixLock, false);
}

void PresetManager::setMixLocked (bool shouldLock)
{
    host.getUiState().setProperty (uistate::mixLock, shouldLock, nullptr);
    host.mixLockChanged (shouldLock);
    notify();
}

bool PresetManager::isLockedParameter (const juce::String& parameterId) const
{
    return format.lockableIds.contains (parameterId) && isMixLocked();
}

bool PresetManager::isStateLocked (const juce::Identifier& lockId) const
{
    return lockId.isValid() && (bool) host.getUiState().getProperty (lockId, false);
}

void PresetManager::setStateLocked (const juce::Identifier& lockId, bool shouldLock)
{
    if (! lockId.isValid())
        return;

    host.getUiState().setProperty (lockId, shouldLock, nullptr);
    notify();
}

bool PresetManager::isModified() const
{
    if (format.document.has_value())
    {
        const auto baseline = host.getUiState().getChildWithName (uistate::presetBaseline);

        // Without a baseline the loops below compare with the defaults: a new instance.
        if (! baseline.isValid() && ! host.documentIsNew())
            return true;

        auto& apvts = host.getState();

        for (const auto& id : parameterIds())
            if (auto* p = apvts.getParameter (id); p != nullptr && ! isLockedParameter (id)
                                                    && std::abs (targetFor (baseline, juce::Identifier (id), *p) - p->getValue()) > 0.002f)
                return true;

        for (const auto& s : format.stateProperties)
            if (! isStateLocked (s.lockId) && host.liveState().getProperty (s.id, s.defaultValue) != baseline.getProperty (s.id, s.defaultValue))
                return true;

        return baseline.isValid() && baseline.getProperty (uistate::documentRevision).toString() != revisionText (host.documentRevision());
    }

    const auto index = getCurrentIndex();

    if (index < 0)
        return true;

    const auto& values = entries[(size_t) index].values;
    auto& apvts = host.getState();

    for (const auto& id : parameterIds())
    {
        const juce::Identifier key (id);

        if (isLockedParameter (id))
            continue;

        if (auto* p = apvts.getParameter (id))
            if (std::abs (targetFor (values, key, *p) - p->getValue()) > 0.002f)
                return true;
    }

    for (const auto& s : format.stateProperties)
        if (! isStateLocked (s.lockId) && host.liveState().getProperty (s.id, s.defaultValue) != values.getProperty (s.id, s.defaultValue))
            return true;

    return false;
}

juce::File PresetManager::fileFor (const juce::String& name) const
{
    return getUserPresetDirectory().getChildFile (juce::File::createLegalFileName (name.trim())
                                                  + (format.document.has_value() ? format.document->fileExtension : fileExtension));
}

bool PresetManager::userPresetExists (const juce::String& name) const
{
    for (const auto& e : entries)
        if (! e.isFactory && e.name.equalsIgnoreCase (name.trim()))
            return true;

    return fileFor (name).existsAsFile();
}

juce::Result PresetManager::saveUserPreset (const juce::String& rawName)
{
    const auto name = rawName.trim();

    if (name.isEmpty())
        return juce::Result::fail ("Please enter a name.");

    const auto dir = getUserPresetDirectory();

    if (! dir.isDirectory() && ! dir.createDirectory())
        return juce::Result::fail ("Could not create " + dir.getFullPathName());

    if (format.document.has_value())
        return writeDocument (fileFor (name));

    auto tree = capture();
    tree.setProperty (nameId, name, nullptr);
    tree.setProperty (categoryId, "User", nullptr);

    const auto xml = tree.createXml();

    if (xml == nullptr || ! xml->writeTo (fileFor (name)))
        return juce::Result::fail ("Could not write the preset file.");

    scanUserPresets();
    setCurrent (name, true);
    return juce::Result::ok();
}

juce::Result PresetManager::saveCurrent()
{
    if (! format.document.has_value())
        return juce::Result::fail ("This plugin's presets are saved by name.");

    const auto file = getCurrentFile();

    if (file == juce::File())
        return juce::Result::fail ("This sound has no file yet: use Save as.");

    return writeDocument (file);
}

juce::Result PresetManager::saveAs (const juce::File& target)
{
    if (! format.document.has_value())
        return juce::Result::fail ("This plugin's presets are saved by name.");

    if (target == juce::File())
        return juce::Result::fail ("Please choose a file.");

    const auto& ext = format.document->fileExtension;
    const auto file = target.hasFileExtension (ext) ? target : target.withFileExtension (ext);

    if (! file.getParentDirectory().isDirectory() && ! file.getParentDirectory().createDirectory())
        return juce::Result::fail ("Could not create " + file.getParentDirectory().getFullPathName());

    return writeDocument (file);
}

juce::Result PresetManager::writeDocument (const juce::File& file)
{
    if (isFactoryFile (file))
        return juce::Result::fail ("Factory presets cannot be overwritten: use Save as.");

    if (const auto result = format.document->write (file); result.failed())
        return result;

    // The host's save may rewrite the document (its new path), so the baseline is taken after it.
    setBaseline (capture());
    scanUserPresets();
    setCurrentDocument (file.getFileNameWithoutExtension(), true, file);
    return juce::Result::ok();
}

juce::Result PresetManager::renameUserPreset (int index, const juce::String& rawName)
{
    const auto name = rawName.trim();

    if (! juce::isPositiveAndBelow (index, (int) entries.size()) || entries[(size_t) index].isFactory)
        return juce::Result::fail ("Factory presets cannot be renamed.");

    if (name.isEmpty())
        return juce::Result::fail ("Please enter a name.");

    auto entry = entries[(size_t) index];

    // A document preset is renamed by its file, in its own folder: its relative sample paths stay valid.
    if (format.document.has_value())
    {
        const auto target = entry.file.getSiblingFile (juce::File::createLegalFileName (name) + format.document->fileExtension);

        if (target.exists() && target != entry.file)
            return juce::Result::fail ("A preset called \"" + name + "\" already exists.");

        if (target != entry.file && ! entry.file.moveFileTo (target))
            return juce::Result::fail ("Could not rename the preset file.");

        const auto wasCurrent = getCurrentIndex() == index;
        scanUserPresets();

        if (wasCurrent)
            setCurrentDocument (target.getFileNameWithoutExtension(), true, target);
        else
            notify();

        return juce::Result::ok();
    }

    auto tree = entry.values.createCopy();
    tree.setProperty (nameId, name, nullptr);

    const auto target = fileFor (name);

    if (target.existsAsFile() && target != entry.file)
        return juce::Result::fail ("A preset called \"" + name + "\" already exists.");

    const auto xml = tree.createXml();

    if (xml == nullptr || ! xml->writeTo (target))
        return juce::Result::fail ("Could not write the preset file.");

    if (entry.file != target)
        entry.file.deleteFile();

    const auto wasCurrent = getCurrentIndex() == index;
    scanUserPresets();

    if (wasCurrent)
        setCurrent (name, true);
    else
        notify();

    return juce::Result::ok();
}

juce::Result PresetManager::deleteUserPreset (int index)
{
    if (! juce::isPositiveAndBelow (index, (int) entries.size()) || entries[(size_t) index].isFactory)
        return juce::Result::fail ("Factory presets cannot be deleted.");

    if (! entries[(size_t) index].file.deleteFile())
        return juce::Result::fail ("Could not delete the preset file.");

    const auto wasCurrent = getCurrentIndex() == index;
    scanUserPresets();

    // The sound stays as it is; it is simply no longer a saved preset.
    if (wasCurrent)
        setCurrent ("Untitled", true);
    else
        notify();

    return juce::Result::ok();
}

void PresetManager::notify()
{
    if (onChange != nullptr)
        onChange();
}

} // namespace myzel::plugin
