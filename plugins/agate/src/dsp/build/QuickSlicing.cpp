#include "dsp/build/QuickSlicing.h"

#include "dsp/build/Mapping.h"
#include "dsp/build/Quick.h"
#include "dsp/build/Samples.h"

#include <algorithm>
#include <cmath>

namespace agate::build
{

std::vector<std::int64_t> sliceMarkersFor (const engine::QuickSettings::Slice& settings, const analysis::OnsetResult& onsets,
                                           std::int64_t start, std::int64_t end, double rate, const analysis::FileTempo& tempo,
                                           const std::vector<std::int64_t>& manual)
{
    std::vector<std::int64_t> markers;

    if (settings.method == engine::SliceMethod::manual)
    {
        markers.push_back (start);
        for (auto m : manual)
            if (m > start && m < end)
                markers.push_back (m);
        std::sort (markers.begin(), markers.end());
        markers.erase (std::unique (markers.begin(), markers.end()), markers.end());
    }
    else
    {
        analysis::SliceOptions o;
        o.mode = settings.method == engine::SliceMethod::equal  ? analysis::SliceMode::equal
               : settings.method == engine::SliceMethod::beat   ? analysis::SliceMode::beat
                                                                : analysis::SliceMode::onsets;
        o.sensitivity = 100.0f * juce::jlimit (0.0f, 1.0f, settings.sensitivity);
        o.divisions = settings.divisions;
        o.beatDivision = (int) std::lround (4.0 / std::max (1.0 / 32.0, settings.beatDivision.beats()));

        const auto combine = (std::int64_t) std::llround (0.030 * rate);
        for (auto m : analysis::sliceStarts (onsets.peaks, start, end, rate, o, tempo))
            if (m == start || m - start > combine)
                markers.push_back (m);
    }

    if (markers.size() > (size_t) maxSlices)
        markers.resize ((size_t) maxSlices);
    return markers;
}

engine::FlexSettings sliceFlex (const analysis::FileTempo& tempo, engine::SliceMethod method)
{
    engine::FlexSettings f;
    f.mode = engine::FlexMode::followTempo;
    f.tempo = tempo.bpm;
    switch (tempo.source)
    {
        case analysis::FileTempo::Source::header: f.tempoSource = engine::TempoSource::acid; break;
        // The sound's length gave the tempo, but loopLength derives it from each zone's own length, a
        // slice's here: the slice set's tempo is stored as the grid's.
        case analysis::FileTempo::Source::length: f.tempoSource = engine::TempoSource::grid; break;
        case analysis::FileTempo::Source::name:
        case analysis::FileTempo::Source::host: f.tempoSource = engine::TempoSource::manual; break;
    }
    if (method == engine::SliceMethod::beat)
        f.tempoSource = engine::TempoSource::grid;
    return f;
}

namespace
{
    struct Span
    {
        juce::String sampleId;
        std::int64_t start = 0, end = 0;
        double rate = 0.0;
        bool sliced = false;
    };

    std::optional<Span> soundSpan (const engine::Instrument& instrument, juce::String& why)
    {
        const auto view = quickView (instrument);
        if (! view.has_value())
        {
            why = "Quick slices an instrument of one group playing one sound";
            return std::nullopt;
        }
        if (view->sampleId.isEmpty())
        {
            why = "There is no sound to slice";
            return std::nullopt;
        }

        const auto* sample = instrument.findSample (view->sampleId);
        if (sample == nullptr || ! sample->info.has_value() || sample->info->rate <= 0.0)
        {
            why = "The sound's file has not been read";
            return std::nullopt;
        }

        const auto frames = sample->info->frames;
        const auto& zones = instrument.groups.front().zones;
        const auto endOf = [&] (const engine::Zone& z) { return z.end == engine::endOfSample ? frames : std::min (z.end, frames); };

        Span s;
        s.sampleId = view->sampleId;
        s.rate = sample->info->rate;
        if (view->zone.has_value())
        {
            s.start = zones[*view->zone].start;
            s.end = endOf (zones[*view->zone]);
        }
        else if (! view->slices.empty())
        {
            s.sliced = true;
            s.start = zones[view->slices.front()].start;
            s.end = endOf (zones[view->slices.back()]);
        }
        else
        {
            s.end = frames;
        }

        if (s.end <= s.start)
        {
            why = "The sound is empty";
            return std::nullopt;
        }
        return s;
    }

    class SlicingOperation final : public Operation
    {
    public:
        SlicingOperation (Context& c, const engine::QuickSettings::Slice& s, std::optional<double> tempo, Span sp)
            : Operation (c, "Slice"), settings (s), hostTempo (tempo), span (std::move (sp))
        {
        }

        void start (const juce::File& file)
        {
            fileName = file.getFileName();
            analysis::JobRequest request;
            request.sample.absolutePath = file.getFullPathName();
            request.sample.path = request.sample.absolutePath;
            if (const auto current = context.target.current(); const auto* sample = current.findSample (span.sampleId))
            {
                request.sample.name = sample->name;
                request.sample.fingerprint = sample->fingerprint;
                request.sample.info = sample->info;
                request.sample.container = sample->container;
                fileName = audioName (*sample, file);
            }
            request.kinds = analysis::onsets;
            request.options = context.options;
            job = submit<SlicingOperation> (std::move (request), [] (SlicingOperation& op, const analysis::JobResult& r) { op.measured (r); });
        }

    private:
        float workProgress() const override { return context.analysis.progress (job); }
        void stopWork() override { context.analysis.cancel (job); }

        void measured (const analysis::JobResult& r)
        {
            if (r.status == analysis::JobResult::Status::cancelled)
                return;
            if (r.status != analysis::JobResult::Status::done || ! r.onsets.has_value())
            {
                fail (fileName + ": " + (r.why.isNotEmpty() ? r.why : juce::String ("no onsets")));
                return;
            }

            // The markers belong to the sound measured; a take loaded meanwhile must not get them.
            const auto view = quickView (context.target.current());
            if (! view.has_value() || view->sampleId != span.sampleId)
            {
                fail ("The sound changed while it was sliced: slice it again");
                return;
            }

            const auto seconds = (double) (span.end - span.start) / span.rate;
            const auto tempo = analysis::fileTempo (r.header, fileName, seconds, hostTempo.value_or (120.0));
            const auto markers = sliceMarkersFor (settings, *r.onsets, span.start, span.end, span.rate, tempo);

            std::optional<engine::FlexSettings> flex;
            if (! span.sliced)
                flex = sliceFlex (tempo, settings.method);

            int unmapped = 0;
            commit ([&] (engine::Instrument current)
            {
                auto after = applySlices (std::move (current), markers, span.end, span.rate, settings, flex, context.random, &unmapped);
                if (unmapped > 0)
                    note (countOf (unmapped, "slice", "slices") + " beyond key 127 left out");
                return after;
            });
        }

        engine::QuickSettings::Slice settings;
        std::optional<double> hostTempo;
        Span span;
        juce::String fileName;
        analysis::JobId job = 0;
    };
} // namespace

std::shared_ptr<Operation> startSlicing (Context& context, const engine::QuickSettings::Slice& settings, std::optional<double> hostTempo)
{
    const auto current = context.target.current();
    juce::String why;
    const auto span = soundSpan (current, why);
    if (! span.has_value())
        return finishedOperation (context, "Slice", nullptr, why);

    if (settings.method == engine::SliceMethod::manual)
    {
        auto markers = sliceMarkers (current);
        if (! markers.empty())
            markers.pop_back();

        const auto kept = sliceMarkersFor (settings, {}, span->start, span->end, span->rate, {}, markers);
        return finishedOperation (context, "Slice", [&] (engine::Instrument i)
                                  { return applySlices (std::move (i), kept, span->end, span->rate, settings, std::nullopt, context.random); });
    }

    const auto file = context.target.sampleFile (span->sampleId);
    if (file == juce::File() || ! file.existsAsFile())
        return finishedOperation (context, "Slice", nullptr, "The sound's file is missing");

    auto op = std::make_shared<SlicingOperation> (context, settings, hostTempo, *span);
    op->start (file);
    return op;
}

std::shared_ptr<Operation> startModeSwitch (Context& context, engine::QuickMode mode, std::optional<double> hostTempo)
{
    auto switched = switchMode (context.target.current(), mode, context.random);
    if (switched.refused.isNotEmpty())
        return finishedOperation (context, "Quick mode", nullptr, switched.refused);

    if (switched.needsSlicing)
    {
        auto settings = switched.instrument.quick.has_value() ? switched.instrument.quick->slice : engine::QuickSettings::Slice {};
        return startSlicing (context, settings, hostTempo);
    }

    return finishedOperation (context, "Quick mode", [&] (engine::Instrument) { return std::move (switched.instrument); });
}

} // namespace agate::build
