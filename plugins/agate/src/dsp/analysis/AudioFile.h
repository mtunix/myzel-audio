#pragma once

#include "dsp/analysis/AnalysisJobs.h"

#include <juce_core/juce_core.h>

#include <memory>
#include <optional>

// Reading a file for analysis (NOTES.md, Jobs, Reading): JUCE's readers (WAV, AIFF, FLAC, Ogg Vorbis,
// as the loader's) decode into the job's own float buffer, and the header fields come from the file's
// chunks. Worker threads only.

namespace agate::analysis
{

/** Files longer than this are refused with a reason (NOTES.md, Jobs). */
inline constexpr double maxAnalysisSeconds = 30.0 * 60.0;

/**
    Files at other rates are refused with a reason: the stages' frames, hops and transforms are times
    at the file's rate (the shortest hop 10 ms), which vanish at a header's 1 Hz and take gigabytes at
    its 100 MHz.
*/
inline constexpr double minAnalysisRate = 100.0, maxAnalysisRate = 1048576.0;

struct FileInfo
{
    double rate = 0.0;
    int channels = 0;
    std::int64_t frames = 0;
    int bits = 0;
    bool floatingPoint = false;
    juce::String format;                                // "WAV", "AIFF", "FLAC", "Ogg Vorbis"
};

/** Opens the file and decodes [start, end) (end −1: to the file's end); nullopt with `why` set on failure, or once `cancel` is set (checked per 64k frames). */
std::optional<Audio> readAudio (const juce::File&, std::int64_t start, std::int64_t end, FileInfo& info, juce::String& why,
                                CancelToken cancel = {});

/** The same from an open reader: a sample inside a container. */
std::optional<Audio> readAudio (stream::FrameReader&, std::int64_t start, std::int64_t end, FileInfo& info, juce::String& why,
                                CancelToken cancel = {});

/** The header data of a WAV (smpl, inst, acid, read from the RIFF chunks) or AIFF (INST, MARK) file. */
HeaderData readHeader (const juce::File&, std::int64_t frames);

/** The same from a file's bytes, wherever they sit; `name` gives the format by its extension. */
HeaderData readHeader (std::unique_ptr<juce::InputStream>, const juce::String& name, std::int64_t frames);

/** The same from a WAV file's bytes (tests build these). */
HeaderData readWavHeader (const void* data, std::size_t size, std::int64_t frames);

} // namespace agate::analysis
