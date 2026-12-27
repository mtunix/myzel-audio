#pragma once

#include "common/ui/workbench/Widgets.h"
#include "dsp/link/Layout.h"
#include "ui/SpinelController.h"

#include <functional>
#include <memory>
#include <vector>

namespace spinel::ui
{

/** One double's Tightness as the lead's window shows it. `held`: the user's own value, while his gesture lasts. */
struct RemoteTightness
{
    std::uint64_t id = 0;       // link::DoubleInfo's; 0 once the double has left the list
    float percent = 0.0f;
    bool held = false;
};

/**
    The Tightness of one double or of several at once, as a kit control's value: each edit is asked of the doubles
    through the link, and a gesture is one step in the lead's history (DESIGN.md, Doubles' list).
*/
class TightnessBinding final : public wb::ValueBinding
{
public:
    using Values = std::vector<std::shared_ptr<RemoteTightness>>;

    /** `open` is the list's one open gesture: beginning another ends it, so two never overlap on a double. */
    TightnessBinding (SpinelController&, const char* helpId, TightnessBinding*& open, std::function<Values()>);
    ~TightnessBinding() override;

    wb::HelpText help() const override;
    /** The mean where they differ. */
    float position() const override;
    float defaultPosition() const override;
    void begin() override;
    void setPosition (float) override;
    void end() override;
    juce::String text() const override;
    void setFromText (const juce::String&) override;
    float step() const override;
    juce::StringArray parameterIds() const override { return {}; }

private:
    struct Edited
    {
        std::shared_ptr<RemoteTightness> value;
        float before;
    };

    SpinelController& controller;
    const juce::String helpId;
    TightnessBinding*& open;
    std::function<Values()> values;
    std::vector<Edited> editing;
    bool asked = false;

    JUCE_DECLARE_NON_COPYABLE (TightnessBinding)
};

/** The lead's window: a row for each double that follows it, with its state and its Tightness. */
class DoublesList final : public wb::Control
{
public:
    explicit DoublesList (SpinelController&);
    ~DoublesList() override;

    struct Row
    {
        std::uint64_t id = 0;
        juce::String name;
        std::uint32_t status = 0;
        int toCheck = 0;
        float tightness = 0.0f;
        std::uint32_t flags = 0;        // link::DoubleFlags
        link::Parts learned {}, changed {};
    };
    /** The doubles as they are now. A row stays its double's, so a gesture on it goes on. */
    void show (const std::vector<Row>&);
    const std::vector<Row>& rows() const noexcept { return shown; }
    int preferredHeight() const noexcept { return std::max (1, static_cast<int> (shown.size())) * rowHeight; }

    /** Every double's Tightness as one value; "mixed" where they differ. */
    TightnessBinding& everyTightness() noexcept { return every; }
    wb::ValueField& tightnessOf (int row);

    void update() override;
    void paint (juce::Graphics&) override;
    void resized() override;

    static constexpr int rowHeight = 34;

private:
    class Line;

    SpinelController& controller;
    TightnessBinding* open = nullptr;
    std::vector<Row> shown;
    std::vector<std::unique_ptr<Line>> lines;
    TightnessBinding every;
};

} // namespace spinel::ui
