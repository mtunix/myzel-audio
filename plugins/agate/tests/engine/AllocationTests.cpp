// The engine's audio path allocates nothing: every operator new on the calling thread is counted
// while Engine::process runs (CLAUDE.md, "Audio thread"). Basalt's counter, as tests/AllocationTests.cpp.

#include "Script.h"

#include <catch2/catch_test_macros.hpp>

#include <cstdlib>
#include <new>

namespace
{
    thread_local bool counting = false;
    thread_local long allocations = 0;

    void* allocate (std::size_t size, bool mayThrow)
    {
        if (counting)
            ++allocations;
        if (void* p = std::malloc (size > 0 ? size : 1))
            return p;
        if (mayThrow)
            throw std::bad_alloc();
        return nullptr;
    }
} // namespace

void* operator new (std::size_t size) { return allocate (size, true); }
void* operator new[] (std::size_t size) { return allocate (size, true); }
void* operator new (std::size_t size, const std::nothrow_t&) noexcept { return allocate (size, false); }
void* operator new[] (std::size_t size, const std::nothrow_t&) noexcept { return allocate (size, false); }
void operator delete (void* p) noexcept { std::free (p); }
void operator delete[] (void* p) noexcept { std::free (p); }
void operator delete (void* p, std::size_t) noexcept { std::free (p); }
void operator delete[] (void* p, std::size_t) noexcept { std::free (p); }
void operator delete (void* p, const std::nothrow_t&) noexcept { std::free (p); }
void operator delete[] (void* p, const std::nothrow_t&) noexcept { std::free (p); }

using namespace agate::testing;

TEST_CASE ("Real time: the counter sees an allocation", "[realtime]")
{
    static int* volatile sink = nullptr;
    allocations = 0;
    counting = true;
    sink = new int (3);
    counting = false;
    delete sink;
    CHECK (allocations == 1);
}

TEST_CASE ("Real time: process allocates nothing over the full script, snapshot swaps included", "[realtime]")
{
    for (const auto flavour : { ScriptFlavour::poly, ScriptFlavour::mpe })
        for (const auto mode : { VoiceMode::poly, VoiceMode::legato })
        {
            const auto script = makeScript (99u, 96000, flavour);

            Rig rig;
            rig.engine.setObserver (nullptr);
            rig.context.parameters.voiceMode = mode;
            rig.context.parameters.glide = 0.02f;
            rig.load (script.instrument, script.samples);

            // Events cut into blocks outside the count: the processor hands them over the same way.
            constexpr int blockSize = 128;
            std::vector<std::vector<Event>> blocks ((size_t) (script.frames / blockSize + 1));
            for (const auto& e : script.events)
            {
                auto local = e;
                local.time = e.time % blockSize;
                blocks[(size_t) (e.time / blockSize)].push_back (local);
            }

            OutputBuses out;
            for (size_t b = 0; b < (size_t) numOutputBuses; ++b)
                out.channels[b] = { rig.buffers[b][0].data(), rig.buffers[b][1].data() };

            long counted = 0;
            for (size_t k = 0; k < blocks.size() && (std::int64_t) k * blockSize < script.frames; ++k)
            {
                if (k % 100 == 50)
                {
                    auto edited = script.instrument;
                    edited.groups[0].levelDb = -(float) (k % 7);
                    rig.load (edited, script.samples);
                    rig.engine.collectGarbage();
                }

                allocations = 0;
                counting = true;
                rig.engine.process (blocks[k], rig.context, out, blockSize);
                counting = false;
                counted += allocations;
            }

            INFO ("flavour " << (int) flavour << ", mode " << (int) mode);
            CHECK (counted == 0);
            CHECK (rig.engine.telemetry().steals.load() > 0);
        }
}
