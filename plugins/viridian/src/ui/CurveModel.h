#pragma once

#include "dsp/models/EqModel.h"

#include <array>
#include <memory>

namespace viridian::ui
{

/** The parameters the drawn response depends on. */
struct CurveState
{
    Model model = Model::inductor;
    bool alt = false;
    bool eqIn = true;
    double tolerance = 0.0;         // 0 ... 1
    double sampleRate = 48000.0;
    SlotPositions positions {};

    bool operator== (const CurveState&) const = default;
};

/**
    The curve window's response: a model of the same class the audio thread runs, built for the same
    settings and asked for the response it realises, so the curve is what is heard (tests: "drawn is
    heard"). No audio passes through it. Message thread only.

    The sum is ready when setState() returns; the slots' own curves follow one per step(), since each
    is a build of its own (the other slots flat, as in the circuit: slots may interact in the sum).
*/
class CurveModel
{
public:
    static constexpr int numPoints = 321;
    static constexpr float minHz = 10.0f, maxHz = 30000.0f;

    using Curve = std::array<float, (size_t) numPoints>;    // dB

    CurveModel();
    ~CurveModel();

    /** Returns true when the state is new and the sum has changed. */
    bool setState (const CurveState&);
    const CurveState& getState() const noexcept { return state; }

    /** Computes the next stale slot curve; false when nothing was left to do. */
    bool step();

    const Curve& getSum() const noexcept { return sum; }

    /** The curve of one slot alone. */
    const Curve& getSlot (Slot s) const noexcept { return slots[(size_t) s]; }

    /** False while a slot leaves the sound alone (gain flat, filter Off) or the model lacks it. */
    bool isActive (Slot) const noexcept;

    /** The sum at any frequency, by interpolation between the points. */
    float sumAt (float hz) const noexcept;

    static float frequencyAt (int point) noexcept;

    /** The last point below the Nyquist frequency: the curve ends there. */
    int lastPoint() const noexcept;

    static float proportionOf (float hz) noexcept;      // 0 at minHz, 1 at maxHz (log)
    static float hzAt (float proportion) noexcept;

private:
    dsp::EqModel& modelFor (Model);
    void compute (const SlotPositions&, Curve&);

    std::array<std::unique_ptr<dsp::EqModel>, (size_t) numModels> models;
    std::array<double, (size_t) numModels> preparedRates {};
    CurveState state;
    bool hasState = false;
    Curve sum {};
    std::array<Curve, (size_t) numSlots> slots {};
    std::array<bool, (size_t) numSlots> stale {};
    int nextSlot = 0;
};

/** The control that carries a slot's frequency; every slot has one. */
Control frequencyControl (Slot) noexcept;

/** The control that carries a slot's gain; numControls' value for the filters, which have none. */
Control gainControl (Slot) noexcept;
Control qControl (Slot) noexcept;
Control shapeControl (Slot) noexcept;
inline constexpr auto noControl = static_cast<Control> (numControls);

} // namespace viridian::ui
