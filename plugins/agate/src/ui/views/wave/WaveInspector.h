#pragma once

#include "common/ui/workbench/Widgets.h"
#include "dsp/engine/Instrument.h"
#include "ui/DisabledCover.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace agate::ui
{

class WaveView;

/**
    The zone inspector (board 03's right column; src/ui/DESIGN.md, Wave, Inspector): the shown zone's root, tune, keys,
    velocities, level, pan, output, one shot; its loop's mode, crossfade and shape, play to end; Flex with its type,
    Follow tempo and Speed; and the zone's actions, Auto-loop, Crop, Normalise and Find root key, through the M2
    operations. Every field edits the shown zone alone, one undo step (a drag one gesture). The Wave view owns it and
    the editor places it in the right column (View::ownPanel), so it is not the view's child.
*/
class WaveInspector final : public juce::Component
{
public:
    explicit WaveInspector (WaveView&);
    ~WaveInspector() override;

    /** Once per frame and on a model change: each control compares and repaints only on a change. */
    void update();

    void paint (juce::Graphics&) override;
    void resized() override;

    /** A zone value as a field's: read from the shown zone, written to it as one edit or one gesture. */
    class ZoneValue;

    myzel::workbench::ValueField& field (const juce::String& helpId);
    myzel::workbench::Segmented& getLoopMode() noexcept { return loopMode; }
    myzel::workbench::Switch& getOneShot() noexcept { return oneShot; }
    myzel::workbench::Switch& getFlex() noexcept { return flex; }
    myzel::workbench::FilledButton& getAutoLoop() noexcept { return autoLoop; }
    myzel::workbench::MenuButton& getCrop() noexcept { return crop; }
    myzel::workbench::MenuButton& getOutput() noexcept { return output; }
    myzel::workbench::ToolButton& getRelink() noexcept { return relink; }

    juce::PopupMenu outputMenu() const;
    void performOutputItem (int itemId);
    juce::PopupMenu shapeMenu() const;
    void performShapeItem (int itemId);
    juce::PopupMenu cropMenu() const;
    void performCropItem (int itemId);

    /** Rows the layout left out for want of height (the self-test checks none at the default size). */
    int hiddenRows() const noexcept { return hidden; }

private:
    void showMenu (juce::Component&, juce::PopupMenu, std::function<void (int)>);

    /** Over the fields: why there is no audio, else why Flex is not playing. */
    juce::String noteText() const;
    void setSwitch (myzel::workbench::Switch&, const char* helpId, std::function<bool (const engine::Zone&)> get,
                    std::function<void (engine::Zone&)> toggle, const juce::String& editName);
    myzel::workbench::ValueField& addField (std::unique_ptr<ZoneValue>, const juce::String& label);

    WaveView& view;
    juce::SharedResourcePointer<myzel::workbench::Fonts> fonts;

    std::vector<std::unique_ptr<ZoneValue>> values;
    std::vector<std::unique_ptr<myzel::workbench::ValueField>> fields;

    myzel::workbench::MenuButton output { "Output" }, shape { "Crossfade shape" }, crop { "Crop" };
    myzel::workbench::Switch oneShot { "One shot" }, playToEnd { "Play to end on release" }, snap { "Snap to zero crossings" },
                             flex { "Flex" }, followTempo { "Follow tempo" };
    myzel::workbench::Segmented loopMode { "Loop", { "Off", "Forward", "Alternate", "Reverse" } };
    myzel::workbench::Segmented flexType { "Flex type", { "Rhythmic", "Tonal" } };
    myzel::workbench::Segmented speed { "Speed", { juce::String::fromUTF8 ("\xc2\xbd\xc3\x97"), juce::String::fromUTF8 ("1\xc3\x97"),
                                                   juce::String::fromUTF8 ("2\xc3\x97") } };
    myzel::workbench::FilledButton autoLoop { "Auto-loop" };
    myzel::workbench::ToolButton normalise { "Normalise", myzel::workbench::Icon::none, "Normalise" },
                                 findRoot { "Find root key", myzel::workbench::Icon::none, "Find root" },
                                 relink { "Relink", myzel::workbench::Icon::none, "Relink..." };

    std::unique_ptr<DisabledCover> autoLoopCover, cropCover;

    std::vector<std::pair<myzel::workbench::Switch*, std::function<bool (const engine::Zone&)>>> zoneSwitches;
    std::vector<std::pair<juce::String, juce::Rectangle<int>>> switchLabels;
    std::vector<juce::Rectangle<int>> dividers;
    juce::Rectangle<int> titleArea, noteArea, loopCaption;
    int hidden = 0;
    bool showingZone = true;
    juce::String shown;

    JUCE_DECLARE_NON_COPYABLE (WaveInspector)
};

} // namespace agate::ui
