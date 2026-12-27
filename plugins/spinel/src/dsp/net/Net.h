#pragma once

#include "dsp/analysis/Analysis.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace spinel::net
{

/** One vector per frame. Two takes sing the same thing where the product of theirs is large. */
struct Vectors
{
    int size = 0;                       // of one vector
    std::vector<float> values;          // frame after frame
    int numFrames() const noexcept { return size > 0 ? static_cast<int> (values.size()) / size : 0; }
    const float* at (int frame) const noexcept { return values.data() + static_cast<std::ptrdiff_t> (frame) * size; }
};

/**
    The matcher's ear: a small convolutional network, trained for this (NOTES.md). Plain C++, no library; it
    allocates and takes a while, so it runs on the worker and never on the audio thread.
*/
class Net
{
public:
    /** The weights that ship with the plugin, unpacked once. */
    static const Net& shipped();

    /** Weights as tools/net/export.py writes them. Not valid if they are damaged. */
    Net (const void* data, std::size_t size);
    ~Net();

    bool valid() const noexcept { return layers != nullptr; }
    /** A whole take. The result depends on the take only. */
    Vectors run (const std::vector<analysis::Bands>& take) const;

private:
    struct Layers;
    std::unique_ptr<const Layers> layers;
};

/** A take against its own loudest and its own colour, as the network was trained: 60 dB of range, every
    band's mean over the sounding frames taken out. */
std::vector<analysis::Bands> prepared (const std::vector<analysis::Bands>& take);

} // namespace spinel::net
