#include "plugin/BrowserPreview.h"

#include "dsp/stream/FrameReader.h"
#include "dsp/stream/HeldLength.h"
#include "formats/AgateDocument.h"
#include "formats/BrowserFiles.h"
#include "formats/Import.h"
#include "formats/SampleFiles.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <algorithm>
#include <cmath>

namespace agate
{

namespace
{
    /** The preview's ring pool: one ring and the spares a stopped one needs before the loader frees it, sized for files up to 96 kHz. */
    constexpr double ringRate = 96000.0;

    /** The zone against its file, as the engine resolves it (../dsp/engine/SnapshotBuild.cpp); false when nothing is left to play. */
    bool resolveRegion (const engine::Zone& z, std::int64_t frames, player::PlayRegion& r)
    {
        r = {};
        r.end = z.end < 0 ? frames : std::min (z.end, frames);
        r.start = std::clamp<std::int64_t> (z.start, 0, std::max<std::int64_t> (r.end, 0));
        if (r.start >= r.end)
            return false;

        const auto length = r.end - r.start;
        r.fadeIn = std::clamp<std::int64_t> (z.fadeIn, 0, length);
        r.fadeOut = std::clamp<std::int64_t> (z.fadeOut, 0, length);
        r.reverse = z.reverse;

        auto& loop = r.loop;
        loop.mode = z.oneShot ? player::LoopMode::off : z.loop.mode;
        if (loop.mode != player::LoopMode::off)
        {
            loop.start = std::clamp (z.loop.start, r.start, r.end - 1);
            loop.end = z.loop.end < 0 ? r.end : std::clamp (z.loop.end, loop.start + 1, r.end);
            loop.crossfade = std::clamp<std::int64_t> (z.loop.crossfade, 0, std::min (loop.end - loop.start, loop.start - r.start));
            loop.shape = z.loop.crossfadeShape;
            loop.correlation = std::clamp (z.loop.crossfadeR, -0.5f, 1.0f);
        }
        else
        {
            loop = {};
        }
        return true;
    }

    std::optional<engine::SampleInfo> headerOf (const juce::File& file)
    {
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
        if (reader == nullptr)
            return std::nullopt;
        stream::boundLength (*reader);
        if (reader->sampleRate <= 0.0 || reader->lengthInSamples <= 0)
            return std::nullopt;

        engine::SampleInfo info;
        info.frames = reader->lengthInSamples;
        info.rate = reader->sampleRate;
        info.channels = (int) reader->numChannels;
        info.bits = (int) reader->bitsPerSample;
        info.format = reader->getFormatName();
        return info;
    }

    std::optional<engine::Instrument> importFile (const juce::File& file, const juce::String& item, juce::String& why)
    {
        auto read = formats::importInstrument (file, item);
        if (read.result.failed())
        {
            why = read.result.getErrorMessage();
            return std::nullopt;
        }
        return std::move (read.instrument);
    }

    /** The header of a sample inside a container (a zip entry, a bank's sample), through the loader's own reader. */
    std::optional<engine::SampleInfo> containerHeaderOf (const stream::SampleSource& source)
    {
        const auto reader = stream::makeFileReaderSource()->open (source);
        if (reader == nullptr || reader->lengthInFrames <= 0 || reader->sampleRate <= 0.0)
            return std::nullopt;

        engine::SampleInfo info;
        info.frames = reader->lengthInFrames;
        info.rate = reader->sampleRate;
        info.channels = reader->numChannels;
        info.bits = reader->bitsPerSample;
        return info;
    }

    /** The zone a key at velocity 100 plays first; else the nearest zone by key, played at its nearest key. */
    const engine::Zone* zoneFor (const engine::Instrument& instrument, int& key, const engine::Group*& groupOut)
    {
        const engine::Zone* best = nullptr;
        int bestDistance = 1 << 20;
        for (const auto pass : { 0, 1 })
            for (const auto& g : instrument.groups)
            {
                if (g.mute)
                    continue;
                for (const auto& z : g.zones)
                {
                    if (z.sampleId.isEmpty())
                        continue;
                    const auto inKeys = key >= z.keyLo && key <= z.keyHi;
                    const auto inVelocity = BrowserPreview::previewVelocity >= z.velLo && BrowserPreview::previewVelocity <= z.velHi;
                    if (inKeys && (inVelocity || pass == 1))
                    {
                        groupOut = &g;
                        return &z;
                    }
                    const auto distance = key < z.keyLo ? z.keyLo - key : key - z.keyHi;
                    if (pass == 1 && ! inKeys && distance < bestDistance)
                    {
                        bestDistance = distance;
                        best = &z;
                        groupOut = &g;
                    }
                }
            }

        if (best != nullptr)
            key = std::clamp (key, best->keyLo, best->keyHi);
        return best;
    }
}

BrowserPreview::BrowserPreview()
    : store (stream::sharedStore()),
      players (player::makePlayerFactory()),
      port (stream::makeStreamPort()),
      flexFactory (flex::makeFactory()),
      instrumentReader (importFile)
{
    voice.setLevel (juce::Decibels::decibelsToGain (levelDb));
    startTimer (20);
}

BrowserPreview::~BrowserPreview()
{
    stopTimer();
    alive->store (false);
    worker.removeAllJobs (true, 10000);
}

void BrowserPreview::prepare (double rate, int maxBlock)
{
    hostRate = rate;
    players->prepare (rate);
    if (rings == nullptr)
        rings = port->makeRingPool (1 + stream::spareRings, ringRate);
    voice.prepare (*players, port.get(), rate, maxBlock);
}

void BrowserPreview::process (float* left, float* right, int numSamples, std::span<const engine::Event> events, const engine::Transport& transport,
                              bool offline) noexcept
{
    for (const auto& e : events)
        if (e.type == engine::EventType::noteOn && e.key >= 0)
            lastKey.store (e.key, std::memory_order_relaxed);

    hostTempo.store (transport.hasTempo ? transport.tempoBpm : 0.0, std::memory_order_relaxed);
    const auto stopped = wasPlaying && ! transport.playing;
    wasPlaying = transport.playing;

    voice.process (left, right, numSamples, stopped, offline);
}

//==============================================================================
std::uint64_t BrowserPreview::previewFile (const juce::File& file, const PreviewOptions& options)
{
    Request r;
    r.serial = waitingSerial = ++nextSerial;
    r.options = options;
    r.zone.sampleId = "preview";
    r.zone.rootKey = options.rootKey.value_or (middleC);
    r.key = options.pitch == PreviewOptions::Pitch::lastKey && lastKeyPlayed() >= 0 ? lastKeyPlayed() : r.zone.rootKey;
    r.source.file = file;
    if (options.fingerprint)
        r.source.fingerprint = *options.fingerprint;
    r.info = options.info;
    error = {};

    if (r.info.has_value())
    {
        // Not waitingSerial: a load that is ready at once has started, and cleared it, by the time request returns.
        const auto serial = r.serial;
        request (std::move (r));
        return serial;
    }

    worker.addJob ([this, r, token = alive]() mutable
                   {
                       if (token->load())
                           read (std::move (r));
                   });
    return r.serial;
}

std::uint64_t BrowserPreview::previewInstrument (const juce::File& file, const PreviewOptions& options)
{
    Request r;
    r.serial = waitingSerial = ++nextSerial;
    r.options = options;
    r.options.rootKey.reset();
    r.key = options.pitch == PreviewOptions::Pitch::lastKey && lastKeyPlayed() >= 0 ? lastKeyPlayed() : middleC;
    r.source.file = file;
    error = {};

    worker.addJob ([this, r, token = alive]() mutable
                   {
                       if (token->load())
                           read (std::move (r));
                   });
    return r.serial;
}

void BrowserPreview::read (Request r)
{
    const auto isInstrument = formats::browser::isInstrument (formats::browser::kindOfName (r.source.file.getFileName()));

    if (isInstrument)
    {
        InstrumentReader reader;
        {
            const std::lock_guard<std::mutex> guard (readLock);
            reader = instrumentReader;
        }

        juce::String why;
        const auto instrument = reader != nullptr ? reader (r.source.file, r.options.item, why) : std::nullopt;
        const engine::Group* group = nullptr;
        const auto* zone = instrument.has_value() ? zoneFor (*instrument, r.key, group) : nullptr;
        const auto* sample = zone != nullptr ? instrument->findSample (zone->sampleId) : nullptr;

        if (sample == nullptr)
        {
            r.error = why.isNotEmpty() ? why : "the instrument has no zone to preview";
        }
        else
        {
            r.zone = *zone;
            r.groupLevelDb = group->levelDb;

            // Found as the instrument would find it (relink's places included), for this one sample only.
            engine::Instrument one;
            one.samples.push_back (*sample);
            const auto located = formats::locateSamples (one, r.source.file);
            r.source.file = located.front().file;
            r.source.container = sample->container;
            r.source.fingerprint = located.front().fingerprint;
            r.info = sample->info;
            if (located.front().status != formats::SampleStatus::found)
                r.error = "the zone's sample is missing";
            else if (! r.info.has_value() && sample->container.type != engine::SampleContainer::Type::none)
                if (r.info = containerHeaderOf (r.source); ! r.info.has_value())
                    r.error = "the zone's sample does not open";
        }
    }

    if (r.error.isEmpty() && ! r.info.has_value() && r.source.container.type == engine::SampleContainer::Type::none)
    {
        r.info = headerOf (r.source.file);
        if (! r.info.has_value())
            r.error = r.source.file.existsAsFile() ? "not a file Agate can read" : "the file is missing";
    }

    {
        const std::lock_guard<std::mutex> guard (readLock);
        readDone.push_back (std::move (r));
    }
    wake();
}

void BrowserPreview::wake()
{
    // Straight to the message thread, so a preview does not wait for the next timer tick.
    juce::MessageManager::callAsync ([this, token = alive]
                                     {
                                         if (token->load())
                                             service();
                                     });
}

void BrowserPreview::request (Request r)
{
    if (r.serial != waitingSerial)
        return;

    if (r.error.isNotEmpty() || hostRate <= 0.0)
    {
        error = r.error.isNotEmpty() ? r.error : "the plugin is not playing";
        waitingSerial = 0;
        return;
    }

    // A one-zone instrument, so the head and the loop load as the instrument would load them, streaming the rest.
    engine::Instrument one;
    engine::SampleRef s;
    s.id = r.zone.sampleId;
    s.absolutePath = r.source.file.getFullPathName();
    s.container = r.source.container;
    s.info = r.info;
    one.samples.push_back (s);
    one.groups.emplace_back().zones.push_back (r.zone);
    one.groups.back().zones.back().flex.reset();

    stream::StreamSettings settings;
    settings.preloadFrames = preloadFrames;
    settings.loadIntoRam = false;
    const auto plans = stream::planResidency (one, settings);
    if (plans.empty())
    {
        error = "nothing to play";
        waitingSerial = 0;
        return;
    }

    auto token = alive;
    auto data = std::make_shared<std::shared_ptr<const stream::SampleData>>();
    *data = store->request (r.source, plans.front(), [this, r, token, data]
                            {
                                if (token->load() && r.serial == waitingSerial)
                                    start (r, *data);
                            });

    if ((*data)->isReady())
        start (r, *data);
    else
        holders.push_back ({ r.serial, *data, {}, {} });   // keeps the load going until it is ready
}

void BrowserPreview::start (const Request& r, std::shared_ptr<const stream::SampleData> data)
{
    if (r.serial != waitingSerial)
        return;
    waitingSerial = 0;

    if (data == nullptr || ! data->isReady())
    {
        error = data != nullptr ? store->errorOf (*data) : juce::String ("the file did not load");
        return;
    }

    engine::PreviewStart s;
    s.serial = r.serial;
    s.data = data.get();
    if (! resolveRegion (r.zone, data->frames, s.region))
    {
        error = "the zone is empty";
        return;
    }

    const auto semitones = (double) (r.key - r.zone.rootKey) * (double) r.zone.pitchTracking + (double) r.zone.fineTune / 100.0;
    s.ratio = std::exp2 (semitones / 12.0) * data->fileRate / hostRate;
    s.gain = juce::Decibels::decibelsToGain (r.zone.levelDb + r.groupLevelDb, -144.0f);
    s.loopSeconds = loopPreviewSeconds;

    Holder h;
    h.serial = r.serial;
    h.data = data;

    if (! data->wholeFile)
    {
        if (data->fileRate > ringRate)
            h.rings = port->makeRingPool (1 + stream::spareRings, data->fileRate);
        else
            h.rings = rings;
        s.rings = h.rings.get();
    }

    const auto tempo = hostTempo.load (std::memory_order_relaxed);
    if (r.options.followTempo && r.options.tempo.value_or (0.0) > 0.0 && tempo > 0.0)
    {
        s.flexConfig = { engine::FlexType::rhythmic, std::clamp (data->channels, 1, 2), data->fileRate };
        lastFlex = flexFactory->makePool (std::span<const flex::Config> (&s.flexConfig, 1), 1, lastFlex);
        h.flex = lastFlex;
        s.flexPool = h.flex.get();
        s.flexSpeed = tempo / *r.options.tempo;
    }

    holders.push_back (std::move (h));
    if (voice.post (s))
        postedUpTo = r.serial;
    else
        error = "too many previews at once";
}

void BrowserPreview::stop()
{
    waitingSerial = 0;
    voice.postStop();
}

void BrowserPreview::setLevelDb (float db)
{
    levelDb = db;
    voice.setLevel (juce::Decibels::decibelsToGain (db, -144.0f));
}

void BrowserPreview::setInstrumentReader (InstrumentReader reader)
{
    const std::lock_guard<std::mutex> guard (readLock);
    instrumentReader = reader != nullptr ? std::move (reader) : InstrumentReader (importFile);
}

void BrowserPreview::service()
{
    store->deliver();

    std::vector<Request> done;
    {
        const std::lock_guard<std::mutex> guard (readLock);
        done.swap (readDone);
    }
    for (auto& r : done)
        request (std::move (r));

    // A start the voice has passed is no longer read; a load never posted is dropped once a newer click superseded it.
    const auto oldest = voice.oldestInUse();
    const auto released = [&] (const Holder& h) { return h.serial != waitingSerial && (h.serial < oldest || h.serial > postedUpTo); };
    if (std::any_of (holders.begin(), holders.end(), released))
    {
        // A loader round that began before the voice stopped its ring may still read the old data.
        port->syncWithLoader();
        std::erase_if (holders, released);
    }
}

} // namespace agate
