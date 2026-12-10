#pragma once

namespace galena::dsp
{

/**
    A measurement tap at the safety clip, for tests and GalenaMeasure (the Ceiling, residue and
    aliasing gates): per host sample and channel, the signal right before the safety clip (after ↓OS
    and the DC blocker), right after it (before Auto Gain and Output), and the float Ceiling the clip
    used. Set it with GalenaChain::setSafetyClipProbe() before processing, from the thread that
    processes or while nothing does; null (the default) costs one test per block.

    Called on the audio thread inside process(), once per internal block (≤ GalenaChain::maxChunk
    samples) and channel in order, channel 0 first; the samples follow on from the previous call's.
    The pointers are valid during the call only. It must not allocate if the caller checks for that.
*/
class SafetyClipProbe
{
public:
    virtual ~SafetyClipProbe() = default;

    virtual void safetyClip (int channel, const float* before, const float* after, const float* ceiling, int numSamples) noexcept = 0;
};

} // namespace galena::dsp
