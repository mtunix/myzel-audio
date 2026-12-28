#pragma once

#include "dsp/analysis/Analysis.h"
#include "dsp/learn/Learned.h"
#include "dsp/learn/Status.h"
#include "dsp/learn/Watch.h"
#include "dsp/link/Endpoints.h"
#include "dsp/play/Player.h"

#include <juce_core/juce_core.h>

#include <array>
#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>

namespace spinel
{

/**
    A double's work (src/plugin/NOTES.md): the player on the audio thread, and a worker thread that
    listens while the song plays, matches the take with the lead's, and plans the joins whenever what they
    depend on changes.
*/
class Engine final : private juce::Thread
{
public:
    Engine();
    ~Engine() override;

    /** Not while process() runs. */
    void prepare (double sampleRate, int numChannels);
    /** Forgets the audio still in the delay, keeping the plan. Not while process() runs. */
    void reset() noexcept { player.reset(); }

    /** One block in place. Audio thread. Rendering offline, it waits for a plan being made. */
    void process (float* const* channels, int numChannels, int numSamples, std::optional<std::int64_t> position, bool bypassed, bool offline) noexcept;

    /** A double works; a lead's engine rests. */
    void setActive (bool);
    void setName (const juce::String&);
    /** The lead to follow, 0 for whichever is the only one. */
    void setFollowed (std::uint64_t leadId);
    std::uint64_t followedLead() const noexcept { return resolvedLead.load(); }

    void setTightness (float percent) noexcept;
    void setRange (int choice) noexcept;
    /** The double's own Bypass, for the lead's list; what plays is process()'s and the lead's. */
    void setBypassed (bool on) noexcept { ownBypass.store (on); }
    /** The lead has bypassed its doubles. Any thread: read where the lead writes it, so a plan being made does not delay it. */
    bool isBypassedByLead() const noexcept;

    /** Starts listening, or ends it early and learns what was heard. */
    void learn (bool start);

    learn::Status status() const noexcept;
    /** The seconds heard so far. */
    double secondsHeard() const noexcept { return heard.load(); }
    int currentShift() const noexcept { return player.currentShift(); }

    std::shared_ptr<const learn::Learned> learned() const;
    /** What a loaded session knows. */
    void setLearned (learn::Learned);
    /** Changes the user's edits, keeping what was learned. False, changing nothing, if they were made to another session than this one. */
    bool setEdits (learn::Edits, std::optional<std::uint32_t> session = {});
    /** Changes what was learned, keeping the user's edits; the same for another session's. */
    bool setRegions (std::vector<learn::Region>, std::optional<std::uint32_t> session = {});

    /** What the last Learn put its regions in the place of, and what came of it; once, for the history. */
    struct LearnStep
    {
        std::shared_ptr<const learn::Learned> before, after;
    };
    std::optional<LearnStep> takeLearnStep();

    /** Where each track was heard to be another one than was learned, seconds of the song. Never null. */
    struct Changes
    {
        std::vector<edit::Protected> dbl, lead;
    };
    std::shared_ptr<const Changes> changes() const;
    /** What is learned and, for a status that says so, what has changed: as the lead's list has them. */
    link::Parts learnedExtent() const noexcept { return link::Parts::unpack (learnedParts.load()); }
    link::Parts changedExtent() const noexcept { return link::Parts::unpack (changedParts.load()); }

    /** The joins that play now, by song position; null before the first plan. For showing the result. */
    struct Playing
    {
        edit::Plan splices;
        double sampleRate = 0.0;
    };
    std::shared_ptr<const Playing> playing() const;

    /** What Learn has heard so far, dBFS + 100 every 5 ms; null when it does not listen. */
    struct Hearing
    {
        double start = 0.0;
        std::vector<std::uint8_t> lead, dbl;
        bool leadSilent = false, doubleSilent = false;
    };
    std::shared_ptr<const Hearing> hearing() const;

    /** Called on the worker when Learn has changed what learned() holds. Set before setActive(). */
    std::function<void()> onLearned;
    /** Called on the worker with a link::TightnessRequest from the lead followed; answerTightness() once it is dealt with. Set as above. */
    std::function<void (std::uint64_t)> onTightnessAsked;
    void answerTightness (std::uint64_t asked) noexcept;
    /** Leaves whatever the lead has asked for so far undone. */
    void dropRequest();

    /** Tests: waits until the worker has nothing left to plan. */
    bool waitForPlan (int milliseconds);

private:
    /** Where the double's audio has come from lately, for the worker: runs of unbroken song time. */
    struct Runs
    {
        struct Entry { std::atomic<std::int64_t> start { 0 }, end { 0 }; };
        std::array<Entry, 8> entries;
        std::atomic<std::uint32_t> newest { 0 };
        std::atomic<bool> open { false };
        std::atomic<std::int64_t> lastWriteNs { 0 };
    };

    struct Take
    {
        Take (double rate, std::int64_t from, std::uint32_t runIndex)
            : lead (rate, analysis::TakeAnalysis::Kind::lead), dbl (rate, analysis::TakeAnalysis::Kind::dbl), sampleRate (rate), start (from),
              dblNext (from), leadNext (from), run (runIndex)
        {
        }
        analysis::TakeAnalysis lead, dbl;
        double sampleRate;
        std::int64_t start, dblNext, leadNext, leadMissing = 0;
        std::uint32_t run;
        bool ended = false;
        std::int64_t begunNs = 0, endedNs = 0;
        std::int64_t roundNs = 0, waitingFromNs = 0;   // the last round; the end of the last time the worker was held up
    };

    void run() override;
    void followLead();
    void takeRequest();
    void publish (learn::Status) noexcept;
    void listen();
    void finishTake();
    std::optional<link::Ring::Tick> leadNotBefore (std::int64_t position) const noexcept;
    void watch();
    void forgetWatched();
    void replaceModel (std::shared_ptr<const learn::Learned>);
    void makePlan();
    void changePlan() noexcept;
    void record (const float* const* channels, int numChannels, int numSamples, std::optional<std::int64_t> position) noexcept;

    play::Player player;
    std::mutex playerLock;              // prepare() against the worker's publish()
    std::unique_ptr<link::Ring> ring = std::make_unique<link::Ring>();
    Runs runs;
    std::int64_t expected = 0;          // audio thread: the song position the open run goes on at
    std::atomic<std::uint32_t> ringEpoch { 1 };

    std::unique_ptr<link::DoubleEndpoint> endpoint;
    mutable std::mutex modelLock;
    std::shared_ptr<const learn::Learned> model = std::make_shared<learn::Learned>();
    std::shared_ptr<const Playing> shownPlan;
    std::shared_ptr<const Hearing> shownHearing;
    std::int64_t hearingNs = 0;
    std::atomic<std::uint32_t> hearingFlags { 0 };      // link::DoubleFlags
    std::optional<LearnStep> learnStep;
    std::shared_ptr<const Changes> shownChanges = std::make_shared<Changes>();
    std::atomic<bool> dblChanged { false }, leadChanged { false };

    // The worker's: both tracks against what was learned, as far as each has been compared.
    learn::Watch dblWatch, leadWatch;
    std::shared_ptr<const learn::Learned> watched;
    std::uint32_t watchedRun = 0;
    std::int64_t dblWatchedTo = 0, leadWatchedTo = 0;

    std::atomic<double> sampleRate { 0.0 };
    std::atomic<float> tightness { 80.0f };
    std::atomic<int> range { 1 }, toCheck { 0 };
    std::atomic<std::uint64_t> learnedParts { 0 }, changedParts { 0 };      // link::Parts
    std::atomic<bool> ownBypass { false };
    std::atomic<const link::LeadSlot*> leadPlace { nullptr };
    std::atomic<std::uint64_t> answered { 0 };
    std::mutex requestLock;             // the worker's takeRequest() against dropRequest()
    std::atomic<std::uint64_t> followed { 0 }, resolvedLead { 0 };
    std::uint64_t countedLead = 0;      // worker: whose Learn all is being watched, and its last count
    std::uint32_t learnCount = 0;

    enum class Request { none, start, stop };
    std::atomic<Request> request { Request::none };
    std::atomic<learn::Status> doing { learn::Status::notLearned };
    std::atomic<double> heard { 0.0 };
    std::uint32_t armedRun = 0;
    bool armedOpen = false;
    std::unique_ptr<Take> take;

    std::atomic<std::uint32_t> planWanted { 0 }, planMade { 0 };
    juce::WaitableEvent planReady;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Engine)
};

} // namespace spinel
