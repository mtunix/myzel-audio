#pragma once

#include "common/ui/workbench/DrawCache.h"
#include "common/ui/workbench/Widgets.h"
#include "dsp/build/Drop.h"
#include "dsp/build/Operation.h"

#include <array>
#include <optional>

namespace agate::ui
{

/**
    What the Map shows while files are dragged over it (src/ui/DESIGN.md, Map, Dropping files; board 06): the five
    drop targets as cards over a veil, the hot one under the pointer, Slice and Zone per note dimmed for more than one
    file; the root-key and layer order the analysis takes; a pill with the files at the pointer. One instrument file
    dragged alone shows that it opens instead. It takes no mouse: the Map is the drop target and asks it where.
*/
class DropOverlay final : public juce::Component
{
public:
    DropOverlay();

    static constexpr int numTargets = 5;
    static constexpr std::array<build::DropTarget, numTargets> targets { build::DropTarget::chromatic, build::DropTarget::optimized,
                                                                         build::DropTarget::velocityStack, build::DropTarget::slice,
                                                                         build::DropTarget::zonePerNote };

    /** Starts showing a drag of these paths; `intoEmpty`: the instrument has no zones (the drop fills its group). */
    void begin (const juce::StringArray& paths, bool intoEmpty);
    void end();
    bool isActive() const noexcept { return active; }

    /** The pointer moved (overlay coordinates): the hot card and the pill follow, repainting only what changed. */
    void pointerAt (juce::Point<float>);

    /** The target whose card holds the point, if it takes this drag. */
    std::optional<build::DropTarget> targetAt (juce::Point<float>) const;
    std::optional<build::DropTarget> hotTarget() const noexcept { return hot; }

    /** One instrument file: a release anywhere opens it (OPERATIONS.md, drop of one instrument file). */
    bool opensInstrument() const noexcept { return openOnly; }

    /** Slice and Zone per note take one audio file; a folder may hold many. */
    bool enabled (build::DropTarget) const noexcept;

    /** A target's card in overlay coordinates. */
    juce::Rectangle<float> cardOf (build::DropTarget t) const noexcept { return cards[(size_t) indexOf (t)]; }

    const juce::StringArray& files() const noexcept { return paths; }

    /** What the drag carries, as the title and the pill say it: "12 files", "1 folder", "3 items" for both. */
    const juce::String& getLoad() const noexcept { return load; }

    static juce::String nameOf (build::DropTarget);
    static juce::String helpIdOf (build::DropTarget);

    /** "felt_mf_*.flac" for many files, the name for one. */
    static juce::String pattern (const juce::StringArray& paths);

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    static int indexOf (build::DropTarget) noexcept;
    juce::Rectangle<int> pillArea() const;
    void paintCard (juce::Graphics&, int index);

    juce::StringArray paths;
    juce::String load;
    bool active = false, intoEmptyInstrument = false, openOnly = false, many = false;
    bool counted = true;    // no folder among the paths: their number is the files'
    std::optional<build::DropTarget> hot;
    juce::Point<float> pointer;
    std::array<juce::Rectangle<float>, numTargets> cards {};
    juce::Rectangle<float> titleArea, optionsArea, noteArea;
    std::array<juce::Path, numTargets> icons;
    juce::SharedResourcePointer<myzel::workbench::Fonts> fonts;
    myzel::workbench::ChipCache chips;
};

/**
    A drop's progress over the Map while its operation runs: the operation's name, a bar and Cancel (OPERATIONS.md,
    What every operation shares). The frame clock moves it; it repaints when the bar moves a pixel.
*/
class DropProgress final : public juce::Component
{
public:
    DropProgress();

    void follow (std::shared_ptr<build::Operation>);
    const std::shared_ptr<build::Operation>& operation() const noexcept { return op; }

    /** Once a frame: hidden once the operation finished. */
    void update();

    myzel::workbench::ToolButton& cancelButton() noexcept { return cancel; }

    static constexpr int height = 34, width = 300;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    std::shared_ptr<build::Operation> op;
    int shownPixels = -1;
    juce::String name;
    myzel::workbench::ToolButton cancel { "Cancel", myzel::workbench::Icon::none, "Cancel" };
    juce::SharedResourcePointer<myzel::workbench::Fonts> fonts;
    juce::Rectangle<float> bar;
};

} // namespace agate::ui
