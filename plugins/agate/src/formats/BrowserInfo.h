#pragma once

#include "dsp/analysis/Cache.h"
#include "formats/BrowserFiles.h"

#include <juce_core/juce_core.h>

#include <atomic>
#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <vector>

// The browser's info line (NOTES.md, Browser back end): what a file's header says, read on a second
// background thread, visible rows first. Audio files give length, rate, bit depth and channels, and
// their root key and tempo from the header, the name or the cached analysis, saying which;
// instrument files are read no further than their first 1 MiB (SF2: the pdta list through the RIFF
// offsets, a zip its directory and its document) and never their sample data.

namespace agate::formats::browser
{

/** At most this much of an instrument file is read for its info line. */
inline constexpr std::int64_t instrumentReadLimit = std::int64_t (1) << 20;

enum class Source : std::uint8_t
{
    none,
    header,
    name,
    analysis
};

/** One instrument of a file of several: an SF2 preset as its phdr record names it, a library's preset, a pack's document. */
struct Preset
{
    juce::String name;
    int bank = 0, program = 0;
    juce::String item;                      // what formats::importInstrument takes: the phdr record's index, or the zip entry
};

struct Info
{
    juce::File file;
    FileKind kind = FileKind::other;
    bool ok = false;
    juce::String error;                     // why not, for the info line

    // Audio
    double rate = 0.0;
    int bits = 0;
    int channels = 0;
    std::int64_t frames = 0;
    bool floatingPoint = false;
    juce::String format;
    std::optional<int> rootKey;
    float fineTune = 0.0f;                  // cents, from the header or the analysis
    Source rootSource = Source::none;
    std::optional<double> tempo;
    Source tempoSource = Source::none;
    bool headerLoop = false;
    std::optional<engine::Fingerprint> fingerprint;

    // Instruments
    juce::String instrumentName;
    int zones = -1, groups = -1;            // −1 unknown (beyond the first 1 MiB, or not counted)
    std::vector<Preset> presets;            // SF2 and SF3 presets; Decent Sampler libraries' and packs' instruments as names
    bool partial = false;                   // the file is larger than what was read

    std::int64_t bytesRead = 0;             // every byte read from the file
    std::vector<std::pair<std::int64_t, std::int64_t>> readRanges;  // [first, end) of each read, merged where adjacent; instruments only

    double seconds() const noexcept { return rate > 0.0 ? (double) frames / rate : 0.0; }
};

struct InfoOptions
{
    bool middleCIsC3 = true;
    analysis::ResultCache* cache = nullptr; // the analysis cache: a cached pitch gives the root key when header and name do not
};

/** Reads one file's info. Any thread but the audio thread; synchronous. */
Info readInfo (const juce::File&, const InfoOptions& = {});

/**
    The header-read thread. The message thread names the files the list shows (prioritise: read
    first, in that order) and any others to read after them (enqueue), and takes the results on its
    frame timer. Each file is read once per size and date; a changed file is read again.
*/
class InfoReader
{
public:
    explicit InfoReader (std::shared_ptr<analysis::ResultCache> cache = nullptr, bool middleCIsC3 = true);
    ~InfoReader();

    /** Message thread: these files next, ahead of everything queued (the rows on screen). */
    void prioritise (const std::vector<juce::File>&);

    /** Message thread: after everything queued. */
    void enqueue (const std::vector<juce::File>&);

    /** Message thread: drops the queue (a new folder). Results of reads in progress still arrive. */
    void clearQueue();

    /** Message thread: the results read since the last call. */
    std::vector<Info> takeResults();

    /** Message thread: what is known of a file, if it was read and has not changed since. */
    std::optional<Info> known (const juce::File&) const;

    /** Files read since construction (tests). */
    int reads() const noexcept { return numReads.load(); }

    bool idle() const;

private:
    class Worker;

    struct Stamp
    {
        std::int64_t size = -1, modified = 0;
        bool operator== (const Stamp&) const = default;
    };

    static Stamp stampOf (const juce::File&);
    void readNext();

    std::shared_ptr<analysis::ResultCache> cache;
    bool middleCIsC3;

    mutable std::mutex lock;
    std::deque<juce::File> queue;
    std::vector<Info> results;
    std::map<juce::String, std::pair<Stamp, Info>> done;
    bool busy = false;
    std::atomic<int> numReads { 0 };

    std::unique_ptr<Worker> worker;
};

} // namespace agate::formats::browser
