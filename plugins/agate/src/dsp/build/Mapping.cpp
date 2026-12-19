#include "dsp/build/Mapping.h"

#include <algorithm>

namespace agate::build
{

bool isBlackKey (int key) noexcept
{
    switch (((key % 12) + 12) % 12)
    {
        case 1: case 3: case 6: case 8: case 10: return true;
        default: return false;
    }
}

std::vector<int> keySequence (int startKey, int count, engine::SliceKeyMode mode)
{
    std::vector<int> keys;
    if (count <= 0)
        return keys;

    keys.reserve ((size_t) std::min (count, engine::numKeys));

    for (int key = std::max (0, startKey); key < engine::numKeys && (int) keys.size() < count; ++key)
    {
        if (mode == engine::SliceKeyMode::white && isBlackKey (key))
            continue;
        if (mode == engine::SliceKeyMode::black && ! isBlackKey (key))
            continue;
        keys.push_back (key);
    }

    return keys;
}

bool naturalLess (const juce::String& a, const juce::String& b)
{
    auto pa = a.getCharPointer(), pb = b.getCharPointer();

    while (! pa.isEmpty() && ! pb.isEmpty())
    {
        if (pa.isDigit() && pb.isDigit())
        {
            auto ea = pa, eb = pb;
            while (*ea == '0' && (ea + 1).isDigit())
                ++ea;
            while (*eb == '0' && (eb + 1).isDigit())
                ++eb;

            auto sa = ea, sb = eb;
            int la = 0, lb = 0;
            while (ea.isDigit()) { ++ea; ++la; }
            while (eb.isDigit()) { ++eb; ++lb; }

            if (la != lb)
                return la < lb;

            for (; sa != ea; ++sa, ++sb)
                if (*sa != *sb)
                    return *sa < *sb;

            pa = ea;
            pb = eb;
            while (pa.isDigit()) ++pa;
            while (pb.isDigit()) ++pb;
            continue;
        }

        const auto ca = juce::CharacterFunctions::toLowerCase (*pa);
        const auto cb = juce::CharacterFunctions::toLowerCase (*pb);
        if (ca != cb)
            return ca < cb;

        ++pa;
        ++pb;
    }

    if (pa.isEmpty() != pb.isEmpty())
        return pa.isEmpty();

    return a < b;
}

juce::String countOf (int n, const juce::String& singular, const juce::String& plural)
{
    return juce::String (n) + " " + (n == 1 ? singular : plural);
}

} // namespace agate::build
