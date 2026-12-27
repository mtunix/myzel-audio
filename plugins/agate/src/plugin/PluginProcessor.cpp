#include "plugin/PluginProcessor.h"

#include "plugin/Browser.h"
#include "plugin/BrowserPreview.h"
#include "plugin/InstrumentBuilder.h"
#include "plugin/Presets.h"
#include "ui/AgateEditor.h"
#include "ui/UiState.h"

#include "common/plugin/SessionState.h"
#include "common/plugin/SettingsFile.h"
#include "formats/SessionDocument.h"

#include <algorithm>
#include <bit>
#include <limits>
#include <utility>

namespace agate
{

namespace
{
    using Set = juce::AudioChannelSet;

    /** A session saved before a parameter existed gives it its default, not whatever this instance had. */
    void addMissingDefaults (juce::ValueTree& state, juce::AudioProcessor& processor)
    {
        for (auto* p : processor.getParameters())
            if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p))
                if (! state.getChildWithProperty ("id", ranged->getParameterID()).isValid())
                    state.appendChild (juce::ValueTree ("PARAM", { { "id", ranged->getParameterID() },
                                                                   { "value", ranged->convertFrom0to1 (ranged->getDefaultValue()) } }),
                                       nullptr);
    }

    bool isOffOrStereo (const Set& set) { return set.isDisabled() || set == Set::stereo(); }

    constexpr auto preloadKey = "preloadFrames";

    /** The quietest MIDI velocity: a CLAP note-on at velocity 0 still plays (and ends), never turns into a note-off. */
    constexpr float lowestVelocity = 1.0f / 127.0f;

    /** ENV 1's release floor (../dsp/engine/NOTES.md, Envelopes). */
    constexpr double releaseFloorSeconds = 0.002;
}

AgateProcessor::BusesProperties AgateProcessor::createBuses()
{
    auto b = BusesProperties()
                 .withInput ("Record", Set::stereo(), false)
                 .withOutput ("Main", Set::stereo(), true);

    for (int i = 0; i < numAuxOutputs; ++i)
        b = b.withOutput ("Out " + juce::String (i + 2), Set::stereo(), false);

    return b;
}

AgateProcessor::AgateProcessor()
    : AudioProcessor (createBuses()),
      apvts (*this, nullptr, params::stateTag, params::createLayout()),
      params (apvts),
      engine (std::make_unique<engine::Engine> (engine::makeEngineParts()))
{
    apvts.state.appendChild (juce::ValueTree (stateKeys::instrument), nullptr);

    // An instrument the restore ran into has posted itself after the session's: the session's again. The presets, once
    // they exist, do this in its place.
    snapshot.onAdopted = [this] (bool replacedAnEdit)
    {
        if (replacedAnEdit)
            instrumentChildChanged();
    };

    events.reserve ((size_t) maxEventsPerBlock);
    for (auto& m : macroOffset)
        m.store (0.0f, std::memory_order_relaxed);

    for (const auto& id : params::macroIds())
        if (auto* macro = dynamic_cast<MacroParameter*> (apvts.getParameter (id)))
            macro->setModulationSink (this);

    host = std::make_unique<InstrumentHost> (*engine, engineLock, static_cast<InstrumentHost::Listener&> (*this));

    if (const auto file = myzel::plugin::settingsFile::get ("Agate"); file.existsAsFile())
    {
        juce::PropertiesFile props (file, myzel::plugin::settingsFile::options());
        const auto frames = props.getValue (preloadKey).getLargeIntValue();
        if (frames > 0)
            setPreloadFrames (frames, false);
    }
}

void AgateProcessor::setPreloadFrames (std::int64_t frames)
{
    setPreloadFrames (frames, true);
}

void AgateProcessor::setPreloadFrames (std::int64_t frames, bool store)
{
    frames = std::clamp<std::int64_t> (frames, 8192, 262144);
    if (frames == preload)
        return;
    preload = frames;

    stream::StreamSettings settings;
    settings.preloadFrames = frames;
    host->setStreamSettings (settings);

    if (! store)
        return;

    // Off the message thread, on the builder's file thread (one, so writes land in order); other instances and the
    // browser write the same file, so it is changed as it is then.
    getBuilder().context().io.addJob ([frames]
    {
        Browser::writeSettingsFile ([frames] (juce::PropertiesFile& props) { props.setValue (preloadKey, juce::String (frames)); });
    });
}

AgateProcessor::~AgateProcessor()
{
    for (const auto& id : params::macroIds())
        if (auto* macro = dynamic_cast<MacroParameter*> (apvts.getParameter (id)))
            macro->setModulationSink (nullptr);

    // The host's worker and timer reach the engine; they stop first, after the builder that edits through them
    // and the presets that use the builder's history.
    presets.reset();
    preview.store (nullptr);
    previewOwner.reset();
    builder.reset();
    host.reset();
    engine.reset();
}

BrowserPreview& AgateProcessor::getPreview()
{
    const std::lock_guard<std::mutex> guard (previewLock);
    if (previewOwner == nullptr)
    {
        previewOwner = std::make_unique<BrowserPreview>();
        if (preparedRate > 0.0)
            previewOwner->prepare (preparedRate, preparedBlock);
        preview.store (previewOwner.get(), std::memory_order_release);
    }
    return *previewOwner;
}

InstrumentBuilder& AgateProcessor::getBuilder()
{
    if (builder == nullptr)
        builder = std::make_unique<InstrumentBuilder> (*this);
    return *builder;
}

Presets& AgateProcessor::getPresets()
{
    if (presets == nullptr)
        presets = std::make_unique<Presets> (*this);
    return *presets;
}

void AgateProcessor::openInstrument (const juce::File& file, const juce::String& item, const juce::String& name)
{
    auto& manager = getPresets().manager();
    if (item.isEmpty())
    {
        manager.loadFile (file);
        return;
    }

    // Named once it has loaded: a load that fails leaves the instrument open now, and its name.
    openingName = name.isNotEmpty() ? name : file.getFileNameWithoutExtension();
    loadInstrumentFile (file, item);
}

void AgateProcessor::instrumentChildChanged()
{
    const auto child = getInstrument();
    documentRevision.store (host->loadSessionDocument (child[formats::session::documentProperty].toString(),
                                                       child[formats::session::documentPathProperty].toString()));
}

bool AgateProcessor::isRecordInputOn() const
{
    const auto* bus = getBus (true, 0);
    return bus != nullptr && bus->isEnabled() && bus->getNumberOfChannels() == 2;
}

void AgateProcessor::prepareToPlay (double sampleRate, int maximumBlockSize)
{
    {
        const std::lock_guard<std::mutex> guard (engineLock);
        engine->prepare (sampleRate, maximumBlockSize);
    }

    recorder.prepare (sampleRate);

    midiDecoder.reset();
    numDirect = 0;
    prepared = true;

    {
        const std::lock_guard<std::mutex> guard (previewLock);
        preparedRate = sampleRate;
        preparedBlock = maximumBlockSize;
        if (previewOwner != nullptr)
            previewOwner->prepare (sampleRate, maximumBlockSize);
    }
    setLatencySamples (0);
}

void AgateProcessor::reset()
{
    if (prepared)
        engine->reset();

    midiDecoder.reset();
    numDirect = 0;
}

bool AgateProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (layouts.inputBuses.size() != 1 || layouts.outputBuses.size() != 1 + numAuxOutputs)
        return false;

    if (layouts.getMainOutputChannelSet() != Set::stereo() || ! isOffOrStereo (layouts.getChannelSet (true, 0)))
        return false;

    for (int i = 1; i < layouts.outputBuses.size(); ++i)
        if (! isOffOrStereo (layouts.getChannelSet (false, i)))
            return false;

    return true;
}

double AgateProcessor::getTailLengthSeconds() const
{
    const auto release = (double) params.ampRelease->load (std::memory_order_relaxed) / 1000.0;
    return std::max (releaseFloorSeconds, release + (double) host->longestReleaseOffset());
}

//==============================================================================
engine::HostParameters AgateProcessor::readParameters() const noexcept
{
    const auto load = [] (const std::atomic<float>* p) { return p->load (std::memory_order_relaxed); };

    engine::HostParameters h;
    h.volumeGain = params::volumeGain (load (params.volume));
    h.pan = load (params.pan) / params::panRange;
    h.tune = load (params.tune);
    h.glide = load (params.glide) / 1000.0f;
    h.voiceMode = static_cast<engine::VoiceMode> (juce::jlimit (0, numPolyModes - 1, juce::roundToInt (load (params.polyMode))));

    for (size_t i = 0; i < (size_t) params::numMacros; ++i)
        h.macros[i] = juce::jlimit (0.0f, 1.0f, load (params.macros[i]) / 100.0f + macroOffset[i].load (std::memory_order_relaxed));

    h.filterCutoff = { load (params.filter1Cutoff), load (params.filter2Cutoff) };
    h.filterResonance = { load (params.filter1Resonance) / 100.0f, load (params.filter2Resonance) / 100.0f };
    h.ampAttack = load (params.ampAttack) / 1000.0f;
    h.ampDecay = load (params.ampDecay) / 1000.0f;
    h.ampSustain = load (params.ampSustain) / 100.0f;
    h.ampRelease = load (params.ampRelease) / 1000.0f;
    h.quality = static_cast<player::Tier> (juce::jlimit (0, numQualities - 1, juce::roundToInt (load (params.quality))));
    return h;
}

engine::Transport AgateProcessor::readTransport() noexcept
{
    engine::Transport t;
    auto* head = getPlayHead();
    if (head == nullptr)
        return t;

    const auto position = head->getPosition();
    if (! position.hasValue())
        return t;

    if (const auto bpm = position->getBpm(); bpm.hasValue() && *bpm > 0.0)
    {
        t.hasTempo = true;
        t.tempoBpm = *bpm;
    }

    t.playing = position->getIsPlaying();

    if (const auto ppq = position->getPpqPosition(); ppq.hasValue())
    {
        t.hasPosition = true;
        t.ppqPosition = *ppq;
    }

    if (const auto sig = position->getTimeSignature(); sig.hasValue() && sig->numerator > 0 && sig->denominator > 0)
    {
        t.timeSigNumerator = sig->numerator;
        t.timeSigDenominator = sig->denominator;
    }

    return t;
}

void AgateProcessor::pushDirect (const engine::Event& e) noexcept
{
    if (numDirect >= maxDirectEvents)
    {
        dropped.fetch_add (1, std::memory_order_relaxed);
        return;
    }

    // Kept sorted by time, equal times in arrival order: a macro modulation lands at its sub-block's start.
    auto i = numDirect++;
    for (; i > 0 && direct[(size_t) i - 1].time > e.time; --i)
        direct[(size_t) i] = direct[(size_t) i - 1];
    direct[(size_t) i] = e;
}

int AgateProcessor::mergeEvents (const juce::MidiBuffer& midi, int numSamples) noexcept
{
    events.clear();
    int d = 0;

    const auto push = [this] (const engine::Event& e)
    {
        if ((int) events.size() < maxEventsPerBlock)
            events.push_back (e);
        else
            dropped.fetch_add (1, std::memory_order_relaxed);
    };

    // At equal times MIDI goes first, so an MPE controller sent with its note-on is in place for it.
    const auto directBefore = [&] (int time)
    {
        for (; d < numDirect && direct[(size_t) d].time < time; ++d)
            push (direct[(size_t) d]);
    };

    std::array<engine::Event, engine::MidiDecoder::maxEventsPerMessage> decoded {};

    for (const auto m : midi)
    {
        const auto time = juce::jlimit (0, numSamples - 1, m.samplePosition);
        directBefore (time);

        const auto n = midiDecoder.decode (m.data, m.numBytes, time, decoded);
        for (int i = 0; i < n; ++i)
            push (decoded[(size_t) i]);
    }

    directBefore (std::numeric_limits<int>::max());
    numDirect = 0;
    return (int) events.size();
}

void AgateProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const auto numSamples = buffer.getNumSamples();

    if (! prepared || numSamples <= 0)
    {
        buffer.clear();
        numDirect = 0;
        return;
    }

    // Record's input shares Main's channels, which the engine overwrites: the recorder reads it first.
    captureRecordInput (buffer, numSamples);

    engine::OutputBuses buses;
    for (int b = 0; b < engine::numOutputBuses; ++b)
    {
        const auto* bus = getBus (false, b);
        if (bus == nullptr || ! bus->isEnabled() || bus->getNumberOfChannels() != 2)
            continue;

        const auto first = getChannelIndexInProcessBlockBuffer (false, b, 0);
        if (first < 0 || first + 1 >= buffer.getNumChannels())
            continue;

        buses.channels[(size_t) b] = { buffer.getWritePointer (first), buffer.getWritePointer (first + 1) };
    }

    for (int ch = getTotalNumOutputChannels(); ch < buffer.getNumChannels(); ++ch)
        buffer.clear (ch, 0, numSamples);

    // Offline, the render waits for the instrument the host asked for, whatever the message thread is doing.
    if (isNonRealtime())
        host->settle();

    drainEditorNotes();
    const auto numEvents = mergeEvents (midi, numSamples);
    trackHeldKeys (numEvents);

    engine::BlockContext context;
    context.parameters = readParameters();
    context.transport = readTransport();
    hostTempo.store (context.transport.hasTempo ? context.transport.tempoBpm : 0.0, std::memory_order_relaxed);
    context.offline = isNonRealtime();

    engine->process ({ events.data(), (size_t) numEvents }, context, buses, numSamples);

    // After the engine, which replaces Main: the preview adds to it and never touches a voice of the pool.
    if (auto* p = preview.load (std::memory_order_acquire); p != nullptr && buses.enabled (0))
        p->process (buses.channels[0][0], buses.channels[0][1], numSamples, { events.data(), (size_t) numEvents }, context.transport, context.offline);
}

bool AgateProcessor::playEditorNote (int key, float velocity, bool on)
{
    if (key < 0 || key > 127)
        return false;

    const auto scope = editorNoteFifo.write (1);
    if (scope.blockSize1 + scope.blockSize2 < 1)
    {
        if (on)
            return false;
        editorOffs[(size_t) (key >> 6)].fetch_or (std::uint64_t { 1 } << (key & 63), std::memory_order_release);
        return true;
    }

    auto& slot = editorNotes[(size_t) (scope.blockSize1 > 0 ? scope.startIndex1 : scope.startIndex2)];
    slot.key = (std::int16_t) key;
    slot.velocity = on ? juce::jlimit (lowestVelocity, 1.0f, velocity) : 0.0f;
    return true;
}

void AgateProcessor::drainEditorNotes() noexcept
{
    const auto scope = editorNoteFifo.read (editorNoteFifo.getNumReady());
    const auto take = [this] (int start, int count)
    {
        for (int i = start; i < start + count; ++i)
        {
            const auto& n = editorNotes[(size_t) i];
            engine::Event e;
            e.time = 0;
            e.type = n.velocity > 0.0f ? engine::EventType::noteOn : engine::EventType::noteOff;
            e.channel = 0;
            e.key = n.key;
            e.value = n.velocity;
            pushDirect (e);
        }
    };
    take (scope.startIndex1, scope.blockSize1);
    take (scope.startIndex2, scope.blockSize2);

    // After the queue: an off that overflowed it came after every note the queue held.
    for (size_t w = 0; w < editorOffs.size(); ++w)
    {
        auto bits = editorOffs[w].exchange (0, std::memory_order_acquire);
        while (bits != 0)
        {
            const auto bit = std::countr_zero (bits);
            bits &= bits - 1;
            engine::Event e;
            e.time = 0;
            e.type = engine::EventType::noteOff;
            e.channel = 0;
            e.key = (decltype (e.key)) (w * 64 + (size_t) bit);
            e.value = 0.0f;
            pushDirect (e);
        }
    }
}

void AgateProcessor::trackHeldKeys (int numEvents) noexcept
{
    auto changed = false;
    for (int i = 0; i < numEvents; ++i)
    {
        const auto& e = events[(size_t) i];
        const auto allOff = (e.type == engine::EventType::noteChoke && e.key < 0)
                            || (e.type == engine::EventType::controlChange && (e.number == 120 || e.number == 123));
        if (allOff)
        {
            keyDownCount.fill (0);
            changed = true;
        }
        else if (e.key >= 0 && e.key < 128)
        {
            auto& count = keyDownCount[(size_t) e.key];
            if (e.type == engine::EventType::noteOn)
                count = (std::uint8_t) std::min (255, count + 1);
            else if (e.type == engine::EventType::noteOff && count > 0)
                --count;
            else if (e.type == engine::EventType::noteChoke)
                count = 0;
            else
                continue;
            changed = true;
        }
    }

    if (! changed)
        return;

    std::array<std::uint64_t, 2> bits {};
    for (int k = 0; k < 128; ++k)
        if (keyDownCount[(size_t) k] > 0)
            bits[(size_t) (k >> 6)] |= std::uint64_t (1) << (k & 63);
    heldKeyBits[0].store (bits[0], std::memory_order_relaxed);
    heldKeyBits[1].store (bits[1], std::memory_order_relaxed);
}

void AgateProcessor::captureRecordInput (const juce::AudioBuffer<float>& buffer, int numSamples) noexcept
{
    std::array<const float*, 2> channels {};
    int count = 0;
    if (const auto* bus = getBus (true, 0); bus != nullptr && bus->isEnabled())
        for (int ch = 0; ch < juce::jmin (2, bus->getNumberOfChannels()); ++ch)
            if (const auto index = getChannelIndexInProcessBlockBuffer (true, 0, ch); index >= 0 && index < buffer.getNumChannels())
                channels[(size_t) count++] = buffer.getReadPointer (index);

    recorder.process (count > 0 ? channels.data() : nullptr, count, numSamples);
}

//==============================================================================
bool AgateProcessor::supportsDirectEvent (uint16_t spaceId, uint16_t type)
{
    return spaceId == CLAP_CORE_EVENT_SPACE_ID
        && (type == CLAP_EVENT_NOTE_ON || type == CLAP_EVENT_NOTE_OFF || type == CLAP_EVENT_NOTE_CHOKE || type == CLAP_EVENT_NOTE_EXPRESSION);
}

void AgateProcessor::handleDirectEvent (const clap_event_header_t* header, int sampleOffset)
{
    if (header == nullptr || header->space_id != CLAP_CORE_EVENT_SPACE_ID)
        return;

    engine::Event e;
    e.time = std::max (0, (int) header->time - sampleOffset);

    switch (header->type)
    {
        case CLAP_EVENT_NOTE_ON:
        case CLAP_EVENT_NOTE_OFF:
        case CLAP_EVENT_NOTE_CHOKE:
        {
            const auto* note = reinterpret_cast<const clap_event_note*> (header);
            e.channel = (std::int8_t) juce::jlimit (-1, 15, (int) note->channel);
            e.key = (std::int16_t) juce::jlimit (-1, 127, (int) note->key);
            e.noteId = note->note_id;
            e.value = (float) juce::jlimit (0.0, 1.0, note->velocity);

            if (header->type == CLAP_EVENT_NOTE_ON)
            {
                // A note-on names its key and channel (CLAP events.h): wildcards are for the events that follow it.
                if (note->key < 0 || note->key > 127 || note->channel < 0 || note->channel > 15)
                    return;
                e.type = engine::EventType::noteOn;
                e.value = std::max (e.value, lowestVelocity);
            }
            else
            {
                e.type = header->type == CLAP_EVENT_NOTE_OFF ? engine::EventType::noteOff : engine::EventType::noteChoke;
            }
            break;
        }

        case CLAP_EVENT_NOTE_EXPRESSION:
        {
            const auto* x = reinterpret_cast<const clap_event_note_expression*> (header);
            if (x->expression_id < CLAP_NOTE_EXPRESSION_VOLUME || x->expression_id > CLAP_NOTE_EXPRESSION_PRESSURE)
                return;

            e.type = engine::EventType::noteExpression;
            e.channel = (std::int8_t) juce::jlimit (-1, 15, (int) x->channel);
            e.key = (std::int16_t) juce::jlimit (-1, 127, (int) x->key);
            e.noteId = x->note_id;
            e.number = (std::int16_t) x->expression_id;
            e.value = (float) x->value;
            break;
        }

        default:
            return;
    }

    pushDirect (e);
}

void AgateProcessor::macroModulated (int macro, std::int32_t noteId, std::int16_t channel, std::int16_t key, double amount) noexcept
{
    if (macro < 0 || macro >= params::numMacros)
        return;

    const auto offset = (float) (amount / 100.0);

    // The wrapper routes every modulation without a note ID here as monophonic, even one addressed to a key.
    if (noteId < 0)
    {
        macroOffset[(size_t) macro].store (offset, std::memory_order_relaxed);
        return;
    }

    engine::Event e;
    e.time = 0;
    e.type = engine::EventType::noteMacro;
    e.channel = (std::int8_t) juce::jlimit (-1, 15, (int) channel);
    e.key = (std::int16_t) juce::jlimit (-1, 127, (int) key);
    e.noteId = noteId;
    e.number = (std::int16_t) macro;
    e.value = offset;
    pushDirect (e);
}

void AgateProcessor::addOutboundEventsToQueue (const clap_output_events* out, const juce::MidiBuffer&, int sampleOffset)
{
    if (out == nullptr)
        return;

    for (const auto& end : engine->noteEnds())
    {
        clap_event_note e {};
        e.header.size = sizeof (e);
        e.header.time = (uint32_t) (end.time + sampleOffset);
        e.header.space_id = CLAP_CORE_EVENT_SPACE_ID;
        e.header.type = CLAP_EVENT_NOTE_END;
        e.note_id = end.noteId;
        e.port_index = 0;
        e.channel = end.channel;
        e.key = end.key;
        out->try_push (out, &e.header);
    }
}

bool AgateProcessor::voiceInfoGet (clap_voice_info* info)
{
    if (info == nullptr)
        return false;

    info->voice_count = info->voice_capacity = (uint32_t) host->polyphony();
    info->flags = CLAP_VOICE_INFO_SUPPORTS_OVERLAPPING_NOTES;
    return true;
}

//==============================================================================
engine::Instrument AgateProcessor::withGlobals (engine::Instrument instrument) const
{
    for (const auto& id : formats::globalIds())
        formats::setGlobalValue (instrument.globals, id, apvts.getRawParameterValue (id)->load());
    formats::stampGenerator (instrument);
    return instrument;
}

void AgateProcessor::storeInstrumentInState (const engine::Instrument& instrument, const juce::File& documentFile)
{
    const auto stored = formats::session::store (withGlobals (instrument), documentFile);
    auto child = getInstrument();
    child.setProperty (formats::session::documentProperty, stored.document, nullptr);
    child.setProperty (formats::session::documentPathProperty, stored.documentPath, nullptr);
}

void AgateProcessor::setInstrumentData (engine::Instrument instrument, const juce::File& documentFile)
{
    const myzel::plugin::SessionSnapshot::Edit edit (&snapshot);
    instrument = host->asEdit (std::move (instrument));
    documentRevision.store (changingDocument);
    storeInstrumentInState (instrument, documentFile);
    documentRevision.store (host->setInstrument (std::move (instrument), documentFile));
}

juce::Result AgateProcessor::saveInstrumentFile (const juce::File& file)
{
    // The copy is posted back as an edit, so it must be the newest data: never over a document still loading or a pending edit.
    if (host->isLoading())
        return juce::Result::fail ("An instrument is still loading: save it once it has loaded");

    auto pending = host->pendingEdit();
    auto copy = withGlobals (pending.has_value() ? std::move (*pending) : host->instrumentAsPlayed().instrument);

    // A pending edit's new samples have no location yet: the path the edit gave them stands for one.
    auto locations = host->sampleLocations();
    for (const auto& s : copy.samples)
    {
        const auto located = std::any_of (locations.begin(), locations.end(), [&] (const formats::SampleLocation& l)
                                          { return l.sampleId == s.id && l.status == formats::SampleStatus::found; });
        if (! located && juce::File::isAbsolutePath (s.absolutePath) && juce::File (s.absolutePath).existsAsFile())
        {
            formats::SampleLocation l;
            l.sampleId = s.id;
            l.file = juce::File (s.absolutePath);
            l.status = formats::SampleStatus::found;
            l.fingerprint = s.fingerprint;
            locations.push_back (std::move (l));
        }
    }
    formats::rebaseSamplePaths (copy, locations, file);

    // The view, scope and selection the editor shows go into the file (src/ui/DESIGN.md, UI state keys).
    ui::uistate::storeInto (copy.ui, snapshot.tree().getChildWithName (presets::uiState));

    const auto result = formats::writeDocumentFile (copy, file);
    if (result.wasOk())
        setInstrumentData (std::move (copy), file);
    return result;
}

void AgateProcessor::instrumentApplied (InstrumentHost::Source source, const juce::Result& result)
{
    if (result.failed())
    {
        if (source == InstrumentHost::Source::file && ! host->isLoading())
            openingName = {};
        return;
    }

    // A file is a preset: its globals set the parameters, one gesture each, and it becomes the session's document.
    if (source == InstrumentHost::Source::file)
    {
        const myzel::plugin::SessionSnapshot::Edit edit (&snapshot);
        if (host->isLoading())
            return;     // a session or file since replaces it whole

        const auto played = host->instrumentAsPlayed();
        for (const auto& id : formats::globalIds())
            if (const auto value = formats::globalValue (played.instrument.globals, id))
                if (auto* p = apvts.getParameter (id))
                {
                    p->beginChangeGesture();
                    p->setValueNotifyingHost (p->convertTo0to1 (*value));
                    p->endChangeGesture();
                }

        documentRevision.store (changingDocument);
        storeInstrumentInState (played.instrument, played.documentFile);
        documentRevision.store (played.dataRevision);

        // The file brings the view, scope and selection it was saved with; a session keeps its own.
        auto uiTree = snapshot.tree().getOrCreateChildWithName (presets::uiState, nullptr);
        ui::uistate::readFrom (ui::uistate::openingUi (played.instrument, played.documentFile), uiTree);

        if (const auto name = std::exchange (openingName, {}); name.isNotEmpty() && presets != nullptr)
            presets->manager().setOpened (name);
    }

    // After the globals' gestures, which the history records: a load leaves no step before it (Settled 34).
    if (source != InstrumentHost::Source::edit)
    {
        history.clearUndoHistory();
        if (builder != nullptr)
            builder->instrumentLoaded();
    }

    voiceInfoChanged();
}

//==============================================================================
juce::AudioProcessorEditor* AgateProcessor::createEditor()
{
    return new ui::AgateEditor (*this);
}

void AgateProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    const auto revision = documentRevision.load();
    auto state = snapshot.copyWithParameters();     // any thread: never the live tree

    // A key switch latched since the document was written goes into the copy; the session's child stays as it is.
    if (revision != changingDocument && host->latchMoved (revision) && documentRevision.load() == revision)
    {
        if (const auto played = host->instrumentAsPlayed(); played.latchMoved && played.dataRevision == revision)
        {
            const auto stored = formats::session::store (withGlobals (played.instrument), played.documentFile);
            state.getChildWithName (stateKeys::instrument).setProperty (formats::session::documentProperty, stored.document, nullptr);
        }
    }

    // A restored tree carries the version already; re-added last, a reloaded session saves the same bytes.
    state.removeProperty (myzel::plugin::sessionState::versionId, nullptr);
    state.setProperty (myzel::plugin::sessionState::versionId, stateVersion, nullptr);

    auto child = state.getChildWithName (stateKeys::instrument);
    const auto document = child[formats::session::documentProperty].toString();
    const auto embedding = formats::session::wantsEmbedding (document);
    std::vector<formats::SampleLocation> locations;

    // Embed samples in the session (src/formats/NOTES.md, Host session state): the plain blob becomes the zip's first entry.
    if (embedding)
    {
        auto read = formats::session::restore (document, child[formats::session::documentPathProperty].toString());
        if (! read.empty && read.read.result.wasOk())
        {
            // The host's locations serve when they are this document's samples; a load still in flight is located here.
            locations = host->sampleLocations();
            const auto& samples = read.read.instrument.samples;
            const auto current = std::all_of (samples.begin(), samples.end(), [&] (const engine::SampleRef& ref)
            {
                return std::any_of (locations.begin(), locations.end(), [&] (const formats::SampleLocation& l)
                                    { return l.sampleId == ref.id && (l.status != formats::SampleStatus::found || ! ref.fingerprint.known() || l.fingerprint == ref.fingerprint); });
            });
            if (! current)
                locations = formats::locateSamples (read.read.instrument, read.documentFile);

            // An embedded copy is found by its fingerprint: a sample the document holds without one gets it in the copy saved.
            bool filled = false;
            for (auto& ref : read.read.instrument.samples)
                for (const auto& l : locations)
                    if (! ref.fingerprint.known() && l.sampleId == ref.id && l.status == formats::SampleStatus::found)
                    {
                        ref.fingerprint = l.fingerprint;
                        filled = true;
                    }
            if (filled)
                child.setProperty (formats::session::documentProperty, formats::session::store (read.read.instrument, read.documentFile).document, nullptr);
        }
    }
    else
        embedder.clear();

    StateReport report;
    const auto keep = [&]
    {
        const std::lock_guard<std::mutex> guard (stateReportLock);
        saveReport = report;
    };

    const auto xml = state.createXml();
    if (xml == nullptr)
        return;

    copyXmlToBinary (*xml, destData);
    if (! embedding)
        return keep();

    const auto blob = destData;
    const auto samples = formats::session::embeddedSamplesOf (locations, &report.items);
    if (report.result = embedder.write (blob, samples, destData, report.items); report.result.failed())
        destData = blob;        // too large for a zip, or out of memory: the session keeps its references, never a broken blob
    keep();
}

AgateProcessor::StateReport AgateProcessor::lastSaveReport() const
{
    const std::lock_guard<std::mutex> guard (stateReportLock);
    return saveReport;
}

AgateProcessor::StateReport AgateProcessor::lastStateReport() const
{
    const std::lock_guard<std::mutex> guard (stateReportLock);
    return stateReport;
}

void AgateProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    StateReport report;
    formats::session::StateRead embedded;

    if (sizeInBytes > 0 && formats::session::isEmbeddedState (data, (size_t) sizeInBytes))
    {
        embedded = formats::session::readEmbedded (data, (size_t) sizeInBytes);
        report.items = embedded.items;
        if (embedded.result.failed())
        {
            report.result = embedded.result;
            const std::lock_guard<std::mutex> guard (stateReportLock);
            stateReport = report;
            return;
        }

        data = embedded.stateXml.getData();
        sizeInBytes = (int) embedded.stateXml.getSize();
    }

    // JUCE's XML reader takes a text cut short at its closing tags as whole: the length written before it tells.
    const auto cutShort = sizeInBytes >= 8 && juce::ByteOrder::littleEndianInt (juce::addBytesToPointer (data, 4)) > (juce::uint32) sizeInBytes - 8;
    auto state = cutShort ? juce::ValueTree() : myzel::plugin::sessionState::read (snapshot, data, sizeInBytes);

    {
        const std::lock_guard<std::mutex> guard (stateReportLock);
        stateReport = report;
        if (! state.isValid())
            stateReport.result = juce::Result::fail ("the session state could not be read; the instrument is unchanged");
    }

    if (! state.isValid())
        return;

    // Future: migrate older state versions here, based on state[sessionState::versionId].
    addMissingDefaults (state, *this);

    // A session without an instrument gets an empty one; one this build does not understand (a newer
    // session) is kept as it is, so saving again loses nothing.
    if (! state.getChildWithName (stateKeys::instrument).isValid())
        state.appendChild (juce::ValueTree (stateKeys::instrument), nullptr);

    const auto child = state.getChildWithName (stateKeys::instrument);
    const auto document = child[formats::session::documentProperty].toString();
    const auto documentPath = child[formats::session::documentPathProperty].toString();

    documentRevision.store (changingDocument);
    myzel::plugin::sessionState::restore (snapshot, state);

    // The parameters keep the session's values; the document's globals are for files and presets.
    documentRevision.store (host->loadSessionDocument (document, documentPath));

    // An edit on the message thread between the two is the newer one, but this load has replaced it: load what is saved.
    for (auto loaded = document;;)
    {
        const auto now = snapshot.copy().getChildWithName (stateKeys::instrument);
        const auto saved = now[formats::session::documentProperty].toString();
        if (saved == loaded)
            break;
        documentRevision.store (host->loadSessionDocument (saved, now[formats::session::documentPathProperty].toString()));
        loaded = saved;
    }
}

} // namespace agate
