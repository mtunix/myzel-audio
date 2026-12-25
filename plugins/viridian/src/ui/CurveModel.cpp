#include "ui/CurveModel.h"

#include "common/dsp/FloatCompare.h"
#include "dsp/models/ModelFactory.h"

#include <algorithm>
#include <cmath>

namespace viridian::ui
{

namespace
{
    constexpr int blockSize = 64;       // the instance never processes audio

    /** The state's positions with every slot but one at its flat point. */
    SlotPositions onlySlot (const CurveState& s, Slot slot) noexcept
    {
        auto p = flatPositions (s.model);
        for (int i = 0; i < numControls; ++i)
            if (slotOf (static_cast<Control> (i)) == slot)
                p[(size_t) i] = s.positions[(size_t) i];
        return p;
    }
}

CurveModel::CurveModel() = default;
CurveModel::~CurveModel() = default;

float CurveModel::proportionOf (float hz) noexcept
{
    return std::log (std::max (hz, 1.0e-3f) / minHz) / std::log (maxHz / minHz);
}

float CurveModel::hzAt (float proportion) noexcept
{
    return minHz * std::pow (maxHz / minHz, proportion);
}

float CurveModel::frequencyAt (int point) noexcept
{
    return hzAt ((float) point / (float) (numPoints - 1));
}

int CurveModel::lastPoint() const noexcept
{
    const auto nyquist = 0.4995f * (float) state.sampleRate;
    return std::clamp ((int) std::floor (proportionOf (nyquist) * (float) (numPoints - 1)), 1, numPoints - 1);
}

dsp::EqModel& CurveModel::modelFor (Model m)
{
    const auto i = (size_t) m;
    if (models[i] == nullptr)
        models[i] = dsp::createModel (m);
    if (! myzel::dsp::isExactly (preparedRates[i], state.sampleRate))
    {
        // A model leaves its stages' prepare() to its runner, as EqChain does.
        models[i]->prepare (state.sampleRate, blockSize, 1);
        for (auto* stage : models[i]->stages())
        {
            const auto factor = stage->rate() == dsp::Stage::Rate::oversampled ? 2 : 1;
            stage->prepare (factor * state.sampleRate, factor * blockSize, 1);
        }
        preparedRates[i] = state.sampleRate;
    }
    return *models[i];
}

void CurveModel::compute (const SlotPositions& positions, Curve& curve)
{
    auto& m = modelFor (state.model);

    dsp::ModelSettings s;
    s.eq = resolveEq (state.model, state.alt, positions);
    s.eqIn = state.eqIn;
    s.tolerance = state.tolerance;
    m.setSettings (s);
    m.build();

    const auto last = lastPoint();
    for (int i = 0; i <= last; ++i)
        curve[(size_t) i] = (float) (20.0 * std::log10 (std::max (std::abs (m.networkResponse ((double) frequencyAt (i)) * m.ironResponse ((double) frequencyAt (i))), 1.0e-9)));
    std::fill (curve.begin() + last + 1, curve.end(), curve[(size_t) last]);
}

bool CurveModel::setState (const CurveState& s)
{
    if (hasState && s == state)
        return false;

    const auto previous = state;
    state = s;
    const auto first = ! hasState;
    hasState = true;
    compute (state.positions, sum);

    // A slot's own curve depends on its own controls alone.
    auto shared = previous;
    shared.positions = state.positions;
    const auto everySlot = first || shared != state;
    for (int slot = 0; slot < numSlots; ++slot)
        stale[(size_t) slot] = stale[(size_t) slot] || everySlot
                               || onlySlot (previous, static_cast<Slot> (slot)) != onlySlot (state, static_cast<Slot> (slot));
    return true;
}

bool CurveModel::step()
{
    for (int k = 0; k < numSlots; ++k)
    {
        const auto slot = (nextSlot + k) % numSlots;
        if (! stale[(size_t) slot])
            continue;
        stale[(size_t) slot] = false;
        nextSlot = (slot + 1) % numSlots;
        if (! isActive (static_cast<Slot> (slot)))
            continue;
        compute (onlySlot (state, static_cast<Slot> (slot)), slots[(size_t) slot]);
        return true;
    }
    return false;
}

bool CurveModel::isActive (Slot slot) const noexcept
{
    if (! state.eqIn)
        return false;

    const auto& section = info (state.model).section (state.alt);

    if (gainControl (slot) == noControl)
    {
        const auto& c = section[frequencyControl (slot)];
        return c.kind == Kind::fixed || (c.kind != Kind::dim && ! map (c, state.positions[(size_t) frequencyControl (slot)]).off);
    }

    // Off its flat point: a gain, or Passive's attenuator, which sits in the Q position.
    for (int i = 0; i < numControls; ++i)
    {
        const auto control = static_cast<Control> (i);
        const auto& c = section[control];
        if (slotOf (control) == slot && c.flat >= 0.0f && c.off == OffAt::none
            && std::abs (snap (c, state.positions[(size_t) i]) - c.flat) > 1.0e-4f)
            return true;
    }
    return false;
}

float CurveModel::sumAt (float hz) const noexcept
{
    const auto at = std::clamp (proportionOf (hz), 0.0f, 1.0f) * (float) (numPoints - 1);
    const auto i = std::min ((int) at, numPoints - 2);
    const auto t = at - (float) i;
    return sum[(size_t) i] + t * (sum[(size_t) i + 1] - sum[(size_t) i]);
}

Control frequencyControl (Slot s) noexcept
{
    constexpr std::array controls { Control::hpfFreq, Control::lowFreq, Control::lmFreq, Control::hmFreq, Control::highFreq, Control::lpfFreq };
    return controls[(size_t) s];
}

Control gainControl (Slot s) noexcept
{
    constexpr std::array controls { noControl, Control::lowGain, Control::lmGain, Control::hmGain, Control::highGain, noControl };
    return controls[(size_t) s];
}

Control qControl (Slot s) noexcept
{
    constexpr std::array controls { noControl, Control::lowQ, Control::lmQ, Control::hmQ, Control::highQ, noControl };
    return controls[(size_t) s];
}

Control shapeControl (Slot s) noexcept
{
    constexpr std::array controls { noControl, Control::lowShape, noControl, noControl, Control::highShape, noControl };
    return controls[(size_t) s];
}

} // namespace viridian::ui
