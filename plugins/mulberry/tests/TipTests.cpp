/*
    The kit's structured tooltips (common/ui/Tip.h), tested here as the kit has no suite of its
    own: markup round trip, the plain text screen readers get, and how a component carries both.
*/

#include "common/ui/KitLookAndFeel.h"
#include "common/ui/Tip.h"
#include "ui/PanelController.h"
#include "ui/Texts.h"

#include <catch2/catch_test_macros.hpp>

using myzel::ui::Tip;
using Gesture = Tip::Gesture;

namespace
{
    Tip everySection()
    {
        return Tip ("What gets saturated.\nA second line; a tab\there, a backslash \\ and \"quotes\".")
            .withTitle ("Stereo: L/R")
            .withTag ("Electronic machine", Tip::Icon::chip)
            .withContext ("The image stays steady.")
            .withDragGestures()
            .withGesture (Gesture::catches, "0 dB")
            .withGesture (Gesture::advanced, "Fine-tune")
            .withGesture (Gesture::type, "375 ms or 1/8D")
            .withGoodFor ({ "vocals", "snare", "clean guitar" })
            .withChoice ("L/R", "Everything.")
            .withChoice ("M/S", "Both, each with its own drive.");
    }
}

TEST_CASE ("Tip: markup reads back to the same tip", "[tips]")
{
    const auto tip = everySection();
    const auto markup = tip.toMarkup();

    CHECK (Tip::isMarkup (markup));
    CHECK (Tip::fromMarkup (markup) == tip);

    const auto state = Tip ("Turns the echoes down.").withTitle ("Duck").withState (Tip::State::button);
    CHECK (Tip::fromMarkup (state.toMarkup()) == state);
    CHECK (Tip::fromMarkup (Tip ("Reel").withTag ("Mechanical machine", Tip::Icon::reel).toMarkup()).icon == Tip::Icon::reel);
}

TEST_CASE ("Tip: markup escapes every control character, and \"[tip]\" stays text", "[tips]")
{
    const auto tip = Tip ("Line one\r\nline two").withTitle ("[tip]").withContext ("\\n is not a line break");
    CHECK (Tip::fromMarkup (tip.toMarkup()) == tip);

    CHECK_FALSE (Tip::isMarkup (Tip::markupHeader));
    CHECK (Tip::fromMarkup (Tip::markupHeader).description == Tip::markupHeader);
    CHECK (Tip::fromMarkup (Tip ("[tip]").withTitle ("T").toMarkup()).description == "[tip]");
    CHECK (Tip::isMarkup (Tip().withTag ("Dual mode").toMarkup()));
}

TEST_CASE ("Tip: a plain string is a description-only tip", "[tips]")
{
    const juce::String plain ("Output level. Catches at 0 dB.");
    const auto tip = Tip::fromMarkup (plain);

    CHECK_FALSE (Tip::isMarkup (plain));
    CHECK (tip.isPlain());
    CHECK (tip.description == plain);
    CHECK (tip.toPlainText() == plain);
    CHECK (Tip ("Previous preset").toPlainText() == "Previous preset");
    CHECK (Tip::fromMarkup ({}).isPlain());
}

TEST_CASE ("Tip: plain text keeps the case of labels and choice meanings", "[tips]")
{
    CHECK (everySection().toPlainText()
           == "Electronic machine. What gets saturated.\nA second line; a tab\there, a backslash \\ and \"quotes\". "
              "The image stays steady. Drag, Shift-drag for fine, double-click to reset, catches at 0 dB, Fine-tune under Advanced, "
              "click the value to type one, like 375 ms or 1/8D. Good for vocals, snare and clean guitar. "
              "L/R: Everything. M/S: Both, each with its own drive.");
    CHECK (Tip ("A key.").withChoice ("Dual", "Time sets the left echo.").toPlainText() == "A key. Dual: Time sets the left echo.");
}

TEST_CASE ("Tip: plain text reads as sentences, without the markup", "[tips]")
{
    namespace tips = mulberry::ui::tips;
    using mulberry::Mode;
    using mulberry::ui::PanelController;

    CHECK (tips::panelDrag (PanelController::timeTip (Mode::dual)).toPlainText()
           == "Dual mode. The left echo's time; Right time sets the right one. With Sync on, a note value at the song tempo. "
              "Drag, Shift-drag for fine, double-click to reset.");
    CHECK (tips::catchesAt (tips::output(), tips::catchesAt0dB).toPlainText() == "Output level. Catches at 0 dB, double-click to reset.");
    CHECK (tips::studioTyping (PanelController::timeTip (Mode::single)).toPlainText()
           == juce::String (tips::time) + " Click the value to type one, like 375 ms or 1/8D.");
    CHECK (tips::duck().withGesture (Gesture::advanced, tips::duckHint).toPlainText()
           == "Turns the echoes down while you play and brings them back when you stop, so they don't crowd you. Fine-tune under Advanced.");
    CHECK (PanelController::machineTip (mulberry::Machine::rack).toPlainText()
           == "Electronic machine. An early digital rack delay, grainy, with a limited top end. A Time change crossfades, with no pitch glide. "
              "A circuit holds the sound, and Wobble is a regular modulation.");
    CHECK (PanelController::machineTip (mulberry::Machine::delta).toPlainText().startsWith ("Electronic machine. "));

    const auto reverse = PanelController::characterTip (mulberry::Machine::clean, true);
    CHECK (reverse.title == "Reverse");
    CHECK (reverse.toPlainText().startsWith ("Clean machine. Each repeat plays backwards."));

    const auto stereo = Tip ("What gets saturated.").withChoice ("L/R", "Everything.").withChoice ("Mid", "Only the centre.");
    CHECK (stereo.toPlainText() == "What gets saturated. L/R: Everything. Mid: Only the centre.");

    const auto plate = Tip ("A bright steel plate.").withTitle ("Plate").withGoodFor ({ "vocals", "snare", "clean guitar" });
    CHECK (plate.toPlainText() == "A bright steel plate. Good for vocals, snare and clean guitar.");

    const auto plain = everySection().toPlainText();
    CHECK_FALSE (plain.contains (Tip::markupHeader));
    CHECK_FALSE (plain.contains ("Stereo: L/R"));   // the title is the control's accessible name, not help
}

TEST_CASE ("Tip: a component carries plain text and the tip", "[tips]")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    juce::TextButton button;
    const auto duck = mulberry::ui::tips::duck();

    myzel::ui::setTip (button, duck);
    CHECK (button.getTooltip() == duck.toPlainText());
    CHECK (myzel::ui::tipOf (button) == duck);
    CHECK (myzel::ui::tipIsCurrent (button));

    // The window shows the toggle's state as the tag; the plain text never carries it.
    button.setToggleState (true, juce::dontSendNotification);
    CHECK (Tip::fromMarkup (myzel::ui::TipWindow::markupFor (button, duck)).tagText() == "On");
    button.setToggleState (false, juce::dontSendNotification);
    CHECK (Tip::fromMarkup (myzel::ui::TipWindow::markupFor (button, duck)).tagText() == "Off");

    // A tooltip set directly afterwards wins, and shows as plain text.
    button.setTooltip ("Something else.");
    CHECK_FALSE (myzel::ui::tipIsCurrent (button));
    CHECK (myzel::ui::tipOf (button).isPlain());

    // A plain tip stores nothing.
    myzel::ui::setTip (button, "Only a description.");
    CHECK (myzel::ui::tipIsCurrent (button));
    CHECK (myzel::ui::TipWindow::markupFor (button, myzel::ui::tipOf (button)) == "Only a description.");
}

TEST_CASE ("Tip: tag-only, state-only and crowded title rows lay out", "[tips]")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    myzel::ui::KitLookAndFeel lookAndFeel;
    const juce::Rectangle<int> anywhere (-10000, -10000, 20000, 20000);

    auto draws = [&] (const Tip& tip)
    {
        const auto markup = tip.toMarkup();
        const auto b = lookAndFeel.getTooltipBounds (markup, {}, anywhere);
        juce::Image image (juce::Image::ARGB, b.getWidth(), b.getHeight(), true);
        juce::Graphics g (image);
        lookAndFeel.drawTooltip (g, markup, b.getWidth(), b.getHeight());
        return b;
    };

    const auto tagOnly = draws (Tip().withTag ("Dual mode"));
    CHECK (tagOnly.getWidth() > 22);
    CHECK (tagOnly.getHeight() > 14);

    const auto stateOnly = draws (Tip().withState (Tip::State::on));
    CHECK (stateOnly.getHeight() > 14);

    // The title gives way to the tag: no wider than the kit's 280 px of text.
    const auto crowded = draws (Tip ("Text.").withTitle ("A very long title that runs on past the tag and the bubble")
                                    .withTag ("Electronic machine", Tip::Icon::chip));
    CHECK (crowded.getWidth() <= 280 + 22);
    CHECK (crowded.getHeight() > draws (Tip ("Text.").withTitle ("Short").withTag ("Electronic machine")).getHeight());
}

TEST_CASE ("Tip: Circuit names the machine's circuit, Drive points to Circuit", "[tips]")
{
    namespace tips = mulberry::ui::tips;
    using mulberry::Machine;
    using mulberry::ui::PanelController;

    CHECK (PanelController::circuitTip (Machine::oilCan).toPlainText()
           == "What Drive saturates. By machine: The one that suits the machine (now: Valve). Desk: A console. "
              "Class A: A transistor stage. Valve: A valve stage.");
    CHECK (PanelController::circuitTip (Machine::oilCan).title == "Circuit");
    CHECK (PanelController::circuitTip (Machine::reel).toPlainText().contains ("(now: Desk)"));
    CHECK (PanelController::circuitTip (Machine::bucket).toPlainText().contains ("(now: Class A)"));

    CHECK (tips::drive().withGesture (Gesture::advanced, tips::circuitHint).toPlainText().endsWith ("Oil Can and Drum. Choose the circuit under Advanced."));
    CHECK (tips::driveStudio().toPlainText().endsWith ("Oil Can and Drum. Choose another with Circuit, on the Time card."));
}

TEST_CASE ("Circuit's value text is the circuit in use", "[tips]")
{
    using mulberry::Machine;
    using mulberry::ui::PanelController;
    namespace drive = mulberry::dsp::drive;

    const auto names = mulberry::params::driveCircuitNames();
    REQUIRE (names.size() == drive::numCircuits + 1);

    for (int i = 0; i < mulberry::numMachines; ++i)
    {
        const auto m = static_cast<Machine> (i);
        CHECK (PanelController::circuitText (m, 0) == drive::circuitLabel (drive::circuitFor (m)));
        for (int c = 1; c <= drive::numCircuits; ++c)
            CHECK (PanelController::circuitText (m, c) == names[c]);
    }

    CHECK (PanelController::circuitText (Machine::oilCan, 0) == "Valve");
    CHECK (PanelController::circuitText (Machine::drum, 0) == "Valve");
    CHECK (PanelController::circuitText (Machine::bucket, 0) == "Class A");
    CHECK (PanelController::circuitText (Machine::loop, 0) == "Class A");
    CHECK (PanelController::circuitText (Machine::clean, 0) == "Desk");
    CHECK (PanelController::circuitText (Machine::rack, 0) == "Desk");
    CHECK (PanelController::circuitText (Machine::reel, 0) == "Desk");
    CHECK (PanelController::circuitText (Machine::delta, 0) == "Desk");
    CHECK (PanelController::circuitText (Machine::oilCan, 2) == "Class A");
}
