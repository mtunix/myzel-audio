#include "ui/views/sidebar/GroupsPanel.h"

#include "ui/Help.h"
#include "ui/Theme.h"

#include <algorithm>

namespace agate::ui
{

namespace ge = groupsEdit;
using engine::Group;
using engine::Instrument;

namespace
{
    constexpr int groupRowHeight = 24, zoneRowHeight = 22, titleHeight = 32;
    const auto enDash = juce::String::fromUTF8 ("\xe2\x80\x93");
    const auto midDot = juce::String::fromUTF8 (" \xc2\xb7 ");

    bool holds (const std::vector<juce::String>& ids, const juce::String& id)
    {
        return std::find (ids.begin(), ids.end(), id) != ids.end();
    }

    juce::String range (int lo, int hi) { return lo == hi ? juce::String (lo) : juce::String (lo) + enDash + juce::String (hi); }

    juce::String triggerText (engine::Trigger t)
    {
        switch (t)
        {
            case engine::Trigger::release: return "release";
            case engine::Trigger::first:   return "first note";
            case engine::Trigger::legato:  return "legato";
            case engine::Trigger::attack:  break;
        }
        return "note on";
    }

    juce::String keySwitchModeText (engine::KeySwitchMode m)
    {
        switch (m)
        {
            case engine::KeySwitchMode::down:     return "held";
            case engine::KeySwitchMode::up:       return "not held";
            case engine::KeySwitchMode::previous: return "previous";
            case engine::KeySwitchMode::last:     break;
        }
        return "last";
    }

    juce::String outputText (int output) { return output <= 0 ? juce::String ("Main") : "Out " + juce::String (output + 1); }

    juce::String crossfadeText (const Group& g, const Instrument& inst)
    {
        const auto curve = g.crossfadeCurve == engine::CrossfadeCurve::linearDb   ? "linear dB"
                         : g.crossfadeCurve == engine::CrossfadeCurve::linearGain ? "linear"
                                                                                  : "equal power";
        juce::String source = "velocity";
        if (g.crossfadeSource == engine::CrossfadeSource::cc)
            source = "CC " + juce::String (g.crossfadeNumber);
        else if (g.crossfadeSource == engine::CrossfadeSource::macro)
        {
            const auto n = juce::jlimit (1, engine::numMacros, g.crossfadeNumber);
            source = inst.macroNames[(size_t) n - 1].isNotEmpty() ? inst.macroNames[(size_t) n - 1] : "Macro " + juce::String (n);
        }
        return juce::String (curve) + midDot + source;
    }

    juce::String chokeText (const engine::Choke& c)
    {
        juce::StringArray by;
        for (int k = 1; k <= engine::maxChokeClasses; ++k)
            if (c.isChokedBy (k))
                by.add (juce::String (k));
        juce::String s = c.chokeClass > 0 ? "class " + juce::String (c.chokeClass) : juce::String ("no class");
        if (! by.isEmpty())
            s << midDot << "by " << by.joinIntoString (", ");
        return s;
    }

    juce::String zoneLabel (const Instrument& inst, const engine::Zone& z)
    {
        if (z.name.isNotEmpty())
            return z.name;
        if (const auto* s = inst.findSample (z.sampleId); s != nullptr && s->name.isNotEmpty())
            return s->name;
        return z.id;
    }

    /** A menu item whose action reaches the panel only while it exists. */
    template <typename Fn>
    std::function<void()> action (GroupsPanel* panel, Fn&& fn)
    {
        return [safe = juce::Component::SafePointer<GroupsPanel> (panel), f = std::forward<Fn> (fn)]
        {
            if (safe != nullptr)
                f (*safe);
        };
    }
}

GroupsPanel::GroupsPanel (EditorModel& m) : model (m)
{
    setOpaque (true);
    setFocusContainerType (juce::Component::FocusContainerType::focusContainer);

    groupList.setHelp (helpFor ("sidebarGroups"));
    groupList.setRowHeight (groupRowHeight);
    groupList.setColumns ({ { "#", 30, false, true, helpFor ("sidebarGroupNumber") },
                            { "Group", 0, false, true, helpFor ("sidebarGroupName") },
                            { "Keys", 62, false, true, helpFor ("sidebarGroupKeys") },
                            { "Vel", 50, false, true, helpFor ("sidebarGroupVelocity"), 300 },
                            { "", 16, false, false, helpFor ("sidebarGroupMute") },
                            { "", 16, false, false, helpFor ("sidebarGroupSolo") } });
    groupList.setEmptyText ("No groups. Add one with +, or drop samples on the map.");
    groupList.numRows = [this] { return (int) groupOrder.size(); };
    groupList.isSelected = [this] (int r) { return holds (model.selectedGroups(), groupOrder[(size_t) r]); };
    groupList.paintRow = [this] (juce::Graphics& g, int r, juce::Rectangle<int> a) { paintGroupRow (g, r, a); };
    groupList.onClick = [this] (int r, int c, const juce::ModifierKeys& mods) { clickGroup (r, c, mods); };
    groupList.onCursor = [this] (int r, bool extend) { selectGroupRange (r, extend, false); };
    groupList.onActivate = [this] (int r)
    {
        selectGroupRange (r, false, false);
        askRename();
    };
    groupList.onPopup = [this] (int r, int)
    {
        if (r >= 0 && ! holds (model.selectedGroups(), groupOrder[(size_t) r]))
            selectGroupRange (r, false, false);
        if (showMenu != nullptr)
            showMenu (groupList, groupMenu(), [] (int) {});
    };
    groupList.isEditableCell = [this] (int r, int c)
    {
        const auto* g = model.findGroup (groupOrder[(size_t) r]);
        return (c == gKeys || c == gVel) && g != nullptr && ! g->zones.empty();
    };
    groupList.onEditBegin = [this] (int r, int c) { beginShift (true, r, c); };
    groupList.onEdit = [this] (int steps)
    {
        model.gestureEdit ([this, steps] (Instrument& i) { ge::shiftZones (i, shiftZones, shiftField, steps); });
    };
    groupList.onEditEnd = [this] { model.endGesture(); };
    groupList.onSort = [this] (int c)
    {
        groupAscending = c == groupSort ? ! groupAscending : true;
        groupSort = c;
        rebuild();
    };
    groupList.onKey = [this] (const juce::KeyPress& k)
    {
        const auto cmd = k.getModifiers().isCommandDown() || k.getModifiers().isCtrlDown();
        if (k.getKeyCode() == juce::KeyPress::deleteKey || k.getKeyCode() == juce::KeyPress::backspaceKey)
            deleteSelected();
        else if (cmd && k.getKeyCode() == 'D')
            duplicateSelected();
        else if (cmd && k.getKeyCode() == 'A')
            model.selectGroups (groupOrder);
        else if (k.getKeyCode() == juce::KeyPress::F2Key)
            askRename();
        else
            return false;
        return true;
    };
    addAndMakeVisible (groupList);

    addRule.setHelp (helpFor ("sidebarAddRule"));
    addRule.onClick = [this]
    {
        if (showMenu != nullptr)
            showMenu (addRule, addRuleMenu(), [] (int) {});
    };
    addAndMakeVisible (addRule);

    ruleView.setViewedComponent (&ruleContent, false);
    ruleView.setScrollBarsShown (true, false);
    ruleView.setScrollBarThickness (6);
    ruleView.setWantsKeyboardFocus (false);     // the rule rows are the stops
    ruleView.setFocusContainerType (juce::Component::FocusContainerType::focusContainer);
    addAndMakeVisible (ruleView);

    zoneList.setHelp (helpFor ("sidebarZones"));
    zoneList.setRowHeight (zoneRowHeight);
    zoneList.setColumns ({ { "Zone", 0, false, true, helpFor ("sidebarZoneName") },
                           { "Root", 34, false, true, helpFor ("sidebarZoneRoot") },
                           { "Keys", 62, false, true, helpFor ("sidebarZoneKeys") },
                           { "Vel", 50, false, true, helpFor ("sidebarZoneVelocity"), 290 } });
    zoneList.setEmptyText ("No zones in the selected groups.");
    zoneList.numRows = [this] { return (int) zoneOrder.size(); };
    zoneList.isSelected = [this] (int r) { return holds (model.selectedZones(), zoneOrder[(size_t) r]); };
    zoneList.paintRow = [this] (juce::Graphics& g, int r, juce::Rectangle<int> a) { paintZoneRow (g, r, a); };
    zoneList.onClick = [this] (int r, int, const juce::ModifierKeys& mods) { clickZone (r, mods); };
    zoneList.onCursor = [this] (int r, bool extend) { selectZoneRange (r, extend, false); };
    zoneList.onActivate = [this] (int r)
    {
        const auto [g, z] = model.findZone (zoneOrder[(size_t) r]);
        if (z == nullptr)
            return;
        const auto key = z->rootKey;
        model.playKey (key, juce::jlimit (1, 127, (z->velLo + z->velHi) / 2) / 127.0f, true);
        juce::Timer::callAfterDelay (600, [safe = juce::Component::SafePointer<GroupsPanel> (this), key]
        {
            if (safe != nullptr)
                safe->model.playKey (key, 0.0f, false);
        });
    };
    zoneList.onPopup = [this] (int r, int)
    {
        if (r >= 0 && ! holds (model.selectedZones(), zoneOrder[(size_t) r]))
            selectZoneRange (r, false, false);
        if (showMenu != nullptr && ! model.selectedZones().empty())
            showMenu (zoneList, zoneMenu(), [] (int) {});
    };
    zoneList.isEditableCell = [] (int, int c) { return c == zRoot || c == zKeys || c == zVel; };
    zoneList.onEditBegin = [this] (int r, int c) { beginShift (false, r, c); };
    zoneList.onEdit = groupList.onEdit;
    zoneList.onEditEnd = groupList.onEditEnd;
    zoneList.onSort = [this] (int c)
    {
        zoneAscending = c == zoneSort ? ! zoneAscending : true;
        zoneSort = c;
        rebuild();
    };
    zoneList.onKey = [this] (const juce::KeyPress& k)
    {
        const auto cmd = k.getModifiers().isCommandDown() || k.getModifiers().isCtrlDown();
        if (k.getKeyCode() == juce::KeyPress::deleteKey || k.getKeyCode() == juce::KeyPress::backspaceKey)
            deleteSelectedZones();
        else if (cmd && k.getKeyCode() == 'A')
            model.selectZones (zoneOrder);
        else
            return false;
        return true;
    };
    addAndMakeVisible (zoneList);

    groupList.setExplicitFocusOrder (1);
    addRule.setExplicitFocusOrder (2);
    ruleView.setExplicitFocusOrder (3);
    zoneList.setExplicitFocusOrder (4);

    rebuild();
}

//==============================================================================
std::vector<juce::String> GroupsPanel::targets() const
{
    if (! model.selectedGroups().empty())
        return model.selectedGroups();
    if (const auto* g = model.focusGroup())
        return { g->id };
    return {};
}

bool GroupsPanel::editGroups (const juce::String& name, const std::function<void (Group&)>& change)
{
    const auto ids = targets();
    if (ids.empty())
        return false;
    return model.edit (name, [&] (Instrument& i) { ge::forGroups (i, ids, change); });
}

void GroupsPanel::modelChanged (unsigned changes)
{
    if ((changes & (EditorModel::instrumentChanged | EditorModel::selectionChanged | EditorModel::loadChanged)) != 0)
        rebuild();
}

void GroupsPanel::rebuild()
{
    const auto& inst = model.instrument();

    groupOrder.clear();
    for (const auto& g : inst.groups)
        groupOrder.push_back (g.id);

    const auto sortIds = [&] (std::vector<juce::String>& ids, auto&& less, bool ascending)
    {
        std::stable_sort (ids.begin(), ids.end(), [&] (const auto& a, const auto& b) { return ascending ? less (a, b) : less (b, a); });
    };

    if (groupSort >= 0)
    {
        const auto byGroup = [&] (auto&& key)
        {
            return [&inst, key] (const juce::String& a, const juce::String& b) { return key (*inst.findGroup (a)) < key (*inst.findGroup (b)); };
        };
        const auto index = [&inst] (const Group& g) { return inst.groupIndex (g.id); };
        switch (groupSort)
        {
            case gName:
                sortIds (groupOrder, [&inst] (const juce::String& a, const juce::String& b)
                         { return inst.findGroup (a)->name.compareNatural (inst.findGroup (b)->name) < 0; }, groupAscending);
                break;
            case gKeys:
                sortIds (groupOrder, byGroup ([] (const Group& g) { const auto e = ge::extentOf (g); return e ? e->keyLo : 999; }), groupAscending);
                break;
            case gVel:
                sortIds (groupOrder, byGroup ([] (const Group& g) { const auto e = ge::extentOf (g); return e ? e->velLo : 999; }), groupAscending);
                break;
            default:
                sortIds (groupOrder, byGroup (index), groupAscending);
                break;
        }
    }

    // The zones of the selected groups (the focus group's without a selection), in the instrument's order.
    std::vector<juce::String> shownGroups = model.selectedGroups();
    if (shownGroups.empty())
        if (const auto* g = model.focusGroup())
            shownGroups.push_back (g->id);

    zoneOrder.clear();
    std::vector<std::pair<juce::String, int>> zoneRows;
    for (int gi = 0; gi < (int) inst.groups.size(); ++gi)
        if (holds (shownGroups, inst.groups[(size_t) gi].id))
            for (const auto& z : inst.groups[(size_t) gi].zones)
                zoneRows.emplace_back (z.id, gi);

    if (zoneSort >= 0)
    {
        const auto zoneOf = [&inst] (const std::pair<juce::String, int>& r) -> const engine::Zone&
        {
            for (const auto& z : inst.groups[(size_t) r.second].zones)
                if (z.id == r.first)
                    return z;
            return inst.groups[(size_t) r.second].zones.front();
        };
        std::stable_sort (zoneRows.begin(), zoneRows.end(), [&] (const auto& ra, const auto& rb)
        {
            const auto& a = zoneOf (zoneAscending ? ra : rb);
            const auto& b = zoneOf (zoneAscending ? rb : ra);
            switch (zoneSort)
            {
                case zName: return zoneLabel (inst, a).compareNatural (zoneLabel (inst, b)) < 0;
                case zRoot: return a.rootKey < b.rootKey;
                case zKeys: return a.keyLo != b.keyLo ? a.keyLo < b.keyLo : a.keyHi < b.keyHi;
                default:    return a.velLo != b.velLo ? a.velLo < b.velLo : a.velHi < b.velHi;
            }
        });
    }

    zoneGroupIndex.clear();
    for (const auto& [id, gi] : zoneRows)
    {
        zoneOrder.push_back (id);
        zoneGroupIndex.push_back (gi);
    }

    rowsOfHandle.clear();
    for (size_t row = 0; row < groupOrder.size(); ++row)
        if (const auto* g = inst.findGroup (groupOrder[row]))
            for (const auto& z : g->zones)
                rowsOfHandle[z.handle] = { (int) row, -1 };
    for (size_t row = 0; row < zoneOrder.size(); ++row)
        if (const auto [g, z] = model.findZone (zoneOrder[row]); z != nullptr)
            rowsOfHandle[z->handle].second = (int) row;
    groupPlaying.assign (groupOrder.size(), 0);
    zonePlaying.assign (zoneOrder.size(), 0);

    groupList.setSort (groupSort, groupAscending);
    zoneList.setSort (zoneSort, zoneAscending);
    groupList.contentChanged();
    zoneList.contentChanged();


    builtRevision = model.instrumentRevision();
    rebuildRules();
    resized();      // the group count sets the group list's height

    // After the layout: the lists' heights decide the scroll.
    // A focus that changed (here or on the map) scrolls into view; an edit leaves the scroll alone.
    const auto* fg = model.focusGroup();
    const auto* fz = model.focusZone();
    const auto groupId = fg != nullptr ? fg->id : juce::String();
    const auto zoneId = fz != nullptr ? fz->id : juce::String();
    if (fg != nullptr)
        groupList.setCursor ((int) (std::find (groupOrder.begin(), groupOrder.end(), fg->id) - groupOrder.begin()), groupId != shownFocusGroup);
    if (fz != nullptr)
        zoneList.setCursor ((int) (std::find (zoneOrder.begin(), zoneOrder.end(), fz->id) - zoneOrder.begin()), zoneId != shownFocusZone);
    shownFocusGroup = groupId;
    shownFocusZone = zoneId;
    frame();
}

//==============================================================================
juce::String GroupsPanel::rulesSignature() const
{
    const auto* g = focus();
    if (g == nullptr)
        return "none";
    juce::String s;
    s << (int) targets().size() << "|" << g->id << "|" << g->name << "|" << triggerText (g->rules.trigger) << (g->rules.releaseIgnoresSustain ? "i" : "")
      << "|" << crossfadeText (*g, model.instrument()) << "|" << chokeText (g->choke) << (g->choke.fadeIsRelease ? "r" : "")
      << "|" << g->voiceLimit << "|" << g->output;
    if (g->rules.keySwitch)
        s << "|ks" << g->rules.keySwitch->lo << "-" << g->rules.keySwitch->hi << keySwitchModeText (g->rules.keySwitch->mode);
    for (const auto& c : g->rules.cc)
        s << "|cc" << c.cc << ":" << c.lo << "-" << c.hi;
    if (g->rules.roundRobin)
        s << "|rr" << g->rules.roundRobin->chain << g->rules.roundRobin->position << "/" << g->rules.roundRobin->length
          << (int) g->rules.roundRobin->mode;
    return s;
}

void GroupsPanel::rebuildRules()
{
    const auto signature = rulesSignature();
    if (signature == shownRules)
        return;
    shownRules = signature;

    rules.clear();
    const auto* g = focus();
    const auto count = (int) targets().size();
    ruleTitle = g == nullptr ? juce::String ("No group") : count > 1 ? juce::String (count) + " groups" : g->name;
    addRule.setEnabled (g != nullptr);
    if (g != nullptr)
    {
        const auto& inst = model.instrument();
        const auto add = [this] (RuleKind kind, int index, const juce::String& label, const juce::String& value, const char* helpId)
        {
            Rule r { kind, index, std::make_unique<RuleRow> (label) };
            r.row->setValue (value);
            r.row->setHelp (helpFor (helpId));
            const auto at = (int) rules.size();
            r.row->onClick = [this, at] { showRuleMenu (at); };
            r.row->setExplicitFocusOrder (at + 1);
            ruleContent.addAndMakeVisible (*r.row);
            rules.push_back (std::move (r));
        };

        add (RuleKind::trigger, 0, "Trigger", triggerText (g->rules.trigger) + (g->rules.releaseIgnoresSustain && g->rules.trigger == engine::Trigger::release ? midDot + "key up" : juce::String()),
             "sidebarRuleTrigger");
        if (const auto& ks = g->rules.keySwitch)
            add (RuleKind::keySwitch, 0, "Key switch", ge::keyRange (ks->lo, ks->hi) + midDot + keySwitchModeText (ks->mode), "sidebarRuleKeySwitch");
        for (size_t i = 0; i < g->rules.cc.size(); ++i)
            add (RuleKind::cc, (int) i, "CC " + juce::String (g->rules.cc[i].cc), range (g->rules.cc[i].lo, g->rules.cc[i].hi), "sidebarRuleCc");
        const auto& rr = g->rules.roundRobin;
        add (RuleKind::roundRobin, 0, "Round robin",
             rr ? juce::String (rr->position) + " of " + juce::String (rr->length) + midDot + (rr->mode == engine::RoundRobinMode::random ? "random" : "cycle")
                : juce::String ("off"),
             "sidebarRuleRoundRobin");
        if (g->choke.chokeClass != 0 || g->choke.chokedBy != 0)
            add (RuleKind::choke, 0, "Choke", chokeText (g->choke), "sidebarRuleChoke");
        add (RuleKind::voices, 0, "Voice limit", g->voiceLimit > 0 ? juce::String (g->voiceLimit) : juce::String ("none"), "sidebarRuleVoices");
        add (RuleKind::output, 0, "Output", outputText (g->output), "sidebarRuleOutput");
        add (RuleKind::crossfade, 0, "Crossfade", crossfadeText (*g, inst), "sidebarRuleCrossfade");
    }

    resized();
    repaint();
}

void GroupsPanel::layoutRules()
{
    const auto width = ruleView.getMaximumVisibleWidth();
    ruleContent.setSize (std::max (0, width), (int) rules.size() * RuleRow::height + 4);
    for (size_t i = 0; i < rules.size(); ++i)
        rules[i].row->setBounds (0, (int) i * RuleRow::height, ruleContent.getWidth(), RuleRow::height);
}

//==============================================================================
void GroupsPanel::resized()
{
    auto area = getLocalBounds();
    const auto h = area.getHeight();

    const auto listHeight = groupOrder.empty() ? RowList::emptyTextHeight : (int) groupOrder.size() * groupRowHeight;
    const auto wantGroups = RowList::headerHeight + listHeight + 2;
    const auto capGroups = std::max (RowList::headerHeight + std::max (2 * groupRowHeight, RowList::emptyTextHeight) + 2, h * 34 / 100);
    groupList.setBounds (area.removeFromTop (std::min (wantGroups, capGroups)));

    area.removeFromTop (1);
    titleArea = area.removeFromTop (titleHeight).reduced (12, 0);
    const auto addWidth = (int) std::ceil (addRule.idealWidth());
    addRule.setBounds (titleArea.removeFromRight (addWidth).withSizeKeepingCentre (addWidth, 22));

    const auto wantRules = (int) rules.size() * RuleRow::height + 4;
    const auto capRules = std::max (3 * RuleRow::height, h * 36 / 100);
    ruleView.setBounds (area.removeFromTop (std::min (wantRules, capRules)));
    layoutRules();

    area.removeFromTop (5);
    zoneList.setBounds (area);
}

void GroupsPanel::mouseMove (const juce::MouseEvent& e)
{
    const auto over = titleArea.contains (e.getPosition());
    if (over != titleHelpShown)
    {
        titleHelpShown = over;
        reportHelp (*this, helpFor ("sidebarGroupTitle"), over, false);
    }
}

void GroupsPanel::mouseExit (const juce::MouseEvent&)
{
    if (titleHelpShown)
        reportHelp (*this, helpFor ("sidebarGroupTitle"), false, false);
    titleHelpShown = false;
}

void GroupsPanel::paint (juce::Graphics& g)
{
    const auto& t = theme::current();
    g.fillAll (t.panel);
    g.setColour (t.lineSoft);
    g.fillRect (0, groupList.getBottom(), getWidth(), 1);
    g.fillRect (0, zoneList.getY() - 3, getWidth(), 1);

    g.setColour (t.text);
    g.setFont (fonts->sansSemiBold (12.0f));
    const auto title = titleArea.withRight (addRule.getX() - 8);
    g.drawText (fitted (ruleTitle, fonts->sansSemiBold (12.0f), (float) title.getWidth()), title, juce::Justification::centredLeft, false);
}

//==============================================================================
void GroupsPanel::paintGroupRow (juce::Graphics& g, int row, juce::Rectangle<int> area)
{
    const auto& t = theme::current();
    const auto& inst = model.instrument();
    const auto* group = inst.findGroup (groupOrder[(size_t) row]);
    if (group == nullptr)
        return;

    const auto index = inst.groupIndex (group->id);
    const auto& tint = theme::groupTint (t, group->tint);
    const auto selected = holds (model.selectedGroups(), group->id);
    const auto anySolo = std::any_of (inst.groups.begin(), inst.groups.end(), [] (const auto& x) { return x.solo; });
    const auto silent = group->mute || (anySolo && ! group->solo);

    const auto number = groupList.cellArea (area, gNumber).toFloat();
    sidebarDraw::swatch (g, number.withWidth (10.0f), tint.fill);
    g.setColour (tint.text);
    g.setFont (fonts->mono (type::control));
    g.drawText (juce::String (index + 1), number.withTrimmedLeft (14.0f), juce::Justification::centredLeft, false);

    auto name = groupList.cellArea (area, gName);
    if (groupPlaying.size() > (size_t) row && groupPlaying[(size_t) row] != 0)
    {
        g.setColour (t.accentText);
        g.fillEllipse (name.removeFromRight (8).toFloat().withSizeKeepingCentre (6.0f, 6.0f));
        name.removeFromRight (4);
    }
    const auto nameFont = selected ? fonts->sansSemiBold (12.0f) : fonts->sans (12.0f);
    g.setColour (silent ? t.secondary : t.text);
    g.setFont (nameFont);
    g.drawText (fitted (group->name.isNotEmpty() ? group->name : juce::String ("Group"), nameFont, (float) name.getWidth()), name,
                juce::Justification::centredLeft, false);

    g.setFont (fonts->mono (type::control));
    g.setColour (t.secondary);
    const auto extent = ge::extentOf (*group);
    const auto dash = juce::String::fromUTF8 ("\xe2\x80\x94");
    if (groupList.columnShown (gKeys))
        g.drawText (extent ? ge::keyRange (extent->keyLo, extent->keyHi) : dash, groupList.cellArea (area, gKeys), juce::Justification::centredLeft, false);
    if (groupList.columnShown (gVel))
        g.drawText (extent ? range (extent->velLo, extent->velHi) : dash, groupList.cellArea (area, gVel), juce::Justification::centredLeft, false);

    const auto toggle = [&] (int column, const char* letter, bool on)
    {
        const auto box = groupList.cellArea (area, column).toFloat().withSizeKeepingCentre (16.0f, 16.0f);
        if (on)
        {
            g.setColour (t.accentFill);
            g.fillRoundedRectangle (box, 4.0f);
            g.setColour (t.onAccent);
        }
        else
        {
            g.setColour (t.line);
            g.drawRoundedRectangle (box.reduced (0.5f), 4.0f, 1.0f);
            g.setColour (t.secondary);
        }
        g.setFont (fonts->sansSemiBold (9.5f));
        g.drawText (letter, box, juce::Justification::centred, false);
    };
    toggle (gMute, "M", group->mute);
    toggle (gSolo, "S", group->solo);
}

void GroupsPanel::paintZoneRow (juce::Graphics& g, int row, juce::Rectangle<int> area)
{
    const auto& t = theme::current();
    const auto& inst = model.instrument();
    const auto [group, zone] = model.findZone (zoneOrder[(size_t) row]);
    if (zone == nullptr)
        return;

    const auto mono = fonts->mono (type::control);
    g.setFont (mono);
    auto name = zoneList.cellArea (area, zName);

    // With several groups' zones in the list, each row carries its group's number in its colour.
    const auto severalGroups = model.selectedGroups().size() > 1;
    if (severalGroups)
    {
        const auto& tint = theme::groupTint (t, group->tint);
        g.setColour (tint.text);
        const auto label = juce::String (inst.groupIndex (group->id) + 1);
        const auto w = (int) std::ceil (textWidth (mono, label)) + 6;
        g.drawText (label, name.removeFromLeft (w), juce::Justification::centredLeft, false);
    }
    if (zonePlaying.size() > (size_t) row && zonePlaying[(size_t) row] != 0)
    {
        g.setColour (t.accentText);
        g.fillEllipse (name.removeFromRight (8).toFloat().withSizeKeepingCentre (6.0f, 6.0f));
        name.removeFromRight (4);
    }

    auto label = zoneLabel (inst, *zone);
    if (zone->missing)
    {
        // The Map's missing mark in small, before the name, so a truncated name still carries it.
        const auto box = name.removeFromLeft (12).toFloat().withSizeKeepingCentre (8.0f, 8.0f);
        g.setColour (t.secondary);
        g.drawRect (box, 1.0f);
        g.drawLine (box.getX(), box.getBottom(), box.getRight(), box.getY(), 1.0f);
        name.removeFromLeft (2);
        label << (model.sampleStatus (zone->sampleId) == formats::SampleStatus::changed ? " (changed)" : " (missing)");
    }
    g.setColour (zone->missing ? t.secondary : t.text);
    g.drawText (fitted (label, mono, (float) name.getWidth()), name, juce::Justification::centredLeft, false);

    g.setColour (t.text);
    g.drawText (ge::noteName (zone->rootKey), zoneList.cellArea (area, zRoot), juce::Justification::centredLeft, false);
    g.setColour (t.secondary);
    g.drawText (ge::keyRange (zone->keyLo, zone->keyHi), zoneList.cellArea (area, zKeys), juce::Justification::centredLeft, false);
    if (zoneList.columnShown (zVel))
        g.drawText (range (zone->velLo, zone->velHi), zoneList.cellArea (area, zVel), juce::Justification::centredLeft, false);
}

//==============================================================================
void GroupsPanel::frame()
{
    nextGroupPlaying.assign (groupOrder.size(), 0);
    nextZonePlaying.assign (zoneOrder.size(), 0);
    for (const auto& v : model.telemetry().voices)
        if (const auto it = rowsOfHandle.find (v.zone); it != rowsOfHandle.end())
        {
            if (it->second.first >= 0 && it->second.first < (int) nextGroupPlaying.size())
                nextGroupPlaying[(size_t) it->second.first] = 1;
            if (it->second.second >= 0 && it->second.second < (int) nextZonePlaying.size())
                nextZonePlaying[(size_t) it->second.second] = 1;
        }

    if (nextGroupPlaying != groupPlaying)
    {
        std::swap (groupPlaying, nextGroupPlaying);
        groupList.contentChanged();
    }
    if (nextZonePlaying != zonePlaying)
    {
        std::swap (zonePlaying, nextZonePlaying);
        zoneList.contentChanged();
    }
}

//==============================================================================
void GroupsPanel::selectGroupRange (int row, bool extend, bool toggle)
{
    if (row < 0 || row >= (int) groupOrder.size())
        return;
    const auto& id = groupOrder[(size_t) row];
    std::vector<juce::String> next;

    if (extend && groupAnchor >= 0 && groupAnchor < (int) groupOrder.size())
    {
        next.push_back (id);
        const auto lo = std::min (groupAnchor, row), hi = std::max (groupAnchor, row);
        for (int r = lo; r <= hi; ++r)
            if (r != row)
                next.push_back (groupOrder[(size_t) r]);
    }
    else if (toggle)
    {
        next = model.selectedGroups();
        if (holds (next, id))
            next.erase (std::remove (next.begin(), next.end(), id), next.end());
        else
            next.insert (next.begin(), id);
        groupAnchor = row;
    }
    else
    {
        next = { id };
        groupAnchor = row;
    }
    model.selectGroups (std::move (next));
}

void GroupsPanel::clickGroup (int row, int column, const juce::ModifierKeys& mods)
{
    if (column == gMute || column == gSolo)
    {
        column == gMute ? toggleMute (groupOrder[(size_t) row]) : toggleSolo (groupOrder[(size_t) row]);
        return;
    }
    selectGroupRange (row, mods.isShiftDown(), mods.isCommandDown() || mods.isCtrlDown());
}

void GroupsPanel::selectZoneRange (int row, bool extend, bool toggle)
{
    if (row < 0 || row >= (int) zoneOrder.size())
        return;
    const auto& id = zoneOrder[(size_t) row];
    std::vector<juce::String> next;

    if (extend && zoneAnchor >= 0 && zoneAnchor < (int) zoneOrder.size())
    {
        next.push_back (id);
        const auto lo = std::min (zoneAnchor, row), hi = std::max (zoneAnchor, row);
        for (int r = lo; r <= hi; ++r)
            if (r != row)
                next.push_back (zoneOrder[(size_t) r]);
    }
    else if (toggle)
    {
        next = model.selectedZones();
        if (holds (next, id))
            next.erase (std::remove (next.begin(), next.end(), id), next.end());
        else
            next.insert (next.begin(), id);
        zoneAnchor = row;
    }
    else
    {
        next = { id };
        zoneAnchor = row;
    }
    model.selectZones (std::move (next));
}

void GroupsPanel::clickZone (int row, const juce::ModifierKeys& mods)
{
    selectZoneRange (row, mods.isShiftDown(), mods.isCommandDown() || mods.isCtrlDown());
}

void GroupsPanel::beginShift (bool groupsList, int row, int column)
{
    if (groupsList)
    {
        auto groups = model.selectedGroups();
        if (! holds (groups, groupOrder[(size_t) row]))
            groups = { groupOrder[(size_t) row] };
        shiftZones = ge::zonesOfGroups (model.instrument(), groups);
        shiftField = column == gVel ? ge::Field::velocity : ge::Field::keys;
        model.beginGesture (shiftField == ge::Field::velocity ? "Move group velocities" : "Move groups");
        return;
    }

    shiftZones = model.selectedZones();
    if (! holds (shiftZones, zoneOrder[(size_t) row]))
        shiftZones = { zoneOrder[(size_t) row] };
    shiftField = column == zRoot ? ge::Field::root : column == zVel ? ge::Field::velocity : ge::Field::keys;
    model.beginGesture (shiftField == ge::Field::root ? "Move zone roots" : shiftField == ge::Field::velocity ? "Move zone velocities" : "Move zones");
}

//==============================================================================
void GroupsPanel::addGroup()
{
    juce::String added;
    const auto* f = focus();
    const auto after = f != nullptr ? model.instrument().groupIndex (f->id) : -1;
    if (model.edit ("Add group", [&] (Instrument& i) { added = ge::addGroup (i, rng, after); }) && added.isNotEmpty())
        model.selectGroups ({ added });
}

void GroupsPanel::duplicateSelected()
{
    const auto ids = targets();
    if (ids.empty())
        return;
    std::vector<juce::String> copies;
    if (model.edit (ids.size() > 1 ? "Duplicate groups" : "Duplicate group",
                    [&] (Instrument& i) { copies = ge::duplicateGroups (i, ids, rng); })
        && ! copies.empty())
        model.selectGroups (copies);
}

void GroupsPanel::deleteSelected()
{
    const auto ids = targets();
    if (ids.empty())
        return;

    // The row after the last deleted one, else before the first, keeps the selection in place.
    juce::String next;
    const auto& inst = model.instrument();
    for (int i = 0; i < (int) inst.groups.size(); ++i)
        if (holds (ids, inst.groups[(size_t) i].id))
        {
            for (int j = i + 1; j < (int) inst.groups.size() && next.isEmpty(); ++j)
                if (! holds (ids, inst.groups[(size_t) j].id))
                    next = inst.groups[(size_t) j].id;
            for (int j = i - 1; j >= 0 && next.isEmpty(); --j)
                if (! holds (ids, inst.groups[(size_t) j].id))
                    next = inst.groups[(size_t) j].id;
        }

    if (model.edit (ids.size() > 1 ? "Delete groups" : "Delete group", [&] (Instrument& i) { ge::deleteGroups (i, ids); }))
        model.selectGroups (next.isEmpty() ? std::vector<juce::String> {} : std::vector<juce::String> { next });
}

void GroupsPanel::deleteSelectedZones()
{
    const auto ids = model.selectedZones();
    if (! ids.empty())
        model.edit (ids.size() > 1 ? "Delete zones" : "Delete zone", [&] (Instrument& i) { ge::deleteZones (i, ids); });
}

void GroupsPanel::askRename()
{
    const auto* g = focus();
    if (g == nullptr || openDialog == nullptr)
        return;

    myzel::workbench::Dialog::Options o;
    o.title = "Rename group";
    o.message = "The group's name shows in the lists, the breadcrumb and the map.";
    o.withTextField = true;
    o.initialText = g->name;
    o.confirmLabel = "Rename";
    o.onConfirm = [safe = juce::Component::SafePointer<GroupsPanel> (this), id = g->id] (const juce::String& text) -> juce::String
    {
        if (text.trim().isEmpty())
            return "A group needs a name.";
        if (safe != nullptr)
            safe->model.edit ("Rename group", [&] (Instrument& i) { ge::renameGroup (i, id, text); });
        return {};
    };
    openDialog (std::move (o));
}

void GroupsPanel::toggleMute (const juce::String& groupId)
{
    const auto* g = model.findGroup (groupId);
    if (g == nullptr)
        return;
    const auto on = ! g->mute;
    const auto ids = holds (model.selectedGroups(), groupId) ? model.selectedGroups() : std::vector<juce::String> { groupId };
    model.edit (on ? "Mute group" : "Unmute group", [&] (Instrument& i) { ge::forGroups (i, ids, [on] (Group& x) { x.mute = on; }); });
}

void GroupsPanel::toggleSolo (const juce::String& groupId)
{
    const auto* g = model.findGroup (groupId);
    if (g == nullptr)
        return;
    const auto on = ! g->solo;
    const auto ids = holds (model.selectedGroups(), groupId) ? model.selectedGroups() : std::vector<juce::String> { groupId };
    model.edit (on ? "Solo group" : "Unsolo group", [&] (Instrument& i) { ge::forGroups (i, ids, [on] (Group& x) { x.solo = on; }); });
}

//==============================================================================
juce::PopupMenu GroupsPanel::groupMenu()
{
    juce::PopupMenu m;
    const auto* g = focus();
    const auto several = targets().size() > 1;
    m.addItem ("Add group", true, false, action (this, [] (GroupsPanel& p) { p.addGroup(); }));
    m.addItem (several ? "Duplicate groups" : "Duplicate", g != nullptr, false, action (this, [] (GroupsPanel& p) { p.duplicateSelected(); }));
    m.addItem ("Rename...", g != nullptr && ! several, false, action (this, [] (GroupsPanel& p) { p.askRename(); }));
    m.addItem (several ? "Delete groups" : "Delete", g != nullptr, false, action (this, [] (GroupsPanel& p) { p.deleteSelected(); }));
    m.addSeparator();
    if (g != nullptr)
    {
        const auto id = g->id;
        m.addItem ("Mute", true, g->mute, action (this, [id] (GroupsPanel& p) { p.toggleMute (id); }));
        m.addItem ("Solo", true, g->solo, action (this, [id] (GroupsPanel& p) { p.toggleSolo (id); }));
    }
    return m;
}

juce::PopupMenu GroupsPanel::zoneMenu()
{
    juce::PopupMenu m;
    const auto n = model.selectedZones().size();
    m.addItem (n > 1 ? "Delete " + juce::String ((int) n) + " zones" : juce::String ("Delete zone"), n > 0, false,
               action (this, [] (GroupsPanel& p) { p.deleteSelectedZones(); }));
    if (const auto relink = model.relinkItemText(); relink.isNotEmpty())
    {
        m.addSeparator();
        m.addItem (relink, true, false, action (this, [] (GroupsPanel& p) { p.model.requestRelink(); }));
    }
    return m;
}

juce::PopupMenu GroupsPanel::addRuleMenu()
{
    juce::PopupMenu m;
    const auto* g = focus();
    if (g == nullptr)
        return m;

    m.addItem ("Key switch...", ! g->rules.keySwitch.has_value(), false, action (this, [] (GroupsPanel& p)
    {
        p.askKeys ("Key switch", "C-1", [&p] (int lo, int hi)
        {
            p.editGroups ("Add key switch", [lo, hi] (Group& x) { x.rules.keySwitch = engine::KeySwitchRule { lo, hi, engine::KeySwitchMode::last }; });
        });
    }));
    m.addItem ("Controller range...", (int) g->rules.cc.size() < engine::maxCcRules, false, action (this, [] (GroupsPanel& p)
    {
        myzel::workbench::Dialog::Options o;
        o.title = "Controller range";
        o.message = "The controller's number, then its range: \"64 0-63\" plays the group while the sustain pedal is up.";
        o.withTextField = true;
        o.initialText = "1 0-127";
        o.confirmLabel = "Add";
        o.onConfirm = [safe = juce::Component::SafePointer<GroupsPanel> (&p)] (const juce::String& text) -> juce::String
        {
            const auto words = juce::StringArray::fromTokens (text.replace (enDash, "-").replace (":", " ").replace ("-", " "), " ", {});
            if (words.size() != 3 || ! words[0].containsOnly ("0123456789") || ! words[1].containsOnly ("0123456789") || ! words[2].containsOnly ("0123456789"))
                return "Type the controller and its range, as \"64 0-63\".";
            const auto cc = words[0].getIntValue(), a = words[1].getIntValue(), b = words[2].getIntValue();
            if (cc > 127 || a > 127 || b > 127)
                return "Controllers and values go from 0 to 127.";
            if (safe != nullptr)
                safe->editGroups ("Add controller range", [cc, a, b] (Group& x)
                {
                    if ((int) x.rules.cc.size() < engine::maxCcRules)
                        x.rules.cc.push_back ({ cc, std::min (a, b), std::max (a, b) });
                });
            return {};
        };
        if (p.openDialog != nullptr)
            p.openDialog (std::move (o));
    }));
    m.addItem ("Choke", g->choke.chokeClass == 0 && g->choke.chokedBy == 0, false, action (this, [] (GroupsPanel& p)
    {
        // A new class, the lowest free one, that chokes itself: the open hi-hat that stops the last open hi-hat.
        std::uint32_t used = 0;
        for (const auto& x : p.model.instrument().groups)
            if (x.choke.chokeClass > 0)
                used |= 1u << (x.choke.chokeClass - 1);
        auto c = 1;
        while (c < engine::maxChokeClasses && (used & (1u << (c - 1))) != 0)
            ++c;
        p.editGroups ("Add choke", [c] (Group& x)
        {
            x.choke.chokeClass = c;
            x.choke.chokedBy = 1u << (c - 1);
        });
    }));
    const auto n = (int) targets().size();
    m.addItem (n >= 2 ? "Round robin chain of " + juce::String (n) + " groups" : juce::String ("Round robin chain (select two groups or more)"),
               n >= 2 && n <= engine::maxRoundRobinLength, false,
               action (this, [] (GroupsPanel& p)
    {
        std::vector<juce::String> ordered;
        for (const auto& id : p.groupOrder)
            if (holds (p.targets(), id))
                ordered.push_back (id);
        p.model.edit ("Make round robin chain", [&] (Instrument& i) { ge::makeRoundRobinChain (i, ordered, engine::RoundRobinMode::cycle); });
    }));
    return m;
}

juce::PopupMenu GroupsPanel::ruleMenu (int ruleIndex)
{
    juce::PopupMenu m;
    const auto* g = focus();
    if (g == nullptr || ruleIndex < 0 || ruleIndex >= (int) rules.size())
        return m;

    const auto kind = rules[(size_t) ruleIndex].kind;
    const auto index = rules[(size_t) ruleIndex].index;

    switch (kind)
    {
        case RuleKind::trigger:
        {
            const std::pair<engine::Trigger, const char*> items[] { { engine::Trigger::attack, "Note on" },
                                                                     { engine::Trigger::release, "Release" },
                                                                     { engine::Trigger::first, "First note only" },
                                                                     { engine::Trigger::legato, "Legato only" } };
            for (const auto& [trigger, text] : items)
                m.addItem (text, true, g->rules.trigger == trigger, action (this, [trigger] (GroupsPanel& p)
                           { p.editGroups ("Set trigger", [trigger] (Group& x) { x.rules.trigger = trigger; }); }));
            m.addSeparator();
            const auto on = ! g->rules.releaseIgnoresSustain;
            m.addItem ("Release at key up, pedal or not", g->rules.trigger == engine::Trigger::release, g->rules.releaseIgnoresSustain,
                       action (this, [on] (GroupsPanel& p) { p.editGroups ("Set release trigger", [on] (Group& x) { x.rules.releaseIgnoresSustain = on; }); }));
            break;
        }
        case RuleKind::keySwitch:
        {
            const std::pair<engine::KeySwitchMode, const char*> modes[] { { engine::KeySwitchMode::last, "Last key pressed" },
                                                                           { engine::KeySwitchMode::down, "While a key is held" },
                                                                           { engine::KeySwitchMode::up, "While no key is held" },
                                                                           { engine::KeySwitchMode::previous, "Previous note" } };
            const auto current = g->rules.keySwitch ? g->rules.keySwitch->mode : engine::KeySwitchMode::last;
            for (const auto& [mode, text] : modes)
                m.addItem (text, true, current == mode, action (this, [mode] (GroupsPanel& p)
                {
                    p.editGroups ("Set key switch mode", [mode] (Group& x)
                    {
                        if (x.rules.keySwitch)
                            x.rules.keySwitch->mode = mode;
                    });
                }));
            m.addSeparator();
            const auto initial = g->rules.keySwitch ? ge::keyRange (g->rules.keySwitch->lo, g->rules.keySwitch->hi) : juce::String ("C-1");
            m.addItem ("Keys...", true, false, action (this, [initial] (GroupsPanel& p)
            {
                p.askKeys ("Key switch", initial, [&p] (int lo, int hi)
                {
                    p.editGroups ("Set key switch keys", [lo, hi] (Group& x)
                    {
                        if (! x.rules.keySwitch)
                            x.rules.keySwitch = engine::KeySwitchRule {};
                        x.rules.keySwitch->lo = lo;
                        x.rules.keySwitch->hi = hi;
                    });
                });
            }));
            m.addItem ("Remove", true, false, action (this, [] (GroupsPanel& p)
                       { p.editGroups ("Remove key switch", [] (Group& x) { x.rules.keySwitch.reset(); }); }));
            break;
        }
        case RuleKind::cc:
        {
            const auto cc = index < (int) g->rules.cc.size() ? g->rules.cc[(size_t) index] : engine::CcRule {};
            const std::pair<int, int> presets[] { { 0, 63 }, { 64, 127 }, { 0, 127 } };
            for (const auto& [lo, hi] : presets)
                m.addItem (range (lo, hi), true, cc.lo == lo && cc.hi == hi, action (this, [index, lo, hi] (GroupsPanel& p)
                {
                    p.editGroups ("Set controller range", [index, lo, hi] (Group& x)
                    {
                        if (index < (int) x.rules.cc.size())
                        {
                            x.rules.cc[(size_t) index].lo = lo;
                            x.rules.cc[(size_t) index].hi = hi;
                        }
                    });
                }));
            m.addItem ("Range...", true, false, action (this, [index, cc] (GroupsPanel& p)
            {
                p.askNumber ("Controller " + juce::String (cc.cc), "The lowest value that plays the group; the highest stays " + juce::String (cc.hi) + ".",
                             juce::String (cc.lo), 0, cc.hi, [&p, index] (int lo)
                {
                    p.editGroups ("Set controller range", [index, lo] (Group& x)
                    {
                        if (index < (int) x.rules.cc.size())
                            x.rules.cc[(size_t) index].lo = lo;
                    });
                });
            }));
            m.addSeparator();
            m.addItem ("Remove", true, false, action (this, [index] (GroupsPanel& p)
            {
                p.editGroups ("Remove controller range", [index] (Group& x)
                {
                    if (index < (int) x.rules.cc.size())
                        x.rules.cc.erase (x.rules.cc.begin() + index);
                });
            }));
            break;
        }
        case RuleKind::roundRobin:
        {
            const auto& rr = g->rules.roundRobin;
            m.addItem ("Off", true, ! rr.has_value(), action (this, [] (GroupsPanel& p)
                       { p.editGroups ("Remove from round robin", [] (Group& x) { x.rules.roundRobin.reset(); }); }));
            const auto n = (int) targets().size();
            m.addItem ("Chain the " + juce::String (n) + " selected groups", n >= 2 && n <= engine::maxRoundRobinLength, false,
                       action (this, [] (GroupsPanel& p)
            {
                std::vector<juce::String> ordered;
                for (const auto& id : p.groupOrder)
                    if (holds (p.targets(), id))
                        ordered.push_back (id);
                p.model.edit ("Make round robin chain", [&] (Instrument& i) { ge::makeRoundRobinChain (i, ordered, engine::RoundRobinMode::cycle); });
            }));
            if (rr)
            {
                m.addSeparator();
                const auto chain = rr->chain;
                for (const auto mode : { engine::RoundRobinMode::cycle, engine::RoundRobinMode::random })
                    m.addItem (mode == engine::RoundRobinMode::cycle ? "In order" : "At random", true, rr->mode == mode,
                               action (this, [chain, mode] (GroupsPanel& p)
                    {
                        // The mode belongs to the chain: every group in it changes together.
                        p.model.edit ("Set round robin mode", [&] (Instrument& i)
                        {
                            for (auto& x : i.groups)
                                if (x.rules.roundRobin && x.rules.roundRobin->chain == chain)
                                    x.rules.roundRobin->mode = mode;
                        });
                    }));
                juce::PopupMenu positions;
                for (int k = 1; k <= rr->length; ++k)
                    positions.addItem (juce::String (k), true, rr->position == k, action (this, [k] (GroupsPanel& p)
                    {
                        p.editGroups ("Set round robin position", [k] (Group& x)
                        {
                            if (x.rules.roundRobin)
                                x.rules.roundRobin->position = juce::jlimit (1, x.rules.roundRobin->length, k);
                        });
                    }));
                m.addSubMenu ("Position", positions);
            }
            break;
        }
        case RuleKind::choke:
        {
            juce::PopupMenu classes, by;
            for (int c = 0; c <= 16; ++c)
                classes.addItem (c == 0 ? juce::String ("None") : juce::String (c), true, g->choke.chokeClass == c, action (this, [c] (GroupsPanel& p)
                                 { p.editGroups ("Set choke class", [c] (Group& x) { x.choke.chokeClass = c; }); }));
            for (int c = 1; c <= 16; ++c)
            {
                const auto on = ! g->choke.isChokedBy (c);
                by.addItem (juce::String (c), true, ! on, action (this, [c, on] (GroupsPanel& p)
                {
                    p.editGroups ("Set choked by", [c, on] (Group& x)
                    {
                        const auto bit = 1u << (c - 1);
                        x.choke.chokedBy = on ? (x.choke.chokedBy | bit) : (x.choke.chokedBy & ~bit);
                    });
                }));
            }
            m.addSubMenu ("Class", classes);
            m.addSubMenu ("Stopped by", by);
            const auto release = ! g->choke.fadeIsRelease;
            m.addItem ("Stopped into its release", true, g->choke.fadeIsRelease, action (this, [release] (GroupsPanel& p)
                       { p.editGroups ("Set choke fade", [release] (Group& x) { x.choke.fadeIsRelease = release; }); }));
            m.addSeparator();
            m.addItem ("Remove", true, false, action (this, [] (GroupsPanel& p)
            {
                p.editGroups ("Remove choke", [] (Group& x)
                {
                    x.choke.chokeClass = 0;
                    x.choke.chokedBy = 0;
                });
            }));
            break;
        }
        case RuleKind::voices:
        {
            for (const auto n : { 0, 1, 2, 4, 8, 16, 32, 64 })
                m.addItem (n == 0 ? juce::String ("No limit") : juce::String (n), true, g->voiceLimit == n, action (this, [n] (GroupsPanel& p)
                           { p.editGroups ("Set voice limit", [n] (Group& x) { x.voiceLimit = n; }); }));
            m.addSeparator();
            const auto current = juce::String (g->voiceLimit);
            m.addItem ("Type a number...", true, false, action (this, [current] (GroupsPanel& p)
            {
                p.askNumber ("Voice limit", "The most voices the group plays at once, 1 to 256; 0 for no limit.", current, 0, engine::maxPolyphony,
                             [&p] (int n) { p.editGroups ("Set voice limit", [n] (Group& x) { x.voiceLimit = n; }); });
            }));
            break;
        }
        case RuleKind::output:
            for (int o = 0; o < engine::numOutputBuses; ++o)
                m.addItem (outputText (o), true, g->output == o, action (this, [o] (GroupsPanel& p)
                           { p.editGroups ("Set group output", [o] (Group& x) { x.output = o; }); }));
            break;
        case RuleKind::crossfade:
        {
            m.addSectionHeader ("Curve");
            const std::pair<engine::CrossfadeCurve, const char*> curves[] { { engine::CrossfadeCurve::equalPower, "Equal power" },
                                                                             { engine::CrossfadeCurve::linearGain, "Linear" },
                                                                             { engine::CrossfadeCurve::linearDb, "Linear dB" } };
            for (const auto& [curve, text] : curves)
                m.addItem (text, true, g->crossfadeCurve == curve, action (this, [curve] (GroupsPanel& p)
                           { p.editGroups ("Set crossfade curve", [curve] (Group& x) { x.crossfadeCurve = curve; }); }));
            m.addSectionHeader ("Moves with");
            const auto source = [this, g] (const juce::String& text, engine::CrossfadeSource s, int number)
            {
                juce::PopupMenu::Item item (text);
                item.isTicked = g->crossfadeSource == s && (s == engine::CrossfadeSource::velocity || g->crossfadeNumber == number);
                item.action = action (this, [s, number] (GroupsPanel& p)
                {
                    p.editGroups ("Set crossfade source", [s, number] (Group& x)
                    {
                        x.crossfadeSource = s;
                        x.crossfadeNumber = number;
                    });
                });
                return item;
            };
            m.addItem (source ("Velocity", engine::CrossfadeSource::velocity, 0));
            m.addItem (source ("Mod wheel (CC 1)", engine::CrossfadeSource::cc, 1));
            m.addItem (source ("Expression (CC 11)", engine::CrossfadeSource::cc, 11));
            if (g->crossfadeSource == engine::CrossfadeSource::cc && g->crossfadeNumber != 1 && g->crossfadeNumber != 11)
                m.addItem (source ("CC " + juce::String (g->crossfadeNumber), engine::CrossfadeSource::cc, g->crossfadeNumber));
            juce::PopupMenu macros;
            const auto& names = model.instrument().macroNames;
            for (int k = 1; k <= engine::numMacros; ++k)
                macros.addItem (source (juce::String (k) + "  " + names[(size_t) k - 1], engine::CrossfadeSource::macro, k));
            m.addSubMenu ("Macro", macros, true, nullptr, g->crossfadeSource == engine::CrossfadeSource::macro);
            break;
        }
    }
    return m;
}

void GroupsPanel::showRuleMenu (int ruleIndex)
{
    if (showMenu != nullptr && ruleIndex >= 0 && ruleIndex < (int) rules.size())
        showMenu (*rules[(size_t) ruleIndex].row, ruleMenu (ruleIndex), [] (int) {});
}

void GroupsPanel::askKeys (const juce::String& title, const juce::String& initial, std::function<void (int, int)> apply)
{
    if (openDialog == nullptr)
        return;
    myzel::workbench::Dialog::Options o;
    o.title = title;
    o.message = "A key or a range of keys, as \"C-1\" or \"C-1-E-1\" (middle C is C3), or as numbers, \"0-4\".";
    o.withTextField = true;
    o.initialText = initial;
    o.confirmLabel = "Set";
    o.onConfirm = [apply = std::move (apply)] (const juce::String& text) -> juce::String
    {
        const auto keys = ge::parseKeyRange (text);
        if (! keys)
            return "Type a key, as \"C-1\", or a range, as \"C-1-E-1\".";
        apply (keys->first, keys->second);
        return {};
    };
    openDialog (std::move (o));
}

void GroupsPanel::askNumber (const juce::String& title, const juce::String& message, const juce::String& initial, int lo, int hi,
                             std::function<void (int)> apply)
{
    if (openDialog == nullptr)
        return;
    myzel::workbench::Dialog::Options o;
    o.title = title;
    o.message = message;
    o.withTextField = true;
    o.initialText = initial;
    o.confirmLabel = "Set";
    o.onConfirm = [apply = std::move (apply), lo, hi] (const juce::String& text) -> juce::String
    {
        const auto s = text.trim();
        if (s.isEmpty() || ! s.containsOnly ("0123456789") || s.getIntValue() < lo || s.getIntValue() > hi)
            return "Type a whole number from " + juce::String (lo) + " to " + juce::String (hi) + ".";
        apply (s.getIntValue());
        return {};
    };
    openDialog (std::move (o));
}

} // namespace agate::ui
