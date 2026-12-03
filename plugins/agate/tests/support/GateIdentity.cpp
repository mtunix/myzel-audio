// Gate 1, identity (PLAN.md, Gates 1; src/dsp/engine/NOTES.md, Gates; ../stream/NOTES.md, Gates):
// a zone at its root, filters off, drive 0, ENV 1 at attack 0 and full sustain, velocity 127, level
// and pan 0, Volume 0 dB, the default slots at amount 0, file rate = host rate, the note held past
// the file's end. Every output sample equals the file's decoded sample to the bit (sign included),
// every sample after the end and on every other bus is +0.0. FTZ and DAZ are on (the engine's and
// the processor's ScopedNoDenormals), and the 32-bit files carry a −0.0 and denormals, which any
// multiply by 1.0 under DAZ would flush.
//
// Through the engine: every tier, resident and streaming (a 4 096-frame head, the loader run
// between blocks), blocks 1, 7, 64, 512 and seeded random sizes, Main, Out 2, and Out 2 switched
// off (Main). Through the processor: Draft, Standard and High resident in real time, Render
// offline streaming (the voice waits for its data), Draft, Standard and High streaming in real
// time, paced by the clock; Main, and Out 2 on and off in the bus layout.

#include "support/EngineRig.h"
#include "support/MeasureKit.h"
#include "support/ProcessorRig.h"

#include "dsp/stream/FrameReader.h"

#include <chrono>
#include <random>
#include <thread>

namespace agate::measure
{

namespace
{
    constexpr const char* gate = "identity";
    constexpr int fileFrames = 12000, tail = 2000, rootKey = 60;
    constexpr std::int64_t head = 4096;

    /** Noise at −6 dBFS with a stretch of exact zeros; 32-bit files add −0.0, denormals and the smallest normal. */
    juce::AudioBuffer<float> identitySignal (int channels, int bits, unsigned seed)
    {
        juce::Random rng ((juce::int64) seed);
        juce::AudioBuffer<float> b (channels, fileFrames);
        for (int c = 0; c < channels; ++c)
        {
            for (int i = 0; i < fileFrames; ++i)
                b.setSample (c, i, rng.nextFloat() - 0.5f);
            for (int i = fileFrames / 2; i < fileFrames / 2 + 64; ++i)
                b.setSample (c, i, 0.0f);
            if (bits == 32)
            {
                // Inside the head and inside the streamed part.
                for (const auto at : { 100, 7000 })
                {
                    b.setSample (c, at, -0.0f);
                    b.setSample (c, at + 1, 1.0e-40f);
                    b.setSample (c, at + 2, -3.0e-42f);
                    b.setSample (c, at + 3, std::numeric_limits<float>::min());
                }
            }
        }
        return b;
    }

    const char* tierName (player::Tier t)
    {
        switch (t)
        {
            case player::Tier::draft: return "Draft";
            case player::Tier::standard: return "Standard";
            case player::Tier::high: return "High";
            case player::Tier::render: return "Render";
        }
        return "?";
    }

    const char* channelName (int channels) { return channels == 1 ? "mono" : "stereo"; }

    std::string bitsName (int bits) { return bits == 32 ? "32-bit float" : std::to_string (bits) + "-bit"; }

    /** Samples, over every channel, that differ from the expectation: the file on `bus` (mono on both sides), +0.0 everywhere else. */
    long mismatches (const std::array<const std::vector<float>*, numChannels>& out, std::int64_t frames, const juce::AudioBuffer<float>& file, int bus,
                     std::int64_t* first)
    {
        long wrong = 0;
        *first = -1;
        for (int ch = 0; ch < numChannels; ++ch)
        {
            const auto* y = out[(size_t) ch];
            if (y == nullptr)
                continue;
            for (std::int64_t i = 0; i < frames; ++i)
            {
                const auto onBus = ch / 2 == bus;
                const auto fileChannel = std::min (ch % 2, file.getNumChannels() - 1);
                const auto expected = onBus && i < file.getNumSamples() ? file.getSample (fileChannel, (int) i) : 0.0f;
                const auto got = (*y)[(size_t) i];
                if (! juce::exactlyEqual (got, expected) || std::signbit (got) != std::signbit (expected))
                {
                    if (*first < 0 || i < *first)
                        *first = i;
                    ++wrong;
                }
            }
        }
        return wrong;
    }

    struct Layout
    {
        const char* name;
        int zoneOutput;     // 0 Main, 1 Out 2
        bool out2On;
        int expectedBus;
    };

    constexpr Layout layouts[] { { "Main", 0, true, 0 }, { "Out 2", 1, true, 1 }, { "Out 2 off: Main", 1, false, 0 } };

    struct BlockCase
    {
        std::string name;
        Blocks blocks;
    };

    std::vector<BlockCase> blockCases (bool quick)
    {
        std::vector<BlockCase> out;
        for (const auto size : quick ? std::vector<int> { 1, 7, 512 } : std::vector<int> { 1, 7, 64, 512 })
            out.push_back ({ "block " + std::to_string (size), { size, 0u, false } });
        out.push_back ({ "random blocks", { 512, 0x5eedu, false } });
        return out;
    }

    /** What the loader decodes from a file in memory: plane E. */
    juce::AudioBuffer<float> decoded (const MemoryFiles& files, const juce::File& path)
    {
        stream::SampleSource source;
        source.file = path;
        auto reader = files.source()->open (source);
        juce::AudioBuffer<float> out (stream::storedChannels (reader->numChannels), (int) reader->lengthInFrames);
        stream::readFrames (*reader, out.getArrayOfWritePointers(), out.getNumChannels(), 0, out.getNumSamples());
        return out;
    }

    //==========================================================================
    std::vector<Row> engineRows (double rate, int channels, int bits, bool streaming, bool quick)
    {
        MemoryFiles files;
        const auto path = files.add ("identity", identitySignal (channels, bits, (unsigned) (bits * 7 + channels)), rate, bits);
        const auto file = decoded (files, path);

        RigSetup setup;
        setup.hostRate = rate;
        setup.readers = files.source();
        setup.streaming.loadIntoRam = ! streaming;
        setup.streaming.preloadFrames = head;
        EngineRig rig (setup);

        const auto group = kit::format ("engine %s %s %s %s", kit::rateName (rate).c_str(), channelName (channels), bitsName (bits).c_str(),
                                        streaming ? "streaming" : "resident");
        std::vector<Row> rows;

        auto instrument = bareInstrument();
        instrument.samples.push_back (sampleOf ("s00000001", path));
        instrument.groups[0].zones.push_back (wholeZone ("z00000001", "s00000001", rootKey));
        std::string error;
        if (! rig.load (instrument, &error))
            return { kit::gated (gate, group, "load", 1.0, 0.0, 0.0, 0.0, "", error) };

        const auto tiers = quick ? std::vector<player::Tier> { player::Tier::draft, player::Tier::standard, player::Tier::render }
                                 : std::vector<player::Tier> { player::Tier::draft, player::Tier::standard, player::Tier::high, player::Tier::render };

        std::uint32_t underrunsBefore = 0;
        for (const auto& layout : layouts)
        {
            auto edited = rig.instrument();
            edited.groups[0].zones[0].output = layout.zoneOutput;
            rig.edit (edited);
            rig.busOn.fill (true);
            rig.busOn[1] = layout.out2On;

            for (const auto tier : tiers)
                for (const auto& b : blockCases (quick))
                {
                    if (layout.zoneOutput != 0 && (tier != player::Tier::standard || b.blocks.size != 512 || b.blocks.randomSeed != 0))
                        continue;

                    rig.engine().reset();
                    rig.context.parameters.quality = tier;
                    const auto frames = (std::int64_t) file.getNumSamples() + tail;
                    const auto r = rig.render ({ events::on (0, rootKey, 1.0f) }, frames, b.blocks);

                    std::array<const std::vector<float>*, numChannels> out {};
                    for (int ch = 0; ch < numChannels; ++ch)
                        out[(size_t) ch] = &r.channels[(size_t) ch];
                    std::int64_t first = -1;
                    const auto wrong = mismatches (out, frames, file, layout.expectedBus, &first);
                    const auto underruns = rig.telemetry().underruns.load() - underrunsBefore;
                    underrunsBefore += underruns;

                    rows.push_back (kit::gated (gate, group, kit::format ("%s, %s, %s", tierName (tier), b.name.c_str(), layout.name), (double) wrong, 0.0, 0.0,
                                                0.0, "samples",
                                                wrong == 0 ? std::string() : kit::format ("first at %lld", (long long) first)));
                    if (underruns != 0)
                        rows.push_back (kit::gated (gate, group, kit::format ("%s, %s, %s: underruns", tierName (tier), b.name.c_str(), layout.name),
                                                    (double) underruns, 0.0, 0.0, 0.0, ""));
                }
        }
        return rows;
    }

    //==========================================================================
    /** The processor's render with blocks as `blocks` says, paced by the clock when asked; every output channel. The rate is passed: prepareToPlay does not set getSampleRate(). */
    juce::AudioBuffer<float> renderProcessor (AgateProcessor& p, double rate, int total, const Blocks& blocks, int maxBlock)
    {
        const auto channels = std::max (p.getTotalNumInputChannels(), p.getTotalNumOutputChannels());
        juce::AudioBuffer<float> out (channels, total);
        juce::AudioBuffer<float> block (channels, maxBlock);
        std::mt19937 rng (blocks.randomSeed);
        std::uniform_int_distribution<int> sizes (1, maxBlock);
        const auto start = std::chrono::steady_clock::now();

        for (int pos = 0; pos < total;)
        {
            const auto n = std::min (total - pos, blocks.randomSeed != 0 ? sizes (rng) : blocks.size);
            if (blocks.paced)
                while (std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count() < (double) pos / rate)
                    std::this_thread::sleep_for (std::chrono::microseconds (200));

            juce::MidiBuffer midi;
            if (pos == 0)
                midi.addEvent (juce::MidiMessage::noteOn (1, rootKey, (juce::uint8) 127), 0);

            juce::AudioBuffer<float> view (block.getArrayOfWritePointers(), channels, 0, n);
            for (int c = 0; c < channels; ++c)
                juce::FloatVectorOperations::fill (view.getWritePointer (c), 0.25f, n);     // what a host leaves in the buffer
            p.processBlock (view, midi);
            for (int c = 0; c < channels; ++c)
                out.copyFrom (c, pos, view, c, 0, n);
            pos += n;
        }
        return out;
    }

    std::vector<Row> processorRows (double rate, int channels, int bits, bool quick)
    {
        std::vector<Row> rows;
        const testing::TempFolder temp;
        const auto path = temp.dir.getChildFile ("identity.wav");
        if (! testing::writeWav (path, identitySignal (channels, bits, (unsigned) (bits * 7 + channels)), rate, bits))
            return { kit::gated (gate, "processor", "write the file", 1.0, 0.0, 0.0, 0.0, "") };
        const auto file = testing::decodeFile (path);
        if (! file)
            return { kit::gated (gate, "processor", "decode the file", 1.0, 0.0, 0.0, 0.0, "") };

        const auto group = kit::format ("processor %s %s %s", kit::rateName (rate).c_str(), channelName (channels), bitsName (bits).c_str());
        constexpr int maxBlock = 512;

        struct Case
        {
            std::string name;
            player::Tier tier;
            bool streaming, offline;
            Blocks blocks;
            unsigned auxMask;
            int zoneOutput, expectedBus;
        };
        std::vector<Case> cases;
        for (const auto tier : { player::Tier::draft, player::Tier::standard, player::Tier::high })
            for (const auto& b : blockCases (quick))
                if (! quick || tier == player::Tier::standard)
                    cases.push_back ({ kit::format ("%s resident, %s", tierName (tier), b.name.c_str()), tier, false, false, b.blocks, 0u, 0, 0 });
        for (const auto& b : blockCases (quick))
            cases.push_back ({ kit::format ("Render offline streaming, %s", b.name.c_str()), player::Tier::render, true, true, b.blocks, 0u, 0, 0 });
        for (const auto tier : { player::Tier::draft, player::Tier::standard, player::Tier::high })
            if (! quick || tier == player::Tier::standard)
                cases.push_back ({ kit::format ("%s streaming in real time, block 64, paced", tierName (tier)), tier, true, false, { 64, 0u, true }, 0u, 0, 0 });
        cases.push_back ({ "Standard resident, block 512, Out 2", player::Tier::standard, false, false, { 512, 0u, false }, 1u, 1, 1 });
        cases.push_back ({ "Standard resident, block 512, Out 2 off: Main", player::Tier::standard, false, false, { 512, 0u, false }, 0u, 1, 0 });

        for (const auto& c : cases)
        {
            AgateProcessor p;
            if (! p.setBusesLayout (testing::layout (juce::AudioChannelSet::disabled(), juce::AudioChannelSet::stereo(), c.auxMask)))
            {
                rows.push_back (kit::gated (gate, group, c.name + ": layout", 1.0, 0.0, 0.0, 0.0, ""));
                continue;
            }
            p.prepareToPlay (rate, maxBlock);
            p.setNonRealtime (c.offline);
            testing::setParameter (p, params::quality, (float) std::min ((int) c.tier, 2));

            stream::StreamSettings settings;
            settings.loadIntoRam = ! c.streaming;
            settings.preloadFrames = head;
            p.getInstrumentHost().setStreamSettings (settings);

            juce::Random ids (7);
            auto instrument = engine::newInstrument (ids);
            instrument.samples.push_back (testing::sampleRef ("s00000001", path));
            auto zone = testing::zoneOf ("z00000001", "s00000001", rootKey);
            zone.output = c.zoneOutput;
            instrument.groups[0].zones.push_back (zone);
            engine::assignHandles (instrument);
            p.setInstrumentData (instrument, {});
            if (! testing::waitUntilSettled (p))
            {
                rows.push_back (kit::gated (gate, group, c.name + ": load", 1.0, 0.0, 0.0, 0.0, ""));
                continue;
            }

            const auto total = file->getNumSamples() + tail;
            const auto out = renderProcessor (p, rate, total, c.blocks, maxBlock);

            std::array<std::vector<float>, numChannels> copies;
            std::array<const std::vector<float>*, numChannels> view {};
            for (int bus = 0; bus < engine::numOutputBuses; ++bus)
            {
                const auto* b = p.getBus (false, bus);
                if (b == nullptr || ! b->isEnabled())
                    continue;
                for (int side = 0; side < 2; ++side)
                {
                    const auto ch = p.getChannelIndexInProcessBlockBuffer (false, bus, side);
                    copies[(size_t) (2 * bus + side)].assign (out.getReadPointer (ch), out.getReadPointer (ch) + total);
                    view[(size_t) (2 * bus + side)] = &copies[(size_t) (2 * bus + side)];
                }
            }

            std::int64_t first = -1;
            const auto wrong = mismatches (view, total, *file, c.expectedBus, &first);
            rows.push_back (kit::gated (gate, group, c.name, (double) wrong, 0.0, 0.0, 0.0, "samples",
                                        wrong == 0 ? std::string() : kit::format ("first at %lld", (long long) first)));
            if (const auto u = p.getTelemetry().underruns.load(); u != 0)
                rows.push_back (kit::gated (gate, group, c.name + ": underruns", (double) u, 0.0, 0.0, 0.0, ""));
        }
        return rows;
    }
} // namespace

std::vector<Row> identity (const Options& o)
{
    const auto rates = kit::ratesOr (o, o.quick ? std::vector<double> { 48000.0 } : std::vector<double> { 44100.0, 48000.0, 96000.0 });
    const auto formats = o.quick ? std::vector<std::pair<int, int>> { { 2, 24 }, { 1, 32 } }
                                 : std::vector<std::pair<int, int>> { { 1, 16 }, { 1, 24 }, { 1, 32 }, { 2, 16 }, { 2, 24 }, { 2, 32 } };

    std::vector<kit::Job> jobs;
    for (const auto rate : rates)
        for (const auto& [channels, bits] : formats)
            for (const auto streaming : { false, true })
                jobs.push_back ([=] { return engineRows (rate, channels, bits, streaming, o.quick); });
    auto rows = kit::runJobs (jobs, o.jobs);

    // The processors share the process-wide sample store, which is the message thread's: one at a time.
    for (const auto rate : rates)
        for (const auto& [channels, bits] : formats)
        {
            auto more = processorRows (rate, channels, bits, o.quick);
            rows.insert (rows.end(), more.begin(), more.end());
        }
    return rows;
}

} // namespace agate::measure
