/*
    Inkcap's tooltips (ui/Texts.h): the seed line's tip follows its clock, and every tip reads as
    plain sentences, the text screen readers get.
*/

#include "ui/Texts.h"

#include <catch2/catch_test_macros.hpp>

namespace tips = inkcap::ui::tips;
using myzel::ui::Tip;

namespace
{
    std::vector<Tip> everyTip()
    {
        return { tips::seed (true), tips::seed (false), tips::preset(), tips::presets(), tips::ab(),        tips::undo(),
                 tips::bypass(),    tips::settings(),   tips::lock(),   tips::reroll(),  tips::mixLockOff(), tips::mixLockOn() };
    }
}

TEST_CASE ("Tips: the seed line's tip is tagged with its clock", "[tips]")
{
    const auto sync = tips::seed (true), free = tips::seed (false);

    CHECK (sync.title == "Seed");
    CHECK (sync.tag == "Sync");
    CHECK (free.tag == "Free");
    CHECK (sync.description == free.description);
    CHECK (sync.context != free.context);

    CHECK (sync.toPlainText()
           == "Sync. The seed behind the chaos: the same seed gives the same glitches. "
              "Click for the seed menu: copy, paste, type a word or go back to an earlier seed. "
              "Inkcap follows your song position, so the glitches land on the same bars every play. Manual: Seeds.");
    CHECK (free.toPlainText()
           == "Free. The seed behind the chaos: the same seed gives the same glitches. "
              "Click for the seed menu: copy, paste, type a word or go back to an earlier seed. "
              "The transport is stopped, or this is the Standalone, so the grid runs on its own. Manual: Seeds.");
}

TEST_CASE ("Tips: every tip has a title and reads as plain sentences", "[tips]")
{
    for (const auto& tip : everyTip())
    {
        INFO (tip.title);
        const auto plain = tip.toPlainText();

        CHECK (tip.title.isNotEmpty());
        CHECK_FALSE (tip.isPlain());
        CHECK_FALSE (tip.withManual ({}).toPlainText().contains (tip.title + "."));   // the Manual line may name a section after it
        CHECK_FALSE (plain.contains (Tip::markupHeader));
        CHECK_FALSE (plain.containsAnyOf ("\n\t"));
        CHECK_FALSE (plain.contains (".."));
        CHECK (plain.endsWithChar ('.'));
        CHECK (Tip::fromMarkup (tip.toMarkup()) == tip);
    }
}

TEST_CASE ("Tips: toggles leave On and Off to the key, and second actions stay in the text", "[tips]")
{
    for (const auto& tip : { tips::bypass(), tips::lock(), tips::mixLockOff(), tips::mixLockOn() })
    {
        INFO (tip.title);
        CHECK (tip.state == Tip::State::button);
        CHECK_FALSE (tip.toPlainText().startsWith ("On"));
        CHECK_FALSE (tip.toPlainText().startsWith ("Off"));
    }

    CHECK (tips::bypass().toPlainText() == "Hear your dry sound, kept in time. Manual: Mix, Output, Bypass, Match and tempo.");
    CHECK (tips::undo().toPlainText() == "Undo the last change. Right-click to redo. Manual: Presets.");
    CHECK (tips::ab().toPlainText() == "Switch between two settings to compare them. Right-click to copy this one to the other. Manual: Presets.");
    CHECK (tips::reroll().toPlainText() == "Roll a new seed: different glitches and wobble, with the same settings. Earlier seeds stay in the seed menu. Manual: Seeds.");
    CHECK (tips::mixLockOff().toPlainText() == "Keep Mix where it is when you change presets or switch A/B. Useful on a send. Manual: Mix, Output, Bypass, Match and tempo.");
    CHECK (tips::mixLockOn().toPlainText() == "Mix is locked: presets and A/B won't change it. Click to unlock. Manual: Mix, Output, Bypass, Match and tempo.");
}
