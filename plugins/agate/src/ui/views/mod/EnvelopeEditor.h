#pragma once

#include "common/ui/PressOwner.h"
#include "common/ui/workbench/Bindings.h"
#include "ui/AgateController.h"
#include "ui/ImageCache.h"
#include "ui/views/mod/ModSlots.h"

namespace agate::ui::mod
{

/** What an envelope picture shows: the DAHDSR's times (s), its sustain (0 … 1), the three curves (−1 … 1), velocity. */
struct EnvelopeValues
{
    float delay = 0.0f, attack = 0.0f, hold = 0.0f, decay = 0.5f, sustain = 1.0f, release = 0.15f;
    float attackCurve = 0.0f, decayCurve = 1.0f, releaseCurve = 1.0f;
    float velocity = 0.0f;
    engine::VelocityPreset velocityCurve = engine::VelocityPreset::square;
    bool customVelocityCurve = false;

    bool operator== (const EnvelopeValues&) const = default;
};

/** The segment law of the engine NOTES (Envelopes): from a to b at u = t/T in 0 … 1 with the curve c, κ = c·ln 1001. */
float segmentLevel (float a, float b, float c, float u);

/**
    One envelope drawn and draggable (src/ui/DESIGN.md, Mod): the handles move the delay, attack, hold, decay with the
    sustain level, and release; the dot in the middle of the attack, decay and release bends its curve. ENV 1's attack,
    decay, sustain and release are the host parameters (a drag is their gesture); everything else is instrument data (a
    drag is one instrument gesture). Double-click a handle for its default; right-click to add modulation to it.
*/
class EnvelopeEditor final : public myzel::workbench::Control
{
public:
    enum class Handle { none, delay, attack, hold, decay, release, attackCurve, decayCurve, releaseCurve };

    EnvelopeEditor (EditorModel&, int envelope);
    ~EnvelopeEditor() override;

    int envelope() const noexcept { return env; }
    EnvelopeValues read() const;

    void update() override;
    void paint (juce::Graphics&) override;
    void resized() override;

    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

    /** Where a handle is drawn now (the self-test drags it), and the target it modulates. */
    juce::Point<float> handlePosition (Handle) const;
    static engine::ModTarget targetOf (int envelope, Handle);

    /** How often the picture under the handles was rendered (the self-test: frames alone do not). */
    int renderCount() const noexcept { return cache.renderCount(); }

private:
    struct Geometry
    {
        juce::Rectangle<float> plot;
        float scale = 1.0f, sustainWidth = 0.0f;
        std::array<float, 7> x {};      // start, after delay, attack, hold, decay, key up, release end
    };

    Geometry geometry (const EnvelopeValues&, float frozenScale) const;
    float timeWidth (float seconds, float maximum) const;
    float widthToTime (float width, float maximum) const;
    Handle hit (juce::Point<float>) const;
    juce::Path curvePath (const EnvelopeValues&, const Geometry&, float gain, bool closed) const;
    void renderPicture (juce::Graphics&, const EnvelopeValues&, const Geometry&);

    void beginDrag (Handle);
    void dragTo (Handle, const EnvelopeValues& start, juce::Point<float> delta, float fine);
    void endDrag();
    void endPress();
    void writeParameter (const char* id, float plain);
    void resetHandle (Handle);
    bool isParameter (Handle) const noexcept;

    EditorModel& model;
    AgateController& controller;
    const int env;

    EnvelopeValues shown;
    Handle hovered = Handle::none, dragging = Handle::none;
    bool dragStarted = false, fineDrag = false;
    myzel::ui::PressOwner press;
    EnvelopeValues dragStart;       // where the drag began, or Shift last changed
    float dragScale = 0.0f;
    juce::Point<float> downAt;

    ImageCache cache;
};

/** An envelope's page in the Mod panel: the picture, six knobs (Delay … Release), velocity and the curves. */
class EnvelopePage final : public juce::Component
{
public:
    EnvelopePage (EditorModel&, int envelope);

    int envelope() const noexcept { return env; }
    ~EnvelopePage() override;

    void update();
    void resized() override;
    void paint (juce::Graphics&) override;

    EnvelopeEditor& getGraph() noexcept { return graph; }
    myzel::workbench::RingKnob& getKnob (int stage) noexcept { return *knobs[(size_t) stage]; }   // delay, attack, hold, decay, sustain, release
    myzel::workbench::ValueField& getVelocity() noexcept { return *velocity; }
    myzel::workbench::ValueField& getCurve (int segment) noexcept { return *curves[(size_t) segment]; }   // attack, decay, release
    myzel::workbench::MenuButton* getVelocityCurve() noexcept { return velocityCurve.get(); }

    void setCompact (bool c);

private:
    juce::PopupMenu velocityCurveMenu() const;

    EditorModel& model;
    const int env;
    EnvelopeEditor graph;
    std::vector<std::unique_ptr<myzel::workbench::ValueBinding>> bindings;
    std::array<std::unique_ptr<myzel::workbench::RingKnob>, 6> knobs;
    std::unique_ptr<myzel::workbench::ValueField> velocity;
    std::array<std::unique_ptr<myzel::workbench::ValueField>, 3> curves;
    std::unique_ptr<myzel::workbench::MenuButton> velocityCurve;
    juce::Rectangle<int> velocityCurveLabel;
    bool compact = false;
};

} // namespace agate::ui::mod
