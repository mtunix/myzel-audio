#pragma once

#include "ui/views/mod/ModSlots.h"
#include "ui/views/mod/ModText.h"

namespace agate::ui::mod
{

/** Where a row's cells sit, from the row's width (src/ui/DESIGN.md, Mod: the mock's columns, the Via cell taking the rest). */
struct Columns
{
    int bypass = 22, spark = 34, source = 150, target = 160, amount = 176, via = 120, menu = 26;

    static Columns forWidth (int width);
    int sourceX() const noexcept { return bypass + spark; }
    int targetX() const noexcept { return sourceX() + source; }
    int amountX() const noexcept { return targetX() + target; }
    int viaX() const noexcept { return amountX() + amount; }
};

/** A source's picture: its curve (after the slot's curve and invert), an LFO's shape, an envelope's outline. */
void drawSourceSpark (juce::Graphics&, juce::Rectangle<float>, const engine::MatrixSlot::Source&, const engine::Instrument&, juce::Colour);

class SlotRow;

/** The amount as a bipolar bar from the middle and its read-out in the target's unit; a drag, the wheel or typed entry. */
class AmountBar final : public myzel::workbench::ValueControl
{
public:
    AmountBar (SlotAmountBinding&, SlotRow&);

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;

    juce::Rectangle<float> barArea() const;
    juce::Rectangle<float> textArea() const;

    /** Where the amount at Via's minimum sits, in travel; −1 without Via. */
    float viaMark = -1.0f;

private:
    juce::Rectangle<int> entryArea() const override { return textArea().toNearestInt(); }
    juce::Justification entryJustification() const override { return juce::Justification::centredLeft; }
    bool doubleClickResets() const override { return true; }

    SlotRow& row;
};

/** The amount at Via's lowest value: a small typed field ("from +0 ct") beside the Via source. */
class ViaAmountField final : public myzel::workbench::ValueControl
{
public:
    ViaAmountField (SlotAmountBinding&, SlotRow&);

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;

private:
    juce::Rectangle<int> entryArea() const override { return getLocalBounds().reduced (0, 5); }
    bool doubleClickResets() const override { return true; }

    SlotRow& row;
};

/**
    One matrix slot as a row (src/ui/DESIGN.md, Mod): its bypass dot, the source's picture and name, the target, the amount
    bar, Via with its amount at Via's minimum, and the slot's menu. A click selects it; a right-click anywhere on it opens
    its menu. Every edit is one undo step, a drag one gesture.
*/
class SlotRow final : public juce::Component
{
public:
    struct Host
    {
        virtual ~Host() = default;
        virtual void selectSlot (const juce::String& id) = 0;
        virtual void showActionMenu (juce::Component& target, std::shared_ptr<ActionMenu>) = 0;
    };

    SlotRow (EditorModel&, Host&, juce::String slotId);
    ~SlotRow() override;

    const juce::String& slot() const noexcept { return id; }

    /** Reads the slot and repaints only what changed. */
    void update (bool selected, const Columns&);

    /** The menus (also the snapshot scenes' and the self-test's). */
    std::shared_ptr<ActionMenu> slotMenu();
    std::shared_ptr<ActionMenu> sourceMenu();
    std::shared_ptr<ActionMenu> targetMenu();
    std::shared_ptr<ActionMenu> viaMenu();

    juce::Button& getBypass() noexcept;
    juce::Button& getSource() noexcept;
    juce::Button& getTarget() noexcept;
    juce::Button& getVia() noexcept;
    juce::Button& getMenuButton() noexcept;
    AmountBar& getAmount() noexcept { return *amountBar; }
    ViaAmountField& getViaAmount() noexcept { return *viaAmount; }

    void openSlotMenu (juce::Component& target);

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void focusOfChildComponentChanged (FocusChangeType) override;

    static constexpr int height = 35;   // 34 and the rule under it (the mock)

private:
    class Bypass;
    class SourceButton;
    class TargetButton;
    class ViaButton;
    class MenuDots;

    const engine::MatrixSlot* data() const;
    void fillSlotMenu (ActionMenu&);
    void choose (const juce::String& stepName, const std::function<void (engine::MatrixSlot&)>&);

    EditorModel& model;
    Host& host;
    juce::String id;

    std::unique_ptr<Bypass> bypass;
    std::unique_ptr<SourceButton> source;
    std::unique_ptr<TargetButton> target;
    SlotAmountBinding amountBinding, viaAmountBinding;
    std::unique_ptr<AmountBar> amountBar;
    std::unique_ptr<ViaButton> via;
    std::unique_ptr<ViaAmountField> viaAmount;
    std::unique_ptr<MenuDots> menuButton;

    Columns columns;
    bool selected = false, shownBypassed = false;
    std::uint64_t shownRevision = 0;

    JUCE_DECLARE_NON_COPYABLE (SlotRow)
};

} // namespace agate::ui::mod
