#include "ui/SpinelController.h"

#include "dsp/learn/Status.h"
#include "plugin/Parameters.h"
#include "plugin/PluginProcessor.h"

#include <algorithm>
#include <cmath>
#include <map>

namespace spinel::ui
{

using wb::HelpText;

namespace
{
    constexpr double leastApart = 0.030;

    myzel::plugin::PresetFormat emptyFormat()
    {
        myzel::plugin::PresetFormat f;
        f.pluginName = "Spinel";
        f.presetType = "SpinelPreset";
        return f;
    }

    bool same (const match::Point& a, const match::Point& b) { return std::abs (a.lead - b.lead) < 1.0e-6 && std::abs (a.dbl - b.dbl) < 1.0e-6; }

    struct EditAction final : juce::UndoableAction
    {
        EditAction (Engine& e, learn::Edits b, learn::Edits a) : engine (e), before (std::move (b)), after (std::move (a)) {}
        bool perform() override { engine.setEdits (after); return true; }
        bool undo() override { engine.setEdits (before); return true; }
        Engine& engine;
        learn::Edits before, after;
    };

    const std::map<juce::String, HelpText>& texts()
    {
        static const std::map<juce::String, HelpText> all {
            { params::tightness, { "Tightness", "How close to the lead: 100 puts every word on it, less lets small differences stay as sung, 0 changes nothing." } },
            { params::range,     { "Range", "The furthest a word may be moved; it also sets the delay, which the host makes up for." } },
            { params::bypass,    { "Bypass", "Hear the double as recorded, kept in time with the song." } },
            { "role",            { "Role", "Lead: the vocal the others follow. Double: this track is moved to match it." } },
            { "name",            { "Name", "What the other Spinels call this track; empty takes the host's track name." } },
            { "follow",          { "Follow", "The lead this double is matched to." } },
            { "learn",           { "Learn", "Press it, then play the part once: Spinel listens to both tracks and works out the timing when you stop." } },
            { "learnAll",        { "Learn all", "Every double in the list listens while you play the part once." } },
            { "clearEdits",      { "Clear edits", "Drops the points you moved and the sections you left alone; what was learned stays." } },
            { "timing",          { "Timing", "The lead above, this double below, a line for each match. Drag a point to correct it, double-click to add one, drag across the double to leave a part alone." } },
            { "view",            { "View", "Sung: the double as recorded, to correct matches. Aligned: as you hear it." } },
            { "doubles",         { "Doubles", "The tracks that follow this lead, and what each is doing." } },
            { "doubleTightness", { "Tightness", "How close this double is kept to the lead. It is the double's own setting." } },
            { "allTightness",    { "Tightness for all", "Sets every double to one value; mixed: they differ now." } },
            { "undo",            { "Undo", "Takes back the last change." } },
            { "redo",            { "Redo", "Puts back what Undo took." } },
            { "settings",        { "Settings", "Theme, window size and help." } },
        };
        return all;
    }
}

juce::StringArray helpIds()
{
    juce::StringArray ids;
    for (const auto& [id, help] : texts())
        ids.add (id);
    return ids;
}

StatusText describe (std::uint32_t status)
{
    using learn::Status;
    switch (static_cast<Status> (status))
    {
        case Status::noLead:       return { "No lead", "put Spinel on the lead vocal, or choose one", false, true };
        case Status::notLearned:   return { "Not learned", "press Learn, then play the part once" };
        case Status::armed:        return { "Ready to listen", "play the part from its start" };
        case Status::listening:    return { "Listening", "stop when the part is over", true };
        case Status::working:      return { "Working", "matching the two takes", true };
        case Status::learned:      return { "Learned", "this double follows the lead", true };
        case Status::changed:      return { "Changed", "not the take that was learned: learn it again", false, true };
        case Status::leadSilent:   return { "Lead not heard", "both tracks have to play while it listens", false, true };
        case Status::doubleSilent: return { "Double not heard", "this track was silent while it listened", false, true };
        case Status::tooShort:     return { "Too short", "play a second or more", false, true };
    }
    return {};
}

KitHost::KitHost (SpinelProcessor& p)
    : processor (p), presets (*this, emptyFormat())
{
}

juce::AudioProcessorValueTreeState& KitHost::getState() noexcept { return processor.getState(); }
juce::UndoManager& KitHost::getUndoManager() noexcept { return processor.getUndoManager(); }

SpinelController::SpinelController (SpinelProcessor& p, KitHost& kit)
    : Controller (kit, kit.getPresets()), processor (p), known (p.getEngine().learned()), plan (p.getEngine().playing())
{
    rebuild();
}

SpinelController::~SpinelController()
{
    // The window closed during a drag: what is heard now can still be undone.
    commit ("Move point");
}

HelpText SpinelController::help (const juce::String& id) const
{
    if (const auto it = texts().find (id); it != texts().end())
        return { it->second.title, it->second.text, id };
    return Controller::help (id);
}

float SpinelController::step (const juce::String& id) const
{
    return id == params::tightness ? 0.01f : Controller::step (id);
}

juce::String SpinelController::modeSummary() const
{
    const auto latency = processor.getLatencySamples();
    const auto rate = processor.getSampleRate();
    return latency == 0 || rate <= 0.0 ? "No latency" : "Latency " + juce::String (juce::roundToInt (1000.0 * latency / rate)) + " ms";
}

juce::String SpinelController::timeText (double seconds)
{
    const auto tenths = static_cast<int> (std::floor (std::max (0.0, seconds) * 10.0 + 0.001));
    return juce::String (tenths / 600) + ":" + juce::String (tenths / 10 % 60).paddedLeft ('0', 2) + "." + juce::String (tenths % 10);
}

bool SpinelController::refresh() { return reread (false); }

bool SpinelController::reread (bool ownEdit)
{
    const auto& engine = processor.getEngine();
    auto now = engine.learned();
    // Bypassed, or where the take has changed, the double plays as sung.
    auto plays = plain (params::bypass) > 0.5f || engine.status() == learn::Status::changed ? nullptr : engine.playing();
    if (now == known && plays == plan)
        return false;
    if (! ownEdit && ! learn::sameEdits (now->edits, known->edits))
        beforePreview.reset();
    known = std::move (now);
    plan = std::move (plays);
    rebuild();
    return true;
}

void SpinelController::rebuild()
{
    shown.clear();
    for (const auto& r : known->regions)
        for (const auto& p : learn::pointsWithEdits (r, known->edits))
        {
            const match::Point at { p.lead + r.startSeconds(), p.dbl + r.startSeconds(), p.doubt };
            const auto edited = std::any_of (known->edits.points.begin(), known->edits.points.end(), [&at] (const auto& e) { return same (e, at); });
            shown.push_back ({ at, edited, known->edits.leavesAlone (at.dbl), heardAt (at.dbl) });
        }
    unsettled = learn::numToCheck (*known);
}

double SpinelController::sourceAt (double seconds) const noexcept
{
    if (plan == nullptr || plan->splices.empty())
        return seconds;
    const auto at = static_cast<std::int64_t> (std::llround (seconds * plan->sampleRate));
    const auto next = std::upper_bound (plan->splices.begin(), plan->splices.end(), at, [] (std::int64_t t, const edit::Splice& s) { return t < s.at; });
    return next == plan->splices.begin() ? seconds : seconds + std::prev (next)->after / plan->sampleRate;
}

double SpinelController::heardAt (double source) const noexcept
{
    if (plan == nullptr)
        return source;
    const auto from = static_cast<std::int64_t> (std::llround (source * plan->sampleRate));
    int offset = 0;
    for (const auto& s : plan->splices)
    {
        if (from < s.at + s.before)
            break;
        offset = s.after;
        // Cut out by the join: it would have sounded there.
        if (from < s.at + s.after)
            return static_cast<double> (s.at) / plan->sampleRate;
    }
    return source - offset / plan->sampleRate;
}

void SpinelController::preview (learn::Edits edits)
{
    if (! beforePreview)
        beforePreview = known->edits;
    processor.getEngine().setEdits (std::move (edits));
    reread (true);
}

void SpinelController::commit (const juce::String& name)
{
    refresh();
    const auto before = std::exchange (beforePreview, std::nullopt);
    if (! before || learn::sameEdits (*before, known->edits))
        return;
    getUndoManager().beginNewTransaction (name);
    getUndoManager().perform (new EditAction (processor.getEngine(), *before, known->edits));
    refresh();
}

void SpinelController::cancel()
{
    refresh();
    if (const auto before = std::exchange (beforePreview, std::nullopt))
        processor.getEngine().setEdits (*before);
    refresh();
}

void SpinelController::apply (learn::Edits edits, const juce::String& name)
{
    preview (std::move (edits));
    commit (name);
}

void SpinelController::clearEdits()
{
    if (hasEdits())
        apply ({}, "Clear edits");
}

learn::Edits SpinelController::withoutPoint (const ShownPoint& point) const
{
    auto edits = known->edits;
    std::erase_if (edits.points, [&] (const auto& p) { return same (p, point.at); });
    return edits;
}

std::optional<match::Point> SpinelController::matchThrough (double seconds, double down) const
{
    for (const auto& r : known->regions)
    {
        if (seconds <= r.startSeconds() || seconds >= r.endSeconds())
            continue;
        // Straight lines between the matches; before the first and after the last, their own lateness.
        const auto lateAt = [&] (double lead)
        {
            const match::Point* before = nullptr;
            const match::Point* after = nullptr;
            for (const auto& p : shown)
                if (p.at.dbl > r.startSeconds() && p.at.dbl < r.endSeconds())
                {
                    if (p.at.lead <= lead)
                        before = &p.at;
                    else if (after == nullptr)
                        after = &p.at;
                }
            if (before == nullptr || after == nullptr)
                return before != nullptr ? before->late() : after != nullptr ? after->late() : 0.0;
            return before->late() + (after->late() - before->late()) * (lead - before->lead) / (after->lead - before->lead);
        };
        auto low = seconds - 1.0, high = seconds + 1.0;
        for (int i = 0; i < 40; ++i)
        {
            const auto middle = 0.5 * (low + high);
            (middle + down * lateAt (middle) < seconds ? low : high) = middle;
        }
        const auto lead = 0.5 * (low + high);
        const match::Point at { lead, lead + lateAt (lead) };
        if (std::min (at.lead, at.dbl) > r.startSeconds() && std::max (at.lead, at.dbl) < r.endSeconds())
            return at;
    }
    return {};
}

learn::Edits SpinelController::withAdded (match::Point at) const
{
    auto edits = known->edits;
    edits.points.push_back ({ at.lead, at.dbl });
    return edits;
}

SpinelController::Move SpinelController::withMoved (const ShownPoint& from, match::Point to) const
{
    auto edits = beforePreview ? *beforePreview : known->edits;
    const auto side = std::abs (to.dbl - from.at.dbl) >= std::abs (to.lead - from.at.lead) ? &match::Point::dbl : &match::Point::lead;
    const auto other = side == &match::Point::dbl ? &match::Point::lead : &match::Point::dbl;
    for (const auto& r : known->regions)
    {
        auto points = learn::pointsWithEdits (r, edits);
        for (auto& p : points)
            p = { p.lead + r.startSeconds(), p.dbl + r.startSeconds(), p.doubt };
        const auto it = std::find_if (points.begin(), points.end(), [&from] (const auto& p) { return same (p, from.at); });
        if (it == points.end())
            continue;

        // Only this side moves. Where it stands now is always allowed, also beyond a Range made narrower since.
        const auto stands = from.at.*side;
        const auto range = std::max (std::abs (from.at.late()), params::rangeSeconds[static_cast<std::size_t> (juce::roundToInt (processor.getState().getRawParameterValue (params::range)->load()))]);
        const auto before = it == points.begin() ? r.startSeconds() : (*std::prev (it)).*side, after = std::next (it) == points.end() ? r.endSeconds() : (*std::next (it)).*side;
        const auto low = std::min (stands, std::max (before + leastApart, from.at.*other - range));
        const auto high = std::max (stands, std::min (after - leastApart, from.at.*other + range));
        auto at = from.at;
        at.*side = std::clamp (to.*side, low, high);
        std::erase_if (edits.points, [&from] (const auto& p) { return same (p, from.at); });
        edits.points.push_back ({ at.lead, at.dbl });
        return { std::move (edits), at };
    }
    // Learned again or replaced since: there is nothing left to move.
    return { std::move (edits), from.at };
}

learn::Edits SpinelController::withLeftAlone (double from, double to) const
{
    // Sections that touch become one.
    auto edits = known->edits;
    edit::Protected section { std::max (0.0, std::min (from, to)), std::max (0.0, std::max (from, to)) };
    std::erase_if (edits.leftAlone, [&section] (const auto& p)
    {
        const auto touches = p.to >= section.from && p.from <= section.to;
        if (touches)
            section = { std::min (section.from, p.from), std::max (section.to, p.to) };
        return touches;
    });
    edits.leftAlone.push_back (section);
    return edits;
}

learn::Edits SpinelController::withoutLeftAlone (int index) const
{
    auto edits = known->edits;
    if (index >= 0 && index < static_cast<int> (edits.leftAlone.size()))
        edits.leftAlone.erase (edits.leftAlone.begin() + index);
    return edits;
}

} // namespace spinel::ui
