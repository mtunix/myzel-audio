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

juce::ValueTree SessionSnapshot::copyWithParameters() const
{
    auto state = copy();

    // As the APVTS's own flush: a value the tree holds already keeps its type and text.
    for (auto child : state)
        if (const auto* value = apvts.getRawParameterValue (child["id"].toString()))
            if (const auto now = value->load(); ! child.hasProperty ("value") || ! juce::approximatelyEqual ((float) child["value"], now))
                child.setProperty ("value", now, nullptr);

    return state;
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
