#include "support/EngineRig.h"

#include "common/testing/Allocations.h"
#include "support/MeasureKit.h"

#include "dsp/stream/FrameReader.h"

#include <algorithm>
#include <chrono>
#include <numbers>
#include <random>
#include <thread>

namespace agate::measure
{

MemoryFiles::MemoryFiles() : readers (std::make_shared<stream::FaultReaderSource>()) {}

juce::File MemoryFiles::add (const juce::String& name, const juce::AudioBuffer<float>& audio, double rate, int bits)
{
    juce::WavAudioFormat wav;
    const auto path = juce::File ("/agate-measure/memory").getChildFile (name + ".wav");
    auto file = std::make_shared<stream::FaultFile> (stream::encodeAudio (wav, audio, rate, bits, bits == 32), (std::uint32_t) files.size() + 1u);
    readers->add (path, file);
    files[path.getFullPathName()] = file;
    return path;
}

std::shared_ptr<stream::FaultFile> MemoryFiles::faults (const juce::File& path) const
{
    const auto it = files.find (path.getFullPathName());
    return it != files.end() ? it->second : nullptr;
}

//==============================================================================
namespace events
{
    namespace
    {
        engine::Event make (std::int64_t time, engine::EventType type, int channel, int key, std::int32_t noteId, int number, float value)
        {
            engine::Event e;
            e.time = (std::int32_t) time;
            e.type = type;
            e.channel = (std::int8_t) channel;
            e.key = (std::int16_t) key;
            e.noteId = noteId;
            e.number = (std::int16_t) number;
            e.value = value;
            return e;
        }
    } // namespace

    engine::Event on (std::int64_t time, int key, float velocity, int channel, std::int32_t noteId)
    {
        return make (time, engine::EventType::noteOn, channel, key, noteId, 0, velocity);
    }

    engine::Event off (std::int64_t time, int key, int channel, std::int32_t noteId, float velocity)
    {
        return make (time, engine::EventType::noteOff, channel, key, noteId, 0, velocity);
    }

    engine::Event cc (std::int64_t time, int number, int value, int channel)
    {
        return make (time, engine::EventType::controlChange, channel, 0, -1, number, (float) value);
    }

    engine::Event bend (std::int64_t time, float value, int channel)
    {
        return make (time, engine::EventType::pitchBend, channel, 0, -1, 0, value);
    }

    engine::Event choke (std::int64_t time, int key, int channel, std::int32_t noteId)
    {
        return make (time, engine::EventType::noteChoke, channel, key, noteId, 0, 0.0f);
    }
} // namespace events

//==============================================================================
EngineRig::EngineRig (RigSetup s) : config (std::move (s))
{
    busOn.fill (true);
    if (config.readers == nullptr)
        config.readers = stream::makeFileReaderSource();

    stream::LoaderOptions options;
    options.threaded = config.threaded;
    options.workers = config.workers;
    pool = std::make_shared<stream::Loader> (options);
    samples = std::make_shared<stream::Store> (pool, config.readers, false);

    engine::EngineParts parts;
    parts.players = config.playerFactory != nullptr ? config.playerFactory() : player::makePlayerFactory();
    parts.voices = voice::makeVoiceFactory();
    parts.stream = stream::makeStreamPort (pool);
    parts.flex = config.flexFactory != nullptr ? config.flexFactory() : flex::makeFactory();
    eng = std::make_unique<engine::Engine> (std::move (parts));
    eng->prepare (config.hostRate, config.maxBlock);
    eng->setObserver (&log);
}

EngineRig::~EngineRig()
{
    // Streams stop before the rings, the rings before the loader.
    eng->setObserver (nullptr);
    eng->reset();
    if (! config.threaded)
        pool->serviceUntilIdle();
    eng->collectGarbage();
    eng.reset();
    resolved.clear();
    if (! config.threaded)
        pool->serviceUntilIdle();
}

bool EngineRig::load (engine::Instrument instrument, std::string* error)
{
    engine::assignHandles (instrument);
    for (auto& s : instrument.samples)
    {
        if (s.info.has_value())
            continue;

        stream::SampleSource source;
        source.file = juce::File (s.absolutePath);
        source.container = s.container;
        if (const auto reader = config.readers->open (source); reader != nullptr)
        {
            engine::SampleInfo info;
            info.frames = reader->lengthInFrames;
            info.rate = reader->sampleRate;
            info.channels = reader->numChannels;
            info.bits = reader->bitsPerSample;
            s.info = info;
        }
    }

    current = std::move (instrument);
    return publish (error);
}

bool EngineRig::edit (engine::Instrument instrument, std::string* error)
{
    current = std::move (instrument);
    return publish (error);
}

bool EngineRig::publish (std::string* error)
{
    const auto plans = stream::planResidency (current, config.streaming);
    std::vector<engine::ResolvedSample> next;
    for (const auto& ref : current.samples)
    {
        engine::ResolvedSample r;
        r.id = ref.id;
        const auto plan = std::find_if (plans.begin(), plans.end(), [&] (const stream::SamplePlan& p) { return p.sampleId == ref.id; });
        if (plan != plans.end())
        {
            stream::SampleSource source;
            source.file = juce::File (ref.absolutePath);
            source.container = ref.container;
            source.fingerprint = ref.fingerprint;
            r.data = samples->request (source, *plan, nullptr);
        }
        next.push_back (std::move (r));
    }

    const auto settled = [&]
    {
        return std::all_of (next.begin(), next.end(), [&] (const engine::ResolvedSample& r)
                            { return r.data == nullptr || r.data->isReady() || samples->errorOf (*r.data).isNotEmpty(); });
    };

    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds (300);
    while (! settled() && std::chrono::steady_clock::now() < until)
    {
        if (config.threaded)
            std::this_thread::sleep_for (std::chrono::milliseconds (1));
        else
            pool->serviceUntilIdle();
        samples->deliver();
    }

    std::string why;
    for (size_t i = 0; i < next.size(); ++i)
    {
        if (next[i].data == nullptr)
            continue;   // no zone plays it, so planResidency gave it no plan
        if (const auto e = samples->errorOf (*next[i].data); e.isNotEmpty())
            why += current.samples[i].absolutePath.toStdString() + ": " + e.toStdString() + "; ";
        else if (! next[i].data->isReady())
            why += current.samples[i].absolutePath.toStdString() + ": not loaded after 300 s; ";
    }

    resolved = std::move (next);
    eng->publish (eng->buildSnapshot (current, resolved));
    eng->collectGarbage();

    if (error != nullptr)
        *error = why;
    return why.empty();
}

Rendered EngineRig::render (std::vector<engine::Event> list, std::int64_t frames, const Blocks& blocks, const std::function<void (std::int64_t)>& beforeBlock)
{
    std::stable_sort (list.begin(), list.end(), [] (const engine::Event& a, const engine::Event& b) { return a.time < b.time; });

    Rendered out;
    out.frames = frames;
    out.startTime = eng->time();
    log.events.clear();
    for (auto& c : out.channels)
        c.assign ((size_t) (blocks.keepAudio ? frames : config.maxBlock), 0.0f);

    std::mt19937 rng (blocks.randomSeed);
    std::uniform_int_distribution<int> sizes (1, std::max (1, std::min (blocks.size, config.maxBlock)));
    std::vector<engine::Event> blockEvents;
    blockEvents.reserve (list.size());

    const auto clockStart = std::chrono::steady_clock::now();
    const auto seconds = [&] { return std::chrono::duration<double> (std::chrono::steady_clock::now() - clockStart).count(); };

    const kit::CycleCounter counter;
    out.cyclesAreCycles = counter.cycles();

    size_t next = 0;
    std::int64_t lastService = -1;
    for (std::int64_t pos = 0; pos < frames;)
    {
        const auto n = (int) std::min<std::int64_t> (frames - pos, blocks.randomSeed != 0 ? sizes (rng) : std::min (blocks.size, config.maxBlock));

        if (blocks.paced)
            while (seconds() < (double) pos / config.hostRate)
                std::this_thread::sleep_for (std::chrono::microseconds (200));

        if (beforeBlock)
            beforeBlock (pos);

        if (! config.threaded && pos / 256 != lastService)
        {
            pool->serviceUntilIdle();
            lastService = pos / 256;
        }

        blockEvents.clear();
        while (next < list.size() && list[next].time < pos + n)
        {
            auto e = list[next++];
            e.time = (std::int32_t) std::max<std::int64_t> (0, e.time - pos);
            blockEvents.push_back (e);
        }

        engine::OutputBuses buses;
        for (int b = 0; b < engine::numOutputBuses; ++b)
            if (busOn[(size_t) b] || b == 0)
            {
                const auto at = blocks.keepAudio ? pos : 0;
                buses.channels[(size_t) b] = { out.channels[(size_t) (2 * b)].data() + at, out.channels[(size_t) (2 * b + 1)].data() + at };
            }

        const auto cpu0 = kit::threadCpuSeconds();
        {
            const myzel::testing::CountAllocations count;
            const auto c0 = counter.read();
            eng->process ({ blockEvents.data(), blockEvents.size() }, context, buses, n);
            out.cycles += counter.read() - c0;
            out.allocations += count.count();
        }
        out.audioCpuSeconds += kit::threadCpuSeconds() - cpu0;

        pos += n;
        if (blocks.paced)
            out.worstLateMs = std::max (out.worstLateMs, 1000.0 * (seconds() - (double) pos / config.hostRate));

        if (pos % 4096 < n)
        {
            samples->deliver();
            eng->collectGarbage();
        }
    }

    out.voiceEvents = log.events;
    for (auto& e : out.voiceEvents)
        e.time -= out.startTime;
    return out;
}

//==============================================================================
juce::AudioBuffer<float> sineBuffer (double f, double rate, std::int64_t frames, int channels, double a, double phase)
{
    juce::AudioBuffer<float> b (channels, (int) frames);
    for (int c = 0; c < channels; ++c)
        for (std::int64_t i = 0; i < frames; ++i)
            b.setSample (c, (int) i, (float) (a * std::sin (2.0 * std::numbers::pi * f / rate * (double) i + phase)));
    return b;
}

engine::Zone wholeZone (const juce::String& id, const juce::String& sampleId, int rootKey)
{
    engine::Zone z;
    z.id = id;
    z.sampleId = sampleId;
    z.rootKey = rootKey;
    return z;
}

engine::SampleRef sampleOf (const juce::String& id, const juce::File& file)
{
    engine::SampleRef s;
    s.id = id;
    s.name = file.getFileNameWithoutExtension();
    s.absolutePath = file.getFullPathName();
    return s;
}

engine::Instrument bareInstrument()
{
    juce::Random ids (1);
    return engine::newInstrument (ids);
}

double semitonesFor (double r, double fileRate, double hostRate)
{
    return 12.0 * std::log2 (r * hostRate / fileRate);
}

} // namespace agate::measure
