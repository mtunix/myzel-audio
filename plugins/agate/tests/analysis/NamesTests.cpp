// The file-name grammar, the per-drop convention vote and the root order (src/dsp/analysis/NOTES.md,
// File names, Where the root key comes from).

#include "dsp/analysis/Drop.h"
#include "dsp/analysis/Names.h"

#include <catch2/catch_test_macros.hpp>

using namespace agate::analysis;

namespace
{
    PitchResult confidentAt (int key)
    {
        PitchResult p;
        p.voiced = p.confident = true;
        p.rootKey = key;
        p.fineTune = -2.5f;
        return p;
    }

    DropFile named (const char* name, std::optional<int> analysed = std::nullopt)
    {
        DropFile f;
        f.name = name;
        if (analysed)
            f.pitch = confidentAt (*analysed);
        return f;
    }
}

TEST_CASE ("Note names give both conventions", "[analysis][names]")
{
    const struct
    {
        const char* name;
        int c3, c4;
    } cases[] = {
        { "PSBassoon_A#0_v1_1.wav", 34, 22 },
        { "Sum_SHTrumpet_sus_C3_v3_rr1.wav", 60, 48 },
        { "UR1_C3_f_RR2.wav", 60, 48 },
        { "Bb2.aif", 58, 46 },
        { "eb3.wav", 63, 51 },
        { "Fs3.flac", 66, 54 },
        { "C#4.wav", 73, 61 },
        { "Toy Xylo C2.wav", 48, 36 },
        { "Pad_C-1.wav", 12, 0 },
        { "Lead G\xe2\x99\xaf" "2.wav", 56, 44 },
        { "Horn B\xe2\x99\xad" "1.wav", 46, 34 },
    };
    for (const auto& c : cases)
    {
        INFO (c.name);
        const auto p = parseName (juce::String::fromUTF8 (c.name));
        REQUIRE (p.note.has_value());
        CHECK (p.note->c3 == c.c3);
        CHECK (p.note->c4 == c.c4);
    }
}

TEST_CASE ("Numbers and dynamic marks", "[analysis][names]")
{
    CHECK (parseName ("kick 60.wav").numbers == std::vector<int> { 60 });
    CHECK (parseName ("Piano_060.wav").numbers == std::vector<int> { 60 });
    CHECK (parseName ("Snare_04.wav").numbers.empty());
    CHECK_FALSE (parseName ("Snare_04.wav").note.has_value());
    CHECK (parseName ("068-049-025.wav").numbers == std::vector<int> { 68, 49, 25 });
    CHECK (parseName ("Piano C4 vel 100.wav").dynamic == DynamicMark { DynamicMark::Kind::vel, 100 });
    CHECK (parseName ("Piano C4 vel 100.wav").numbers.empty());

    CHECK (parseName ("PSBassoon_A#0_v1_1.wav").dynamic == DynamicMark { DynamicMark::Kind::v, 1 });
    CHECK (parseName ("UR1_C3_f_RR2.wav").dynamic == DynamicMark { DynamicMark::Kind::letters, 5 });
    CHECK (parseName ("Str_ppp_C3.wav").dynamic == DynamicMark { DynamicMark::Kind::letters, 0 });
    CHECK (parseName ("Str_Vel3_C3.wav").dynamic == DynamicMark { DynamicMark::Kind::vel, 3 });
    CHECK (parseName ("Str_L2_C3.wav").dynamic == DynamicMark { DynamicMark::Kind::l, 2 });
    CHECK_FALSE (parseName ("RR2_sus.wav").dynamic.has_value());
    // `s` is a sharp only before the octave digit; "sus" and a bare letter are no notes.
    CHECK_FALSE (parseName ("Cs_sus_f.wav").note.has_value());
    CHECK_FALSE (parseName ("Ab.wav").note.has_value());
}

TEST_CASE ("The drop votes the octave convention from confident analysis", "[analysis][names]")
{
    // A C4 = 60 library: each analysed key matches the c4 reading.
    std::vector<DropFile> drop { named ("Vln_G3.wav", 55), named ("Vln_A3.wav", 57), named ("Vln_C4.wav", 60), named ("Vln_D4.wav") };
    CHECK (voteNameShift (drop, MiddleC::c3) == shiftOf (MiddleC::c4));
    const auto keys = resolveNameKeys (drop, MiddleC::c3);
    CHECK (keys[3] == 62);

    // Fewer than three voters: the setting decides.
    drop.resize (2);
    CHECK (voteNameShift (drop, MiddleC::c3) == shiftOf (MiddleC::c3));
    CHECK (voteNameShift (drop, MiddleC::c4) == shiftOf (MiddleC::c4));
}

TEST_CASE ("Names whole octaves off both conventions follow the pitch only when three quarters agree", "[analysis][names]")
{
    // eb3 is 63 or 51; sung at 39.
    std::vector<DropFile> drop { named ("vowel_a_eb3.wav", 39), named ("vowel_a_f3.wav", 41), named ("vowel_a_g3.wav", 43), named ("vowel_a_bb3.wav"),
                                 named ("vowel_o_eb3.wav", 39), named ("vowel_o_f3.wav", 41), named ("vowel_o_g3.wav", 43), named ("vowel_o_bb3.wav", 46),
                                 named ("vowel_o_c4.wav", 48) };
    for (const auto setting : { MiddleC::c3, MiddleC::c4 })
    {
        CHECK (voteNameShift (drop, setting) == -24);
        const auto keys = resolveNameKeys (drop, setting);
        CHECK (keys[0] == 39);
        CHECK (keys[3] == 46);
    }
    CHECK_FALSE (chooseRoots (drop, {})[0].disagree);

    // An octave error in the analysis of one file does not move the others.
    drop[3] = named ("vowel_a_bb3.wav", 58);
    CHECK (voteNameShift (drop, MiddleC::c3) == -24);
    CHECK (chooseRoots (drop, {})[3].rootKey == 46);
    CHECK (chooseRoots (drop, {})[3].disagree);

    // Eight of eleven is not enough, nor are seven files, nor a shift that is not whole octaves.
    drop.push_back (named ("vowel_a_c4.wav", 60));
    drop.push_back (named ("vowel_a_d4.wav", 62));
    CHECK (voteNameShift (drop, MiddleC::c3) == shiftOf (MiddleC::c4));
    drop.resize (8);
    CHECK (voteNameShift (drop, MiddleC::c3) == shiftOf (MiddleC::c4));
    drop[3] = named ("vowel_a_bb3.wav");
    CHECK (voteNameShift (drop, MiddleC::c3) == shiftOf (MiddleC::c3));
    std::vector<DropFile> fifth;
    for (int octave = 1; octave <= 4; ++octave)
        for (const auto& [letter, key] : { std::pair { "c", 43 }, std::pair { "d", 45 }, std::pair { "e", 47 } })
            fifth.push_back (named (("a_" + juce::String (letter) + juce::String (octave) + ".wav").toRawUTF8(), key + 12 * (octave - 1)));
    CHECK (voteNameShift (fifth, MiddleC::c3) == shiftOf (MiddleC::c3));

    // A name above the last key in one reading still counts, and one the shift takes off the keyboard gives no key.
    const std::vector<DropFile> high { named ("a_g#8.wav", 104), named ("a_a3.wav", 45), named ("a_b3.wav", 47), named ("a_c-1.wav"),
                                       named ("a_c3.wav", 36), named ("a_d3.wav", 38), named ("a_e3.wav", 40), named ("a_f3.wav", 41), named ("a_g3.wav", 43) };
    CHECK (voteNameShift (high, MiddleC::c3) == -24);
    CHECK (resolveNameKeys (high, MiddleC::c3)[0] == 104);
    CHECK_FALSE (resolveNameKeys (high, MiddleC::c3)[3].has_value());
}

TEST_CASE ("A number is a root when it is the name's only one, or a numbered key set's varying token", "[analysis][names]")
{
    // A lone number needs a confident analysis to confirm it, or a numbered set across the drop.
    CHECK_FALSE (resolveNameKeys ({ named ("Piano_060.wav") }, MiddleC::c3)[0].has_value());
    CHECK (resolveNameKeys ({ named ("Piano_060.wav", 60) }, MiddleC::c3)[0] == 60);

    // Analysis disagreeing by more than a semitone rejects the number.
    const std::vector<DropFile> rejected { named ("Organ_012.wav", 48) };
    CHECK_FALSE (resolveNameKeys (rejected, MiddleC::c3)[0].has_value());

    const std::vector<DropFile> set { named ("Kit_01_036_x.wav"), named ("Kit_01_038_x.wav"), named ("Kit_01_042_x.wav") };
    const auto keys = resolveNameKeys (set, MiddleC::c3);
    CHECK (keys[0] == 36);
    CHECK (keys[2] == 42);

    // NSynth: pitch and velocity both vary, so no single position names the key.
    const std::vector<DropFile> nsynth { named ("068-049-025.wav"), named ("068-050-025.wav"), named ("068-049-050.wav") };
    CHECK_FALSE (resolveNameKeys (nsynth, MiddleC::c3)[0].has_value());
}

TEST_CASE ("The root comes from the first valid source in the user's order", "[analysis][names]")
{
    DropFile f = named ("Horn_C3.wav", 49);
    f.header.unityNote = 50;
    f.header.fineTune = 12.0f;

    Options o;
    auto c = chooseRoots ({ f }, o)[0];
    CHECK (c.source == RootSource::header);
    CHECK (c.rootKey == 50);
    CHECK (juce::exactlyEqual (c.fineTune, 12.0f));
    CHECK_FALSE (c.disagree);
    CHECK (c.nameKey == 60);
    CHECK (c.analysisKey == 49);

    o.rootOrder = { RootSource::name, RootSource::header, RootSource::analysis };
    c = chooseRoots ({ f }, o)[0];
    CHECK (c.source == RootSource::name);
    CHECK (c.rootKey == 60);
    CHECK (juce::exactlyEqual (c.fineTune, 0.0f));
    CHECK (c.disagree);

    o.rootOrder = { RootSource::analysis, RootSource::name, RootSource::header };
    c = chooseRoots ({ f }, o)[0];
    CHECK (c.source == RootSource::analysis);
    CHECK (c.rootKey == 49);
    CHECK (juce::exactlyEqual (c.fineTune, -2.5f));

    // Nothing valid: root 60, and an unconfident analysis is marked.
    DropFile bare;
    bare.name = "noise.wav";
    bare.pitch = PitchResult {};
    c = chooseRoots ({ bare }, Options {})[0];
    CHECK_FALSE (c.source.has_value());
    CHECK (c.rootKey == 60);
    CHECK (c.unconfident);
}

TEST_CASE ("Chromatic key ranges meet at the midpoints", "[analysis][names]")
{
    const auto r = chromaticKeyRanges ({ 64, 60, 67, 60 });
    CHECK (r[1] == agate::engine::IntRange { 0, 62 });
    CHECK (r[0] == agate::engine::IntRange { 63, 65 });
    CHECK (r[2] == agate::engine::IntRange { 66, 127 });
    CHECK (r[3] == r[1]);
}

TEST_CASE ("Tempo, take and copy numbers never become roots", "[analysis][names]")
{
    CHECK (parseName ("Drum Loop 120 BPM.wav").numbers.empty());
    CHECK (parseName ("BPM 96 groove.wav").numbers.empty());
    CHECK (parseName ("Take 12.wav").numbers.empty());
    CHECK (parseName ("Snare 2 (Copy 12).wav").numbers.empty());
    CHECK (parseName ("Hat_RR_14.wav").numbers.empty());

    // Unconfirmed lone numbers: a drop of unpitched files keeps root 60 rather than a stray count.
    Options o;
    for (const auto* name : { "Drum Loop 120 BPM.wav", "Kick_01_100.wav", "Take 12.wav", "Snare 2 (Copy 12).wav", "dir.with.dots/Kick 60" })
    {
        const auto c = chooseRoots ({ named (name) }, o)[0];
        CHECK_FALSE (c.nameKey.has_value());
        CHECK_FALSE (c.source.has_value());
        CHECK (c.rootKey == 60);
    }

    // A numbered set still names its keys.
    const auto keys = resolveNameKeys ({ named ("Kick 36.wav"), named ("Kick 38.wav") }, MiddleC::c3);
    CHECK (keys[0] == 36);
    CHECK (keys[1] == 38);
}
