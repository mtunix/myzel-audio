#include "ui/BlocksModel.h"

#include "dsp/blocks/SongEdit.h"
#include "plugin/PluginProcessor.h"
#include "ui/DisplayScales.h"

#include <algorithm>
#include <array>

namespace halite::ui
{

namespace blocks = dsp::blocks;

BlocksModel::BlocksModel (HaliteController& c)
    : controller (c), control (c.getProcessor().getScan())
{
}

BlocksModel::~BlocksModel()
{
    // An editor closed in mid-drag or under a held key keeps the edit as it stands, one undo step.
    if (dragging || inBurst)
        control.endEdit();
}

//==============================================================================
void BlocksModel::update (double dt)
{
    if (inBurst && (burstLeft -= dt) <= 0.0)
        closeBurst();
    if (! control.isEditing())
        dragging = inBurst = false;

    const auto now = controller.plain (controller.thresholdId (Band::ess, detection())), rangeNow = controller.plain (params::range);
    const auto moved = control.revision() != shownRevision;
    if (moved || ! juce::exactlyEqual (now, threshold) || ! juce::exactlyEqual (rangeNow, range))
    {
        shownRevision = control.revision();
        threshold = now;
        range = rangeNow;
        if (moved)
        {
            prune();
            readExtent();
        }
        readTotals();
        ++changes;
    }
    stale = control.needsScan();
    if (auto places = readOlder(); places != older)
    {
        older = std::move (places);
        ++changes;
    }

    const auto before = head;
    head = control.playhead();
    fitWindow();

    const auto headMoved = head.known && ! juce::exactlyEqual (head.seconds, before.seconds);
    const auto outside = head.seconds < windowStart || head.seconds >= windowStart + 0.98 * windowSpan;
    if (! placed && (head.known || ! whole.isEmpty()))
    {
        placed = true;
        place (head.known && (head.playing || whole.contains (head.seconds)) ? head.seconds - 0.05 * windowSpan : whole.getStart());
    }
    else if (headMoved && outside && ! dragging && controller.isFollowing() && ! isFitted())
    {
        place (head.seconds - 0.05 * windowSpan);
    }
}

std::vector<juce::Range<double>> BlocksModel::readOlder() const
{
    std::vector<juce::Range<double>> places;
    if (! stale)
        return places;

    // Settings moved since the last scan: that is all of it, not only what the last scan left out.
    const auto d = controller.getProcessor().readSettings().detector;
    if (! blocks::alike (song().conditions, { d.detection, d.detectLowHz, d.detectHighHz, d.focus, d.keyHpfHz, d.stereo, d.key }))
    {
        for (const auto& s : song().stretches)
            places.push_back ({ s.start(), s.end() });
        return places;
    }
    for (const auto& o : song().outdated)
        if (! o.otherUnit)
            places.push_back ({ (double) o.firstColumn * blocks::columnSeconds, (double) o.endColumn * blocks::columnSeconds });
    return places;
}

void BlocksModel::hear (float inputDb, double dt)
{
    const auto lacked = lacksPosition();
    if (control.state() != ScanState::armed || head.known)
        waitedSeconds = 0.0;
    else if (inputDb > -60.0f)
        waitedSeconds = std::min (waitedSeconds + dt, positionSeconds);
    if (lacksPosition() != lacked)
        ++changes;
}

void BlocksModel::prune()
{
    const auto count = chosen.size();
    std::erase_if (chosen, [this] (std::uint32_t id) { return find (id) == nullptr; });
    if (find (lead) == nullptr)
        lead = chosen.empty() ? 0 : chosen.back();
    if (chosen.size() != count)
        ++selectionChanges;
}

void BlocksModel::readTotals()
{
    sums = {};
    auto sum = 0.0;
    for (const auto& b : blocks())
    {
        ++sums.blocks;
        if (b.off)
            ++sums.off;
        else if (std::abs (b.trimDb) >= 0.05f)
            ++sums.trimmed;
        if (const auto cut = cutOf (b); cuts (cut))
        {
            ++sums.cutting;
            sum += (double) cut;
        }
    }
    if (sums.cutting > 0)
        sums.averageCutDb = (float) (sum / sums.cutting);
    for (const auto& s : song().stretches)
        sums.scannedSeconds += s.end() - s.start();
}

void BlocksModel::readExtent()
{
    const auto& stretches = song().stretches;
    whole = stretches.empty() ? juce::Range<double>() : juce::Range<double> (stretches.front().start(), stretches.back().end());
}

//==============================================================================
const BlocksModel::Block* BlocksModel::find (std::uint32_t id) const noexcept
{
    return id != 0 ? blocks::find (song(), id) : nullptr;
}

int BlocksModel::indexOf (std::uint32_t id) const noexcept
{
    const auto* b = find (id);
    return b != nullptr ? (int) (b - blocks().data()) : -1;
}

Detection BlocksModel::detection() const
{
    return song().empty() ? controller.detection() : song().conditions.detection;
}

bool BlocksModel::playsAt (double seconds) const noexcept
{
    const auto column = (std::int64_t) std::floor (seconds / blocks::columnSeconds);
    for (const auto& o : song().outdated)
        if (o.otherUnit && column >= o.firstColumn && column < o.endColumn)
            return false;
    return std::any_of (song().stretches.begin(), song().stretches.end(),
                        [=] (const blocks::Stretch& s) { return column >= s.firstColumn && column < s.endColumn(); });
}

float BlocksModel::cutOf (const Block& b) const noexcept
{
    return playsAt (0.5 * (b.start + b.end)) ? blocks::cutDb (b, threshold, range) : 0.0f;
}

float BlocksModel::automaticCutOf (const Block& b) const noexcept
{
    return blocks::automaticCutDb (b.levelDb, threshold, range);
}

//==============================================================================
void BlocksModel::fitWindow()
{
    if (isFitted())
    {
        if (! whole.isEmpty())
        {
            windowStart = whole.getStart();
            windowSpan = std::max ((double) HaliteController::minBlocksZoom, whole.getLength());
            placed = true;
        }
        shownZoom = 0.0f;
        return;
    }

    // A zoom chosen elsewhere (the menu, a restored session): around the playhead where it is in view, else the middle.
    const auto zoom = controller.getBlocksZoom();
    if (juce::exactlyEqual (zoom, shownZoom))
        return;
    const auto at = head.known && window().contains (head.seconds) ? head.seconds : windowStart + 0.5 * windowSpan;
    const auto share = (at - windowStart) / windowSpan;
    windowSpan = (double) zoom;
    shownZoom = zoom;
    place (at - share * windowSpan);
}

void BlocksModel::place (double startSeconds)
{
    // A little past either end, so a block at the song's edge can be reached from both sides.
    auto low = whole.getStart(), high = whole.getEnd();
    if (head.known)
    {
        low = whole.isEmpty() ? head.seconds : std::min (low, head.seconds);
        high = std::max (high, head.seconds);
    }
    low -= 0.05 * windowSpan;
    windowStart = juce::jlimit (low, std::max (low, high - 0.5 * windowSpan), startSeconds);
}

void BlocksModel::letGo()
{
    if (head.playing && controller.isFollowing() && ! window().contains (head.seconds))
        controller.setFollowing (false);
}

void BlocksModel::scrollTo (double startSeconds)
{
    if (isFitted())
        return;
    place (startSeconds);
    letGo();
}

void BlocksModel::setZoom (float seconds)
{
    controller.setBlocksZoom (seconds);
    fitWindow();
}

void BlocksModel::zoomAt (double at, double factor)
{
    const auto longest = std::max (10.0, whole.getLength());
    const auto span = juce::jlimit ((double) HaliteController::minBlocksZoom, longest, windowSpan * factor);
    if (! whole.isEmpty() && factor > 1.0 && span >= whole.getLength())
    {
        setZoom (0.0f);
        return;
    }

    const auto share = (at - windowStart) / windowSpan;
    controller.setBlocksZoom ((float) span);
    shownZoom = controller.getBlocksZoom();
    windowSpan = (double) shownZoom;
    place (at - share * windowSpan);
    letGo();
}

void BlocksModel::reveal (const Block& b)
{
    if (isFitted())
        return;
    const auto margin = 0.03 * windowSpan;
    if (b.start - margin < windowStart || b.end + margin > windowStart + windowSpan)
        scrollTo (0.5 * (b.start + b.end) - 0.5 * windowSpan);
}

void BlocksModel::setFollowing (bool follow)
{
    controller.setFollowing (follow);
    if (follow && head.known && ! isFitted() && ! window().contains (head.seconds))
        place (head.seconds - 0.05 * windowSpan);
}

juce::String BlocksModel::zoomText() const
{
    if (isFitted())
        return "Fit";
    const auto s = controller.getBlocksZoom();
    if (s >= 99.5f)
        return scales::songTimeLabel ((double) s, 1.0);
    if (s >= 9.95f || std::abs (s - std::round (s)) < 0.05f)
        return juce::String (juce::roundToInt (s)) + " s";
    return juce::String (s, 1) + " s";
}

//==============================================================================
bool BlocksModel::isSelected (std::uint32_t id) const noexcept
{
    return std::binary_search (chosen.begin(), chosen.end(), id);
}

const BlocksModel::Block* BlocksModel::primary() const noexcept
{
    return isSelected (lead) ? find (lead) : nullptr;
}

void BlocksModel::select (std::vector<std::uint32_t> ids, std::uint32_t primaryId)
{
    std::sort (ids.begin(), ids.end());
    ids.erase (std::unique (ids.begin(), ids.end()), ids.end());
    const auto next = ids.empty() ? 0 : std::binary_search (ids.begin(), ids.end(), primaryId) ? primaryId : ids.back();
    if (ids == chosen && next == lead)
        return;

    // A held key's steps belong to the blocks they were made on.
    closeBurst();
    chosen = std::move (ids);
    lead = next;
    ++selectionChanges;
}

void BlocksModel::toggle (std::uint32_t id)
{
    auto ids = chosen;
    if (isSelected (id))
        std::erase (ids, id);
    else
        ids.push_back (id);
    select (std::move (ids), id);
}

void BlocksModel::selectTo (std::uint32_t id)
{
    const auto to = indexOf (id), from = primary() != nullptr ? indexOf (lead) : to;
    if (to < 0)
        return;
    std::vector<std::uint32_t> ids;
    for (int i = std::min (from, to); i <= std::max (from, to); ++i)
        ids.push_back (blocks()[(size_t) i].id);
    // The primary stays, so the next Shift-click counts from the same block.
    select (std::move (ids), from == to ? id : lead);
}

void BlocksModel::selectAll()
{
    std::vector<std::uint32_t> ids;
    for (const auto& b : blocks())
        ids.push_back (b.id);
    select (std::move (ids), lead);
}

bool BlocksModel::step (int direction)
{
    const auto& all = blocks();
    if (all.empty())
        return false;

    const auto last = (int) all.size() - 1;
    auto index = primary() != nullptr ? indexOf (lead) + direction : -1;
    if (primary() == nullptr)
    {
        const auto view = window();
        const auto from = std::partition_point (all.begin(), all.end(), [&] (const Block& b) { return b.end < view.getStart(); });
        const auto to = std::partition_point (all.begin(), all.end(), [&] (const Block& b) { return b.start < view.getEnd(); });
        index = direction > 0 ? (int) (from - all.begin()) : (int) (to - all.begin()) - 1;
    }
    choose (juce::jlimit (0, last, index));
    return true;
}

void BlocksModel::choose (int index)
{
    if (! juce::isPositiveAndBelow (index, (int) blocks().size()))
        return;
    const auto b = blocks()[(size_t) index];
    select ({ b.id }, b.id);
    reveal (b);
}

//==============================================================================
juce::String BlocksModel::editName (const juce::String& verb) const
{
    return verb + (chosen.size() == 1 ? " block" : " blocks");
}

void BlocksModel::removeSelected()
{
    closeBurst();
    if (! chosen.empty())
        control.remove (chosen);
    prune();
}

void BlocksModel::resetSelected()
{
    closeBurst();
    if (! chosen.empty())
        control.reset (chosen);
}

void BlocksModel::setSelectedOff (bool off)
{
    closeBurst();
    if (! chosen.empty())
        control.setOff (chosen, off);
}

void BlocksModel::setSelectedTrim (float db)
{
    closeBurst();
    if (! chosen.empty())
        control.setTrim (chosen, juce::jlimit (-blocks::trimLimitDb, blocks::trimLimitDb, std::round (db * 10.0f) * 0.1f));
}

void BlocksModel::openTrim (const juce::String& name)
{
    shallowestDb = blocks::deepestCutDb;
    deepestDb = 0.0f;
    for (const auto id : chosen)
        if (const auto* b = find (id))
        {
            const auto cut = juce::jlimit (0.0f, blocks::deepestCutDb, automaticCutOf (*b) - b->trimDb);
            shallowestDb = std::min (shallowestDb, cut);
            deepestDb = std::max (deepestDb, cut);
            // A trim past what the block cut is slack that a pull down would have to take up first.
            singleTrimDb = automaticCutOf (*b) - cut;
        }
    control.beginEdit (name);
}

float BlocksModel::moveTrimBy (float deltaDb)
{
    // Up until the last block has lost its cut, down until the last one is as deep as it goes.
    const auto delta = juce::jlimit (shallowestDb - blocks::deepestCutDb, deepestDb, std::round (deltaDb * 10.0f) * 0.1f);
    if (chosen.size() == 1)
        control.setTrim (chosen, std::round ((singleTrimDb + delta) * 10.0f) * 0.1f);
    else
        control.moveTrim (chosen, delta);
    return delta;
}

void BlocksModel::nudgeTrim (float db)
{
    if (chosen.empty() || dragging)
        return;
    if (! inBurst || ! control.isEditing())
    {
        openTrim (editName ("Trim"));
        inBurst = true;
        burstDb = 0.0f;
    }
    burstDb = moveTrimBy (burstDb + db);
    burstLeft = burstSeconds;
}

void BlocksModel::closeBurst()
{
    if (inBurst)
        control.endEdit();
    inBurst = false;
}

bool BlocksModel::addAt (double seconds)
{
    closeBurst();
    const auto column = (std::int64_t) std::floor (seconds / blocks::columnSeconds);
    const auto& stretches = song().stretches;
    const auto s = std::find_if (stretches.begin(), stretches.end(), [=] (const auto& x) { return column >= x.firstColumn && column < x.endColumn(); });
    if (s == stretches.end())
        return false;

    // The loudest S near the click and how far it reaches at 12 dB under that, the finder's own rule; else 80 ms.
    auto from = seconds - 0.04, to = seconds + 0.04;
    const auto level = [&] (std::int64_t c) { return c >= s->firstColumn && c < s->endColumn() ? (int) s->columns[(size_t) (c - s->firstColumn)].sibilance : 0; };
    auto peak = column;
    for (auto c = column - 10; c <= column + 10; ++c)
        if (level (c) > level (peak))
            peak = c;
    const blocks::FinderTuning tuning;
    const auto floorDb = detection() == Detection::voice ? tuning.floorDb : tuning.floorAbsDb;
    if (level (peak) >= (int) blocks::toByte (floorDb))
    {
        const auto under = level (peak) - (int) (2.0f * tuning.edgeUnderPeakDb);
        auto first = peak, last = peak;
        while (peak - first < 40 && level (first - 1) >= under && level (first - 1) > 0)
            --first;
        while (last - peak < 40 && level (last + 1) >= under && level (last + 1) > 0)
            ++last;
        if (first <= column && last >= column && last > first + 2)
        {
            from = (double) first * blocks::columnSeconds;
            to = (double) (last + 1) * blocks::columnSeconds;
        }
    }

    const auto id = control.add (from, to);
    if (id == 0)
        return false;
    select ({ id }, id);
    return true;
}

//==============================================================================
bool BlocksModel::beginTrim (std::uint32_t grabbed)
{
    closeBurst();
    const auto* b = find (grabbed);
    if (b == nullptr)
        return false;
    if (! isSelected (grabbed))
        select ({ grabbed }, grabbed);

    const auto wasOff = b->off;
    openTrim (editName ("Trim"));
    dragging = true;
    // Taking hold of a block that is off turns it on: it comes back at the outline it showed.
    if (wasOff)
        control.setOff (std::array { grabbed }, false);
    return true;
}

float BlocksModel::trimDrag (float deltaDb)
{
    return isDragging() ? moveTrimBy (deltaDb) : 0.0f;
}

bool BlocksModel::beginEdges (std::uint32_t id)
{
    closeBurst();
    if (find (id) == nullptr)
        return false;
    select ({ id }, id);
    control.beginEdit ("Move block edge");
    dragging = true;
    return true;
}

void BlocksModel::dragEdges (std::uint32_t id, double startSeconds, double endSeconds)
{
    if (isDragging())
        control.setEdges (id, startSeconds, endSeconds);
}

void BlocksModel::endDrag()
{
    if (dragging)
        control.endEdit();
    dragging = false;
}

void BlocksModel::cancelDrag()
{
    if (dragging)
        control.cancelEdit();
    dragging = false;
}

bool BlocksModel::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress ('a', juce::ModifierKeys::commandModifier, 0))
    {
        selectAll();
        return true;
    }
    if (key == juce::KeyPress::homeKey || key == juce::KeyPress::endKey)
    {
        choose (key == juce::KeyPress::homeKey ? 0 : (int) blocks().size() - 1);
        return true;
    }
    // Never on to the host, which would delete a track with it.
    if (key == juce::KeyPress::deleteKey || key == juce::KeyPress::backspaceKey)
    {
        removeSelected();
        return true;
    }
    if (chosen.empty())
        return false;

    if (key == juce::KeyPress::returnKey)
        resetSelected();
    else if (key == juce::KeyPress::escapeKey)
        clearSelection();
    else
        return false;
    return true;
}

//==============================================================================
juce::String BlocksModel::describe (const Block& b) const
{
    const auto unit = detection() == Detection::voice ? juce::String (" dB") : juce::String (" dBFS");
    auto text = scales::clockText (b.start) + (hasLevel (b) ? ", level " + scales::signedDb (b.levelDb) + unit : juce::String (", not scanned in this Detection"));
    if (b.off)
        text << ", off";
    else
        text << ", cut " << juce::String (cutOf (b), 1) << " dB";
    if (! b.off && std::abs (b.trimDb) >= 0.05f)
        text << ", trim " << scales::signedDb (b.trimDb) << " dB";
    if (b.byHand)
        text << ", drawn by hand";
    return text;
}

juce::String BlocksModel::describeSelection() const
{
    if (chosen.size() > 1)
        return juce::String ((int) chosen.size()) + " blocks selected";
    if (const auto* b = primary())
        return describe (*b);
    if (blocks().empty())
        return "Nothing scanned";
    return juce::String (sums.blocks) + (sums.blocks == 1 ? " block, " : " blocks, ") + juce::String (sums.cutting) + " cutting";
}

} // namespace halite::ui
