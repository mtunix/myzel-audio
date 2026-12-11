#include "plugin/OversamplingState.h"

#include <array>

namespace galena
{

namespace
{
    struct Key
    {
        const juce::Identifier& id;
        int count;
        int defaultValue;
    };

    const std::array<Key, 3>& keys()
    {
        static const OversamplingSettings defaults;
        static const std::array<Key, 3> k { { { stateKeys::osLive, numOversamplingFactors, defaults.live },
                                              { stateKeys::osRender, numOversamplingFactors, defaults.render },
                                              { stateKeys::osFilter, numOversamplingFilters, static_cast<int> (defaults.filter) } } };
        return k;
    }

    int valueOf (const juce::ValueTree& tree, const Key& k)
    {
        return OversamplingState::parse (tree.getProperty (k.id), k.count).value_or (k.defaultValue);
    }
}

OversamplingState::OversamplingState (myzel::plugin::PresetHost& h)
    : host (h)
{
    repair (host.getState().state);

    // On the APVTS's own handle, not a copy: a restored session redirects it, and this follows.
    host.getState().state.addListener (this);
    sync();
}

OversamplingState::~OversamplingState()
{
    host.getState().state.removeListener (this);
}

std::optional<int> OversamplingState::parse (const juce::var& property, int count)
{
    if (property.isVoid() || property.isUndefined() || property.isObject() || property.isArray() || property.isBinaryData())
        return std::nullopt;

    const auto text = property.toString().trim();
    if (text.isEmpty() || text.length() > 2 || ! text.containsOnly ("0123456789"))
        return std::nullopt;

    const auto value = text.getIntValue();
    return value < count ? std::optional<int> (value) : std::nullopt;
}

OversamplingSettings OversamplingState::current() const noexcept
{
    OversamplingSettings s;
    s.live = live.load (std::memory_order_relaxed);
    s.render = render.load (std::memory_order_relaxed);
    s.filter = static_cast<OversamplingFilter> (filter.load (std::memory_order_relaxed));
    return s;
}

void OversamplingState::writeTo (juce::ValueTree& savedState) const
{
    const auto s = current();
    savedState.setProperty (stateKeys::osLive, s.live, nullptr);
    savedState.setProperty (stateKeys::osRender, s.render, nullptr);
    savedState.setProperty (stateKeys::osFilter, static_cast<int> (s.filter), nullptr);
}

void OversamplingState::setLive (int factorIndex)
{
    set (stateKeys::osLive, juce::jlimit (0, numOversamplingFactors - 1, factorIndex), "Live oversampling");
}

void OversamplingState::setRender (int factorIndex)
{
    set (stateKeys::osRender, juce::jlimit (0, numOversamplingFactors - 1, factorIndex), "Render oversampling");
}

void OversamplingState::setFilter (OversamplingFilter f)
{
    set (stateKeys::osFilter, static_cast<int> (f), "Oversampling filter");
}

void OversamplingState::set (const juce::Identifier& key, int value, const juce::String& undoName)
{
    jassert (juce::MessageManager::existsAndIsCurrentThread());

    auto state = host.getState().state;
    if (state.getProperty (key) == juce::var (value))
        return;

    auto& undo = host.getUndoManager();
    undo.beginNewTransaction (undoName);
    state.setProperty (key, value, &undo);
}

std::vector<myzel::plugin::PresetStateProperty> OversamplingState::presetProperties()
{
    std::vector<myzel::plugin::PresetStateProperty> properties;
    for (const auto& k : keys())
        properties.push_back ({ k.id, k.defaultValue });
    return properties;
}

void OversamplingState::repair (juce::ValueTree& savedState)
{
    for (const auto& k : keys())
        if (! parse (savedState.getProperty (k.id), k.count).has_value())
            savedState.setProperty (k.id, k.defaultValue, nullptr);
}

void OversamplingState::repairAfterPreset()
{
    auto state = host.getState().state;
    for (const auto& k : keys())
        if (! parse (state.getProperty (k.id), k.count).has_value())
            state.setProperty (k.id, k.defaultValue, &host.getUndoManager());
}

void OversamplingState::sync()
{
    const auto state = host.getState().state;
    live.store (valueOf (state, keys()[0]), std::memory_order_relaxed);
    render.store (valueOf (state, keys()[1]), std::memory_order_relaxed);
    const auto previousFilter = filter.exchange (valueOf (state, keys()[2]), std::memory_order_relaxed);

    if (previousFilter != filter.load (std::memory_order_relaxed) && onFilterChanged != nullptr)
        onFilterChanged();
}

void OversamplingState::valueTreePropertyChanged (juce::ValueTree& tree, const juce::Identifier& property)
{
    if (tree == host.getState().state && (property == stateKeys::osLive || property == stateKeys::osRender || property == stateKeys::osFilter))
        sync();
}

void OversamplingState::valueTreeRedirected (juce::ValueTree&)
{
    sync();
}

} // namespace galena
