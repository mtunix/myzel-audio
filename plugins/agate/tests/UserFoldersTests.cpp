// The test executables keep the user's folders in a temporary folder (env/UserFolders.cpp): the
// caches, the relink memory and the settings file the processor-level tests touch are not the developer's.

#include "common/plugin/SettingsFile.h"
#include "formats/BrowserCache.h"
#include "formats/PackZip.h"
#include "formats/Relink.h"
#include "formats/SessionDocument.h"

#include <catch2/catch_test_macros.hpp>

using namespace agate::formats;

TEST_CASE ("Tests run with the user's cache and settings folders in a temporary folder", "[state][browser]")
{
   #if JUCE_LINUX || JUCE_BSD
    const auto temp = juce::File::getSpecialLocation (juce::File::tempDirectory);
    for (const auto& f : { zip::cacheRoot(), browser::DiskCache::defaultFolder(), session::embeddedFolder(), relink::memoryFile(),
                           myzel::plugin::settingsFile::get ("Agate") })
    {
        INFO (f.getFullPathName());
        CHECK (f.isAChildOf (temp));
    }
   #else
    SUCCEED ("the user's folders are redirected on Linux and BSD only");
   #endif
}
