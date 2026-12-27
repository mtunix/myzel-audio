#include "ui/views/wave/WaveView.h"

#include "dsp/build/ClientPort.h"
#include "dsp/build/ZoneAnalysis.h"
#include "dsp/flex/Flex.h"
#include "plugin/InstrumentBuilder.h"
#include "ui/Theme.h"
#include "ui/UiState.h"
#include "ui/views/wave/WaveInspector.h"
#include "ui/views/wave/WaveMarkers.h"
#include "ui/views/wave/WavePanes.h"
#include "ui/views/wave/WavePlot.h"

namespace agate::ui
{

namespace
{
    constexpr int paneHeight = 146, paneGap = 16, sideMargin = 16, minimumWaveHeight = 150;
    constexpr std::int64_t minimumSpan = 64;
    constexpr double candidateDelay = 0.25;        // a zone must stay shown this long before its loops are searched
    constexpr size_t candidateCacheSize = 32;
}

WaveView::WaveView (EditorModel& m) : View (m)
{
    setOpaque (true);
    setTitle ("Wave");

    plot = std::make_unique<WavePlot> (*this);
    seam = std::make_unique<WaveSeamPane> (*this);
    list = std::make_unique<WaveCandidateList> (*this);
    inspector = std::make_unique<WaveInspector> (*this);

    addAndMakeVisible (*plot);
    addAndMakeVisible (*seam);
    addAndMakeVisible (*list);
    plot->setExplicitFocusOrder (1);
    list->setExplicitFocusOrder (2);

    refreshZone();
}

WaveView::~WaveView()
{
    if (model.inGesture())
        model.endGesture();
    inspector.reset();
    list.reset();
    seam.reset();
    plot.reset();
}

//==============================================================================
const engine::Zone* WaveView::zone() const noexcept
{
    return shownId.isEmpty() ? nullptr : model.findZone (shownId).second;
}

const engine::Group* WaveView::group() const noexcept
{
    return shownId.isEmpty() ? nullptr : model.findZone (shownId).first;
}

std::optional<stream::SampleSource> WaveView::source() const
{
    const auto* z = zone();
    if (z == nullptr || z->sampleId.isEmpty())
        return std::nullopt;
    const auto* ref = model.instrument().findSample (z->sampleId);
    if (ref == nullptr)
        return std::nullopt;

    for (const auto& l : model.sampleLocations())
        if (l.sampleId == z->sampleId)
            return l.status == formats::SampleStatus::found ? std::optional<stream::SampleSource> ({ l.file, ref->container, l.fingerprint })
                                                            : std::nullopt;
    return std::nullopt;
}

std::int64_t WaveView::fileFrames() const noexcept
{
    if (data != nullptr)
        return data->frames;
    if (const auto* z = zone())
        if (const auto* ref = model.instrument().findSample (z->sampleId); ref != nullptr && ref->info.has_value())
            return ref->info->frames;
    return 0;
}

double WaveView::fileRate() const noexcept
{
    if (data != nullptr)
        return data->rate;
    if (const auto* z = zone())
        if (const auto* ref = model.instrument().findSample (z->sampleId); ref != nullptr && ref->info.has_value())
            return ref->info->rate;
    return 0.0;
}

juce::String WaveView::audioStatus() const
{
    const auto* z = zone();
    if (z == nullptr || data != nullptr)
        return {};
    if (z->sampleId.isEmpty())
        return "This zone has no sample.";

    const auto src = source();
    if (! src.has_value())
    {
        for (const auto& l : model.sampleLocations())
            if (l.sampleId == z->sampleId && l.status == formats::SampleStatus::changed)
                return "The sample's file has changed since it was saved: Relink finds it, or takes the changed file.";
        return "The sample is missing: Relink searches your folders for it.";
    }
    if (const auto why = peakCache->failure (*src); why.isNotEmpty())
        return why + ".";
    return juce::String::fromUTF8 ("Reading the sample\xe2\x80\xa6");
}

juce::String WaveView::flexStatus() const
{
    const auto* z = zone();
    if (z == nullptr || ! z->flex.has_value() || ! z->flex->enabled || fileRate() <= 0.0 || flex::acceptsFileRate (fileRate()))
        return {};
    return flex::fileRateRefusal (fileRate()) + ".";
}

bool WaveView::sampleUnavailable() const
{
    const auto* z = zone();
    return z != nullptr && z->sampleId.isNotEmpty() && ! source().has_value();
}

bool WaveView::snapOn() const
{
    return (bool) model.uiValue (uistate::snap, true);
}

//==============================================================================
void WaveView::setVisibleRange (juce::Range<std::int64_t> r)
{
    const auto frames = fileFrames();
    if (frames <= 0)
        return;

    const auto span = juce::jlimit (std::min (minimumSpan, frames), frames, r.getLength());
    const auto start = juce::jlimit<std::int64_t> (0, frames - span, r.getStart());
    const juce::Range<std::int64_t> next (start, start + span);
    if (next == visible)
        return;

    visible = next;
    rangeFromUser = visible != juce::Range<std::int64_t> (0, frames);
    storeRange();
}

void WaveView::zoomAround (std::int64_t frame, double factor)
{
    if (visible.isEmpty())
        return;
    const auto span = (double) visible.getLength() * factor;
    const auto ratio = (double) (frame - visible.getStart()) / (double) visible.getLength();
    const auto start = (double) frame - ratio * span;
    setVisibleRange ({ (std::int64_t) std::llround (start), (std::int64_t) std::llround (start + span) });
}

void WaveView::storeRange()
{
    const auto whole = ! rangeFromUser;
    model.setUiValue (uistate::waveStart, whole ? (juce::int64) 0 : (juce::int64) visible.getStart());
    model.setUiValue (uistate::waveEnd, whole ? (juce::int64) 0 : (juce::int64) visible.getEnd());
}

juce::String WaveView::zoomText() const
{
    const auto rate = fileRate();
    if (visible.isEmpty() || rate <= 0.0)
        return {};

    const auto a = (double) visible.getStart() / rate, b = (double) visible.getEnd() / rate;
    const auto span = b - a;
    const auto decimals = span >= 4.0 ? 0 : span >= 0.4 ? 1 : span >= 0.04 ? 2 : 3;
    const auto text = [decimals] (double s) { return decimals == 0 ? juce::String (juce::roundToInt (s)) : juce::String (s, decimals); };
    return text (a) + juce::String::fromUTF8 (" \xe2\x80\x93 ") + text (b) + " s";
}

juce::PopupMenu WaveView::zoomMenu()
{
    juce::PopupMenu m;
    const auto* z = zone();
    const auto frames = fileFrames();
    m.addItem (1, "Whole file", frames > 0, frames > 0 && visible == juce::Range<std::int64_t> (0, frames));
    m.addItem (2, "The zone", z != nullptr && frames > 0);
    m.addItem (3, "The loop", z != nullptr && wave::loops (*z) && frames > 0);
    m.addSeparator();
    m.addItem (4, "Zoom in", ! visible.isEmpty());
    m.addItem (5, "Zoom out", ! visible.isEmpty());
    return m;
}

void WaveView::zoomChosen (int itemId)
{
    const auto* z = zone();
    const auto frames = fileFrames();
    if (frames <= 0)
        return;

    switch (itemId)
    {
        case 1: setVisibleRange ({ 0, frames }); break;
        case 2:
            if (z != nullptr)
                setVisibleRange ({ z->start, wave::regionEnd (*z, frames) });
            break;
        case 3:
            if (z != nullptr && wave::loops (*z))
            {
                // The loop with a sixth of its length either side, so both markers stay clear of the edges.
                const auto s = wave::markerFrame (*z, wave::Marker::loopStart, frames);
                const auto e = wave::markerFrame (*z, wave::Marker::loopEnd, frames);
                const auto margin = (e - s) / 6;
                setVisibleRange ({ s - margin, e + margin });
            }
            break;
        case 4: zoomAround (visible.getStart() + visible.getLength() / 2, 0.5); break;
        case 5: zoomAround (visible.getStart() + visible.getLength() / 2, 2.0); break;
        default: break;
    }
    model.changed (EditorModel::uiStateChanged);
}

//==============================================================================
bool WaveView::editZone (const juce::String& name, const std::function<void (engine::Zone&)>& fn)
{
    if (shownId.isEmpty())
        return false;
    return model.edit (name, [id = shownId, fn] (engine::Instrument& instrument)
    {
        for (auto& g : instrument.groups)
            for (auto& z : g.zones)
                if (z.id == id)
                    fn (z);
    });
}

bool WaveView::beginZoneGesture (const juce::String& name)
{
    return ! shownId.isEmpty() && model.beginGesture (name);
}

void WaveView::zoneGestureEdit (const std::function<void (engine::Zone&)>& fn)
{
    model.gestureEdit ([id = shownId, fn] (engine::Instrument& instrument)
    {
        for (auto& g : instrument.groups)
            for (auto& z : g.zones)
                if (z.id == id)
                    fn (z);
    });
}

//==============================================================================
juce::String WaveView::candidateKey() const
{
    const auto* z = zone();
    const auto src = source();
    if (z == nullptr || ! src.has_value())
        return {};
    return src->file.getFullPathName() + "|" + src->container.entry + "|" + juce::String (src->container.index) + "|" + juce::String (src->container.pair) + "|"
         + juce::String (src->fingerprint.size) + "|"
         + juce::String::toHexString ((juce::int64) src->fingerprint.xxh64) + "|" + juce::String (z->start) + "|" + juce::String (z->end);
}

const analysis::LoopResult* WaveView::candidates() const noexcept
{
    const auto it = candidateCache.find (candidateKey());
    return it != candidateCache.end() && it->second.result.has_value() ? &*it->second.result : nullptr;
}

juce::String WaveView::candidatesStatus() const
{
    const auto* z = zone();
    if (z == nullptr)
        return {};
    const auto key = candidateKey();
    if (key.isEmpty())
        return "the sample is missing";
    if (const auto it = candidateCache.find (key); it != candidateCache.end())
        return it->second.result.has_value() ? juce::String() : it->second.why;
    return juce::String::fromUTF8 ("finding loops\xe2\x80\xa6");
}

int WaveView::chosenCandidate() const noexcept
{
    const auto* z = zone();
    const auto* result = candidates();
    if (z == nullptr || result == nullptr || ! wave::loops (*z))
        return -1;
    for (size_t i = 0; i < result->candidates.size(); ++i)
        if (result->candidates[i].start == z->loop.start && result->candidates[i].end == z->loop.end)
            return (int) i;
    return -1;
}

void WaveView::setPreviewCandidate (int index)
{
    preview = index;
}

void WaveView::chooseCandidate (int index)
{
    const auto* result = candidates();
    if (result == nullptr || index < 0 || index >= (int) result->candidates.size())
        return;

    // As the Auto-loop operation writes a candidate (build::autoLoopOf), keeping the user's play to end.
    const auto c = result->candidates[(size_t) index];
    editZone ("Choose loop candidate", [c] (engine::Zone& z)
    {
        const auto playToEnd = z.loop.playToEndOnRelease;
        z.loop = {};
        z.loop.mode = engine::LoopMode::forward;
        z.loop.start = c.start;
        z.loop.end = c.end;
        z.loop.crossfade = c.crossfade;
        z.loop.crossfadeShape = engine::LoopCrossfadeShape::correlated;
        z.loop.crossfadeR = c.r;
        z.loop.playToEndOnRelease = playToEnd;
    });
}

void WaveView::pollCandidates (double dt)
{
    if (client != nullptr)
        client->deliver();

    const auto key = candidateKey();
    if (key.isEmpty() || candidateCache.count (key) != 0 || (candidateJob != 0 && requestedKey == key))
    {
        candidateWait = 0.0;
        return;
    }

    if (candidateJob != 0)
    {
        client->cancel (candidateJob);
        candidateJob = 0;
    }

    candidateWait += dt;
    if (candidateWait < candidateDelay)
        return;
    candidateWait = 0.0;

    const auto* z = zone();
    const auto* ref = model.instrument().findSample (z->sampleId);
    const auto src = source();
    if (z == nullptr || ref == nullptr || ! src.has_value())
        return;

    // The request the Auto-loop operation makes (build/ZoneAnalysis.cpp), so the list ranks what it would apply.
    analysis::JobRequest request;
    request.sample = *ref;
    request.sample.absolutePath = src->file.getFullPathName();
    request.kinds = analysis::pitch | analysis::loop;
    request.options = model.builder().context().options;
    request.start = z->start;
    request.end = z->end;

    if (client == nullptr)
        client = std::make_unique<analysis::Client> (build::sharedAnalysisService());

    requestedKey = key;
    candidateJob = client->submit (std::move (request), [this, key] (const analysis::JobResult& r)
    {
        if (r.id == candidateJob)
            candidateJob = 0;
        if (r.status == analysis::JobResult::Status::cancelled)
            return;

        if (candidateCache.size() >= candidateCacheSize)
            candidateCache.erase (candidateCache.begin());
        auto& entry = candidateCache[key];
        if (r.status == analysis::JobResult::Status::done && r.loop.has_value())
            entry.result = *r.loop;
        else if (r.status == analysis::JobResult::Status::done)
            entry.result = analysis::LoopResult {};
        else
            entry.why = r.why.isNotEmpty() ? r.why : juce::String ("no loop found");
    });
}

//==============================================================================
void WaveView::runZoneJob (int job)
{
    if (shownId.isEmpty())
        return;
    operation = model.follow (model.builder().analyseZones ({ shownId }, (build::ZoneJob) job));
}

void WaveView::cropToNewFile()
{
    if (shownId.isEmpty())
        return;
    operation = model.follow (model.builder().cropToNewFile (shownId));
}

const build::Operation* WaveView::runningOperation() const noexcept
{
    return operation.get();
}

//==============================================================================
void WaveView::refreshZone()
{
    juce::String id;
    if (const auto* z = model.focusZone())
        id = z->id;
    else if (const auto stored = model.uiValue (uistate::waveZone, {}).toString(); model.findZone (stored).second != nullptr)
        id = stored;

    if (id == shownId)
        return;

    const auto restoring = id.isNotEmpty() && id == model.uiValue (uistate::waveZone, {}).toString();
    model.endGesture();
    shownId = id;
    shownSampleKey.clear();
    data.reset();
    heads.clear();
    preview = -1;
    visible = {};
    rangeFromUser = false;

    if (restoring)
    {
        const auto s = (std::int64_t) (juce::int64) model.uiValue (uistate::waveStart, (juce::int64) 0);
        const auto e = (std::int64_t) (juce::int64) model.uiValue (uistate::waveEnd, (juce::int64) 0);
        if (e > s && s >= 0)
        {
            visible = { s, e };
            rangeFromUser = true;
        }
    }
    else if (id.isNotEmpty())
    {
        model.setUiValue (uistate::waveZone, id);
        storeRange();
    }

    pollAudio();
    resized();
    repaint();
}

void WaveView::pollAudio()
{
    const auto src = source();
    const auto key = src.has_value() ? src->file.getFullPathName() + "|" + juce::String ((int) src->container.type) + src->container.entry + "|"
                                       + juce::String (src->container.index) + "|" + juce::String::toHexString ((juce::int64) src->fingerprint.xxh64)
                                     : juce::String();
    if (key != shownSampleKey)
    {
        shownSampleKey = key;
        data.reset();
        peakGeneration = 0;
    }
    if (! src.has_value())
        return;

    const auto generation = peakCache->generation();
    if (data == nullptr && (peakGeneration != generation || peakGeneration == 0))
    {
        peakGeneration = generation;
        data = peakCache->peaks (*src);
    }

    const auto frames = fileFrames();
    if (frames <= 0)
        return;
    if (visible.isEmpty() || ! rangeFromUser)
        visible = { 0, frames };
    else if (visible.getEnd() > frames)
        setVisibleRange (visible);
}

void WaveView::frame (double dt)
{
    pollAudio();
    pollCandidates (dt);

    heads.clear();
    if (const auto* z = zone(); z != nullptr && z->handle != engine::noHandle)
        for (const auto& v : model.telemetry().voices)
            if (v.zone == z->handle)
                heads.push_back (v.frame);

    plot->frame();
    if (seam->isVisible())
        seam->update();
    if (list->isVisible())
        list->update();
    inspector->update();

    if (operation != nullptr && operation->finished())
        operation.reset();
}

void WaveView::modelChanged (unsigned changes)
{
    if ((changes & (EditorModel::instrumentChanged | EditorModel::selectionChanged | EditorModel::uiStateChanged
                    | EditorModel::loadChanged)) != 0)
        refreshZone();
    pollAudio();

    // The inspector's note on a missing sample changes its rows.
    if ((changes & EditorModel::loadChanged) != 0)
        inspector->resized();
    inspector->update();
}

juce::Component* WaveView::ownPanel() noexcept
{
    return inspector.get();
}

void WaveView::paint (juce::Graphics& g)
{
    g.fillAll (theme::current().background);
}

void WaveView::resized()
{
    auto area = getLocalBounds();
    const auto withPanes = shownId.isNotEmpty() && area.getHeight() - paneHeight - 2 * 12 - 26 - 20 >= minimumWaveHeight;
    seam->setVisible (withPanes);
    list->setVisible (withPanes);

    if (withPanes)
    {
        auto panes = area.removeFromBottom (paneHeight + 12).withTrimmedBottom (12).reduced (sideMargin, 0);
        area.removeFromBottom (12);
        list->setBounds (panes.removeFromRight (std::min (420, (panes.getWidth() - paneGap) / 2)));
        panes.removeFromRight (paneGap);
        seam->setBounds (panes);
    }
    plot->setBounds (area);
}

//==============================================================================
bool WaveView::waitForDataForTest (int milliseconds)
{
    const auto until = juce::Time::getMillisecondCounter() + (juce::uint32) milliseconds;
    for (;;)
    {
        pollAudio();
        pollCandidates (1.0);
        plot->frame();
        seam->update();
        const auto audioDone = zone() == nullptr || ! source().has_value() || data != nullptr || peakCache->failure (*source()).isNotEmpty();
        const auto candidatesDone = candidateKey().isEmpty() || candidateCache.count (candidateKey()) != 0;
        const auto seamDone = zone() == nullptr || ! wave::loops (*zone()) || ! source().has_value() || seam->seamErrorDb().has_value();
        if ((audioDone && candidatesDone && seamDone && peakCache->waitUntilIdle (1)) || juce::Time::getMillisecondCounter() > until)
            return audioDone && candidatesDone && seamDone;
        juce::Thread::sleep (10);
    }
}

int WaveView::waveformRendersForTest() const noexcept
{
    return plot->waveformRenders();
}

} // namespace agate::ui
