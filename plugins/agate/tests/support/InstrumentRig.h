#pragma once

#include "support/ProcessorHelpers.h"
#include "support/ProcessorRig.h"

#include "dsp/engine/InstrumentModel.h"

#include <catch2/catch_test_macros.hpp>

// The processor with a real instrument (the integration tests): support/ProcessorRig.h, plus a
// decode that fails the test when the file does not open.

namespace agate::testing
{

/** What a file decodes to, as the loader reads it (plane E). */
inline juce::AudioBuffer<float> readAudio (const juce::File& file, double* rate = nullptr)
{
    auto audio = decodeFile (file, rate);
    REQUIRE (audio.has_value());
    return *audio;
}

} // namespace agate::testing
