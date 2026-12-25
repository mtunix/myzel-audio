#include "common/plugin/SessionSnapshot.h"

namespace myzel::plugin
{

SessionSnapshot::SessionSnapshot (juce::AudioProcessorValueTreeState& state)
    : apvts (state)
{
    // On the APVTS's own handle, not a copy: a restored session redirects it, and this follows.
    apvts.state.addListener (this);
    publish();
}

SessionSnapshot::~SessionSnapshot()
{
    apvts.state.removeListener (this);
}

juce::ValueTree SessionSnapshot::copy() const
{
    juce::ValueTree held;
    {
        const juce::ScopedLock sl (lock);
        held = latest;
    }
    return held.createCopy();
}

void SessionSnapshot::publish()
{
    auto fresh = apvts.state.createCopy();
    {
        const juce::ScopedLock sl (lock);
        std::swap (latest, fresh);
    }
    published.fetch_add (1);
    // The copy it replaced is released here, outside the lock.
}

} // namespace myzel::plugin
