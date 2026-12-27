#include "formats/BrowserInfo.h"

#include "dsp/analysis/AudioFile.h"
#include "dsp/analysis/Names.h"
#include "dsp/stream/HeldLength.h"
#include "formats/Fingerprint.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <algorithm>
#include <cstddef>
#include <set>
#include <cstring>

namespace agate::formats::browser
{

namespace
{
    std::uint32_t le32 (const unsigned char* p) noexcept
    {
        return (std::uint32_t) p[0] | (std::uint32_t) p[1] << 8 | (std::uint32_t) p[2] << 16 | (std::uint32_t) p[3] << 24;
    }

    std::uint16_t le16 (const unsigned char* p) noexcept { return (std::uint16_t) (p[0] | p[1] << 8); }

    /** A file read through a budget: every read is counted and recorded, and none goes past the limit. */
    class BoundedFile final : public juce::InputStream
    {
    public:
        BoundedFile (const juce::File& f, std::int64_t limit, Info& i) : in (f), budget (limit), info (i) {}

        bool openedOk() const { return in.openedOk(); }

        juce::int64 getTotalLength() override { return in.getTotalLength(); }
        bool isExhausted() override { return in.isExhausted(); }
        juce::int64 getPosition() override { return in.getPosition(); }
        bool setPosition (juce::int64 p) override { return in.setPosition (p); }

        int read (void* dest, int bytes) override
        {
            const auto allowed = (int) std::clamp<std::int64_t> (budget - info.bytesRead, 0, bytes);
            if (allowed <= 0)
            {
                info.partial = true;
                return 0;
            }

            const auto at = in.getPosition();
            const auto n = in.read (dest, allowed);
            if (n > 0)
            {
                info.bytesRead += n;
                auto& ranges = info.readRanges;
                if (! ranges.empty() && ranges.back().second == at)
                    ranges.back().second = at + n;
                else if (ranges.size() < 4096)
                    ranges.emplace_back (at, at + n);
            }
            if (allowed < bytes)
                info.partial = true;
            return n;
        }

        /** Exactly `bytes` at `position`, or false. */
        bool readAt (std::int64_t position, void* dest, int bytes)
        {
            return setPosition (position) && read (dest, bytes) == bytes;
        }

    private:
        juce::FileInputStream in;
        std::int64_t budget;
        Info& info;
    };

    juce::String textOf (BoundedFile& in, Info& info)
    {
        const auto size = in.getTotalLength();
        juce::MemoryBlock bytes;
        in.readIntoMemoryBlock (bytes, (std::ptrdiff_t) std::min<std::int64_t> (size, instrumentReadLimit));
        if (size > instrumentReadLimit)
            info.partial = true;
        return juce::String::createStringFromData (bytes.getData(), (int) bytes.getSize());
    }

    /** Occurrences of `<tag` followed by a space, `>` or `/`, case ignored. */
    int countTags (const juce::String& text, const juce::String& tag)
    {
        const auto lower = text.toLowerCase();
        const auto needle = "<" + tag.toLowerCase();
        int n = 0;
        for (auto i = lower.indexOf (needle); i >= 0; i = lower.indexOf (i + 1, needle))
        {
            const auto next = lower[i + needle.length()];
            if (next == ' ' || next == '>' || next == '/' || next == '\t' || next == '\n' || next == '\r')
                ++n;
        }
        return n;
    }

    void readSfz (BoundedFile& in, Info& info)
    {
        const auto text = textOf (in, info);
        info.instrumentName = info.file.getFileNameWithoutExtension();
        info.zones = countTags (text, "region");
        info.groups = countTags (text, "group");
        info.ok = true;
    }

    void readDsPreset (BoundedFile& in, Info& info)
    {
        const auto text = textOf (in, info);
        info.instrumentName = info.file.getFileNameWithoutExtension();
        info.zones = countTags (text, "sample");
        info.groups = countTags (text, "group");
        info.ok = text.containsIgnoreCase ("<DecentSampler");
        if (! info.ok)
            info.error = "not a Decent Sampler preset";
    }

    void readAgate (BoundedFile& in, Info& info)
    {
        const auto text = textOf (in, info);
        info.instrumentName = info.file.getFileNameWithoutExtension();
        if (info.partial)
        {
            info.ok = true;
            return;
        }

        const auto json = juce::JSON::parse (text);
        if (! json.isObject() || json["format"].toString() != "agate")
        {
            info.error = "not an Agate instrument";
            return;
        }

        if (const auto name = json["meta"]["name"].toString(); name.isNotEmpty())
            info.instrumentName = name;

        if (const auto* groups = json["groups"].getArray())
        {
            info.groups = groups->size();
            info.zones = 0;
            for (const auto& g : *groups)
                if (const auto* zones = g["zones"].getArray())
                    info.zones += zones->size();
        }
        info.ok = true;
    }

    /** SF2 and SF3: the INFO list's name and version, and the pdta list's preset headers; the sdta list is skipped by its size. */
    void readSoundFont (BoundedFile& in, Info& info)
    {
        unsigned char head[12];
        if (! in.readAt (0, head, 12) || std::memcmp (head, "RIFF", 4) != 0 || std::memcmp (head + 8, "sfbk", 4) != 0)
        {
            info.error = "not a SoundFont";
            return;
        }

        info.instrumentName = info.file.getFileNameWithoutExtension();
        const auto fileEnd = std::min<std::int64_t> (in.getTotalLength(), 8 + (std::int64_t) le32 (head + 4));
        bool sawPresets = false;

        for (std::int64_t pos = 12; pos + 12 <= fileEnd;)
        {
            unsigned char list[12];
            if (! in.readAt (pos, list, 12))
                break;

            const auto size = (std::int64_t) le32 (list + 4);
            const auto bodyEnd = std::min (fileEnd, pos + 8 + size);
            const auto isList = std::memcmp (list, "LIST", 4) == 0;
            const auto isInfo = isList && std::memcmp (list + 8, "INFO", 4) == 0;
            const auto isPdta = isList && std::memcmp (list + 8, "pdta", 4) == 0;

            if (isInfo || isPdta)
            {
                for (auto sub = pos + 12; sub + 8 <= bodyEnd;)
                {
                    unsigned char chunk[8];
                    if (! in.readAt (sub, chunk, 8))
                        break;
                    const auto length = (std::int64_t) le32 (chunk + 4);
                    const auto body = sub + 8;
                    if (body + length > bodyEnd)
                        break;

                    if (isInfo && std::memcmp (chunk, "INAM", 4) == 0 && length > 0 && length <= 256)
                    {
                        char name[257] {};
                        if (in.readAt (body, name, (int) length))
                            if (const auto n = juce::String::fromUTF8 (name, (int) strnlen (name, (size_t) length)).trim(); n.isNotEmpty())
                                info.instrumentName = n;
                    }
                    else if (isInfo && std::memcmp (chunk, "ifil", 4) == 0 && length >= 4)
                    {
                        unsigned char v[4];
                        if (in.readAt (body, v, 4))
                            info.format = le16 (v) >= 3 ? "SF3" : "SF2";
                    }
                    else if (isPdta && std::memcmp (chunk, "phdr", 4) == 0 && length >= 38 && length <= instrumentReadLimit)
                    {
                        juce::HeapBlock<unsigned char> records ((size_t) length);
                        if (in.readAt (body, records.get(), (int) length))
                        {
                            sawPresets = true;
                            // The last record is the terminal EOP.
                            for (std::int64_t r = 0; r + 1 < length / 38; ++r)
                            {
                                const auto* p = records.get() + r * 38;
                                Preset preset;
                                preset.name = juce::String::fromUTF8 ((const char*) p, (int) strnlen ((const char*) p, 20)).trim();
                                preset.program = le16 (p + 20);
                                preset.bank = le16 (p + 22);
                                preset.item = juce::String (r);
                                info.presets.push_back (preset);
                            }
                        }
                    }
                    else if (isPdta && std::memcmp (chunk, "shdr", 4) == 0)
                    {
                        info.zones = (int) std::max<std::int64_t> (0, length / 46 - 1);
                    }

                    sub = body + length + (length & 1);
                }
            }

            pos += 8 + size + (size & 1);
        }

        // The importer's own order (formats::readSoundFontBank), so a row and its preset agree.
        std::stable_sort (info.presets.begin(), info.presets.end(), [] (const Preset& a, const Preset& b)
                          { return a.bank != b.bank ? a.bank < b.bank : a.program < b.program; });
        info.ok = sawPresets;
        if (! info.ok)
            info.error = "no preset list found in the first 1 MiB";
    }

    /** A zip's directory through the budget, then the one document that describes it. */
    void readZip (std::unique_ptr<BoundedFile> in, Info& info)
    {
        info.instrumentName = info.file.getFileNameWithoutExtension();
        juce::ZipFile zip (std::unique_ptr<juce::InputStream> (std::move (in)));

        if (zip.getNumEntries() == 0)
        {
            info.error = "not a zip, or its directory lies beyond the first 1 MiB";
            return;
        }

        const auto readEntry = [&] (int index) -> juce::String
        {
            const auto* e = zip.getEntry (index);
            if (e == nullptr || e->uncompressedSize > instrumentReadLimit)
                return {};
            std::unique_ptr<juce::InputStream> s (zip.createStreamForEntry (index));
            if (s == nullptr)
                return {};
            juce::MemoryBlock bytes;
            s->readIntoMemoryBlock (bytes, (std::ptrdiff_t) e->uncompressedSize);
            return juce::String::createStringFromData (bytes.getData(), (int) bytes.getSize());
        };

        if (info.kind == FileKind::multisample)
        {
            const auto index = zip.getIndexOfFileName ("multisample.xml", true);
            const auto xml = index >= 0 ? juce::parseXML (readEntry (index)) : nullptr;
            if (xml == nullptr || ! xml->hasTagName ("multisample"))
            {
                info.error = "no multisample.xml";
                return;
            }
            if (const auto name = xml->getStringAttribute ("name"); name.isNotEmpty())
                info.instrumentName = name;
            info.zones = 0;
            info.groups = 0;
            for (const auto* child : xml->getChildIterator())
                info.zones += child->hasTagName ("sample") ? 1 : 0, info.groups += child->hasTagName ("group") ? 1 : 0;
            info.ok = true;
            return;
        }

        if (info.kind == FileKind::dslibrary)
        {
            for (int i = 0; i < zip.getNumEntries(); ++i)
                if (const auto* e = zip.getEntry (i); e != nullptr && e->filename.endsWithIgnoreCase (".dspreset"))
                    info.presets.push_back ({ e->filename.fromLastOccurrenceOf ("/", false, false).upToLastOccurrenceOf (".", false, false), 0,
                                              (int) info.presets.size(), e->filename });
            std::sort (info.presets.begin(), info.presets.end(), [] (const Preset& a, const Preset& b) { return a.item.compareNatural (b.item) < 0; });
            for (size_t i = 0; i < info.presets.size(); ++i)
                info.presets[i].program = (int) i;
            info.ok = ! info.presets.empty();
            if (! info.ok)
                info.error = "no .dspreset inside";
            return;
        }

        // .agatepack: the manifest names the instruments.
        const auto index = zip.getIndexOfFileName ("manifest.json", true);
        const auto manifest = index >= 0 ? juce::JSON::parse (readEntry (index)) : juce::var();
        if (manifest["format"].toString() != "agatepack")
        {
            info.error = "no Agate pack manifest";
            return;
        }
        if (const auto* list = manifest["instruments"].getArray())
            for (const auto& name : *list)
                info.presets.push_back ({ name.toString().upToLastOccurrenceOf (".", false, false), 0, (int) info.presets.size(), name.toString() });
        info.ok = true;
    }

    /** A WAV file's first smpl, inst and acid chunks, for the analysis area's header parser; nothing of the audio is read, at most instrumentReadLimit in all. */
    analysis::HeaderData wavHeader (const juce::File& file, std::int64_t frames, Info& info)
    {
        BoundedFile in (file, info.bytesRead + instrumentReadLimit, info);
        if (! in.openedOk())
            return {};

        juce::MemoryOutputStream chunks;
        unsigned char head[12];
        if (in.read (head, 12) != 12 || std::memcmp (head, "RIFF", 4) != 0)
            return {};
        chunks.write (head, 12);

        const auto riffEnd = std::min<std::int64_t> (8 + (std::int64_t) le32 (head + 4), in.getTotalLength());
        std::set<std::string> seen;
        while (in.getPosition() + 8 <= riffEnd && seen.size() < 3)
        {
            unsigned char chunk[8];
            if (in.read (chunk, 8) != 8)
                break;
            const auto length = (std::int64_t) le32 (chunk + 4);
            const auto padded = length + (length & 1);
            const std::string id (reinterpret_cast<const char*> (chunk), 4);
            const auto wanted = (id == "smpl" || id == "inst" || id == "acid") && seen.count (id) == 0;

            if (! wanted || length > (1 << 16) || in.getPosition() + padded > riffEnd)
            {
                if (! in.setPosition (in.getPosition() + padded))
                    break;
                continue;
            }

            seen.insert (id);
            chunks.write (chunk, 8);
            juce::MemoryBlock body;
            if (in.readIntoMemoryBlock (body, (std::ptrdiff_t) padded) != (size_t) padded)
                break;
            chunks.write (body.getData(), body.getSize());
        }
        return analysis::readWavHeader (chunks.getData(), chunks.getDataSize(), frames);
    }

    void readAudio (Info& info, const InfoOptions& o)
    {
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (info.file));
        if (reader == nullptr || reader->sampleRate <= 0.0 || reader->numChannels == 0)
        {
            info.error = "not a file Agate can read";
            return;
        }

        stream::boundLength (*reader);
        info.rate = reader->sampleRate;
        info.bits = (int) reader->bitsPerSample;
        info.channels = (int) reader->numChannels;
        info.frames = reader->lengthInSamples;
        info.floatingPoint = reader->usesFloatingPointData;
        info.format = reader->getFormatName();
        reader.reset();

        analysis::HeaderData header;
        if (info.kind == FileKind::wav)
            header = wavHeader (info.file, info.frames, info);
        else if (info.kind == FileKind::aiff)
            header = analysis::readHeader (info.file, info.frames);

        info.headerLoop = header.loop.has_value();

        if (header.unityNote.has_value())
        {
            info.rootKey = header.unityNote;
            info.fineTune = header.fineTune;
            info.rootSource = Source::header;
        }
        else if (const auto key = rootKeyOfName (info.file.getFileName(), o.middleCIsC3))
        {
            info.rootKey = key;
            info.rootSource = Source::name;
        }

        if (header.tempo.has_value() && *header.tempo > 0.0)
        {
            info.tempo = header.tempo;
            info.tempoSource = Source::header;
        }
        else if (const auto t = analysis::tempoOfName (info.file.getFileName()))
        {
            info.tempo = t;
            info.tempoSource = Source::name;
        }

        if (o.cache != nullptr)
        {
            info.fingerprint = fingerprintOf (info.file);
            if (info.fingerprint.has_value() && ! info.rootKey.has_value())
            {
                analysis::CacheKey key;
                key.fingerprint = *info.fingerprint;
                key.kind = analysis::JobKind::pitch;
                if (const auto cached = o.cache->find (key); cached.has_value() && cached->pitch.has_value() && cached->pitch->voiced)
                {
                    info.rootKey = cached->pitch->rootKey;
                    info.fineTune = cached->pitch->fineTune;
                    info.rootSource = Source::analysis;
                }
            }
        }

        info.ok = true;
    }
}

Info readInfo (const juce::File& file, const InfoOptions& o)
{
    Info info;
    info.file = file;
    info.kind = kindOfName (file.getFileName());

    if (! file.existsAsFile())
    {
        info.error = "the file is missing";
        return info;
    }

    if (isAudio (info.kind))
    {
        readAudio (info, o);
        return info;
    }

    auto in = std::make_unique<BoundedFile> (file, instrumentReadLimit, info);
    if (! in->openedOk())
    {
        info.error = "the file cannot be opened";
        return info;
    }

    switch (info.kind)
    {
        case FileKind::sfz: readSfz (*in, info); break;
        case FileKind::dspreset: readDsPreset (*in, info); break;
        case FileKind::agate: readAgate (*in, info); break;
        case FileKind::sf2:
        case FileKind::sf3: readSoundFont (*in, info); break;
        case FileKind::multisample:
        case FileKind::dslibrary:
        case FileKind::agatepack: readZip (std::move (in), info); break;
        case FileKind::folder:
        case FileKind::other:
        case FileKind::wav:
        case FileKind::aiff:
        case FileKind::flac:
        case FileKind::ogg: info.error = "not a file Agate opens"; break;
    }

    if (info.partial && ! info.ok && info.error.isEmpty())
        info.error = "not readable within its first 1 MiB";
    return info;
}

//==============================================================================
class InfoReader::Worker final : public juce::Thread
{
public:
    explicit Worker (InfoReader& r) : juce::Thread ("Agate browser info"), owner (r) {}

    void run() override
    {
        while (! threadShouldExit())
        {
            bool any = false;
            {
                const std::lock_guard<std::mutex> guard (owner.lock);
                any = ! owner.queue.empty();
            }
            if (! any)
            {
                wake.wait (-1);
                continue;
            }
            owner.readNext();
        }
    }

    juce::WaitableEvent wake;

private:
    InfoReader& owner;
};

InfoReader::InfoReader (std::shared_ptr<analysis::ResultCache> c, bool c3) : cache (std::move (c)), middleCIsC3 (c3), worker (std::make_unique<Worker> (*this))
{
    worker->startThread (juce::Thread::Priority::background);
}

InfoReader::~InfoReader()
{
    worker->signalThreadShouldExit();
    worker->wake.signal();
    worker->stopThread (10000);
}

InfoReader::Stamp InfoReader::stampOf (const juce::File& f)
{
    return { f.getSize(), f.getLastModificationTime().toMilliseconds() };
}

void InfoReader::prioritise (const std::vector<juce::File>& files)
{
    {
        const std::lock_guard<std::mutex> guard (lock);
        for (auto it = files.rbegin(); it != files.rend(); ++it)
        {
            std::erase (queue, *it);
            queue.push_front (*it);
        }
    }
    worker->wake.signal();
}

void InfoReader::enqueue (const std::vector<juce::File>& files)
{
    {
        const std::lock_guard<std::mutex> guard (lock);
        for (const auto& f : files)
            if (std::find (queue.begin(), queue.end(), f) == queue.end())
                queue.push_back (f);
    }
    worker->wake.signal();
}

void InfoReader::clearQueue()
{
    const std::lock_guard<std::mutex> guard (lock);
    queue.clear();
}

std::vector<Info> InfoReader::takeResults()
{
    const std::lock_guard<std::mutex> guard (lock);
    return std::exchange (results, {});
}

std::optional<Info> InfoReader::known (const juce::File& f) const
{
    const auto stamp = stampOf (f);
    const std::lock_guard<std::mutex> guard (lock);
    if (const auto it = done.find (f.getFullPathName()); it != done.end() && it->second.first == stamp)
        return it->second.second;
    return std::nullopt;
}

bool InfoReader::idle() const
{
    const std::lock_guard<std::mutex> guard (lock);
    return queue.empty() && ! busy;
}

void InfoReader::readNext()
{
    juce::File file;
    {
        const std::lock_guard<std::mutex> guard (lock);
        if (queue.empty())
            return;
        file = queue.front();
        queue.pop_front();
        busy = true;
    }

    const auto stamp = stampOf (file);
    {
        const std::lock_guard<std::mutex> guard (lock);
        if (const auto it = done.find (file.getFullPathName()); it != done.end() && it->second.first == stamp)
        {
            busy = false;
            return;
        }
    }

    InfoOptions o;
    o.cache = cache.get();
    o.middleCIsC3 = middleCIsC3;
    auto info = readInfo (file, o);
    ++numReads;

    const std::lock_guard<std::mutex> guard (lock);
    // A long browse session reads many folders; what scrolled away long ago is read again if needed.
    if (done.size() >= 50000)
        done.clear();
    done[file.getFullPathName()] = { stamp, info };
    results.push_back (std::move (info));
    busy = false;
}

} // namespace agate::formats::browser
