#pragma once

#include "common/plugin/AbCompare.h"
#include "common/plugin/SessionState.h"
#include "common/testing/ProcessorHelpers.h"

#include <algorithm>
#include <atomic>
#include <barrier>
#include <chrono>
#include <cmath>
#include <concepts>
#include <functional>
#include <memory>
#include <thread>
#include <utility>
#include <vector>

#if JUCE_MAC
namespace juce
{
    extern void initialiseNSApplication();      // juce_MessageManager_mac.mm; JUCE's own start of an application calls it
}
#endif

/**
    A host may ask for the session on any thread (issue #84), and restore one on any thread (issue #101). What
    every plugin's session tests check, with the plugin's own edits.
*/
namespace myzel::testing
{

/** Runs the message loop until stopDispatchLoop(). A Mac's is NSApp's, which a test program has to create: without it the loop returns at once. */
inline void runMessageLoop()
{
   #if JUCE_MAC
    juce::initialiseNSApplication();
   #endif
    juce::MessageManager::getInstance()->runDispatchLoop();
}

/** What a save lacks, whatever the message thread was doing: it parses, holds every parameter with a value, and its version. */
inline juce::String problemInSession (const juce::MemoryBlock& saved, const juce::AudioProcessor& p)
{
    const auto xml = juce::AudioProcessor::getXmlFromBinary (saved.getData(), (int) saved.getSize());
    if (xml == nullptr)
        return "does not parse";

    const auto tree = juce::ValueTree::fromXml (*xml);
    for (auto* param : p.getParameters())
    {
        const auto id = idOf (param);
        const auto child = tree.getChildWithProperty ("id", id);
        if (! child.hasProperty ("value") || ! std::isfinite ((double) child["value"]))
            return "no value for " + id;
    }
    return tree.hasProperty (plugin::sessionState::versionId) ? juce::String() : juce::String ("no state version");
}

/**
    Calls `edit (i)`, the plugin's own edits, on this thread for `length` while another saves in a loop; CHECKs that
    every save was whole. Between the edits the UI state grows and shrinks, as an editor's writes do: on a plugin that
    copies its live tree in getStateInformation this crashes or fails within the first second.
*/
template <WithState Processor, typename Edit>
void checkSavesWhileEditing (Processor& p, Edit&& edit, std::chrono::milliseconds length = std::chrono::milliseconds (2000))
{
    std::atomic<bool> running { true };
    std::atomic<int> saves { 0 }, bad { 0 };
    juce::String firstProblem;

    std::thread host ([&]
    {
        while (running.load())
        {
            if (const auto problem = problemInSession (stateOf (p), p); problem.isNotEmpty() && bad.fetch_add (1) == 0)
                firstProblem = problem;
            saves.fetch_add (1);
        }
    });

    const auto growAndShrink = [&p]
    {
        auto ui = p.getState().state.getOrCreateChildWithName ("UI", nullptr);
        for (int k = 0; k < 24; ++k)
        {
            ui.setProperty ("probe" + juce::String (k), "text " + juce::String (k), nullptr);
            ui.appendChild (juce::ValueTree ("Probe", { { "k", k } }), nullptr);
        }
        for (int k = 0; k < 24; ++k)
        {
            ui.removeProperty ("probe" + juce::String (k), nullptr);
            ui.removeChild (ui.getChildWithName ("Probe"), nullptr);
        }
    };

    const auto end = std::chrono::steady_clock::now() + length;
    for (int i = 0; std::chrono::steady_clock::now() < end || saves.load() < 20; ++i)
    {
        edit (i);
        growAndShrink();
    }

    running = false;
    host.join();

    INFO ("first problem: " << firstProblem << ", saves: " << saves.load());
    CHECK (bad.load() == 0);
}

/**
    A save on another thread holds a value the host has just automated, which the tree does not have yet (the
    APVTS writes it there on its timer), and leaves the live tree to the message thread.
*/
template <WithState Processor>
void checkSaveLeavesTheTree (Processor& p, const char* id, float plain)
{
    const auto inTree = [&] { return (float) p.getState().state.getChildWithProperty ("id", id)["value"]; };

    stateOf (p);
    setParam (p, id, plain);
    const auto before = inTree();
    REQUIRE_FALSE (juce::exactlyEqual (before, plainValue (p, id)));

    juce::MemoryBlock saved;
    std::thread ([&] { p.getStateInformation (saved); }).join();

    CHECK (juce::exactlyEqual ((float) treeOf (saved).getChildWithProperty ("id", id)["value"], plainValue (p, id)));
    CHECK (juce::exactlyEqual (inTree(), before));
}

/** The UI state property the restore checks tell two sessions apart by. */
inline const juce::Identifier sessionMark { "sessionMark" };

/** How a save differs from the session just restored, in what only the session may set: every parameter and the mark. */
inline juce::String differenceFrom (const juce::MemoryBlock& session, const juce::MemoryBlock& saved, const juce::AudioProcessor& p)
{
    if (const auto problem = problemInSession (saved, p); problem.isNotEmpty())
        return problem;

    // Not treeOf(): it asserts, and Catch counts assertions on one thread only.
    const auto parsed = [] (const juce::MemoryBlock& m) { return juce::ValueTree::fromXml (*juce::AudioProcessor::getXmlFromBinary (m.getData(), (int) m.getSize())); };
    const auto wanted = parsed (session), got = parsed (saved);
    for (auto* param : p.getParameters())
    {
        const auto id = idOf (param);
        const auto a = (float) wanted.getChildWithProperty ("id", id)["value"], b = (float) got.getChildWithProperty ("id", id)["value"];
        if (std::abs (a - b) > 1.0e-4f * std::max (1.0f, std::abs (a)))
            return id + " is " + juce::String (b) + ", the session has " + juce::String (a);
    }

    const auto mark = [] (const juce::ValueTree& t) { return t.getChildWithName ("UI")[sessionMark].toString(); };
    return mark (wanted) == mark (got) ? juce::String() : "the UI state is \"" + mark (got) + "\"'s, the session is \"" + mark (wanted) + "\"";
}

/** Two sessions of p's plugin with every automatable parameter apart and a mark each, as p saves them once restored here; p is left holding the second. */
template <WithState Processor>
std::pair<juce::MemoryBlock, juce::MemoryBlock> twoSessions (Processor& p)
{
    const auto make = [&p] (const char* mark, float normalised)
    {
        for (auto* param : p.getParameters())
            if (param->isAutomatable())
                param->setValueNotifyingHost (normalised);
        p.getState().state.getOrCreateChildWithName ("UI", nullptr).setProperty (sessionMark, mark, nullptr);
        return stateOf (p);
    };
    auto first = make ("first", 0.2f), second = make ("second", 0.9f);

    // Each restored over the other: a parameter set from a session may round to the next float once (Mulberry's Time).
    for (auto* session : { &first, &second })
    {
        restore (p, *session);
        *session = stateOf (p);
    }
    return { first, second };
}

/**
    Runs the message loop, and in it `step (i)` again and again, while a host thread restores two sessions in turn for
    `length` and saves right after each. CHECKs that a save no later step ran into holds the session just restored, also
    where the restore ran into a step, and that the last one is whole once the loop has stopped. `lone (i)`: the step sets
    one value outside an Edit, which may rightly come after the restore it ran into. Needs its own
    ScopedJuceInitialiser_GUI: the loop runs once.
*/
template <WithState Processor>
void checkRestoresOnAHostThread (Processor& p, const std::function<void (int)>& step,
                                 const std::function<bool (int)>& lone = {},
                                 std::chrono::milliseconds length = std::chrono::milliseconds (2000))
{
    const auto sessions = twoSessions (p);
    std::atomic<int> steps { 0 };
    std::atomic<bool> running { true }, loneStep { false };
    int restores = 0, compared = 0, bad = 0;
    juce::String firstProblem;
    const juce::MemoryBlock* last = nullptr;

    const auto restoreInTurn = [&]
    {
        const auto end = std::chrono::steady_clock::now() + length;
        for (; std::chrono::steady_clock::now() < end; ++restores)
        {
            last = restores % 2 == 0 ? &sessions.first : &sessions.second;
            const auto before = steps.load();
            const auto intoLone = loneStep.load();
            p.setStateInformation (last->getData(), (int) last->getSize());
            const auto saved = stateOf (p);

            // A step that began meanwhile may have edited the restored session, rightly.
            const auto undisturbed = steps.load() == before && ! intoLone;
            compared += undisturbed ? 1 : 0;
            if (const auto problem = undisturbed ? differenceFrom (*last, saved, p) : problemInSession (saved, p);
                problem.isNotEmpty() && bad++ == 0)
                firstProblem = problem;
            std::this_thread::sleep_for (std::chrono::microseconds (200));
        }
        running = false;
    };

    std::thread host;
    std::function<void (int)> run = [&] (int i)
    {
        // From inside the loop, so that no restore is over before it runs.
        if (i == 0)
            host = std::thread (restoreInTurn);
        if (! running.load())
        {
            // A message later: the last restore's own is in the queue by now.
            juce::MessageManager::callAsync ([] { juce::MessageManager::getInstance()->stopDispatchLoop(); });
            return;
        }
        // A pause now and then, for restores that no step runs into.
        if (i % 16 == 0)
            std::this_thread::sleep_for (std::chrono::milliseconds (3));
        loneStep = lone != nullptr && lone (i);     // before the count: the host reads them in the other order
        ++steps;
        step (i);
        juce::MessageManager::callAsync ([&run, i] { run (i + 1); });
    };
    juce::MessageManager::callAsync ([&run] { run (0); });
    runMessageLoop();
    REQUIRE (host.joinable());
    host.join();

    INFO ("first problem: " << firstProblem << "; restores " << restores << ", compared " << compared << ", steps " << steps.load());
    CHECK (bad == 0);
    CHECK (compared > 0);
    CHECK (steps.load() > 1);     // the restores never keep the message thread from its work

    // The last session, or what a step made of it: whole, and the live tree and a save agree.
    juce::MemoryBlock live;
    plugin::sessionState::write (p.getState(), 1, live);
    CHECK (problemInSession (live, p) == juce::String());
    CHECK (differenceFrom (live, stateOf (p), p) == juce::String());
}

/** A step for checkRestoresOnAHostThread: opens the plugin's editor, then closes it, in turn. */
class EditorOpener
{
public:
    explicit EditorOpener (juce::AudioProcessor& p) : processor (p) {}
    ~EditorOpener() { close(); }

    void toggle()
    {
        if (editor != nullptr)
            close();
        else
            editor.reset (processor.createEditorAndMakeActive());
    }

    void close()
    {
        if (editor != nullptr)
            processor.editorBeingDeleted (editor.get());
        editor.reset();
    }

private:
    juce::AudioProcessor& processor;
    std::unique_ptr<juce::AudioProcessorEditor> editor;
};

/** setStateInformation on a thread of its own, the message thread blocked meanwhile, as a host may do; the save it makes right after. */
inline juce::MemoryBlock restoreElsewhere (juce::AudioProcessor& p, const juce::MemoryBlock& session)
{
    juce::MemoryBlock saved;
    std::thread ([&]
    {
        p.setStateInformation (session.getData(), (int) session.getSize());
        p.getStateInformation (saved);
    }).join();
    return saved;
}

/** Runs `strike` once, at the next write to a state tree: the middle of an edit, with no lock of a parameter's held. */
class NextWrite final : private juce::ValueTree::Listener
{
public:
    NextWrite (juce::ValueTree t, std::function<void()> f) : tree (std::move (t)), strike (std::move (f)) { tree.addListener (this); }
    ~NextWrite() override { tree.removeListener (this); }

    bool struck() const noexcept { return done; }

private:
    void now()
    {
        if (! std::exchange (done, true))
            strike();
    }

    void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override { now(); }
    void valueTreeChildAdded (juce::ValueTree&, juce::ValueTree&) override { now(); }
    void valueTreeChildRemoved (juce::ValueTree&, juce::ValueTree&, int) override { now(); }

    juce::ValueTree tree;
    const std::function<void()> strike;
    bool done = false;
};

/** A value that is no number, in any parameter of a damaged session: a restore on another thread leaves what one on the message thread does. */
template <WithState Processor>
void checkDamagedValuesElsewhere (Processor& p)
{
    const auto sessions = twoSessions (p);
    for (const auto* bad : { "nan", "-inf" })
    {
        auto damaged = treeOf (sessions.second);
        for (auto* param : p.getParameters())
            if (auto child = damaged.getChildWithProperty ("id", idOf (param)); child.isValid())
                child.setProperty ("value", bad, nullptr);
        const auto session = save (damaged);

        restore (p, sessions.first);
        restore (p, session);
        const auto wanted = stateOf (p);
        restore (p, sessions.first);
        INFO ("every value is " << bad);
        CHECK ((restoreElsewhere (p, session) == wanted));
        CHECK (std::all_of (p.getParameters().begin(), p.getParameters().end(), [] (const auto* param) { return std::isfinite (param->getValue()); }));
    }
}

/**
    A value the host sets on its thread up to 200 us after its restore returned stays, whatever the message thread is
    doing with the session just then. Runs the message loop, once per ScopedJuceInitialiser_GUI.
*/
template <WithState Processor>
void checkValuesRightAfterRestores (Processor& p, const char* id, int rounds = 2000)
{
    const auto sessions = twoSessions (p);
    auto& param = parameter (p, id);
    int lost = 0;
    const auto spin = [] (int microseconds)
    {
        const auto until = std::chrono::steady_clock::now() + std::chrono::microseconds (microseconds);
        while (std::chrono::steady_clock::now() < until) {}
    };

    std::thread host ([&]
    {
        for (int i = 0; i < rounds; ++i)
        {
            const auto& session = i % 2 == 0 ? sessions.first : sessions.second;
            if (i % 3 == 0)
            {
                // A session before it, which the message thread may be taking in when the next one comes.
                const auto& before = i % 2 == 0 ? sessions.second : sessions.first;
                p.setStateInformation (before.getData(), (int) before.getSize());
                spin (i / 3 % 100);
            }
            p.setStateInformation (session.getData(), (int) session.getSize());
            spin (i % 200);
            const auto wanted = param.convertTo0to1 (param.convertFrom0to1 (0.3f + 0.05f * (float) (i % 7)));
            param.setValueNotifyingHost (wanted);

            // The message thread has taken the session in once it runs this.
            juce::WaitableEvent taken;
            juce::MessageManager::callAsync ([&taken] { taken.signal(); });
            taken.wait();
            lost += std::abs (param.getValue() - wanted) > 1.0e-5f || std::abs (plainValue (p, id) - param.convertFrom0to1 (wanted)) > 1.0e-3f ? 1 : 0;
        }
        juce::MessageManager::callAsync ([] { juce::MessageManager::getInstance()->stopDispatchLoop(); });
    });
    runMessageLoop();
    host.join();

    INFO (lost << " of " << rounds << " values lost");
    CHECK (lost == 0);
}

/** Two host threads restoring a session each at the same moment: one of the two, whole. */
template <WithState Processor>
void checkTwoRestoresAtOnce (Processor& p, int rounds = 20000)
{
    const auto sessions = twoSessions (p);
    const auto values = [&p]
    {
        std::vector<float> v;
        for (const auto* param : p.getParameters())
            v.push_back (param->getValue());
        return v;
    };
    restoreElsewhere (p, sessions.first);
    const auto first = values();
    restoreElsewhere (p, sessions.second);
    const auto second = values();

    int mixed = 0;
    std::barrier<> begin (3), end (3);
    const auto host = [&] (const juce::MemoryBlock& session)
    {
        for (int i = 0; i < rounds; ++i)
        {
            begin.arrive_and_wait();
            p.setStateInformation (session.getData(), (int) session.getSize());
            end.arrive_and_wait();
        }
    };
    std::thread a ([&] { host (sessions.first); }), b ([&] { host (sessions.second); });
    for (int i = 0; i < rounds; ++i)
    {
        begin.arrive_and_wait();
        end.arrive_and_wait();
        const auto now = values();
        mixed += now != first && now != second ? 1 : 0;
    }
    a.join();
    b.join();

    INFO (mixed << " of " << rounds << " sessions mixed");
    CHECK (mixed == 0);
}

/**
    What a restore on another thread leaves, step by step, with no message loop running at all: `load (0)` and
    `load (1)` load two presets far apart, `id` is a parameter they set.
*/
template <WithState Processor>
    requires std::derived_from<Processor, plugin::PresetHost>
void checkRestoreElsewhere (Processor& p, const char* id, const std::function<void (int)>& load)
{
    const auto sessions = twoSessions (p);
    const auto isLive = [&p] (const juce::MemoryBlock& session)
    {
        p.getUiState();
        juce::MemoryBlock live;
        plugin::sessionState::write (p.getState(), 1, live);
        return differenceFrom (session, live, p);
    };
    const auto value = [id] (const juce::MemoryBlock& session) { return (float) treeOf (session).getChildWithProperty ("id", id)["value"]; };

    // A host that saves at once gets the restored session back, to the byte, and the parameters stand already.
    CHECK ((restoreElsewhere (p, sessions.first) == sessions.first));
    CHECK (std::abs (plainValue (p, id) - value (sessions.first)) < 1.0e-3f);

    // A second restore before the message thread has seen the first: the newer one.
    CHECK ((restoreElsewhere (p, sessions.second) == sessions.second));
    CHECK ((stateOf (p) == sessions.second));
    CHECK (isLive (sessions.second) == juce::String());
    CHECK ((stateOf (p) == sessions.second));

    // What the host automates after the restore outlasts it, saved and live.
    restoreElsewhere (p, sessions.first);
    const auto automated = parameter (p, id).convertFrom0to1 (0.6f);
    std::thread ([&] { setParam (p, id, automated); }).join();
    CHECK (std::abs (value (stateOf (p)) - automated) < 1.0e-3f);
    p.getUiState();
    CHECK (std::abs (value (stateOf (p)) - automated) < 1.0e-3f);

    // So does an edit: of the UI state, of a parameter, a preset.
    restoreElsewhere (p, sessions.first);
    p.getUiState().setProperty (sessionMark, "edited", nullptr);
    CHECK (treeOf (stateOf (p)).getChildWithName ("UI")[sessionMark].toString() == "edited");
    restoreElsewhere (p, sessions.second);
    auto& edited = parameter (p, id);
    edited.beginChangeGesture();
    edited.setValueNotifyingHost (edited.convertTo0to1 (automated));
    edited.endChangeGesture();
    CHECK (std::abs (value (stateOf (p)) - automated) < 1.0e-3f);
    CHECK (treeOf (stateOf (p)).getChildWithName ("UI")[sessionMark].toString() == "second");
    load (0);
    const auto loaded = plainValue (p, id);
    load (1);
    restoreElsewhere (p, sessions.second);
    load (0);
    p.getUiState();
    CHECK (std::abs (value (stateOf (p)) - loaded) < 1.0e-3f);

    // A restore in the middle of an A/B recall (its first write) and of a preset load (its last): the whole session,
    // never a part of each.
    plugin::AbCompare ab (p, p.getPresets());
    load (1);
    ab.selectSlot (1 - ab.getActiveSlot());
    load (0);
    const auto runInto = [&] (const juce::MemoryBlock& session, const std::function<void()>& edit)
    {
        const NextWrite restoring (p.getState().state, [&] { restoreElsewhere (p, session); });
        edit();
        REQUIRE (restoring.struck());
        CHECK ((stateOf (p) == session));
        CHECK (isLive (session) == juce::String());
        CHECK ((stateOf (p) == session));
    };
    runInto (sessions.first, [&] { ab.selectSlot (1 - ab.getActiveSlot()); });
    load (0);
    runInto (sessions.second, [&] { load (1); });

    if constexpr (requires { p.getSession()->lostWrites(); })
        CHECK (p.getSession()->lostWrites() == 0);

    checkDamagedValuesElsewhere (p);

    // Left waiting for good (an offline host, a processor deleted at once).
    restoreElsewhere (p, sessions.second);
    CHECK ((stateOf (p) == sessions.second));
}

} // namespace myzel::testing
