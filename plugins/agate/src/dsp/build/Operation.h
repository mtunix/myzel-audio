#pragma once

#include "dsp/analysis/AnalysisJobs.h"
#include "dsp/engine/Instrument.h"

#include <juce_core/juce_core.h>

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <vector>

// The frame every instrument-building operation runs in (NOTES.md, Operations): where it reads the
// instrument and commits its one edit, the analysis it asks, the thread it does file I/O on, and the
// mailbox that brings results back to the message thread. Message thread unless marked.

namespace agate::build
{

/** The whole-value edit an operation ends with: one undo step. */
struct InstrumentEdit
{
    juce::String name;
    engine::Instrument before, after;
};

/** Where operations read the instrument and commit their edit: the processor in the plugin, a plain value in tests. */
class EditTarget
{
public:
    virtual ~EditTarget() = default;
    virtual engine::Instrument current() const = 0;
    virtual juce::File documentFile() const = 0;

    /** Where a sample of the current instrument is on disk (after relink); none when it is missing. */
    virtual juce::File sampleFile (const juce::String& sampleId) const = 0;

    virtual void commit (InstrumentEdit) = 0;

    /** Just before an operation reads current() for its commit: an editor's open drag ends here, so its step comes first. */
    virtual void aboutToCommit() {}

    /** Advances when a document replaces the instrument (a file, a preset, a session): an operation started before never commits. */
    virtual std::uint64_t loadGeneration() const { return 0; }

    /** A document is posted and not applied yet: an edit committed now would post over it. */
    virtual bool loading() const { return false; }
};

/**
    The analysis service as the operations see it (../analysis/AnalysisJobs.h): the plugin binds it to
    an analysis::Client, the tests to doubles. onDone runs on the message thread, never inside submit.
*/
class AnalysisPort
{
public:
    virtual ~AnalysisPort() = default;
    virtual analysis::JobId submit (analysis::JobRequest, std::function<void (const analysis::JobResult&)> onDone) = 0;
    virtual void cancel (analysis::JobId) = 0;
    virtual float progress (analysis::JobId) const = 0;
};

/**
    Closures posted from any thread, run in order on the message thread by deliver(). With
    deliverAsync each post also asks the message thread to deliver (MessageManager::callAsync); tests
    pass false and call deliver() themselves. Closures still queued when the mailbox goes are dropped.
*/
class Mailbox
{
public:
    explicit Mailbox (bool deliverAsync);
    ~Mailbox();

    /** Any thread. */
    void post (std::function<void()>);

    /** Message thread: runs what is queued, and what those closures post, until none is left; returns how many ran. */
    int deliver();

private:
    struct State;
    std::shared_ptr<State> state;

    JUCE_DECLARE_NON_COPYABLE (Mailbox)
};

/** What every operation needs, owned by the builder that starts them; it outlives them. */
struct Context
{
    EditTarget& target;
    AnalysisPort& analysis;
    Mailbox& mailbox;
    juce::ThreadPool& io;                   // file reads and writes, off the message thread
    juce::Random& random;
    analysis::Options options;
    juce::File recordFolder;                // where takes are written
    juce::File tempFolder;                  // Drag MIDI's files
};

/**
    One asynchronous operation: progress, cancel, and at the end one InstrumentEdit committed to the
    target (none when it failed or was cancelled). Built by the start functions, owned by their caller
    through a shared_ptr; callbacks hold weak references, so dropping it abandons the work.
*/
class Operation : public std::enable_shared_from_this<Operation>
{
public:
    enum class Status { running, done, cancelled, failed };

    virtual ~Operation();

    const juce::String& name() const noexcept { return title; }
    Status status() const noexcept { return state; }
    bool finished() const noexcept { return state != Status::running; }

    /** 0…1; 1 once finished. */
    float progress() const;

    /** Stops the work; nothing is committed. Idempotent. */
    void cancel();

    /** Why it failed, for the user. */
    const juce::String& error() const noexcept { return why; }

    /** What the user should know of a finished operation: files skipped, slices without a key. */
    const juce::StringArray& notes() const noexcept { return remarks; }

    /** Called once, on the message thread, when it finishes in any way. */
    std::function<void (const Operation&)> onFinished;

    /** Runs `fn` once this operation has finished (at once if it has), after onFinished: how one operation waits for another. */
    void afterFinish (std::function<void()> fn);

protected:
    Operation (Context&, juce::String name);

    virtual float workProgress() const = 0;
    virtual void stopWork() {}

    /**
        Commits `edit (current)` as one InstrumentEdit and finishes done; an edit that changes nothing
        finishes done without one. Fails while a document loads, or when one replaced the instrument
        since the operation started.
    */
    void commit (const std::function<engine::Instrument (engine::Instrument)>& edit);

    /** Finishes done without an edit: the work found nothing to change, so no empty undo step. */
    void finishUnchanged();
    void fail (const juce::String& reason);
    void note (const juce::String& remark) { remarks.add (remark); }

    /** A closure for another thread: posts `fn` to the mailbox, which runs it only while this operation lives and runs. */
    template <typename Self>
    std::function<void (std::function<void (Self&)>)> poster()
    {
        std::weak_ptr<Operation> weak = shared_from_this();
        auto* box = &context.mailbox;
        return [weak, box] (std::function<void (Self&)> fn)
        {
            box->post ([weak, fn = std::move (fn)]
            {
                if (auto self = weak.lock(); self != nullptr && ! self->finished())
                    fn (static_cast<Self&> (*self));
            });
        };
    }

    /** Submits a job whose result reaches `fn` only while this operation lives and runs. */
    template <typename Self>
    analysis::JobId submit (analysis::JobRequest request, std::function<void (Self&, const analysis::JobResult&)> fn)
    {
        std::weak_ptr<Operation> weak = shared_from_this();
        return context.analysis.submit (std::move (request), [weak, fn = std::move (fn)] (const analysis::JobResult& r)
        {
            if (auto self = weak.lock(); self != nullptr && ! self->finished())
                fn (static_cast<Self&> (*self), r);
        });
    }

    Context& context;

private:
    void finish (Status);

    juce::String title, why;
    juce::StringArray remarks;
    Status state = Status::running;
    std::uint64_t generation = 0;
    std::vector<std::function<void()>> waiting;

    JUCE_DECLARE_NON_COPYABLE (Operation)
};

/** An operation that is over before it is returned: a synchronous edit, or a refusal, with the same interface. */
std::shared_ptr<Operation> finishedOperation (Context&, const juce::String& name,
                                              const std::function<engine::Instrument (engine::Instrument)>& edit,
                                              const juce::String& failure = {});

} // namespace agate::build
