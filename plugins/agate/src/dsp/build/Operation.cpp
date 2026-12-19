#include "dsp/build/Operation.h"

#include <juce_events/juce_events.h>

#include <utility>

namespace agate::build
{

struct Mailbox::State
{
    std::mutex lock;
    std::vector<std::function<void()>> queue;
    bool deliverAsync = false;
};

Mailbox::Mailbox (bool deliverAsync) : state (std::make_shared<State>())
{
    state->deliverAsync = deliverAsync;
}

Mailbox::~Mailbox()
{
    const std::lock_guard<std::mutex> guard (state->lock);
    state->queue.clear();
}

void Mailbox::post (std::function<void()> fn)
{
    {
        const std::lock_guard<std::mutex> guard (state->lock);
        state->queue.push_back (std::move (fn));
    }

    if (state->deliverAsync && juce::MessageManager::getInstanceWithoutCreating() != nullptr)
    {
        std::weak_ptr<State> weak = state;
        juce::MessageManager::callAsync ([weak]
        {
            if (auto s = weak.lock())
            {
                std::vector<std::function<void()>> run;
                {
                    const std::lock_guard<std::mutex> guard (s->lock);
                    run.swap (s->queue);
                }
                for (auto& queued : run)
                    queued();
            }
        });
    }
}

int Mailbox::deliver()
{
    int ran = 0;
    for (;;)
    {
        std::vector<std::function<void()>> run;
        {
            const std::lock_guard<std::mutex> guard (state->lock);
            run.swap (state->queue);
        }

        if (run.empty())
            return ran;

        for (auto& fn : run)
            fn();

        ran += (int) run.size();
    }
}

//==============================================================================
Operation::Operation (Context& c, juce::String name) : context (c), title (std::move (name)), generation (c.target.loadGeneration()) {}

Operation::~Operation() = default;

float Operation::progress() const
{
    return finished() ? 1.0f : juce::jlimit (0.0f, 1.0f, workProgress());
}

void Operation::cancel()
{
    if (finished())
        return;

    stopWork();
    finish (Status::cancelled);
}

void Operation::commit (const std::function<engine::Instrument (engine::Instrument)>& edit)
{
    if (finished())
        return;

    if (context.target.loading())
    {
        fail ("An instrument is loading: " + title + " changed nothing");
        return;
    }
    if (context.target.loadGeneration() != generation)
    {
        fail ("Another instrument was loaded meanwhile: " + title + " changed nothing");
        return;
    }

    context.target.aboutToCommit();
    InstrumentEdit e;
    e.name = title;
    e.before = context.target.current();
    e.after = edit (e.before);
    if (e.after == e.before)
    {
        finish (Status::done);
        return;
    }
    context.target.commit (std::move (e));
    finish (Status::done);
}

void Operation::finishUnchanged()
{
    if (! finished())
        finish (Status::done);
}

void Operation::fail (const juce::String& reason)
{
    if (finished())
        return;

    why = reason;
    stopWork();
    finish (Status::failed);
}

void Operation::afterFinish (std::function<void()> fn)
{
    if (finished())
        fn();
    else
        waiting.push_back (std::move (fn));
}

void Operation::finish (Status s)
{
    state = s;
    if (onFinished)
        onFinished (*this);
    for (auto& fn : std::exchange (waiting, {}))
        fn();
}

//==============================================================================
namespace
{
    class Finished final : public Operation
    {
    public:
        Finished (Context& c, const juce::String& name) : Operation (c, name) {}

        void run (const std::function<engine::Instrument (engine::Instrument)>& edit, const juce::String& failure)
        {
            if (failure.isNotEmpty())
                fail (failure);
            else
                commit (edit);
        }

    private:
        float workProgress() const override { return 1.0f; }
    };
}

std::shared_ptr<Operation> finishedOperation (Context& c, const juce::String& name,
                                              const std::function<engine::Instrument (engine::Instrument)>& edit,
                                              const juce::String& failure)
{
    auto op = std::make_shared<Finished> (c, name);
    op->run (edit, failure);
    return op;
}

} // namespace agate::build
