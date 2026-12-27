// AgateContent: builds, packs and checks the factory content pack (README.md beside this file) from the
// instrument specs factory.py writes, through Agate's own analysis, document writer, pack writer and
// processor. Offline tool: it reads and writes files freely.
//
//     AgateContent build SPEC STAGE          one instrument: samples cropped, looped, FLAC; the .agate; its level
//     AgateContent loop SPEC STAGE           the Quick loop: the kit renders the pattern, a Slice drop slices it
//     AgateContent pack STAGE PACK ORDER [LICENCE...]
//     AgateContent check PACK SPECS OUT LISTENING

#include "support/Measure.h"
#include "support/MeasureKit.h"
#include "support/ProcessorRig.h"

#include "common/plugin/PresetManager.h"
#include "common/plugin/SettingsFile.h"
#include "dsp/analysis/AudioFile.h"
#include "dsp/analysis/AutoLoop.h"
#include "dsp/analysis/Crop.h"
#include "dsp/analysis/Loudness.h"
#include "dsp/analysis/Pitch.h"
#include "dsp/build/Drop.h"
#include "dsp/engine/InstrumentModel.h"
#include "formats/AgateDocument.h"
#include "formats/Fingerprint.h"
#include "formats/Import.h"
#include "formats/Pack.h"
#include "formats/PackZip.h"
#include "formats/Relink.h"
#include "formats/SampleFiles.h"
#include "plugin/InstrumentBuilder.h"
#include "plugin/Presets.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_events/juce_events.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <optional>
#include <set>

using namespace agate;

namespace
{
    constexpr double hostRate = 48000.0;
    constexpr int blockSize = 256;
    constexpr float zoneLevelMinDb = -96.0f, zoneLevelMaxDb = 24.0f;   // a zone's level range (engine::Zone::levelDb)
    constexpr float levelTargetDb = -3.0f;          // the chord at velocity 127 peaks here (README.md, Levels)
    constexpr float peakLimitDb = -1.0f;            // the check: never above this
    constexpr std::int64_t loopGuardFrames = 512;   // kept after a loop's end, never played

    [[noreturn]] void fail (const juce::String& message)
    {
        std::fprintf (stderr, "AgateContent: %s\n", message.toRawUTF8());
        std::exit (1);
    }

    /** User, factory, relink, cache and settings places in a scratch folder, so a run never touches the user's. */
    struct Places
    {
        juce::File dir;

        explicit Places (const juce::File& under)
            : dir (under.getChildFile (".agate-content-" + juce::String::toHexString (juce::Random::getSystemRandom().nextInt64())))
        {
            dir.createDirectory();
            myzel::plugin::PresetManager::setUserPresetDirectoryOverride (dir.getChildFile ("Instruments"));
            presets::setFactoryDirectoryOverride (dir.getChildFile ("Factory"));
            formats::relink::setMemoryFile (dir.getChildFile ("Relink.json"));
            formats::zip::setCacheRoot (dir.getChildFile ("Cache"));
            myzel::plugin::settingsFile::setOverride (dir.getChildFile ("Agate.settings"));
        }

        ~Places()
        {
            myzel::plugin::PresetManager::setUserPresetDirectoryOverride ({});
            presets::setFactoryDirectoryOverride ({});
            formats::relink::setMemoryFile ({});
            formats::zip::setCacheRoot ({});
            myzel::plugin::settingsFile::setOverride ({});
            dir.deleteRecursively();
        }
    };

    juce::var readJson (const juce::File& file)
    {
        juce::var v;
        const auto r = juce::JSON::parse (file.loadFileAsString(), v);
        if (r.failed() || ! v.isObject())
            fail (file.getFullPathName() + ": " + (r.failed() ? r.getErrorMessage() : juce::String ("not an object")));
        return v;
    }

    double num (const juce::var& v, const char* key, double fallback)
    {
        const auto x = v.getProperty (key, fallback);
        return x.isVoid() ? fallback : (double) x;
    }

    juce::String str (const juce::var& v, const char* key, const juce::String& fallback = {})
    {
        return v.hasProperty (key) ? v[key].toString() : fallback;
    }

    int countZones (const engine::Instrument& instrument, bool missingOnly)
    {
        int n = 0;
        for (const auto& g : instrument.groups)
            for (const auto& z : g.zones)
                n += (! missingOnly || z.missing) ? 1 : 0;
        return n;
    }

    //==========================================================================
    /** A processor with the instrument loaded and settled, every aux off; nullopt with the reason when it does not load. */
    std::unique_ptr<AgateProcessor> loadProcessor (const juce::File& file, const juce::String& item, juce::String& why, double* loadMs = nullptr)
    {
        auto p = std::make_unique<AgateProcessor>();
        p->setBusesLayout (testing::layout (juce::AudioChannelSet::disabled(), juce::AudioChannelSet::stereo()));
        p->prepareToPlay (hostRate, blockSize);
        const auto start = juce::Time::getMillisecondCounterHiRes();
        p->loadInstrumentFile (file, item);
        if (! testing::waitUntilSettled (*p, 120000))
        {
            why = "did not settle in 120 s";
            return nullptr;
        }
        if (loadMs != nullptr)
            *loadMs = juce::Time::getMillisecondCounterHiRes() - start;
        if (countZones (p->getInstrumentHost().instrument(), false) == 0)
        {
            why = "no zones loaded";
            return nullptr;
        }
        return p;
    }

    struct Note
    {
        int key = 60;
        double start = 0.0, length = 1.0;   // seconds
        int velocity = 100;
    };

    std::vector<Note> notesOf (const juce::var& list, double bpm)
    {
        std::vector<Note> out;
        if (auto* a = list.getArray())
            for (const auto& n : *a)
                out.push_back ({ (int) n[0], (double) n[1] * 60.0 / bpm, (double) n[2] * 60.0 / bpm, (int) n[3] });
        return out;
    }

    struct Render
    {
        juce::AudioBuffer<float> main;
        double cpuSeconds = 0.0;            // the calling thread's CPU time inside processBlock
        int maxVoices = 0;
        std::uint32_t underruns = 0;
    };

    /** Renders the notes on Main, channel 1, with `tail` seconds after the last note-off. */
    Render render (AgateProcessor& p, const std::vector<Note>& notes, double tail)
    {
        double end = 0.0;
        juce::MidiBuffer midi;
        for (const auto& n : notes)
        {
            const auto on = (int) std::llround (n.start * hostRate);
            const auto off = (int) std::llround ((n.start + n.length) * hostRate);
            midi.addEvent (juce::MidiMessage::noteOn (1, n.key, (juce::uint8) juce::jlimit (1, 127, n.velocity)), on);
            midi.addEvent (juce::MidiMessage::noteOff (1, n.key), std::max (on + 1, off));
            end = std::max (end, n.start + n.length);
        }
        const auto total = (int) std::llround ((end + tail) * hostRate);
        const auto channels = std::max (p.getTotalNumInputChannels(), p.getTotalNumOutputChannels());
        Render r;
        r.main.setSize (2, total);
        juce::AudioBuffer<float> block (channels, blockSize);
        const auto underrunsBefore = p.getTelemetry().underruns.load();
        for (int start = 0; start < total; start += blockSize)
        {
            const auto n = std::min (blockSize, total - start);
            juce::MidiBuffer slice;
            for (const auto m : midi)
                if (m.samplePosition >= start && m.samplePosition < start + n)
                    slice.addEvent (m.getMessage(), m.samplePosition - start);
            juce::AudioBuffer<float> view (block.getArrayOfWritePointers(), channels, 0, n);
            view.clear();
            const auto cpu = measure::kit::threadCpuSeconds();
            p.processBlock (view, slice);
            r.cpuSeconds += measure::kit::threadCpuSeconds() - cpu;
            r.maxVoices = std::max (r.maxVoices, p.getTelemetry().activeVoices.load());
            for (int c = 0; c < 2; ++c)
                r.main.copyFrom (c, start, view, c, 0, n);
        }
        r.underruns = p.getTelemetry().underruns.load() - underrunsBefore;
        return r;
    }

    double peakDb (const juce::AudioBuffer<float>& b)
    {
        float peak = 0.0f;
        for (int c = 0; c < b.getNumChannels(); ++c)
            peak = std::max (peak, b.getMagnitude (c, 0, b.getNumSamples()));
        return 20.0 * std::log10 (std::max (1.0e-12, (double) peak));
    }

    std::vector<Note> chordOf (const juce::var& spec)
    {
        std::vector<Note> out;
        if (auto* a = spec["chord"].getArray())
            for (const auto& k : *a)
                out.push_back ({ (int) k, 0.0, 2.0, 127 });
        return out;
    }

    bool writeAudio (const juce::File& file, const juce::AudioBuffer<float>& audio, double rate, int bits, bool flac)
    {
        file.getParentDirectory().createDirectory();
        file.deleteFile();
        std::unique_ptr<juce::OutputStream> stream (file.createOutputStream().release());
        if (stream == nullptr)
            return false;
        std::unique_ptr<juce::AudioFormat> format;
        if (flac)
            format = std::make_unique<juce::FlacAudioFormat>();
        else
            format = std::make_unique<juce::WavAudioFormat>();
        const auto options = juce::AudioFormatWriterOptions()
                                 .withSampleRate (rate)
                                 .withNumChannels (audio.getNumChannels())
                                 .withBitsPerSample (bits)
                                 .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::integral);
        auto writer = format->createWriterFor (stream, options);
        return writer != nullptr && writer->writeFromAudioSampleBuffer (audio, 0, audio.getNumSamples());
    }

    //==========================================================================
    /** The seam metrics of a loop (src/dsp/analysis/NOTES.md, Auto-loop): its body baked per channel, the mean, three passes. */
    measure::SeamMetrics loopMetrics (const analysis::Audio& audio, const analysis::LoopCandidate& c)
    {
        const auto length = c.end - c.start;
        std::vector<double> mean ((size_t) length, 0.0);
        for (const auto& ch : audio.channels)
        {
            const auto body = analysis::bakedLoopBody (ch, c);
            for (size_t i = 0; i < body.size() && i < mean.size(); ++i)
                mean[i] += body[i] / (double) audio.channels.size();
        }
        std::vector<double> m;
        m.reserve ((size_t) (3 * length));
        for (int pass = 0; pass < 3; ++pass)
            m.insert (m.end(), mean.begin(), mean.end());
        return measure::seamMetrics (m, length, 2 * length, audio.rate);
    }

    bool passes (const measure::SeamMetrics& m) { return m.step <= 1.0 && m.jump <= 1.0; }

    struct Processed
    {
        juce::File file;                    // the FLAC written
        engine::SampleInfo info;
        std::optional<engine::LoopSettings> loop;
        juce::DynamicObject::Ptr row = new juce::DynamicObject();
        double attackLufs = -200.0;
        double sustainLufs = -200.0;        // K-weighted, 0.5 to 2 s: a held note's level (README.md, Levels)
    };

    /** Decodes a source sample, analyses it, crops it (to its loop's end when looped) and writes it as FLAC. */
    Processed processSample (const juce::File& source, const juce::File& dest, bool pitched, bool autoLoop, float cropDb, int root)
    {
        analysis::FileInfo info;
        juce::String why;
        auto audio = analysis::readAudio (source, 0, -1, info, why);
        if (! audio)
            fail (source.getFullPathName() + ": " + why);

        Processed out;
        auto& row = *out.row;
        row.setProperty ("source", source.getFullPathName());
        row.setProperty ("file", dest.getFileName());
        row.setProperty ("root", root);
        row.setProperty ("rate", info.rate);
        row.setProperty ("bits", info.bits);
        row.setProperty ("sourceFrames", (juce::int64) audio->frames());

        const auto loudness = analysis::measureLoudness (*audio);
        out.attackLufs = std::isfinite (loudness.attack) ? loudness.attack : -200.0;
        row.setProperty ("attackLufs", out.attackLufs);
        {
            // Blocks of 400 ms every 100 ms from the file's start: those inside 0.5 to 2 s, or from 0.5 s on in a shorter file.
            double sum = 0.0;
            int n = 0;
            for (size_t i = 5; i < loudness.blockPowers.size() && i <= 16; ++i, ++n)
                sum += loudness.blockPowers[i];
            out.sustainLufs = n > 0 && sum > 0.0 ? -0.691 + 10.0 * std::log10 (sum / n) : out.attackLufs;
        }
        row.setProperty ("sustainLufs", out.sustainLufs);
        row.setProperty ("peakDb", std::isfinite (loudness.peakDb) ? loudness.peakDb : -200.0);

        std::optional<analysis::PitchResult> pitch;
        if (pitched || autoLoop)
        {
            pitch = analysis::analysePitch (audio->mono, audio->rate).result;
            row.setProperty ("voiced", pitch->voiced);
            row.setProperty ("detectedKey", pitch->voiced ? pitch->rootKey : -1);
            row.setProperty ("detectedCents", pitch->voiced ? (double) pitch->cents : 0.0);
            row.setProperty ("confident", pitch->confident);
        }

        auto crop = analysis::findCrop (*audio, cropDb);
        if (crop.silent)
            crop = { 0, audio->frames(), 0, 0, false };

        if (autoLoop)
        {
            std::vector<analysis::LoopCandidate> candidates;
            if (pitch && pitch->voiced && pitch->stableEnd > pitch->stableStart)
                candidates = analysis::findLoops ({ &audio->mono, audio->rate, pitch->stableStart, pitch->stableEnd, pitch->trackerF0 });
            int chosen = -1;
            measure::SeamMetrics chosenMetrics;
            for (size_t i = 0; i < candidates.size(); ++i)
            {
                const auto m = loopMetrics (*audio, candidates[i]);
                if (passes (m))
                {
                    chosen = (int) i;
                    chosenMetrics = m;
                    break;
                }
            }
            if (chosen < 0 && ! candidates.empty())
            {
                chosen = 0;
                chosenMetrics = loopMetrics (*audio, candidates[0]);
            }
            row.setProperty ("loopCandidates", (int) candidates.size());
            if (chosen >= 0)
            {
                auto loop = build::autoLoopOf (candidates[(size_t) chosen]);
                row.setProperty ("loopRank", chosen);
                row.setProperty ("loopStep", chosenMetrics.step);
                row.setProperty ("loopJump", chosenMetrics.jump);
                row.setProperty ("loopPassesSource", passes (chosenMetrics));
                if (crop.start > loop.start - loop.crossfade)
                    crop.start = 0, crop.fadeIn = 0;
                crop.end = std::min (audio->frames(), loop.end + loopGuardFrames);
                crop.fadeOut = std::min<std::int64_t> (64, loopGuardFrames);
                loop.start -= crop.start;
                loop.end -= crop.start;
                out.loop = loop;
            }
        }

        const auto cropped = analysis::applyCrop (audio->channels, crop);
        juce::AudioBuffer<float> buffer ((int) cropped.size(), (int) cropped[0].size());
        for (int c = 0; c < buffer.getNumChannels(); ++c)
            std::copy (cropped[(size_t) c].begin(), cropped[(size_t) c].end(), buffer.getWritePointer (c));
        const auto bits = info.bits <= 16 && ! info.floatingPoint ? 16 : 24;
        if (! writeAudio (dest, buffer, info.rate, bits, true))
            fail ("cannot write " + dest.getFullPathName());

        out.file = dest;
        out.info = { buffer.getNumSamples(), info.rate, buffer.getNumChannels(), bits, "FLAC" };
        row.setProperty ("cropStart", (juce::int64) crop.start);
        row.setProperty ("frames", buffer.getNumSamples());
        row.setProperty ("bytes", (juce::int64) dest.getSize());

        // The loop again on the file as written: what the pack holds is what passes.
        if (out.loop)
        {
            analysis::FileInfo writtenInfo;
            auto written = analysis::readAudio (dest, 0, -1, writtenInfo, why);
            if (! written)
                fail (dest.getFullPathName() + ": " + why);
            const analysis::LoopCandidate c { out.loop->start, out.loop->end, 0.0f, out.loop->crossfadeR, out.loop->crossfade };
            const auto m = loopMetrics (*written, c);
            row.setProperty ("loopStepWritten", m.step);
            row.setProperty ("loopJumpWritten", m.jump);
            row.setProperty ("loopPasses", passes (m));
        }
        return out;
    }

    //==========================================================================
    juce::String drawUnique (engine::IdKind kind, juce::Random& rng, std::set<juce::String>& taken)
    {
        auto id = engine::drawId (kind, rng, [&] (const juce::String& s) { return taken.contains (s); });
        taken.insert (id);
        return id;
    }

    /** The drop draws its ids at random: they are drawn again from the slug, every reference with them, so a
        rebuild writes the same document. Returns the document as read back. */
    engine::Instrument redrawIds (const juce::File& doc, const juce::String& slug)
    {
        const auto read = formats::readDocumentFile (doc);
        if (read.result.failed())
            fail (read.result.getErrorMessage());
        juce::Random rng ((juce::int64) formats::xxh64 (slug.toRawUTF8(), (size_t) slug.getNumBytesAsUTF8()));
        std::set<juce::String> taken;
        std::vector<std::pair<engine::IdKind, juce::StringArray>> kinds;
        for (const auto kind : { engine::IdKind::sample, engine::IdKind::group, engine::IdKind::zone, engine::IdKind::slot })
        {
            kinds.push_back ({ kind, engine::idsOf (read.instrument, kind) });
            for (const auto& id : kinds.back().second)
                taken.insert (id);
        }
        auto text = doc.loadFileAsString();
        for (const auto& [kind, ids] : kinds)
            for (const auto& id : ids)
                text = text.replace ("\"" + id + "\"", "\"" + drawUnique (kind, rng, taken) + "\"");
        if (! doc.replaceWithText (text))
            fail ("cannot write " + doc.getFullPathName());
        const auto again = formats::readDocumentFile (doc);
        if (again.result.failed())
            fail (again.result.getErrorMessage());
        return again.instrument;
    }

    void setMeta (engine::Instrument& inst, const juce::var& spec)
    {
        inst.meta.name = str (spec, "name");
        inst.meta.author = str (spec, "author");
        inst.meta.description = str (spec, "description");
        inst.meta.category = str (spec, "category");
        inst.meta.keywords.clear();
        if (auto* k = spec["keywords"].getArray())
            for (const auto& w : *k)
                inst.meta.keywords.push_back (w.toString());
        const auto& l = spec["licence"];
        inst.meta.licence = engine::Licence { str (l, "spdx"), str (l, "attribution"), str (l, "url") };
        formats::stampGenerator (inst);
    }

    /** Sample paths relative to the stage, '/'-separated, as the pack writer and the reader expect. */
    void relativePaths (engine::Instrument& inst, const juce::File& stage)
    {
        for (auto& s : inst.samples)
            if (s.absolutePath.isNotEmpty())
                s.path = juce::File (s.absolutePath).getRelativePathFrom (stage).replaceCharacter ('\\', '/');
    }

    juce::File documentOf (const juce::File& stage, const juce::var& spec) { return stage.getChildFile (str (spec, "slug") + ".agate"); }

    /** Sets the volume so the chord at velocity 127, or the demo phrase where it peaks higher, peaks at levelTargetDb;
        returns that peak before and after. */
    std::pair<double, double> calibrateLevel (engine::Instrument& inst, const juce::File& doc, const juce::var& spec)
    {
        const auto chord = chordOf (spec);
        const auto peakOf = [&]
        {
            juce::String why;
            auto p = loadProcessor (doc, {}, why);
            if (p == nullptr)
                fail (doc.getFullPathName() + ": " + why);
            const auto& demo = spec["demo"];
            return std::max (peakDb (render (*p, chord, 3.0).main),
                             peakDb (render (*p, notesOf (demo["notes"], num (demo, "bpm", 100.0)), 3.0).main));
        };
        const auto before = peakOf();
        inst.globals.volume = juce::jlimit (-60.0f, 12.0f, inst.globals.volume + (float) (levelTargetDb - before));
        inst.globals.volume = std::round (inst.globals.volume * 10.0f) / 10.0f;
        if (const auto r = formats::writeDocumentFile (inst, doc); r.failed())
            fail (r.getErrorMessage());
        return { before, peakOf() };
    }

    void writeReport (const juce::File& file, const juce::var& report)
    {
        file.getParentDirectory().createDirectory();
        file.replaceWithText (juce::JSON::toString (report));
    }

    //==========================================================================
    int cmdBuild (const juce::File& specFile, const juce::File& stage)
    {
        const auto spec = readJson (specFile);
        const auto name = str (spec, "name");
        const auto slug = str (spec, "slug");
        const bool pitched = (bool) spec.getProperty ("pitched", true);
        const auto cropDb = (float) num (spec, "cropDb", -60.0);
        const auto samplesDir = stage.getChildFile ("Samples").getChildFile (formats::zip::safeComponent (name, slug));
        samplesDir.deleteRecursively();
        samplesDir.createDirectory();

        juce::Random rng ((juce::int64) formats::xxh64 (slug.toRawUTF8(), (size_t) slug.getNumBytesAsUTF8()));
        auto inst = engine::newInstrument (rng);
        inst.groups.clear();
        std::set<juce::String> taken;
        for (const auto& slot : inst.matrix)
            taken.insert (slot.id);

        std::map<juce::String, std::pair<juce::String, Processed>> bySource;     // source path -> (sample id, result)
        std::set<juce::String> names;
        juce::Array<juce::var> rows;
        struct Layer
        {
            double sum = 0.0;                                   // attack (sustain when looped) LUFS plus zone level, summed over the layer's zones
            int n = 0;
            std::vector<std::pair<size_t, size_t>> zones;       // (group, zone)
            double loudness() const { return sum / n; }
        };
        std::map<std::tuple<juce::String, int, int>, Layer> layers;   // (group, keyLo, velLo)
        int levelsClamped = 0;
        std::int64_t bytes = 0;
        int loops = 0, loopsPassing = 0, keyAgree = 0, keyOctave = 0, keyOther = 0, keyUnvoiced = 0, tuneOff = 0;
        double tuneWorst = 0.0;
        juce::Array<juce::var> tuneOffZones;

        for (const auto& gv : *spec["groups"].getArray())
        {
            engine::Group g;
            g.id = drawUnique (engine::IdKind::group, rng, taken);
            g.name = str (gv, "name");
            if (str (gv, "trigger") == "release")
                g.rules.trigger = engine::Trigger::release;
            g.choke.chokeClass = (int) num (gv, "chokeClass", 0);
            if (auto* by = gv["chokedBy"].getArray())
                for (const auto& c : *by)
                    g.choke.chokedBy |= 1u << ((int) c - 1);

            for (const auto& zv : *gv["zones"].getArray())
            {
                const juce::File source (str (zv, "file"));
                const auto loop = str (zv, "loop", "none") == "auto";
                const auto root = (int) num (zv, "root", 60);
                auto it = bySource.find (source.getFullPathName());
                if (it == bySource.end())
                {
                    auto base = formats::zip::safeComponent (source.getFileNameWithoutExtension(), "sample");
                    auto fileName = base + ".flac";
                    for (int n = 2; names.contains (fileName); ++n)
                        fileName = base + " (" + juce::String (n) + ").flac";
                    names.insert (fileName);
                    auto processed = processSample (source, samplesDir.getChildFile (fileName), pitched, loop, cropDb, root);
                    engine::SampleRef ref;
                    ref.id = drawUnique (engine::IdKind::sample, rng, taken);
                    ref.name = processed.file.getFileNameWithoutExtension();
                    ref.absolutePath = processed.file.getFullPathName();
                    ref.fingerprint = *formats::fingerprintOf (processed.file);
                    ref.info = processed.info;
                    inst.samples.push_back (ref);
                    bytes += processed.file.getSize();
                    processed.row->setProperty ("sourceRef", str (zv, "source"));
                    processed.row->setProperty ("sourceRoot", (int) num (zv, "sourceRoot", root));
                    processed.row->setProperty ("sourceWhat", str (zv, "sourceWhat"));
                    processed.row->setProperty ("group", g.name);
                    if (processed.row->hasProperty ("detectedKey") && (bool) processed.row->getProperty ("voiced"))
                    {
                        const auto d = (int) processed.row->getProperty ("detectedKey") - root;
                        if (d == 0)
                            ++keyAgree;
                        else if (d % 12 == 0)
                            ++keyOctave;
                        else
                            ++keyOther;
                    }
                    else if (pitched)
                        ++keyUnvoiced;
                    if (processed.loop)
                    {
                        ++loops;
                        loopsPassing += (bool) processed.row->getProperty ("loopPasses") ? 1 : 0;
                    }
                    rows.add (juce::var (processed.row.get()));
                    it = bySource.emplace (source.getFullPathName(), std::make_pair (ref.id, std::move (processed))).first;
                }
                const auto& processed = it->second.second;

                engine::Zone z;
                z.id = drawUnique (engine::IdKind::zone, rng, taken);
                z.name = processed.file.getFileNameWithoutExtension();
                z.sampleId = it->second.first;
                z.rootKey = root;
                z.keyLo = (int) num (zv, "keyLo", root);
                z.keyHi = (int) num (zv, "keyHi", root);
                z.velLo = (int) num (zv, "velLo", 1);
                z.velHi = (int) num (zv, "velHi", 127);
                // The source's level beyond the engine's range (VSCO's viola has +28 dB) is held at its edge.
                z.levelDb = (float) num (zv, "levelDb", 0.0);
                if (z.levelDb > zoneLevelMaxDb || z.levelDb < zoneLevelMinDb)
                {
                    z.levelDb = juce::jlimit (zoneLevelMinDb, zoneLevelMaxDb, z.levelDb);
                    ++levelsClamped;
                }
                z.rrPosition = (int) num (zv, "rrPosition", 0);
                z.rrLength = (int) num (zv, "rrLength", 0);
                z.oneShot = ! pitched || (bool) zv["oneShot"];
                z.fineTune = (float) num (zv, "fineTune", 0.0);

                // Tuning against the pitch tracker where it names the same pitch class: reported, and listed above 25 cents.
                if (processed.row->hasProperty ("detectedKey") && (bool) processed.row->getProperty ("voiced"))
                {
                    const auto heard = (double) (int) processed.row->getProperty ("detectedKey") + (double) processed.row->getProperty ("detectedCents") / 100.0;
                    const auto off = heard + z.fineTune / 100.0 - root;
                    const auto wrapped = off - 12.0 * std::round (off / 12.0);
                    if (std::abs (wrapped) <= 0.5)
                    {
                        tuneWorst = std::max (tuneWorst, std::abs (wrapped) * 100.0);
                        if (std::abs (wrapped) > 0.25)
                        {
                            ++tuneOff;
                            tuneOffZones.add (z.name + " " + juce::String (wrapped * 100.0, 0) + " cents");
                        }
                    }
                }
                if (processed.loop)
                    z.loop = *processed.loop;
                g.zones.push_back (z);

                auto& l = layers[{ g.name, z.keyLo, z.velLo }];
                l.sum += (loop ? processed.sustainLufs : processed.attackLufs) + z.levelDb;
                l.n += 1;
                l.zones.push_back ({ inst.groups.size(), g.zones.size() - 1 });
            }
            inst.groups.push_back (std::move (g));
        }

        // Layer order (README.md, Levels): each key's layers, soft to loud, must not get quieter at a layer boundary
        // (attack loudness plus zone level, 0.5 LU slack). A layer louder than the one above it is turned down to that
        // one's loudness, from the top down, so the loudest layer and the balance across keys stay the source's.
        juce::Array<juce::var> disorder;
        int stacks = 0, levelled = 0;
        std::vector<Layer*> stack;
        const auto levelStack = [&]
        {
            stacks += std::max (0, (int) stack.size() - 1);
            for (int i = (int) stack.size() - 2; i >= 0; --i)
            {
                const auto above = stack[(size_t) i + 1]->loudness(), here = stack[(size_t) i]->loudness();
                if (here <= above + 0.5)
                    continue;
                const auto delta = above - here;
                for (const auto& [gi, zi] : stack[(size_t) i]->zones)
                    inst.groups[gi].zones[zi].levelDb += (float) delta;
                stack[(size_t) i]->sum += delta * stack[(size_t) i]->n;
                ++levelled;
            }
            stack.clear();
        };
        for (auto a = layers.begin(); a != layers.end(); ++a)
        {
            stack.push_back (&a->second);
            const auto b = std::next (a);
            if (b == layers.end() || std::get<0> (b->first) != std::get<0> (a->first) || std::get<1> (b->first) != std::get<1> (a->first))
            {
                for (size_t i = 0; i + 1 < stack.size(); ++i)
                    if (stack[i + 1]->loudness() < stack[i]->loudness() - 0.5)
                        disorder.add (std::get<0> (a->first) + " key " + juce::String (std::get<1> (a->first)) + ": layer " + juce::String ((int) i + 1)
                                      + " at " + juce::String (stack[i]->loudness(), 1) + " LUFS, layer " + juce::String ((int) i + 2) + " at "
                                      + juce::String (stack[i + 1]->loudness(), 1));
                levelStack();
            }
        }

        const auto& gl = spec["globals"];
        if (auto* o = gl.getDynamicObject())
            for (const auto& p : o->getProperties())
                if (! formats::setGlobalValue (inst.globals, p.name.toString(), (float) (double) p.value))
                    fail ("unknown global " + p.name.toString());
        const auto& voice = spec["voice"];
        if (str (voice, "filter1") == "lowpass")
            inst.voice.filters[0].mode = engine::FilterMode::lowpass;
        inst.ui.view = engine::UiView::map;

        setMeta (inst, spec);
        relativePaths (inst, stage);
        juce::Random repair (1);
        int repairs = 0;
        engine::validate (inst, [&] (const engine::ValidationIssue& i)
                          {
                              ++repairs;
                              std::printf ("  repaired: %s %s\n", i.where.toRawUTF8(), i.message.toRawUTF8());
                          }, repair);
        const auto doc = documentOf (stage, spec);
        if (const auto r = formats::writeDocumentFile (inst, doc); r.failed())
            fail (r.getErrorMessage());
        const auto [before, after] = calibrateLevel (inst, doc, spec);

        auto* report = new juce::DynamicObject();
        report->setProperty ("name", name);
        report->setProperty ("zones", countZones (inst, false));
        report->setProperty ("samples", (int) inst.samples.size());
        report->setProperty ("bytes", (juce::int64) bytes);
        report->setProperty ("keyAgree", keyAgree);
        report->setProperty ("keyOctave", keyOctave);
        report->setProperty ("keyOther", keyOther);
        report->setProperty ("keyUnvoiced", keyUnvoiced);
        report->setProperty ("tuneWorstCents", tuneWorst);
        report->setProperty ("tuneOff", tuneOffZones);
        report->setProperty ("loops", loops);
        report->setProperty ("loopsPassing", loopsPassing);
        report->setProperty ("stacks", stacks);
        report->setProperty ("layerDisorder", disorder);
        report->setProperty ("layersLevelled", levelled);
        report->setProperty ("levelsClamped", levelsClamped);
        report->setProperty ("repairs", repairs);
        report->setProperty ("chordPeakBefore", before);
        report->setProperty ("chordPeak", after);
        report->setProperty ("volume", inst.globals.volume);
        report->setProperty ("rows", rows);
        writeReport (stage.getChildFile ("reports").getChildFile (slug + ".build.json"), juce::var (report));

        std::printf ("%s: %d zones, %d samples, %.1f MB; root by analysis %d equal, %d octave, %d other, %d unvoiced; "
                     "loops %d of %d pass; layer stacks %d, out of order %d (levelled %d); levels clamped %d; chord %.1f -> %.1f dBFS at volume %.1f dB\n",
                     name.toRawUTF8(), countZones (inst, false), (int) inst.samples.size(), (double) bytes / 1.0e6, keyAgree,
                     keyOctave, keyOther, keyUnvoiced, loopsPassing, loops, stacks, disorder.size(), levelled, levelsClamped, before, after,
                     (double) inst.globals.volume);
        for (const auto& d : disorder)
            std::printf ("  layer order: %s\n", d.toString().toRawUTF8());
        std::printf ("  tuning against the tracker (same pitch class): worst %.0f cents, %d zones over 25\n", tuneWorst, tuneOff);
        for (const auto& t : tuneOffZones)
            std::printf ("  tuning: %s\n", t.toString().toRawUTF8());
        return 0;
    }

    //==========================================================================
    int cmdLoop (const juce::File& specFile, const juce::File& stage)
    {
        const auto spec = readJson (specFile);
        const auto kitSpec = readJson (specFile.getSiblingFile (str (spec, "kit") + ".json"));
        const auto bpm = num (spec, "bpm", 96.0);
        const auto seconds = num (spec, "beats", 8.0) * 60.0 / bpm;
        const auto frames = (int) std::llround (seconds * hostRate);

        // Two passes of the pattern; the second holds the first's tails, so the loop runs on seamlessly.
        juce::String why;
        auto kit = loadProcessor (documentOf (stage, kitSpec), {}, why);
        if (kit == nullptr)
            fail ("the kit: " + why);
        auto notes = notesOf (spec["notes"], bpm);
        const auto once = notes;
        for (auto n : once)
        {
            n.start += seconds;
            notes.push_back (n);
        }
        const auto r = render (*kit, notes, 0.0);
        juce::AudioBuffer<float> loop (2, frames);
        for (int c = 0; c < 2; ++c)
            loop.copyFrom (c, 0, r.main, c, frames, std::min (frames, r.main.getNumSamples() - frames));
        const auto name = str (spec, "name");
        const auto file = stage.getChildFile ("Samples").getChildFile (name).getChildFile (name + ".flac");
        if (! writeAudio (file, loop, hostRate, 24, true))
            fail ("cannot write the loop");

        // A Slice drop on an empty instrument: Quick in Slice mode, the slices on the loop's transients.
        AgateProcessor p;
        p.prepareToPlay (hostRate, blockSize);
        build::DropSettings settings;
        settings.target = build::DropTarget::slice;
        settings.hostTempo = bpm;
        auto op = p.getBuilder().drop ({ file }, settings);
        const auto until = juce::Time::getMillisecondCounter() + 60000;
        while (! op->finished() && juce::Time::getMillisecondCounter() < until)
        {
            p.getBuilder().deliverPending();
            juce::Thread::sleep (2);
        }
        if (op->status() != build::Operation::Status::done)
            fail ("the slice drop: " + op->error());
        testing::waitUntilSettled (p);
        auto inst = p.getInstrumentData();
        int slices = 0;
        for (const auto& g : inst.groups)
            for (const auto& z : g.zones)
            {
                slices += z.slice.has_value() ? 1 : 0;
                if (z.slice.has_value() && z.flex.has_value() && std::abs (z.flex->tempo - bpm) > 0.001)
                    fail ("a slice holds " + juce::String (z.flex->tempo, 2) + " BPM, the loop was made at " + juce::String (bpm, 2));
            }
        setMeta (inst, spec);
        relativePaths (inst, stage);
        const auto doc = documentOf (stage, spec);
        if (const auto w = formats::writeDocumentFile (inst, doc); w.failed())
            fail (w.getErrorMessage());
        inst = redrawIds (doc, str (spec, "slug"));
        const auto [before, after] = calibrateLevel (inst, doc, spec);

        auto* report = new juce::DynamicObject();
        report->setProperty ("name", name);
        report->setProperty ("slices", slices);
        report->setProperty ("seconds", seconds);
        report->setProperty ("chordPeakBefore", before);
        report->setProperty ("chordPeak", after);
        report->setProperty ("volume", inst.globals.volume);
        writeReport (stage.getChildFile ("reports").getChildFile (str (spec, "slug") + ".build.json"), juce::var (report));
        std::printf ("%s: %.2f s at %.0f BPM, %d slices from C1; chord %.1f -> %.1f dBFS at volume %.1f dB\n", name.toRawUTF8(),
                     seconds, bpm, slices, before, after, (double) inst.globals.volume);
        return slices > 0 ? 0 : 1;
    }

    //==========================================================================
    int cmdPack (const juce::File& stage, const juce::File& pack, const juce::File& order, const juce::Array<juce::File>& licences)
    {
        juce::StringArray slugs;
        order.readLines (slugs);
        slugs.removeEmptyStrings();
        std::vector<formats::pack::Member> members;
        for (const auto& slug : slugs)
        {
            const auto doc = stage.getChildFile (slug + ".agate");
            auto read = formats::readDocumentFile (doc);
            if (read.result.failed())
                fail (doc.getFullPathName() + ": " + read.result.getErrorMessage());
            auto locations = formats::locateSamples (read.instrument, doc);
            for (const auto& l : locations)
                if (l.status != formats::SampleStatus::found)
                    fail (doc.getFileName() + ": sample " + l.sampleId + " not found");
            members.push_back ({ std::move (read.instrument), std::move (locations) });
        }
        pack.getParentDirectory().createDirectory();
        const auto written = formats::pack::write (members, pack, licences);
        for (const auto& i : written.items)
            std::printf ("  pack: %s %s\n", i.code.toRawUTF8(), i.message.toRawUTF8());
        if (written.result.failed())
            fail (written.result.getErrorMessage());
        std::printf ("%s: %d instruments, %.1f MB\n", pack.getFileName().toRawUTF8(), (int) members.size(), (double) pack.getSize() / 1.0e6);
        return 0;
    }

    //==========================================================================
    juce::String readText (const char* path)
    {
        const juce::File f (path);
        return f.existsAsFile() ? f.loadFileAsString().trim() : juce::String();
    }

    int cmdCheck (const juce::File& pack, const juce::File& specsDir, const juce::File& outDir, const juce::File& listening)
    {
        const auto list = formats::listInstruments (pack);
        if (list.result.failed())
            fail (list.result.getErrorMessage());
        juce::StringArray slugs;
        specsDir.getChildFile ("order.txt").readLines (slugs);
        slugs.removeEmptyStrings();
        std::map<juce::String, juce::var> specByName;
        for (const auto& slug : slugs)
        {
            const auto s = readJson (specsDir.getChildFile (slug + ".json"));
            specByName[str (s, "name")] = s;
        }
        listening.createDirectory();

        const auto loadBefore = myzel::testing::gates::loadAverage();
        juce::Array<juce::var> rows;
        int failures = 0, index = 0;
        juce::String tsv = "instrument\tzones\tmissing\tmismatched\tloops\tchord_peak_dbfs\tdemo_peak_dbfs\tcpu_percent\tmax_voices\tunderruns\tload_ms\tmemory_mb\tresult\n";
        for (const auto& choice : list.instruments)
        {
            ++index;
            auto read = formats::importInstrument (pack, choice.item);
            const auto name = read.instrument.meta.name;
            const auto it = specByName.find (name);
            juce::StringArray problems;
            if (it == specByName.end())
                problems.add ("no spec named " + name);
            const auto spec = it != specByName.end() ? it->second : juce::var();

            juce::String why;
            double loadMs = 0.0;
            auto p = loadProcessor (pack, choice.item, why, &loadMs);
            if (p == nullptr)
            {
                problems.add (why);
                ++failures;
                std::printf ("%-18s FAIL %s\n", name.toRawUTF8(), problems.joinIntoString ("; ").toRawUTF8());
                continue;
            }
            const auto inst = p->getInstrumentHost().instrument();
            const auto missing = countZones (inst, true);
            if (missing > 0)
                problems.add (juce::String (missing) + " zones missing their sample");
            for (const auto& item : p->getInstrumentHost().loadReport().items)
                if (item.severity == formats::ReportItem::Severity::error)
                    problems.add ("load report: " + item.message);

            // Every zone as specified: root (its source mapping), keys, velocities, and a loop where asked.
            int mismatched = 0, loops = 0, zones = 0;
            if (auto* groups = spec["groups"].getArray())
            {
                if ((int) groups->size() != (int) inst.groups.size())
                    problems.add ("groups " + juce::String (inst.groups.size()) + " of " + juce::String (groups->size()));
                for (size_t gi = 0; gi < std::min ((size_t) groups->size(), inst.groups.size()); ++gi)
                {
                    const auto& zs = *(*groups)[(int) gi]["zones"].getArray();
                    const auto& g = inst.groups[gi];
                    if (zs.size() != (int) g.zones.size())
                        problems.add (g.name + ": zones " + juce::String (g.zones.size()) + " of " + juce::String (zs.size()));
                    for (size_t zi = 0; zi < std::min ((size_t) zs.size(), g.zones.size()); ++zi)
                    {
                        const auto& zv = zs[(int) zi];
                        const auto& z = g.zones[zi];
                        ++zones;
                        const auto bad = z.rootKey != (int) num (zv, "sourceRoot", -1) + (int) num (zv, "transpose", 0) || z.keyLo != (int) zv["keyLo"]
                                         || z.keyHi != (int) zv["keyHi"] || z.velLo != (int) zv["velLo"] || z.velHi != (int) zv["velHi"]
                                         || ! juce::exactlyEqual (z.fineTune, (float) num (zv, "fineTune", 0.0))
                                         || ((bool) spec.getProperty ("pitched", true) && z.oneShot != (bool) zv["oneShot"]);
                        mismatched += bad ? 1 : 0;
                        if (z.loop.mode != engine::LoopMode::off)
                            ++loops;
                        else if (str (zv, "loop") == "auto")
                            problems.add (z.name + ": no loop");
                    }
                }
            }
            else
                zones = countZones (inst, false);
            if (mismatched > 0)
                problems.add (juce::String (mismatched) + " zones differ from their source mapping");

            // No key and velocity sounds two zones of one group unless they take turns (round robin).
            for (const auto& g : inst.groups)
                for (size_t a = 0; a < g.zones.size(); ++a)
                    for (size_t b = a + 1; b < g.zones.size(); ++b)
                    {
                        const auto& x = g.zones[a];
                        const auto& y = g.zones[b];
                        const auto turns = x.rrLength > 0 && y.rrLength > 0 && x.rrPosition != y.rrPosition;
                        if (! turns && x.keyLo <= y.keyHi && y.keyLo <= x.keyHi && x.velLo <= y.velHi && y.velLo <= x.velHi)
                        {
                            problems.add (g.name + ": " + x.name + " and " + y.name + " sound together on keys "
                                          + juce::String (std::max (x.keyLo, y.keyLo)) + "-" + juce::String (std::min (x.keyHi, y.keyHi)));
                        }
                    }

            const auto chordPeak = peakDb (render (*p, chordOf (spec), 3.0).main);
            if (chordPeak >= peakLimitDb)
                problems.add ("chord peak " + juce::String (chordPeak, 2) + " dBFS");

            const auto& demo = spec["demo"];
            const auto r = render (*p, notesOf (demo["notes"], num (demo, "bpm", 100.0)), 3.0);
            const auto demoPeak = peakDb (r.main);
            if (demoPeak >= peakLimitDb)
                problems.add ("demo peak " + juce::String (demoPeak, 2) + " dBFS");
            const auto seconds = (double) r.main.getNumSamples() / hostRate;
            const auto cpu = 100.0 * r.cpuSeconds / seconds;
            const auto wav = listening.getChildFile (juce::String (index).paddedLeft ('0', 2) + " " + name + ".wav");
            if (! writeAudio (wav, r.main, hostRate, 24, false))
                problems.add ("cannot write " + wav.getFileName());
            if (r.underruns > 0)
                problems.add (juce::String (r.underruns) + " underruns");
            const auto memoryMb = (double) p->getTelemetry().memoryBytes.load() / 1.0e6;

            failures += problems.isEmpty() ? 0 : 1;
            const auto result = problems.isEmpty() ? juce::String ("pass") : "FAIL: " + problems.joinIntoString ("; ");
            std::printf ("%-18s %3d zones %d missing %d mismatched %3d loops chord %6.2f dBFS demo %6.2f dBFS cpu %5.2f %% voices %3d load %6.0f ms %6.1f MB  %s\n",
                         name.toRawUTF8(), zones, missing, mismatched, loops, chordPeak, demoPeak, cpu, r.maxVoices, loadMs, memoryMb,
                         result.toRawUTF8());
            tsv << name << "\t" << zones << "\t" << missing << "\t" << mismatched << "\t" << loops << "\t" << juce::String (chordPeak, 2) << "\t"
                << juce::String (demoPeak, 2) << "\t" << juce::String (cpu, 2) << "\t" << r.maxVoices << "\t" << (int) r.underruns << "\t"
                << juce::String (loadMs, 0) << "\t" << juce::String (memoryMb, 1) << "\t" << result << "\n";
        }
        const auto loadAfter = myzel::testing::gates::loadAverage();
        const auto power = readText ("/sys/class/power_supply/AC/online");
        tsv << "# load average (1 min) " << juce::String (loadBefore, 2) << " before, " << juce::String (loadAfter, 2)
            << " after; AC online: " << (power.isEmpty() ? juce::String ("unknown") : power)
            << "; cpu (informational: the thread is not pinned, Settled 23): the render thread's CPU time inside processBlock over the demo's length, resident samples, 48 kHz, blocks of "
            << blockSize << "\n";
        outDir.createDirectory();
        outDir.getChildFile ("check.tsv").replaceWithText (tsv);
        std::printf ("check: %d instruments, %d failing; load average %.2f -> %.2f (cycle figures void above 2)\n", (int) list.instruments.size(),
                     failures, loadBefore, loadAfter);
        return failures == 0 ? 0 : 1;
    }

    constexpr auto usage = R"(AgateContent COMMAND ...
  build SPEC STAGE                      one instrument into STAGE (SLUG.agate, Samples/NAME/, reports/)
  loop SPEC STAGE                       the Quick loop (its kit built first)
  pack STAGE PACK ORDER [LICENCE ...]   the instruments ORDER lists into one .agatepack
  check PACK SPECS OUT LISTENING        every instrument of the pack against its spec; demo renders into LISTENING
)";
} // namespace

int main (int argc, char** argv)
{
    const juce::ScopedJuceInitialiser_GUI juce;
    juce::StringArray args;
    for (int i = 1; i < argc; ++i)
        args.add (juce::String::fromUTF8 (argv[i]));
    if (args.size() < 3)
    {
        std::fputs (usage, stderr);
        return 2;
    }
    const auto command = args[0];
    const auto file = [&] (int i) { return juce::File::getCurrentWorkingDirectory().getChildFile (args[i]); };
    const Places places (juce::File::getSpecialLocation (juce::File::tempDirectory));

    if (command == "build" && args.size() == 3)
        return cmdBuild (file (1), file (2));
    if (command == "loop" && args.size() == 3)
        return cmdLoop (file (1), file (2));
    if (command == "pack" && args.size() >= 4)
    {
        juce::Array<juce::File> licences;
        for (int i = 4; i < args.size(); ++i)
            licences.add (file (i));
        return cmdPack (file (1), file (2), file (3), licences);
    }
    if (command == "check" && args.size() == 5)
        return cmdCheck (file (1), file (2), file (3), file (4));
    std::fputs (usage, stderr);
    return 2;
}
