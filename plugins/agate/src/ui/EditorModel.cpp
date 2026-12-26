#include "ui/EditorModel.h"

#include "dsp/build/Quick.h"
#include "plugin/Browser.h"
#include "plugin/InstrumentBuilder.h"
#include "plugin/PluginProcessor.h"
#include "plugin/Presets.h"
#include "ui/AgateController.h"
#include "ui/UiState.h"

#include <algorithm>

namespace agate::ui
{

namespace
{
    bool contains (const std::vector<juce::String>& ids, const juce::String& id)
    {
        return std::find (ids.begin(), ids.end(), id) != ids.end();
    }
}

EditorModel::EditorModel (AgateProcessor& p, AgateController& c) : proc (p), ctrl (c), alive (std::make_shared<EditorModel*> (this))
{
    tele.voices.reserve ((size_t) engine::maxPoolVoices);
    proc.getUndoManager().addChangeListener (this);
    builder().beforeCommit = [this] { operationCommitting(); };
    readInstrument();
    hostRevision = proc.getInstrumentHost().revision();
    loadGeneration = proc.getInstrumentHost().loadGeneration();
    sessionRestored();
    readTelemetry();
}

EditorModel::~EditorModel()
{
    alive.reset();
    endGesture();
    builder().beforeCommit = nullptr;
    for (int k = 0; k < 128; ++k)
        while (sounding[(size_t) k] > 0)
            playKey (k, 0.0f, false);
    proc.getUndoManager().removeChangeListener (this);
    if (browserOwner != nullptr)
    {
        // The preview belongs to the open Browser: a closed window leaves nothing that could stop it.
        browserOwner->stopPreview();
        browserOwner->setListener (nullptr);
    }
}

//==============================================================================
void EditorModel::tick (double)
{
    auto& host = proc.getInstrumentHost();

    flushGesture();

    const auto nowLoading = host.isLoading();
    if (nowLoading != loading)
    {
        loading = nowLoading;
        pending |= loadChanged;
        if (loading)
            dropGesture();
    }

    // The history moves on every operation's commit, undo and redo; the host's revision on every apply.
    const auto rev = host.revision();
    const auto generation = host.loadGeneration();
    const auto historyMoved = historySeen != historyCount;
    if (! gesture.has_value() && (rev != hostRevision || historyMoved || generation != loadGeneration))
    {
        historySeen = historyCount;
        const auto loaded = generation != loadGeneration;
        const auto stepped = std::exchange (steppedHistory, false);    // the first re-read after an undo or redo is its
        const auto wasEmpty = hasNoZones (data);
        hostRevision = rev;
        loadGeneration = generation;
        readInstrument();

        if (loaded)
        {
            sessionRestored();
            pending |= loadChanged;
        }
        else if (wasEmpty && ! stepped)
            showQuickIfOneSound();
        validateSelection();
    }

    readTelemetry();
    checkSaveReport();

    for (auto it = followed.begin(); it != followed.end();)
    {
        if (auto op = it->lock(); op != nullptr && ! op->finished())
            ++it;
        else
            it = followed.erase (it);
    }

    if (pending != 0)
    {
        const auto changes = std::exchange (pending, 0u);
        listeners.call ([changes] (Listener& l) { l.modelChanged (changes); });
    }
}

void EditorModel::readInstrument()
{
    auto& host = proc.getInstrumentHost();
    auto latest = host.latestInstrument();
    auto file = host.latestDocumentFile();

    const auto newLocations = host.sampleLocations();
    const auto locationsChanged = newLocations.size() != locations.size()
                                  || ! std::equal (newLocations.begin(), newLocations.end(), locations.begin(),
                                                   [] (const auto& a, const auto& b)
                                                   { return a.sampleId == b.sampleId && a.status == b.status; });
    if (locationsChanged)
    {
        locations = newLocations;
        missing = (int) std::count_if (locations.begin(), locations.end(),
                                       [] (const auto& l) { return l.status != formats::SampleStatus::found; });
        pending |= loadChanged;
    }

    if (latest == data && file == docFile)
        return;

    data = std::move (latest);
    docFile = std::move (file);
    ++revision;
    pending |= instrumentChanged;
}

void EditorModel::catchUp()
{
    if (gesture.has_value())
        return;
    readInstrument();
    validateSelection();
}

formats::SampleStatus EditorModel::sampleStatus (const juce::String& sampleId) const noexcept
{
    for (const auto& l : locations)
        if (l.sampleId == sampleId)
            return l.status;
    return formats::SampleStatus::found;
}

juce::String EditorModel::relinkItemText() const
{
    if (missing <= 0)
        return {};
    return "Relink " + juce::String (missing) + (missing == 1 ? " missing sample..." : " missing samples...");
}

void EditorModel::readTelemetry()
{
    const auto& t = proc.getTelemetry();
    tele.activeVoices = t.activeVoices.load (std::memory_order_relaxed);
    tele.polyphony = t.polyphony.load (std::memory_order_relaxed);
    tele.memoryBytes = t.memoryBytes.load (std::memory_order_relaxed);
    tele.underruns = t.underruns.load (std::memory_order_relaxed);
    tele.hardUnderruns = t.hardUnderruns.load (std::memory_order_relaxed);
    tele.heldKeys = proc.heldKeys();
    tele.keySwitch = engine::EngineTelemetry::keyOf (t.keySwitch.load (std::memory_order_relaxed));

    tele.voices.clear();
    for (const auto& v : t.voices)
    {
        const auto packed = v.zoneAndFrame.load (std::memory_order_relaxed);
        if (packed == 0)
            continue;
        tele.voices.push_back ({ engine::VoiceTelemetry::zoneOf (packed), engine::VoiceTelemetry::frameOf (packed),
                                 v.level.load (std::memory_order_relaxed) });
    }
}

int EditorModel::Telemetry::voicesOn (engine::Handle zone) const noexcept
{
    if (zone == engine::noHandle)
        return 0;
    return (int) std::count_if (voices.begin(), voices.end(), [zone] (const Voice& v) { return v.zone == zone; });
}

std::pair<const engine::Group*, const engine::Zone*> EditorModel::findZone (const juce::String& id) const noexcept
{
    for (const auto& g : data.groups)
        for (const auto& z : g.zones)
            if (z.id == id)
                return { &g, &z };
    return { nullptr, nullptr };
}

//==============================================================================
void EditorModel::setScope (engine::UiScope s)
{
    if (s == currentScope)
        return;
    endGesture();
    currentScope = s;
    storeSelection();
    pending |= scopeChanged;
}

void EditorModel::selectGroups (std::vector<juce::String> ids)
{
    ids.erase (std::remove_if (ids.begin(), ids.end(), [this] (const auto& id) { return data.findGroup (id) == nullptr; }),
               ids.end());

    std::vector<juce::String> keptZones;
    for (const auto& z : zones)
        if (auto [g, zone] = findZone (z); g != nullptr && contains (ids, g->id))
            keptZones.push_back (z);

    if (ids == groups && keptZones == zones)
        return;

    groups = std::move (ids);
    zones = std::move (keptZones);
    storeSelection();
    pending |= selectionChanged;
}

void EditorModel::selectZones (std::vector<juce::String> ids)
{
    ids.erase (std::remove_if (ids.begin(), ids.end(), [this] (const auto& id) { return findZone (id).second == nullptr; }),
               ids.end());

    auto newGroups = groups;
    if (! ids.empty())
    {
        const auto* g = findZone (ids.front()).first;
        newGroups.erase (std::remove (newGroups.begin(), newGroups.end(), g->id), newGroups.end());
        newGroups.insert (newGroups.begin(), g->id);
    }

    if (ids == zones && newGroups == groups)
        return;

    zones = std::move (ids);
    groups = std::move (newGroups);
    storeSelection();
    pending |= selectionChanged;
}

const engine::Group* EditorModel::focusGroup() const noexcept
{
    if (! groups.empty())
        if (const auto* g = data.findGroup (groups.front()))
            return g;
    if (const auto* z = focusZone(); z != nullptr)
        return findZone (z->id).first;
    return data.groups.empty() ? nullptr : &data.groups.front();
}

const engine::Zone* EditorModel::focusZone() const noexcept
{
    return zones.empty() ? nullptr : findZone (zones.front()).second;
}

void EditorModel::validateSelection()
{
    auto g = groups;
    auto z = zones;
    g.erase (std::remove_if (g.begin(), g.end(), [this] (const auto& id) { return data.findGroup (id) == nullptr; }), g.end());
    z.erase (std::remove_if (z.begin(), z.end(), [this] (const auto& id) { return findZone (id).second == nullptr; }), z.end());

    if (g == groups && z == zones)
        return;

    groups = std::move (g);
    zones = std::move (z);
    storeSelection();
    pending |= selectionChanged;
}

void EditorModel::storeSelection()
{
    auto tree = uiState();
    tree.setProperty (uistate::scope, uistate::toString (currentScope), nullptr);
    tree.setProperty (uistate::selectedGroups, uistate::joinIds (groups), nullptr);
    tree.setProperty (uistate::selectedZones, uistate::joinIds (zones), nullptr);
}

void EditorModel::sessionRestored()
{
    dropGesture();
    const auto tree = uiState();
    const auto s = uistate::scopeFromString (tree[uistate::scope].toString());
    auto g = uistate::splitIds (tree[uistate::selectedGroups].toString());
    auto z = uistate::splitIds (tree[uistate::selectedZones].toString());

    if (s != currentScope)
        pending |= scopeChanged;
    if (g != groups || z != zones)
        pending |= selectionChanged;

    currentScope = s;
    groups = std::move (g);
    zones = std::move (z);
    pending |= uiStateChanged;
    validateSelection();
}

//==============================================================================
void EditorModel::playKey (int key, float velocity, bool on)
{
    if (key < 0 || key > 127)
        return;
    auto& count = sounding[(size_t) key];
    if (on)
    {
        if (proc.playEditorNote (key, velocity, true))
            ++count;
    }
    else if (count > 0)
    {
        --count;
        proc.playEditorNote (key, 0.0f, false);     // never refused: a full queue keeps the off for the next block
    }
}

bool EditorModel::refuseWhileLoading()
{
    if (! proc.getInstrumentHost().isLoading())
        return false;
    ctrl.flash ("Loading", "The instrument is still loading; edit it once it has.");
    return true;
}

bool EditorModel::edit (const juce::String& name, const std::function<void (engine::Instrument&)>& mutate)
{
    endGesture();
    if (refuseWhileLoading())
        return false;

    // From the host's newest data, not this frame's copy: an operation may have committed since the frame began.
    auto before = proc.getInstrumentData();
    auto after = before;
    mutate (after);
    if (after == before)
        return false;

    if (! builder().commitEdit (name, before, after, false))
        return false;

    const auto wasEmpty = hasNoZones (before);
    data = std::move (after);
    ++revision;
    pending |= instrumentChanged;
    historySeen = historyCount;
    hostRevision = proc.getInstrumentHost().revision();
    if (wasEmpty)
        showQuickIfOneSound();
    return true;
}

bool EditorModel::hasNoZones (const engine::Instrument& i)
{
    return std::all_of (i.groups.begin(), i.groups.end(), [] (const engine::Group& g) { return g.zones.empty(); });
}

void EditorModel::showQuickIfOneSound()
{
    // A drop, a take or an edit into an empty instrument that leaves one sound shows it in Quick (PLAN.md, Two depths).
    if (view() == engine::UiView::quick)
        return;
    if (const auto q = build::quickView (data); q.has_value() && q->sampleId.isNotEmpty())
        setView (engine::UiView::quick);
}

bool EditorModel::beginGesture (const juce::String& name)
{
    endGesture();
    gestureCut = false;
    if (refuseWhileLoading())
        return false;
    auto base = proc.getInstrumentData();
    gesture = Gesture { name, base, base, proc.getInstrumentHost().loadGeneration(), true };
    return true;
}

void EditorModel::gestureEdit (const std::function<void (engine::Instrument&)>& mutate)
{
    if (! gesture.has_value())
        return;

    auto next = gesture->before;
    mutate (next);
    if (next == gesture->latest)
        return;

    gesture->latest = std::move (next);
    gesture->posted = false;
    data = gesture->latest;
    ++revision;
    pending |= instrumentChanged;
}

bool EditorModel::gestureReplaced() const
{
    const auto& host = proc.getInstrumentHost();
    return gesture.has_value() && (host.isLoading() || host.loadGeneration() != gesture->loadGeneration);
}

void EditorModel::dropGesture()
{
    // A load replaces whatever the drag was making; committed, the drag would replace the load.
    if (! gesture.has_value())
        return;
    gesture.reset();
    gestureCut = true;
}

void EditorModel::flushGesture()
{
    if (gestureReplaced())
        dropGesture();
    if (! gesture.has_value() || gesture->posted)
        return;
    proc.setInstrumentData (gesture->latest, docFile);
    gesture->posted = true;
}

void EditorModel::endGesture()
{
    flushGesture();
    gestureCut = false;
    if (! gesture.has_value())
        return;

    auto g = std::move (*gesture);
    gesture.reset();
    builder().commitEdit (g.name, std::move (g.before), std::move (g.latest), true);
    historySeen = historyCount;
    hostRevision = proc.getInstrumentHost().revision();
}

void EditorModel::operationCommitting()
{
    // The drag's step goes into the history before the operation's, which then builds on what the drag posted.
    if (! gesture.has_value())
        return;
    const auto name = gesture->name;
    endGesture();
    gestureCut = true;
    ctrl.flash (name, "An operation changed the instrument: the drag ends here.");
}

//==============================================================================
InstrumentBuilder& EditorModel::builder() { return proc.getBuilder(); }

Browser& EditorModel::browser()
{
    if (browserOwner == nullptr)
        browserOwner = std::make_unique<Browser> (proc);
    return *browserOwner;
}

std::shared_ptr<build::Operation> EditorModel::follow (std::shared_ptr<build::Operation> op)
{
    if (op == nullptr)
        return op;

    followed.push_back (op);
    std::weak_ptr<build::Operation> weak = op;
    std::weak_ptr<EditorModel*> self = alive;
    op->afterFinish ([self, weak]
    {
        // The operation outlives the editor (the builder keeps it): a closed editor hears nothing.
        const auto model = self.lock();
        const auto o = weak.lock();
        if (model == nullptr || o == nullptr)
            return;
        auto& m = **model;
        if (o->status() == build::Operation::Status::failed)
            m.ctrl.flash (o->name(), o->error());
        else if (! o->notes().isEmpty())
            m.ctrl.flash (o->name(), o->notes().joinIntoString ("; "));
        m.pending |= instrumentChanged;
    });
    return op;
}

float EditorModel::operationProgress() const
{
    for (auto it = followed.rbegin(); it != followed.rend(); ++it)
        if (auto op = it->lock(); op != nullptr && ! op->finished())
            return op->progress();
    return -1.0f;
}

juce::String EditorModel::operationName() const
{
    for (auto it = followed.rbegin(); it != followed.rend(); ++it)
        if (auto op = it->lock(); op != nullptr && ! op->finished())
            return op->name();
    return {};
}

//==============================================================================
juce::ValueTree EditorModel::uiState() const { return proc.getPresets().getUiState(); }

juce::var EditorModel::uiValue (const juce::Identifier& key, const juce::var& fallback) const
{
    const auto tree = uiState();
    return tree.hasProperty (key) ? tree[key] : fallback;
}

void EditorModel::setUiValue (const juce::Identifier& key, const juce::var& value)
{
    auto tree = uiState();
    if (tree[key] == value && tree.hasProperty (key))
        return;
    tree.setProperty (key, value, nullptr);
    pending |= uiStateChanged;
}

engine::UiView EditorModel::view() const
{
    return uistate::viewFromString (uiValue (uistate::displayView, "map").toString(), engine::UiView::map);
}

void EditorModel::setView (engine::UiView v)
{
    endGesture();
    setUiValue (uistate::displayView, uistate::toString (v));
}

void EditorModel::checkSaveReport()
{
    // The host's save runs on its own thread; a look every half second is enough for its warning (Settled 56).
    if (--saveReportCountdown > 0)
        return;
    saveReportCountdown = 30;

    const auto report = proc.lastSaveReport();
    const auto signature = report.items.size() + (report.result.failed() ? 1000u : 0u);
    if (signature == saveReportSeen)
        return;
    saveReportSeen = signature;

    juce::String title, message;
    if (report.result.failed())
    {
        title = "Session not saved whole";
        message = report.result.getErrorMessage();
    }
    else if (! report.items.empty())
    {
        // Named by the instrument's sample names where the report has an ID, by the file's name otherwise.
        juce::StringArray names;
        for (const auto& item : report.items)
        {
            const auto* ref = data.findSample (item.where);
            names.addIfNotAlreadyThere (ref != nullptr ? ref->name : juce::File (item.where).getFileName());
        }
        const auto shown = std::min (names.size(), 4);
        auto list = names.joinIntoString (", ", 0, shown);
        if (names.size() > shown)
            list << " and " << (names.size() - shown) << " more";
        title = "Samples left out of the session";
        message = juce::String (names.size()) + (names.size() == 1 ? " sample was" : " samples were")
                + " missing, changed or unreadable when the host saved, so the session refers to "
                + (names.size() == 1 ? "its file" : "their files") + " instead of holding " + (names.size() == 1 ? "it" : "them")
                + ": " + list + ". Relink them and save the session again to embed them.";
    }
    else
        return;

    ctrl.flash (title, message);
    if (onWarning != nullptr)
        onWarning (title, message);
}

} // namespace agate::ui
