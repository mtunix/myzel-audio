#include "plugin/SongState.h"

#include "plugin/Parameters.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace halite::songState
{

using namespace dsp::blocks;

namespace
{
    // Saved with the session: never rename.
    const juce::Identifier detection { "detection" }, detectLow { "detectLow" }, detectHigh { "detectHigh" }, focus { "focus" }, stereo { "stereo" },
        key { "key" }, keyHpf { "keyHpf" }, nextId { "nextId" }, blocks { "blocks" }, outdated { "outdated" }, fade { "fade" }, curve { "curve" }, guard { "guard" };
    const juce::Identifier stretchTag { "Stretch" }, first { "first" }, count { "count" }, columns { "columns" };

    constexpr std::int64_t furthestColumn = 100 * mostColumns;
    constexpr double furthestSeconds = (double) furthestColumn * columnSeconds;
    constexpr std::uint32_t largestId = 0x7fffffff;

    // Numbers are written and read here, not by a library that asks the host's locale for the decimal point.
    void appendDecimal (std::string& text, double value, int decimals)
    {
        const auto scale = decimals == 6 ? 1000000 : 100;
        const auto n = (std::int64_t) std::llround (value * scale);
        if (n < 0)
            text += '-';
        const auto fraction = std::to_string (std::abs (n) % scale);
        text += std::to_string (std::abs (n) / scale);
        text += '.';
        text.append ((size_t) decimals - fraction.size(), '0');
        text += fraction;
    }

    std::optional<double> readDecimal (std::string_view text, int decimals)
    {
        const auto negative = ! text.empty() && text.front() == '-';
        if (negative)
            text.remove_prefix (1);

        std::int64_t n = 0;
        auto digits = 0, after = -1;
        for (const auto c : text)
        {
            if (c == '.' && after < 0)
            {
                after = 0;
                continue;
            }
            if (c < '0' || c > '9' || ++digits > 17 || (after >= 0 && ++after > decimals))
                return {};
            n = n * 10 + (c - '0');
        }
        if (digits == 0)
            return {};
        for (after = std::max (after, 0); after < decimals; ++after)
        {
            if (n > std::numeric_limits<std::int64_t>::max() / 10)
                return {};
            n *= 10;
        }
        // As the edits round, so the value is the very one that was saved.
        return (double) (negative ? -n : n) / (decimals == 6 ? 1.0e6 : 100.0);
    }

    /** Calls `word` for each part of `text` between separators; stops when it returns false. */
    template <typename Word>
    void split (std::string_view text, char separator, Word&& word)
    {
        while (! text.empty())
        {
            const auto end = std::min (text.find (separator), text.size());
            if (end > 0 && ! word (text.substr (0, end)))
                return;
            text.remove_prefix (std::min (end + 1, text.size()));
        }
    }

    bool takePrefix (std::string_view& text, std::string_view prefix)
    {
        if (text.substr (0, prefix.size()) != prefix)
            return false;
        text.remove_prefix (prefix.size());
        return true;
    }

    // "id start end level", then only what is not plain: "trim=-2.50 off hand edges found=1.000000,1.200000".
    void appendBlock (std::string& text, const Block& b)
    {
        text += std::to_string (b.id);
        for (const auto time : { b.start, b.end })
        {
            text += ' ';
            appendDecimal (text, time, 6);
        }
        text += ' ';
        appendDecimal (text, b.levelDb, 2);
        if (b.trimDb < 0.0f || b.trimDb > 0.0f)
        {
            text += " trim=";
            appendDecimal (text, b.trimDb, 2);
        }
        if (b.off)
            text += " off";
        if (b.byHand)
            text += " hand";
        if (b.edgesByHand)
            text += " edges";
        if (b.foundStart < b.start || b.foundStart > b.start || b.foundEnd < b.end || b.foundEnd > b.end)
        {
            text += " found=";
            appendDecimal (text, b.foundStart, 6);
            text += ',';
            appendDecimal (text, b.foundEnd, 6);
        }
        text += "; ";
    }

    std::optional<Block> readBlock (std::string_view text)
    {
        Block b;
        auto good = true;
        auto place = 0;
        auto found = false;
        const auto take = [&good] (auto& target, std::string_view word, int decimals)
        {
            const auto v = readDecimal (word, decimals);
            good = good && v.has_value();
            target = (std::remove_reference_t<decltype (target)>) v.value_or (0.0);
        };

        split (text, ' ', [&] (std::string_view word)
        {
            switch (place++)
            {
                case 0:
                {
                    auto id = 0.0;
                    take (id, word, 2);
                    good = good && id >= 1.0 && id <= (double) largestId;
                    b.id = good ? (std::uint32_t) id : 0;
                    break;
                }
                case 1: take (b.start, word, 6); break;
                case 2: take (b.end, word, 6); break;
                case 3: take (b.levelDb, word, 2); break;
                default:
                    if (word == "off")
                        b.off = true;
                    else if (word == "hand")
                        b.byHand = true;
                    else if (word == "edges")
                        b.edgesByHand = true;
                    else if (takePrefix (word, "trim="))
                        take (b.trimDb, word, 2);
                    else if (takePrefix (word, "found="))
                    {
                        const auto comma = std::min (word.find (','), word.size());
                        take (b.foundStart, word.substr (0, comma), 6);
                        take (b.foundEnd, word.substr (std::min (comma + 1, word.size())), 6);
                        found = true;
                    }
                    break;      // a newer version's word
            }
            return good;
        });

        if (! good || place < 4)
            return {};
        if (! found)
        {
            b.foundStart = b.start;
            b.foundEnd = b.end;
        }
        const auto isPlace = [] (double start, double end)
        { return std::abs (start) <= furthestSeconds && std::abs (end) <= furthestSeconds && end - start >= minBlockSeconds - 1.0e-6; };
        if (! isPlace (b.start, b.end) || ! isPlace (b.foundStart, b.foundEnd))
            return {};
        b.trimDb = std::clamp (b.trimDb, -trimLimitDb, trimLimitDb);
        b.levelDb = std::clamp (b.levelDb, -96.0f, 60.0f);
        return b;
    }

    // Every column's peak, then every column's S, each as the difference from the one before: a third smaller than the values.
    juce::String packed (const std::vector<Column>& source)
    {
        std::vector<std::uint8_t> bytes;
        bytes.reserve (2 * source.size());
        for (const auto member : { &Column::peak, &Column::sibilance })
        {
            std::uint8_t last = 0;
            for (const auto& c : source)
            {
                bytes.push_back ((std::uint8_t) (c.*member - last));
                last = c.*member;
            }
        }

        juce::MemoryOutputStream zipped;
        {
            juce::GZIPCompressorOutputStream gzip (zipped, 6);
            gzip.write (bytes.data(), bytes.size());
        }
        return juce::Base64::toBase64 (zipped.getData(), zipped.getDataSize());
    }

    std::vector<Column> unpacked (const juce::String& text, std::int64_t size)
    {
        juce::MemoryOutputStream zipped;
        if (! juce::Base64::convertFromBase64 (zipped, text))
            return {};

        // Grows with what comes out, not with what the count says.
        juce::MemoryInputStream source (zipped.getData(), zipped.getDataSize(), false);
        juce::GZIPDecompressorInputStream gzip (source);
        std::vector<std::uint8_t> bytes;
        std::array<std::uint8_t, 16384> chunk;
        const auto wanted = (size_t) (2 * size);
        while (bytes.size() < wanted)
        {
            const auto n = gzip.read (chunk.data(), (int) std::min (chunk.size(), wanted - bytes.size()));
            if (n <= 0)
                return {};
            bytes.insert (bytes.end(), chunk.begin(), chunk.begin() + n);
        }

        std::vector<Column> result ((size_t) size);
        auto at = bytes.begin();
        for (const auto member : { &Column::peak, &Column::sibilance })
        {
            std::uint8_t last = 0;
            for (auto& c : result)
                c.*member = last = (std::uint8_t) (last + *at++);
        }
        return result;
    }

    float readFloat (const juce::ValueTree& tree, const juce::Identifier& id, float low, float high)
    {
        const auto v = (double) tree.getProperty (id, 0.0);
        return std::isfinite (v) ? (float) std::clamp (v, (double) low, (double) high) : 0.0f;
    }

    template <typename Choice>
    Choice readChoice (const juce::ValueTree& tree, const juce::Identifier& id, int numChoices)
    {
        const auto v = (int) tree.getProperty (id, 0);
        return (Choice) (v >= 0 && v < numChoices ? v : 0);
    }

    std::int64_t readInt (const juce::ValueTree& tree, const juce::Identifier& id) { return (std::int64_t) (juce::int64) tree.getProperty (id, 0); }
}

juce::ValueTree write (const Song& song, const Song* earlier, const juce::ValueTree& written)
{
    juce::ValueTree tree (sessionKeys::song);
    const auto& c = song.conditions;
    tree.setProperty (detection, (int) c.detection, nullptr);
    tree.setProperty (detectLow, c.detectLowHz, nullptr);
    tree.setProperty (detectHigh, c.detectHighHz, nullptr);
    tree.setProperty (focus, c.focus, nullptr);
    tree.setProperty (stereo, (int) c.stereo, nullptr);
    tree.setProperty (key, (int) c.key, nullptr);
    tree.setProperty (keyHpf, c.keyHpfHz, nullptr);
    tree.setProperty (nextId, (juce::int64) song.nextId, nullptr);

    const auto& o = song.options;
    const Options usual;
    if (o.fadeMs != usual.fadeMs)
        tree.setProperty (fade, o.fadeMs, nullptr);
    if (o.curve != usual.curve)
        tree.setProperty (curve, (int) o.curve, nullptr);
    if (o.guardMs != usual.guardMs)
        tree.setProperty (guard, o.guardMs, nullptr);

    std::string text;
    for (const auto& b : song.blocks)
        appendBlock (text, b);
    tree.setProperty (blocks, juce::String (text).trimEnd(), nullptr);

    if (! song.outdated.empty())
    {
        text.clear();
        for (const auto& old : song.outdated)
            text += std::to_string (old.firstColumn) + " " + std::to_string (old.endColumn) + (old.otherUnit ? " unit; " : "; ");
        tree.setProperty (outdated, juce::String (text).trimEnd(), nullptr);
    }

    for (size_t i = 0; i < song.stretches.size(); ++i)
    {
        const auto& s = song.stretches[i];
        const auto isSame = earlier != nullptr && i < earlier->stretches.size() && earlier->stretches[i] == s;
        tree.appendChild (juce::ValueTree (stretchTag, { { first, (juce::int64) s.firstColumn },
                                                         { count, (juce::int64) s.columns.size() },
                                                         { columns, isSame ? written.getChild ((int) i)[columns] : juce::var (packed (s.columns)) } }),
                          nullptr);
    }
    return tree;
}

Song read (const juce::ValueTree& tree)
{
    Song song;
    if (! tree.isValid())
        return song;

    auto& c = song.conditions;
    c.detection = readChoice<Detection> (tree, detection, numDetections);
    c.detectLowHz = readFloat (tree, detectLow, 0.0f, 1.0e6f);
    c.detectHighHz = readFloat (tree, detectHigh, 0.0f, 1.0e6f);
    c.focus = readFloat (tree, focus, 0.0f, 1.0f);
    c.stereo = readChoice<StereoMode> (tree, stereo, numStereoModes);
    c.key = readChoice<KeySource> (tree, key, numKeySources);
    c.keyHpfHz = readFloat (tree, keyHpf, 0.0f, 1.0e6f);

    const Options usual;
    song.options = Options { (int) tree.getProperty (fade, usual.fadeMs), readChoice<FadeCurve> (tree, curve, numFadeCurves), (int) tree.getProperty (guard, usual.guardMs) }.valid();

    std::int64_t total = 0;
    for (const auto& child : tree)
    {
        const auto from = readInt (child, first), size = readInt (child, count);
        if (! child.hasType (stretchTag) || size <= 0 || size > mostColumns - total || std::abs ((double) from) > (double) furthestColumn)
            continue;
        if (auto data = unpacked (child[columns].toString(), size); ! data.empty())
        {
            total += size;
            song.stretches.push_back ({ from, std::move (data) });
        }
    }
    std::stable_sort (song.stretches.begin(), song.stretches.end(), [] (const Stretch& a, const Stretch& b) { return a.firstColumn < b.firstColumn; });
    std::vector<Stretch> apart;
    for (auto& s : song.stretches)
        if (apart.empty() || s.firstColumn > apart.back().endColumn())
            apart.push_back (std::move (s));
    song.stretches = std::move (apart);

    std::vector<Block> found;
    split (tree[blocks].toString().toStdString(), ';', [&] (std::string_view text)
    {
        if (const auto b = readBlock (text))
            found.push_back (*b);
        return found.size() < (size_t) mostBlocks;
    });
    std::stable_sort (found.begin(), found.end(), [] (const Block& a, const Block& b) { return a.start < b.start; });
    std::set<std::uint32_t> ids;
    for (const auto& b : found)
        if ((song.blocks.empty() || b.start >= song.blocks.back().end) && ids.insert (b.id).second)
            song.blocks.push_back (b);
    const auto next = readInt (tree, nextId);
    song.nextId = std::max (next > 0 && next <= (std::int64_t) largestId ? (std::uint32_t) next : 1, ids.empty() ? 1 : *ids.rbegin() + 1);

    split (tree[outdated].toString().toStdString(), ';', [&] (std::string_view text)
    {
        std::array<double, 2> range {};
        auto place = 0;
        auto good = true, unit = false;
        split (text, ' ', [&] (std::string_view word)
        {
            if (place < 2)
            {
                const auto v = readDecimal (word, 2);
                good = v.has_value() && std::abs (*v) <= (double) (furthestColumn + mostColumns);
                range[(size_t) place] = v.value_or (0.0);
            }
            unit = unit || word == "unit";
            ++place;
            return good;
        });
        const auto from = (std::int64_t) range[0], to = (std::int64_t) range[1];
        if (good && place >= 2 && to > from && (song.outdated.empty() || from >= song.outdated.back().endColumn))
            song.outdated.push_back ({ from, to, unit });
        return song.outdated.size() < (size_t) mostBlocks;
    });
    return song;
}

} // namespace halite::songState
