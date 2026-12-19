// Every Agate test executable runs with the user's folders moved into a temporary folder of its own
// (Linux and BSD: HOME, which JUCE's ~/.config comes from, and XDG_CACHE_HOME), so no test reads or
// writes the developer's settings, relink memory, embedded-sample cache or analysis cache, and no
// result an earlier run cached is served to a later one. Elsewhere the real folders stay (CI runners start empty).

#include <juce_core/juce_core.h>

#include <catch2/reporters/catch_reporter_event_listener.hpp>
#include <catch2/reporters/catch_reporter_registrars.hpp>

#include <cstdlib>

namespace
{
    class UserFolders final : public Catch::EventListenerBase
    {
    public:
        using Catch::EventListenerBase::EventListenerBase;

        void testRunStarting (const Catch::TestRunInfo&) override
        {
           #if JUCE_LINUX || JUCE_BSD
            folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("agate-tests-" + juce::Uuid().toString());
            const auto home = folder.getChildFile ("home"), cache = home.getChildFile (".cache");
            home.getChildFile (".config").createDirectory();
            cache.createDirectory();
            setenv ("HOME", home.getFullPathName().toRawUTF8(), 1);
            setenv ("XDG_CONFIG_HOME", home.getChildFile (".config").getFullPathName().toRawUTF8(), 1);
            setenv ("XDG_CACHE_HOME", cache.getFullPathName().toRawUTF8(), 1);
           #endif
        }

        void testRunEnded (const Catch::TestRunStats&) override
        {
            if (folder != juce::File())
                folder.deleteRecursively();
        }

    private:
        juce::File folder;
    };
} // namespace

CATCH_REGISTER_LISTENER (UserFolders)
