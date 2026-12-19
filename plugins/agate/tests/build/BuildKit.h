#pragma once

// The build area's test frame (src/dsp/build/NOTES.md, Tests): an instrument held as a value, an
// analysis double that answers on the next pump, and a pump that runs the mailbox until an operation
// finishes. Header-only: AgateTests_build and AgateTests both include it.

#include "dsp/build/Operation.h"
#include "dsp/engine/InstrumentModel.h"
#include "formats/SampleFiles.h"

#include <chrono>
#include <deque>
#include <functional>
#include <map>
#include <thread>

namespace agate::build::testing
{

inline juce::File corpusFile (const juce::String& name)
{
    return juce::File (AGATE_TEST_DATA_DIR).getChildFile ("corpus").getChildFile (name + ".flac");
}

/** The instrument as a plain value; every commit kept. */
class ValueTarget final : public EditTarget
{
public:
    ValueTarget() : instrument (engine::newInstrument (seed)) {}
    explicit ValueTarget (engine::Instrument i) : instrument (std::move (i)) {}

    engine::Instrument current() const override { return instrument; }
    juce::File documentFile() const override { return document; }

    juce::File sampleFile (const juce::String& sampleId) const override
    {
        for (const auto& l : formats::locateSamples (instrument, document))
            if (l.sampleId == sampleId && l.status == formats::SampleStatus::found)
                return l.file;
        return {};
    }

    void commit (InstrumentEdit edit) override
    {
        instrument = edit.after;
        edits.push_back (std::move (edit));
    }

    std::uint64_t loadGeneration() const override { return generation; }
    bool loading() const override { return loadingNow; }

    juce::Random seed { 7 };
    engine::Instrument instrument;
    juce::File document;
    std::vector<InstrumentEdit> edits;
    std::uint64_t generation = 0;           // a test's stand-in for a document that replaced the instrument
    bool loadingNow = false;
};

/** Answers each job on the next deliver() with what `answer` makes of the request. */
class FakeAnalysis final : public AnalysisPort
{
public:
    std::function<analysis::JobResult (const analysis::JobRequest&)> answer;

    analysis::JobId submit (analysis::JobRequest request, std::function<void (const analysis::JobResult&)> onDone) override
    {
        const auto id = ++last;
        requests.push_back (request);
        queue.push_back ({ id, std::move (request), std::move (onDone) });
        return id;
    }

    void cancel (analysis::JobId id) override { cancelled.push_back (id); }
    float progress (analysis::JobId) const override { return 0.5f; }

    int deliver()
    {
        int n = 0;
        while (! queue.empty())
        {
            auto job = std::move (queue.front());
            queue.pop_front();
            if (std::find (cancelled.begin(), cancelled.end(), job.id) != cancelled.end())
                continue;

            auto r = answer ? answer (job.request) : analysis::JobResult {};
            r.id = job.id;
            r.kinds = job.request.kinds;
            job.onDone (r);
            ++n;
        }
        return n;
    }

    std::vector<analysis::JobRequest> requests;
    std::vector<analysis::JobId> cancelled;

private:
    struct Job
    {
        analysis::JobId id;
        analysis::JobRequest request;
        std::function<void (const analysis::JobResult&)> onDone;
    };

    analysis::JobId last = 0;
    std::deque<Job> queue;
};

/** Pumps the mailbox and the analysis until `op` finishes or 60 s pass; false on the timeout. */
template <typename Op>
bool pump (Mailbox& mailbox, const std::function<int()>& deliverAnalysis, const Op& op, double seconds = 60.0)
{
    const auto until = std::chrono::steady_clock::now() + std::chrono::duration<double> (seconds);
    while (! op.finished())
    {
        const auto n = mailbox.deliver() + (deliverAnalysis ? deliverAnalysis() : 0);
        if (n == 0)
        {
            if (std::chrono::steady_clock::now() > until)
                return false;
            std::this_thread::sleep_for (std::chrono::milliseconds (1));
        }
    }
    return true;
}

/** A context over a target and an analysis port, with its own mailbox and io thread. */
struct Rig
{
    explicit Rig (AnalysisPort& port, EditTarget& t) : context { t, port, mailbox, io, random, {}, {}, {} } {}

    Mailbox mailbox { false };
    juce::ThreadPool io { juce::ThreadPoolOptions {}.withNumberOfThreads (1) };
    juce::Random random { 11 };
    Context context;
};

} // namespace agate::build::testing
