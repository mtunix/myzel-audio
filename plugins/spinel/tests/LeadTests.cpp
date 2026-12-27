// A lead asks a double for a Tightness, and what a double tells its lead (src/dsp/link/NOTES.md, Asking for a Tightness).

#include "support/Rig.h"

#include <cstdlib>
#include <thread>

using namespace spinel;
using namespace spinel::testing;
using learn::Status;
using link::TightnessRequest;

namespace
{
    bool close (float a, float b) { return std::abs (a - b) < 0.001f; }

    link::DoubleSlot* slotOf (std::uint64_t id)
    {
        for (auto& s : link::segment()->doubles)
            if (id != 0 && s.id.load() == id)
                return &s;
        return nullptr;
    }

    struct Session
    {
        Session()
        {
            REQUIRE (lead.getRole() == Role::lead);
            REQUIRE (waitUntil ([this] { return listed().id != 0; }));
            id = listed().id;
        }

        link::DoubleInfo listed() const
        {
            const auto doubles = link::listDoubles (lead.getLinkId());
            return doubles.empty() ? link::DoubleInfo {} : doubles.front();
        }
        float tightness() { return plainValue (dbl, params::tightness); }

        /** Runs steps beside the message loop, which this thread keeps going; each returns whether it held. A message manager loops once. */
        void play (const std::vector<std::pair<const char*, std::function<bool()>>>& steps)
        {
            std::string failed;
            std::thread script ([&]
            {
                for (const auto& [what, step] : steps)
                    if (! step())
                    {
                        failed = what;
                        break;
                    }
                juce::MessageManager::getInstance()->stopDispatchLoop();
            });
            juce::MessageManager::getInstance()->runDispatchLoop();
            script.join();
            CAPTURE (failed);
            CHECK (failed.empty());
        }

        /** The double has dealt with whatever its slot holds, one way or the other. */
        bool answered()
        {
            const auto* slot = slotOf (id);
            return slot != nullptr && waitUntil ([slot] { return slot->answered.load() == slot->asked.load(); }, 5000);
        }

        juce::ScopedJuceInitialiser_GUI juce;
        SpinelProcessor lead, dbl;
        std::uint64_t id = 0;
    };
}

TEST_CASE ("Request: every value survives the word it travels in", "[link]")
{
    for (int tenths = 0; tenths <= 1000; ++tenths)
    {
        const TightnessRequest r { 0xfedcba98u, static_cast<std::uint16_t> (tenths * 32), tenths % 2 == 1, static_cast<float> (tenths) / 10.0f };
        const auto back = TightnessRequest::unpack (r.pack());
        CHECK (back.address == r.address);
        CHECK (back.count == (r.count & 0x7fff));
        CHECK (back.held == r.held);
        CHECK (close (back.percent, r.percent));
    }
    CHECK (TightnessRequest {}.pack() != 0);
    CHECK (close (TightnessRequest::unpack (TightnessRequest { 1, 1, false, 250.0f }.pack()).percent, 100.0f));
    CHECK (TightnessRequest::addressFor (1, 2) != TightnessRequest::addressFor (2, 1));
}

TEST_CASE ("Lead: a double follows a request and says so, one undo step in its own history", "[link]")
{
    Session s;
    CHECK (close (s.listed().tightness, 80.0f));
    s.play ({
        { "the list shows what was asked at once", [&] { s.lead.askTightness (s.id, 55.5f, false); return close (s.listed().tightness, 55.5f); } },
        { "the double's parameter follows", [&] { return waitUntil ([&] { return close (s.tightness(), 55.5f); }, 5000); } },
        { "it answers", [&] { return s.answered() && close (slotOf (s.id)->tightness.load(), 55.5f) && close (s.listed().tightness, 55.5f); } },
        { "a change in the double reaches the list", [&] { setParam (s.dbl, params::tightness, 30.0f); return waitUntil ([&] { return close (s.listed().tightness, 30.0f); }, 5000); } },
        { "the same request again is a new one", [&] { s.lead.askTightness (s.id, 55.5f, false); return waitUntil ([&] { return close (s.tightness(), 55.5f); }, 5000); } },
    });
    auto& undo = s.dbl.getUndoManager();
    REQUIRE (undo.canUndo());
    undo.undo();
    CHECK (close (s.tightness(), 30.0f));
    undo.undo();
    CHECK (close (s.tightness(), 80.0f));
    CHECK (! undo.canUndo());
    CHECK (! s.lead.getUndoManager().canUndo());
}

TEST_CASE ("Lead: a gesture of many requests is one undo step in the double", "[link]")
{
    Session s;
    s.play ({
        { "each value is played while the gesture lasts", [&]
          {
              for (const auto v : { 70.0f, 60.0f, 50.0f })
              {
                  s.lead.askTightness (s.id, v, true);
                  if (! waitUntil ([&] { return close (s.tightness(), v); }, 5000))
                      return false;
              }
              return true;
          } },
        { "and the last one stays", [&] { s.lead.askTightness (s.id, 50.0f, false); return s.answered() && close (s.tightness(), 50.0f); } },
    });
    REQUIRE (s.dbl.getUndoManager().canUndo());
    s.dbl.getUndoManager().undo();
    CHECK (close (s.tightness(), 80.0f));
    CHECK (! s.dbl.getUndoManager().canUndo());
}

TEST_CASE ("Lead: only the lead a double follows is obeyed", "[link]")
{
    Session s;
    SpinelProcessor other;
    other.setRole (Role::lead);
    s.dbl.setChosenLead (s.lead.getLinkId());
    REQUIRE (waitUntil ([&] { return s.dbl.getEngine().followedLead() == s.lead.getLinkId(); }));
    auto* slot = slotOf (s.id);
    REQUIRE (slot != nullptr);

    other.askTightness (s.id, 10.0f, false);
    CHECK (slot->asked.load() == 0);
    s.play ({
        { "one that slipped into the slot is dropped", [&]
          {
              slot->asked.store (TightnessRequest { TightnessRequest::addressFor (s.id, other.getLinkId()), 1, false, 10.0f }.pack());
              const auto shown = s.listed().tightness;
              return close (shown, 80.0f) && s.answered() && close (s.tightness(), 80.0f);
          } },
        { "its own lead's next one is obeyed", [&] { s.lead.askTightness (s.id, 20.0f, false); return waitUntil ([&] { return close (s.tightness(), 20.0f); }, 5000); } },
    });
}

TEST_CASE ("Lead: a request for a slot's last owner never reaches the next", "[link]")
{
    Session s;
    auto* slot = slotOf (s.id);
    REQUIRE (slot != nullptr);
    s.play ({
        { "the first double obeys", [&] { s.lead.askTightness (s.id, 10.0f, false); return s.answered() && close (s.tightness(), 10.0f); } },
    });
    const auto old = s.id;
    const auto stale = TightnessRequest { TightnessRequest::addressFor (old, s.lead.getLinkId()), 99, false, 5.0f }.pack();

    // The slot goes from one double to the next, with a request left in it.
    s.dbl.setRole (Role::lead);
    slot->asked.store (stale);
    s.dbl.setRole (Role::dbl);
    s.dbl.setChosenLead (s.lead.getLinkId());
    REQUIRE (waitUntil ([&] { return s.listed().id != 0; }));
    s.id = s.listed().id;
    CHECK (s.id != old);
    REQUIRE (slotOf (s.id) == slot);
    CHECK (slot->asked.load() == 0);

    // A lead that looked the slot up before and writes only now.
    slot->asked.store (stale);
    CHECK (close (s.listed().tightness, 10.0f));
    CHECK (s.answered());
    CHECK (close (s.tightness(), 10.0f));
    s.lead.askTightness (old, 7.0f, false);
    CHECK (slot->asked.load() == stale);
}

TEST_CASE ("Lead: opening a session sends nothing and takes nothing", "[link][state]")
{
    juce::MemoryBlock leadState, dblState;
    {
        Session s;
        setParam (s.lead, params::tightness, 5.0f);
        setParam (s.dbl, params::tightness, 33.0f);
        leadState = stateOf (s.lead);
        dblState = stateOf (s.dbl);
    }
    Session s;
    // A request the double has not obeyed yet, its message thread being busy: the saved value wins.
    s.lead.askTightness (s.id, 90.0f, false);
    juce::Thread::sleep (200);
    CHECK (slotOf (s.id)->answered.load() == 0);
    restore (s.dbl, dblState);
    CHECK (close (s.tightness(), 33.0f));
    REQUIRE (s.answered());
    // Nor one the double's worker has not even seen.
    for (int i = 0; i < 10; ++i)
    {
        s.lead.askTightness (s.id, 90.0f, false);
        restore (s.dbl, dblState);
        s.play ({ { "answered", [&] { return s.answered(); } } });
        CHECK (close (s.tightness(), 33.0f));
    }
    const auto word = slotOf (s.id)->asked.load();

    restore (s.lead, leadState);
    juce::Thread::sleep (200);
    s.play ({ { "listed again", [&] { return waitUntil ([&] { return s.listed().id != 0; }, 5000); } },
              { "nothing comes later either", [&] { juce::Thread::sleep (200); return true; } } });
    CHECK (slotOf (s.id)->asked.load() == word);
    CHECK (close (s.tightness(), 33.0f));
    CHECK (close (s.listed().tightness, 33.0f));
}

TEST_CASE ("Lead: a double says how many matches are left to check", "[link]")
{
    Session s;
    CHECK (s.listed().toCheck == 0);

    learn::Learned known;
    learn::Region region;
    region.sampleRate = 48000.0;
    region.start = 48000;
    region.frames.resize (2000);
    region.room.resize (2000);
    region.leadLevels.resize (2000);
    for (int i = 0; i < 9; ++i)
        region.points.push_back ({ 0.5 + i, 0.52 + i, i % 3 == 0 ? 6.0 : 1.0 });
    known.regions.push_back (region);
    CHECK (learn::numToCheck (known) == 3);
    s.dbl.getEngine().setLearned (known);
    CHECK (waitUntil ([&] { return s.listed().toCheck == 3 && s.listed().status == static_cast<std::uint32_t> (Status::learned); }));

    // One settled by hand, one in a part left alone.
    learn::Edits edits;
    edits.points.push_back ({ 1.5, 1.53 });
    s.dbl.getEngine().setEdits (edits);
    CHECK (waitUntil ([&] { return s.listed().toCheck == 2; }));
    edits.leftAlone.push_back ({ 4.0, 5.0 });
    s.dbl.getEngine().setEdits (edits);
    CHECK (waitUntil ([&] { return s.listed().toCheck == 1; }));
    s.dbl.getEngine().setLearned ({});
    CHECK (waitUntil ([&] { return s.listed().toCheck == 0; }));
}

#if ! JUCE_WINDOWS
namespace
{
    constexpr auto otherSegment = "SPINEL_TEST_SEGMENT";
}

// Run by the next test in a process of its own, as a host that sandboxes its plugins would.
TEST_CASE ("Lead: the double of another process", "[.other-process]")
{
    const auto* name = std::getenv (otherSegment);
    REQUIRE (name != nullptr);
    link::setSegmentNameOverride (name);
    const juce::ScopedJuceInitialiser_GUI juce;
    SpinelProcessor dbl;
    REQUIRE (dbl.getRole() == Role::dbl);
    auto followed = false;
    std::thread script ([&]
    {
        followed = waitUntil ([&] { return close (plainValue (dbl, params::tightness), 42.0f); }, 10000);
        // Long enough for the lead to see the answer.
        std::this_thread::sleep_for (std::chrono::milliseconds (500));
        juce::MessageManager::getInstance()->stopDispatchLoop();
    });
    juce::MessageManager::getInstance()->runDispatchLoop();
    script.join();
    CHECK (followed);
}

TEST_CASE ("Lead: a double in another process follows a request", "[link]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    SpinelProcessor lead;
    REQUIRE (lead.getRole() == Role::lead);
    setenv (otherSegment, link::segmentName().c_str(), 1);
    juce::ChildProcess other;
    REQUIRE (other.start (juce::StringArray { juce::File::getSpecialLocation (juce::File::currentExecutableFile).getFullPathName(), "[.other-process]" }));
    const auto listed = [&] { const auto all = link::listDoubles (lead.getLinkId()); return all.empty() ? link::DoubleInfo {} : all.front(); };
    CHECK (waitUntil ([&] { return listed().id != 0; }, 10000));
    CHECK (close (listed().tightness, 80.0f));
    lead.askTightness (listed().id, 42.0f, false);
    CHECK (waitUntil ([&] { const auto* slot = slotOf (listed().id); return slot != nullptr && slot->answered.load() == slot->asked.load() && close (slot->tightness.load(), 42.0f); }, 10000));
    CHECK (other.waitForProcessToFinish (15000));
    CHECK (other.getExitCode() == 0);
    CHECK (waitUntil ([&] { return listed().id == 0; }));
}
#endif

TEST_CASE ("Parts: the song's parts survive the word they travel in", "[link]")
{
    using link::Parts;
    for (const auto& p : { Parts { 0.0, 0.1, 1 }, Parts { 6.3, 8.2, 2 }, Parts { 86399.9, 90000.0, 300 } })
    {
        const auto back = Parts::unpack (p.pack());
        CHECK (std::abs (back.from - p.from) < 0.051);
        CHECK (std::abs (back.to - p.to) < 0.051);
        CHECK (back.count == p.count);
    }
    CHECK (Parts {}.pack() == 0);
    CHECK (Parts::unpack (0).count == 0);
}

TEST_CASE ("Swap: the double takes the lead's place and ID, and every other double stays with it", "[link][roles]")
{
    Session s;
    SpinelProcessor other;
    REQUIRE (other.getRole() == Role::dbl);
    const auto id = s.lead.getLinkId();
    const auto onMessageThread = [] (std::function<void()> f) { return juce::MessageManager::callAsync (std::move (f)); };
    s.play ({
        { "both follow", [&] { return waitUntil ([&] { return link::listDoubles (id).size() == 2; }, 5000); } },
        { "one asks", [&] { return onMessageThread ([&] { other.setChosenLead (id); s.dbl.swapWithLead(); }); } },
        { "the roles change", [&] { return waitUntil ([&] { return s.dbl.getRole() == Role::lead && s.lead.getRole() == Role::dbl; }, 5000); } },
        { "the ID stays the place's", [&] { return waitUntil ([&] { return s.dbl.getLinkId() == id && s.lead.getLinkId() != id && link::listLeads().size() == 1; }, 5000); } },
        { "both others follow it", [&] { return waitUntil ([&] { return s.lead.getEngine().followedLead() == id && other.getEngine().followedLead() == id && link::listDoubles (id).size() == 2; }, 5000); } },
        { "and back again", [&] { return onMessageThread ([&] { s.lead.swapWithLead(); }) && waitUntil ([&] { return s.lead.getRole() == Role::lead && s.dbl.getRole() == Role::dbl && s.lead.getLinkId() == id; }, 5000); } },
    });
    CHECK (s.lead.getSwap() == SpinelProcessor::Swap::none);
    CHECK (s.dbl.getSwap() == SpinelProcessor::Swap::none);
}

TEST_CASE ("Swap: a lead that does not answer is not replaced, and never answers later", "[link][roles]")
{
    // A lead whose host runs no messages: only its slot.
    const juce::ScopedJuceInitialiser_GUI juce;
    constexpr std::uint64_t id = 0x5151;
    link::LeadEndpoint deaf;
    REQUIRE (deaf.setLinkId (id));
    SpinelProcessor dbl;
    REQUIRE (dbl.getRole() == Role::dbl);
    std::thread script ([&]
    {
        waitUntil ([&] { return dbl.getEngine().followedLead() == id; }, 5000);
        juce::MessageManager::callAsync ([&] { dbl.swapWithLead(); });
        waitUntil ([&] { return dbl.getSwap() == SpinelProcessor::Swap::unanswered; }, 8000);
        juce::MessageManager::getInstance()->stopDispatchLoop();
    });
    juce::MessageManager::getInstance()->runDispatchLoop();
    script.join();
    CHECK (dbl.getSwap() == SpinelProcessor::Swap::unanswered);
    CHECK (dbl.getRole() == Role::dbl);
    CHECK_FALSE (link::takeHandOver (id));
    dbl.forgetSwap();
    CHECK (dbl.getSwap() == SpinelProcessor::Swap::none);
    {
        SpinelProcessor gone;
        REQUIRE (waitUntil ([&] { return gone.getEngine().followedLead() == id; }, 5000));
        gone.swapWithLead();
        CHECK (gone.getSwap() == SpinelProcessor::Swap::asked);
    }
    CHECK_FALSE (link::takeHandOver (id));
}

TEST_CASE ("Learn: one undo step that brings back what it replaced and leaves the edits", "[learn][edits]")
{
    Session s;
    const Song song (6.0);
    prepare (s.lead, song.rate);
    prepare (s.dbl, song.rate);
    auto& engine = s.dbl.getEngine();
    auto& undo = s.dbl.getUndoManager();
    // The script is not the test's thread: no REQUIRE in there.
    const auto learnNow = [&]
    {
        engine.learn (true);
        if (! waitUntil ([&] { return engine.status() == Status::armed; }, 5000))
            return false;
        Transport transport;
        for (int second = 0; second < 6; ++second)
        {
            playSong (s.dbl, transport, song.dblAudio, second * 48000, 48000);
            playSong (s.lead, transport, song.leadAudio, second * 48000, 48000);
            waitUntil ([&] { return engine.secondsHeard() > second; }, 5000);
        }
        playSong (s.dbl, transport, song.dblAudio, 0, 512, { 512 }, false);
        return waitUntil ([&] { return engine.status() == Status::learned; });
    };
    std::size_t matches = 0;
    s.play ({
        { "it learns", learnNow },
        { "as a step", [&] { matches = engine.learned()->regions[0].points.size(); return waitUntil ([&] { return undo.canUndo(); }, 5000); } },
        { "an edit follows", [&] { engine.setEdits ({ { { 2.0, 2.02 } }, {}, {}, {} }); return true; } },
    });
    CHECK (undo.getUndoDescription() == "Learn");
    undo.undo();
    CHECK (engine.learned()->regions.empty());
    CHECK (engine.status() == Status::notLearned);
    CHECK (engine.learned()->edits.points.size() == 1);
    undo.redo();
    REQUIRE (engine.learned()->regions.size() == 1);
    CHECK (engine.learned()->regions[0].points.size() == matches);
    CHECK (engine.status() == Status::learned);
    CHECK (engine.learned()->edits.points.size() == 1);
}
