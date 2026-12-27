#include "plugin/ScanControl.h"

#include "plugin/Parameters.h"
#include "plugin/SongState.h"

#include "common/dsp/FloatCompare.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace halite
{

using namespace dsp::blocks;

namespace
{
    // NOTES.md, Scan, edits, session.
    constexpr int mergePolls = ScanControl::pollHz / 2;
    constexpr double firstMergeSeconds = 1.5;           // before it, too little is heard to tell other audio
    constexpr double quietSeconds = 0.05;               // under the finder's floor: no ess runs through it
    constexpr double longestWaitSeconds = 5.0;          // for such a place: noise may keep S over the floor all along
    constexpr double pieceOverlapSeconds = 0.008;       // over a column, so no column is lost between two pieces
    constexpr int stallPolls = 6, silentStopPolls = 30; // a host that stops calling, having said that it stopped, or not
    constexpr double unmarkSeconds = 1.0;               // of the scanned audio before a place counts as unchanged

    ScanConditions conditionsOf (const dsp::DetectorSettings& d)
    {
        return { d.detection, d.detectLowHz, d.detectHighHz, d.focus, d.keyHpfHz, d.stereo, d.key };
    }

    float roundedTrim (float db) noexcept
    {
        return (float) (std::round (std::clamp ((double) db, -(double) trimLimitDb, (double) trimLimitDb) * 100.0) / 100.0);
    }

    using myzel::dsp::isExactly;

    bool sameEdges (const Block& a, const Block& b) noexcept { return isExactly (a.start, b.start) && isExactly (a.end, b.end); }

    void takeOff (std::vector<ScanControl::Place>& places, double start, double end)
    {
        std::vector<ScanControl::Place> left;
        for (const auto& p : places)
        {
            if (p.start < start)
                left.push_back ({ p.start, std::min (p.end, start) });
            if (p.end > end)
                left.push_back ({ std::max (p.start, end), p.end });
        }
        places = std::move (left);
    }

    void putOn (std::vector<ScanControl::Place>& places, double start, double end)
    {
        for (const auto& p : places)
            if (p.start <= end && p.end >= start)
            {
                start = std::min (start, p.start);
                end = std::max (end, p.end);
            }
        takeOff (places, start, end);
        places.push_back ({ start, end });
        std::sort (places.begin(), places.end(), [] (const auto& a, const auto& b) { return a.start < b.start; });
    }

    /**
        Where S stays lowest for `length` records, in the later half of a recording at least `longest` long, if that is
        as far under its loudest as an ess's edges are; else 0.
    */
    size_t quietestPlace (const std::vector<float>& sibilanceDb, size_t length, size_t longest)
    {
        if (sibilanceDb.size() < std::max (longest, 4 * length))
            return 0;
        size_t best = 0;
        auto lowest = *std::max_element (sibilanceDb.begin(), sibilanceDb.end()) - FinderTuning{}.edgeUnderPeakDb;
        for (auto from = sibilanceDb.size() / 2; from + length <= sibilanceDb.size(); from += std::max<size_t> (length / 4, 1))
        {
            const auto place = sibilanceDb.begin() + (std::ptrdiff_t) from;
            if (const auto loudest = *std::max_element (place, place + (std::ptrdiff_t) length); loudest < lowest)
            {
                lowest = loudest;
                best = from;
            }
        }
        return best;
    }

    using Changes = std::vector<ScanControl::Change>;

    void setFlags (Block& b, const Block& from, const Block& to)
    {
        if (! isExactly (from.trimDb, to.trimDb))
            b.trimDb = to.trimDb;
        if (from.off != to.off)
            b.off = to.off;
    }

    /** The edit as it was made, with the edges and levels it had; false where the song has changed under it. */
    bool applyExactly (Song& song, const Changes& changes, bool forwards)
    {
        auto blocks = song.blocks;
        for (const auto& c : changes)
        {
            const auto& from = forwards ? c.before : c.after;
            const auto& to = forwards ? c.after : c.before;
            const auto at = std::find_if (blocks.begin(), blocks.end(), [&] (const Block& b) { return b.id == (from.id != 0 ? from.id : to.id); });
            if ((at != blocks.end()) != (from.id != 0))
                return false;
            if (from.id == 0)
            {
                // Drawn during a scan, where the song without that scan holds nothing: no place there.
                if (std::none_of (song.stretches.begin(), song.stretches.end(), [&] (const Stretch& s) { return to.start >= s.start() - 1.0e-6 && to.end <= s.end() + 1.0e-6; }))
                    return false;
                blocks.push_back (to);
            }
            else if (to.id == 0)
            {
                blocks.erase (at);
            }
            else
            {
                setFlags (*at, from, to);
                if (sameEdges (from, to))
                    continue;
                if (! sameEdges (*at, from) || ! isExactly (at->levelDb, from.levelDb))
                    return false;
                at->start = to.start;
                at->end = to.end;
                at->levelDb = to.levelDb;
                at->edgesByHand = to.edgesByHand;
            }
        }

        std::sort (blocks.begin(), blocks.end(), [] (const Block& a, const Block& b) { return a.start < b.start; });
        if (std::adjacent_find (blocks.begin(), blocks.end(), [] (const Block& a, const Block& b) { return b.start < a.end; }) != blocks.end())
            return false;
        song.blocks = std::move (blocks);
        return true;
    }

    /** One edit forwards or back; after a scan has changed the song meanwhile, what of it still has a place. */
    void applyTo (Song& song, const Changes& changes, bool forwards)
    {
        if (applyExactly (song, changes, forwards))
            return;
        for (const auto& c : changes)
        {
            const auto& from = forwards ? c.before : c.after;
            const auto& to = forwards ? c.after : c.before;
            if (to.id == 0)
            {
                std::erase_if (song.blocks, [&] (const Block& b) { return b.id == from.id; });
            }
            else if (from.id == 0)
            {
                if (auto* b = find (song, find (std::as_const (song), to.id) == nullptr ? add (song, to.start, to.end) : 0))
                {
                    b->id = to.id;
                    b->trimDb = to.trimDb;
                    b->off = to.off;
                }
            }
            else if (auto* b = find (song, to.id))
            {
                setFlags (*b, from, to);
                if (! sameEdges (from, to))
                    dsp::blocks::setEdges (song, to.id, to.start, to.end);
            }
        }
    }

    bool isHeard (const std::vector<ScanControl::Place>& places, const Block& b)
    {
        return std::any_of (places.begin(), places.end(), [&b] (const auto& p) { return b.end > p.start && b.start < p.end; });
    }
}

//==============================================================================
class ScanControl::BlockEdit final : public juce::UndoableAction
{
public:
    BlockEdit (ScanControl& c, std::vector<Change> what) : control (c), session (c.adopted), changes (std::move (what)) {}

    bool perform() override
    {
        // Already in place when it is recorded.
        if (std::exchange (recorded, true))
            step (true);
        return true;
    }
    bool undo() override
    {
        step (false);
        return true;
    }
    int getSizeInUnits() override { return (int) (sizeof (*this) + changes.size() * sizeof (Change)); }

private:
    void step (bool forwards)
    {
        control.adoptRestored();
        if (control.adopted == session)
            control.apply (changes, forwards);
    }

    ScanControl& control;
    const std::uint32_t session;    // a step of a session that a restore has replaced does nothing
    const std::vector<Change> changes;
    bool recorded = false;
};

class ScanControl::SongReplacement final : public juce::UndoableAction
{
public:
    SongReplacement (ScanControl& c, Song b, Song a) : control (c), session (c.adopted), before (std::move (b)), after (std::move (a)) {}

    bool perform() override
    {
        if (std::exchange (recorded, true))
            step (after);
        return true;
    }
    bool undo() override
    {
        step (before);
        return true;
    }

    // The history counts in units of its own, 30000 in all, and keeps 30 steps whatever they weigh.
    int getSizeInUnits() override { return 1000; }

private:
    void step (const Song& song)
    {
        control.adoptRestored();
        if (control.adopted == session)
            control.replaceSong (song);
    }

    ScanControl& control;
    const std::uint32_t session;
    const Song before, after;
    bool recorded = false;
};

class ScanControl::OptionsEdit final : public juce::UndoableAction
{
public:
    OptionsEdit (ScanControl& c, const Options& b, const Options& a) : control (c), session (c.adopted), before (b), after (a) {}

    bool perform() override
    {
        if (std::exchange (recorded, true))
            step (after);
        return true;
    }
    bool undo() override
    {
        step (before);
        return true;
    }
    int getSizeInUnits() override { return (int) sizeof (*this); }

private:
    void step (const Options& options)
    {
        control.adoptRestored();
        if (control.adopted != session)
            return;
        control.optionsFrom.reset();
        control.applyOptions (options);
        control.tellHost();
    }

    ScanControl& control;
    const std::uint32_t session;
    const Options before, after;
    bool recorded = false;
};

//==============================================================================
ScanControl::ScanControl (dsp::HaliteChain& c, juce::UndoManager& um, std::function<dsp::ChainSettings()> s)
    : chain (c), undoManager (um), settings (std::move (s)), chunk (4096)
{
}

ScanControl::~ScanControl()
{
    stopTimer();
    cancelPendingUpdate();
}

void ScanControl::setOn (bool shouldBeOn)
{
    if (on.exchange (shouldBeOn) != shouldBeOn)
    {
        touched();
        tellHost();
    }
}

void ScanControl::setShape (Shape shape)
{
    if (blockShape.exchange ((int) shape) != (int) shape)
    {
        touched();
        tellHost();
    }
}

void ScanControl::beginOptions()
{
    adoptRestored();
    endOptions();
    endEdit();
    optionsFrom = known.options;
}

void ScanControl::setOptions (const Options& wanted)
{
    adoptRestored();
    const auto alone = ! optionsFrom.has_value();
    if (alone)
        beginOptions();
    if (const auto options = wanted.valid(); ! (options == known.options))
        applyOptions (options);
    if (alone)
        endOptions();
}

void ScanControl::endOptions()
{
    adoptRestored();
    if (const auto before = std::exchange (optionsFrom, std::nullopt); before.has_value() && ! (*before == known.options))
        perform (std::make_unique<OptionsEdit> (*this, *before, known.options), "Blocks options");
}

void ScanControl::applyOptions (const Options& options)
{
    dsp::blocks::setOptions (known, options);
    if (isActive())
        dsp::blocks::setOptions (base, options);
    commit();
}

void ScanControl::tellHost() const
{
    if (sessionChanged != nullptr)
        sessionChanged();
}

//==============================================================================
void ScanControl::start()
{
    adoptRestored();
    if (isActive())
        return;

    service();      // the clocks up to now; what the ring holds is from before the press
    cursor = chain.feed().history().count();
    base = known;
    heard.clear();
    merged = {};
    scannedSeconds = 0.0;
    stoppedRecords = 0;
    pollsWithoutRecords = 0;
    conditions = conditionsOf (settings().detector);
    conditionsFrom = 0;
    current = ScanState::armed;
    touched();
    if (! isTimerRunning())
        startTimerHz (pollHz);
}

void ScanControl::stop()
{
    adoptRestored();
    if (! isActive())
        return;
    readFeed();
    if (isActive())
        finish();
}

bool ScanControl::needsScan() const
{
    return ! known.empty() && (! known.outdated.empty() || ! alike (known.conditions, conditionsOf (settings().detector)));
}

void ScanControl::finish()
{
    endOptions();       // a step of its own before the scan's, or undoing both would mix two rules for the levels
    endRecording();
    if (! isActive())
        return;     // a session came in between
    current = ScanState::ready;
    // A drag under way is a step of its own, after this one.
    auto scanned = known;
    if (editing)
        applyTo (scanned, changesSoFar(), false);
    if (! (scanned == base))
        perform (std::make_unique<SongReplacement> (*this, std::move (base), std::move (scanned)), "Scan");
    base = {};
    touched();
}

void ScanControl::abandon()
{
    isRecording = false;
    recording = {};
    beforeRecording.clear();
    heardColumns = {};
    base = {};
    if (isActive())
    {
        current = ScanState::ready;
        touched();
    }
}

//==============================================================================
void ScanControl::service()
{
    adoptRestored();
    collect();

    const auto count = chain.feed().history().count();
    pollsWithoutRecords = count == lastCount ? pollsWithoutRecords + 1 : 0;
    lastCount = count;

    if (isActive())
        readFeed();
    else
        readTransport();

    if (current == ScanState::scanning)
    {
        const auto toldToStop = ! transport.empty() && ! transport.back().playing;
        if (pollsWithoutRecords >= (toldToStop ? stallPolls : silentStopPolls))
            finish();
        else if (++pollsSinceMerge >= mergePolls)
            mergeRecording (false);
    }

    followChanges();

    // The entry in force at the oldest record still to come, and the one before it for the place where a stop left the song.
    const auto needed = (isActive() ? cursor : count) * chain.feed().recordSamples();
    auto keep = transport.size();
    while (keep > 0 && transport[keep - 1].from > needed)
        --keep;
    if (keep > 2)
        transport.erase (transport.begin(), transport.begin() + (std::ptrdiff_t) (keep - 2));
}

void ScanControl::collect()
{
    const juce::ScopedLock sl (lock);
    chain.blockPlayer().collect();
}

void ScanControl::startEpoch (std::uint32_t now)
{
    // Another sample rate: the feed's clock and records start again from 0.
    endRecording();
    transport.clear();
    epoch = now;
    cursor = 0;
    conditionsFrom = 0;
    stoppedRecords = 0;
}

void ScanControl::readTransport()
{
    const auto& log = chain.feed().transport();
    if (const auto now = chain.feed().epoch(); now != epoch)
        startEpoch (now);

    // Entries lost to a reader far behind leave places nobody can tell.
    if (log.count() > transportCursor + (std::uint64_t) dsp::TransportLog::capacity)
    {
        endRecording();
        transport.clear();
    }

    std::array<dsp::TransportLog::Entry, 32> entries;
    for (int n = 0; (n = log.read (transportCursor, entries.data(), (int) entries.size())) > 0;)
        for (int i = 0; i < n; ++i)
        {
            const auto& e = entries[(size_t) i];
            if ((std::int32_t) (e.epoch - epoch) < 0)
                continue;
            if (e.epoch != epoch)
                startEpoch (e.epoch);

            if (! e.playing && ! transport.empty() && transport.back().playing)
                lastSeconds = (double) (e.from - transport.back().offset) / chain.feed().sampleRate();
            hasPlayed = hasPlayed || e.playing;
            transport.push_back (e);
        }
}

const dsp::TransportLog::Entry* ScanControl::entryAt (std::int64_t sample) const noexcept
{
    for (auto e = transport.rbegin(); e != transport.rend(); ++e)
        if (e->from <= sample)
            return &*e;
    return nullptr;
}

ScanControl::Playhead ScanControl::playhead()
{
    if (! isTimerRunning())
        startTimerHz (pollHz);
    readTransport();

    const auto& feed = chain.feed();
    const auto now = feed.history().count() * feed.recordSamples();
    const auto* e = entryAt (now - 1);
    const auto playing = now > 0 && e != nullptr && e->playing;
    if (playing)
        lastSeconds = (double) (now - e->offset) / feed.sampleRate();
    return { lastSeconds, playing && pollsWithoutRecords < stallPolls, hasPlayed };
}

//==============================================================================
void ScanControl::readFeed()
{
    const auto& feed = chain.feed();

    while (isActive())
    {
        readTransport();
        if (const auto now = conditionsOf (settings().detector); ! alike (now, conditions))
        {
            endRecording();
            conditions = now;
            conditionsFrom = feed.history().count() * feed.recordSamples();
            if (! isActive())
                break;
        }

        const auto expected = cursor;
        const auto n = feed.history().read (cursor, chunk.data(), (int) chunk.size());
        const auto first = cursor - n;

        // The log after the records, so it knows every change they saw.
        const auto readIn = epoch;
        readTransport();
        if (epoch != readIn || feed.epoch() != epoch)
            continue;
        if (n == 0)
            break;
        if (first != expected)
            endRecording();     // the ring was faster, as in an offline render

        for (int i = 0; i < n && isActive(); ++i)
            if (! takeRecord (first + i, chunk[(size_t) i]))
                break;
    }
}

bool ScanControl::takeRecord (std::int64_t record, const dsp::HistoryRecord& r)
{
    const auto length = chain.feed().recordSamples();
    const auto at = record * length;
    const auto* e = entryAt (at);
    const auto isWhole = e != nullptr && e->playing && entryAt (at + length - 1) == e;

    if (! isWhole)
    {
        endRecording();
        if (! isActive())
            return false;
        // As TransportStarts: a shorter stop is a host at a locate or a loop's end.
        if (current == ScanState::scanning && e != nullptr && ! e->playing
            && (double) (++stoppedRecords * length) >= dsp::TransportStarts::minStopSeconds * chain.feed().sampleRate())
        {
            finish();
            return false;
        }
        return true;
    }

    if (isRecording && e->offset != recordingOffset)
        endRecording();
    if (! isActive())
        return false;
    if (! isRecording)
        startRecording (record, *e);

    stoppedRecords = 0;
    recording.sibilanceDb.push_back (r.sibilanceDb);
    recording.inputPeak.push_back (r.inputPeak);
    const auto seconds = length / recording.sampleRate;
    recordedSeconds += seconds;
    scannedSeconds += seconds;
    return true;
}

void ScanControl::startRecording (std::int64_t record, const dsp::TransportLog::Entry& e)
{
    const auto& feed = chain.feed();
    const auto at = record * feed.recordSamples();

    recording = {};
    recording.sampleRate = feed.sampleRate();
    recording.samplesPerRecord = feed.recordSamples();
    recording.firstSample = at - e.offset;
    recordingOffset = e.offset;
    settle = std::max (0.0, settleSeconds - (double) (at - std::max (e.from, conditionsFrom)) / recording.sampleRate);
    beforeRecording = known.stretches;
    heardColumns = {};
    recordedSeconds = 0.0;
    pollsSinceMerge = 0;
    isRecording = true;
    if (current != ScanState::scanning)
    {
        current = ScanState::scanning;
        touched();
    }
}

void ScanControl::endRecording()
{
    if (! isRecording)
        return;
    mergeRecording (true);
    isRecording = false;
    recording = {};
    beforeRecording.clear();
    heardColumns = {};
}

void ScanControl::mergeRecording (bool all)
{
    if (! isRecording || (! all && recordedSeconds < firstMergeSeconds))
        return;
    pollsSinceMerge = 0;

    const auto record = recording.samplesPerRecord / recording.sampleRate;
    const auto size = recording.sibilanceDb.size();
    auto end = size;
    if (! all)
    {
        // Up to the last place no ess runs through: each piece is merged once, so an edit made on it meanwhile is safe.
        const auto floor = conditions.detection == Detection::voice ? FinderTuning{}.floorDb : FinderTuning{}.floorAbsDb;
        const auto quiet = (size_t) std::ceil (quietSeconds / record);
        size_t run = 0;
        for (end = size; end > 0 && run < quiet; --end)
            run = recording.sibilanceDb[end - 1] < floor ? run + 1 : 0;
        if (run < quiet || end < quiet)
            end = quietestPlace (recording.sibilanceDb, quiet, (size_t) (longestWaitSeconds / record));
        if (end == 0)
            return;
        end += quiet / 2;
    }

    auto piece = recording;
    piece.sibilanceDb.resize (end);
    piece.inputPeak.resize (end);
    auto found = findBlocks (piece, conditions.detection);
    if (found.stretch.columns.empty())
        return;

    const auto start = found.stretch.start(), stop = found.stretch.end();
    if (heardColumns.columns.empty())
    {
        heardColumns = found.stretch;
    }
    else
    {
        const auto kept = std::clamp<std::int64_t> (found.stretch.firstColumn - heardColumns.firstColumn, 0, (std::int64_t) heardColumns.columns.size());
        heardColumns.columns.resize ((size_t) kept);
        heardColumns.columns.insert (heardColumns.columns.end(), found.stretch.columns.begin(), found.stretch.columns.end());
    }

    const Comparison comparison { beforeRecording, heardColumns };
    merge (known, std::move (found), conditions, settle, &comparison);
    putOn (heard, start, stop);
    takeOff (changed, start, stop);
    followAfresh();
    updateReport();

    const auto overlap = (size_t) std::ceil (pieceOverlapSeconds / record);
    const auto next = end > overlap && ! all ? end - overlap : 0;
    recording.sibilanceDb.erase (recording.sibilanceDb.begin(), recording.sibilanceDb.begin() + (std::ptrdiff_t) next);
    recording.inputPeak.erase (recording.inputPeak.begin(), recording.inputPeak.begin() + (std::ptrdiff_t) next);
    recording.firstSample += (std::int64_t) next * recording.samplesPerRecord;
    settle = std::max (0.0, settle - (double) next * record);

    commit();
}

void ScanControl::updateReport()
{
    merged = {};
    for (const auto& b : known.blocks)
        merged.found += isHeard (heard, b) ? 1 : 0;
    for (const auto& b : base.blocks)
        if (b.touched() && isHeard (heard, b))
        {
            const auto* now = find (std::as_const (known), b.id);
            ++(now != nullptr && now->touched() ? merged.kept : merged.lost);
        }
}

void ScanControl::followAfresh() noexcept
{
    isFollowing = marksInARow = false;
    awaitsPlan = true;
}

void ScanControl::followChanges()
{
    awaitsPlan = awaitsPlan && chain.blockPlayer().isWaiting();
    if (! isOn() || known.empty() || awaitsPlan)
    {
        isFollowing = false;
        return;
    }

    const auto now = playhead();
    const auto is = now.playing && chain.blockPlayer().hasChanged();
    const auto goesOn = isFollowing && now.playing && now.seconds >= followedTo && now.seconds <= followedTo + 1.0;
    if (! goesOn || is != followedChanged)
    {
        // Where it was unsure for a moment only, the place is one.
        const auto unsure = goesOn && is && followedTo - followedFrom < unmarkSeconds && marksInARow;
        marksInARow = is || (goesOn && marksInARow);
        followedFrom = unsure ? followedFrom : goesOn ? followedTo : now.seconds;
        followedTo = now.seconds;
        followedChanged = is;
        isFollowing = now.playing;
        return;
    }

    followedTo = now.seconds;
    if (is && followedTo > followedFrom)
    {
        putOn (changed, followedFrom, followedTo);
        touched();
    }
    else if (! is && followedTo - followedFrom >= unmarkSeconds
             && std::any_of (changed.begin(), changed.end(), [this] (const Place& p) { return p.end > followedFrom && p.start < followedTo; }))
    {
        takeOff (changed, followedFrom, followedTo);
        marksInARow = false;
        touched();
    }
}

//==============================================================================
void ScanControl::adoptRestored()
{
    std::shared_ptr<const Song> restored;
    {
        const juce::ScopedLock sl (lock);
        if (restores == adopted)
            return;
        restored = shared;
        adopted = restores;
    }

    abandon();
    optionsFrom.reset();
    editing = false;
    editedFrom.clear();
    changed.clear();
    followAfresh();
    merged = {};
    scannedSeconds = 0.0;
    known = restored != nullptr ? *restored : Song {};
    touched();
    if (! known.empty() && ! isTimerRunning())
        startTimerHz (pollHz);
}

void ScanControl::handleAsyncUpdate()
{
    adoptRestored();
}

bool ScanControl::commit()
{
    auto fresh = std::make_shared<const Song> (known);
    auto plan = makePlan (known);
    auto isLate = false;
    {
        const juce::ScopedLock sl (lock);
        isLate = restores != adopted;
        if (! isLate)
        {
            std::swap (shared, fresh);
            chain.blockPlayer().collect();
            chain.blockPlayer().publish (std::move (plan));
        }
    }

    if (isLate)
    {
        adoptRestored();    // the restore is newer than what was to be committed
        return false;
    }
    touched();
    if (! isTimerRunning())
        startTimerHz (pollHz);
    return true;
}

void ScanControl::save (juce::ValueTree& state) const
{
    if (isOn())
        state.setProperty (sessionKeys::blocksOn, true, nullptr);
    if (shape() != Shape::wide)
        state.setProperty (sessionKeys::blockShape, (int) shape(), nullptr);

    std::shared_ptr<const Song> song;
    {
        const juce::ScopedLock sl (lock);
        song = shared;
    }
    if (song == nullptr || (song->empty() && song->options == Options {}))
        return;

    // Hosts save far more often than a song changes.
    const juce::ScopedLock sl (saving);
    if (savedSong != song)
    {
        savedChild = songState::write (*song, savedSong.get(), savedChild);
        savedSong = song;
    }
    state.appendChild (savedChild.createCopy(), nullptr);
}

void ScanControl::restore (juce::ValueTree& state)
{
    const auto isOnNow = (bool) state.getProperty (sessionKeys::blocksOn, false);
    const auto stored = (int) state.getProperty (sessionKeys::blockShape, (int) Shape::wide);
    auto song = std::make_shared<const Song> (songState::read (state.getChildWithName (sessionKeys::song)));
    auto plan = makePlan (*song);

    state.removeProperty (sessionKeys::blocksOn, nullptr);
    state.removeProperty (sessionKeys::blockShape, nullptr);
    for (auto child = state.getChildWithName (sessionKeys::song); child.isValid(); child = state.getChildWithName (sessionKeys::song))
        state.removeChild (child, nullptr);

    {
        const juce::ScopedLock sl (lock);
        on.store (isOnNow);
        blockShape.store (stored >= 0 && stored < numShapes ? stored : (int) Shape::wide);
        std::swap (shared, song);
        ++restores;
        chain.blockPlayer().collect();
        chain.blockPlayer().publish (std::move (plan));
    }

    const auto* messages = juce::MessageManager::getInstanceWithoutCreating();
    if (messages == nullptr || messages->isThisTheMessageThread())
        adoptRestored();
    else
        triggerAsyncUpdate();
}

//==============================================================================
void ScanControl::perform (std::unique_ptr<juce::UndoableAction> action, const juce::String& name)
{
    undoManager.beginNewTransaction (name);
    undoManager.perform (action.release());
    undoManager.beginNewTransaction();      // a scan may end while a knob is held: its step stays its own
    tellHost();
}

void ScanControl::beginEdit (const juce::String& name)
{
    adoptRestored();
    endOptions();
    endEdit();
    editing = true;
    editName = name;
}

std::vector<ScanControl::Change> ScanControl::changesSoFar() const
{
    std::vector<Change> changes;
    for (const auto& [id, before] : editedFrom)
    {
        const auto* now = find (known, id);
        if (now == nullptr && before.id != 0 && ! before.byHand)
            continue;   // a scan took it away, not this edit
        const auto after = now != nullptr ? *now : Block {};
        if (! (before == after))
            changes.push_back ({ before, after });
    }
    return changes;
}

void ScanControl::endEdit()
{
    adoptRestored();
    if (! editing)
        return;

    auto changes = changesSoFar();
    editing = false;
    editedFrom.clear();
    if (changes.empty())
        return;

    if (isActive())
        applyTo (base, changes, true);
    perform (std::make_unique<BlockEdit> (*this, std::move (changes)), editName);
}

void ScanControl::cancelEdit()
{
    adoptRestored();
    if (! editing)
        return;
    const auto changes = changesSoFar();
    editing = false;
    editedFrom.clear();
    if (changes.empty())
        return;
    applyTo (known, changes, false);
    commit();
}

void ScanControl::remember (std::uint32_t id)
{
    if (const auto* b = find (std::as_const (known), id))
        editedFrom.try_emplace (id, *b);
}

template <typename Edit>
void ScanControl::edit (const char* name, Edit&& change)
{
    adoptRestored();
    const auto alone = ! editing;
    if (alone)
        beginEdit (name);
    const auto done = change() && commit();
    if (alone && (done || editing))
        endEdit();
}

void ScanControl::setTrim (std::span<const std::uint32_t> ids, float trimDb)
{
    if (! std::isfinite (trimDb))
        return;
    edit ("Trim", [&]
    {
        auto any = false;
        for (const auto id : ids)
            if (auto* b = find (known, id); b != nullptr && ! isExactly (b->trimDb, roundedTrim (trimDb)))
            {
                remember (id);
                b->trimDb = roundedTrim (trimDb);
                any = true;
            }
        return any;
    });
}

void ScanControl::moveTrim (std::span<const std::uint32_t> ids, float deltaDb)
{
    if (! std::isfinite (deltaDb))
        return;
    edit ("Trim", [&]
    {
        auto any = false;
        for (const auto id : ids)
            if (auto* b = find (known, id))
            {
                remember (id);
                const auto trim = roundedTrim (editedFrom[id].trimDb + deltaDb);
                any = any || ! isExactly (b->trimDb, trim);
                b->trimDb = trim;
            }
        return any;
    });
}

void ScanControl::setOff (std::span<const std::uint32_t> ids, bool off)
{
    edit (off ? "Block off" : "Block on", [&]
    {
        auto any = false;
        for (const auto id : ids)
            if (auto* b = find (known, id); b != nullptr && b->off != off)
            {
                remember (id);
                b->off = off;
                any = true;
            }
        return any;
    });
}

bool ScanControl::setEdges (std::uint32_t id, double start, double end)
{
    auto fits = false;
    edit ("Block edges", [&]
    {
        remember (id);
        fits = dsp::blocks::setEdges (known, id, start, end);
        return fits;
    });
    return fits;
}

std::uint32_t ScanControl::add (double start, double end)
{
    std::uint32_t id = 0;
    edit ("Add block", [&]
    {
        id = dsp::blocks::add (known, start, end);
        if (id != 0)
            editedFrom.try_emplace (id, Block {});
        return id != 0;
    });
    // A session that came in meanwhile has taken it away.
    return find (std::as_const (known), id) != nullptr ? id : 0;
}

void ScanControl::remove (std::span<const std::uint32_t> ids)
{
    edit ("Remove block", [&]
    {
        for (const auto id : ids)
        {
            remember (id);
            dsp::blocks::remove (known, id);
        }
        return ! changesSoFar().empty();
    });
}

void ScanControl::reset (std::span<const std::uint32_t> ids)
{
    edit ("Reset block", [&]
    {
        for (const auto id : ids)
            remember (id);
        // Twice: a neighbour of the same selection may first have to give back the room.
        for (auto pass = 0; pass < 2; ++pass)
            for (const auto id : ids)
                resetToScan (known, id);
        return ! changesSoFar().empty();
    });
}

void ScanControl::clearAll()
{
    adoptRestored();
    endOptions();
    endEdit();
    auto before = isActive() ? base : known;
    if (before.empty() && known.empty())
    {
        abandon();
        return;
    }

    Song empty;
    empty.nextId = known.nextId;
    empty.options = known.options;
    replaceSong (empty);
    if (! before.empty())
        perform (std::make_unique<SongReplacement> (*this, std::move (before), std::move (empty)), "Clear blocks");
}

void ScanControl::apply (const std::vector<Change>& changes, bool forwards)
{
    editedFrom.clear();     // an edit under way goes on from here
    applyTo (known, changes, forwards);
    if (isActive())
        applyTo (base, changes, forwards);
    commit();
    tellHost();
}

void ScanControl::replaceSong (const Song& song)
{
    abandon();
    editedFrom.clear();
    changed.clear();
    followAfresh();
    const auto nextId = std::max (known.nextId, song.nextId);   // no id is ever given twice while undo steps know it
    known = song;
    known.nextId = nextId;
    commit();
    tellHost();
}

} // namespace halite
