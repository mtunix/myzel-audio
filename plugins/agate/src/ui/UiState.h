#pragma once

#include "common/plugin/UiState.h"
#include "dsp/build/Quick.h"
#include "dsp/engine/Instrument.h"

namespace agate::ui::uistate
{

// Agate's own keys inside the session's UI child (Presets::getUiState()), next to the shared ones (preset, A/B).
// The session's keys are the editor's truth while it runs; the ones marked "document" are also the instrument's
// `ui` object (src/formats/NOTES.md, UI state): written into the file at Save (storeInto), read when a document opens
// (readFrom). Frozen from 1.0: never rename them or change their types (src/ui/DESIGN.md, UI state keys).
using namespace myzel::plugin::uistate;

inline const juce::Identifier displayView    { "displayView" };     // document: "quick", "map", "wave", "mod"
inline const juce::Identifier scope          { "scope" };           // document: "instrument", "group", "zone"
inline const juce::Identifier selectedGroups { "selectedGroups" };  // document: group IDs, space-separated, the focus first
inline const juce::Identifier selectedZones  { "selectedZones" };   // document: zone IDs, space-separated, the focus first
inline const juce::Identifier sidebarMode    { "sidebarMode" };     // document: "groups", "browser"
inline const juce::Identifier sidebarOpen    { "sidebarOpen" };     // document: bool, default true
inline const juce::Identifier sidebarWidth   { "sidebarWidth" };    // session: int px, Groups' width, 240 … 480, default 280
inline const juce::Identifier mapKeyLo       { "mapKeyLo" };        // document: int 0 … 127, default 24
inline const juce::Identifier mapKeyHi       { "mapKeyHi" };        // document: int 0 … 127, default 107
inline const juce::Identifier mapVelocityZoom { "mapVelocityZoom" }; // document: float 1 … 8, default 1
inline const juce::Identifier waveZone       { "waveZone" };        // document: zone ID
inline const juce::Identifier waveStart      { "waveStart" };       // document: int64 frames, the visible range
inline const juce::Identifier waveEnd        { "waveEnd" };         // document: int64 frames; 0 the whole zone
inline const juce::Identifier modSlot        { "modSlot" };         // document: matrix slot ID
inline const juce::Identifier quickZoom      { "quickZoom" };       // session: string, the Quick view's own
inline const juce::Identifier snap           { "snap" };            // session: bool, default true
inline const juce::Identifier advancedOpen   { "advancedOpen" };    // session: bool, default false

inline constexpr int defaultSidebarWidth = 280, browserSidebarWidth = 360;
inline constexpr int minSidebarWidth = 240, maxSidebarWidth = 480;
inline constexpr int defaultMapKeyLo = 24, defaultMapKeyHi = 107;     // C0 – B6, the zoom menu's entry

inline juce::String toString (engine::UiView v)
{
    switch (v)
    {
        case engine::UiView::quick: return "quick";
        case engine::UiView::wave:  return "wave";
        case engine::UiView::mod:   return "mod";
        case engine::UiView::map:   break;
    }
    return "map";
}

inline engine::UiView viewFromString (const juce::String& s, engine::UiView fallback)
{
    if (s == "quick") return engine::UiView::quick;
    if (s == "map")   return engine::UiView::map;
    if (s == "wave")  return engine::UiView::wave;
    if (s == "mod")   return engine::UiView::mod;
    return fallback;
}

inline juce::String toString (engine::UiScope s)
{
    return s == engine::UiScope::group ? "group" : s == engine::UiScope::zone ? "zone" : "instrument";
}

inline engine::UiScope scopeFromString (const juce::String& s)
{
    return s == "group" ? engine::UiScope::group : s == "zone" ? engine::UiScope::zone : engine::UiScope::instrument;
}

inline juce::String joinIds (const std::vector<juce::String>& ids)
{
    juce::StringArray a;
    for (const auto& id : ids)
        a.add (id);
    return a.joinIntoString (" ");
}

inline std::vector<juce::String> splitIds (const juce::String& text)
{
    std::vector<juce::String> ids;
    for (const auto& token : juce::StringArray::fromTokens (text, " ", {}))
        if (token.isNotEmpty())
            ids.push_back (token);
    return ids;
}

/** Writes into the document's `ui` the keys the session holds; a key the session lacks leaves the field as it was. */
inline void storeInto (engine::InstrumentUi& ui, const juce::ValueTree& tree)
{
    if (! tree.isValid())
        return;

    if (tree.hasProperty (displayView))
        ui.view = viewFromString (tree[displayView].toString(), ui.view);
    if (tree.hasProperty (scope))
        ui.scope = scopeFromString (tree[scope].toString());
    if (tree.hasProperty (selectedGroups))
        ui.selectedGroups = splitIds (tree[selectedGroups].toString());
    if (tree.hasProperty (selectedZones))
        ui.selectedZones = splitIds (tree[selectedZones].toString());
    if (tree.hasProperty (scope) || tree.hasProperty (selectedGroups) || tree.hasProperty (selectedZones))
    {
        const auto& ids = ui.scope == engine::UiScope::zone ? ui.selectedZones : ui.selectedGroups;
        ui.scopeId = ui.scope == engine::UiScope::instrument || ids.empty() ? juce::String() : ids.front();
    }
    if (tree.hasProperty (sidebarMode))
        ui.sidebar = tree[sidebarMode].toString() == "browser" ? engine::SidebarMode::browser : engine::SidebarMode::groups;
    if (tree.hasProperty (sidebarOpen))
        ui.sidebarOpen = (bool) tree[sidebarOpen];
    if (tree.hasProperty (mapKeyLo))
        ui.mapKeyLo = juce::jlimit (0, 127, (int) tree[mapKeyLo]);
    if (tree.hasProperty (mapKeyHi))
        ui.mapKeyHi = juce::jlimit (0, 127, (int) tree[mapKeyHi]);
    if (tree.hasProperty (mapVelocityZoom))
        ui.mapVelocityZoom = juce::jlimit (1.0f, 8.0f, (float) tree[mapVelocityZoom]);
    if (tree.hasProperty (waveZone))
        ui.waveZoneId = tree[waveZone].toString();
    if (tree.hasProperty (waveStart))
        ui.waveStart = std::max<std::int64_t> (0, (juce::int64) tree[waveStart]);
    if (tree.hasProperty (waveEnd))
        ui.waveEnd = std::max<std::int64_t> (0, (juce::int64) tree[waveEnd]);
    if (tree.hasProperty (modSlot))
        ui.modSlotId = tree[modSlot].toString();
}

/** The document's `ui` as the session's keys (a document that opens brings its view, scope and selection). */
inline void readFrom (const engine::InstrumentUi& ui, juce::ValueTree& tree)
{
    if (! tree.isValid())
        return;

    tree.setProperty (displayView, toString (ui.view), nullptr);
    tree.setProperty (scope, toString (ui.scope), nullptr);
    tree.setProperty (selectedGroups, joinIds (ui.selectedGroups), nullptr);
    tree.setProperty (selectedZones, joinIds (ui.selectedZones), nullptr);
    tree.setProperty (sidebarMode, ui.sidebar == engine::SidebarMode::browser ? "browser" : "groups", nullptr);
    tree.setProperty (sidebarOpen, ui.sidebarOpen, nullptr);
    tree.setProperty (mapKeyLo, ui.mapKeyLo, nullptr);
    tree.setProperty (mapKeyHi, ui.mapKeyHi, nullptr);
    tree.setProperty (mapVelocityZoom, ui.mapVelocityZoom, nullptr);
    tree.setProperty (waveZone, ui.waveZoneId, nullptr);
    tree.setProperty (waveStart, (juce::int64) ui.waveStart, nullptr);
    tree.setProperty (waveEnd, (juce::int64) ui.waveEnd, nullptr);
    tree.setProperty (modSlot, ui.modSlotId, nullptr);
}

/** The ui a file opens with: an Agate document's own; an import has no view of its own, so one sound opens in Quick
    (PLAN.md, Two depths). Any thread. */
inline engine::InstrumentUi openingUi (const engine::Instrument& instrument, const juce::File& file)
{
    auto ui = instrument.ui;
    if (! file.hasFileExtension ("agate;agatepack"))
        if (const auto q = build::quickView (instrument); q.has_value() && q->sampleId.isNotEmpty())
            ui.view = engine::UiView::quick;
    return ui;
}

} // namespace agate::ui::uistate
