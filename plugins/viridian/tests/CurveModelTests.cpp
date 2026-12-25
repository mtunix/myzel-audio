#include "dsp/EqParams.h"
#include "plugin/Parameters.h"
#include "ui/CurveModel.h"
#include "ui/FactoryPresets.h"
#include "ui/SpectrumAnalyser.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cmath>
#include <cstdio>

using namespace viridian;
using ui::CurveModel;
using ui::CurveState;

namespace
{
    CurveState flat (Model m)
    {
        CurveState s;
        s.model = m;
        s.positions = flatPositions (m);
        return s;
    }
}

TEST_CASE ("The curve window's axis is logarithmic and ends below Nyquist", "[ui][curve]")
{
    CHECK (CurveModel::frequencyAt (0) == Catch::Approx (CurveModel::minHz));
    CHECK (CurveModel::frequencyAt (CurveModel::numPoints - 1) == Catch::Approx (CurveModel::maxHz));
    CHECK (CurveModel::hzAt (CurveModel::proportionOf (1000.0f)) == Catch::Approx (1000.0f));

    CurveModel c;
    auto s = flat (Model::mastering);
    s.sampleRate = 44100.0;
    REQUIRE (c.setState (s));
    CHECK (CurveModel::frequencyAt (c.lastPoint()) < 22050.0f);
    CHECK (CurveModel::frequencyAt (c.lastPoint() + 1) > 21900.0f);
}

TEST_CASE ("Every model draws a flat line at its flat settings", "[ui][curve]")
{
    for (const auto& m : modelInfos())
    {
        INFO (m.name);
        CurveModel c;
        REQUIRE (c.setState (flat (m.model)));
        CHECK_FALSE (c.setState (flat (m.model)));
        for (int slot = 0; slot < numSlots; ++slot)
            CHECK_FALSE (c.isActive (static_cast<Slot> (slot)));
        // Passive's own flat is not quite level (PLAN.md, Settled 12).
        for (const auto hz : { 30.0f, 1000.0f, 10000.0f })
            CHECK (std::abs (c.sumAt (hz)) < (m.model == Model::passive ? 0.6f : 0.1f));
    }
}

TEST_CASE ("With one slot working, its curve is the sum", "[ui][curve]")
{
    for (const auto& m : modelInfos())
    {
        INFO (m.name);
        CurveModel c;
        auto s = flat (m.model);
        s.positions[(size_t) Control::lmGain] = positionOf (m.eq[Control::lmGain], 6.0f);
        REQUIRE (c.setState (s));
        while (c.step()) {}
        CHECK (c.isActive (Slot::lowMid));
        CHECK_FALSE (c.isActive (Slot::high));
        CHECK (c.getSlot (Slot::lowMid) == c.getSum());

        s.eqIn = false;
        REQUIRE (c.setState (s));
        CHECK_FALSE (c.isActive (Slot::lowMid));
        // EQ out leaves the amps and transformers.
        CHECK (c.sumAt (500.0f) == Catch::Approx (0.0f).margin (0.02));
    }
}

TEST_CASE ("The analyser reads a sine at its level and frequency", "[ui][analyser]")
{
    for (const auto rate : { 44100.0, 48000.0, 96000.0 })
    {
        INFO (rate);
        AnalyserFeed feed;
        std::vector<float> sine (AnalyserFeed::capacity);
        for (size_t i = 0; i < sine.size(); ++i)
            sine[i] = 0.5f * (float) std::sin (2.0 * 3.14159265358979 * 1000.0 * (double) i / rate);
        const float* channels[] = { sine.data() };
        feed.write (AnalyserFeed::pre, channels, 1, (int) sine.size());
        feed.write (AnalyserFeed::post, channels, 1, (int) sine.size());
        feed.advance ((int) sine.size());

        ui::SpectrumAnalyser analyser;
        // A long step lets the rise settle; the later calls see no new samples.
        CHECK (analyser.update (feed, rate, 5.0f, ui::AnalyserSpeed::fast, true, true));
        const auto& curve = analyser.get (AnalyserFeed::post);
        const auto peak = std::max_element (curve.begin(), curve.end());
        CHECK (CurveModel::frequencyAt ((int) (peak - curve.begin())) == Catch::Approx (1000.0f).epsilon (0.02));
        CHECK (*peak == Catch::Approx (-6.02f).margin (1.5));
        CHECK (analyser.get (AnalyserFeed::pre) == curve);

        for (int i = 0; i < 20; ++i)
            analyser.update (feed, rate, 0.2f, ui::AnalyserSpeed::fast, true, true);
        CHECK (*std::max_element (curve.begin(), curve.end()) <= ui::SpectrumAnalyser::floorDb);
    }
}

TEST_CASE ("Factory presets name values their model has", "[ui][presets]")
{
    std::array<int, (size_t) numModels> perModel {};
    juce::StringArray names;
    for (const auto& p : ui::factoryPresets())
    {
        INFO (p.name);
        CHECK_FALSE (names.contains (p.name));
        names.add (p.name);
        ++perModel[(size_t) p.model];
        CHECK ((! p.alt || info (p.model).alt.active));

        for (const auto& [control, value] : p.settings)
        {
            const auto& c = controlInfo (p.model, p.alt, control);
            INFO ("control " << (int) control << " at " << value);
            CHECK (c.kind != Kind::dim);
            CHECK (c.kind != Kind::fixed);
            if (c.kind == Kind::stepped)
                CHECK (std::any_of (c.detents.begin(), c.detents.end(), [value] (float d) { return std::abs (d - value) < 1.0e-3f; }));
            if (c.kind == Kind::continuous)
                CHECK ((value >= c.min && value <= c.max));
        }
    }
    CHECK (names.size() >= 40);
    for (const auto n : perModel)
        CHECK (n >= 5);
}

TEST_CASE ("A factory preset's switches stand on their marks", "[ui][presets]")
{
    const auto format = ui::presetFormat();
    const auto& presets = ui::factoryPresets();
    REQUIRE (format.factory.size() == presets.size());
    // The first is Init: the plugin as it starts, every knob at its default.
    for (size_t k = 1; k < presets.size(); ++k)
        for (int i = 0; i < numControls; ++i)
        {
            const auto control = static_cast<Control> (i);
            const auto& c = controlInfo (presets[k].model, presets[k].alt, control);
            const auto position = (float) format.factory[k].values[params::controlId (control)];
            INFO (presets[k].name << ", control " << i << " at " << position);
            CHECK (std::abs (position - snap (c, position)) < 1.0e-6f);
        }
}

TEST_CASE ("Factory presets come out about as loud as they go in", "[ui][presets]")
{
    // Pink noise, K-weighted (BS.1770's two filters as magnitudes).
    auto weight = [] (double hz)
    {
        const auto x = hz * hz / (38.0 * 38.0), y = hz * hz / (1500.0 * 1500.0);
        return x * x / ((1.0 + x) * (1.0 + x)) * (1.0 + std::pow (10.0, 0.4) * y) / (1.0 + y);
    };

    CurveModel curve;
    for (const auto& snapshot : ui::presetFormat().factory)
    {
        CurveState state;
        state.model = static_cast<Model> ((int) snapshot.values[params::model]);
        state.alt = (float) snapshot.values[params::alt] > 0.5f;
        for (int i = 0; i < numControls; ++i)
            state.positions[(size_t) i] = (float) snapshot.values[params::controlId (static_cast<Control> (i))];
        curve.setState (state);

        auto in = 0.0, out = 0.0;
        for (int i = 0; i <= curve.lastPoint(); ++i)
        {
            const auto hz = (double) CurveModel::frequencyAt (i);
            if (hz < 20.0 || hz > 20000.0)
                continue;
            const auto w = weight (hz);
            in += w;
            out += w * std::pow (10.0, (double) curve.getSum()[(size_t) i] / 10.0);
        }
        const auto change = 10.0 * std::log10 (out / in) + (double) snapshot.values[params::output];
        INFO (snapshot.name << ": " << change << " LU");
        CHECK (std::abs (change) <= 1.5);
    }
}

TEST_CASE ("Time to compute one curve", "[.uibench]")
{
    for (const auto& m : modelInfos())
        for (const auto rate : { 48000.0, 192000.0 })
        {
            using clock = std::chrono::steady_clock;
            const auto ms = [] (clock::time_point a) { return std::chrono::duration<double, std::milli> (clock::now() - a).count(); };
            CurveModel c;
            auto s = flat (m.model);
            s.sampleRate = rate;
            s.positions[(size_t) Control::lowGain] = 0.8f;
            const auto start = clock::now();
            c.setState (s);
            const auto first = ms (start);
            auto best = 1.0e9;
            for (int i = 0; i < 10; ++i)
            {
                s.positions[(size_t) Control::lmGain] = 0.1f + 0.08f * (float) i;
                const auto t = clock::now();
                c.setState (s);
                best = std::min (best, ms (t));
            }
            std::printf ("%-13s %6.0f Hz: first %.2f ms, then %.2f ms\n", m.name, rate, first, best);
        }
}
