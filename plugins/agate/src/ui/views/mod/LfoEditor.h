#pragma once

#include "common/ui/workbench/Bindings.h"
#include "ui/ImageCache.h"
#include "ui/views/mod/ModSlots.h"

namespace agate::ui::mod
{

/** An LFO's value at a time after the note-on, as the engine NOTES (LFOs) define it: 0 for the delay, the shape at the
    running phase, scaled by the fade's ramp. Synced rates at 120 BPM (the picture's tempo). Random shapes draw a fixed
    sequence, since each voice draws its own. */
float lfoValueAt (const engine::LfoSettings&, double seconds);

/** The length of one cycle in seconds (synced: at 120 BPM). */
double lfoPeriod (const engine::LfoSettings&);

/** One LFO drawn from the note-on (src/ui/DESIGN.md, Mod): its delay, its fade and two cycles of its shape after them. */
class LfoGraph final : public myzel::workbench::Control
{
public:
    LfoGraph (EditorModel&, int lfo);

    void update() override;
    void paint (juce::Graphics&) override;
    void resized() override { cache.invalidate(); }
    void mouseDown (const juce::MouseEvent&) override;

    int renderCount() const noexcept { return cache.renderCount(); }

private:
    void render (juce::Graphics&, const engine::LfoSettings&);

    EditorModel& model;
    const int lfo;
    engine::LfoSettings shown;
    ImageCache cache;
};

/** An LFO's rate: free in Hz on a log scale (0.01 … 100), or a note value when synced; one control for both. */
class LfoRateBinding final : public myzel::workbench::ValueBinding
{
public:
    LfoRateBinding (EditorModel&, int lfo);

    myzel::workbench::HelpText help() const override;
    float position() const override;
    float defaultPosition() const override;
    void begin() override;
    void setPosition (float travel) override;
    void end() override;
    juce::String text() const override;
    void setFromText (const juce::String&) override;
    float step() const override;
    float stepFrom (float position, float travel) const override;
    juce::StringArray parameterIds() const override { return {}; }

    static juce::String hertzText (float hz);

private:
    const engine::LfoSettings& settings() const;
    static float hertzAt (float travel);
    void write (const std::function<void (engine::LfoSettings&)>&);

    EditorModel& model;
    const int lfo;
};

/** An LFO's page in the Mod panel: the picture, Rate, Delay, Fade and Phase, the shape, sync, poly or mono, random phase. */
class LfoPage final : public juce::Component
{
public:
    LfoPage (EditorModel&, int lfo);

    int index() const noexcept { return lfo; }
    ~LfoPage() override;

    void update();
    void resized() override;
    void paint (juce::Graphics&) override;
    void setCompact (bool c);

    LfoGraph& getGraph() noexcept { return graph; }
    myzel::workbench::RingKnob& getKnob (int i) noexcept { return *knobs[(size_t) i]; }     // rate, delay, fade, phase
    myzel::workbench::MenuButton& getShape() noexcept { return shape; }
    myzel::workbench::Segmented& getSync() noexcept { return sync; }
    myzel::workbench::Segmented& getMode() noexcept { return mode; }
    myzel::workbench::Segmented& getStart() noexcept { return start; }

private:
    const engine::LfoSettings& settings() const;
    void edit (const juce::String& name, const std::function<void (engine::LfoSettings&)>&);

    EditorModel& model;
    const int lfo;
    LfoGraph graph;
    std::vector<std::unique_ptr<myzel::workbench::ValueBinding>> bindings;
    std::array<std::unique_ptr<myzel::workbench::RingKnob>, 4> knobs;
    myzel::workbench::MenuButton shape { "Shape" };
    myzel::workbench::Segmented sync { "Rate", { "Free", "Sync" } };
    myzel::workbench::Segmented mode { "Runs", { "Per voice", "Global" } };
    myzel::workbench::Segmented start { "Start", { "Phase", "Random" } };
    juce::Rectangle<int> shapeLabel;
    bool compact = false;
};

} // namespace agate::ui::mod
