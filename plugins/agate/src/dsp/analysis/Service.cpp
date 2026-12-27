#include "dsp/analysis/AnalysisJobs.h"

#include "dsp/analysis/AudioFile.h"
#include "dsp/analysis/Cache.h"
#include "dsp/analysis/Crop.h"
#include "dsp/analysis/Loudness.h"
#include "dsp/analysis/Pitch.h"
#include "dsp/stream/FrameReader.h"

#include <juce_events/juce_events.h>

#include <condition_variable>
#include <deque>
#include <map>
#include <mutex>
#include <set>
#include <thread>

namespace agate::analysis
{

void addPitchStages (Stages& stages)
{
    stages.pitch = runPitchStage;
    stages.loudness = runLoudnessStage;
    stages.crop = runCropStage;
}

std::uint32_t& ZoneEditCounters::operator[] (FieldGroup g) noexcept
{
    std::size_t i = 0;
    while (i + 1 < counters.size() && (1u << i) != (std::uint32_t) g)
        ++i;
    return counters[i];
}

std::uint32_t ZoneEditCounters::changedSince (const ZoneEditCounters& atSubmission) const noexcept
{
    std::uint32_t changed = 0;
    for (std::size_t i = 0; i < counters.size(); ++i)
        if (counters[i] != atSubmission.counters[i])
            changed |= 1u << i;
    return changed;
}

//==============================================================================
struct Service::Impl
{
    struct Job
    {
        JobId id = 0;
        JobRequest request;
        std::function<void (JobResult)> onDone;
        std::atomic<bool> cancelled { false };
        std::atomic<float> progress { 0.0f };
    };

    class Worker final : public juce::Thread
    {
    public:
        explicit Worker (Impl& o) : juce::Thread ("Agate analysis"), owner (o) {}
        void run() override { owner.workLoop (*this); }

    private:
        Impl& owner;
    };

    Stages stages;
    std::shared_ptr<ResultCache> cache;
    std::shared_ptr<ContainerSamples> containers;
    mutable std::mutex lock;
    std::condition_variable wake;
    std::deque<std::shared_ptr<Job>> queue;
    std::map<JobId, std::shared_ptr<Job>> live;
    JobId nextId = 1;
    bool stopping = false;
    std::vector<std::unique_ptr<Worker>> workers;

    std::shared_ptr<Job> next()
    {
        std::unique_lock<std::mutex> guard (lock);
        wake.wait (guard, [this] { return stopping || ! queue.empty(); });
        if (stopping)
            return nullptr;
        auto job = queue.front();
        queue.pop_front();
        return job;
    }

    void finish (Job& job, JobResult result)
    {
        job.progress.store (1.0f);
        {
            const std::lock_guard<std::mutex> guard (lock);
            live.erase (job.id);
        }
        if (job.onDone)
            job.onDone (std::move (result));
    }

    void workLoop (Worker&)
    {
        while (auto job = next())
            finish (*job, runJob (*job));
    }

    /** A cancelled job carries no results (NOTES.md, Jobs, Cancel). */
    static JobResult cancelledResult (const Job& job)
    {
        JobResult r;
        r.id = job.id;
        r.kinds = job.request.kinds;
        r.status = JobResult::Status::cancelled;
        return r;
    }

    static JobResult failed (JobResult r, const juce::String& why)
    {
        r.status = JobResult::Status::failed;
        r.why = why;
        return r;
    }

    JobResult runJob (Job& job)
    {
        const auto& request = job.request;
        JobResult r;
        r.id = job.id;
        r.kinds = request.kinds;
        if (job.cancelled.load())
            return cancelledResult (job);
        const auto contained = request.sample.container.type != engine::SampleContainer::Type::none;
        if (contained && containers == nullptr)
            return failed (r, "samples inside another file cannot be analysed here");

        struct StageEntry
        {
            JobKind kind;
            const Stage* stage;
            float weight;           // share of a job's cost; NOTES.md, Jobs, Progress
        };
        const StageEntry order[] = { { JobKind::pitch, &stages.pitch, 0.85f },
                                     { JobKind::loudness, &stages.loudness, 0.03f },
                                     { JobKind::crop, &stages.crop, 0.01f },
                                     { JobKind::onsets, &stages.onsets, 0.07f },
                                     { JobKind::loop, &stages.loop, 0.41f } };
        for (const auto& e : order)
            if ((request.kinds & e.kind) != 0 && ! *e.stage)
                return failed (r, "no stage for this kind of analysis");

        const juce::File file (request.sample.absolutePath.isNotEmpty() ? request.sample.absolutePath : request.sample.path);

        auto needed = request.kinds;
        const auto useCache = cache != nullptr && request.sample.fingerprint.known();
        const auto fingerprint = cacheFingerprint (request.sample);
        auto keyFor = [&] (JobKind kind) { return CacheKey { fingerprint, request.start, request.end, kind, analysisVersion }; };
        if (useCache)
        {
            for (auto kind : { JobKind::pitch, JobKind::loudness })
            {
                if ((needed & kind) == 0)
                    continue;
                if (auto hit = cache->find (keyFor (kind)))
                {
                    if (kind == JobKind::pitch)
                        r.pitch = hit->pitch;
                    else
                        r.loudness = hit->loudness;
                    r.rate = hit->rate;
                    r.channels = hit->channels;
                    r.frames = hit->frames;
                    needed &= ~(std::uint32_t) kind;
                }
            }
        }

        float total = 0.01f, done = 0.0f;
        for (const auto& e : order)
            if ((needed & e.kind) != 0)
                total += e.weight;

        std::optional<Audio> audio;
        if (needed != 0)
        {
            FileInfo info;
            juce::String why;
            const CancelToken cancel { &job.cancelled };
            if (! contained)
                audio = readAudio (file, request.start, request.end, info, why, cancel);
            else if (const auto reader = containers->open (request.sample))
                audio = readAudio (*reader, request.start, request.end, info, why, cancel);
            else
                why = file.existsAsFile() ? "the sample could not be read from " + file.getFileName() : juce::String ("the file is missing");
            if (job.cancelled.load())
                return cancelledResult (job);
            if (! audio)
                return failed (r, why);
            r.rate = info.rate;
            r.channels = info.channels;
            r.frames = info.frames;
        }
        else if (r.frames == 0)
            return failed (r, "the cache gave no file length");
        r.header = contained ? readHeader (containers->bytes (request.sample), request.sample.container.entry, r.frames) : readHeader (file, r.frames);
        done += 0.01f;
        job.progress.store (done / total);

        if (audio)
        {
            for (const auto& e : order)
            {
                if ((needed & e.kind) == 0)
                    continue;
                if (job.cancelled.load())
                    return cancelledResult (job);
                StageContext context { *audio, request, r, CancelToken { &job.cancelled }, &job.progress };
                try
                {
                    (*e.stage) (context);
                }
                catch (const std::exception& ex)
                {
                    return failed (r, juce::String ("analysis failed: ") + ex.what());
                }
                done += e.weight;
                job.progress.store (done / total);
            }
        }
        if (job.cancelled.load())
            return cancelledResult (job);

        if (useCache)
            for (auto kind : { JobKind::pitch, JobKind::loudness })
                if ((needed & kind) != 0)
                    cache->store (keyFor (kind), r);
        r.status = JobResult::Status::done;
        return r;
    }
};

Service::Service (Stages s, int threads, std::shared_ptr<ResultCache> c, std::shared_ptr<ContainerSamples> containers) : impl (std::make_unique<Impl>())
{
    impl->stages = std::move (s);
    impl->cache = std::move (c);
    impl->containers = std::move (containers);
    if (threads <= 0)
        threads = std::clamp ((int) std::thread::hardware_concurrency() - 2, 1, 4);
    for (int i = 0; i < threads; ++i)
    {
        impl->workers.push_back (std::make_unique<Impl::Worker> (*impl));
        impl->workers.back()->startThread (juce::Thread::Priority::background);
    }
}

Service::~Service()
{
    std::deque<std::shared_ptr<Impl::Job>> abandoned;
    {
        const std::lock_guard<std::mutex> guard (impl->lock);
        impl->stopping = true;
        for (auto& [id, job] : impl->live)
            job->cancelled.store (true);
        abandoned.swap (impl->queue);
    }
    impl->wake.notify_all();
    for (auto& w : impl->workers)
        w->stopThread (-1);
    for (auto& job : abandoned)
        impl->finish (*job, Impl::cancelledResult (*job));
}

JobId Service::submit (JobRequest request, std::function<void (JobResult)> onDone)
{
    auto job = std::make_shared<Impl::Job>();
    job->request = std::move (request);
    job->onDone = std::move (onDone);
    {
        const std::lock_guard<std::mutex> guard (impl->lock);
        job->id = impl->nextId++;
        impl->live[job->id] = job;
        if (job->request.urgent)
        {
            // Behind the other urgent jobs, before everything else.
            auto at = impl->queue.begin();
            while (at != impl->queue.end() && (*at)->request.urgent)
                ++at;
            impl->queue.insert (at, job);
        }
        else
            impl->queue.push_back (job);
    }
    impl->wake.notify_one();
    return job->id;
}

void Service::cancel (JobId id)
{
    std::shared_ptr<Impl::Job> removed;
    {
        const std::lock_guard<std::mutex> guard (impl->lock);
        const auto it = impl->live.find (id);
        if (it == impl->live.end())
            return;
        it->second->cancelled.store (true);
        // A queued job leaves the queue at once; a running one stops at its next check.
        for (auto q = impl->queue.begin(); q != impl->queue.end(); ++q)
            if ((*q)->id == id)
            {
                removed = *q;
                impl->queue.erase (q);
                break;
            }
    }
    if (removed != nullptr)
        impl->finish (*removed, Impl::cancelledResult (*removed));
}

float Service::progress (JobId id) const
{
    const std::lock_guard<std::mutex> guard (impl->lock);
    const auto it = impl->live.find (id);
    return it == impl->live.end() ? 1.0f : it->second->progress.load();
}

int Service::threads() const noexcept { return (int) impl->workers.size(); }

//==============================================================================
struct Client::State
{
    std::mutex lock;
    std::vector<JobResult> arrived;
    std::map<JobId, std::function<void (const JobResult&)>> callbacks;     // message thread
    std::set<JobId> cancelled;                                              // message thread: their result reaches the callback as cancelled
    Client* owner = nullptr;                                                // message thread
};

Client::Client (std::shared_ptr<Service> s) : service (std::move (s)), state (std::make_shared<State>())
{
    state->owner = this;
}

Client::~Client()
{
    state->owner = nullptr;
    cancelAll();
    state->callbacks.clear();
}

JobId Client::submit (JobRequest request, std::function<void (const JobResult&)> onDone)
{
    std::weak_ptr<State> weak = state;
    const auto id = service->submit (std::move (request), [weak] (JobResult result)
                                     {
                                         auto s = weak.lock();
                                         if (s == nullptr)
                                             return;
                                         {
                                             const std::lock_guard<std::mutex> guard (s->lock);
                                             s->arrived.push_back (std::move (result));
                                         }
                                         if (juce::MessageManager::getInstanceWithoutCreating() != nullptr)
                                             juce::MessageManager::callAsync ([weak]
                                                                              {
                                                                                  if (auto inner = weak.lock(); inner != nullptr && inner->owner != nullptr)
                                                                                      inner->owner->deliver();
                                                                              });
                                     });
    state->callbacks[id] = std::move (onDone);
    return id;
}

int Client::deliver()
{
    std::vector<JobResult> arrived;
    {
        const std::lock_guard<std::mutex> guard (state->lock);
        arrived.swap (state->arrived);
    }
    int delivered = 0;
    for (auto& r : arrived)
    {
        const auto it = state->callbacks.find (r.id);
        if (it == state->callbacks.end())
            continue;
        auto callback = std::move (it->second);
        state->callbacks.erase (it);
        // A job cancelled after its worker finished still arrives done: the contract says cancelled.
        if (state->cancelled.erase (r.id) > 0 && r.status != JobResult::Status::cancelled)
        {
            JobResult c;
            c.id = r.id;
            c.kinds = r.kinds;
            c.status = JobResult::Status::cancelled;
            r = std::move (c);
        }
        if (callback)
            callback (r);
        ++delivered;
    }
    return delivered;
}

void Client::cancel (JobId id)
{
    if (state->callbacks.count (id) > 0)
    {
        state->cancelled.insert (id);
        service->cancel (id);
    }
}

void Client::cancelAll()
{
    std::vector<JobId> ids;
    for (auto& [id, cb] : state->callbacks)
        ids.push_back (id);
    for (auto id : ids)
        service->cancel (id);
}

float Client::progress (JobId id) const { return service->progress (id); }
bool Client::pending (JobId id) const { return state->callbacks.count (id) > 0; }

} // namespace agate::analysis
