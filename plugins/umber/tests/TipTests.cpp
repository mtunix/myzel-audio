/*
    Umber's tooltips (ui/Texts.h): the circuit tips built from the circuit table, and the plain
    text screen readers get from the tips that have more than a description.
*/

#include "plugin/Parameters.h"
#include "ui/Texts.h"

#include <catch2/catch_test_macros.hpp>

using myzel::ui::Tip;
namespace tips = umber::ui::tips;

TEST_CASE ("Tips: a circuit's tip is its note, tagged Circuit, with what it is good on", "[tips]")
{
    for (int i = 0; i < 5; ++i)
    {
        const auto tip = umber::ui::circuitTip (i);
        const auto note = umber::ui::circuitDescription (i);
        INFO (note);

        CHECK (tip.title == umber::params::modelNames()[i]);
        CHECK (tip.tag == tips::circuitTag);
        CHECK (tip.icon == Tip::Icon::none);
        CHECK (note.startsWith (tip.description + " Good "));
        CHECK (tip.goodFor.size() >= 2);

        // The tags are the note's last sentence, in its order.
        const auto goodOn = note.fromFirstOccurrenceOf (tip.description, false, false).toLowerCase();
        auto from = 0;
        for (const auto& tag : tip.goodFor)
        {
            const auto at = goodOn.indexOf (from, tag.toLowerCase());
            CHECK (at > from);
            from = juce::jmax (from, at);
        }
    }

    CHECK (umber::ui::circuitTip (0).toPlainText()
           == "Circuit. Tube amp into tape. The gentlest: soft and rounded, and the highs soften as you push. Good for mix bus and drums. Manual: The circuits.");
    CHECK (umber::ui::circuitTip (4).toPlainText()
           == "Circuit. A triode slamming a power pentode. Aggressive; it gates and sputters when pushed hard. "
              "Good for effects, leads and parallel crunch. Manual: The circuits.");
    CHECK (umber::ui::circuitTip (5).isPlain());
    CHECK (umber::ui::circuitDescription (5).isEmpty());
}

TEST_CASE ("Tips: plain text reads as sentences", "[tips]")
{
    CHECK (tips::drive().toPlainText()
           == "How hard you push the circuit. Around 3 is subtle, 6 obvious, 10 heavy. Drag, Shift-drag for fine, double-click to reset. Manual: Drive section (centre).");
    CHECK (tips::midDrive().toPlainText()
           == "Stereo M/S. How hard you push the centre; it drives the sides too, adjusted by Side. "
              "Drag, Shift-drag for fine, double-click to reset. Manual: Drive section (centre).");
    CHECK (tips::catchesAt (tips::sideDrive(), tips::catchesAt0dB).toPlainText()
           == "Stereo M/S. An offset from Drive in dB: drive the sides harder than the centre for a denser, wider image, "
              "or softer to keep them clean. 0 drives both the same, and a double-click returns there. Catches at 0 dB, double-click to reset. Manual: Drive section (centre).");
    CHECK (tips::sideDrive().withGesture (Tip::Gesture::reset).toPlainText().contains ("0 drives both the same, and a double-click returns there. Double-click to reset."));
    CHECK (tips::catchesAt (tips::tone(), tips::catchesAtFlat).toPlainText()
           == "A gentle tilt after the circuit, darker or brighter. Catches at Flat, double-click to reset. Manual: EQ (bottom left).");
    CHECK (tips::stereo().toPlainText()
           == "What gets saturated. L/R: Everything. Mid: Only the centre; the image stays steady. Side: Only the sides, for width. "
              "M/S: Both, each with its own drive. Manual: Into the circuit (top left).");

    // A toggle's state is the key's to report: never in the plain text.
    CHECK (tips::weight().toPlainText() == "Add a resonant bump at the Low Cut frequency. Only works with Low Cut on. Manual: EQ (bottom left).");
    CHECK (tips::bypass().toPlainText() == "Bypass the saturation. With Auto on, the comparison is level-matched. Manual: Header.");
}

TEST_CASE ("Tips: every tip has a title, and a toggle's tag follows the key", "[tips]")
{
    for (const auto& t : { tips::drive(), tips::midDrive(), tips::sideDrive(), tips::slam(), tips::stereo(), tips::emphasis(),
                           tips::bias(), tips::lowCut(), tips::weight(), tips::highCut(), tips::tone(), tips::mix(), tips::output(),
                           tips::autoGain(), tips::delta(), tips::meter(), tips::meters(), tips::bypass(), tips::settings(),
                           tips::mixLockOff(), tips::mixLockOn() })
    {
        CHECK (t.title.isNotEmpty());
        CHECK (t.description.isNotEmpty());
        CHECK_FALSE (t.isPlain());
    }

    for (const auto& t : { tips::slam(), tips::weight(), tips::autoGain(), tips::delta(), tips::bypass(), tips::mixLockOff(), tips::mixLockOn() })
        CHECK (t.state == Tip::State::button);
}
