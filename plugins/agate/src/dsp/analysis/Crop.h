#pragma once

#include "dsp/analysis/AnalysisJobs.h"

#include <juce_core/juce_core.h>

#include <vector>

// Crop and fades (NOTES.md, Crop and fades): new ends from a silence threshold relative to the file's
// peak, snapped to zero crossings, with 1 ms raised-cosine fades. Analysis never changes a file; Crop
// to new file writes a new one beside the instrument.

namespace agate::analysis
{

/** The crop of `audio` (its offset applied, so the ends are file frames). */
CropResult findCrop (const Audio& audio, float thresholdDb = -60.0f);

/** The crop stage for the job service. */
void runCropStage (StageContext&);

/** The player's fade shape: 0.5 − 0.5·cos (π·x), x in [0, 1]. */
double raisedCosine (double x) noexcept;

/** `channels[start, end)` with the crop's fades applied (frames relative to the buffer, not the file). */
std::vector<std::vector<float>> applyCrop (const std::vector<std::vector<float>>& channels, const CropResult& cropRelative);

struct CropFileRequest
{
    juce::File source;
    juce::File destination;                             // beside the instrument; never the source
    CropResult crop;                                    // file frames
    std::optional<int> rootKey;                         // written as the smpl unity note
    std::optional<engine::LoopSettings> loop;           // file frames; shifted by −start, dropped if outside
};

/**
    Writes the cropped region with its fades as a new WAV (24-bit integer for integer sources, 32-bit
    float for float ones, the source's rate and channels, smpl root and loop shifted by −start).
    Worker or message thread. Returns an error message, empty on success.
*/
juce::String writeCroppedFile (const CropFileRequest&);

} // namespace agate::analysis
