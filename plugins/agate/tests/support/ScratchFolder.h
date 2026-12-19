#pragma once

#include <juce_core/juce_core.h>

#include <catch2/catch_test_macros.hpp>

#if JUCE_WINDOWS
 #include <process.h>
#else
 #include <unistd.h>
#endif

namespace agate::testing
{

/** A folder of its own under the temp directory, made at once and deleted with the object. ctest -j
    runs every test case as a process of its own on one temp directory, so the name carries the
    process id and a random suffix. */
class ScratchFolder
{
public:
    explicit ScratchFolder (const juce::String& tag)
        : folder (juce::File::getSpecialLocation (juce::File::tempDirectory)
                      .getChildFile (tag + "-" + juce::String (processId()) + "-"
                                     + juce::String::toHexString (juce::Random::getSystemRandom().nextInt64())))
    {
        REQUIRE (folder.createDirectory());
    }

    ~ScratchFolder() { folder.deleteRecursively(); }

    const juce::File& getFolder() const noexcept { return folder; }
    juce::File getChildFile (const juce::String& path) const { return folder.getChildFile (path); }

private:
    static int processId() noexcept
    {
       #if JUCE_WINDOWS
        return _getpid();
       #else
        return (int) getpid();
       #endif
    }

    const juce::File folder;

    JUCE_DECLARE_NON_COPYABLE (ScratchFolder)
};

} // namespace agate::testing
