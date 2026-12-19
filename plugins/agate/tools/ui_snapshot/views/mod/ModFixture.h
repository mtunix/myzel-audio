#pragma once

#include "Registry.h"

#include "dsp/engine/InstrumentModel.h"
#include "ui/UiState.h"
#include "ui/views/mod/ModView.h"

// The Mod view's scenes and checks share these: the board-05 matrix on the test instrument, and ways to reach the view.

namespace agate::snapshot::mod
{

inline ui::ModView& modView (AgateEditor& e)
{
    return static_cast<ui::ModView&> (e.getView (ui::ViewKind::mod));
}

inline engine::MatrixSlot slotOf (const char* id, engine::ModSource source, engine::ModTarget target, float amount, int number = 0)
{
    engine::MatrixSlot s;
    s.id = id;
    s.source.source = source;
    s.source.number = number;
    s.target = target;
    s.amount = amount;
    s.handle = engine::newHandle();
    return s;
}

/** Board 05's nine slots (the mock's copy in Agate's units), Envelope 2 as drawn there, slot 3 in focus. */
inline void boardMatrix (ui::EditorModel& model)
{
    using S = engine::ModSource;
    using T = engine::ModTarget;
    model.edit ("Scene matrix", [] (engine::Instrument& i)
    {
        i.matrix.clear();
        i.matrix.push_back (slotOf ("m00000101", S::velocity, T::level, 1.0f));
        i.matrix.push_back (slotOf ("m00000102", S::velocity, T::filter1Cutoff, 24.0f));
        auto env2 = slotOf ("m00000103", S::env2, T::filter1Cutoff, 36.0f);
        env2.via.source = S::velocity;
        env2.amountAtViaMin = 7.2f;
        i.matrix.push_back (env2);
        i.matrix.push_back (slotOf ("m00000104", S::key, T::filter1Cutoff, 60.0f));
        auto lfo = slotOf ("m00000105", S::lfo1, T::pitch, 0.08f);
        lfo.via.source = S::modWheel;
        i.matrix.push_back (lfo);
        auto random = slotOf ("m00000106", S::random, T::sampleStart, 0.12f);
        random.bypass = true;
        i.matrix.push_back (random);
        auto touch = slotOf ("m00000107", S::aftertouch, T::filter1Cutoff, 12.0f);
        touch.source.curve = engine::CurvePreset::fastStart;
        i.matrix.push_back (touch);
        auto macro = slotOf ("m00000108", S::macro, T::filter1Cutoff, 18.0f, 1);
        macro.scopeGroupId = "g00000002";
        i.matrix.push_back (macro);
        auto release = slotOf ("m00000109", S::releaseVelocity, T::env1Release, -1.0f);
        release.source.invert = true;
        i.matrix.push_back (release);

        auto& e = i.voice.env[1];
        e.attack = 0.012f;
        e.decay = 0.64f;
        e.sustain = 0.2f;
        e.release = 0.3f;
        e.decayCurve = 0.6f;
        e.velocity = 0.4f;

        auto& l = i.voice.lfo[0];
        l.rateHz = 5.5f;
        l.delay = 0.25f;
        l.fade = 0.5f;
    });
    model.setUiValue (ui::uistate::modSlot, "m00000103");
}

} // namespace agate::snapshot::mod
