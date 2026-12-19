// The SFZ text layer (src/formats/NOTES.md, Import, SFZ, Parsing): where values end, comments,
// #define and #include with their guards, inheritance, note names.

#include "formats/SfzParser.h"

#include <catch2/catch_test_macros.hpp>

#include <map>

using namespace agate::formats;

namespace
{
    const juce::File top = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("sfz-parser/top.sfz");

    /** A reader over in-memory files, keyed by path relative to top's folder. */
    sfz::FileReader memory (std::map<std::string, std::string> files)
    {
        return [files = std::move (files)] (const juce::File& f) -> std::optional<std::string>
        {
            const auto rel = f.getRelativePathFrom (top.getParentDirectory()).replaceCharacter ('\\', '/').toStdString();
            if (const auto it = files.find (rel); it != files.end())
                return it->second;
            return std::nullopt;
        };
    }

    /** The value of an opcode in force for region r, or "" when none. */
    std::string valueOf (const sfz::Parsed& p, size_t r, const std::string& name)
    {
        for (auto d : p.regions.at (r).definitions)
            if (p.definitions[(size_t) d].name == name)
                return p.definitions[(size_t) d].value;
        return {};
    }

    bool hasItem (const sfz::Parsed& p, const std::string& code)
    {
        for (const auto& i : p.items)
            if (i.code == code)
                return true;
        return false;
    }
}

TEST_CASE ("SFZ values end at the next opcode, header, directive or comment", "[sfz][parser]")
{
    const auto p = sfz::parse ("<region> sample=My Piano C4.wav lokey=60 hikey=62\n"
                               "<region>sample=a.wav// comment\n"
                               "<region>sample=b.wav/* block */key=c#4<region>sample=c d.wav   \n"
                               "<region>sample=e.wav #define $X 5\n",
                               top, memory ({}));
    REQUIRE (p.regions.size() == 5);
    CHECK (valueOf (p, 0, "sample") == "My Piano C4.wav");
    CHECK (valueOf (p, 0, "hikey") == "62");
    CHECK (valueOf (p, 1, "sample") == "a.wav");
    CHECK (valueOf (p, 2, "sample") == "b.wav");
    CHECK (valueOf (p, 2, "key") == "c#4");
    CHECK (valueOf (p, 3, "sample") == "c d.wav");
    CHECK (valueOf (p, 4, "sample") == "e.wav");
}

// The committed corpus is stored with LF endings; libraries in the wild are often CRLF.
TEST_CASE ("SFZ reads CRLF line endings as it reads LF ones", "[sfz][parser]")
{
    const std::string lf = "<group> lovel=1 // soft\n"
                           "#define $KEY 60\n"
                           "<region> sample=My Piano C4.wav key=$KEY\n"
                           "<region>sample=b.wav /* block */\n";
    std::string crlf;
    for (const auto c : lf)
        crlf += c == '\n' ? std::string ("\r\n") : std::string (1, c);

    const auto a = sfz::parse (lf, top, memory ({}));
    const auto b = sfz::parse (crlf, top, memory ({}));
    REQUIRE (a.regions.size() == 2);
    REQUIRE (b.regions.size() == a.regions.size());
    CHECK (b.items.size() == a.items.size());
    for (size_t r = 0; r < a.regions.size(); ++r)
        for (const auto* name : { "sample", "key", "lovel" })
            CHECK (valueOf (b, r, name) == valueOf (a, r, name));
    CHECK (valueOf (b, 0, "sample") == "My Piano C4.wav");
    CHECK (valueOf (b, 0, "key") == "60");
    CHECK (valueOf (b, 1, "lovel") == "1");
}

TEST_CASE ("SFZ inheritance runs global, master, group, region; a new header clears the ones below", "[sfz][parser]")
{
    const auto p = sfz::parse ("<global> volume=-3 pan=10\n"
                               "<master> volume=-6\n"
                               "<group> volume=-9 lokey=1\n"
                               "<region> sample=a.wav\n"
                               "<group> hikey=5\n"
                               "<region> sample=b.wav volume=1\n"
                               "<master>\n"
                               "<region> sample=c.wav\n"
                               "<global>\n"
                               "<region> sample=d.wav\n",
                               top, memory ({}));
    REQUIRE (p.regions.size() == 4);
    CHECK (valueOf (p, 0, "volume") == "-9");
    CHECK (valueOf (p, 0, "pan") == "10");
    CHECK (valueOf (p, 1, "volume") == "1");
    CHECK (valueOf (p, 1, "lokey").empty());
    CHECK (valueOf (p, 1, "hikey") == "5");
    CHECK (valueOf (p, 2, "volume") == "-3");
    CHECK (valueOf (p, 2, "hikey").empty());
    CHECK (valueOf (p, 3, "pan").empty());
    CHECK (p.regions[0].scope != p.regions[1].scope);
}

TEST_CASE ("SFZ #define takes the first word and expands names and values; the shortest name matches", "[sfz][parser]")
{
    const auto p = sfz::parse ("#define $KEY 36 extra words\n"
                               "#define $K 40\n"
                               "#define $OP hikey\n"
                               "<region> sample=a.wav lokey=$KEY $OP=$K\n"
                               "<region> sample=$KX.wav\n",
                               top, memory ({}));
    REQUIRE (p.regions.size() == 2);
    // $KEY: the shortest defined name that matches is $K, so `$KEY` reads `40EY`.
    CHECK (valueOf (p, 0, "lokey") == "40EY");
    CHECK (valueOf (p, 0, "hikey") == "40");
    CHECK (valueOf (p, 1, "sample") == "40X.wav");
}

TEST_CASE ("SFZ #include pastes files relative to the top-level folder, refuses cycles, depth and missing files", "[sfz][parser]")
{
    const auto p = sfz::parse ("#include \"a/one.sfzh\"\n#include \"missing.sfzh\"\n#include \"loop.sfzh\"\n",
                               top,
                               memory ({ { "a/one.sfzh", "<region> sample=one.wav\n#include \"two.sfzh\"\n" },
                                         { "two.sfzh", "<region> sample=two.wav\n" },
                                         { "loop.sfzh", "#include \"loop.sfzh\"\n<region> sample=loop.wav\n" } }));
    REQUIRE (p.regions.size() == 3);
    CHECK (valueOf (p, 0, "sample") == "one.wav");
    CHECK (valueOf (p, 1, "sample") == "two.wav");
    CHECK (hasItem (p, "missingInclude"));
    CHECK (hasItem (p, "includeCycle"));

    std::map<std::string, std::string> deep;
    for (int i = 0; i < 40; ++i)
        deep["d" + std::to_string (i) + ".sfzh"] = "<region> sample=x.wav\n#include \"d" + std::to_string (i + 1) + ".sfzh\"\n";
    const auto d = sfz::parse ("#include \"d0.sfzh\"\n", top, memory (deep));
    CHECK (hasItem (d, "includeDepth"));
    CHECK (d.regions.size() == 32);
}

TEST_CASE ("SFZ default_path, note names and <curve>", "[sfz][parser]")
{
    const auto p = sfz::parse ("<control> default_path=Samples\\Piano\\ note_offset=-12\n"
                               "<curve> curve_index=7 v000=0 v063=1 v127=0.5\n"
                               "<region> sample=x.wav\n",
                               top, memory ({}));
    REQUIRE (p.regions.size() == 1);
    CHECK (p.regions[0].defaultPath == "Samples/Piano/");
    CHECK (p.regions[0].keyOffset == -12);
    REQUIRE (p.curves.count (7) == 1);
    CHECK (juce::exactlyEqual (p.curves.at (7)[63], 1.0f));
    CHECK (juce::exactlyEqual (p.curves.at (7)[127], 0.5f));
    CHECK (std::abs (p.curves.at (7)[95] - 0.75f) < 0.01f);

    CHECK (sfz::parseKey ("c4") == 60);
    CHECK (sfz::parseKey ("C#4") == 61);
    CHECK (sfz::parseKey ("db4") == 61);
    CHECK (sfz::parseKey ("c-1") == 0);
    CHECK (sfz::parseKey ("g9") == 127);
    CHECK (sfz::parseKey ("b3") == 59);
    CHECK (sfz::parseKey ("-1") == -1);
    CHECK (sfz::parseKey ("x") == std::nullopt);
    CHECK (sfz::parseNumber (".5") == 0.5);
    CHECK (sfz::parseNumber ("+3dB") == 3.0);
    CHECK (sfz::parseNumber ("1e2") == 100.0);
    CHECK (sfz::parseNumber ("abc") == std::nullopt);
}
