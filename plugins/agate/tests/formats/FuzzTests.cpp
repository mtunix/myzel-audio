// Gate 10, robustness of the `.agate` reader (src/formats/NOTES.md, Gates): truncated, bit-flipped and
// size-lied copies of documents never crash it and never make it read outside the bytes it is given.
// Each copy sits against a page that may not be read (POSIX): one placement ends at the page after the
// data, one starts at the page before it, so an over-read or under-read faults instead of passing
// silently. Every copy the reader accepts must also be stable after one save: load → save → load →
// save gives the same text twice.

#include "dsp/engine/InstrumentModel.h"
#include "formats/AgateDocument.h"
#include "formats/DocumentGenerator.h"

#include <catch2/catch_test_macros.hpp>

#include <cstring>
#include <random>

#if JUCE_LINUX || JUCE_MAC || JUCE_BSD
 #include <sys/mman.h>
 #include <unistd.h>
 #define AGATE_GUARD_PAGES 1
#else
 #define AGATE_GUARD_PAGES 0
#endif

using namespace agate;
using namespace agate::formats;

namespace
{
    /** Room for inputs up to `capacity` bytes between two pages that fault when read. */
    class GuardedBuffer
    {
    public:
        explicit GuardedBuffer (size_t capacity)
        {
           #if AGATE_GUARD_PAGES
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

        ~GuardedBuffer()
        {
           #if AGATE_GUARD_PAGES
            munmap (base, total);
           #endif
        }

        GuardedBuffer (const GuardedBuffer&) = delete;
        GuardedBuffer& operator= (const GuardedBuffer&) = delete;

        /** The bytes, ending at the trailing guard page, or starting at the leading one. */
        const char* place (const std::string& bytes, bool atEnd)
        {
           #if AGATE_GUARD_PAGES
            REQUIRE (bytes.size() <= (dataPages - 1) * page);
            auto* first = base + page;
            auto* at = atEnd ? first + dataPages * page - bytes.size() : first;
            std::memcpy (at, bytes.data(), bytes.size());
            return at;
           #else
            juce::ignoreUnused (atEnd);
            fallback.assign (bytes.begin(), bytes.end());
            return fallback.data();
           #endif
        }

    private:
       #if AGATE_GUARD_PAGES
        size_t page = 0, dataPages = 0, total = 0;
        char* base = nullptr;
       #else
        std::vector<char> fallback;
       #endif
    };

    struct Tally
    {
        int copies = 0, accepted = 0, refused = 0, unstable = 0;
    };

    void check (GuardedBuffer& buffer, const std::string& bytes, Tally& tally, bool atEnd = true)
    {
        ++tally.copies;
        const auto read = readDocument (buffer.place (bytes, atEnd), bytes.size());

        if (read.result.failed())
        {
            ++tally.refused;
            return;
        }

        ++tally.accepted;
        const auto first = writeDocumentUtf8 (read.instrument);
        const auto again = readDocument (first.data(), first.size());

        if (again.result.failed() || writeDocumentUtf8 (again.instrument) != first)
        {
            ++tally.unstable;
            UNSCOPED_INFO ("unstable after one save:\n" << bytes);
        }
    }

    /** Byte offsets of every number token outside strings. */
    std::vector<std::pair<size_t, size_t>> numberTokens (const std::string& text)
    {
        std::vector<std::pair<size_t, size_t>> tokens;
        bool inString = false;

        for (size_t i = 0; i < text.size(); ++i)
        {
            const auto c = text[i];

            if (inString)
            {
                if (c == '\\')
                    ++i;
                else if (c == '"')
                    inString = false;
                continue;
            }

            if (c == '"')
            {
                inString = true;
            }
            else if (c == '-' || (c >= '0' && c <= '9'))
            {
                auto j = i;
                while (j < text.size() && std::strchr ("-+.eE0123456789", text[j]) != nullptr)
                    ++j;
                tokens.emplace_back (i, j - i);
                i = j - 1;
            }
        }

        return tokens;
    }

    // Lies a document can tell about sizes, positions and counts.
    const char* const lies[] { "9223372036854775807", "-9223372036854775808", "99999999999999999999999", "1e308", "-1e308",
                               "1e-400", "-0", "4294967296", "-1", "2147483648", "0.5", "1e999" };

    std::string smallDocument()
    {
        juce::Random random (8);
        auto i = engine::newInstrument (random);
        i.meta.name = "Fuzz \xc3\xa9";

        engine::SampleRef s;
        s.id = "s00000001";
        s.path = "Samples/a.wav";
        s.fingerprint = { 123456, 0xb1f497aae57dea9dull };
        s.info = engine::SampleInfo { 44100, 44100.0, 2, 24, "wav" };
        i.samples.push_back (s);

        auto& g = i.groups[0];
        g.rules.keySwitch = engine::KeySwitchRule { 24, 35, engine::KeySwitchMode::last };
        g.rules.cc.push_back ({ 1, 0, 63 });
        g.rules.roundRobin = engine::RoundRobinRule { "a", 1, 2, engine::RoundRobinMode::random };
        g.choke.chokeClass = 2;
        g.choke.chokedBy = 3;

        engine::Zone z;
        z.id = "z00000001";
        z.sampleId = s.id;
        z.keyLo = 36;
        z.keyHi = 72;
        z.start = 100;
        z.end = 40000;
        z.anchor = 100;
        z.loop = { engine::LoopMode::forward, 2000, 30000, 500, engine::LoopCrossfadeShape::correlated, 0.5f, true };
        z.offsets.cutoff[0] = 12.0f;
        z.flex = engine::FlexSettings {};
        z.unknown.set ({}, "future", "{\"a\":[1,2]}");
        g.zones.push_back (z);

        i.matrix[0].amount = 24.0f;
        i.matrix[1].source.points = { { -1.0f, -1.0f }, { 1.0f, 1.0f } };
        i.extensions.set ({}, "vendor", "{\"x\":true}");
        return writeDocumentUtf8 (i);
    }
} // namespace

TEST_CASE ("Gate 10 fuzz: every byte position of a small document truncated, flipped or broken", "[formats][gate10][fuzz]")
{
    const auto doc = smallDocument();
    REQUIRE (readDocument (doc.data(), doc.size()).result.wasOk());

    GuardedBuffer buffer (doc.size() + 64);
    std::mt19937 rng (1);
    Tally tally;

    for (size_t at = 0; at <= doc.size(); ++at)
    {
        check (buffer, doc.substr (0, at), tally);
        check (buffer, doc.substr (0, at), tally, false);

        if (at == doc.size())
            break;

        auto flipped = doc;
        flipped[at] = (char) (flipped[at] ^ (1 << (rng() % 8)));
        check (buffer, flipped, tally);

        static const char structural[] { '{', '}', '[', ']', '"', '\\', ',', ':', '\0', (char) 0xff, '9', '-' };
        auto broken = doc;
        broken[at] = structural[rng() % sizeof (structural)];
        check (buffer, broken, tally);
    }

    INFO ("copies " << tally.copies << ", accepted " << tally.accepted << ", refused " << tally.refused);
    CHECK (tally.unstable == 0);
    CHECK (tally.accepted > 0);
    CHECK (tally.refused > 0);
    SUCCEED ("small document (" << doc.size() << " bytes): " << tally.copies << " copies, " << tally.accepted << " accepted, "
                             << tally.refused << " refused, " << tally.unstable << " unstable");
}

TEST_CASE ("Gate 10 fuzz: every number of a small document replaced by a lie", "[formats][gate10][fuzz]")
{
    const auto doc = smallDocument();
    GuardedBuffer buffer (doc.size() + 64);
    Tally tally;

    Tally needsNewer;

    for (const auto& [at, length] : numberTokens (doc))
    {
        // minReaderVersion is the one number whose lie is a reason to refuse: the document claims to need a newer reader.
        const auto refusable = doc.compare (at - 20, 20, "\"minReaderVersion\": ") == 0;

        for (const auto* lie : lies)
            check (buffer, doc.substr (0, at) + lie + doc.substr (at + length), refusable ? needsNewer : tally);
    }

    INFO ("copies " << tally.copies << ", accepted " << tally.accepted << ", refused " << tally.refused);
    CHECK (tally.unstable == 0);
    CHECK (tally.refused == 0);     // a number out of range is clamped, never a reason to refuse
    CHECK (needsNewer.copies == (int) std::size (lies));
    CHECK (needsNewer.refused == 6);     // the lies above 1: 2^63 − 1, 1e23, 1e308, 2^32, 2^31, 1e999
    CHECK (needsNewer.unstable == 0);
    SUCCEED ("size lies: " << tally.copies << " copies, " << tally.accepted << " accepted, " << tally.unstable << " unstable");
}

TEST_CASE ("Gate 10 fuzz: 10,000 random positions in each of three generated documents", "[formats][gate10][fuzz]")
{
    Tally tally;

    for (const std::uint64_t seed : { 12u, 333u, 999u })
    {
        const auto doc = writeDocumentUtf8 (testing::DocumentGenerator (seed).instrument());
        GuardedBuffer buffer (doc.size() + 64);
        std::mt19937 rng ((unsigned) seed);
        std::uniform_int_distribution<size_t> position (0, doc.size() - 1);
        const auto numbers = numberTokens (doc);

        for (int n = 0; n < 10000; ++n)
        {
            const auto at = position (rng);

            switch (n % 4)
            {
                case 0:
                    check (buffer, doc.substr (0, at), tally);
                    break;

                case 1:
                {
                    auto flipped = doc;
                    flipped[at] = (char) (flipped[at] ^ (1 << (rng() % 8)));
                    check (buffer, flipped, tally);
                    break;
                }

                case 2:
                {
                    const auto& [start, length] = numbers[rng() % numbers.size()];
                    check (buffer, doc.substr (0, start) + lies[rng() % std::size (lies)] + doc.substr (start + length), tally);
                    break;
                }

                default:
                {
                    // A run of bytes overwritten with noise, kept inside the document.
                    auto noisy = doc;
                    for (auto i = at; i < std::min (doc.size(), at + 1 + rng() % 16); ++i)
                        noisy[i] = (char) (rng() & 0xff);
                    check (buffer, noisy, tally);
                    break;
                }
            }
        }
    }

    INFO ("copies " << tally.copies << ", accepted " << tally.accepted << ", refused " << tally.refused);
    CHECK (tally.copies == 30000);
    CHECK (tally.unstable == 0);
    SUCCEED ("generated documents: " << tally.copies << " copies, " << tally.accepted << " accepted, " << tally.refused << " refused, "
                                  << tally.unstable << " unstable");
}

TEST_CASE ("Gate 10 fuzz: hostile shapes are refused or read without trouble", "[formats][gate10][fuzz]")
{
    GuardedBuffer buffer (8 * 1024 * 1024);
    Tally tally;

    const auto deep = std::string (200000, '[') + std::string (200000, ']');
    check (buffer, "{\"format\":\"agate\",\"extensions\":{\"a\":" + deep + "}}", tally);

    std::string manyKeys = "{\"format\":\"agate\"";
    for (int i = 0; i < 100000; ++i)
        manyKeys += ",\"k" + std::to_string (i) + "\":" + std::to_string (i);
    check (buffer, manyKeys + "}", tally);

    std::string manyZones = "{\"format\":\"agate\",\"groups\":[{\"zones\":[";
    for (int i = 0; i < 20000; ++i)
        manyZones += i == 0 ? "{}" : ",{}";
    check (buffer, manyZones + "]}]}", tally);

    check (buffer, "{\"format\":\"agate\",\"meta\":{\"name\":\"" + std::string (1000000, 'a') + "\"}}", tally);
    check (buffer, "{\"format\":\"agate\",\"globals\":{\"volume\":" + std::string (100000, '9') + "}}", tally);
    check (buffer, std::string ("{\"format\":\"agate\",\"meta\":{\"name\":\"\\ud800\\u0000\xf0\x9f\x98\"}}"), tally);

    // A stand-in and its replacement, over and over, behind 50,000 unknown keys of the same object.
    std::string alternating = "{\"format\":\"agate\",\"globals\":{";
    for (int i = 0; i < 50000; ++i)
        alternating += "\"k" + std::to_string (i) + "\":1,";
    for (int i = 0; i < 50000; ++i)
        alternating += "\"volume\":\"x\",\"volume\":-6,";
    check (buffer, alternating + "\"pan\":0}}", tally);

    CHECK (tally.unstable == 0);
    CHECK (tally.copies == 7);
    CHECK (tally.refused == 2);     // the nesting and the truncated UTF-8
}

