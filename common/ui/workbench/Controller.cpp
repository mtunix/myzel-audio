#include "common/ui/workbench/Controller.h"

#include "common/ui/workbench/Theme.h"

namespace myzel::workbench
{

HelpText Controller::help (const juce::String& id) const
{
    const auto make = [&id] (const char* title, const char* text) { return HelpText { title, text, id }; };
    if (id == "preset")     return make ("Preset", "Click to browse, save or rename presets; a dot means unsaved changes.");
    if (id == "presetPrev") return make ("Previous preset", "Steps to the preset before this one.");
    if (id == "presetNext") return make ("Next preset", "Steps to the next preset.");
    if (id == "ab")         return make ("A/B", "Switch between two settings to compare them; right-click to copy the one you hear to the other.");
    if (id == "undo")       return make ("Undo", "Takes back the last edit (Ctrl/Cmd+Z).");
    if (id == "redo")       return make ("Redo", "Does the undone edit again (Ctrl/Cmd+Shift+Z).");
    if (id == "latency")    return make ("Latency", "The delay the plugin adds, which the host makes up for.");
    if (id == "settings")   return make ("Settings", "Theme, window size and help.");
    return {};
}

float Controller::step (const juce::String&) const
{
    return 1.0f / 40.0f;
}

float Controller::plain (const char* id) const
{
    auto& p = parameter (id);
    return p.convertFrom0to1 (p.getValue());
}

float Controller::normalised (const char* id) const
{
    return parameter (id).getValue();
}

juce::String Controller::text (const char* id) const
{
    auto& p = parameter (id);
    return withMinus (p.getText (p.getValue(), 64));
}

void Controller::setNormalised (const char* id, float value01)
{
    auto& p = parameter (id);
    value01 = juce::jlimit (0.0f, 1.0f, value01);

    getUndoManager().beginNewTransaction();
    p.beginChangeGesture();
    p.setValueNotifyingHost (value01);
    p.endChangeGesture();
}

void Controller::setPlain (const char* id, float value)
{
    setNormalised (id, parameter (id).convertTo0to1 (value));
}

void Controller::toggle (const char* id)
{
    setNormalised (id, normalised (id) >= 0.5f ? 0.0f : 1.0f);
}

void Controller::resetToDefault (const char* id)
{
    setNormalised (id, parameter (id).getDefaultValue());
}

void Controller::setFromText (const char* id, const juce::String& typed)
{
    auto& p = parameter (id);
    const auto value = p.getValueForText (typed.trim());

    if (! juce::approximatelyEqual (value, p.getValue()))
        setNormalised (id, value);
}

void Controller::beginEdit (const char* id, bool newTransaction)
{
    if (newTransaction)
        getUndoManager().beginNewTransaction();
    parameter (id).beginChangeGesture();
}

void Controller::endEdit (const char* id)
{
    parameter (id).endChangeGesture();
}

void Controller::setHover (const juce::Component* source, const HelpText& help)
{
    hoverSource = const_cast<juce::Component*> (source);
    hoverHelp = help;
}

void Controller::clearHover (const juce::Component* source)
{
    if (hoverSource.getComponent() == source)
    {
        hoverSource = nullptr;
        hoverHelp = {};
    }
}

void Controller::setFocusHelp (const juce::Component* source, const HelpText& help)
{
    focusSource = const_cast<juce::Component*> (source);
    focusHelp = help;
}

void Controller::clearFocusHelp (const juce::Component* source)
{
    if (focusSource.getComponent() == source)
    {
        focusSource = nullptr;
        focusHelp = {};
    }
}

HelpText Controller::currentHelp() const
{
    if (flashLeft > 0.0f)
        return flashHelp;
    if (hoverSource != nullptr)
        return hoverHelp;
    if (focusSource != nullptr)
        return focusHelp;
    return {};
}

const juce::Component* Controller::currentHelpSource() const
{
    if (flashLeft > 0.0f)
        return nullptr;
    return hoverSource != nullptr ? hoverSource.getComponent() : focusSource.getComponent();
}

void Controller::flash (const juce::String& title, const juce::String& message)
{
    flashHelp = { title, message };
    flashLeft = flashSeconds;
}

void Controller::tick (float dt)
{
    if (flashLeft > 0.0f)
        flashLeft = std::max (0.0f, flashLeft - dt);
}

} // namespace myzel::workbench
