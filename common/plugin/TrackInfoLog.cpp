#include "common/plugin/TrackInfoLog.h"

#if MYZEL_LOG_TRACK_INFO

#include "common/plugin/StartWet.h"

#include <atomic>
#include <cstdio>
#include <cstring>
#include <utility>

namespace myzel::plugin
{

namespace
{
    std::atomic<int> instances { 0 };
    juce::File fileOverride;

    // Hosts that sandbox plugins run them in several processes, each counting from 1.
    const juce::String& processTag()
    {
        static const auto tag = juce::String::toHexString (juce::Random::getSystemRandom().nextInt (0x10000)).paddedLeft ('0', 4);
        return tag;
    }

    juce::String text (const char* utf8, size_t capacity = 256)
    {
        return utf8 == nullptr ? juce::String() : juce::String::fromUTF8 (utf8, (int) strnlen (utf8, capacity));
    }

    juce::String decode (uint64_t flags)
    {
        constexpr std::pair<uint64_t, const char*> names[] {
            { CLAP_TRACK_INFO_HAS_TRACK_NAME, "HAS_TRACK_NAME" },
            { CLAP_TRACK_INFO_HAS_TRACK_COLOR, "HAS_TRACK_COLOR" },
            { CLAP_TRACK_INFO_HAS_AUDIO_CHANNEL, "HAS_AUDIO_CHANNEL" },
            { CLAP_TRACK_INFO_IS_FOR_RETURN_TRACK, "IS_FOR_RETURN_TRACK" },
            { CLAP_TRACK_INFO_IS_FOR_BUS, "IS_FOR_BUS" },
            { CLAP_TRACK_INFO_IS_FOR_MASTER, "IS_FOR_MASTER" },
        };

        juce::StringArray set;
        auto known = uint64_t (0);

        for (const auto& [bit, name] : names)
        {
            known |= bit;

            if ((flags & bit) != 0)
                set.add (name);
        }

        if ((flags & ~known) != 0)
            set.add ("unknown 0x" + juce::String::toHexString ((juce::int64) (flags & ~known)));

        return set.isEmpty() ? juce::String ("none") : set.joinIntoString ("|");
    }

    // One fwrite on an append-mode stream (O_APPEND on Linux and macOS), so instances in other
    // processes do not overwrite each other's lines; the retries cover a file held open on Windows.
    void appendLine (const juce::File& file, const juce::String& line)
    {
        const auto bytes = (line + "\n").toStdString();

        for (int attempt = 0; attempt < 5; ++attempt)
        {
           #if JUCE_WINDOWS
            auto* stream = _wfopen (file.getFullPathName().toWideCharPointer(), L"ab");
           #else
            auto* stream = std::fopen (file.getFullPathName().toRawUTF8(), "ab");
           #endif

            if (stream != nullptr)
            {
                std::fwrite (bytes.data(), 1, bytes.size(), stream);
                std::fclose (stream);
                return;
            }

            juce::Thread::sleep (20);
        }
    }
}

TrackInfoLog::TrackInfoLog (const juce::String& pluginName, const clap_host& clapHost)
    : plugin (pluginName),
      host (clapHost),
      instance (++instances)
{
    // CLAP forbids asking the host in create_plugin. Hosts call init() right after it, and on Linux
    // the wrapper's timer, registered in init(), runs this turn.
    pending.add ("after-init");
    triggerAsyncUpdate();
}

TrackInfoLog::~TrackInfoLog()
{
    cancelPendingUpdate();
}

juce::File TrackInfoLog::getFile()
{
    if (fileOverride != juce::File())
        return fileOverride;

    return juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("myzel-track-info.log");
}

void TrackInfoLog::setFileOverride (const juce::File& file)
{
    fileOverride = file;
}

void TrackInfoLog::event (const juce::String& name)
{
    if (juce::MessageManager::existsAndIsCurrentThread())
    {
        write (name);
        return;
    }

    {
        const juce::ScopedLock sl (pendingLock);
        pending.add (name + " (called off the main thread, asked later)");
    }

    triggerAsyncUpdate();
}

void TrackInfoLog::handleAsyncUpdate()
{
    juce::StringArray events;

    {
        const juce::ScopedLock sl (pendingLock);
        events.swapWith (pending);
    }

    for (const auto& e : events)
        write (e);
}

void TrackInfoLog::write (const juce::String& name) const
{
    const auto answer = clapTrackInfo::ask (&host);
    const auto now = juce::Time::getCurrentTime();

    juce::String line;
    line << now.formatted ("%Y-%m-%d %H:%M:%S.") << juce::String (now.getMilliseconds()).paddedLeft ('0', 3)
         << "  " << plugin << " #" << processTag() << "." << instance << "  " << name << "  ";

    if (answer.extensionId == nullptr)
        line << "no track-info extension";
    else if (! answer.info.has_value())
        line << "get() returned false  via " << answer.extensionId;
    else
        line << "flags 0x" << juce::String::toHexString ((juce::int64) answer.info->flags).paddedLeft ('0', 2)
             << " " << decode (answer.info->flags)
             << "  name \"" << text (answer.info->name, sizeof (answer.info->name)) << "\""
             << "  via " << answer.extensionId;

    if (name == "after-init")
        line << "  host \"" << text (host.name) << " " << text (host.version) << "\"";

    appendLine (getFile(), line);
}

} // namespace myzel::plugin

#endif
