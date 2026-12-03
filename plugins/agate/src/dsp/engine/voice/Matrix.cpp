#include "dsp/engine/voice/Matrix.h"

#include <algorithm>
#include <cmath>

namespace agate::voice
{

using engine::ModSource;
using engine::ModTarget;

namespace
{
    float presetCurve (engine::CurvePreset curve, float x, bool bipolar) noexcept
    {
        // A bipolar source is shaped on |x| with its sign kept.
        const auto a = bipolar ? std::abs (x) : x;
        float y = a;

        switch (curve)
        {
            case engine::CurvePreset::linear:     break;
            case engine::CurvePreset::slowStart:  y = a * a; break;
            case engine::CurvePreset::fastStart:  y = 1.0f - (1.0f - a) * (1.0f - a); break;
            case engine::CurvePreset::step:       y = a >= 0.5f ? 1.0f : 0.0f; break;
        }

        return bipolar ? std::copysign (y, x) : y;
    }

    bool isLfoDepth (ModTarget t) noexcept { return t >= ModTarget::lfo1Depth && t <= ModTarget::lfo4Depth; }
    bool isLfoRate (ModTarget t) noexcept { return t >= ModTarget::lfo1Rate && t <= ModTarget::lfo4Rate; }

    /** One value for the whole instrument: what a mono LFO's rate and depth may read. */
    bool instrumentWide (ModSource s, const engine::VoiceSettings& voice) noexcept
    {
        const auto& info = engine::infoOf (s);

        switch (info.scope)
        {
            case engine::SourceScope::none:
            case engine::SourceScope::instrument:
                return true;
            case engine::SourceScope::lfo:
                return ! voice.lfo[(size_t) s - (size_t) ModSource::lfo1].poly;
            case engine::SourceScope::note:
            case engine::SourceScope::voice:
                return false;
        }

        return false;
    }

    int sourceNumber (ModSource s, int number) noexcept
    {
        if (s == ModSource::cc)
            return std::clamp (number, 0, engine::numCcs - 1);

        if (s == ModSource::macro)
            return std::clamp (number - 1, 0, engine::numMacros - 1);

        return 0;
    }
} // namespace

float SourceValues::get (ModSource s, int number) const noexcept
{
    if (s == ModSource::cc)
        return cc != nullptr ? (*cc)[(size_t) number] : 0.0f;

    if (s == ModSource::macro)
        return macro[(size_t) number];

    return fixed[(size_t) s];
}

void fillEngineSources (SourceValues& v, const engine::ModSources& sources) noexcept
{
    v.fixed[(size_t) ModSource::constant] = 1.0f;

    if (const auto* in = sources.instrument)
    {
        v.fixed[(size_t) ModSource::bend] = in->bend;
        v.fixed[(size_t) ModSource::modWheel] = in->modWheel;
        v.fixed[(size_t) ModSource::aftertouch] = in->aftertouch;
        v.cc = &in->cc;
        v.macro = in->macro;
    }
    else
    {
        v.cc = nullptr;
        v.macro.fill (0.0f);
    }

    if (const auto* note = sources.note)
    {
        v.fixed[(size_t) ModSource::velocity] = note->velocity;
        v.fixed[(size_t) ModSource::releaseVelocity] = note->releaseVelocity;
        v.fixed[(size_t) ModSource::key] = note->key;
        v.fixed[(size_t) ModSource::random] = note->random;
        v.fixed[(size_t) ModSource::notePressure] = note->pressure;
        v.fixed[(size_t) ModSource::noteSlide] = note->slide;
        v.fixed[(size_t) ModSource::noteExpression] = note->expression;
        v.fixed[(size_t) ModSource::noteVibrato] = note->vibrato;

        for (size_t i = 0; i < v.macro.size(); ++i)
            v.macro[i] = std::clamp (v.macro[i] + note->macroOffset[i], 0.0f, 1.0f);
    }
}

std::shared_ptr<const CompiledMatrix> CompiledMatrix::compile (const engine::Instrument& instrument,
                                                               std::span<const juce::String> groupIds)
{
    auto m = std::make_shared<CompiledMatrix>();

    for (const auto& s : instrument.matrix)
    {
        if (m->slots.size() >= (size_t) engine::numMatrixSlots)
            break;

        const auto& target = engine::infoOf (s.target);

        if (s.bypass || s.source.source == ModSource::none || target.rate == engine::TargetRate::none
            || s.target == ModTarget::flexSpeed)
            continue;

        Slot slot;
        slot.source = s.source.source;
        slot.number = sourceNumber (s.source.source, s.source.number);
        slot.bipolar = engine::infoOf (s.source.source).bipolar;
        slot.invert = s.source.invert;
        slot.curve = s.source.curve;
        slot.via = s.via.source;
        slot.viaNumber = sourceNumber (s.via.source, s.via.number);
        slot.viaBipolar = engine::infoOf (s.via.source).bipolar;
        slot.invertVia = s.via.invert;
        slot.target = s.target;
        slot.amount = std::clamp (s.amount, -target.amountLimit, target.amountLimit);
        slot.amountAtViaMin = slot.via == ModSource::none ? 0.0f
                                                          : std::clamp (s.amountAtViaMin, -target.amountLimit, target.amountLimit);

        if (juce::exactlyEqual (slot.amount, 0.0f) && juce::exactlyEqual (slot.amountAtViaMin, 0.0f))
            continue;

        if (s.scopeGroupId.isNotEmpty())
        {
            const auto it = std::find (groupIds.begin(), groupIds.end(), s.scopeGroupId);
            if (it == groupIds.end())
                continue;
            slot.scope = (int) std::distance (groupIds.begin(), it);
        }

        if (! s.source.points.empty())
        {
            auto sorted = s.source.points;
            std::stable_sort (sorted.begin(), sorted.end(), [] (const auto& a, const auto& b) { return a.first < b.first; });
            slot.firstPoint = (std::uint16_t) m->points.size();
            slot.numPoints = (std::uint16_t) std::min<size_t> (sorted.size(), 1024);
            m->points.insert (m->points.end(), sorted.begin(), sorted.begin() + slot.numPoints);
        }

        const auto index = (std::uint8_t) m->slots.size();
        m->slots.push_back (slot);
        m->sourcesRead |= (1u << (unsigned) slot.source) | (1u << (unsigned) slot.via);

        if (target.rate == engine::TargetRate::noteOn)
            m->noteOnSlots.push_back (index);
        else if (isLfoDepth (s.target))
            m->depthSlots.push_back (index);
        else
            m->tickSlots.push_back (index);

        if ((isLfoDepth (s.target) || isLfoRate (s.target)) && slot.scope < 0
            && instrumentWide (slot.source, instrument.voice) && instrumentWide (slot.via, instrument.voice))
            m->monoLfoSlots.push_back (index);
    }

    return m;
}

float CompiledMatrix::evaluate (const Slot& slot, const SourceValues& values) const noexcept
{
    const auto x = values.get (slot.source, slot.number);
    float s;

    if (slot.numPoints > 0)
    {
        // Breakpoints read the source on 0…127 when it is unipolar, −1…+1 when bipolar.
        const auto* p = points.data() + slot.firstPoint;
        const auto n = (int) slot.numPoints;
        const auto at = slot.bipolar ? x : x * 127.0f;

        if (at <= p[0].first)
            s = p[0].second;
        else if (at >= p[n - 1].first)
            s = p[n - 1].second;
        else
        {
            int i = 1;
            while (p[i].first < at)
                ++i;
            const auto span = p[i].first - p[i - 1].first;
            s = span > 0.0f ? p[i - 1].second + (p[i].second - p[i - 1].second) * (at - p[i - 1].first) / span : p[i].second;
        }
    }
    else
    {
        s = presetCurve (slot.curve, x, slot.bipolar);
    }

    if (slot.invert)
        s = slot.bipolar ? -s : 1.0f - s;

    if (slot.via == ModSource::none)
        return slot.amount * s;

    auto v = values.get (slot.via, slot.viaNumber);
    if (slot.viaBipolar)
        v = 0.5f * (v + 1.0f);
    if (slot.invertVia)
        v = 1.0f - v;

    return (slot.amountAtViaMin + (slot.amount - slot.amountAtViaMin) * v) * s;
}

void CompiledMatrix::accumulate (std::span<const std::uint8_t> list, const SourceValues& values, int groupIndex,
                                 engine::TargetSums& sums) const noexcept
{
    for (const auto i : list)
    {
        const auto& slot = slots[i];

        if (slot.scope >= 0 && slot.scope != groupIndex)
            continue;

        sums[slot.target] += evaluate (slot, values);
    }
}

} // namespace agate::voice
