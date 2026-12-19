#include "formats/SoundFont.h"

#include "dsp/engine/InstrumentModel.h"
#include "formats/Fingerprint.h"
#include "formats/SoundFontReader.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <algorithm>
#include <array>
#include <bitset>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <map>
#include <set>
#include <tuple>

namespace agate::formats
{

namespace
{
    using Severity = ReportItem::Severity;
    using u8 = std::uint8_t;

    std::uint16_t le16 (const u8* p) noexcept { return (std::uint16_t) (p[0] | (p[1] << 8)); }
    std::int16_t le16s (const u8* p) noexcept { return (std::int16_t) le16 (p); }
    std::uint32_t le32 (const u8* p) noexcept { return (std::uint32_t) p[0] | ((std::uint32_t) p[1] << 8) | ((std::uint32_t) p[2] << 16) | ((std::uint32_t) p[3] << 24); }

    bool isId (const u8* p, const char* id) noexcept { return std::memcmp (p, id, 4) == 0; }

    juce::String fourCC (const u8* p)
    {
        juce::String s;
        for (int i = 0; i < 4; ++i)
            s << (p[i] >= 32 && p[i] < 127 ? juce::String::charToString ((juce::juce_wchar) p[i]) : juce::String ("?"));
        return s;
    }

    /** A fixed-length name field, up to its first NUL, read as Latin-1 (SF2 names are ASCII; anything else is the file's own). */
    juce::String latin1 (const u8* p, size_t n)
    {
        juce::String s;
        for (size_t i = 0; i < n && p[i] != 0; ++i)
            s << juce::String::charToString ((juce::juce_wchar) p[i]);
        return s.trimEnd();
    }

    //==============================================================================
    struct Phdr { juce::String name; int program = 0, bank = 0, bag = 0; };
    struct Bag { int gen = 0, mod = 0; };
    struct ModRec { std::uint16_t src = 0, dest = 0; std::int16_t amount = 0; std::uint16_t amtSrc = 0, trans = 0; };
    struct GenRec { std::uint16_t oper = 0, amount = 0; };
    struct InstRec { juce::String name; int bag = 0; };
    struct Shdr
    {
        juce::String name;
        std::uint32_t start = 0, end = 0, loopStart = 0, loopEnd = 0, rate = 0;
        int originalPitch = 60, correction = 0, link = 0, type = 1;
    };

    enum class Need { list, samples, all };

    struct Bank
    {
        int major = 0, minor = 0;
        juce::String name, engineer, copyright, comment;
        std::int64_t smplPos = -1, smplBytes = 0, sm24Pos = -1, sm24Bytes = 0;
        std::vector<Phdr> phdr;
        std::vector<Bag> pbag, ibag;
        std::vector<ModRec> pmod, imod;
        std::vector<GenRec> pgen, igen;
        std::vector<InstRec> inst;
        std::vector<Shdr> shdr;
        juce::StringArray unknownChunks;

        bool vorbis (const Shdr& s) const noexcept { return major >= 3 && (s.type & 0x10) != 0; }
    };

    juce::Result damaged (const juce::String& why) { return juce::Result::fail ("damaged SoundFont: " + why); }

    /** Calls f (id, body, size) for each sub-chunk of [p, p + n); false when one runs past the end. */
    template <typename F>
    bool forEachChunk (const u8* p, size_t n, F&& f)
    {
        size_t at = 0;
        while (n - at >= 8)
        {
            const auto size = (size_t) le32 (p + at + 4);
            if (size > n - at - 8)
                return false;
            f (p + at, p + at + 8, size);
            at += 8 + size + (size & 1);
            if (at > n)
                break;
        }
        return true;
    }

    template <typename Record, typename Parse>
    juce::Result records (const u8* body, size_t size, size_t recordSize, const char* id, std::vector<Record>& out, Parse&& parse)
    {
        if (size % recordSize != 0 || size == 0)
            return damaged (juce::String (id) + " is " + juce::String ((juce::int64) size) + " bytes, not a whole number of "
                            + juce::String ((int) recordSize) + "-byte records");
        out.clear();
        out.reserve (size / recordSize);
        for (size_t i = 0; i < size / recordSize; ++i)
            out.push_back (parse (body + i * recordSize));
        return juce::Result::ok();
    }

    juce::Result readPdta (const u8* p, size_t n, Bank& bank, Need need)
    {
        std::array<bool, 9> seen {};
        static constexpr const char* ids[] { "phdr", "pbag", "pmod", "pgen", "inst", "ibag", "imod", "igen", "shdr" };
        auto result = juce::Result::ok();

        const auto ok = forEachChunk (p, n, [&] (const u8* head, const u8* body, size_t size)
        {
            if (result.failed())
                return;

            int which = -1;
            for (int i = 0; i < 9; ++i)
                if (isId (head, ids[i]))
                    which = i;

            // A repeated chunk is ignored: the first one counts.
            if (which < 0 || seen[(size_t) which])
                return;
            seen[(size_t) which] = true;

            auto bag = [] (const u8* r) { return Bag { le16 (r), le16 (r + 2) }; };
            auto mod = [] (const u8* r) { return ModRec { le16 (r), le16 (r + 2), le16s (r + 4), le16 (r + 6), le16 (r + 8) }; };
            auto gen = [] (const u8* r) { return GenRec { le16 (r), le16 (r + 2) }; };

            const auto wanted = need == Need::all || (need == Need::list && which == 0) || (need == Need::samples && which == 8);
            if (! wanted)
                return;

            switch (which)
            {
                case 0: result = records (body, size, 38, ids[0], bank.phdr, [] (const u8* r) { return Phdr { latin1 (r, 20), le16 (r + 20), le16 (r + 22), le16 (r + 24) }; }); break;
                case 1: result = records (body, size, 4, ids[1], bank.pbag, bag); break;
                case 2: result = records (body, size, 10, ids[2], bank.pmod, mod); break;
                case 3: result = records (body, size, 4, ids[3], bank.pgen, gen); break;
                case 4: result = records (body, size, 22, ids[4], bank.inst, [] (const u8* r) { return InstRec { latin1 (r, 20), le16 (r + 20) }; }); break;
                case 5: result = records (body, size, 4, ids[5], bank.ibag, bag); break;
                case 6: result = records (body, size, 10, ids[6], bank.imod, mod); break;
                case 7: result = records (body, size, 4, ids[7], bank.igen, gen); break;
                case 8:
                    result = records (body, size, 46, ids[8], bank.shdr, [] (const u8* r)
                    {
                        Shdr s;
                        s.name = latin1 (r, 20);
                        s.start = le32 (r + 20);
                        s.end = le32 (r + 24);
                        s.loopStart = le32 (r + 28);
                        s.loopEnd = le32 (r + 32);
                        s.rate = le32 (r + 36);
                        s.originalPitch = r[40];
                        s.correction = (std::int8_t) r[41];
                        s.link = le16 (r + 42);
                        s.type = le16 (r + 44);
                        return s;
                    });
                    break;
                default: break;
            }
        });

        if (result.failed())
            return result;
        if (! ok)
            return damaged ("a chunk inside pdta runs past its end");

        if (need == Need::list)
            return seen[0] ? juce::Result::ok() : damaged ("no phdr chunk");
        if (need == Need::samples)
            return seen[8] ? juce::Result::ok() : damaged ("no shdr chunk");

        for (int i = 0; i < 9; ++i)
            if (! seen[(size_t) i])
                return damaged (juce::String ("no ") + ids[i] + " chunk");

        // Each list's index into the next must rise and end within it (the terminal records give the ends).
        auto rising = [] (const auto& list, auto field, size_t limit)
        {
            for (size_t i = 0; i < list.size(); ++i)
            {
                const auto v = (size_t) field (list[i]);
                if (v > limit || (i > 0 && v < (size_t) field (list[i - 1])))
                    return false;
            }
            return true;
        };

        if (! rising (bank.phdr, [] (const Phdr& r) { return r.bag; }, bank.pbag.size() - 1))
            return damaged ("preset bag indices out of order or range");
        if (! rising (bank.pbag, [] (const Bag& r) { return r.gen; }, bank.pgen.size()) || ! rising (bank.pbag, [] (const Bag& r) { return r.mod; }, bank.pmod.size()))
            return damaged ("preset generator or modulator indices out of order or range");
        if (! rising (bank.inst, [] (const InstRec& r) { return r.bag; }, bank.ibag.size() - 1))
            return damaged ("instrument bag indices out of order or range");
        if (! rising (bank.ibag, [] (const Bag& r) { return r.gen; }, bank.igen.size()) || ! rising (bank.ibag, [] (const Bag& r) { return r.mod; }, bank.imod.size()))
            return damaged ("instrument generator or modulator indices out of order or range");

        return juce::Result::ok();
    }

    void readInfo (const u8* p, size_t n, Bank& bank)
    {
        forEachChunk (p, n, [&] (const u8* head, const u8* body, size_t size)
        {
            if (isId (head, "ifil") && size >= 4)
            {
                bank.major = le16 (body);
                bank.minor = le16 (body + 2);
            }
            else if (isId (head, "INAM")) bank.name = latin1 (body, size);
            else if (isId (head, "IENG")) bank.engineer = latin1 (body, size);
            else if (isId (head, "ICOP")) bank.copyright = latin1 (body, size);
            else if (isId (head, "ICMT")) bank.comment = latin1 (body, size);
        });
    }

    /** Lists larger than this are not read for the INFO strings (they are a few hundred bytes in practice). */
    constexpr std::int64_t maxInfoBytes = 1 << 20;

    juce::Result readBank (juce::InputStream& in, Bank& bank, Need need)
    {
        const auto length = in.getTotalLength();
        u8 head[12] {};
        if (length < 12 || ! in.setPosition (0) || in.read (head, 12) != 12)
            return juce::Result::fail ("not a SoundFont: shorter than a RIFF header");
        if (! isId (head, "RIFF") || ! isId (head + 8, "sfbk"))
            return juce::Result::fail ("not a SoundFont: no RIFF sfbk header");

        // A RIFF size that claims more than the file holds is common enough to forgive: the file's end bounds the walk.
        const auto end = std::min<std::int64_t> (8 + (std::int64_t) le32 (head + 4), length);
        bool havePdta = false, haveSmpl = false;

        for (std::int64_t pos = 12; pos + 8 <= end;)
        {
            u8 chunk[12] {};
            if (! in.setPosition (pos) || in.read (chunk, 8) != 8)
                return damaged ("unreadable at byte " + juce::String (pos));

            const auto size = (std::int64_t) le32 (chunk + 4);
            const auto body = pos + 8;
            if (size > end - body)
                return damaged ("chunk " + fourCC (chunk) + " at byte " + juce::String (pos) + " runs past the end of the file");

            if (isId (chunk, "LIST") && size >= 4)
            {
                if (in.read (chunk + 8, 4) != 4)
                    return damaged ("unreadable LIST at byte " + juce::String (pos));

                const auto listBody = body + 4;
                const auto listSize = size - 4;

                if (isId (chunk + 8, "INFO") && listSize <= maxInfoBytes)
                {
                    juce::MemoryBlock block;
                    if (in.readIntoMemoryBlock (block, (std::ptrdiff_t) listSize) != (size_t) listSize)
                        return damaged ("unreadable INFO list");
                    readInfo (static_cast<const u8*> (block.getData()), block.getSize(), bank);
                }
                else if (isId (chunk + 8, "pdta"))
                {
                    juce::MemoryBlock block;
                    if (in.readIntoMemoryBlock (block, (std::ptrdiff_t) listSize) != (size_t) listSize)
                        return damaged ("unreadable pdta list");
                    const auto result = readPdta (static_cast<const u8*> (block.getData()), block.getSize(), bank, need);
                    if (result.failed())
                        return result;
                    havePdta = true;
                }
                else if (isId (chunk + 8, "sdta"))
                {
                    // Only the sub-chunks' headers: the sample data is read where a voice needs it.
                    for (auto at = listBody; at + 8 <= listBody + listSize;)
                    {
                        u8 sub[8] {};
                        if (! in.setPosition (at) || in.read (sub, 8) != 8)
                            return damaged ("unreadable sdta");
                        const auto subSize = (std::int64_t) le32 (sub + 4);
                        if (subSize > listBody + listSize - at - 8)
                            return damaged ("chunk " + fourCC (sub) + " runs past the end of sdta");

                        if (isId (sub, "smpl") && ! haveSmpl)
                        {
                            bank.smplPos = at + 8;
                            bank.smplBytes = subSize;
                            haveSmpl = true;
                        }
                        else if (isId (sub, "sm24") && bank.sm24Pos < 0)
                        {
                            bank.sm24Pos = at + 8;
                            bank.sm24Bytes = subSize;
                        }
                        at += 8 + subSize + (subSize & 1);
                    }
                }
                else if (! isId (chunk + 8, "INFO"))
                {
                    bank.unknownChunks.addIfNotAlreadyThere ("LIST " + fourCC (chunk + 8));
                }
            }
            else
            {
                bank.unknownChunks.addIfNotAlreadyThere (fourCC (chunk));
            }

            pos = body + size + (size & 1);
        }

        if (! havePdta)
            return damaged ("no pdta list");
        if (need != Need::list && ! haveSmpl)
            return damaged ("no smpl chunk");

        // sm24 holds one byte per smpl frame, read only from version 2.04 (§6.2); otherwise it is ignored.
        if (bank.sm24Pos >= 0 && (bank.major < 2 || (bank.major == 2 && bank.minor < 4) || bank.major >= 3 || bank.sm24Bytes < bank.smplBytes / 2))
            bank.sm24Pos = -1;

        return juce::Result::ok();
    }

    //==============================================================================
    /** Report items grouped by (code, what), counted (NOTES.md, Import). */
    class Reporter
    {
    public:
        explicit Reporter (LoadReport& r) : report (r) {}

        void add (Severity severity, const juce::String& code, const juce::String& what, const juce::String& where, const juce::String& message)
        {
            const auto key = code + "\n" + what;
            if (const auto it = index.find (key); it != index.end())
            {
                ++report.items[it->second].count;
                return;
            }
            index[key] = report.items.size();
            report.items.push_back ({ severity, code, what, where, 1, message });
        }

    private:
        LoadReport& report;
        std::map<juce::String, size_t> index;
    };

    //==============================================================================
    constexpr int numGens = 61;

    enum Gen
    {
        startAddrsOffset = 0, endAddrsOffset = 1, startloopAddrsOffset = 2, endloopAddrsOffset = 3, startAddrsCoarseOffset = 4,
        modLfoToPitch = 5, vibLfoToPitch = 6, modEnvToPitch = 7, initialFilterFc = 8, initialFilterQ = 9, modLfoToFilterFc = 10,
        modEnvToFilterFc = 11, endAddrsCoarseOffset = 12, modLfoToVolume = 13, chorusEffectsSend = 15, reverbEffectsSend = 16,
        pan = 17, delayModLFO = 21, freqModLFO = 22, delayVibLFO = 23, freqVibLFO = 24, delayModEnv = 25, attackModEnv = 26,
        holdModEnv = 27, decayModEnv = 28, sustainModEnv = 29, releaseModEnv = 30, keynumToModEnvHold = 31, keynumToModEnvDecay = 32,
        delayVolEnv = 33, attackVolEnv = 34, holdVolEnv = 35, decayVolEnv = 36, sustainVolEnv = 37, releaseVolEnv = 38,
        keynumToVolEnvHold = 39, keynumToVolEnvDecay = 40, instrument = 41, keyRange = 43, velRange = 44,
        startloopAddrsCoarseOffset = 45, keynum = 46, velocity = 47, initialAttenuation = 48, endloopAddrsCoarseOffset = 50,
        coarseTune = 51, fineTune = 52, sampleID = 53, sampleModes = 54, scaleTuning = 56, exclusiveClass = 57, overridingRootKey = 58
    };

    struct GenInfo
    {
        const char* name;
        int def, lo, hi;
        bool presetLevel;                   // legal in a preset zone (§8.5)
    };

    // §8.1.2 and §8.1.3: names, defaults and ranges; unused and reserved numbers have no name.
    constexpr std::array<GenInfo, numGens> gens { {
        { "startAddrsOffset", 0, -32768, 32767, false },
        { "endAddrsOffset", 0, -32768, 32767, false },
        { "startloopAddrsOffset", 0, -32768, 32767, false },
        { "endloopAddrsOffset", 0, -32768, 32767, false },
        { "startAddrsCoarseOffset", 0, -32768, 32767, false },
        { "modLfoToPitch", 0, -12000, 12000, true },
        { "vibLfoToPitch", 0, -12000, 12000, true },
        { "modEnvToPitch", 0, -12000, 12000, true },
        { "initialFilterFc", 13500, 1500, 13500, true },
        { "initialFilterQ", 0, 0, 960, true },
        { "modLfoToFilterFc", 0, -12000, 12000, true },
        { "modEnvToFilterFc", 0, -12000, 12000, true },
        { "endAddrsCoarseOffset", 0, -32768, 32767, false },
        { "modLfoToVolume", 0, -960, 960, true },
        { "unused1", 0, -32768, 32767, false },
        { "chorusEffectsSend", 0, 0, 1000, true },
        { "reverbEffectsSend", 0, 0, 1000, true },
        { "pan", 0, -500, 500, true },
        { "unused2", 0, -32768, 32767, false },
        { "unused3", 0, -32768, 32767, false },
        { "unused4", 0, -32768, 32767, false },
        { "delayModLFO", -12000, -12000, 5000, true },
        { "freqModLFO", 0, -16000, 4500, true },
        { "delayVibLFO", -12000, -12000, 5000, true },
        { "freqVibLFO", 0, -16000, 4500, true },
        { "delayModEnv", -12000, -12000, 5000, true },
        { "attackModEnv", -12000, -12000, 8000, true },
        { "holdModEnv", -12000, -12000, 5000, true },
        { "decayModEnv", -12000, -12000, 8000, true },
        { "sustainModEnv", 0, 0, 1000, true },
        { "releaseModEnv", -12000, -12000, 8000, true },
        { "keynumToModEnvHold", 0, -1200, 1200, true },
        { "keynumToModEnvDecay", 0, -1200, 1200, true },
        { "delayVolEnv", -12000, -12000, 5000, true },
        { "attackVolEnv", -12000, -12000, 8000, true },
        { "holdVolEnv", -12000, -12000, 5000, true },
        { "decayVolEnv", -12000, -12000, 8000, true },
        { "sustainVolEnv", 0, 0, 1440, true },
        { "releaseVolEnv", -12000, -12000, 8000, true },
        { "keynumToVolEnvHold", 0, -1200, 1200, true },
        { "keynumToVolEnvDecay", 0, -1200, 1200, true },
        { "instrument", 0, 0, 65535, true },
        { "reserved1", 0, -32768, 32767, false },
        { "keyRange", 0, 0, 0, true },
        { "velRange", 0, 0, 0, true },
        { "startloopAddrsCoarseOffset", 0, -32768, 32767, false },
        { "keynum", -1, -1, 127, false },
        { "velocity", -1, -1, 127, false },
        { "initialAttenuation", 0, 0, 1440, true },
        { "reserved2", 0, -32768, 32767, false },
        { "endloopAddrsCoarseOffset", 0, -32768, 32767, false },
        { "coarseTune", 0, -120, 120, true },
        { "fineTune", 0, -99, 99, true },
        { "sampleID", 0, 0, 65535, false },
        { "sampleModes", 0, 0, 3, false },
        { "reserved3", 0, -32768, 32767, false },
        { "scaleTuning", 100, 0, 1200, true },
        { "exclusiveClass", 0, 0, 127, false },
        { "overridingRootKey", -1, -1, 127, false },
        { "unused5", 0, -32768, 32767, false },
        { "endOper", 0, -32768, 32767, false },
    } };

    bool isUnusedGen (int g) noexcept { return g == 14 || (g >= 18 && g <= 20) || g == 42 || g == 49 || g == 55 || g == 59 || g == 60; }

    juce::String genName (int g) { return g >= 0 && g < numGens ? juce::String (gens[(size_t) g].name) : "generator " + juce::String (g); }

    /** The generators one zone sets, raw: ranges as lo | hi << 8, others as signed (unsigned for instrument and sampleID). */
    struct GenSet
    {
        std::array<int, numGens> v {};
        std::bitset<numGens> has;

        void set (int g, int value) { v[(size_t) g] = value; has.set ((size_t) g); }
        bool contains (int g) const { return has.test ((size_t) g); }
        int get (int g) const { return v[(size_t) g]; }
    };

    struct Mod
    {
        std::uint16_t src = 0, dest = 0, amtSrc = 0, trans = 0;
        int amount = 0;

        bool sameAs (const Mod& o) const noexcept { return src == o.src && dest == o.dest && amtSrc == o.amtSrc && trans == o.trans; }
    };

    struct ZoneDef
    {
        GenSet gens;
        std::vector<Mod> mods;
        int bag = 0;
    };

    /** A preset's or an instrument's zones: the global zone (if any) and the local ones. */
    struct ZoneList
    {
        std::optional<ZoneDef> global;
        std::vector<ZoneDef> local;
        int ignored = 0;
    };

    ZoneList zonesOf (const std::vector<Bag>& bags, const std::vector<GenRec>& genRecs, const std::vector<ModRec>& modRecs,
                      int firstBag, int endBag, int terminal)
    {
        ZoneList list;
        for (int b = firstBag; b < endBag; ++b)
        {
            ZoneDef z;
            z.bag = b;
            const auto& bag = bags[(size_t) b];
            const auto& next = bags[(size_t) b + 1];
            bool terminated = false;

            for (int g = bag.gen; g < next.gen && g < (int) genRecs.size(); ++g)
            {
                const auto oper = (int) genRecs[(size_t) g].oper;
                const auto raw = genRecs[(size_t) g].amount;
                if (oper >= numGens)
                    continue;

                // Generators after the terminal one are ignored (§7.5, §7.9).
                if (terminated)
                    break;

                const auto value = oper == keyRange || oper == velRange || oper == instrument || oper == sampleID ? (int) raw : (int) (std::int16_t) raw;
                z.gens.set (oper, value);
                terminated = oper == terminal;
            }

            for (int m = bag.mod; m < next.mod && m < (int) modRecs.size(); ++m)
            {
                const auto& r = modRecs[(size_t) m];
                Mod mod { r.src, r.dest, r.amtSrc, r.trans, r.amount };
                // A later identical modulator replaces the earlier one (§7.4).
                auto same = std::find_if (z.mods.begin(), z.mods.end(), [&] (const Mod& o) { return o.sameAs (mod); });
                if (same != z.mods.end())
                    *same = mod;
                else
                    z.mods.push_back (mod);
            }

            if (terminated)
                list.local.push_back (std::move (z));
            else if (b == firstBag)
                list.global = std::move (z);
            else
                ++list.ignored;
        }
        return list;
    }

    //==============================================================================
    double timecents (int tc) noexcept { return tc <= -32768 ? 0.0 : std::exp2 ((double) tc / 1200.0); }
    double absCentsToHz (int c) noexcept { return 8.176 * std::exp2 ((double) c / 1200.0); }
    double semitoneOfHz (double hz) noexcept { return 69.0 + 12.0 * std::log2 (hz / 440.0); }

    // §8.4: the default modulators. A file's modulator with the same identity replaces one.
    constexpr Mod defaultVelToAtten { 0x0502, initialAttenuation, 0, 0, 960 };
    constexpr Mod defaultPressureToVib { 0x000D, vibLfoToPitch, 0, 0, 50 };
    constexpr Mod defaultModWheelToVib { 0x0081, vibLfoToPitch, 0, 0, 50 };
    constexpr std::array<Mod, 6> engineCovered { {
        { 0x0587, initialAttenuation, 0, 0, 960 },  // CC 7: the engine's volume CCs
        { 0x028A, pan, 0, 0, 1000 },                // CC 10
        { 0x058B, initialAttenuation, 0, 0, 960 },  // CC 11
        { 0x00DB, reverbEffectsSend, 0, 0, 200 },   // CC 91: no sends
        { 0x00DD, chorusEffectsSend, 0, 0, 200 },   // CC 93
        { 0x020E, fineTune, 0x0010, 0, 12700 },     // pitch wheel × sensitivity: the engine's bend range
    } };

    /**
        The defaults Agate applies. The velocity-to-cutoff default (§8.4.2) is left out: FluidSynth 2.3.4
        does not apply it (measured, NOTES.md, SF2 and SF3), and banks tuned on it expect none.
    */
    std::vector<Mod> defaultMods()
    {
        std::vector<Mod> m { defaultVelToAtten, defaultPressureToVib, defaultModWheelToVib };
        m.insert (m.end(), engineCovered.begin(), engineCovered.end());
        return m;
    }

    /**
        The default velocity-to-cutoff modulator's identity: 2.01 gives it a switch as amount source,
        2.04 none; banks written for either replace it (FluidR3 with amount 0), so a modulator from
        velocity (linear, negative) to the cutoff matches whatever its amount source.
    */
    bool isVelToFilter (const Mod& m) noexcept { return m.src == 0x0102 && m.dest == initialFilterFc && m.trans == 0; }

    bool identical (const Mod& a, const Mod& b) noexcept { return a.sameAs (b) || (isVelToFilter (a) && isVelToFilter (b)); }

    /** Instrument level replaces by identity; preset level adds to the instrument's modulator of the same identity (§9.5). */
    void overlay (std::vector<Mod>& into, const std::vector<Mod>& from, bool add)
    {
        for (const auto& m : from)
        {
            auto it = std::find_if (into.begin(), into.end(), [&] (const Mod& o) { return identical (o, m); });
            if (it == into.end())
                into.push_back (m);
            else if (add)
                it->amount += m.amount;
            else
                *it = m;
        }
    }

    //==============================================================================
    struct SourceInfo
    {
        engine::ModSource source = engine::ModSource::none;
        int number = 0;
        bool agateBipolar = false;
        juce::String name;
        bool ok = false;
    };

    SourceInfo decodeSource (std::uint16_t op)
    {
        SourceInfo s;
        const auto index = op & 0x7f;
        if ((op & 0x80) != 0)
        {
            s.name = "CC " + juce::String (index);
            // §8.2.1: these controller numbers are illegal as sources.
            if (index == 0 || index == 6 || (index >= 32 && index <= 63) || (index >= 98 && index <= 101) || index >= 120)
                return s;
            s.source = index == 1 ? engine::ModSource::modWheel : engine::ModSource::cc;
            s.number = index == 1 ? 0 : index;
            s.ok = true;
            return s;
        }

        switch (index)
        {
            case 0: s.name = "none"; s.source = engine::ModSource::constant; s.ok = true; break;
            case 2: s.name = "velocity"; s.source = engine::ModSource::velocity; s.ok = true; break;
            case 3: s.name = "key"; s.source = engine::ModSource::key; s.agateBipolar = true; s.ok = true; break;
            case 10: s.name = "poly pressure"; s.source = engine::ModSource::notePressure; s.ok = true; break;
            case 13: s.name = "channel pressure"; s.source = engine::ModSource::aftertouch; s.ok = true; break;
            case 14: s.name = "pitch wheel"; s.source = engine::ModSource::bend; s.agateBipolar = true; s.ok = true; break;
            case 16: s.name = "pitch wheel sensitivity"; break;
            case 127: s.name = "link"; break;
            default: s.name = "source " + juce::String (index); break;
        }
        return s;
    }

    /** The SF2 transform of a normalised source value (§8.2.1, §9.5: concave = −20/96·log10 ((1 − x)²)). */
    double transform (std::uint16_t op, double x)
    {
        if ((op & 0x0100) != 0)
            x = 1.0 - x;

        double y = x;
        switch ((op >> 10) & 0x3f)
        {
            case 1: y = x >= 1.0 ? 1.0 : std::min (1.0, -(40.0 / 96.0) * std::log10 (1.0 - x)); break;
            case 2: y = x <= 0.0 ? 0.0 : 1.0 - std::min (1.0, -(40.0 / 96.0) * std::log10 (x)); break;
            case 3: y = x >= 0.5 ? 1.0 : 0.0; break;
            default: break;
        }
        return (op & 0x0200) != 0 ? 2.0 * y - 1.0 : y;
    }

    bool isLinearUnipolarPositive (std::uint16_t op) noexcept { return (op & 0xFF00) == 0; }

    /** The source's curve as breakpoints on Agate's scale (0…127 unipolar, −1…+1 for key and bend). */
    engine::Breakpoints curvePoints (std::uint16_t op, const SourceInfo& s)
    {
        engine::Breakpoints points;
        if (s.source == engine::ModSource::constant)
            return points;

        const auto type = (op >> 10) & 0x3f;
        // A switch needs its step on both sides; the others are smooth enough at 33 points.
        const auto n = type == 3 ? 128 : 33;
        for (int i = 0; i < n; ++i)
        {
            const auto u = (double) i / (double) (n - 1);
            double x, sf2;
            if (s.agateBipolar)
            {
                x = -1.0 + 2.0 * u;
                sf2 = s.source == engine::ModSource::key ? std::clamp ((60.0 + 60.0 * x) / 127.0, 0.0, 1.0) : (x + 1.0) * 0.5;
            }
            else
            {
                x = 127.0 * u;
                sf2 = u;
            }
            points.emplace_back ((float) x, (float) std::clamp (transform (op, sf2), -1.0, 1.0));
        }
        return points;
    }

    //==============================================================================
    /** A slot a zone wants: its identity and its amounts (NOTES.md, SF2, Modulators). */
    struct SlotWant
    {
        engine::ModSource source = engine::ModSource::none;
        int number = 0;
        bool invert = false;
        engine::Breakpoints points;
        engine::ModSource via = engine::ModSource::none;
        int viaNumber = 0;
        bool invertVia = false;
        engine::ModTarget target = engine::ModTarget::none;
        float amount = 0.0f, amountAtViaMin = 0.0f;

        juce::String key() const
        {
            juce::String k;
            k << (int) source << ":" << number << ":" << (int) invert << ":" << (int) via << ":" << viaNumber << ":" << (int) invertVia << ":" << (int) target << ":";
            for (const auto& p : points)
                k << p.first << "," << p.second << ";";
            return k;
        }
    };

    struct ZoneCalc
    {
        engine::Zone zone;
        int presetZone = 0;
        juce::String groupName;
        int exclusiveClass = 0;
        juce::String where;

        double ampDelay = 0, ampAttack = 0, ampHold = 0, ampDecay = 0, ampSustain = 1, ampRelease = 0;
        std::optional<double> decayCurve;   // none when the decay is a no-op (sustain at full level)
        double modDelay = 0, modAttack = 0, modHold = 0, modDecay = 0, modSustain = 0, modRelease = 0;
        double tailDelay = 0, tailAttack = 0;  // ENV 3 carrying a decay below −60 dB (mapEnvelopes)
        double lfo1Delay = 0, lfo1Rate = 0, lfo2Delay = 0, lfo2Rate = 0;
        bool filterActive = false;
        double cutoff = 0;                  // st on the MIDI scale
        double resonance = 0;
        float velocityAttenuation = 960.0f; // the velocity-to-attenuation modulator's amount, cB
        std::vector<SlotWant> slots;
    };

    template <typename T>
    T modeOf (const std::vector<T>& values, T fallback)
    {
        if (values.empty())
            return fallback;
        std::map<T, int> counts;
        for (const auto& v : values)
            ++counts[v];
        auto best = values.front();
        auto bestCount = 0;
        for (const auto& v : values)
            if (counts[v] > bestCount)
            {
                best = v;
                bestCount = counts[v];
            }
        return best;
    }

    /** Rounded so values a file wrote alike compare alike after the unit conversions. */
    double quantise (double x, double step) noexcept { return std::round (x / step) * step; }

    //==============================================================================
    class Importer
    {
    public:
        Importer (const Bank& b, const juce::File& f, const engine::Fingerprint& fp, juce::InputStream* data, LoadReport& r)
            : bank (b), file (f), fingerprint (fp), stream (data), report (r), out (r)
        {
        }

        juce::Result run (int presetIndex, engine::Instrument& result)
        {
            if (presetIndex < 0 || presetIndex + 1 >= (int) bank.phdr.size())
                return juce::Result::fail ("no preset " + juce::String (presetIndex) + " in this SoundFont");

            random.setSeed ((juce::int64) (fingerprint.xxh64 ^ ((std::uint64_t) (presetIndex + 1) * (std::uint64_t) 0x9E3779B97F4A7C15ull)));

            for (const auto& c : bank.unknownChunks)
                out.add (Severity::info, "unknownChunk", c, file.getFileName(), "chunk skipped");

            const auto& preset = bank.phdr[(size_t) presetIndex];
            const auto presetZones = zonesOf (bank.pbag, bank.pgen, bank.pmod, preset.bag, bank.phdr[(size_t) presetIndex + 1].bag, instrument);

            if (presetZones.ignored > 0)
                for (int i = 0; i < presetZones.ignored; ++i)
                    out.add (Severity::info, "ignoredZone", "preset zone", preset.name, "a preset zone after the first without an instrument is ignored (§7.3)");

            static const ZoneDef none {};
            const auto& presetGlobal = presetZones.global.has_value() ? *presetZones.global : none;

            for (size_t pz = 0; pz < presetZones.local.size(); ++pz)
                addPresetZone (preset, (int) pz, presetGlobal, presetZones.local[pz]);

            result = assemble (preset);
            return juce::Result::ok();
        }

    private:
        const Bank& bank;
        juce::File file;
        engine::Fingerprint fingerprint;
        juce::InputStream* stream;
        LoadReport& report;
        Reporter out;
        juce::Random random;
        std::vector<ZoneCalc> zones;
        std::map<std::pair<int, int>, juce::String> sampleIds;
        std::vector<engine::SampleRef> samples;
        std::map<int, std::int64_t> vorbisFrames;

        //==============================================================================
        void reportPresetLevel (const GenSet& g, const juce::String& where)
        {
            for (int i = 0; i < numGens; ++i)
                if (g.contains (i) && ! gens[(size_t) i].presetLevel && ! isUnusedGen (i))
                    out.add (Severity::info, "ignoredAtPresetLevel", genName (i), where, "not allowed in a preset zone (§8.5), ignored");
        }

        void addPresetZone (const Phdr& preset, int pz, const ZoneDef& presetGlobal, const ZoneDef& presetLocal)
        {
            const auto where = preset.name + ", preset zone " + juce::String (pz + 1);
            reportPresetLevel (presetGlobal.gens, where);
            reportPresetLevel (presetLocal.gens, where);

            const auto instIndex = presetLocal.gens.get (instrument);
            if (instIndex < 0 || instIndex + 1 >= (int) bank.inst.size())
            {
                out.add (Severity::error, "badReference", "instrument", where, "instrument index out of range; preset zone dropped");
                return;
            }

            const auto& inst = bank.inst[(size_t) instIndex];
            const auto instZones = zonesOf (bank.ibag, bank.igen, bank.imod, inst.bag, bank.inst[(size_t) instIndex + 1].bag, sampleID);
            for (int i = 0; i < instZones.ignored; ++i)
                out.add (Severity::info, "ignoredZone", "instrument zone", inst.name, "an instrument zone after the first without a sample is ignored (§7.9)");

            static const ZoneDef none {};
            const auto& instGlobal = instZones.global.has_value() ? *instZones.global : none;

            // Preset values: the local zone replaces the global one, generator by generator.
            GenSet presetValues;
            for (int g = 0; g < numGens; ++g)
            {
                if (presetLocal.gens.contains (g))
                    presetValues.set (g, presetLocal.gens.get (g));
                else if (presetGlobal.gens.contains (g))
                    presetValues.set (g, presetGlobal.gens.get (g));
            }

            std::vector<Mod> presetMods = presetGlobal.mods;
            overlay (presetMods, presetLocal.mods, false);

            std::vector<std::pair<GenSet, std::vector<Mod>>> composed;
            std::vector<int> instZoneNumbers;
            for (size_t iz = 0; iz < instZones.local.size(); ++iz)
            {
                const auto& local = instZones.local[iz];
                GenSet v;
                for (int g = 0; g < numGens; ++g)
                    v.set (g, gens[(size_t) g].def);
                v.has.reset();
                for (int g = 0; g < numGens; ++g)
                {
                    if (local.gens.contains (g))
                        v.set (g, local.gens.get (g));
                    else if (instGlobal.gens.contains (g))
                        v.set (g, instGlobal.gens.get (g));
                }

                // Ranges intersect (§9.4); a zone outside the preset zone's ranges never sounds.
                auto range = [&] (int g, const GenSet& instSet, int& lo, int& hi)
                {
                    lo = 0;
                    hi = 127;
                    if (instSet.contains (g))
                    {
                        lo = instSet.get (g) & 0xff;
                        hi = (instSet.get (g) >> 8) & 0xff;
                    }
                    if (presetValues.contains (g))
                    {
                        lo = std::max (lo, presetValues.get (g) & 0xff);
                        hi = std::min (hi, (presetValues.get (g) >> 8) & 0xff);
                    }
                    lo = std::clamp (lo, 0, 127);
                    hi = std::clamp (hi, 0, 127);
                };

                int keyLo, keyHi, velLo, velHi;
                range (keyRange, v, keyLo, keyHi);
                range (velRange, v, velLo, velHi);

                if (keyLo > keyHi || velLo > velHi || velHi < 1)
                {
                    out.add (Severity::info, "emptyZone", "keyRange, velRange", where, "instrument zone outside the preset zone's ranges, dropped");
                    continue;
                }

                GenSet total;
                for (int g = 0; g < numGens; ++g)
                {
                    auto value = v.get (g);
                    if (g != keyRange && g != velRange && g != instrument && g != sampleID && gens[(size_t) g].presetLevel && presetValues.contains (g))
                        value += presetValues.get (g);
                    if (g != keyRange && g != velRange && g != instrument && g != sampleID && ! (g >= 0 && g <= 4) && g != 12 && g != 45 && g != 50)
                    {
                        const auto clamped = std::clamp (value, gens[(size_t) g].lo, gens[(size_t) g].hi);
                        if (clamped != value && (v.contains (g) || presetValues.contains (g)))
                            out.add (Severity::approximated, "outOfRange", genName (g), where,
                                     "a value outside the generator's range (the preset's and the instrument's sum) clamped to it (§8.1.3)");
                        value = clamped;
                    }
                    total.set (g, value);
                }
                total.v[keyRange] = keyLo | (keyHi << 8);
                total.v[velRange] = std::max (1, velLo) | (velHi << 8);

                // Generators the instrument zone or its global zone set, for the report.
                total.has = v.has | presetValues.has;

                auto mods = defaultMods();
                overlay (mods, instGlobal.mods, false);
                overlay (mods, local.mods, false);
                overlay (mods, presetMods, true);

                composed.push_back ({ total, std::move (mods) });
                instZoneNumbers.push_back ((int) iz + 1);
            }

            // A left/right pair in one instrument with the same ranges plays as one stereo zone (§7.10).
            std::vector<bool> used (composed.size(), false);
            for (size_t i = 0; i < composed.size(); ++i)
            {
                if (used[i])
                    continue;
                used[i] = true;

                const auto zoneWhere = inst.name + ", zone " + juce::String (instZoneNumbers[i]) + " (" + where + ")";
                const auto& [g, mods] = composed[i];
                const auto sample = g.get (sampleID);
                if (sample < 0 || sample + 1 >= (int) bank.shdr.size())
                {
                    out.add (Severity::error, "badReference", "sampleID", zoneWhere, "sample index out of range; zone dropped");
                    continue;
                }

                const auto& s = bank.shdr[(size_t) sample];
                const auto side = s.type & 0x0f;
                const GenSet* partner = nullptr;
                int pair = -1;

                if (side == 2 || side == 4)
                {
                    for (size_t j = i + 1; j < composed.size(); ++j)
                    {
                        const auto& other = composed[j].first;
                        const auto otherSample = other.get (sampleID);
                        if (used[j] || otherSample != s.link || otherSample < 0 || otherSample + 1 >= (int) bank.shdr.size())
                            continue;
                        const auto otherSide = bank.shdr[(size_t) otherSample].type & 0x0f;
                        if (otherSide == side || (otherSide != 2 && otherSide != 4))
                            continue;
                        if (other.get (keyRange) != g.get (keyRange) || other.get (velRange) != g.get (velRange))
                            continue;

                        used[j] = true;
                        pair = otherSample;
                        partner = &other;
                        break;
                    }

                    if (pair < 0)
                        out.add (Severity::approximated, "stereoSplit", "sfSampleType", zoneWhere, "one side of a stereo pair without its partner plays as a mono zone");
                }

                // The container's index is the left side, its pair the right; the right side's generators set the pitch (§7.10).
                auto leftIndex = sample, rightIndex = pair;
                const GenSet* leftGens = &g;
                const GenSet* rightGens = partner;
                if (partner != nullptr && side == 2)
                {
                    std::swap (leftIndex, rightIndex);
                    std::swap (leftGens, rightGens);
                }

                auto zonePan = (float) g.get (pan) / 500.0f;
                if (partner != nullptr)
                {
                    const auto& ls = bank.shdr[(size_t) leftIndex];
                    const auto& rs = bank.shdr[(size_t) rightIndex];
                    auto pitchOf = [] (const GenSet& gs, const Shdr& sh)
                    {
                        return std::make_tuple (gs.get (overridingRootKey) >= 0 ? gs.get (overridingRootKey) : (int) sh.originalPitch,
                                                gs.get (coarseTune), gs.get (fineTune) + sh.correction, gs.get (scaleTuning), sh.rate);
                    };
                    if (pitchOf (*leftGens, ls) != pitchOf (*rightGens, rs))
                        out.add (Severity::approximated, "stereoPitch", "sfSampleType", zoneWhere,
                                 "the two sides of a stereo pair are tuned differently; both play at the right side's pitch");

                    const auto leftPan = leftGens->get (pan), rightPan = rightGens->get (pan);
                    zonePan = (float) (leftPan + rightPan) / 1000.0f;
                    if (! (leftPan == -500 && rightPan == 500))
                        out.add (Severity::approximated, "stereoPan", "pan", zoneWhere, "a stereo pair not panned hard left and right plays as one stereo zone at the mean pan");
                }

                addZone (*leftGens, rightGens != nullptr ? *rightGens : *leftGens, mods, leftIndex, rightIndex, zonePan, pz, inst.name, zoneWhere);
            }
        }

        //==============================================================================
        /** The sample's length in frames (SF3: decoded, read from the Ogg stream's header); −1 unknown. */
        std::int64_t sampleFrames (int index)
        {
            const auto& s = bank.shdr[(size_t) index];
            if (! bank.vorbis (s))
                return (std::int64_t) s.end - (std::int64_t) s.start;

            if (const auto it = vorbisFrames.find (index); it != vorbisFrames.end())
                return it->second;

            std::int64_t frames = -1;
            juce::MemoryBlock block;
            if (stream != nullptr && stream->setPosition (bank.smplPos + s.start)
                && stream->readIntoMemoryBlock (block, (std::ptrdiff_t) (s.end - s.start)) == (size_t) (s.end - s.start))
            {
                juce::OggVorbisAudioFormat ogg;
                std::unique_ptr<juce::AudioFormatReader> reader (ogg.createReaderFor (new juce::MemoryInputStream (block, false), true));
                if (reader != nullptr)
                    frames = reader->lengthInSamples;
            }
            vorbisFrames[index] = frames;
            return frames;
        }

        bool sampleIsSound (int index, const juce::String& where)
        {
            const auto& s = bank.shdr[(size_t) index];
            if ((s.type & 0x8000) != 0)
            {
                out.add (Severity::unsupported, "romSample", "sfSampleType", where, "ROM samples are not in the file; zone dropped");
                return false;
            }

            const auto limit = bank.vorbis (s) ? bank.smplBytes : bank.smplBytes / 2;
            if (s.start >= s.end || (std::int64_t) s.end > limit || s.rate < 1 || s.rate > 1000000)
            {
                out.add (Severity::error, "badSample", "shdr", where, "sample header out of bounds; zone dropped");
                return false;
            }
            return true;
        }

        juce::String sampleIdFor (int left, int right)
        {
            if (const auto it = sampleIds.find ({ left, right }); it != sampleIds.end())
                return it->second;

            std::set<juce::String> taken;
            for (const auto& s : samples)
                taken.insert (s.id);

            engine::SampleRef ref;
            ref.id = engine::drawId (engine::IdKind::sample, random, [&] (const juce::String& id) { return taken.count (id) > 0; });
            ref.name = bank.shdr[(size_t) left].name;
            ref.absolutePath = file.getFullPathName();
            ref.fingerprint = fingerprint;
            ref.container.type = engine::SampleContainer::Type::sf2;
            ref.container.index = left;
            ref.container.pair = right;
            ref.container.sampleName = bank.shdr[(size_t) left].name;

            const auto& s = bank.shdr[(size_t) left];
            if (! bank.vorbis (s))
            {
                engine::SampleInfo info;
                info.frames = (std::int64_t) s.end - (std::int64_t) s.start;
                if (right >= 0)
                    info.frames = std::min<std::int64_t> (info.frames, (std::int64_t) bank.shdr[(size_t) right].end - (std::int64_t) bank.shdr[(size_t) right].start);
                info.rate = (double) s.rate;
                info.channels = right >= 0 ? 2 : 1;
                info.bits = bank.sm24Pos >= 0 ? 24 : 16;
                info.format = "sf2";
                ref.info = info;
            }

            samples.push_back (ref);
            sampleIds[{ left, right }] = ref.id;
            return ref.id;
        }

        //==============================================================================
        void addZone (const GenSet& g, const GenSet& pitchGens, const std::vector<Mod>& mods, int left, int right, float zonePan, int pz,
                      const juce::String& instName, const juce::String& where)
        {
            if (! sampleIsSound (left, where) || (right >= 0 && ! sampleIsSound (right, where)))
                return;

            const auto& s = bank.shdr[(size_t) left];
            ZoneCalc c;
            c.presetZone = pz;
            c.groupName = instName;
            c.where = where;
            auto& z = c.zone;
            z.name = s.name;
            z.sampleId = sampleIdFor (left, right);

            z.keyLo = g.get (keyRange) & 0xff;
            z.keyHi = (g.get (keyRange) >> 8) & 0xff;
            z.velLo = g.get (velRange) & 0xff;
            z.velHi = (g.get (velRange) >> 8) & 0xff;

            for (int i = 0; i < numGens; ++i)
                if (g.has.test ((size_t) i))
                {
                    if (i == chorusEffectsSend || i == reverbEffectsSend)
                        out.add (Severity::info, "ignoredGenerator", genName (i), where, "Agate has no effect sends");
                    else if (isUnusedGen (i))
                        out.add (Severity::info, "ignoredGenerator", genName (i), where, "unused or reserved generator (§8.1)");
                }

            mapPitch (c, pitchGens, bank.shdr[(size_t) (right >= 0 ? right : left)], where);
            if (! mapPositions (c, g, left, where))
                return;

            const auto attenuation = g.get (initialAttenuation);
            z.levelDb = (float) (-(double) attenuation * attenuationScale / 10.0);
            z.pan = zonePan;

            // FluidSynth's pan keeps a voice's power; Agate's keeps the near side at 1 (NOTES.md, SF2 and SF3, Pan).
            const auto far = std::cos (juce::MathConstants<double>::halfPi * std::abs ((double) zonePan));
            z.levelDb += (float) (-10.0 * std::log10 ((1.0 + far * far) / 2.0) + (right >= 0 ? 10.0 * std::log10 (2.0) : 0.0));

            mapEnvelopes (c, g, where);
            mapFilterAndLfos (c, g, where);
            mapModulators (c, g, mods, where);

            c.exclusiveClass = g.get (exclusiveClass);

            if (g.contains (velocity) && g.get (velocity) >= 0)
                out.add (Severity::unsupported, "unsupportedGenerator", genName (velocity), where, "a fixed velocity is not mapped");

            zones.push_back (std::move (c));
        }

        void mapPitch (ZoneCalc& c, const GenSet& g, const Shdr& s, const juce::String& where)
        {
            auto& z = c.zone;
            auto root = g.get (overridingRootKey) >= 0 ? g.get (overridingRootKey) : s.originalPitch;
            if (root > 127)
                root = 60;

            auto track = (double) g.get (scaleTuning) / 100.0;
            auto cents = 100.0 * g.get (coarseTune) + g.get (fineTune) + s.correction;

            if (track > 2.0)
            {
                out.add (Severity::approximated, "clamped", genName (scaleTuning), where, "key tracking above 200 % clamped");
                track = 2.0;
            }

            if (g.get (keynum) >= 0)
            {
                // A fixed key: every key plays the pitch that key would.
                cents += 100.0 * track * (g.get (keynum) - root);
                track = 0.0;
                out.add (Severity::approximated, "keynum", genName (keynum), where, "a fixed key number plays as no key tracking at that key's pitch");
            }

            // Whole semitones of tuning move the root, so the fine tune stays within its ±100 cents.
            auto applied = false;
            if (track > 0.0)
            {
                const auto shift = (int) std::lround (cents / (100.0 * track));
                if (root - shift >= 0 && root - shift <= 127)
                {
                    root -= shift;
                    cents -= 100.0 * track * shift;
                    applied = std::abs (cents) <= 100.0;
                }
            }
            else if (z.keyLo == z.keyHi && std::abs (cents) > 100.0)
            {
                // One key: tracking makes no difference there, so a tracked root carries the tuning.
                const auto shift = (int) std::lround (cents / 100.0);
                if (z.keyLo - shift >= 0 && z.keyLo - shift <= 127)
                {
                    root = z.keyLo - shift;
                    cents -= 100.0 * shift;
                    track = 1.0;
                    applied = true;
                }
            }
            else
            {
                applied = std::abs (cents) <= 100.0;
            }

            if (! applied && std::abs (cents) > 100.0)
            {
                out.add (Severity::approximated, "clamped", "coarseTune", where, "tuning beyond what the root and ±100 cents can carry, clamped");
                cents = std::clamp (cents, -100.0, 100.0);
            }

            z.rootKey = root;
            z.pitchTracking = (float) track;
            z.fineTune = (float) std::clamp (cents, -100.0, 100.0);
        }

        bool mapPositions (ZoneCalc& c, const GenSet& g, int left, const juce::String& where)
        {
            auto& z = c.zone;
            const auto& s = bank.shdr[(size_t) left];
            const auto vorbis = bank.vorbis (s);

            const auto startOffset = (std::int64_t) g.get (startAddrsOffset) + 32768 * (std::int64_t) g.get (startAddrsCoarseOffset);
            const auto endOffset = (std::int64_t) g.get (endAddrsOffset) + 32768 * (std::int64_t) g.get (endAddrsCoarseOffset);
            const auto loopStartOffset = (std::int64_t) g.get (startloopAddrsOffset) + 32768 * (std::int64_t) g.get (startloopAddrsCoarseOffset);
            const auto loopEndOffset = (std::int64_t) g.get (endloopAddrsOffset) + 32768 * (std::int64_t) g.get (endloopAddrsCoarseOffset);

            // SF3 loop points count decoded frames from the sample's start (FluidSynth's reading); SF2 points are absolute.
            const auto base = vorbis ? 0 : (std::int64_t) s.start;
            auto length = (std::int64_t) s.end - (std::int64_t) s.start;
            if (vorbis)
                length = (startOffset != 0 || endOffset != 0 || g.get (sampleModes) % 2 == 1) ? sampleFrames (left) : -1;

            auto clampToSample = [&] (std::int64_t x, const char* what)
            {
                if (length >= 0 && (x < 0 || x > length))
                {
                    out.add (Severity::approximated, "clamped", what, where, "a sample position outside its sample clamped");
                    return std::clamp<std::int64_t> (x, 0, length);
                }
                return std::max<std::int64_t> (x, 0);
            };

            z.start = clampToSample (startOffset, "startAddrsOffset");
            z.anchor = z.start;
            if (length < 0 && endOffset == 0)
                z.end = engine::endOfSample;
            else
            {
                const auto end = clampToSample ((length >= 0 ? length : 0) + endOffset, "endAddrsOffset");
                z.end = end == length ? engine::endOfSample : end;
            }

            const auto zoneEnd = z.end == engine::endOfSample ? length : z.end;
            if (zoneEnd >= 0 && zoneEnd <= z.start)
            {
                out.add (Severity::error, "badSample", "endAddrsOffset", where, "the zone's end lies before its start; zone dropped");
                return false;
            }

            const auto mode = g.get (sampleModes);
            if (mode == 1 || mode == 3)
            {
                const auto ls = (std::int64_t) s.loopStart - base + loopStartOffset;
                const auto le = (std::int64_t) s.loopEnd - base + loopEndOffset;
                const auto lo = z.start, hi = zoneEnd >= 0 ? zoneEnd : std::numeric_limits<std::int64_t>::max();
                if (ls < lo || le > hi || le <= ls)
                {
                    out.add (Severity::approximated, "badLoop", "sampleModes", where, "loop points outside the zone or empty; the zone plays without its loop");
                }
                else
                {
                    z.loop.mode = engine::LoopMode::forward;
                    z.loop.start = ls;
                    z.loop.end = le;
                    z.loop.playToEndOnRelease = mode == 3;
                }
            }
            return true;
        }

        //==============================================================================
        /**
            The volume envelope (NOTES.md, SF2 and SF3, Envelopes): SF2's decay and release are linear
            in dB at 96 dB per set time (FluidSynth's volume envelope spans 960 cB). Agate's segment law
            with curve c is exactly linear in dB to the sustain level s = 10^(−S/20) when e^(−κ) = s, so
            a decay to S ≤ 60 dB takes c = S/60.01 and T·S/96. A deeper decay runs ENV 1 to −60.01 dB
            (c = 1) and ENV 3, delayed to that point, ramps a Volume slot through the rest in the
            same time per dB. The release takes c = 1 and T·60.01/96.
        */
        void mapEnvelopes (ZoneCalc& c, const GenSet& g, const juce::String& where)
        {
            const auto centreKey = (c.zone.keyLo + c.zone.keyHi) / 2;
            const auto keyHold = g.get (keynumToVolEnvHold), keyDecay = g.get (keynumToVolEnvDecay);
            if (keyHold != 0 || keyDecay != 0)
                out.add (Severity::approximated, "keyScaledEnvelope", keyHold != 0 ? genName (keynumToVolEnvHold) : genName (keynumToVolEnvDecay), where,
                         "key-scaled envelope times evaluated at the zone's centre key");

            constexpr double rangeDb = 96.0;
            constexpr double curveDb = 60.0137; // 20·log10 (1001): the drop of Agate's c = 1 segment, linear part

            c.ampDelay = quantise (timecents (g.get (delayVolEnv)), 1e-5);
            c.ampAttack = quantise (timecents (g.get (attackVolEnv)), 1e-5);
            c.ampHold = quantise (timecents (g.get (holdVolEnv) + keyHold * (60 - centreKey)), 1e-5);
            const auto decay = timecents (g.get (decayVolEnv) + keyDecay * (60 - centreKey));
            const auto release = timecents (g.get (releaseVolEnv));
            // FluidSynth spans 96 dB over 0…1000 cB of sustain, 0.96 of the specification's centibels (measured).
            const auto sustainCb = std::min (g.get (sustainVolEnv), 1000);
            const auto sustainDb = sustainCb * rangeDb / 1000.0;

            c.ampSustain = sustainCb >= 1000 ? 0.0 : quantise (std::pow (10.0, -sustainDb / 20.0), 1e-6);
            if (sustainDb <= 0.0)
            {
                c.ampDecay = quantise (decay, 1e-5);
            }
            else if (sustainDb <= curveDb)
            {
                c.ampDecay = quantise (decay * sustainDb / rangeDb, 1e-5);
                c.decayCurve = quantise (sustainDb / curveDb, 1e-4);
            }
            else
            {
                c.ampDecay = quantise (decay * curveDb / rangeDb, 1e-5);
                c.decayCurve = 1.0;
                c.ampSustain = quantise (1.0 / 1001.0, 1e-6);
                c.tailDelay = quantise (c.ampDelay + c.ampAttack + c.ampHold + c.ampDecay, 1e-5);
                c.tailAttack = quantise (decay * (sustainDb - curveDb) / rangeDb, 1e-5);

                SlotWant w;
                w.source = engine::ModSource::env3;
                w.target = engine::ModTarget::volume;
                w.amount = (float) quantise (-(sustainDb - curveDb), 1e-3);
                c.slots.push_back (w);
            }
            c.ampRelease = quantise (release * curveDb / rangeDb, 1e-5);

            // The modulation envelope is linear in its value (§8.1.2, 28 and 30): a decay to s takes T·(1 − s).
            const auto modHoldKey = g.get (keynumToModEnvHold), modDecayKey = g.get (keynumToModEnvDecay);
            if (modHoldKey != 0 || modDecayKey != 0)
                out.add (Severity::approximated, "keyScaledEnvelope", modHoldKey != 0 ? genName (keynumToModEnvHold) : genName (keynumToModEnvDecay), where,
                         "key-scaled envelope times evaluated at the zone's centre key");

            c.modSustain = quantise (1.0 - g.get (sustainModEnv) / 1000.0, 1e-4);
            c.modDelay = quantise (timecents (g.get (delayModEnv)), 1e-5);
            c.modAttack = quantise (timecents (g.get (attackModEnv)), 1e-5);
            c.modHold = quantise (timecents (g.get (holdModEnv) + modHoldKey * (60 - centreKey)), 1e-5);
            c.modDecay = quantise (timecents (g.get (decayModEnv) + modDecayKey * (60 - centreKey)) * (1.0 - c.modSustain), 1e-5);
            c.modRelease = quantise (timecents (g.get (releaseModEnv)), 1e-5);
        }

        void mapFilterAndLfos (ZoneCalc& c, const GenSet& g, const juce::String& where)
        {
            const auto fc = g.get (initialFilterFc), q = g.get (initialFilterQ);
            c.filterActive = fc < 13500 || q > 0;
            c.cutoff = quantise (semitoneOfHz (std::min (20000.0, absCentsToHz (fc))), 1e-3);

            // Q is the peak's height over the DC gain in cB (§8.1.2, 9); Agate's 12 dB resonance r gives
            // Q = 0.7071·28.28^r, a peak of r·29.03 dB over the Butterworth's.
            const auto peakDb = q / 10.0;
            c.resonance = quantise (peakDb / (20.0 * std::log10 (20.0 / 0.70710678)), 1e-4);
            if (c.resonance > 1.0)
            {
                out.add (Severity::approximated, "clamped", genName (initialFilterQ), where, "a resonance peak above 29 dB clamped to Agate's highest");
                c.resonance = 1.0;
            }
            // The SF2 filter drops its DC gain by half the peak height (§8.1.2, 9).
            c.zone.levelDb -= (float) (peakDb / 2.0);

            c.lfo1Delay = quantise (timecents (g.get (delayModLFO)), 1e-5);
            c.lfo1Rate = quantise (absCentsToHz (g.get (freqModLFO)), 1e-4);
            c.lfo2Delay = quantise (timecents (g.get (delayVibLFO)), 1e-5);
            c.lfo2Rate = quantise (absCentsToHz (g.get (freqVibLFO)), 1e-4);

            auto slot = [&] (engine::ModSource source, engine::ModTarget target, double amount)
            {
                if (juce::exactlyEqual (amount, 0.0))
                    return;
                SlotWant w;
                w.source = source;
                w.target = target;
                w.amount = (float) amount;
                c.slots.push_back (w);
            };

            slot (engine::ModSource::lfo1, engine::ModTarget::pitch, g.get (modLfoToPitch) / 100.0);
            slot (engine::ModSource::lfo1, engine::ModTarget::filter1Cutoff, g.get (modLfoToFilterFc) / 100.0);
            slot (engine::ModSource::lfo1, engine::ModTarget::volume, g.get (modLfoToVolume) / 10.0);
            slot (engine::ModSource::env2, engine::ModTarget::pitch, g.get (modEnvToPitch) / 100.0);
            slot (engine::ModSource::env2, engine::ModTarget::filter1Cutoff, g.get (modEnvToFilterFc) / 100.0);
        }

        //==============================================================================
        void mapModulators (ZoneCalc& c, const GenSet& g, const std::vector<Mod>& mods, const juce::String& where)
        {
            auto vibratoWheel = 0.0, vibratoPressure = 0.0;
            const auto vibrato = g.get (vibLfoToPitch) / 100.0;

            for (const auto& m : mods)
            {
                if (identical (m, defaultVelToAtten))
                {
                    c.velocityAttenuation = (float) m.amount;
                    continue;
                }
                if (identical (m, defaultPressureToVib))
                {
                    vibratoPressure = m.amount / 100.0;
                    continue;
                }
                if (identical (m, defaultModWheelToVib))
                {
                    vibratoWheel = m.amount / 100.0;
                    continue;
                }

                if (const auto covered = std::find_if (engineCovered.begin(), engineCovered.end(), [&] (const Mod& d) { return d.sameAs (m); });
                    covered != engineCovered.end())
                {
                    if (m.amount != covered->amount && covered->dest != reverbEffectsSend && covered->dest != chorusEffectsSend)
                        out.add (Severity::approximated, "engineModulator", describe (m), where, "the engine's own controller handling plays it at the default amount");
                    continue;
                }

                if (m.amount != 0)
                    mapFileModulator (c, m, where);
            }

            // The vibrato LFO's depth and the two default modulators that add to it, as one slot per via.
            if (! juce::exactlyEqual (vibrato, 0.0) || ! juce::exactlyEqual (vibratoWheel, 0.0))
            {
                SlotWant w;
                w.source = engine::ModSource::lfo2;
                w.target = engine::ModTarget::pitch;
                w.via = engine::ModSource::modWheel;
                w.amountAtViaMin = (float) vibrato;
                w.amount = (float) (vibrato + vibratoWheel);
                c.slots.push_back (w);
            }
            if (! juce::exactlyEqual (vibratoPressure, 0.0))
            {
                SlotWant w;
                w.source = engine::ModSource::lfo2;
                w.target = engine::ModTarget::pitch;
                w.via = engine::ModSource::aftertouch;
                w.amount = (float) vibratoPressure;
                c.slots.push_back (w);
            }
        }

        static juce::String describe (const Mod& m)
        {
            return decodeSource (m.src).name + " → " + genName (m.dest);
        }

        void mapFileModulator (ZoneCalc& c, const Mod& m, const juce::String& where)
        {
            const auto source = decodeSource (m.src);
            const auto via = decodeSource (m.amtSrc);
            const auto what = describe (m);

            auto unsupported = [&] (const juce::String& why) { out.add (Severity::unsupported, "unsupportedModulator", what, where, why); };

            if (! source.ok)
            {
                unsupported ("source not mapped");
                return;
            }
            if (m.amtSrc != 0 && (! via.ok || via.source == engine::ModSource::constant || via.agateBipolar))
            {
                unsupported ("amount source not mapped");
                return;
            }
            if (m.trans != 0)
                out.add (Severity::approximated, "modulatorTransform", what, where, "the absolute-value transform is not mapped");

            SlotWant w;
            w.source = source.source;
            w.number = source.number;
            w.points = curvePoints (m.src, source);
            if (m.amtSrc != 0)
            {
                w.via = via.source;
                w.viaNumber = via.number;
                w.invertVia = (m.amtSrc & 0x0100) != 0;
                if (((m.amtSrc >> 10) & 0x3f) != 0 || (m.amtSrc & 0x0200) != 0)
                    out.add (Severity::approximated, "modulatorAmountSource", what, where, "a curved or bipolar amount source plays linear");
            }

            const auto a = (double) m.amount;
            switch (m.dest)
            {
                case initialFilterFc: w.target = engine::ModTarget::filter1Cutoff; w.amount = (float) (a / 100.0); break;
                case initialFilterQ: w.target = engine::ModTarget::filter1Resonance; w.amount = (float) (a / 10.0 / 29.03); break;
                case initialAttenuation: w.target = engine::ModTarget::volume; w.amount = (float) (-a / 10.0); break;
                case pan: w.target = engine::ModTarget::pan; w.amount = (float) (a / 500.0); break;
                case coarseTune: w.target = engine::ModTarget::pitch; w.amount = (float) a; break;
                case fineTune: w.target = engine::ModTarget::pitch; w.amount = (float) (a / 100.0); break;
                case vibLfoToPitch:
                case modLfoToPitch:
                {
                    // The source scales the LFO's depth: it becomes the slot's Via, the LFO its source.
                    if (! isLinearUnipolarPositive (m.src) || m.amtSrc != 0 || source.agateBipolar || source.source == engine::ModSource::constant)
                    {
                        unsupported ("an LFO depth modulator needs a plain unipolar source and no amount source");
                        return;
                    }
                    SlotWant l;
                    l.source = m.dest == vibLfoToPitch ? engine::ModSource::lfo2 : engine::ModSource::lfo1;
                    l.target = engine::ModTarget::pitch;
                    l.via = source.source;
                    l.viaNumber = source.number;
                    l.amount = (float) (a / 100.0);
                    c.slots.push_back (l);
                    return;
                }
                default:
                    unsupported ("destination not mapped");
                    return;
            }

            if (initialFilterQ == m.dest)
                out.add (Severity::approximated, "modulatorDestination", what, where, "resonance modulation in Agate's units, linear in the peak's dB");
            c.slots.push_back (w);
        }

        //==============================================================================
        engine::Instrument assemble (const Phdr& preset)
        {
            auto ins = engine::newInstrument (random);
            ins.groups.clear();
            ins.matrix.clear();
            ins.samples = samples;

            ins.meta.name = preset.name.isNotEmpty() ? preset.name : file.getFileNameWithoutExtension();
            ins.meta.author = bank.engineer;
            ins.meta.description = bank.comment;
            if (bank.copyright.isNotEmpty())
                ins.meta.licence = engine::Licence { {}, bank.copyright, {} };
            ins.meta.importedFrom = engine::ImportedFrom { bank.major >= 3 ? "sf3" : "sf2", file.getFullPathName(),
                                                           juce::Time::getCurrentTime().toISO8601 (true), fingerprint };

            ins.voice.velocityCurve.preset = engine::VelocityPreset::sf2Concave;
            ins.voice.env[0].velocity = 1.0f;
            ins.voice.bendUp = ins.voice.bendDown = 2;

            if (zones.empty())
            {
                report.groups = 0;
                report.zones = 0;
                return ins;
            }

            assembleEnvelopes (ins);
            assembleFilterAndLfos (ins);
            assembleVelocity (ins);
            assembleGroups (ins);
            assembleMatrix (ins);

            report.groups = (int) ins.groups.size();
            report.zones = 0;
            for (const auto& gr : ins.groups)
                report.zones += (int) gr.zones.size();
            return ins;
        }

        template <typename F>
        double instrumentValue (F&& field)
        {
            std::vector<double> v;
            v.reserve (zones.size());
            for (const auto& z : zones)
                v.push_back (field (z));
            return modeOf (v, 0.0);
        }

        void assembleEnvelopes (engine::Instrument& ins)
        {
            auto& env1 = ins.voice.env[0];
            auto& env2 = ins.voice.env[1];

            const auto delay = instrumentValue ([] (const ZoneCalc& z) { return z.ampDelay; });
            const auto attack = instrumentValue ([] (const ZoneCalc& z) { return z.ampAttack; });
            const auto hold = instrumentValue ([] (const ZoneCalc& z) { return z.ampHold; });
            const auto decay = instrumentValue ([] (const ZoneCalc& z) { return z.ampDecay; });
            const auto sustain = instrumentValue ([] (const ZoneCalc& z) { return z.ampSustain; });
            const auto release = instrumentValue ([] (const ZoneCalc& z) { return z.ampRelease; });

            env1.delay = (float) std::min (delay, 10.0);
            env1.hold = (float) std::min (hold, 10.0);
            env1.attackCurve = 0.0f;
            env1.releaseCurve = 1.0f;
            ins.globals.ampAttack = (float) std::min (attack * 1000.0, 20000.0);
            ins.globals.ampDecay = (float) std::min (decay * 1000.0, 20000.0);
            ins.globals.ampSustain = (float) (sustain * 100.0);
            ins.globals.ampRelease = (float) std::min (release * 1000.0, 20000.0);

            std::vector<double> curves;
            for (const auto& z : zones)
                if (z.decayCurve.has_value())
                    curves.push_back (*z.decayCurve);
            env1.decayCurve = (float) modeOf (curves, 1.0);

            int curveMisses = 0;
            for (auto& z : zones)
            {
                auto& o = z.zone.offsets;
                o.envTime[0] = { (float) (z.ampDelay - env1.delay), (float) (z.ampAttack - attack), (float) (z.ampHold - env1.hold),
                                 (float) (z.ampDecay - decay), (float) (z.ampRelease - release) };
                o.envSustain[0] = (float) (z.ampSustain - sustain);
                if (z.decayCurve.has_value() && std::abs (*z.decayCurve - env1.decayCurve) > 1e-3)
                    ++curveMisses;
            }
            if (curveMisses > 0)
                out.add (Severity::approximated, "envelopeCurve", genName (sustainVolEnv), {},
                         juce::String (curveMisses) + " zones decay to a sustain level whose dB-linear curve differs from the instrument's");

            // ENV 2: only the zones that use it vote.
            std::vector<ZoneCalc*> users;
            for (auto& z : zones)
                for (const auto& s : z.slots)
                    if (s.source == engine::ModSource::env2)
                    {
                        users.push_back (&z);
                        break;
                    }

            auto vote = [&] (auto field)
            {
                std::vector<double> v;
                for (const auto* z : users)
                    v.push_back (field (*z));
                return modeOf (v, 0.0);
            };

            env2.delay = (float) std::min (vote ([] (const ZoneCalc& z) { return z.modDelay; }), 10.0);
            env2.attack = (float) std::min (vote ([] (const ZoneCalc& z) { return z.modAttack; }), 20.0);
            env2.hold = (float) std::min (vote ([] (const ZoneCalc& z) { return z.modHold; }), 10.0);
            env2.decay = (float) std::min (vote ([] (const ZoneCalc& z) { return z.modDecay; }), 20.0);
            env2.sustain = (float) (users.empty() ? 0.0 : vote ([] (const ZoneCalc& z) { return z.modSustain; }));
            env2.release = (float) std::min (vote ([] (const ZoneCalc& z) { return z.modRelease; }), 20.0);
            env2.attackCurve = env2.decayCurve = env2.releaseCurve = 0.0f;
            env2.velocity = 0.0f;

            for (auto* z : users)
            {
                auto& o = z->zone.offsets;
                o.envTime[1] = { (float) (z->modDelay - env2.delay), (float) (z->modAttack - env2.attack), (float) (z->modHold - env2.hold),
                                 (float) (z->modDecay - env2.decay), (float) (z->modRelease - env2.release) };
                o.envSustain[1] = (float) (z->modSustain - env2.sustain);
            }

            // ENV 3: the tail of decays below −60 dB; a linear rise held until the release, which lasts 20 s
            // so the tail stays put while ENV 1 releases.
            std::vector<ZoneCalc*> tails;
            for (auto& z : zones)
                for (const auto& s : z.slots)
                    if (s.source == engine::ModSource::env3)
                    {
                        tails.push_back (&z);
                        break;
                    }

            if (! tails.empty())
            {
                auto& env3 = ins.voice.env[2];
                std::vector<double> delays, attacks;
                for (const auto* z : tails)
                {
                    delays.push_back (z->tailDelay);
                    attacks.push_back (z->tailAttack);
                }
                env3.delay = (float) std::min (modeOf (delays, 0.0), 10.0);
                env3.attack = (float) std::min (modeOf (attacks, 0.0), 20.0);
                env3.hold = 0.0f;
                env3.decay = 0.0f;
                env3.sustain = 1.0f;
                env3.release = 20.0f;
                env3.attackCurve = env3.decayCurve = env3.releaseCurve = 0.0f;
                env3.velocity = 0.0f;

                for (auto* z : tails)
                {
                    auto& o = z->zone.offsets;
                    o.envTime[2][0] = (float) (z->tailDelay - env3.delay);
                    o.envTime[2][1] = (float) (z->tailAttack - env3.attack);
                }
            }

            auto clampOffsets = [&] (engine::Offsets& o)
            {
                auto clamped = false;
                for (auto& e : o.envTime)
                    for (auto& t : e)
                        if (std::abs (t) > 20.0f)
                        {
                            t = std::clamp (t, -20.0f, 20.0f);
                            clamped = true;
                        }
                return clamped;
            };
            for (auto& z : zones)
                if (clampOffsets (z.zone.offsets))
                    out.add (Severity::approximated, "clamped", "envelope", z.where, "an envelope time beyond 20 s from the instrument's clamped");
            if (attack > 20.0 || decay > 20.0 || release > 20.0)
                out.add (Severity::approximated, "clamped", "envelope", {}, "an envelope time above 20 s clamped");
        }

        void assembleFilterAndLfos (engine::Instrument& ins)
        {
            auto usesCutoffSlot = false;
            auto anyActive = false;
            std::vector<double> cutoffs, resonances;
            for (const auto& z : zones)
            {
                for (const auto& s : z.slots)
                    usesCutoffSlot |= s.target == engine::ModTarget::filter1Cutoff || s.target == engine::ModTarget::filter1Resonance;
                if (z.filterActive)
                {
                    anyActive = true;
                    cutoffs.push_back (z.cutoff);
                    resonances.push_back (z.resonance);
                }
            }

            if (anyActive || usesCutoffSlot)
            {
                auto& f = ins.voice.filters[0];
                f.mode = engine::FilterMode::lowpass;
                f.slope24 = false;

                const auto cutoff = modeOf (cutoffs, semitoneOfHz (20000.0));
                const auto resonance = modeOf (resonances, 0.0);
                ins.globals.filterCutoff[0] = (float) std::clamp (440.0 * std::exp2 ((cutoff - 69.0) / 12.0), 20.0, 20000.0);
                ins.globals.filterResonance[0] = (float) (resonance * 100.0);

                const auto instrumentSt = semitoneOfHz (ins.globals.filterCutoff[0]);
                auto open = 0;
                for (auto& z : zones)
                {
                    const auto target = z.filterActive ? z.cutoff : semitoneOfHz (20000.0);
                    z.zone.offsets.cutoff[0] = (float) std::clamp (target - instrumentSt, -120.0, 120.0);
                    z.zone.offsets.resonance[0] = (float) (z.filterActive ? z.resonance - resonance : -resonance);
                    open += z.filterActive ? 0 : 1;
                }
                if (open > 0)
                    out.add (Severity::approximated, "filterOpen", genName (initialFilterFc), {},
                             juce::String (open) + " zones without a filter play through the instrument's low-pass opened to 20 kHz");
            }

            auto lfo = [&] (engine::ModSource source, int index, auto delay, auto rate)
            {
                std::vector<double> delays, rates;
                for (const auto& z : zones)
                    for (const auto& s : z.slots)
                        if (s.source == source || s.via == source)
                        {
                            delays.push_back (delay (z));
                            rates.push_back (rate (z));
                            break;
                        }
                if (delays.empty())
                    return;

                auto& l = ins.voice.lfo[(size_t) index];
                l.shape = engine::LfoShape::triangle;
                l.poly = true;
                l.delay = (float) std::min (modeOf (delays, 0.0), 10.0);
                l.rateHz = (float) std::clamp (modeOf (rates, 8.176), 0.01, 100.0);

                auto misses = 0;
                for (size_t i = 0; i < delays.size(); ++i)
                    if (std::abs (delays[i] - l.delay) > 1e-4 || std::abs (rates[i] - l.rateHz) > 1e-3)
                        ++misses;
                if (misses > 0)
                    out.add (Severity::approximated, "lfoPerZone", index == 0 ? "freqModLFO, delayModLFO" : "freqVibLFO, delayVibLFO", {},
                             juce::String (misses) + " zones' LFO rate or delay differs from the instrument's; the most common is used");
            };
            lfo (engine::ModSource::lfo1, 0, [] (const ZoneCalc& z) { return z.lfo1Delay; }, [] (const ZoneCalc& z) { return z.lfo1Rate; });
            lfo (engine::ModSource::lfo2, 1, [] (const ZoneCalc& z) { return z.lfo2Delay; }, [] (const ZoneCalc& z) { return z.lfo2Rate; });
        }

        void assembleVelocity (engine::Instrument& ins)
        {
            std::vector<float> amounts;
            for (const auto& z : zones)
                amounts.push_back (z.velocityAttenuation);
            const auto amount = modeOf (amounts, 960.0f);

            if (! juce::exactlyEqual (amount, 960.0f))
            {
                // A scaled concave curve: gain = 10^(−A·concave/200), concave on 1 − v/127.
                auto& points = ins.voice.velocityCurve.points;
                for (int v = 1; v <= 127; v += (v < 16 ? 1 : 8))
                {
                    const auto c = transform (0x0502, v / 127.0);
                    points.emplace_back ((float) v, (float) std::pow (10.0, -amount * c / 200.0));
                }
                if (! juce::exactlyEqual (points.back().first, 127.0f))
                    points.emplace_back (127.0f, 1.0f);
            }

            auto misses = 0;
            for (const auto a : amounts)
                misses += juce::exactlyEqual (a, amount) ? 0 : 1;
            if (misses > 0)
                out.add (Severity::approximated, "velocityCurve", "velocity → initialAttenuation", {},
                         juce::String (misses) + " zones' velocity-to-attenuation amount differs from the instrument's");
        }

        void assembleGroups (engine::Instrument& ins)
        {
            // Exclusive classes become choke classes 1…32, in order of appearance.
            std::map<int, int> classes;
            for (const auto& z : zones)
                if (z.exclusiveClass > 0 && classes.count (z.exclusiveClass) == 0)
                {
                    if ((int) classes.size() >= engine::maxChokeClasses)
                    {
                        out.add (Severity::error, "dropped", genName (exclusiveClass), z.where, "more than 32 exclusive classes; the rest play unchoked");
                        continue;
                    }
                    classes[z.exclusiveClass] = (int) classes.size() + 1;
                }

            // Matrix slots apply per group (a scope), so zones of one preset zone that modulate differently split.
            std::map<std::tuple<int, int, juce::String>, size_t> groupOf;
            std::map<int, int> partitions;
            std::set<juce::String> takenGroups, takenZones;

            for (auto& z : zones)
            {
                const auto choke = classes.count (z.exclusiveClass) > 0 ? classes[z.exclusiveClass] : 0;
                const auto key = std::make_tuple (z.presetZone, choke, signature (z));
                auto it = groupOf.find (key);
                if (it == groupOf.end())
                {
                    if ((int) ins.groups.size() >= engine::maxGroups)
                    {
                        out.add (Severity::error, "dropped", "preset zone", z.where, "more than 512 groups; the rest dropped");
                        zoneGroup.push_back (-1);
                        continue;
                    }

                    engine::Group g;
                    g.id = engine::drawId (engine::IdKind::group, random, [&] (const juce::String& id) { return takenGroups.count (id) > 0; });
                    takenGroups.insert (g.id);
                    const auto n = ++partitions[z.presetZone];
                    g.name = n == 1 ? z.groupName : z.groupName + juce::String::fromUTF8 (" \xc2\xb7 ") + juce::String (n);
                    if (n == 2)
                        out.add (Severity::info, "partitioned", "preset zone", z.where,
                                 "a preset zone's instrument zones of different exclusive classes or modulations split into groups");
                    if (choke > 0)
                    {
                        g.choke.chokeClass = choke;
                        g.choke.chokedBy = 1u << (choke - 1);
                    }
                    ins.groups.push_back (std::move (g));
                    it = groupOf.emplace (key, ins.groups.size() - 1).first;
                }

                z.zone.id = engine::drawId (engine::IdKind::zone, random, [&] (const juce::String& id) { return takenZones.count (id) > 0; });
                takenZones.insert (z.zone.id);
                zoneGroup.push_back ((int) it->second);
                ins.groups[it->second].zones.push_back (z.zone);
            }
        }

        std::vector<int> zoneGroup;

        static juce::String signature (const ZoneCalc& z)
        {
            juce::StringArray parts;
            for (const auto& s : z.slots)
                parts.add (s.key() + "=" + juce::String (s.amount) + "/" + juce::String (s.amountAtViaMin));
            parts.sort (false);
            return parts.joinIntoString ("|");
        }

        void assembleMatrix (engine::Instrument& ins)
        {
            // Every zone of a group wants the same slots (assembleGroups partitions by them): per slot
            // identity, the groups' amounts; one slot for all when every group agrees, else one per group.
            struct Use
            {
                SlotWant want;
                std::map<int, std::pair<float, float>> byGroup;
                int zones = 0;
            };
            std::map<juce::String, Use> uses;
            std::vector<juce::String> order;

            for (size_t i = 0; i < zones.size() && i < zoneGroup.size(); ++i)
            {
                if (zoneGroup[i] < 0)
                    continue;
                for (const auto& s : zones[i].slots)
                {
                    const auto k = s.key();
                    auto [it, added] = uses.try_emplace (k);
                    if (added)
                    {
                        it->second.want = s;
                        order.push_back (k);
                    }
                    it->second.byGroup[zoneGroup[i]] = { s.amount, s.amountAtViaMin };
                    ++it->second.zones;
                }
            }

            std::vector<int> groupZoneCounts (ins.groups.size(), 0);
            for (const auto gi : zoneGroup)
                if (gi >= 0)
                    ++groupZoneCounts[(size_t) gi];

            std::vector<std::pair<int, engine::MatrixSlot>> candidates;
            for (const auto& k : order)
            {
                const auto& use = uses[k];

                auto make = [&] (const std::pair<float, float>& a, int gi)
                {
                    engine::MatrixSlot m;
                    m.source.source = use.want.source;
                    m.source.number = use.want.number;
                    m.source.invert = use.want.invert;
                    m.source.points = use.want.points;
                    m.via.source = use.want.via;
                    m.via.number = use.want.viaNumber;
                    m.via.invert = use.want.invertVia;
                    m.target = use.want.target;
                    m.amount = a.first;
                    m.amountAtViaMin = a.second;
                    if (gi >= 0)
                        m.scopeGroupId = ins.groups[(size_t) gi].id;
                    return m;
                };

                auto global = use.byGroup.size() == ins.groups.size();
                for (const auto& [gi, a] : use.byGroup)
                    global = global && a == use.byGroup.begin()->second;

                if (global)
                    candidates.emplace_back (use.zones, make (use.byGroup.begin()->second, -1));
                else
                    for (const auto& [gi, a] : use.byGroup)
                        candidates.emplace_back (groupZoneCounts[(size_t) gi], make (a, gi));
            }

            std::set<juce::String> taken;
            std::stable_sort (candidates.begin(), candidates.end(), [] (const auto& a, const auto& b) { return a.first > b.first; });
            for (auto& [n, slot] : candidates)
            {
                if ((int) ins.matrix.size() >= engine::numMatrixSlots)
                {
                    out.add (Severity::error, "dropped", "modulators", {}, "more than 24 matrix slots; the modulations reaching fewest zones dropped");
                    continue;
                }
                slot.id = engine::drawId (engine::IdKind::slot, random, [&] (const juce::String& id) { return taken.count (id) > 0; });
                taken.insert (slot.id);
                ins.matrix.push_back (slot);
            }
        }
    };

    DocumentRead importFrom (juce::InputStream& in, int presetIndex, const juce::File& file)
    {
        DocumentRead read;
        read.report.format = "sf2";
        read.report.file = file.getFullPathName();

        Bank bank;
        read.result = readBank (in, bank, Need::all);
        if (read.result.failed())
            return read;
        if (bank.major >= 3)
            read.report.format = "sf3";

        engine::Fingerprint fingerprint;
        if (auto fp = fingerprintOf (in); fp.has_value())
            fingerprint = *fp;

        Importer importer (bank, file, fingerprint, &in, read.report);
        read.result = importer.run (presetIndex, read.instrument);
        if (read.result.failed())
            return read;

        juce::Random repair ((juce::int64) fingerprint.xxh64);
        engine::validate (read.instrument, [&] (const engine::ValidationIssue& issue)
        {
            read.report.items.push_back ({ issue.code == "danglingReference" || issue.code == "dropped" ? Severity::error : Severity::approximated,
                                           issue.code, issue.what, issue.where, 1, issue.message });
        }, repair);
        engine::assignHandles (read.instrument);
        return read;
    }
} // namespace

//==============================================================================
namespace
{
    SoundFontBank listBank (juce::InputStream& in)
    {
        Bank bank;
        SoundFontBank out;
        out.result = readBank (in, bank, Need::list);
        if (out.result.failed())
            return out;

        out.versionMajor = bank.major;
        out.versionMinor = bank.minor;
        out.name = bank.name;
        out.engineer = bank.engineer;
        out.copyright = bank.copyright;
        out.comment = bank.comment;
        for (size_t i = 0; i + 1 < bank.phdr.size(); ++i)
            out.presets.push_back ({ (int) i, bank.phdr[i].bank, bank.phdr[i].program, bank.phdr[i].name });

        std::stable_sort (out.presets.begin(), out.presets.end(), [] (const SoundFontPreset& a, const SoundFontPreset& b)
        {
            return a.bank != b.bank ? a.bank < b.bank : a.program < b.program;
        });
        return out;
    }
} // namespace

SoundFontBank readSoundFontBank (const juce::File& file)
{
    juce::FileInputStream in (file);
    if (! in.openedOk())
    {
        SoundFontBank b;
        b.result = juce::Result::fail ("cannot open " + file.getFullPathName());
        return b;
    }
    return listBank (in);
}

SoundFontBank readSoundFontBank (const void* data, std::size_t size)
{
    juce::MemoryInputStream in (data, size, false);
    return listBank (in);
}

DocumentRead importSoundFont (const juce::File& file, int presetIndex)
{
    juce::FileInputStream in (file);
    if (! in.openedOk())
    {
        DocumentRead read;
        read.report.format = "sf2";
        read.report.file = file.getFullPathName();
        read.result = juce::Result::fail ("cannot open " + file.getFullPathName());
        return read;
    }
    return importFrom (in, presetIndex, file);
}

DocumentRead importSoundFont (const void* data, std::size_t size, int presetIndex, const juce::File& file)
{
    juce::MemoryInputStream in (data, size, false);
    return importFrom (in, presetIndex, file);
}

//==============================================================================
std::optional<SoundFontSampleLocation> locateSoundFontSample (juce::InputStream& in, int index)
{
    Bank bank;
    if (readBank (in, bank, Need::samples).failed() || index < 0 || index + 1 >= (int) bank.shdr.size())
        return std::nullopt;

    const auto& s = bank.shdr[(size_t) index];
    SoundFontSampleLocation l;
    l.rate = (double) s.rate;
    l.vorbis = bank.vorbis (s);

    if (s.start >= s.end || s.rate < 1 || s.rate > 1000000 || (s.type & 0x8000) != 0)
        return std::nullopt;

    if (l.vorbis)
    {
        if ((std::int64_t) s.end > bank.smplBytes)
            return std::nullopt;
        l.dataStart = bank.smplPos + s.start;
        l.dataBytes = (std::int64_t) s.end - s.start;
        return l;
    }

    if ((std::int64_t) s.end > bank.smplBytes / 2)
        return std::nullopt;
    l.frames = (std::int64_t) s.end - s.start;
    l.dataStart = bank.smplPos + 2 * (std::int64_t) s.start;
    l.dataBytes = 2 * l.frames;
    if (bank.sm24Pos >= 0)
        l.lowStart = bank.sm24Pos + (std::int64_t) s.start;
    return l;
}

} // namespace agate::formats
