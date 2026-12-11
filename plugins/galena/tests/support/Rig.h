#pragma once

// The measurement rig: Galena's processor driven as a host drives it (parameters through the
// APVTS, the oversampling state through OversamplingState, offline through setNonRealtime), with
// the chain's safety-clip probe recording what the clip saw. Shared by the gates and tools/measure.

#include "support/Signals.h"

#include "dsp/Modes.h"

#include <functional>
#include <memory>

namespace galena
{
class GalenaProcessor;
}

namespace galena::measure
{

/** Every control in plain units (PLAN.md, Controls); the defaults are the plugin's. */
struct Settings
{
    double inputDb = 0.0;
    double ceilingDb = 0.0;
    Mode mode = Mode::soft;
    bool autoGain = true;
    double outputDb = 0.0;
    bool delta = false;
    bool bypass = false;
    int live = 2;           // factor indices
    int render = 4;
    OversamplingFilter filter = OversamplingFilter::linear;
    bool offline = false;   // the host renders: Render's factor

    bool operator== (const Settings&) const = default;
};

/** One mode at one factor (Live and Render alike) and filter, at a Ceiling. */
Settings at (Mode, int factorIndex, OversamplingFilter, double ceilingDb = 0.0);

/** What the safety clip saw, per channel (SafetyClipProbe): before it, after it, the c it used. */
struct Capture
{
    Channels before, after, ceiling;
    Samples requested;      // per input sample, the c' = c / g the parameters asked for (ceilingNow), not delayed
};

using Automation = std::function<void (int position, Settings&)>;

struct RenderOptions
{
    std::vector<int> blocks { 512 };    // cycled
    Automation automate;                // called before every block with its first sample
    bool capture = false;
};

struct Rendered
{
    Channels out;
    Capture capture;
    int latency = 0;                    // reported at the start
};

class Rig
{
public:
    /** A processor prepared at `rate` with `channels` (1 or 2) in and out. Not real-time safe. */
    Rig (double rate, int channels = 2, int maximumBlockSize = 4096);
    ~Rig();

    /** Sets the controls that differ from the last set, as a host between blocks. */
    void set (const Settings&);

    /** Sets everything and restarts the chain from silence (the next block primes it). */
    void restart (const Settings&);

    /** Runs `in` through from a restart at `start`. */
    Rendered render (const Settings& start, const Channels& in, const RenderOptions& = {});

    int latency() const;
    double rate() const noexcept { return sampleRate; }
    int channels() const noexcept { return numChannels; }

    /**
        The clip's Ceiling on the raw input, c' = c / g, from the Ceiling and Input as the processor holds
        them (their 0.1 dB steps), as the chain computes it; c itself at Input 0 dB.
    */
    float ceilingNow() const;

    GalenaProcessor& processor() noexcept { return *proc; }

private:
    struct Recorder;

    void setParameter (const char* id, float plain);

    std::unique_ptr<GalenaProcessor> proc;
    std::unique_ptr<Recorder> recorder;
    double sampleRate;
    int numChannels, maxBlock;
    Settings current;
    bool fresh = true;     // the first set() writes every control
};

} // namespace galena::measure
