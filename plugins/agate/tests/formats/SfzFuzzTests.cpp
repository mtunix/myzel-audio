// Gate 10 for SFZ (src/formats/NOTES.md, Gates): robustness and cost. Truncated, bit-flipped and
// size-lied copies of every committed SFZ file import without a crash, without reading outside the
// text (it sits against a page that faults, POSIX), and within the allocation bound; the
// virtuosity_drums subset imports at the provisional regions-per-second rate.

#include "formats/SfzImport.h"
#include "support/AllocationBound.h"

#include "common/testing/Allocations.h"

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <limits>
#include <random>
#include <stdlib.h>

#if JUCE_LINUX || JUCE_MAC || JUCE_BSD
 #include <sys/mman.h>
 #include <unistd.h>
 #define AGATE_SFZ_GUARD_PAGES 1
#else
 #define AGATE_SFZ_GUARD_PAGES 0
#endif

using namespace agate;
using namespace agate::formats;

namespace
{
    const juce::File dataDir = juce::File (AGATE_TEST_DATA_DIR).getChildFile ("data/formats/sfz");

    /** Text placed so its last byte is the last before a page that faults when read. */
    class GuardedText
    {
    public:
        explicit GuardedText (size_t capacity)
        {
           #if AGATE_SFZ_GUARD_PAGES
            page = (size_t) sysconf (_SC_PAGESIZE);
            dataPages = (capacity + page - 1) / page + 1;
            total = (dataPages + 2) * page;
            auto* p = mmap (nullptr, total, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
            REQUIRE (p != MAP_FAILED);
            base = static_cast<char*> (p);
            REQUIRE (mprotect (base, page, PROT_NONE) == 0);
            REQUIRE (mprotect (base + (dataPages + 1) * page, page, PROT_NONE) == 0);
           #else
            fallback.resize (capacity);
           #endif
        }

        ~GuardedText()
        {
           #if AGATE_SFZ_GUARD_PAGES
            munmap (base, total);
           #endif
        }

        GuardedText (const GuardedText&) = delete;
        GuardedText& operator= (const GuardedText&) = delete;

        std::string_view place (const std::string& text)
        {
           #if AGATE_SFZ_GUARD_PAGES
            REQUIRE (text.size() <= dataPages * page);
            auto* at = base + page + dataPages * page - text.size();
            std::memcpy (at, text.data(), text.size());
            return { at, text.size() };
           #else
            fallback.assign (text.begin(), text.end());
            return { fallback.data(), fallback.size() };
           #endif
        }

    private:
       #if AGATE_SFZ_GUARD_PAGES
        size_t page = 0, dataPages = 0, total = 0;
        char* base = nullptr;
       #else
        std::vector<char> fallback;
       #endif
    };

    std::vector<juce::File> committedFiles()
    {
        std::vector<juce::File> files;
        for (const auto& f : dataDir.findChildFiles (juce::File::findFiles, true, "*.sfz;*.sfzh"))
            files.push_back (f);
        std::sort (files.begin(), files.end());
        return files;
    }

    /** Allocation against the SFZ bound: k bytes per input byte and a fixed cost (NOTES.md, Gates, SFZ as built). */
    struct Stage
    {
        double k = 4.0;
        long long fixed = 0;
        double worstRatio = 0.0;            // allocated bytes over input bytes, inputs of 4 kB and more
        size_t worstInput = 0;
        juce::String worstFile {};
        long long worstExcess = 0;          // allocated bytes above 4 × the input, any input
        long long worstOverBound = std::numeric_limits<long long>::min();     // above k × input + fixed, any input

        void add (long long bytes, size_t input, const juce::File& file)
        {
            worstExcess = std::max (worstExcess, bytes - 4 * (long long) input);
            worstOverBound = std::max (worstOverBound, bytes - (long long) (agate::testing::libraryGrowth * (k * (double) input + (double) fixed)));
            const auto ratio = (double) bytes / (double) std::max<size_t> (input, 1);
            if (input >= 4096 && ratio > worstRatio)
            {
                worstRatio = ratio;
                worstInput = input;
                worstFile = file.getFileName();
            }
        }
    };

    struct Stats
    {
        long runs = 0, failed = 0;
        Stage parse { 40.0, 16 * 1024 }, import { 256.0, 64 * 1024 };
    };

    /** One import of `text` as `file`'s contents, includes refused, samples unread; counts what it allocates. */
    void importMutated (const std::string& text, const juce::File& file, GuardedText& guard, Stats& stats)
    {
        const auto view = guard.place (text);

        SfzImportOptions options;
        options.fingerprints = false;
        options.includeReader = [] (const juce::File&) { return std::optional<std::string>(); };
        options.sampleReader = [] (const juce::File&) { return std::optional<SfzSampleHeader>(); };
        {
            myzel::testing::CountAllocations allocations;
            const auto parsed = sfz::parse (view, file, options.includeReader);
            allocations.stop();
            stats.parse.add (allocations.bytes(), text.size(), file);
        }
        {
            myzel::testing::CountAllocations allocations;
            const auto read = importSfzText (view, file, options);
            allocations.stop();
            stats.failed += read.result.failed() ? 1 : 0;
            stats.import.add (allocations.bytes(), text.size(), file);
        }
        ++stats.runs;
    }

    std::string readAll (const juce::File& f)
    {
        juce::MemoryBlock block;
        REQUIRE (f.loadFileAsData (block));
        return { static_cast<const char*> (block.getData()), block.getSize() };
    }
}

TEST_CASE ("Gate 10 SFZ robustness: truncated, bit-flipped and size-lied copies of every committed file", "[sfz][fuzz][gates]")
{
    // AGATE_SFZ_FUZZ=full: every position of files under 4 kB and 10,000 above, each with all three
    // damages (the gate's run); by default one position in 16 and one damage per position.
    const bool full = std::getenv ("AGATE_SFZ_FUZZ") != nullptr && juce::String (std::getenv ("AGATE_SFZ_FUZZ")) == "full";
    const size_t stride = full ? 1 : 16;

    std::mt19937 rng (20261219);
    Stats stats;
    GuardedText guard ((size_t) 1 << 20);
    const auto start = std::chrono::steady_clock::now();

    for (const auto& file : committedFiles())
    {
        const auto original = readAll (file);
        std::vector<size_t> positions;
        if (original.size() < 4096)
            for (size_t p = 0; p < original.size(); p += stride)
                positions.push_back (p);
        else
            for (size_t i = 0; i < 10000 / stride; ++i)
                positions.push_back (std::uniform_int_distribution<size_t> (0, original.size() - 1) (rng));

        for (auto p : positions)
        {
            const int first = full ? 0 : (int) (p % 3);
            const int last = full ? 2 : first;
            for (int kind = first; kind <= last; ++kind)
            {
                std::string copy;
                if (kind == 0)
                    copy = original.substr (0, p);                                      // truncated
                else if (kind == 1)
                {
                    copy = original;
                    copy[p] = (char) (copy[p] ^ (1 << std::uniform_int_distribution<int> (0, 7) (rng)));   // bit-flipped
                }
                else
                {
                    // Size-lied: the recorded length outlives the content, as a torn write leaves a file.
                    copy = original.substr (0, p);
                    copy.resize (original.size(), '\0');
                }
                importMutated (copy, file, guard, stats);
            }
        }
        importMutated (original, file, guard, stats);
    }

    const auto seconds = std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count();
    auto line = [] (const char* name, const Stage& st)
    {
        std::cout << "  " << name << ": worst " << st.worstRatio << " x the input over inputs >= 4 kB (" << st.worstInput << " bytes, "
                  << st.worstFile << "); worst excess over 4 x input " << st.worstExcess << " bytes; worst against " << st.k << " x input + "
                  << st.fixed << " bytes: " << st.worstOverBound << " bytes\n";
    };
    std::cout << "sfz fuzz (" << (full ? "full" : "1/16") << "): " << stats.runs << " imports in " << seconds << " s, " << stats.failed << " refused\n";
    line ("parse", stats.parse);
    line ("import", stats.import);
    CHECK (stats.runs > 0);
    CHECK (stats.parse.worstOverBound <= 0);
    CHECK (stats.import.worstOverBound <= 0);
}

TEST_CASE ("Gate 10 SFZ robustness: include cycles, depth, huge defines and value bombs stay bounded", "[sfz][fuzz][gates]")
{
    SfzImportOptions options;
    options.fingerprints = false;
    options.sampleReader = [] (const juce::File&) { return std::optional<SfzSampleHeader>(); };
    const auto file = dataDir.getChildFile ("feature/bomb.sfz");

    // A define that doubles at every step: the value cap stops it.
    std::string bomb = "#define $A0 xx\n";
    for (int i = 1; i < 40; ++i)
        bomb += "#define $A" + std::to_string (i) + " $A" + std::to_string (i - 1) + "$A" + std::to_string (i - 1) + "\n";
    bomb += "<region> sample=$A39.wav\n";
    {
        myzel::testing::CountAllocations allocations;
        const auto read = importSfzText (bomb, file, options);
        allocations.stop();
        CHECK (read.result.wasOk());
        CHECK (allocations.bytes() < 64LL * 1024 * 1024);
    }

    // A long group over many short regions: every region inherits the group, the copies are capped.
    {
        std::string text = "<group>";
        for (int i = 0; i < 20000; ++i)
            text += " label_cc" + std::to_string (i % 128) + "x" + std::to_string (i) + "=1";
        for (int i = 0; i < 100000; ++i)
            text += "<region>";
        myzel::testing::CountAllocations allocations;
        const auto parsed = sfz::parse (text, file, [] (const juce::File&) { return std::optional<std::string>(); });
        allocations.stop();
        CHECK (parsed.regions.size() < 1000);
        CHECK (allocations.bytes() <= (long long) (40.0 * (double) text.size()) + 16 * 1024);
    }

    // An include that names itself twice per level: the total-bytes cap and the depth guard stop it.
    options.includeReader = [] (const juce::File&) { return std::optional<std::string> ("#include \"a.sfzh\"\n#include \"b.sfzh\"\n<region> sample=x.wav\n"); };
    {
        const auto read = importSfzText ("#include \"a.sfzh\"\n", file, options);
        CHECK (read.result.wasOk());
        CHECK (read.report.find ("includeCycle") != nullptr);
    }
}

TEST_CASE ("Gate 10 SFZ robustness: include fan-out and reused long defines stay within the bounds", "[sfz][fuzz][gates]")
{
    SfzImportOptions options;
    options.fingerprints = false;
    options.sampleReader = [] (const juce::File&) { return std::optional<SfzSampleHeader>(); };
    const auto file = dataDir.getChildFile ("feature/fanout.sfz");

    // Nine levels, each including the next eight times: 8^8 regions from about a kilobyte (the M3 review's case).
    std::size_t diskBytes = 0;
    options.includeReader = [&diskBytes] (const juce::File& f) -> std::optional<std::string>
    {
        const auto name = f.getFileNameWithoutExtension();
        const auto level = name.getTrailingIntValue();
        std::string text;
        if (level >= 8)
            text = "<region> sample=x.wav\n";
        else
            for (int i = 0; i < 8; ++i)
                text += "#include \"l" + std::to_string (level + 1) + ".sfzh\"\n";
        diskBytes += text.size();
        return text;
    };
    {
        const std::string top = "#include \"l0.sfzh\"\n";
        myzel::testing::CountAllocations allocations;
        const auto t0 = std::chrono::steady_clock::now();
        const auto read = importSfzText (top, file, options);
        const auto seconds = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        allocations.stop();
        const auto zones = [&] { std::size_t n = 0; for (const auto& g : read.instrument.groups) n += g.zones.size(); return n; }();
        std::cout << "sfz fan-out: " << zones << " zones, " << diskBytes << " bytes read, " << allocations.bytes() << " bytes allocated ("
                  << (double) allocations.bytes() / (double) (diskBytes + top.size()) << " x the text read), " << seconds << " s\n";
        CHECK (read.result.wasOk());
        CHECK (read.report.find ("includeLimit") != nullptr);
        CHECK (zones <= sfz::Limits().maxIncludes);
        CHECK (allocations.bytes() <= (long long) (256.0 * (double) (diskBytes + top.size())) + 64 * 1024);
    }

    // Sixteen doubling defines whose names are not prefixes of each other, the last used two thousand times.
    std::string defuse = "#define $XA xx\n";
    for (char c = 'B'; c <= 'P'; ++c)
        defuse += std::string ("#define $X") + c + " $X" + (char) (c - 1) + "$X" + (char) (c - 1) + "\n";
    std::string regions;
    for (int i = 0; i < 2000; ++i)
        regions += "<region> sample=$XP" + std::to_string (i) + ".wav\n";
    for (const auto& text : { defuse + "<group>" + [] { std::string t; for (int i = 0; i < 2000; ++i) t += " label_cc" + std::to_string (i % 128) + "=$XP"; return t; }(),
                              defuse + regions })
    {
        options.includeReader = [] (const juce::File&) { return std::optional<std::string>(); };
        myzel::testing::CountAllocations parseCount;
        const auto parsed = sfz::parse (text, file, options.includeReader);
        parseCount.stop();
        myzel::testing::CountAllocations importCount;
        const auto read = importSfzText (text, file, options);
        importCount.stop();
        std::cout << "sfz define reuse: " << text.size() << " bytes; parse " << parseCount.bytes() << ", import " << importCount.bytes()
                  << " bytes allocated; " << parsed.expandedBytes << " bytes expanded\n";
        CHECK (read.result.wasOk());
        CHECK (parsed.expandedBytes <= 4 * text.size() + 16 * 1024);
        CHECK (parseCount.bytes() <= (long long) (40.0 * (double) text.size()) + 16 * 1024);
        CHECK (importCount.bytes() <= (long long) (256.0 * (double) text.size()) + 64 * 1024);
    }
}

TEST_CASE ("SFZ limits: the largest committed kit stays ten times under every cap", "[sfz][gates]")
{
    const auto file = dataDir.getChildFile ("virtuosity_drums/Programs/02-full-kit.sfz");
    const auto parsed = sfz::parse (readAll (file), file, [] (const juce::File& f) { return sfz::readFileBytes (f, 64 * 1024 * 1024); });
    const sfz::Limits limits;
    std::size_t refs = 0;
    for (const auto& r : parsed.regions)
        refs += r.definitions.size();
    std::cout << "02-full-kit: " << parsed.includesRead << " includes, " << parsed.bytesRead << " bytes, " << parsed.regions.size()
              << " regions, " << refs << " definition references\n";
    CHECK (parsed.includesRead * 10 <= limits.maxIncludes);
    CHECK (parsed.bytesRead * 10 <= limits.maxTotalBytes);
    CHECK (parsed.regions.size() * 10 <= limits.maxRegions);
    CHECK (refs * 10 <= limits.maxDefinitionRefs);
    CHECK (parsed.expandedBytes <= parsed.bytesRead);
}

TEST_CASE ("Gate 10 SFZ cost: the virtuosity_drums subset imports at 20,000 regions per second or more", "[sfz][cost][gates]")
{
    const auto programs = dataDir.getChildFile ("virtuosity_drums/Programs");
    double bestImport = 0.0, bestParse = 0.0;
    long regions = 0;
    for (int run = 0; run < 5; ++run)
    {
        long parsedRegions = 0;
        double parseSeconds = 0.0, importSeconds = 0.0;
        for (const auto* name : { "01-basic-kit.sfz", "02-full-kit.sfz" })
        {
            const auto file = programs.getChildFile (name);
            const auto t0 = std::chrono::steady_clock::now();
            const auto parsed = sfz::parse (readAll (file), file, [] (const juce::File& f) { return sfz::readFileBytes (f, 64 * 1024 * 1024); });
            const auto t1 = std::chrono::steady_clock::now();
            SfzImportOptions options;
            options.fingerprints = false;
            const auto read = importSfz (file, options);
            const auto t2 = std::chrono::steady_clock::now();
            REQUIRE (read.result.wasOk());
            if (run == 0)
            {
                myzel::testing::CountAllocations allocations;
                const auto again = importSfz (file, options);
                allocations.stop();
                std::cout << "sfz import of " << name << ": " << parsed.bytesRead << " bytes of text, " << parsed.regions.size() << " regions, "
                          << allocations.bytes() << " bytes allocated (" << (double) allocations.bytes() / (double) parsed.bytesRead
                          << " x the text)\n";
            }
            parsedRegions += (long) parsed.regions.size();
            parseSeconds += std::chrono::duration<double> (t1 - t0).count();
            importSeconds += std::chrono::duration<double> (t2 - t1).count();
        }
        regions = parsedRegions;
        bestParse = std::max (bestParse, (double) parsedRegions / parseSeconds);
        bestImport = std::max (bestImport, (double) parsedRegions / importSeconds);
    }

    // Unknown where there is no load average (Windows), and then void like a load above 2.
    double load[3] { std::numeric_limits<double>::quiet_NaN() };
   #if JUCE_LINUX || JUCE_MAC || JUCE_BSD
    juce::ignoreUnused (getloadavg (load, 3));
   #endif
    const auto valid = load[0] <= 2.0;
    std::cout << "sfz cost: " << regions << " regions; parse " << (long) bestParse << " regions/s, import (samples missing) " << (long) bestImport
              << " regions/s, best of 5; load average " << load[0] << (valid ? "" : " (void: above 2 or unknown)") << "\n";
    CHECK (regions > 5000);
    if (valid)
        CHECK (bestImport >= 20000.0);
    else
        WARN ("load average " << load[0] << " above 2 or unknown: the cost figure is void");
}
