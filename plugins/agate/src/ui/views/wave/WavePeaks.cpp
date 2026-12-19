#include "ui/views/wave/WavePeaks.h"

#include "dsp/stream/FrameReader.h"
#include "formats/BrowserFiles.h"

#include <juce_events/juce_events.h>

#include <algorithm>
#include <cmath>

namespace agate::ui
{

namespace
{
    constexpr int baseBinFrames = 32;
    constexpr std::int64_t maxBaseBins = 1 << 18;      // a long file's base bin grows so the level stays ≤ 3 MB
    constexpr int readChunk = 65536;
    constexpr int maxExcerpts = 24;
    constexpr char peakMagic[4] { 'A', 'G', 'P', 'K' };
    constexpr std::uint16_t peakFileVersion = 1;

    bool onMessageThread()
    {
        auto* mm = juce::MessageManager::getInstanceWithoutCreating();
        return mm != nullptr && mm->isThisTheMessageThread();
    }

    template <typename T>
    bool readArray (juce::InputStream& in, std::vector<T>& v, std::int64_t n)
    {
        v.resize ((size_t) n);
        const auto bytes = (int) (sizeof (T) * (size_t) n);
        return in.read (v.data(), bytes) == bytes;
    }

    template <typename T>
    bool writeArray (juce::OutputStream& out, const std::vector<T>& v)
    {
        return out.write (v.data(), sizeof (T) * v.size());
    }
}

//==============================================================================
void WavePeakData::buildLevels()
{
    levels.resize (1);
    while (levels.back().lo.size() > 1)
    {
        const auto& prev = levels.back();
        Level next;
        next.binFrames = prev.binFrames * 4;
        const auto n = (prev.lo.size() + 3) / 4;
        next.lo.resize (n);
        next.hi.resize (n);
        next.ms.resize (n);
        for (size_t i = 0; i < n; ++i)
        {
            const auto first = i * 4, last = std::min (first + 4, prev.lo.size());
            float lo = prev.lo[first], hi = prev.hi[first], ms = 0.0f;
            for (auto j = first; j < last; ++j)
            {
                lo = std::min (lo, prev.lo[j]);
                hi = std::max (hi, prev.hi[j]);
                ms += prev.ms[j];
            }
            next.lo[i] = lo;
            next.hi[i] = hi;
            next.ms[i] = ms / (float) (last - first);
        }
        levels.push_back (std::move (next));
    }
}

WavePeakData::Column WavePeakData::column (std::int64_t from, std::int64_t to) const noexcept
{
    Column c;
    from = std::max<std::int64_t> (from, 0);
    to = std::min (to, frames);
    if (levels.empty() || to <= from)
        return c;

    size_t k = 0;
    while (k + 1 < levels.size() && levels[k + 1].binFrames <= to - from)
        ++k;

    const auto& level = levels[k];
    const auto first = (size_t) (from / level.binFrames);
    const auto last = std::min (level.lo.size(), (size_t) ((to + level.binFrames - 1) / level.binFrames));
    if (first >= last)
        return c;

    c.lo = level.lo[first];
    c.hi = level.hi[first];
    double ms = 0.0;
    for (auto i = first; i < last; ++i)
    {
        c.lo = std::min (c.lo, level.lo[i]);
        c.hi = std::max (c.hi, level.hi[i]);
        ms += level.ms[i];
    }
    c.rms = (float) std::sqrt (ms / (double) (last - first));
    c.any = true;
    return c;
}

std::int64_t WavePeakData::nearestCrossing (std::int64_t frame, std::int64_t radius) const noexcept
{
    if (levels.empty() || crossing.empty())
        return -1;

    const auto bin = (std::int64_t) levels[0].binFrames;
    const auto centre = std::clamp<std::int64_t> (frame / bin, 0, (std::int64_t) crossing.size() - 1);
    const auto reach = radius / bin + 1;
    std::int64_t best = -1;
    for (auto b = std::max<std::int64_t> (0, centre - reach); b <= std::min<std::int64_t> ((std::int64_t) crossing.size() - 1, centre + reach); ++b)
    {
        if (crossing[(size_t) b] < 0)
            continue;
        const auto c = b * bin + crossing[(size_t) b];
        if (std::abs (c - frame) <= radius && (best < 0 || std::abs (c - frame) < std::abs (best - frame)))
            best = c;
    }
    return best;
}

std::int64_t WavePeakData::nextCrossing (std::int64_t frame, int direction, std::int64_t limit) const noexcept
{
    if (levels.empty() || crossing.empty())
        return -1;

    const auto bin = (std::int64_t) levels[0].binFrames;
    const auto n = (std::int64_t) crossing.size();
    for (auto b = std::clamp<std::int64_t> (frame / bin, 0, n - 1); b >= 0 && b < n; b += direction > 0 ? 1 : -1)
    {
        if (crossing[(size_t) b] >= 0)
        {
            const auto c = b * bin + crossing[(size_t) b];
            if (std::abs (c - frame) > limit)
                return -1;
            if (direction > 0 ? c > frame : c < frame)
                return c;
        }
        else if (std::abs (b * bin - frame) > limit + bin)
            return -1;
    }
    return -1;
}

//==============================================================================
class WavePeaks::Worker final : public juce::Thread
{
public:
    explicit Worker (WavePeaks& p) : juce::Thread ("Agate wave peaks"), owner (p) {}

    void wake() { event.signal(); }

    void run() override
    {
        while (! threadShouldExit())
        {
            std::optional<Job> job;
            {
                const std::lock_guard<std::mutex> g (owner.lock);
                if (! owner.queue.empty())
                {
                    job = std::move (owner.queue.front());
                    owner.queue.pop_front();
                    owner.busy = true;
                }
            }

            if (! job.has_value())
            {
                event.wait (200);
                continue;
            }

            owner.run (*job);
            const std::lock_guard<std::mutex> g (owner.lock);
            owner.busy = false;
        }
    }

private:
    WavePeaks& owner;
    juce::WaitableEvent event;
};

WavePeaks::WavePeaks()
    : peakFolder (formats::browser::userCacheFolder().getChildFile ("Peaks")),
      readers (stream::makeFileReaderSource()),
      worker (std::make_unique<Worker> (*this))
{
    worker->startThread (juce::Thread::Priority::low);
}

WavePeaks::~WavePeaks()
{
    worker->signalThreadShouldExit();
    worker->wake();
    worker->stopThread (10000);
}

juce::String WavePeaks::keyOf (const stream::SampleSource& s)
{
    return s.file.getFullPathName() + "|" + juce::String ((int) s.container.type) + "|" + s.container.entry + "|"
         + juce::String (s.container.index) + "|" + juce::String (s.container.pair) + "|" + juce::String (s.fingerprint.size) + "|"
         + juce::String::toHexString ((juce::int64) s.fingerprint.xxh64);
}

juce::String WavePeaks::excerptKey (const juce::String& key, std::int64_t start, int length)
{
    return key + "@" + juce::String (start) + "+" + juce::String (length);
}

std::shared_ptr<const WavePeakData> WavePeaks::peaks (const stream::SampleSource& source)
{
    if (source.file == juce::File())
        return nullptr;

    const auto key = keyOf (source);
    const std::lock_guard<std::mutex> g (lock);
    if (const auto it = peakResults.find (key); it != peakResults.end())
    {
        if (peakOrder.back() != key)
        {
            peakOrder.erase (std::find (peakOrder.begin(), peakOrder.end(), key));
            peakOrder.push_back (key);
        }
        return it->second;
    }
    if (const auto f = failures.find (key); f != failures.end())
    {
        if (juce::Time::getMillisecondCounter() - f->second.second < failureRetryMs)
            return nullptr;
        failures.erase (f);
    }
    if (queued.count (key) != 0)
        return nullptr;

    queued[key] = true;
    queue.push_back ({ source, key, false, 0, 0, -1 });
    worker->wake();
    return nullptr;
}

juce::String WavePeaks::failure (const stream::SampleSource& source) const
{
    const std::lock_guard<std::mutex> g (lock);
    const auto it = failures.find (keyOf (source));
    return it != failures.end() ? it->second.first : juce::String();
}

std::int64_t WavePeaks::bytesOf (const WavePeakData& d)
{
    auto bytes = (std::int64_t) (d.crossing.size() * sizeof (std::int16_t));
    for (const auto& l : d.levels)
        bytes += (std::int64_t) ((l.lo.size() + l.hi.size() + l.ms.size()) * sizeof (float));
    return bytes;
}

void WavePeaks::storePeaks (const juce::String& key, std::shared_ptr<const WavePeakData> p)
{
    if (const auto old = peakResults.find (key); old != peakResults.end())
    {
        peakBytes -= bytesOf (*old->second);
        peakOrder.erase (std::find (peakOrder.begin(), peakOrder.end(), key));
    }
    peakBytes += bytesOf (*p);
    peakResults[key] = std::move (p);
    peakOrder.push_back (key);
    // The newest stays even alone over the limit: it is the one on screen.
    while (peakBytes > maxMemoryBytes && peakOrder.size() > 1)
    {
        const auto it = peakResults.find (peakOrder.front());
        peakBytes -= bytesOf (*it->second);
        peakResults.erase (it);
        peakOrder.pop_front();
    }
}

std::int64_t WavePeaks::memoryBytesForTest() const
{
    const std::lock_guard<std::mutex> g (lock);
    return peakBytes;
}

size_t WavePeaks::memoryEntriesForTest() const
{
    const std::lock_guard<std::mutex> g (lock);
    return peakResults.size();
}

void WavePeaks::storeForTest (const juce::String& key, std::shared_ptr<const WavePeakData> p)
{
    const std::lock_guard<std::mutex> g (lock);
    storePeaks (key, std::move (p));
}

std::shared_ptr<const WaveExcerpt> WavePeaks::excerpt (const stream::SampleSource& source, std::int64_t start, int length, int slot)
{
    if (source.file == juce::File() || length <= 0)
        return nullptr;

    const auto key = excerptKey (keyOf (source), start, length);
    const std::lock_guard<std::mutex> g (lock);
    if (const auto it = excerpts.find (key); it != excerpts.end())
        return it->second;
    if (queued.count (key) != 0)
        return nullptr;

    for (auto it = queue.begin(); it != queue.end();)
    {
        if (it->isExcerpt && it->slot == slot)
        {
            queued.erase (it->key);
            it = queue.erase (it);
        }
        else
            ++it;
    }

    queued[key] = true;
    queue.push_back ({ source, key, true, start, length, slot });
    worker->wake();
    return nullptr;
}

void WavePeaks::setFolder (const juce::File& f)
{
    const std::lock_guard<std::mutex> g (lock);
    peakFolder = f;
}

juce::File WavePeaks::folder() const
{
    const std::lock_guard<std::mutex> g (lock);
    return peakFolder;
}

WavePeaks::Counters WavePeaks::counters() const
{
    const std::lock_guard<std::mutex> g (lock);
    return stats;
}

bool WavePeaks::waitUntilIdle (int milliseconds) const
{
    const auto until = juce::Time::getMillisecondCounter() + (juce::uint32) milliseconds;
    while (juce::Time::getMillisecondCounter() < until)
    {
        {
            const std::lock_guard<std::mutex> g (lock);
            if (queue.empty() && ! busy)
                return true;
        }
        juce::Thread::sleep (2);
    }
    return false;
}

void WavePeaks::forgetMemoryForTest()
{
    const std::lock_guard<std::mutex> g (lock);
    peakResults.clear();
    peakOrder.clear();
    peakBytes = 0;
    excerpts.clear();
    excerptOrder.clear();
}

void WavePeaks::noteDiskWork()
{
    if (onMessageThread())
    {
        const std::lock_guard<std::mutex> g (lock);
        ++stats.onMessageThread;
    }
}

//==============================================================================
void WavePeaks::run (const Job& job)
{
    if (job.isExcerpt)
    {
        auto e = readExcerpt (job);
        const std::lock_guard<std::mutex> g (lock);
        queued.erase (job.key);
        if (e != nullptr)
        {
            excerpts[job.key] = std::move (e);
            excerptOrder.push_back (job.key);
            while ((int) excerptOrder.size() > maxExcerpts)
            {
                excerpts.erase (excerptOrder.front());
                excerptOrder.pop_front();
            }
        }
    }
    else
    {
        juce::String why;
        auto p = readPeaks (job, why);
        const std::lock_guard<std::mutex> g (lock);
        queued.erase (job.key);
        if (p != nullptr)
            storePeaks (job.key, std::move (p));
        else
            failures[job.key] = { why.isNotEmpty() ? why : juce::String ("The sample could not be read"), juce::Time::getMillisecondCounter() };
    }
    results.fetch_add (1, std::memory_order_release);
}

juce::File WavePeaks::peakFileOf (const stream::SampleSource& s) const
{
    if (! s.fingerprint.known())
        return {};

    const auto container = juce::String ((int) s.container.type) + "|" + s.container.entry + "|" + juce::String (s.container.index)
                         + "|" + juce::String (s.container.pair);
    return folder().getChildFile (juce::String::toHexString ((juce::int64) s.fingerprint.xxh64).paddedLeft ('0', 16) + "-"
                                  + juce::String (s.fingerprint.size) + "-"
                                  + juce::String::toHexString (container.hashCode64()).paddedLeft ('0', 16) + ".agpk");
}

std::shared_ptr<WavePeakData> WavePeaks::readPeaks (const Job& job, juce::String& why)
{
    noteDiskWork();
    const auto file = peakFileOf (job.source);
    if (file != juce::File())
        if (auto p = loadPeakFile (file))
            return p;

    auto reader = readers->open (job.source);
    if (reader == nullptr || reader->lengthInFrames <= 0)
    {
        why = "The sample could not be opened";
        return nullptr;
    }

    {
        const std::lock_guard<std::mutex> g (lock);
        ++stats.audioReads;
    }

    auto data = std::make_shared<WavePeakData>();
    data->frames = reader->lengthInFrames;
    data->rate = reader->sampleRate;
    data->channels = reader->numChannels;
    data->bits = reader->bitsPerSample;

    auto bin = baseBinFrames;
    while (data->frames / bin > maxBaseBins)
        bin *= 2;

    const auto bins = (size_t) ((data->frames + bin - 1) / bin);
    WavePeakData::Level level;
    level.binFrames = bin;
    level.lo.assign (bins, 0.0f);
    level.hi.assign (bins, 0.0f);
    level.ms.assign (bins, 0.0f);
    data->crossing.assign (bins, -1);

    const auto channels = stream::storedChannels (reader->numChannels);
    juce::AudioBuffer<float> buffer (channels, readChunk);
    float previous = 0.0f;
    std::int64_t binFilled = 0;
    double binSum = 0.0;
    float lo = 0.0f, hi = 0.0f;

    for (std::int64_t at = 0; at < data->frames; at += readChunk)
    {
        if (worker->threadShouldExit())
            return nullptr;

        const auto n = (int) std::min<std::int64_t> (readChunk, data->frames - at);
        if (! stream::readFrames (*reader, buffer.getArrayOfWritePointers(), channels, at, n))
        {
            why = "The sample failed while it was read";
            return nullptr;
        }

        for (int i = 0; i < n; ++i)
        {
            const auto frame = at + i;
            const auto b = (size_t) (frame / bin);
            float mono = 0.0f, sq = 0.0f;
            if (binFilled == 0)
            {
                lo = buffer.getSample (0, i);
                hi = lo;
            }
            for (int c = 0; c < channels; ++c)
            {
                const auto x = buffer.getSample (c, i);
                mono += x;
                sq += x * x;
                lo = std::min (lo, x);
                hi = std::max (hi, x);
            }
            mono /= (float) channels;
            binSum += sq / (float) channels;

            if (frame > 0 && (previous < 0.0f) != (mono < 0.0f) && data->crossing[b] < 0)
            {
                const auto at0 = std::abs (mono) <= std::abs (previous) ? frame : frame - 1;
                data->crossing[b] = (std::int16_t) std::clamp<std::int64_t> (at0 - (std::int64_t) b * bin, 0, bin - 1);
            }
            previous = mono;

            if (++binFilled == bin || frame == data->frames - 1)
            {
                level.lo[b] = lo;
                level.hi[b] = hi;
                level.ms[b] = (float) (binSum / (double) binFilled);
                binFilled = 0;
                binSum = 0.0;
            }
        }
    }

    data->levels = { std::move (level) };
    data->buildLevels();

    if (file != juce::File())
        savePeakFile (file, *data);
    return data;
}

std::shared_ptr<WaveExcerpt> WavePeaks::readExcerpt (const Job& job)
{
    noteDiskWork();
    auto reader = readers->open (job.source);
    if (reader == nullptr)
        return nullptr;

    {
        const std::lock_guard<std::mutex> g (lock);
        ++stats.audioReads;
    }

    auto e = std::make_shared<WaveExcerpt>();
    e->start = job.start;
    e->rate = reader->sampleRate;
    e->mono.assign ((size_t) job.length, 0.0f);

    const auto channels = stream::storedChannels (reader->numChannels);
    const auto first = std::max<std::int64_t> (0, job.start);
    const auto last = std::min<std::int64_t> (reader->lengthInFrames, job.start + job.length);
    if (last <= first)
        return e;

    const auto n = (int) (last - first);
    juce::AudioBuffer<float> buffer (channels, n);
    if (! stream::readFrames (*reader, buffer.getArrayOfWritePointers(), channels, first, n))
        return nullptr;

    for (int i = 0; i < n; ++i)
    {
        float mono = 0.0f;
        for (int c = 0; c < channels; ++c)
            mono += buffer.getSample (c, i);
        e->mono[(size_t) (first - job.start + i)] = mono / (float) channels;
    }
    return e;
}

std::shared_ptr<WavePeakData> WavePeaks::loadPeakFile (const juce::File& file)
{
    noteDiskWork();
    juce::FileInputStream in (file);
    if (! in.openedOk())
        return nullptr;

    char magic[4] {};
    if (in.read (magic, 4) != 4 || ! std::equal (magic, magic + 4, peakMagic) || (std::uint16_t) in.readShort() != peakFileVersion)
        return nullptr;

    auto data = std::make_shared<WavePeakData>();
    data->frames = in.readInt64();
    data->rate = in.readDouble();
    data->channels = in.readInt();
    data->bits = in.readInt();
    WavePeakData::Level level;
    level.binFrames = in.readInt();
    const auto bins = (std::int64_t) in.readInt();
    if (data->frames <= 0 || level.binFrames < baseBinFrames || bins != (data->frames + level.binFrames - 1) / level.binFrames)
        return nullptr;

    if (! readArray (in, level.lo, bins) || ! readArray (in, level.hi, bins) || ! readArray (in, level.ms, bins)
        || ! readArray (in, data->crossing, bins))
    {
        file.deleteFile();
        return nullptr;
    }

    data->levels = { std::move (level) };
    data->buildLevels();
    file.setLastModificationTime (juce::Time::getCurrentTime());

    const std::lock_guard<std::mutex> g (lock);
    ++stats.peakFileReads;
    return data;
}

void WavePeaks::savePeakFile (const juce::File& file, const WavePeakData& data)
{
    noteDiskWork();
    if (! file.getParentDirectory().createDirectory())
        return;

    juce::TemporaryFile temp (file);
    {
        juce::FileOutputStream out (temp.getFile());
        if (! out.openedOk())
            return;

        const auto& level = data.levels.front();
        out.write (peakMagic, 4);
        out.writeShort ((short) peakFileVersion);
        out.writeInt64 (data.frames);
        out.writeDouble (data.rate);
        out.writeInt (data.channels);
        out.writeInt (data.bits);
        out.writeInt (level.binFrames);
        out.writeInt ((int) level.lo.size());
        if (! writeArray (out, level.lo) || ! writeArray (out, level.hi) || ! writeArray (out, level.ms) || ! writeArray (out, data.crossing))
            return;
        out.flush();
        if (out.getStatus().failed())
            return;
    }

    if (temp.overwriteTargetFileWithTemporary())
    {
        {
            const std::lock_guard<std::mutex> g (lock);
            ++stats.peakFileWrites;
        }
        trimFolder();
    }
}

void WavePeaks::trimFolder()
{
    auto files = folder().findChildFiles (juce::File::findFiles, false, "*.agpk");
    std::int64_t total = 0;
    for (const auto& f : files)
        total += f.getSize();
    if (total <= maxFolderBytes)
        return;

    std::sort (files.begin(), files.end(), [] (const juce::File& a, const juce::File& b)
               { return a.getLastModificationTime() < b.getLastModificationTime(); });
    for (const auto& f : files)
    {
        if (total <= maxFolderBytes * 3 / 4)
            break;
        total -= f.getSize();
        f.deleteFile();
    }
}

} // namespace agate::ui
