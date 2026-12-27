#include "ui/views/map/MapView.h"

#include "common/ui/workbench/EditorShell.h"
#include "plugin/InstrumentBuilder.h"
#include "ui/AgateController.h"
#include "ui/FileDrag.h"
#include "ui/Help.h"
#include "ui/Theme.h"
#include "ui/UiState.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include <algorithm>
#include <limits>

namespace agate::ui
{

static const HelpTable mapHelp { "map", {
    { "mapMap", "Key map", "Zones over keys and velocities: click one to select it, drag across the empty map to select several, drop files to map them." },
    { "mapZone", "Zone", "Drag an edge to change its keys or velocities, drag inside to move it; Alt-drag copies, double-click plays it." },
    { "mapDropChromatic", "Chromatic", "One key per file from C1 in name order, with the loops the file headers carry." },
    { "mapDropOptimized", "Optimized", "Finds each file's pitch, layers the files by loudness, loops what sustains and crops the silence." },
    { "mapDropVelocityStack", "Velocity stack", "Every file on one key, split into velocity layers by loudness." },
    { "mapDropSlice", "Slice", "One file cut at its transients, one slice per key." },
    { "mapDropZonePerNote", "Zone per note", "One long file split at its notes, each zone on its own pitch." },
    { "mapDropCancel", "Cancel the drop", "Stops the drop's analysis; nothing is added to the instrument." },
} };

namespace
{
    namespace wb = myzel::workbench;

    juce::String noteName (int key)
    {
        return juce::MidiMessage::getMidiNoteName (juce::jlimit (0, 127, key), true, true, 3);
    }

    juce::String dash() { return juce::String::fromUTF8 ("\xe2\x80\x93"); }
    juce::String dot() { return juce::String::fromUTF8 (" \xc2\xb7 "); }

    juce::String keysText (int lo, int hi)
    {
        return lo == hi ? noteName (lo) : noteName (lo) + dash() + noteName (hi);
    }

    juce::String velocitiesText (int lo, int hi)
    {
        return lo == hi ? juce::String (lo) : juce::String (lo) + dash() + juce::String (hi);
    }

    juce::String zoneName (const engine::Instrument& instrument, const engine::Zone& z)
    {
        if (z.name.isNotEmpty())
            return z.name;
        if (const auto* s = instrument.findSample (z.sampleId))
            return s->name.isNotEmpty() ? s->name : juce::File (s->absolutePath).getFileName();
        return "Zone";
    }

    bool isLight() { return wb::theme::currentName() == wb::ThemeName::light; }


    bool holds (const std::vector<juce::String>& ids, const juce::String& id)
    {
        return std::find (ids.begin(), ids.end(), id) != ids.end();
    }

    constexpr float edgeGrab = 4.0f, dragStart = 3.0f, snapReach = 6.0f;
    constexpr double nudgeBurstMs = 400.0, auditionMs = 450.0;
}

//==============================================================================
MapView::MapView (EditorModel& m) : View (m)
{
    setOpaque (true);
    setTitle ("Map");
    setDescription (helpFor ("mapMap").text);
    setWantsKeyboardFocus (true);
    setMouseClickGrabsKeyboardFocus (false);   // the kit's rule: a click never takes focus

    addChildComponent (overlay);
    addChildComponent (progress);
    updateGeometry();
    rebuildBoxes();
}

MapView::~MapView()
{
    pointerUp();
    endNudge();
    if (auditionKey >= 0)
        model.playKey (auditionKey, 0.0f, false);
}

//==============================================================================
juce::Range<int> MapView::keyboardKeys() const
{
    const auto lo = (int) model.uiValue (uistate::mapKeyLo, uistate::defaultMapKeyLo);
    const auto hi = (int) model.uiValue (uistate::mapKeyHi, uistate::defaultMapKeyHi);
    return { juce::jlimit (0, 127, lo), juce::jlimit (0, 127, std::max (lo, hi)) + 1 };
}

juce::String MapView::zoomText() const
{
    auto text = noteName (geo.lo) + juce::String::fromUTF8 (" \xe2\x80\x93 ") + noteName (geo.hi);
    if (velocityZoom > 1.0f)
        text << dot() << "vel " << juce::String::fromUTF8 ("\xc3\x97") << juce::roundToInt (velocityZoom);
    return text;
}

juce::PopupMenu MapView::zoomMenu()
{
    juce::PopupMenu menu;
    const auto keysItem = [&] (int id, const juce::String& text, int lo, int hi)
    {
        menu.addItem (id, text, true, geo.lo == lo && geo.hi == hi);
    };
    keysItem (1, "All keys (C-2 " + dash() + " G8)", 0, 127);
    menu.addItem (2, "Fit the zones");
    keysItem (3, "C0 " + dash() + " B6", 24, 107);
    keysItem (4, "C1 " + dash() + " B6", 36, 107);
    keysItem (5, "C1 " + dash() + " B4", 36, 83);
    keysItem (6, "C2 " + dash() + " B5", 48, 95);
    menu.addSeparator();
    for (int i = 0; i < 4; ++i)
    {
        const auto z = (float) (1 << i);
        menu.addItem (11 + i, "Velocity " + juce::String::fromUTF8 ("\xc3\x97") + juce::String (1 << i), true,
                      juce::approximatelyEqual (velocityZoom, z));
    }
    return menu;
}

void MapView::zoomChosen (int itemId)
{
    switch (itemId)
    {
        case 1: setKeys (0, 127); break;
        case 2:
        {
            auto lo = 127, hi = 0;
            for (const auto& g : model.instrument().groups)
                for (const auto& z : g.zones)
                {
                    lo = std::min (lo, z.keyLo);
                    hi = std::max (hi, z.keyHi);
                }
            if (hi < lo)
                return;
            const auto keys = MapGeometry::wholeOctaves ({ lo, hi + 1 });
            // Two octaves at least, so one zone does not fill the map with a few keys.
            setKeys (keys.getStart(), std::max (keys.getEnd() - 1, std::min (127, keys.getStart() + 23)));
            break;
        }
        case 3: setKeys (24, 107); break;
        case 4: setKeys (36, 107); break;
        case 5: setKeys (36, 83); break;
        case 6: setKeys (48, 95); break;
        case 11: case 12: case 13: case 14: setVelocityZoom ((float) (1 << (itemId - 11))); break;
        default: break;
    }
}

juce::String MapView::modeSummary() const
{
    if (! drag.started || (drag.kind != DragKind::edge && drag.kind != DragKind::move && drag.kind != DragKind::copy))
        return {};
    const auto* z = model.findZone (drag.kind == DragKind::copy && ! drag.copies.empty() ? drag.copies.front().id : drag.zone).second;
    if (z == nullptr)
        return {};
    return "root " + noteName (z->rootKey) + dot() + "keys " + keysText (z->keyLo, z->keyHi) + dot() + "vel " + velocitiesText (z->velLo, z->velHi);
}

//==============================================================================
void MapView::setKeys (int lo, int hi)
{
    const auto keys = MapGeometry::wholeOctaves ({ lo, hi + 1 });
    model.setUiValue (uistate::mapKeyLo, keys.getStart());
    model.setUiValue (uistate::mapKeyHi, keys.getEnd() - 1);
    updateGeometry();
    rebuildBoxes();
    repaintAll();
}

void MapView::setVelocityZoom (float z)
{
    z = juce::jlimit (1.0f, 8.0f, z);
    const auto centre = velocityTop - 127.0f / velocityZoom * 0.5f;
    velocityTop = centre + 127.0f / z * 0.5f;
    model.setUiValue (uistate::mapVelocityZoom, z);
    updateGeometry();
    rebuildBoxes();
    repaintAll();
}

void MapView::scrollKeys (int octaves)
{
    const auto span = geo.hi - geo.lo;
    auto lo = juce::jlimit (0, std::max (0, 120 - (span + 1 - 12)), geo.lo + 12 * octaves);
    lo -= lo % 12;
    setKeys (lo, std::min (127, lo + span));
}

void MapView::zoomKeys (int octaves, float aroundX)
{
    const auto current = (geo.hi - geo.lo + 1 + 11) / 12;
    const auto next = juce::jlimit (1, 11, current + octaves);
    if (next == current)
        return;

    // The octave under the pointer stays where it is, as near as whole octaves allow.
    const auto fraction = juce::jlimit (0.0f, 1.0f, (aroundX - geo.plot.getX()) / std::max (1.0f, geo.plot.getWidth()));
    const auto key = geo.keyAt (aroundX);
    auto lo = (int) std::lround (((float) key - fraction * (float) (next * 12)) / 12.0f) * 12;
    lo = juce::jlimit (0, std::max (0, 128 - next * 12), lo);
    lo -= lo % 12;
    setKeys (lo, std::min (127, lo + next * 12 - 1));
}

void MapView::updateGeometry()
{
    const auto keys = MapGeometry::wholeOctaves (keyboardKeys());
    velocityZoom = juce::jlimit (1.0f, 8.0f, (float) model.uiValue (uistate::mapVelocityZoom, 1.0f));

    geo.lo = keys.getStart();
    geo.hi = keys.getEnd() - 1;
    geo.plot = getLocalBounds().toFloat().withTrimmedLeft ((float) axisWidth).withTrimmedTop (8.0f).withTrimmedBottom (6.0f);
    geo.velSpan = 127.0f / velocityZoom;
    velocityTop = juce::jlimit (geo.velSpan, 127.0f, velocityTop);
    geo.velTop = velocityTop;
}

void MapView::rebuildBoxes()
{
    const auto& instrument = model.instrument();
    const auto& selection = model.selectedZones();
    revisionSeen = model.instrumentRevision();

    boxes.clear();
    for (size_t gi = 0; gi < instrument.groups.size(); ++gi)
    {
        const auto& g = instrument.groups[gi];
        for (const auto& z : g.zones)
            boxes.push_back ({ z.id, z.handle, (int) gi, g.tint, z.rootKey, z.keyLo, z.keyHi, z.velLo, geo.zoneRect (z),
                               holds (selection, z.id), z.missing, {} });
    }
    // Wide zones under narrow ones: the washes let the layers show, and no small zone hides under a big one.
    std::stable_sort (boxes.begin(), boxes.end(), [] (const ZoneBox& a, const ZoneBox& b)
                      { return a.rect.getWidth() * a.rect.getHeight() > b.rect.getWidth() * b.rect.getHeight(); });
    placeLabels();
    lit.assign (boxes.size(), 0);
    updateLit (false);
    hovered = -2;
}

void MapView::placeLabels()
{
    // Each zone's group number on a chip at a corner of its visible part that no zone above covers; a group whose
    // zones are all covered still shows its number once, on its largest visible zone (Settled 33: never colour alone).
    const auto plot = geo.plot;
    constexpr float cell = 32.0f;
    const auto cols = std::max (1, (int) std::ceil (plot.getWidth() / cell));
    const auto rows = std::max (1, (int) std::ceil (plot.getHeight() / cell));
    std::vector<std::vector<int>> grid ((size_t) (cols * rows));
    const auto forCells = [&] (juce::Rectangle<float> r, auto&& fn)
    {
        const auto c0 = juce::jlimit (0, cols - 1, (int) ((r.getX() - plot.getX()) / cell));
        const auto c1 = juce::jlimit (0, cols - 1, (int) ((r.getRight() - plot.getX()) / cell));
        const auto r0 = juce::jlimit (0, rows - 1, (int) ((r.getY() - plot.getY()) / cell));
        const auto r1 = juce::jlimit (0, rows - 1, (int) ((r.getBottom() - plot.getY()) / cell));
        for (int y = r0; y <= r1; ++y)
            for (int x = c0; x <= c1; ++x)
                if (fn (grid[(size_t) (y * cols + x)]))
                    return true;
        return false;
    };
    for (size_t i = 0; i < boxes.size(); ++i)
        if (const auto v = boxes[i].rect.getIntersection (plot); ! v.isEmpty())
            forCells (v, [i] (std::vector<int>& c) { c.push_back ((int) i); return false; });

    const auto font = fonts->mono (type::axis);
    std::vector<juce::Rectangle<float>> placed;
    // A running drop's strip sits over the map's top right: the numbers go where it does not.
    labelsAvoidProgress = progress.isVisible();
    if (labelsAvoidProgress)
        placed.push_back (progress.getBounds().toFloat().expanded (2.0f));
    const auto clashes = [&placed] (juce::Rectangle<float> r)
    {
        return std::any_of (placed.begin(), placed.end(), [r] (const auto& p) { return p.intersects (r.expanded (1.0f)); });
    };
    const auto covered = [&] (juce::Rectangle<float> r, size_t i)
    {
        return forCells (r, [&] (const std::vector<int>& c)
                         { return std::any_of (c.begin(), c.end(), [&] (int j) { return j > (int) i && boxes[(size_t) j].rect.intersects (r); }); });
    };
    const auto chipFor = [&] (size_t i)
    {
        const auto w = std::ceil (wb::textWidth (font, juce::String (boxes[i].group + 1))) + 6.0f;
        return juce::Rectangle<float> (w, 13.0f);
    };
    const auto corners = [] (juce::Rectangle<float> v, juce::Rectangle<float> chip)
    {
        const auto in = v.reduced (2.0f);
        return std::array<juce::Rectangle<float>, 4> { chip.withPosition (in.getTopLeft()),
                                                        chip.withPosition (in.getRight() - chip.getWidth(), in.getY()),
                                                        chip.withPosition (in.getX(), in.getBottom() - chip.getHeight()),
                                                        chip.withPosition (in.getRight() - chip.getWidth(), in.getBottom() - chip.getHeight()) };
    };

    int groupCount = 0;
    for (const auto& b : boxes)
        groupCount = std::max (groupCount, b.group + 1);
    std::vector<char> labelled ((size_t) groupCount, 0);
    std::vector<std::vector<juce::Rectangle<float>>> byGroup ((size_t) groupCount);

    for (size_t i = 0; i < boxes.size(); ++i)
    {
        const auto v = boxes[i].rect.getIntersection (plot);
        const auto chip = chipFor (i);
        if (v.getWidth() < chip.getWidth() + 4.0f || v.getHeight() < chip.getHeight() + 4.0f)
            continue;
        // One number every few zones of a group is enough to name them: none within 160 px of another of its own.
        const auto& own = byGroup[(size_t) boxes[i].group];
        const auto nearSame = [&own] (juce::Rectangle<float> c)
        {
            return std::any_of (own.begin(), own.end(), [c] (const auto& o)
                                { return std::abs (o.getY() - c.getY()) < 160.0f && std::abs (o.getX() - c.getX()) < 160.0f; });
        };
        for (const auto& c : corners (v, chip))
            if (! covered (c, i) && ! clashes (c) && ! nearSame (c))
            {
                boxes[i].label = c;
                placed.push_back (c);
                labelled[(size_t) boxes[i].group] = 1;
                byGroup[(size_t) boxes[i].group].push_back (c);
                break;
            }
    }

    for (int gi = 0; gi < groupCount; ++gi)
    {
        if (labelled[(size_t) gi] != 0)
            continue;
        auto best = -1;
        auto bestArea = 0.0f;
        for (size_t i = 0; i < boxes.size(); ++i)
            if (boxes[i].group == gi)
                if (const auto v = boxes[i].rect.getIntersection (plot); v.getWidth() * v.getHeight() > bestArea)
                {
                    best = (int) i;
                    bestArea = v.getWidth() * v.getHeight();
                }
        if (best < 0)
            continue;
        const auto v = boxes[(size_t) best].rect.getIntersection (plot);
        const auto chip = chipFor ((size_t) best);
        if (v.getWidth() < chip.getWidth() + 4.0f || v.getHeight() < chip.getHeight() + 4.0f)
            continue;
        // Under the zones above: down its left edge, then along its top, to the first place no other number takes.
        for (auto y = v.getY() + 2.0f; y + chip.getHeight() <= v.getBottom() - 2.0f && boxes[(size_t) best].label.isEmpty(); y += chip.getHeight() + 2.0f)
            for (auto x = v.getX() + 2.0f; x + chip.getWidth() <= v.getRight() - 2.0f; x += chip.getWidth() + 2.0f)
                if (const auto c = chip.withPosition (x, y); ! clashes (c))
                {
                    boxes[(size_t) best].label = c;
                    placed.push_back (c);
                    break;
                }
    }
}

void MapView::paintLabel (juce::Graphics& g, const ZoneBox& box) const
{
    if (box.label.isEmpty())
        return;
    const auto& t = theme::current();
    // A chip of the group's fill with navy text: it reads on any wash or lit zone under it (common/DESIGN.md, Lane palette).
    g.setColour (theme::groupTint (t, box.tint).fill);
    g.fillRoundedRectangle (box.label, 3.0f);
    g.setColour (t.onAccent);
    g.setFont (fonts->mono (type::axis));
    g.drawText (juce::String (box.group + 1), box.label, juce::Justification::centred, false);
}

void MapView::repaintAll()
{
    ++fullRepaintCount;
    repaint();
}

void MapView::askRepaint (juce::Rectangle<float> r)
{
    const auto area = r.expanded (3.0f).getSmallestIntegerContainer().getIntersection (getLocalBounds());
    if (area.isEmpty())
        return;
    frameRects.push_back (area);
    repaint (area);
}

void MapView::updateLit (bool repaintChanges)
{
    playing.clear();
    for (const auto& v : model.telemetry().voices)
        playing.push_back (v.zone);
    std::sort (playing.begin(), playing.end());

    for (size_t i = 0; i < boxes.size(); ++i)
    {
        const auto on = (char) (std::binary_search (playing.begin(), playing.end(), boxes[i].handle) ? 1 : 0);
        if (on == lit[i])
            continue;
        lit[i] = on;
        if (repaintChanges && boxes[i].rect.intersects (geo.plot))
            askRepaint (boxes[i].rect);
    }
}

std::vector<juce::String> MapView::litZones() const
{
    std::vector<juce::String> ids;
    for (size_t i = 0; i < boxes.size(); ++i)
        if (lit[i] != 0)
            ids.push_back (boxes[i].id);
    return ids;
}

//==============================================================================
void MapView::frame (double)
{
    frameRects.clear();
    if (model.instrumentRevision() != revisionSeen)
    {
        rebuildBoxes();
        repaintAll();
    }
    else
        updateLit (true);

    progress.update();
    if (progress.isVisible() != labelsAvoidProgress)
    {
        placeLabels();
        repaintAll();
    }
    selectDropped();
}

void MapView::modelChanged (unsigned changes)
{
    if ((changes & (EditorModel::instrumentChanged | EditorModel::selectionChanged | EditorModel::uiStateChanged
                    | EditorModel::loadChanged)) == 0)
        return;
    if ((changes & EditorModel::loadChanged) != 0 && model.isLoading())
        pointerUp();
    updateGeometry();
    rebuildBoxes();
    repaintAll();
}

void MapView::resized()
{
    updateGeometry();
    rebuildBoxes();
    overlay.setBounds (getLocalBounds());
    progress.setBounds (juce::Rectangle<int> (DropProgress::width, DropProgress::height)
                            .withPosition (getWidth() - DropProgress::width - 12, 14)
                            .constrainedWithin (getLocalBounds()));
}

void MapView::visibilityChanged()
{
    if (! isVisible())
    {
        pointerUp();
        endNudge();
        endDrop();
    }
}

void MapView::focusGained (FocusChangeType cause)
{
    keyboardFocus = cause == focusChangedByTabKey || cause == focusChangedDirectly;
    wb::reportHelp (*this, helpFor ("mapZone"), true, true);
    repaintAll();
}

void MapView::focusLost (FocusChangeType)
{
    keyboardFocus = false;
    endNudge();
    wb::reportHelp (*this, helpFor ("mapZone"), false, true);
    repaintAll();
}

//==============================================================================
void MapView::paint (juce::Graphics& g)
{
    const auto& t = theme::current();
    const auto scale = std::max (0.25f, g.getInternalContext().getPhysicalPixelScaleFactor());
    const auto key = juce::String (getWidth()) + "x" + juce::String (getHeight()) + "@" + juce::String (scale) + "/"
                     + juce::String ((int) theme::currentName()) + "/" + juce::String ((juce::int64) revisionSeen) + "/"
                     + juce::String (geo.lo) + "-" + juce::String (geo.hi) + "/" + juce::String (geo.velTop) + "/"
                     + juce::String (geo.velSpan);
    base.draw (g, key, getLocalBounds(), scale, [this] (juce::Graphics& ig) { renderBase (ig); });

    {
        juce::Graphics::ScopedSaveState state (g);
        // Inside the lit zones the stack is drawn again in its order, so a narrower zone stays over a lit wide one.
        juce::RectangleList<int> litArea;
        for (size_t i = 0; i < boxes.size(); ++i)
            if (lit[i] != 0)
                litArea.add (boxes[i].rect.getSmallestIntegerContainer());
        if (! litArea.isEmpty())
        {
            g.reduceClipRegion (geo.plot.getSmallestIntegerContainer());
            g.reduceClipRegion (litArea);
            for (size_t i = 0; i < boxes.size(); ++i)
                if (litArea.intersectsRectangle (boxes[i].rect.getSmallestIntegerContainer()))
                    paintZone (g, boxes[i], lit[i] != 0);
            // Every zone's edge stays over the fills, so a lit zone hides no other zone's bounds.
            for (size_t i = 0; i < boxes.size(); ++i)
                if (litArea.intersectsRectangle (boxes[i].rect.getSmallestIntegerContainer()))
                {
                    g.setColour (theme::groupTint (theme::current(), boxes[i].tint).text);
                    g.drawRect (boxes[i].rect.reduced (0.5f), lit[i] != 0 ? 2.0f : 1.0f);
                }
            for (const auto& box : boxes)
                paintLabel (g, box);
        }
    }

    paintSelection (g);

    if (drag.kind == DragKind::band && drag.started)
    {
        g.setColour (t.accentFill.withAlpha (0.12f));
        g.fillRect (drag.band);
        g.setColour (t.accentText);
        g.drawRect (drag.band, 1.0f);
    }

    if (keyboardFocus && hasKeyboardFocus (false))
    {
        const auto* z = model.focusZone();
        const auto area = z != nullptr ? geo.zoneRect (*z).expanded (4.0f).getIntersection (geo.plot.expanded (2.0f))
                                       : geo.plot.reduced (2.0f);
        wb::draw::focusRing (g, *this, area, 3.0f);
    }
}

void MapView::renderBase (juce::Graphics& g)
{
    const auto& t = theme::current();
    g.fillAll (t.canvas);

    const auto plot = geo.plot;
    {
        juce::Graphics::ScopedSaveState state (g);
        g.reduceClipRegion (plot.getSmallestIntegerContainer());

        // The black keys' columns a shade darker, as on a piano roll; the octaves' C lines in the grid.
        g.setColour (juce::Colours::black.withAlpha (isLight() ? 0.035f : 0.16f));
        for (int k = geo.lo; k <= geo.hi; ++k)
            if (KeyboardStrip::Geometry::isBlack (k))
            {
                const auto c = geo.column (k);
                g.fillRect (juce::Rectangle<float> (c.getStart(), plot.getY(), c.getLength(), plot.getHeight()));
            }

        g.setColour (t.grid);
        for (int k = geo.lo; k <= geo.hi; ++k)
            if (k % 12 == 0)
                g.fillRect (juce::Rectangle<float> (geo.column (k).getStart(), plot.getY(), 1.0f, plot.getHeight()));
        for (const auto v : { 32, 64, 96 })
            g.fillRect (juce::Rectangle<float> (plot.getX(), geo.rowTop ((float) v) + geo.rowHeight() * 0.5f, plot.getWidth(), 1.0f));

        for (const auto& box : boxes)
            if (box.rect.intersects (plot))
                paintZone (g, box, false);
        for (const auto& box : boxes)
            paintLabel (g, box);

        if (boxes.empty())
        {
            g.setColour (t.secondary);
            g.setFont (fonts->sans (type::button));
            g.drawFittedText ("Drop samples or a folder here, or send files from the Browser.", plot.reduced (24.0f).toNearestInt(),
                              juce::Justification::centred, 2);
        }
    }

    // The velocity axis, its labels on the rows they name.
    g.setFont (fonts->mono (type::axis));
    g.setColour (t.secondary);
    for (const auto v : { 127, 96, 64, 32, 1 })
    {
        const auto y = geo.rowTop ((float) v) + geo.rowHeight() * 0.5f;
        if (y < plot.getY() - 1.0f || y > plot.getBottom() + 1.0f)
            continue;
        const auto top = juce::jlimit (plot.getY() - 4.0f, plot.getBottom() - 8.0f, y - 6.0f);
        g.drawText (juce::String (v), juce::Rectangle<float> (0.0f, top, (float) axisWidth - 8.0f, 12.0f),
                    juce::Justification::centredRight, false);
    }
}

void MapView::paintZone (juce::Graphics& g, const ZoneBox& box, bool isLit)
{
    const auto& t = theme::current();
    const auto& tint = theme::groupTint (t, box.tint);
    const auto r = box.rect.reduced (0.5f);

    g.setColour (tint.fill.withAlpha (isLit ? litAlpha (isLight()) : washAlpha (isLight())));
    g.fillRect (r);

    if (box.missing)
    {
        // A missing sample (PLAN.md, Formats: silent and marked): hatched, with a dashed edge, never in caution.
        juce::Graphics::ScopedSaveState state (g);
        g.reduceClipRegion (r.getSmallestIntegerContainer());
        g.setColour (t.secondary.withAlpha (0.45f));
        for (auto x = r.getX() - r.getHeight(); x < r.getRight(); x += 7.0f)
            g.drawLine (x, r.getBottom(), x + r.getHeight(), r.getY(), 1.0f);
        g.setColour (tint.text);
        const float dashes[] { 4.0f, 3.0f };
        for (const auto& line : { juce::Line<float> (r.getTopLeft(), r.getTopRight()), juce::Line<float> (r.getTopRight(), r.getBottomRight()),
                                  juce::Line<float> (r.getBottomRight(), r.getBottomLeft()), juce::Line<float> (r.getBottomLeft(), r.getTopLeft()) })
            g.drawDashedLine (line, dashes, 2, 1.0f);
    }
    else
    {
        g.setColour (tint.text);
        g.drawRect (r, isLit ? 2.0f : 1.0f);
    }

    // The root key: a tick at the zone's foot, under the root's column.
    if (box.root >= box.keyLo && box.root <= box.keyHi)
    {
        const auto c = geo.column (box.root);
        const auto h = std::min (6.0f, r.getHeight() * 0.4f);
        g.setColour (t.text);
        g.fillRect (juce::Rectangle<float> (c.getStart() + c.getLength() * 0.5f - 1.0f, r.getBottom() - h - 1.0f, 2.0f, h));
    }
}

void MapView::paintSelection (juce::Graphics& g)
{
    const auto& t = theme::current();
    const auto* focus = model.focusZone();
    juce::Graphics::ScopedSaveState state (g);
    g.reduceClipRegion (geo.plot.expanded (2.0f).getSmallestIntegerContainer());

    g.setColour (t.accentText);
    for (const auto& box : boxes)
        if (box.selected)
            g.drawRect (box.rect.expanded (1.0f), 1.5f);

    if (focus == nullptr)
        return;
    const auto r = geo.zoneRect (*focus);
    if (! r.intersects (geo.plot))
        return;

    // A handle on each edge (Halite's: a disc in the ink), the edge it drags.
    for (const auto p : { juce::Point<float> (r.getX(), r.getCentreY()), juce::Point<float> (r.getRight(), r.getCentreY()),
                          juce::Point<float> (r.getCentreX(), r.getY()), juce::Point<float> (r.getCentreX(), r.getBottom()) })
    {
        g.setColour (t.canvas);
        g.fillEllipse (juce::Rectangle<float> (9.0f, 9.0f).withCentre (p));
        g.setColour (t.accentText);
        g.fillEllipse (juce::Rectangle<float> (7.0f, 7.0f).withCentre (p));
    }

    // The chip: the focus zone's root, keys, velocities and name, above it (below where the map's top is near).
    const auto text = zoneLine (*focus);
    const auto font = fonts->mono (type::control);
    const auto w = chips.widthOf (text, font) + 20.0f;
    auto chip = juce::Rectangle<float> (w, 22.0f).withCentre ({ r.getCentreX(), r.getY() - 18.0f });
    if (chip.getY() < geo.plot.getY() + 2.0f)
        chip = chip.withY (r.getBottom() + 7.0f);
    if (chip.getBottom() > geo.plot.getBottom() - 2.0f)
        chip = chip.withY (std::max (geo.plot.getY() + 2.0f, r.getY() + 6.0f));
    chip = chip.withX (juce::jlimit (geo.plot.getX() + 2.0f, std::max (geo.plot.getX() + 2.0f, geo.plot.getRight() - w - 2.0f), chip.getX()));
    g.reduceClipRegion (geo.plot.getSmallestIntegerContainer());
    g.setColour (t.line);
    g.fillRoundedRectangle (chip.expanded (1.0f), 12.0f);
    chips.draw (g, chip, text, t.raised, t.text, font, 11.0f);
}

juce::String MapView::zoneLine (const engine::Zone& z) const
{
    auto text = juce::String (z.missing ? (model.sampleStatus (z.sampleId) == formats::SampleStatus::changed ? "Changed" : "Missing") + dot()
                                        : juce::String()) + noteName (z.rootKey);
    if (std::abs (z.fineTune) >= 0.05f)
    {
        const auto whole = std::abs (z.fineTune - std::round (z.fineTune)) < 0.05f;
        text << " " << wb::withMinus ((z.fineTune > 0.0f ? "+" : "") + (whole ? juce::String (juce::roundToInt (z.fineTune)) : juce::String (z.fineTune, 1))) << " ct";
    }
    return text + dot() + "keys " + keysText (z.keyLo, z.keyHi) + dot() + "vel " + velocitiesText (z.velLo, z.velHi) + dot()
           + zoneName (model.instrument(), z);
}

//==============================================================================
int MapView::boxAt (juce::Point<float> p) const
{
    if (! geo.plot.contains (p))
        return -1;
    // The selection first, so a selected zone under others can still be dragged; then the smallest zone under the
    // pointer, since the washes let every layer show and a wide zone would otherwise cover the narrow ones.
    const auto smallest = [this, p] (bool selectedOnly)
    {
        auto best = -1;
        auto area = std::numeric_limits<float>::max();
        for (size_t i = 0; i < boxes.size(); ++i)
        {
            const auto& b = boxes[i];
            const auto r = selectedOnly ? b.rect.expanded (edgeGrab * 0.5f) : b.rect;
            if ((! selectedOnly || b.selected) && r.contains (p) && b.rect.getWidth() * b.rect.getHeight() <= area)
            {
                area = b.rect.getWidth() * b.rect.getHeight();
                best = (int) i;
            }
        }
        return best;
    };
    const auto selected = smallest (true);
    return selected >= 0 ? selected : smallest (false);
}

mapedit::Edge MapView::edgeAt (const ZoneBox& box, juce::Point<float> p) const
{
    const auto r = box.rect;
    // Within 4 px of an edge, but never more than a third of the zone: a small zone keeps a middle to move it by.
    const auto reachX = std::min (edgeGrab, r.getWidth() / 3.0f);
    const auto reachY = std::min (edgeGrab, r.getHeight() / 3.0f);
    const std::array<float, 4> distance { std::abs (p.x - r.getX()), std::abs (p.x - r.getRight()), std::abs (p.y - r.getY()),
                                          std::abs (p.y - r.getBottom()) };
    const std::array<float, 4> reach { reachX, reachX, reachY, reachY };
    constexpr std::array<mapedit::Edge, 4> edges { mapedit::Edge::left, mapedit::Edge::right, mapedit::Edge::top, mapedit::Edge::bottom };

    auto best = mapedit::Edge::none;
    auto nearest = std::numeric_limits<float>::max();
    for (size_t i = 0; i < edges.size(); ++i)
        if (distance[i] < reach[i] && distance[i] < nearest)
        {
            nearest = distance[i];
            best = edges[i];
        }
    return best;
}

int MapView::snappedVelocityEdge (juce::Point<float> p, bool upper) const
{
    const auto v = geo.velocityAt (p.y);
    if (! (bool) model.uiValue (uistate::snap, true))
        return v;

    // Snap: the edges of the zones not being dragged within 6 px, else the grid of 8.
    auto best = -1;
    auto bestDistance = snapReach;
    for (const auto& g : model.instrument().groups)
        for (const auto& z : g.zones)
        {
            if (holds (drag.ids, z.id))
                continue;
            for (const auto c : upper ? std::array<int, 2> { z.velLo - 1, z.velHi } : std::array<int, 2> { z.velHi + 1, z.velLo })
            {
                if (c < 1 || c > 127)
                    continue;
                const auto y = upper ? geo.rowTop ((float) c) : geo.rowTop ((float) c) + geo.rowHeight();
                if (std::abs (y - p.y) < bestDistance)
                {
                    bestDistance = std::abs (y - p.y);
                    best = c;
                }
            }
        }
    if (best > 0)
        return best;
    return upper ? mapedit::snapUpper (v) : mapedit::snapLower (v);
}

//==============================================================================
void MapView::pointerDown (juce::Point<float> p, juce::ModifierKeys mods)
{
    drag = {};
    drag.from = p;
    if (model.isLoading())
        return;

    const auto i = boxAt (p);
    if (i < 0)
    {
        if (! geo.plot.contains (p))
            return;
        drag.kind = DragKind::band;
        drag.additive = mods.isShiftDown() || mods.isCommandDown();
        drag.initialSelection = model.selectedZones();
        return;
    }

    const auto id = boxes[(size_t) i].id;
    auto selection = model.selectedZones();
    if (mods.isShiftDown() || mods.isCommandDown())
    {
        // Shift or Cmd adds a zone, the new one the focus, or takes it out.
        if (holds (selection, id))
            selection.erase (std::find (selection.begin(), selection.end(), id));
        else
            selection.insert (selection.begin(), id);
        model.selectZones (selection);
        rebuildBoxes();
        repaintAll();
        return;
    }

    if (! holds (selection, id))
        selection = { id };
    else
    {
        selection.erase (std::find (selection.begin(), selection.end(), id));
        selection.insert (selection.begin(), id);
    }
    model.selectZones (selection);
    rebuildBoxes();
    repaintAll();

    const auto* z = model.findZone (id).second;
    if (z == nullptr)
        return;
    drag.zone = id;
    drag.origin = *z;
    drag.edge = mods.isAltDown() ? mapedit::Edge::none : edgeAt (boxes[(size_t) boxAt (p)], p);
    drag.kind = drag.edge != mapedit::Edge::none ? DragKind::edge : mods.isAltDown() ? DragKind::copy : DragKind::move;
}

void MapView::pointerDrag (juce::Point<float> p, juce::ModifierKeys mods)
{
    if (drag.kind == DragKind::none)
        return;

    if (! drag.started)
    {
        if (p.getDistanceFrom (drag.from) < dragStart)
            return;

        if (drag.kind != DragKind::band)
        {
            drag.ids = model.selectedZones();
            const auto name = drag.kind == DragKind::copy ? "Copy zones"
                            : drag.kind == DragKind::move ? "Move zones"
                            : drag.edge == mapedit::Edge::left || drag.edge == mapedit::Edge::right ? "Change zone keys"
                                                                                                     : "Change zone velocities";
            if (drag.ids.empty() || ! model.beginGesture (name))
            {
                drag.kind = DragKind::none;
                return;
            }
            drag.before = model.instrument();
            if (drag.kind == DragKind::copy)
            {
                juce::Random random;
                drag.copies = mapedit::planCopies (drag.before, drag.ids, random);
            }
        }
        drag.started = true;
    }

    if (drag.kind == DragKind::band)
    {
        drag.band = juce::Rectangle<float> (drag.from, p).getIntersection (geo.plot);
        auto selection = drag.additive ? drag.initialSelection : std::vector<juce::String> {};
        for (const auto& box : boxes)
            if (box.rect.intersects (drag.band) && ! holds (selection, box.id))
                selection.push_back (box.id);
        model.selectZones (selection);
        rebuildBoxes();
        repaintAll();
        return;
    }

    editDrag (p, mods);
}

void MapView::editDrag (juce::Point<float> p, juce::ModifierKeys mods)
{
    const auto& o = drag.origin;
    const auto ids = drag.ids;

    if (drag.kind == DragKind::edge)
    {
        auto delta = 0;
        switch (drag.edge)
        {
            case mapedit::Edge::left:   delta = std::min (geo.keyAt (p.x), o.keyHi) - o.keyLo; break;
            case mapedit::Edge::right:  delta = std::max (geo.keyAt (p.x), o.keyLo) - o.keyHi; break;
            case mapedit::Edge::top:    delta = std::max (snappedVelocityEdge (p, true), o.velLo) - o.velHi; break;
            case mapedit::Edge::bottom: delta = std::min (snappedVelocityEdge (p, false), o.velHi) - o.velLo; break;
            case mapedit::Edge::none:   break;
        }
        const auto edge = drag.edge;
        model.gestureEdit ([ids, edge, delta] (engine::Instrument& i) { mapedit::resizeEdge (i, ids, edge, delta); });
    }
    else
    {
        auto dk = geo.keyAt (p.x) - geo.keyAt (drag.from.x);
        auto dv = (int) std::lround ((drag.from.y - p.y) / geo.rowHeight());
        if ((bool) model.uiValue (uistate::snap, true))
            dv = mapedit::snapLower (o.velLo + dv) - o.velLo;
        // Shift keeps the move on the axis it went furthest along.
        if (mods.isShiftDown())
        {
            if (std::abs (p.x - drag.from.x) >= std::abs (p.y - drag.from.y))
                dv = 0;
            else
                dk = 0;
        }
        const auto d = mapedit::clampMove (drag.before, ids, { dk, dv });
        if (drag.kind == DragKind::copy)
        {
            const auto copies = drag.copies;
            model.gestureEdit ([copies, d] (engine::Instrument& i) { mapedit::copy (i, copies, d); });
        }
        else
            model.gestureEdit ([ids, d] (engine::Instrument& i) { mapedit::move (i, ids, d); });
    }
}

void MapView::pointerUp()
{
    const auto finished = std::exchange (drag, Drag {});
    if (finished.kind == DragKind::none)
        return;

    if (finished.started && finished.kind != DragKind::band)
    {
        model.endGesture();
        if (finished.kind == DragKind::copy)
        {
            std::vector<juce::String> ids;
            for (const auto& c : finished.copies)
                ids.push_back (c.id);
            model.selectZones (ids);
        }
    }
    else if (! finished.started && finished.kind == DragKind::band && ! finished.additive)
        model.selectZones ({});

    rebuildBoxes();
    repaintAll();
}

//==============================================================================
void MapView::mouseMove (const juce::MouseEvent& e)
{
    pointerMove (e.position);
}

void MapView::pointerMove (juce::Point<float> p)
{
    const auto i = boxAt (p);
    showHover (i);

    auto shape = juce::MouseCursor::NormalCursor;
    if (i >= 0)
        switch (edgeAt (boxes[(size_t) i], p))
        {
            case mapedit::Edge::left:
            case mapedit::Edge::right:  shape = juce::MouseCursor::LeftRightResizeCursor; break;
            case mapedit::Edge::top:
            case mapedit::Edge::bottom: shape = juce::MouseCursor::UpDownResizeCursor; break;
            case mapedit::Edge::none:   break;
        }
    setMouseCursor (shape);
}

void MapView::mouseExit (const juce::MouseEvent&)
{
    wb::reportHelp (*this, zoneHelp (hovered), false, false);
    hovered = -2;
}

HelpText MapView::zoneHelp (int i) const
{
    if (i < 0 || i >= (int) boxes.size())
        return helpFor ("mapMap");
    const auto [g, z] = model.findZone (boxes[(size_t) i].id);
    if (g == nullptr || z == nullptr)
        return helpFor ("mapMap");
    return { zoneName (model.instrument(), *z),
             juce::String (z->missing ? (model.sampleStatus (z->sampleId) == formats::SampleStatus::changed
                                             ? "Its sample's file has changed, so it is silent; right-click to relink. "
                                             : "Its sample is missing, so it is silent; right-click to relink. ")
                                      : "") + g->name + " (group " + juce::String (boxes[(size_t) i].group + 1) + "): root " + noteName (z->rootKey) + ", keys "
                 + keysText (z->keyLo, z->keyHi) + ", velocities " + velocitiesText (z->velLo, z->velHi)
                 + "; drag an edge to change them, Alt-drag to copy.",
             "mapZone" };
}

void MapView::showHover (int i)
{
    if (i == hovered)
        return;
    hovered = i;
    wb::reportHelp (*this, zoneHelp (i), true, false);
}

void MapView::mouseDown (const juce::MouseEvent& e)
{
    if (press.blocks (e))
        return;

    // What a lost release left open ends as the drag it was, never as a click.
    press.release();
    if (drag.started)
        pointerUp();
    drag = {};

    if (e.mods.isPopupMenu())
    {
        const auto i = boxAt (e.position);
        if (i >= 0 && ! boxes[(size_t) i].selected)
        {
            model.selectZones ({ boxes[(size_t) i].id });
            rebuildBoxes();
            repaintAll();
        }
        showContextMenu();
        return;
    }
    press.take (e);
    pointerDown (e.position, e.mods);
}

void MapView::mouseDrag (const juce::MouseEvent& e)
{
    if (press.owns (e))
        pointerDrag (e.position, e.mods);
}

void MapView::mouseUp (const juce::MouseEvent& e)
{
    if (! press.owns (e))
        return;
    press.release();
    pointerUp();
}

void MapView::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (press.blocks (e))
        return;
    if (const auto i = boxAt (e.position); i >= 0)
        audition (boxes[(size_t) i].id);
}

void MapView::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    // One step per notch, a trackpad's run gathered to the same size of step.
    const auto step = [] (float& gathered, float delta) -> int
    {
        gathered += delta;
        if (std::abs (gathered) < 0.1f)
            return 0;
        const auto s = gathered > 0.0f ? 1 : -1;
        gathered = 0.0f;
        return s;
    };

    if (e.mods.isCommandDown())
    {
        if (const auto s = step (wheelZoom, w.deltaY); s != 0)
            zoomKeys (-s, e.position.x);
    }
    else if (e.mods.isAltDown())
    {
        if (const auto s = step (wheelZoom, w.deltaY); s != 0)
            setVelocityZoom (s > 0 ? velocityZoom * 2.0f : velocityZoom * 0.5f);
    }
    else if (! juce::approximatelyEqual (w.deltaX, 0.0f) || e.mods.isShiftDown() || velocityZoom <= 1.0f)
    {
        const auto delta = ! juce::approximatelyEqual (w.deltaX, 0.0f) ? -w.deltaX : w.deltaY;
        if (const auto s = step (wheelKeys, delta); s != 0)
            scrollKeys (-s);
    }
    else if (const auto s = step (wheelVelocity, w.deltaY); s != 0)
    {
        velocityTop = juce::jlimit (geo.velSpan, 127.0f, velocityTop + (float) s * geo.velSpan * 0.25f);
        updateGeometry();
        rebuildBoxes();
        repaintAll();
    }
}

void MapView::showContextMenu()
{
    const auto selected = (int) model.selectedZones().size();
    juce::PopupMenu menu;
    menu.addItem (1, "Stack the zones", selected >= 2);
    menu.addItem (2, "Spread the zones", selected >= 2);
    menu.addItem (3, "Select the group's zones", model.focusGroup() != nullptr);
    menu.addSeparator();
    menu.addItem (10, "Fit the zones");
    menu.addItem (11, "All keys");
    if (const auto relink = model.relinkItemText(); relink.isNotEmpty())
    {
        menu.addSeparator();
        menu.addItem (20, relink);
    }

    const auto chosen = [safe = juce::Component::SafePointer<MapView> (this)] (int id)
    {
        if (safe == nullptr || id == 0)
            return;
        auto& self = *safe;
        const auto ids = self.model.selectedZones();
        switch (id)
        {
            case 1: self.model.edit ("Stack zones", [ids] (engine::Instrument& i) { mapedit::stack (i, ids); }); break;
            case 2: self.model.edit ("Spread zones", [ids] (engine::Instrument& i) { mapedit::spread (i, ids); }); break;
            case 3:
                if (const auto* g = self.model.focusGroup())
                {
                    std::vector<juce::String> all;
                    for (const auto& z : g->zones)
                        all.push_back (z.id);
                    self.model.selectZones (all);
                }
                break;
            case 10: self.zoomChosen (2); break;
            case 11: self.zoomChosen (1); break;
            case 20: self.model.requestRelink(); return;
            default: break;
        }
        self.rebuildBoxes();
        self.repaintAll();
    };

    if (auto* shell = findParentComponentOfClass<wb::EditorShell>())
        shell->showMenu (*this, std::move (menu), chosen);
    else
        wb::openMenu (std::move (menu), juce::PopupMenu::Options().withTargetComponent (this), chosen);
}

//==============================================================================
bool MapView::keyPressed (const juce::KeyPress& key)
{
    const auto code = key.getKeyCode();
    const auto mods = key.getModifiers();
    const auto snapStep = (bool) model.uiValue (uistate::snap, true) ? 8 : 1;

    if (code == juce::KeyPress::leftKey || code == juce::KeyPress::rightKey || code == juce::KeyPress::upKey
        || code == juce::KeyPress::downKey)
    {
        if (mods.isCommandDown() || mods.isAltDown())
            return false;
        const auto sign = code == juce::KeyPress::leftKey || code == juce::KeyPress::downKey ? -1 : 1;
        const auto horizontal = code == juce::KeyPress::leftKey || code == juce::KeyPress::rightKey;
        const auto by = horizontal ? juce::Point<int> (sign, 0) : juce::Point<int> (0, sign * snapStep);
        // Shift moves the upper edges (keys and velocities) instead of the whole zone.
        return mods.isShiftDown() ? nudge ({}, by) : nudge (by, {});
    }

    if (code == juce::KeyPress::pageUpKey || code == juce::KeyPress::pageDownKey)
    {
        focusNext (code == juce::KeyPress::pageDownKey ? 1 : -1);
        return true;
    }

    if (key == juce::KeyPress ('a', juce::ModifierKeys::commandModifier, 0))
    {
        std::vector<juce::String> all;
        for (const auto& box : boxes)
            all.push_back (box.id);
        model.selectZones (all);
        rebuildBoxes();
        repaintAll();
        return true;
    }

    if (code == juce::KeyPress::returnKey)
    {
        if (const auto* z = model.focusZone())
            audition (z->id);
        return true;
    }

    if (code == juce::KeyPress::escapeKey)
    {
        if (dropOp != nullptr && ! dropOp->finished())
        {
            dropOp->cancel();
            return true;
        }
        if (! model.selectedZones().empty())
        {
            model.selectZones ({});
            rebuildBoxes();
            repaintAll();
            return true;
        }
    }
    return false;
}

bool MapView::nudge (juce::Point<int> moveBy, juce::Point<int> growBy)
{
    const auto ids = model.selectedZones();
    if (ids.empty())
        return true;

    if (! nudging || ! model.inGesture() || ids != nudgeIds)
    {
        endNudge();
        if (! model.beginGesture ("Nudge zones"))
            return true;
        nudging = true;
        nudgeIds = ids;
        nudgeBefore = model.instrument();
        nudgeMove = {};
        nudgeGrow = {};
    }

    nudgeMove = mapedit::clampMove (nudgeBefore, nudgeIds, nudgeMove + moveBy);
    nudgeGrow += growBy;
    const auto d = nudgeMove;
    const auto grow = nudgeGrow;
    model.gestureEdit ([ids, d, grow] (engine::Instrument& i)
    {
        mapedit::move (i, ids, d);
        mapedit::resizeEdge (i, ids, mapedit::Edge::right, grow.x);
        mapedit::resizeEdge (i, ids, mapedit::Edge::top, grow.y);
    });
    nudgeDeadline = juce::Time::getMillisecondCounterHiRes() + nudgeBurstMs;
    startTimer (50);
    return true;
}

void MapView::endNudge()
{
    if (! nudging)
        return;
    nudging = false;
    if (model.inGesture())
        model.endGesture();
}

void MapView::focusNext (int step)
{
    if (boxes.empty())
        return;
    std::vector<size_t> order (boxes.size());
    for (size_t i = 0; i < order.size(); ++i)
        order[i] = i;
    std::stable_sort (order.begin(), order.end(), [this] (size_t a, size_t b)
    {
        return std::tie (boxes[a].keyLo, boxes[a].velLo) < std::tie (boxes[b].keyLo, boxes[b].velLo);
    });

    const auto* focus = model.focusZone();
    auto at = -1;
    for (size_t i = 0; i < order.size(); ++i)
        if (focus != nullptr && boxes[order[i]].id == focus->id)
            at = (int) i;
    const auto next = at < 0 ? (step > 0 ? 0 : (int) order.size() - 1) : (at + step + (int) order.size()) % (int) order.size();
    model.selectZones ({ boxes[order[(size_t) next]].id });
    rebuildBoxes();
    repaintAll();
}

void MapView::audition (const juce::String& zoneId)
{
    const auto* z = model.findZone (zoneId).second;
    if (z == nullptr)
        return;
    if (auditionKey >= 0)
        model.playKey (auditionKey, 0.0f, false);
    auditionKey = z->rootKey >= z->keyLo && z->rootKey <= z->keyHi ? z->rootKey : z->keyLo;
    model.playKey (auditionKey, (float) (z->velLo + z->velHi) * 0.5f / 127.0f, true);
    auditionDeadline = juce::Time::getMillisecondCounterHiRes() + auditionMs;
    startTimer (50);
}

void MapView::timerCallback()
{
    const auto now = juce::Time::getMillisecondCounterHiRes();
    if (nudging && now >= nudgeDeadline)
        endNudge();
    if (auditionKey >= 0 && now >= auditionDeadline)
    {
        model.playKey (auditionKey, 0.0f, false);
        auditionKey = -1;
    }
    if (! nudging && auditionKey < 0)
        stopTimer();
}

//==============================================================================
juce::StringArray MapView::filesIn (const juce::var& description)
{
    return filedrag::filesIn (description);
}

bool MapView::isInterestedInFileDrag (const juce::StringArray& files) { return ! files.isEmpty(); }
void MapView::fileDragEnter (const juce::StringArray& files, int x, int y) { beginDrop (files); moveDrop ({ (float) x, (float) y }); }
void MapView::fileDragMove (const juce::StringArray&, int x, int y) { moveDrop ({ (float) x, (float) y }); }
void MapView::fileDragExit (const juce::StringArray&) { endDrop(); }
void MapView::filesDropped (const juce::StringArray& files, int x, int y) { dropAt (files, { (float) x, (float) y }); }

bool MapView::isInterestedInDragSource (const SourceDetails& d) { return ! filesIn (d.description).isEmpty(); }
void MapView::itemDragEnter (const SourceDetails& d) { beginDrop (filesIn (d.description)); moveDrop (d.localPosition.toFloat()); }
void MapView::itemDragMove (const SourceDetails& d) { moveDrop (d.localPosition.toFloat()); }
void MapView::itemDragExit (const SourceDetails&) { endDrop(); }
void MapView::itemDropped (const SourceDetails& d) { dropAt (filesIn (d.description), d.localPosition.toFloat()); }

void MapView::beginDrop (const juce::StringArray& paths)
{
    pointerUp();
    auto empty = true;
    for (const auto& g : model.instrument().groups)
        empty = empty && g.zones.empty();
    overlay.begin (paths, empty && model.instrument().groups.size() == 1);
    overlay.toFront (false);
    progress.toFront (false);
}

void MapView::moveDrop (juce::Point<float> p)
{
    const auto before = overlay.hotTarget();
    overlay.pointerAt (p);
    if (overlay.hotTarget() != before)
        wb::reportHelp (*this, overlay.hotTarget().has_value() ? helpFor (DropOverlay::helpIdOf (*overlay.hotTarget())) : helpFor ("mapMap"),
                        true, false);
}

void MapView::endDrop()
{
    if (! overlay.isActive())
        return;
    overlay.end();
    wb::reportHelp (*this, helpFor ("mapMap"), false, false);
}

void MapView::dropAt (const juce::StringArray& paths, juce::Point<float> p)
{
    if (! overlay.isActive())
        beginDrop (paths);
    overlay.pointerAt (p);
    const auto opens = overlay.opensInstrument();
    const auto target = overlay.targetAt (p);
    endDrop();

    if (opens)
        runDrop (paths, build::DropTarget::optimized);
    else
        runDrop (paths, target);
}

void MapView::runDrop (const juce::StringArray& paths, std::optional<build::DropTarget> target)
{
    if (paths.isEmpty())
        return;
    if (! target.has_value())
    {
        model.controller().flash ("Nothing dropped", "Release the files over one of the five targets to map them.");
        return;
    }

    std::vector<juce::File> files;
    for (const auto& p : paths)
        files.emplace_back (p);

    groupsBeforeDrop.clear();
    for (const auto& g : model.instrument().groups)
        groupsBeforeDrop.emplace_back (g.id, g.zones.size());

    build::DropSettings settings;
    settings.target = *target;
    dropOp = model.follow (model.builder().drop (std::move (files), settings));
    progress.follow (dropOp);
    progress.toFront (false);
    selectAfterDrop = dropOp != nullptr;
    selectWait = 0;
}

void MapView::selectDropped()
{
    if (! selectAfterDrop || dropOp == nullptr || ! dropOp->finished())
        return;
    if (dropOp->status() != build::Operation::Status::done)
    {
        selectAfterDrop = false;
        return;
    }

    // The group the drop made, or the empty one it filled, once the model has read the commit.
    for (const auto& g : model.instrument().groups)
    {
        const auto it = std::find_if (groupsBeforeDrop.begin(), groupsBeforeDrop.end(), [&g] (const auto& e) { return e.first == g.id; });
        if (it == groupsBeforeDrop.end() || (it->second == 0 && ! g.zones.empty()))
        {
            model.selectGroups ({ g.id });
            selectAfterDrop = false;
            rebuildBoxes();
            repaintAll();
            return;
        }
    }
    if (++selectWait > 120)
        selectAfterDrop = false;
}

} // namespace agate::ui
