/*
    A machine change from the editor sets A and B to the new machine's defaults (PLAN.md,
    Controls). The audio thread takes Machine, A and B together (beginMachineChange), so the new
    machine starts at its defaults wherever the audio blocks fall between the writes, and the old
    one rings out as it was.
*/

#include "plugin/PluginProcessor.h"
#include "ui/PanelController.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <functional>
#include <set>
#include <thread>
#include <tuple>

using namespace mulberry;

namespace
{
    constexpr double sampleRate = 48000.0;
    constexpr int blockSize = 256;
    constexpr int changeBlock = 8;      // the machine changes after this many blocks
    constexpr int renderBlocks = 90;    // 0.48 s: the first echoes at 120 ms and their repeats

    /** Host automation: no gestures. */
    void automate (MulberryProcessor& p, const char* id, float plainValue)
    {
        auto* param = p.getState().getParameter (id);
        REQUIRE (param != nullptr);
        param->setValueNotifyingHost (param->convertTo0to1 (plainValue));
    }

    float valueOf (MulberryProcessor& p, const char* id)
    {
        return p.getState().getRawParameterValue (id)->load();
    }

    /** A value far from the machine's default, so a ramp from it would show. */
    float awayFrom (float default01) { return default01 >= 0.5f ? 5.0f : 95.0f; }

    /** 1 kHz at -12 dBFS, 20 ms from a block. */
    std::function<float (int)> burstAt (int block)
    {
        return [start = block * blockSize] (int i)
        {
            const auto t = i - start;
            if (t < 0 || t >= (int) (0.02 * sampleRate))
                return 0.0f;
            return 0.25f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 1000.0 * t / sampleRate);
        };
    }

    /**
        A processor with the editor's controller, rendering block by block. With tearing on, it
        renders a block at the end of every gesture on Machine, A or B: the audio thread then
        falls between every two of the editor's (or undo's) writes.
    */
    struct Render final : private juce::AudioProcessorParameter::Listener
    {
        Render (Machine m, float aPercent, float bPercent, std::function<float (int)> in) : input (std::move (in))
        {
            p.prepareToPlay (sampleRate, blockSize);
            automate (p, params::sync, 0.0f);
            automate (p, params::time, 120.0f);
            automate (p, params::feedback, 50.0f);
            automate (p, params::wetOnly, 1.0f);
            automate (p, params::machine, (float) (int) m);
            automate (p, params::paramA, aPercent);
            automate (p, params::paramB, bPercent);
        }

        ~Render() override { setTearing (false); }

        void process (int blocks)
        {
            juce::AudioBuffer<float> buffer (2, blockSize);
            juce::MidiBuffer midi;
            for (int b = 0; b < blocks; ++b)
            {
                for (int i = 0; i < blockSize; ++i)
                {
                    buffer.setSample (0, i, input (rendered + i));
                    buffer.setSample (1, i, input (rendered + i));
                }
                p.processBlock (buffer, midi);
                left.insert (left.end(), buffer.getReadPointer (0), buffer.getReadPointer (0) + blockSize);
                right.insert (right.end(), buffer.getReadPointer (1), buffer.getReadPointer (1) + blockSize);
                rendered += blockSize;
            }
        }

        int blocks() const { return rendered / blockSize; }

        void setTearing (bool on)
        {
            for (const auto* id : { params::machine, params::paramA, params::paramB })
            {
                auto* param = p.getState().getParameter (id);
                if (on)
                    param->addListener (this);
                else
                    param->removeListener (this);
            }
        }

        const juce::ScopedJuceInitialiser_GUI juce;
        MulberryProcessor p;
        ui::PanelController c { p };
        std::function<float (int)> input;
        std::vector<float> left, right;
        int rendered = 0;

    private:
        void parameterValueChanged (int, float) override {}
        void parameterGestureChanged (int, bool starting) override
        {
            if (! starting)
                process (1);
        }
    };

    float maxDifference (const Render& a, const Render& b)
    {
        REQUIRE (a.left.size() == b.left.size());
        float d = 0.0f;
        for (size_t i = 0; i < a.left.size(); ++i)
            d = std::max (d, std::max (std::abs (a.left[i] - b.left[i]), std::abs (a.right[i] - b.right[i])));
        return d;
    }

    float peak (const Render& r)
    {
        float x = 0.0f;
        for (size_t i = 0; i < r.left.size(); ++i)
            x = std::max (x, std::max (std::abs (r.left[i]), std::abs (r.right[i])));
        return x;
    }

    /** All three at once between two blocks, as a session or a host would set them. */
    void setTogether (Render& r, Machine m, float aPercent, float bPercent)
    {
        automate (r.p, params::machine, (float) (int) m);
        automate (r.p, params::paramA, aPercent);
        automate (r.p, params::paramB, bPercent);
    }

    /** Every machine once as the old one and once as the new one, electronic and mechanical mixed. */
    std::array<std::pair<Machine, Machine>, numMachines> eachMachineOnce()
    {
        std::array<std::pair<Machine, Machine>, numMachines> pairs;
        for (size_t i = 0; i < pairs.size(); ++i)
            pairs[i] = { machineOrder[i], machineOrder[(i + 3) % pairs.size()] };
        return pairs;
    }

    juce::String pairName (Machine from, Machine to) { return juce::String (info (from).name) + " -> " + info (to).name; }
}

TEST_CASE ("Machine change: each machine's defaults are the gates' settings", "[machinechange]")
{
    namespace c = character;
    CHECK (c::glide (info (Machine::clean).defaultA) == 0.5f);
    CHECK (c::reverse (info (Machine::clean).defaultB) == Catch::Approx (0.0f));     // Reverse off: the forward echo
    CHECK (c::bits (info (Machine::rack).defaultA) == 16);
    CHECK (std::abs (c::rateHz (info (Machine::rack).defaultB) - 10954.5f) < 1.0f);
    CHECK (c::chipStages (info (Machine::bucket).defaultA) == 8192);
    CHECK (c::compander (info (Machine::bucket).defaultB) == 0.0f);
    CHECK (c::brushes (info (Machine::oilCan).defaultA) == 0.0f);
    CHECK (c::oil (info (Machine::oilCan).defaultB) == 0.5f);
    CHECK (c::headMask (info (Machine::loop).defaultA) == 0b001);
    CHECK (c::wear (info (Machine::loop).defaultB) == 0.0f);
    CHECK (c::speedIps (info (Machine::reel).defaultA) == 15.0f);
    CHECK (c::bias (info (Machine::reel).defaultB) == 0.0f);
    CHECK (c::drumHeadMask (info (Machine::drum).defaultA) == 0b1000);
    CHECK (c::swell (info (Machine::drum).defaultB) == 0.0f);
    CHECK (c::memoryBits (info (Machine::delta).defaultA) == 262144);
    CHECK (c::adapt (info (Machine::delta).defaultB) == 0.5f);

    // The parameters' 0.01 % grid keeps each stepped default on its position.
    for (const auto& mi : machineInfos)
    {
        if (mi.paramASteps > 0)
            CHECK (c::step (std::round (mi.defaultA * 1.0e4f) / 1.0e4f, mi.paramASteps) == c::step (mi.defaultA, mi.paramASteps));
        if (mi.paramBSteps > 0)
            CHECK (c::step (std::round (mi.defaultB * 1.0e4f) / 1.0e4f, mi.paramBSteps) == c::step (mi.defaultB, mi.paramBSteps));
    }

    // The default machine's defaults are the parameters' own.
    const juce::ScopedJuceInitialiser_GUI juce;
    MulberryProcessor p;
    REQUIRE (juce::roundToInt (valueOf (p, params::machine)) == (int) Machine::reel);
    CHECK (valueOf (p, params::paramA) == 100.0f * info (Machine::reel).defaultA);
    CHECK (valueOf (p, params::paramB) == 100.0f * info (Machine::reel).defaultB);
}

TEST_CASE ("Machine change: the editor sets A and B to the new machine's defaults, one undo step", "[machinechange]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    MulberryProcessor p;
    ui::PanelController c (p);
    auto& um = p.getUndoManager();

    for (const auto from : machineOrder)
        for (const auto to : machineOrder)
        {
            if (from == to)
                continue;

            INFO (pairName (from, to));
            automate (p, params::machine, (float) (int) from);
            automate (p, params::paramA, 37.0f);
            automate (p, params::paramB, 63.0f);
            um.clearUndoHistory();

            c.setMachine (to);
            CHECK (juce::roundToInt (valueOf (p, params::machine)) == (int) to);
            CHECK (std::abs (valueOf (p, params::paramA) - 100.0f * info (to).defaultA) < 0.006f);
            CHECK (std::abs (valueOf (p, params::paramB) - 100.0f * info (to).defaultB) < 0.006f);

            REQUIRE (um.canUndo());
            um.undo();
            CHECK (juce::roundToInt (valueOf (p, params::machine)) == (int) from);
            CHECK (valueOf (p, params::paramA) == 37.0f);
            CHECK (valueOf (p, params::paramB) == 63.0f);
            CHECK_FALSE (um.canUndo());

            um.redo();
            CHECK (juce::roundToInt (valueOf (p, params::machine)) == (int) to);
            CHECK (std::abs (valueOf (p, params::paramA) - 100.0f * info (to).defaultA) < 0.006f);
        }

    um.clearUndoHistory();
    c.setMachine (Machine::rack);
    automate (p, params::paramA, 37.0f);
    um.clearUndoHistory();
    c.setMachine (Machine::rack);
    CHECK (valueOf (p, params::paramA) == 37.0f);
    CHECK_FALSE (um.canUndo());

    automate (p, params::machine, (float) (int) Machine::loop);
    CHECK (valueOf (p, params::paramA) == 37.0f);
}

TEST_CASE ("Machine change: the new machine starts at its defaults, wherever the audio blocks fall", "[machinechange]")
{
    for (const auto from : machineOrder)
        for (const auto to : machineOrder)
        {
            if (from == to)
                continue;

            INFO (pairName (from, to));
            const auto& mi = info (to);
            const auto input = burstAt (changeBlock + 4);

            // The editor: a block between Machine and A, and between A and B.
            Render edited (from, awayFrom (mi.defaultA), awayFrom (mi.defaultB), input);
            edited.process (changeBlock);
            edited.setTearing (true);
            edited.c.setMachine (to);
            edited.setTearing (false);
            REQUIRE (edited.blocks() == changeBlock + 3);
            edited.process (renderBlocks - edited.blocks());

            // Started at its defaults: A and B never move once the new machine plays.
            Render reference (from, 100.0f * mi.defaultA, 100.0f * mi.defaultB, input);
            reference.process (changeBlock + 3);
            automate (reference.p, params::machine, (float) (int) to);
            reference.process (renderBlocks - reference.blocks());

            REQUIRE (peak (reference) > 1.0e-3f);
            CHECK (maxDifference (edited, reference) == 0.0f);
        }
}

TEST_CASE ("Machine change: torn writes neither ramp the new machine nor move the old one's trail", "[machinechange]")
{
    // Sound in before, across and after the change: the old machine rings out while the new one starts.
    const auto twoBursts = [first = burstAt (2), second = burstAt (changeBlock)] (int i) { return first (i) + second (i); };

    for (const auto& [from, to] : eachMachineOnce())
    {
        INFO (pairName (from, to));
        const auto& mi = info (to);
        const auto oldA = awayFrom (mi.defaultA), oldB = awayFrom (mi.defaultB);

        Render edited (from, oldA, oldB, twoBursts);
        edited.process (changeBlock);
        edited.setTearing (true);
        edited.c.setMachine (to);
        edited.setTearing (false);
        edited.process (renderBlocks - edited.blocks());

        Render reference (from, oldA, oldB, twoBursts);
        reference.process (changeBlock + 3);
        setTogether (reference, to, 100.0f * mi.defaultA, 100.0f * mi.defaultB);
        reference.process (renderBlocks - reference.blocks());

        REQUIRE (peak (reference) > 1.0e-3f);
        CHECK (maxDifference (edited, reference) == 0.0f);

        // Undo and redo write the three one after another as well.
        Render undone (from, oldA, oldB, twoBursts);
        undone.process (changeBlock);
        undone.c.setMachine (to);
        undone.process (20);
        undone.setTearing (true);
        undone.p.getUndoManager().undo();
        undone.process (20);
        undone.p.getUndoManager().redo();
        undone.setTearing (false);
        undone.process (renderBlocks - undone.blocks());

        Render together (from, oldA, oldB, twoBursts);
        together.process (changeBlock);
        setTogether (together, to, 100.0f * mi.defaultA, 100.0f * mi.defaultB);
        together.process (20 + 3);
        setTogether (together, from, oldA, oldB);
        together.process (20 + 3);
        setTogether (together, to, 100.0f * mi.defaultA, 100.0f * mi.defaultB);
        together.process (renderBlocks - together.blocks());

        CHECK (maxDifference (undone, together) == 0.0f);
    }
}

TEST_CASE ("Machine change: Machine is written first, so a machine ringing out never plays the new A and B", "[machinechange]")
{
    // The write order guards the old trail on its own, without the bracket: a block read after
    // Machine and before A and B already plays the new machine, and the old slot keeps its settings.
    struct Order final : juce::AudioProcessorParameter::Listener
    {
        juce::StringArray written;
        void parameterValueChanged (int index, float) override { written.add (juce::String (index)); }
        void parameterGestureChanged (int, bool) override {}
    };

    {
        const juce::ScopedJuceInitialiser_GUI juce;
        MulberryProcessor p;
        ui::PanelController c (p);
        Order order;
        for (const auto* id : { params::machine, params::paramA, params::paramB })
            p.getState().getParameter (id)->addListener (&order);
        c.setMachine (Machine::clean);
        for (const auto* id : { params::machine, params::paramA, params::paramB })
            p.getState().getParameter (id)->removeListener (&order);

        const auto indexOf = [&p] (const char* id) { return juce::String (p.getState().getParameter (id)->getParameterIndex()); };
        CHECK (order.written == juce::StringArray { indexOf (params::machine), indexOf (params::paramA), indexOf (params::paramB) });
    }

    for (const auto& [from, to] : eachMachineOnce())
    {
        INFO (pairName (from, to));
        const auto& mi = info (to);

        // Silence after the change: what sounds is the old machine's trail alone.
        Render torn (from, 37.0f, 63.0f, burstAt (2));
        torn.process (changeBlock);
        automate (torn.p, params::machine, (float) (int) to);
        torn.process (1);
        automate (torn.p, params::paramA, 100.0f * mi.defaultA);
        torn.process (1);
        automate (torn.p, params::paramB, 100.0f * mi.defaultB);
        torn.process (renderBlocks - torn.blocks());

        // Automation: the machine alone, A and B as they were.
        Render automated (from, 37.0f, 63.0f, burstAt (2));
        automated.process (changeBlock);
        automate (automated.p, params::machine, (float) (int) to);
        automated.process (renderBlocks - automated.blocks());

        REQUIRE (peak (automated) > 1.0e-3f);
        CHECK (maxDifference (torn, automated) == 0.0f);
    }
}

TEST_CASE ("Machine change: a change left open holds Machine, A and B for 100 ms at most", "[machinechange]")
{
    Render r (Machine::clean, 37.0f, 63.0f, [] (int) { return 0.0f; });
    r.process (1);
    const auto bound = (int) (0.1 * sampleRate);

    // Opened and never closed, as an aborted change would leave it.
    r.p.beginMachineChange();
    setTogether (r, Machine::rack, 21.0f, 79.0f);

    auto heldUntilBound = true;
    int held = 0;
    while (held + blockSize <= bound)
    {
        r.process (1);
        held += blockSize;
        heldUntilBound = heldUntilBound && r.p.machineInUse().machine == Machine::clean && ! r.p.machineInUse().forced;
    }
    CHECK (heldUntilBound);
    r.process (2);
    CHECK (r.p.machineInUse().machine == Machine::rack);
    CHECK (r.p.machineInUse().paramA == 0.21f);
    CHECK (r.p.machineInUse().paramB == 0.79f);
    CHECK (r.p.machineInUse().forced);

    // Closed again: the next change is held from the start, its bound counted afresh.
    r.p.endMachineChange();
    r.process (1);
    CHECK_FALSE (r.p.machineInUse().forced);
    r.p.beginMachineChange();
    setTogether (r, Machine::bucket, 50.0f, 50.0f);
    r.process (10);
    CHECK (r.p.machineInUse().machine == Machine::rack);
    r.p.endMachineChange();
    r.process (1);
    CHECK (r.p.machineInUse().machine == Machine::bucket);

    // A fresh start does not hold on to the three from before it.
    r.p.beginMachineChange();
    setTogether (r, Machine::loop, 10.0f, 90.0f);
    r.p.prepareToPlay (sampleRate, blockSize);
    r.process (1);
    CHECK (r.p.machineInUse().machine == Machine::loop);
    CHECK (r.p.machineInUse().forced);
    r.p.endMachineChange();
    r.process (1);
    CHECK_FALSE (r.p.machineInUse().forced);

    // Caught half-written at a fresh start: taken as it is, and reported as forced, not as together.
    r.p.beginMachineChange();
    automate (r.p, params::machine, (float) (int) Machine::drum);
    r.p.prepareToPlay (sampleRate, blockSize);
    r.process (1);
    CHECK (r.p.machineInUse().machine == Machine::drum);
    CHECK (r.p.machineInUse().paramA == 0.10f);
    CHECK (r.p.machineInUse().forced);

    // Still open: no three were read together, so the next block takes them as they are too, never
    // holding the half-written ones.
    automate (r.p, params::paramA, 42.0f);
    r.process (1);
    CHECK (r.p.machineInUse().paramA == 0.42f);
    CHECK (r.p.machineInUse().forced);
    r.p.endMachineChange();
}

TEST_CASE ("Machine change: concurrent edits never tear what a block plays", "[machinechange]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    MulberryProcessor p;
    constexpr int smallBlock = 32;
    p.prepareToPlay (sampleRate, smallBlock);

    auto* machine = p.getState().getParameter (params::machine);
    auto* a = p.getState().getParameter (params::paramA);
    auto* b = p.getState().getParameter (params::paramB);
    const auto write = [=] (Machine m)
    {
        machine->setValueNotifyingHost (machine->convertTo0to1 ((float) (int) m));
        a->setValueNotifyingHost (a->convertTo0to1 (100.0f * info (m).defaultA));
        b->setValueNotifyingHost (b->convertTo0to1 (100.0f * info (m).defaultB));
    };

    // Each machine's triple as the processor reads it (the parameters keep A and B to 0.01 %).
    std::vector<std::tuple<Machine, float, float>> together;
    for (const auto m : machineOrder)
    {
        write (m);
        const auto s = p.readSettings();
        together.emplace_back (s.machine, s.paramA, s.paramB);
    }

    std::atomic<bool> stop { false };
    std::atomic<int> edits { 0 };
    std::thread editor ([&]
    {
        juce::Random random (27);
        std::atomic<int> spin { 0 };
        while (! stop.load())
        {
            p.beginMachineChange();
            write (machineOrder[(size_t) random.nextInt (numMachines)]);
            p.endMachineChange();
            ++edits;
            // Spin, not yield: on a loaded runner each yield gives the core away for a whole time slice.
            for (int i = random.nextInt (256); --i >= 0;)
                spin.fetch_add (1, std::memory_order_relaxed);
        }
    });

    juce::AudioBuffer<float> buffer (2, smallBlock);
    juce::MidiBuffer midi;
    int blocks = 0, torn = 0, forced = 0;
    std::set<Machine> played;
    // Counts, not a time window: a loaded CI runner can preempt either thread for whole seconds.
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds (30);

    while ((blocks < 1000 || edits.load() < 1000 || played.size() < (size_t) numMachines)
           && std::chrono::steady_clock::now() < deadline)
    {
        buffer.clear();
        p.processBlock (buffer, midi);
        ++blocks;
        const auto used = p.machineInUse();
        played.insert (used.machine);
        if (used.forced)
            ++forced;     // the first block caught a change mid-write, or one was held open past 100 ms
        else if (std::find (together.begin(), together.end(), std::tuple { used.machine, used.paramA, used.paramB }) == together.end())
            ++torn;
    }

    stop = true;
    editor.join();

    INFO ("blocks " << blocks << ", edits " << edits.load() << ", forced " << forced);
    CHECK (torn == 0);
    CHECK (blocks >= 1000);
    CHECK (edits.load() >= 1000);
    CHECK (played.size() == (size_t) numMachines);
}

TEST_CASE ("Machine change: without the bracket, a torn write would ramp the new machine", "[machinechange]")
{
    // What beginMachineChange prevents: Reel's transport starts at 7.5 ips and glides to 15.
    const auto& reel = info (Machine::reel);
    const auto input = burstAt (changeBlock + 4);

    Render torn (Machine::clean, awayFrom (reel.defaultA), awayFrom (reel.defaultB), input);
    torn.process (changeBlock);
    automate (torn.p, params::machine, (float) (int) Machine::reel);
    torn.process (1);
    automate (torn.p, params::paramA, 100.0f * reel.defaultA);
    torn.process (1);
    automate (torn.p, params::paramB, 100.0f * reel.defaultB);
    torn.process (renderBlocks - torn.blocks());

    Render reference (Machine::clean, awayFrom (reel.defaultA), awayFrom (reel.defaultB), input);
    reference.process (changeBlock);
    setTogether (reference, Machine::reel, 100.0f * reel.defaultA, 100.0f * reel.defaultB);
    reference.process (renderBlocks - reference.blocks());

    CHECK (maxDifference (torn, reference) > 0.01f * peak (reference));
}

TEST_CASE ("Machine change: never touches Circuit, by key, automation, preset or A/B", "[machinechange]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    MulberryProcessor p;
    ui::PanelController c (p);
    const auto circuit = [&p] { return juce::roundToInt (valueOf (p, params::driveCircuit)); };
    constexpr int valve = 3, desk = 1;

    automate (p, params::driveCircuit, (float) valve);
    for (const auto from : machineOrder)
        for (const auto to : machineOrder)
        {
            INFO (pairName (from, to));
            automate (p, params::machine, (float) (int) from);
            c.setMachine (to);
            CHECK (circuit() == valve);
            automate (p, params::machine, (float) (int) from);
            CHECK (circuit() == valve);
        }

    // A preset brings its own Circuit, whatever machine it holds.
    automate (p, params::machine, (float) (int) Machine::bucket);
    auto snapshot = p.getPresets().capture();
    snapshot.setProperty (params::machine, (int) Machine::drum, nullptr);
    snapshot.setProperty (params::driveCircuit, desk, nullptr);
    p.getPresets().apply (snapshot, "Preset");
    CHECK (juce::roundToInt (valueOf (p, params::machine)) == (int) Machine::drum);
    CHECK (circuit() == desk);

    // A/B: each slot keeps its own Circuit through the machine change it brings.
    myzel::plugin::AbCompare ab (p, p.getPresets());
    automate (p, params::driveCircuit, (float) valve);
    ab.selectSlot (1);
    automate (p, params::machine, (float) (int) Machine::reel);
    automate (p, params::driveCircuit, (float) desk);
    ab.selectSlot (0);
    CHECK (juce::roundToInt (valueOf (p, params::machine)) == (int) Machine::drum);
    CHECK (circuit() == valve);
    ab.selectSlot (1);
    CHECK (juce::roundToInt (valueOf (p, params::machine)) == (int) Machine::reel);
    CHECK (circuit() == desk);
}
