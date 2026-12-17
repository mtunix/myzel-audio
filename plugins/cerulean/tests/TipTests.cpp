/*
    Cerulean's tips (src/ui/Texts.h, PanelController): what the algorithm and Param A/B tips are
    made of, and the plain sentences screen readers get from them.
*/

#include "dsp/AlgorithmInfo.h"
#include "ui/PanelController.h"
#include "ui/Texts.h"

#include <catch2/catch_test_macros.hpp>

using cerulean::Algorithm;
using cerulean::ui::PanelController;
using myzel::ui::Tip;
namespace tips = cerulean::ui::tips;

TEST_CASE ("Tips: an algorithm's tip is titled with it, tagged Algorithm, and says what it is good for", "[tips]")
{
    for (int i = 0; i < cerulean::numAlgorithms; ++i)
    {
        const auto a = static_cast<Algorithm> (i);
        const auto tip = PanelController::algorithmTip (a);
        INFO (cerulean::info (a).name);

        CHECK (tip.title == cerulean::info (a).name);
        CHECK (tip.tag == "Algorithm");
        CHECK (tip.icon == Tip::Icon::none);
        CHECK (tip.description.endsWith ("."));
        CHECK_FALSE (tip.description.containsIgnoreCase ("good for"));
        CHECK (tip.goodFor.size() >= 1);
        CHECK (tip.goodFor.size() <= 3);
        CHECK (tip.context.isEmpty());
        CHECK (tip.gestures.empty());
    }

    CHECK (PanelController::algorithmTip (Algorithm::plate).withManual ({}).toPlainText()
           == "Algorithm. A bright steel plate, dense from the first moment. Good for vocals, snare and clean guitar.");
    CHECK (PanelController::algorithmTip (Algorithm::hall).withManual ({}).toPlainText()
           == "Algorithm. A big, smooth concert hall with gentle movement. Good for everything.");
    CHECK (PanelController::algorithmTip (Algorithm::room).withManual ({}).toPlainText()
           == "Algorithm. Natural small and medium rooms. It can make a DI track sound like it was recorded in a room. Good for drums and vocals.");
}

TEST_CASE ("Tips: Param A / B are titled with the algorithm's legend and tagged with the algorithm", "[tips]")
{
    for (int i = 0; i < cerulean::numAlgorithms; ++i)
    {
        const auto a = static_cast<Algorithm> (i);

        for (const auto isParamB : { false, true })
        {
            const auto tip = PanelController::characterTip (a, isParamB);
            INFO (cerulean::info (a).name << (isParamB ? " B" : " A"));

            CHECK (tip.title.toUpperCase() == PanelController::characterLegend (a, isParamB));
            CHECK (tip.title.substring (0, 1) == tip.title.substring (0, 1).toUpperCase());
            CHECK (tip.tag == juce::String (cerulean::info (a).name) + " algorithm");
            CHECK (tip.description.isNotEmpty());
            CHECK_FALSE (tip.description.contains (":"));   // the legend is the title, not a prefix
            CHECK (tip.withManual ({}).toPlainText() == tip.tag + ". " + tip.description);
        }
    }

    CHECK (PanelController::characterTip (Algorithm::room, false).title == "Early/Late");
    CHECK (PanelController::characterTip (Algorithm::echo, false).withManual ({}).toPlainText()
           == "Echo algorithm. The time between repeats. With Sync on, a note value.");
    CHECK (tips::catchesAt (PanelController::characterTip (Algorithm::room, false), tips::catchesAtEven).withManual ({}).toPlainText()
           == "Room algorithm. More early reflections for a tight room, more late tail for a bigger one. Catches at Even, double-click to reset.");
}

TEST_CASE ("Tips: each view's gestures read as one plain sentence", "[tips]")
{
    CHECK (tips::panelDrag (tips::decay()).withManual ({}).toPlainText()
           == "How long the reverb rings. About 1 to 2 s for a room or plate, 3 to 6 s for a hall, 10 s and up for ambient. "
              "Drag, Shift-drag for fine, double-click to reset.");
    CHECK (tips::studioTyping (tips::decay().withContext (tips::decayHandle).withGesture (Tip::Gesture::drag)).withManual ({}).toPlainText()
           == "How long the reverb rings. About 1 to 2 s for a room or plate, 3 to 6 s for a hall, 10 s and up for ambient. "
              "The solid handle in the graph sets it too. Drag, click the value to type one, like 4.2 s or 800 ms.");
    CHECK (tips::catchesAt (tips::tone(), tips::catchesAtFlat).withManual ({}).toPlainText() == "Makes the reverb darker or brighter. Catches at Flat, double-click to reset.");
    CHECK (tips::mod().withGesture (Tip::Gesture::advanced, tips::modRateHint).withManual ({}).toPlainText()
           == "How much the tail moves. 0 is still and crystalline; turn it up to chorus and detune the tail. Mod Rate under Advanced.");
    CHECK (tips::freeze().withGesture (Tip::Gesture::advanced, tips::freezeModeHint).withManual ({}).toPlainText()
           == "Hold the current tail forever and play over it. Click again to release it. Momentary mode under Advanced.");
    CHECK (tips::freezeMomentary().withGesture (Tip::Gesture::advanced, tips::latchModeHint).withManual ({}).toPlainText()
           == "Momentary. Hold the current tail while you hold this key, and play over it. Latch mode under Advanced.");
    CHECK (tips::tailGraph().withManual ({}).toPlainText()
           == "How long the lows, mids and highs ring. The solid handle sets Decay, the open one Pre-delay. "
              "Drag, Shift-drag for fine, double-click to reset.");
    CHECK (tips::preDelaySync().withManual ({}).toPlainText() == "Lock pre-delay to the song tempo, as a note value. Turning Sync off keeps the same time.");
    CHECK (tips::freezeMode().withManual ({}).toPlainText()
           == "Freeze. How the Freeze key works. Latch: Click Freeze on, click again for off. Momentary: Frozen only while you hold the key.");
}

TEST_CASE ("Tips: toggles leave their state to the tag; every tip has a title", "[tips]")
{
    for (const auto& tip : { tips::preDelaySync(), tips::echoSync(), tips::freeze(), tips::duck(), tips::wet(), tips::layer(), tips::trails(),
                             tips::bypass(), tips::mixLockOff(), tips::mixLockOn() })
    {
        INFO (tip.title);
        CHECK (tip.state == Tip::State::button);
        CHECK (tip.tag.isEmpty());
        CHECK (tip.withManual ({}).toPlainText().startsWith (tip.description));
    }

    for (const auto& tip : { tips::decay(), tips::preDelay(), tips::size(), tips::mod(), tips::tone(), tips::mix(), tips::output(),
                             tips::tailDisplay(), tips::tailGraph(), tips::meters(), tips::advanced(), tips::lowEnd(), tips::diffusion(),
                             tips::modRate(), tips::width(), tips::lowCut(), tips::highCut(), tips::duckAmount(), tips::duckThreshold(),
                             tips::duckRelease(), tips::bpm(), tips::freezeMode(), tips::latch(), tips::momentary(), tips::settings() })
    {
        INFO (tip.description);
        CHECK (tip.title.isNotEmpty());
        CHECK_FALSE (tip.isPlain());
    }
}

TEST_CASE ("Tips: a mapped tip ends in its Manual line, a section's heading or Controls for a table row", "[tips]")
{
    CHECK (tips::panelDrag (tips::decay()).toPlainText().endsWith ("Drag, Shift-drag for fine, double-click to reset. Manual: Decay and Freeze (centre)."));
    CHECK (tips::lowEnd().toPlainText().endsWith (" Manual: Controls."));
    CHECK (PanelController::algorithmTip (Algorithm::halo).toPlainText().endsWith (" Manual: The algorithms."));
    CHECK (Tip ("Unmapped.").withTitle ("X").withManual ("noSuchControl").toPlainText() == "Unmapped.");
    CHECK (Tip::fromMarkup (tips::decay().toMarkup()).manual == "decay");
}
