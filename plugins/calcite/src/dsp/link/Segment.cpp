#include "dsp/link/Segment.h"

#include <chrono>
#include <cstddef>
#include <cstring>
#include <fstream>
#include <sstream>

#if defined(_WIN32)
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
#else
 #include <cerrno>
 #include <fcntl.h>
 #include <signal.h>
 #include <sys/mman.h>
 #include <sys/stat.h>
 #include <unistd.h>
 #if defined(__APPLE__)
  #include <libproc.h>
 #endif
#endif

namespace calcite::link
{

namespace
{
    std::string& nameOverride()
    {
        static std::string name;
        return name;
    }

    // The segment's descriptor stays open on Linux for reserveSlot().
    int segmentFd = -1;

#if defined(_WIN32)
    Segment* mapSegment (const std::string& name)
    {
        const auto size = static_cast<unsigned long long> (sizeof (Segment));
        const auto wide = std::wstring (name.begin(), name.end());
        auto* mapping = CreateFileMappingW (INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE,
                                            static_cast<DWORD> (size >> 32), static_cast<DWORD> (size & 0xffffffffull), wide.c_str());
        if (mapping == nullptr)
            return nullptr;

        // The handle stays open for the process's lifetime: the mapping lives while any process holds one.
        auto* view = MapViewOfFile (mapping, FILE_MAP_ALL_ACCESS, 0, 0, sizeof (Segment));
        return static_cast<Segment*> (view);
    }
#else
    Segment* mapSegment (const std::string& name)
    {
        const auto fd = shm_open (name.c_str(), O_CREAT | O_RDWR, 0600);
        if (fd < 0)
            return nullptr;

        // macOS refuses a second ftruncate of a shared memory object: size it only while it is empty.
        struct stat info {};
        const auto sized = fstat (fd, &info) == 0
                        && (info.st_size >= static_cast<off_t> (sizeof (Segment))
                            || ftruncate (fd, static_cast<off_t> (sizeof (Segment))) == 0
                            || (fstat (fd, &info) == 0 && info.st_size >= static_cast<off_t> (sizeof (Segment))));

        void* view = sized ? mmap (nullptr, sizeof (Segment), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0) : MAP_FAILED;
        if (view == MAP_FAILED)
        {
            close (fd);
            return nullptr;
        }

 #if defined(__linux__)
        // The slots' headers are read by every listing: reserved now, so a full /dev/shm cannot fault there.
        auto* seg = static_cast<Segment*> (view);
        for (const auto& slot : seg->slots)
            if (posix_fallocate (fd, reinterpret_cast<const char*> (&slot) - reinterpret_cast<const char*> (seg), offsetof (Slot, tags)) != 0)
            {
                munmap (view, sizeof (Segment));
                close (fd);
                return nullptr;
            }
        segmentFd = fd;
 #else
        close (fd);
 #endif
        return static_cast<Segment*> (view);
    }
#endif

    Segment* mapAndCheck()
    {
        auto* mapped = mapSegment (segmentName());

        // A zero-filled segment is empty and valid; the magic only marks one written by this layout.
        if (mapped != nullptr)
        {
            auto expected = std::uint64_t { 0 };
            if (! mapped->magic.compare_exchange_strong (expected, segmentMagic) && expected != segmentMagic)
                return nullptr;
        }
        return mapped;
    }
}

std::string segmentName()
{
    if (! nameOverride().empty())
        return nameOverride();
#if defined(_WIN32)
    return "Local\\MyzelCalcite-" + std::to_string (layoutVersion);
#else
    return "/myzel-calcite-" + std::to_string (layoutVersion) + "-" + std::to_string (getuid());
#endif
}

void setSegmentNameOverride (const std::string& name)
{
    nameOverride() = name;
}

void unlinkSegment (const std::string& name)
{
#if defined(_WIN32)
    (void) name;
#else
    shm_unlink (name.c_str());
#endif
}

Segment* segment()
{
    // Initialised once (Tap's and Switch's constructors come first); afterwards only a load.
    static Segment* const mapped = mapAndCheck();
    return mapped;
}

bool reserveSlot (const Slot& slot)
{
#if defined(__linux__)
    auto* seg = segment();
    if (seg == nullptr || segmentFd < 0)
        return false;
    const auto offset = reinterpret_cast<const char*> (&slot) - reinterpret_cast<const char*> (seg);
    return posix_fallocate (segmentFd, offset, sizeof (Slot)) == 0;
#else
    (void) slot;
    return true;
#endif
}

std::uint64_t currentProcessId() noexcept
{
#if defined(_WIN32)
    return GetCurrentProcessId();
#else
    return static_cast<std::uint64_t> (getpid());
#endif
}

std::uint64_t processStartTime (std::uint64_t processId)
{
#if defined(_WIN32)
    auto* process = OpenProcess (PROCESS_QUERY_LIMITED_INFORMATION, FALSE, static_cast<DWORD> (processId));
    if (process == nullptr)
        return 0;
    FILETIME created {}, exited {}, kernel {}, user {};
    const auto ok = GetProcessTimes (process, &created, &exited, &kernel, &user);
    CloseHandle (process);
    return ok ? (static_cast<std::uint64_t> (created.dwHighDateTime) << 32) | created.dwLowDateTime : 0;
#elif defined(__APPLE__)
    proc_bsdinfo info {};
    if (proc_pidinfo (static_cast<int> (processId), PROC_PIDTBSDINFO, 0, &info, sizeof info) != (int) sizeof info)
        return 0;
    return static_cast<std::uint64_t> (info.pbi_start_tvsec) * 1000000u + info.pbi_start_tvusec;
#else
    // Field 22 of /proc/<pid>/stat, counted after the command name's closing parenthesis.
    std::ifstream file ("/proc/" + std::to_string (processId) + "/stat");
    std::string text ((std::istreambuf_iterator<char> (file)), std::istreambuf_iterator<char>());
    const auto close = text.rfind (')');
    if (close == std::string::npos)
        return 0;
    std::istringstream fields (text.substr (close + 1));
    std::string field;
    for (int i = 3; i <= 22 && (fields >> field); ++i)
        if (i == 22)
            return std::strtoull (field.c_str(), nullptr, 10);
    return 0;
#endif
}

bool ownerIsAlive (std::uint64_t processId, std::uint64_t startTime)
{
    if (! processIsAlive (processId))
        return false;
    if (processId == currentProcessId() || startTime == 0)
        return true;
    const auto now = processStartTime (processId);
    return now == 0 || now == startTime;
}

bool processIsAlive (std::uint64_t processId)
{
    if (processId == 0)
        return false;
    if (processId == currentProcessId())
        return true;
#if defined(_WIN32)
    auto* process = OpenProcess (PROCESS_QUERY_LIMITED_INFORMATION, FALSE, static_cast<DWORD> (processId));
    if (process == nullptr)
        return GetLastError() == ERROR_ACCESS_DENIED;
    DWORD code = 0;
    const auto running = GetExitCodeProcess (process, &code) && code == STILL_ACTIVE;
    CloseHandle (process);
    return running;
#else
    return kill (static_cast<pid_t> (processId), 0) == 0 || errno == EPERM;
#endif
}

std::int64_t nowNs() noexcept
{
    return std::chrono::duration_cast<std::chrono::nanoseconds> (std::chrono::steady_clock::now().time_since_epoch()).count();
}

} // namespace calcite::link
