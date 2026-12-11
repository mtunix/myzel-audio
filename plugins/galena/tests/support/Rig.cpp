#include "support/Rig.h"

#include "common/dsp/FloatCompare.h"
#include "dsp/chain/SafetyClipProbe.h"
#include "plugin/PluginProcessor.h"

#include <stdexcept>

namespace galena::measure
{

Settings at (Mode mode, int factorIndex, OversamplingFilter filter, double ceilingDb)
{
    Settings s;
    s.mode = mode;
    s.live = s.render = factorIndex;
    s.filter = filter;
    s.ceilingDb = ceilingDb;
    return s;
}

struct Rig::Recorder final : dsp::SafetyClipProbe
{
    void safetyClip (int channel, const float* before, const float* after, const float* ceiling, int n) noexcept override
    {
        if (into == nullptr)
            return;
        const auto c = (size_t) channel;
        into->before[c].insert (into->before[c].end(), before, before + n);
        into->after[c].insert (into->after[c].end(), after, after + n);
        into->ceiling[c].insert (into->ceiling[c].end(), ceiling, ceiling + n);
    }

    Capture* into = nullptr;
};

Rig::Rig (double rate, int channels, int maximumBlockSize)
    : proc (std::make_unique<GalenaProcessor>()),
      recorder (std::make_unique<Recorder>()),
      sampleRate (rate),
      numChannels (channels),
      maxBlock (maximumBlockSize)
{
    const auto set = channels == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo();
    juce::AudioProcessor::BusesLayout layout;
    layout.inputBuses.add (set);
    layout.outputBuses.add (set);
    if (! proc->setBusesLayout (layout))
        throw std::runtime_error ("GalenaProcessor refused the bus layout");

    current = Settings {};
    proc->prepareToPlay (rate, maximumBlockSize);
    proc->getChain().setSafetyClipProbe (recorder.get());
    restart (current);
}

Rig::~Rig()
{
    proc->getChain().setSafetyClipProbe (nullptr);
}

void Rig::setParameter (const char* id, float plain)
{
    auto* p = proc->getState().getParameter (id);
    if (p == nullptr)
        throw std::runtime_error (std::string ("no parameter ") + id);
    p->setValueNotifyingHost (p->convertTo0to1 (plain));
}

void Rig::set (const Settings& s)
{
    using myzel::dsp::isExactly;
    const auto first = fresh;
    const auto changed = [&] (auto a, auto b) { return first || a != b; };

    if (first || ! isExactly (s.inputDb, current.inputDb))
        setParameter (params::input, (float) s.inputDb);
    if (first || ! isExactly (s.ceilingDb, current.ceilingDb))
        setParameter (params::ceiling, (float) s.ceilingDb);
    if (changed (s.mode, current.mode))
        setParameter (params::mode, (float) static_cast<int> (s.mode));
    if (changed (s.autoGain, current.autoGain))
        setParameter (params::autoGain, s.autoGain ? 1.0f : 0.0f);
    if (first || ! isExactly (s.outputDb, current.outputDb))
        setParameter (params::output, (float) s.outputDb);
    if (changed (s.delta, current.delta))
        setParameter (params::delta, s.delta ? 1.0f : 0.0f);
    if (changed (s.bypass, current.bypass))
        setParameter (params::bypass, s.bypass ? 1.0f : 0.0f);

    auto& os = proc->getOversampling();
    if (changed (s.live, current.live))
        os.setLive (s.live);
    if (changed (s.render, current.render))
        os.setRender (s.render);
    if (changed (s.filter, current.filter))
        os.setFilter (s.filter);
    if (changed (s.offline, current.offline))
        proc->setNonRealtime (s.offline);

    fresh = false;
    current = s;
}

void Rig::restart (const Settings& s)
{
    set (s);
    proc->reset();
}

int Rig::latency() const
{
    return proc->getLatencySamples();
}

float Rig::ceilingNow() const
{
    const auto s = proc->readSettings();
    return dsp::GalenaChain::effectiveCeilingFor (s.ceilingDb, s.inputDb);
}

Rendered Rig::render (const Settings& start, const Channels& in, const RenderOptions& ro)
{
    if ((int) in.size() != numChannels)
        throw std::runtime_error ("render: the input's channels are not the rig's");

    restart (start);
    Rendered r;
    r.latency = latency();
    r.out = in;
    const auto n = (int) in[0].size();
    if (ro.capture)
        for (auto* v : { &r.capture.before, &r.capture.after, &r.capture.ceiling })
        {
            v->assign (2, {});
            for (auto& c : *v)
                c.reserve ((size_t) n);
        }
    if (ro.capture)
        r.capture.requested.reserve ((size_t) n);
    recorder->into = ro.capture ? &r.capture : nullptr;

    juce::AudioBuffer<float> buffer (numChannels, maxBlock);
    juce::MidiBuffer midi;
    auto settings = start;
    size_t k = 0;
    for (int pos = 0; pos < n;)
    {
        const auto size = std::min ({ ro.blocks[k++ % ro.blocks.size()], n - pos, maxBlock });
        if (ro.automate)
        {
            ro.automate (pos, settings);
            set (settings);
        }
        if (ro.capture)
            r.capture.requested.insert (r.capture.requested.end(), (size_t) size, ceilingNow());
        for (int c = 0; c < numChannels; ++c)
            std::copy (in[(size_t) c].begin() + pos, in[(size_t) c].begin() + pos + size, buffer.getWritePointer (c));
        juce::AudioBuffer<float> view (buffer.getArrayOfWritePointers(), numChannels, size);
        proc->processBlock (view, midi);
        for (int c = 0; c < numChannels; ++c)
            std::copy (buffer.getReadPointer (c), buffer.getReadPointer (c) + size, r.out[(size_t) c].begin() + pos);
        pos += size;
    }
    recorder->into = nullptr;
    if (ro.capture && numChannels == 1)
        for (auto* v : { &r.capture.before, &r.capture.after, &r.capture.ceiling })
            v->resize (1);
    return r;
}

} // namespace galena::measure
