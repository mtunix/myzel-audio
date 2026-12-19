// The audio thread with the editor open: a 64-voice instrument streaming from disk, played in real time on a
// thread of its own while the message thread runs the editor's frames, paints it and services the instrument
// host. Every operator new and, on glibc, every pthread mutex lock is counted on the audio thread
// (CLAUDE.md, "Audio thread"; src/plugin/NOTES.md, Validated in M5).

#include "common/testing/Allocations.h"
#include "support/InstrumentRig.h"

#include "dsp/engine/InstrumentModel.h"
#include "ui/AgateEditor.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <mutex>
#include <thread>

#if defined (__linux__) && defined (__GLIBC__)
 #include <dlfcn.h>
 #include <pthread.h>
 #define AGATE_COUNT_LOCKS 1
#else
 #define AGATE_COUNT_LOCKS 0
#endif

#if AGATE_COUNT_LOCKS
namespace
{
    thread_local bool countingLocks = false;
    thread_local long locksTaken = 0, locksTried = 0;

    template <typename Function>
    Function next (const char* name)
    {
        return reinterpret_cast<Function> (dlsym (RTLD_NEXT, name));
    }
}

// Interposed for the whole executable; they count only on a thread that asks (CountLocks).
extern "C" int pthread_mutex_lock (pthread_mutex_t* m)
{
    static const auto real = next<int (*) (pthread_mutex_t*)> ("pthread_mutex_lock");
    locksTaken += countingLocks ? 1 : 0;
    return real (m);
}

extern "C" int pthread_mutex_trylock (pthread_mutex_t* m)
{
    static const auto real = next<int (*) (pthread_mutex_t*)> ("pthread_mutex_trylock");
    locksTried += countingLocks ? 1 : 0;
    return real (m);
}
#endif

namespace
{
    using namespace agate;
    using namespace agate::testing;

    /** Counts pthread mutex locks and try-locks on the calling thread while it lives (glibc only). */
    struct CountLocks
    {
       #if AGATE_COUNT_LOCKS
        CountLocks() noexcept : taken (locksTaken), tried (locksTried) { countingLocks = true; }
        ~CountLocks() { countingLocks = false; }
        long lockCount() const noexcept { return locksTaken - taken; }
        long tryCount() const noexcept { return locksTried - tried; }
        long taken, tried;
       #else
        long lockCount() const noexcept { return 0; }
        long tryCount() const noexcept { return 0; }
       #endif
    };

    constexpr double rate = 48000.0;
    constexpr int block = 256, keys = 64, firstKey = 36;
    constexpr int fileSeconds = 4;
    constexpr double sessionSeconds = 20.0;

    struct AudioThreadCounts
    {
        long allocations = 0, locks = 0, tryLocks = 0, blocks = 0, late = 0;
    };
}

TEST_CASE ("Realtime: the lock counter sees a std::mutex and a juce::CriticalSection", "[processor][realtime]")
{
    std::mutex mutex;
    juce::CriticalSection section;
    long counted = 0;
    {
        const CountLocks locks;
        mutex.lock();
        mutex.unlock();
        const juce::ScopedLock lock (section);
        counted = locks.lockCount();
    }
    CHECK (counted == (AGATE_COUNT_LOCKS ? 2 : 0));
}

TEST_CASE ("Realtime: with the editor open, a streaming 64-voice session allocates and locks nothing on the audio thread", "[processor][realtime][editor][paced]")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const TempFolder temp;

    // One stereo file per key, each longer than its preloaded head, so every voice streams.
    juce::Random ids (11);
    auto instrument = engine::newInstrument (ids);
    for (int k = 0; k < keys; ++k)
    {
        const auto id = "s" + juce::String (k).paddedLeft ('0', 8);
        const auto file = temp.dir.getChildFile ("key" + juce::String (firstKey + k) + ".wav");
        auto audio = noise (2, fileSeconds * (int) rate, 100u + (unsigned) k);
        audio.applyGain (0.1f);
        REQUIRE (writeWav (file, audio, rate, 24));
        instrument.samples.push_back (sampleRef (id, file));
        auto zone = zoneOf ("z" + juce::String (k).paddedLeft ('0', 8), id, firstKey + k);
        zone.keyLo = zone.keyHi = firstKey + k;
        instrument.groups[0].zones.push_back (zone);
    }
    engine::assignHandles (instrument);

    AgateProcessor p;
    p.prepareToPlay (rate, block);
    stream::StreamSettings settings;
    settings.loadIntoRam = false;
    p.getInstrumentHost().setStreamSettings (settings);
    p.setInstrumentData (instrument, {});
    REQUIRE (waitUntilSettled (p));

    std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditorAndMakeActive());
    REQUIRE (editor != nullptr);
    auto& agateEditor = dynamic_cast<ui::AgateEditor&> (*editor);
    agateEditor.stopVBlankClock();
    editor->setSize (ui::AgateEditor::defaultWidth, ui::AgateEditor::defaultHeight);

    std::atomic<bool> done { false };
    AudioThreadCounts counts;

    std::thread audio ([&]
    {
        juce::AudioBuffer<float> buffer (2, block);
        juce::MidiBuffer midi;
        midi.ensureSize (8192);
        const auto blocks = (long) (sessionSeconds * rate / block);
        const auto period = std::chrono::duration<double> (block / rate);
        auto deadline = std::chrono::steady_clock::now();

        for (long b = 0; b < blocks; ++b)
        {
            // Every 3 s all 64 keys start; 2.5 s later they release, so the tails overlap the next chord.
            midi.clear();
            const auto at = (long) ((double) b * block);
            const auto cycle = (long) (3.0 * rate);
            if (at % cycle < block)
                for (int k = 0; k < keys; ++k)
                    midi.addEvent (juce::MidiMessage::noteOn (1, firstKey + k, (juce::uint8) (40 + k)), k % block);
            if ((at + (long) (0.5 * rate)) % cycle < block)
                for (int k = 0; k < keys; ++k)
                    midi.addEvent (juce::MidiMessage::noteOff (1, firstKey + k), (k * 3) % block);
            if (b % 16 == 0)
                midi.addEvent (juce::MidiMessage::controllerEvent (1, 1, (int) (b / 16) % 128), 0);

            {
                const myzel::testing::CountAllocations allocations;
                const CountLocks locks;
                p.processBlock (buffer, midi);
                counts.allocations += allocations.count();
                counts.locks += locks.lockCount();
                counts.tryLocks += locks.tryCount();
            }
            ++counts.blocks;

            deadline += std::chrono::duration_cast<std::chrono::steady_clock::duration> (period);
            if (std::chrono::steady_clock::now() > deadline)
                ++counts.late;
            else
                std::this_thread::sleep_until (deadline);
        }
        done = true;
    });

    // The message thread's share: the frame clock, a paint of the whole editor, the host's service, a view
    // change every 2 s and automation from the host.
    const engine::UiView views[] { engine::UiView::map, engine::UiView::wave, engine::UiView::mod, engine::UiView::quick };
    auto& volume = *p.getState().getParameter (params::volume);
    auto& cutoff = *p.getState().getParameter (params::filter1Cutoff);
    int frames = 0, mostVoices = 0;
    const auto start = juce::Time::getMillisecondCounterHiRes();
    while (! done)
    {
        const auto seconds = (juce::Time::getMillisecondCounterHiRes() - start) / 1000.0;
        agateEditor.animateFrame (seconds);
        if (frames % 120 == 0)
            agateEditor.getModel().setView (views[(size_t) (frames / 120) % std::size (views)]);
        if (frames % 10 == 0)
        {
            volume.setValueNotifyingHost (0.7f + 0.1f * (float) ((frames / 10) % 3));
            cutoff.setValueNotifyingHost ((float) ((frames / 10) % 100) / 100.0f);
        }
        juce::ignoreUnused (editor->createComponentSnapshot (editor->getLocalBounds()));
        p.getInstrumentHost().service();
        mostVoices = std::max (mostVoices, p.getTelemetry().activeVoices.load());
        ++frames;
        juce::Thread::sleep (16);
    }
    audio.join();
    editor.reset();

    const auto& telemetry = p.getTelemetry();
    INFO ("blocks " << counts.blocks << ", late " << counts.late << ", editor frames " << frames << ", most voices " << mostVoices
          << ", underruns " << telemetry.underruns.load() << ", try-locks " << counts.tryLocks
          << (AGATE_COUNT_LOCKS ? "" : " (locks not counted on this system)"));
    CHECK (frames > 60);
    CHECK (mostVoices >= keys);
    CHECK (counts.allocations == 0);
    CHECK (counts.locks == 0);
    CHECK (counts.tryLocks == 0);
}
