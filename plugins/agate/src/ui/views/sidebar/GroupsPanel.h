#pragma once

#include "common/ui/workbench/Dialog.h"
#include "ui/EditorModel.h"
#include "ui/views/sidebar/GroupsEdits.h"
#include "ui/views/sidebar/SidebarList.h"
#include "ui/views/sidebar/SidebarParts.h"

#include <unordered_map>

namespace agate::ui
{

/**
    The sidebar's Groups mode (src/ui/DESIGN.md, Sidebar): the groups as a sortable list (number and colour, name, keys,
    velocities, mute, solo), the rules of the selected groups under it, and their zones (name, root, keys, velocities).
    Every edit is one undo step (EditorModel::edit), a drag on a range one gesture; an edit of several selected groups or
    zones applies to each, a drag moves each by the same steps. The selection is the model's; the sort is the list's own.
*/
class GroupsPanel final : public juce::Component
{
public:
    explicit GroupsPanel (EditorModel&);

    void modelChanged (unsigned changes);
    void frame();

    std::function<void (juce::Component&, juce::PopupMenu, std::function<void (int)>)> showMenu;
    std::function<void (myzel::workbench::Dialog::Options)> openDialog;

    /** The groups and zones in the order the lists show them. */
    const std::vector<juce::String>& groupRows() const noexcept { return groupOrder; }
    const std::vector<juce::String>& zoneRows() const noexcept { return zoneOrder; }

    RowList& getGroupList() noexcept { return groupList; }
    RowList& getZoneList() noexcept { return zoneList; }
    ToolButton& getAddRule() noexcept { return addRule; }
    int numRuleRows() const noexcept { return (int) rules.size(); }
    RuleRow& getRuleRow (int i) noexcept { return *rules[(size_t) i].row; }

    /** The menus, as the snapshots draw them and the self-test chooses from them. */
    juce::PopupMenu groupMenu();
    juce::PopupMenu zoneMenu();
    juce::PopupMenu addRuleMenu();
    juce::PopupMenu ruleMenu (int ruleIndex);

    /** The edits the buttons, keys and menus make (each one undo step). */
    void addGroup();
    void duplicateSelected();
    void deleteSelected();
    void deleteSelectedZones();
    void askRename();
    void toggleMute (const juce::String& groupId);
    void toggleSolo (const juce::String& groupId);

    /** The list's columns. */
    enum GroupColumn { gNumber, gName, gKeys, gVel, gMute, gSolo };
    enum ZoneColumn { zName, zRoot, zKeys, zVel };

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

private:
    enum class RuleKind { trigger, keySwitch, cc, roundRobin, choke, voices, output, crossfade };
    struct Rule
    {
        RuleKind kind;
        int index = 0;
        std::unique_ptr<RuleRow> row;
    };

    std::vector<juce::String> targets() const;
    const engine::Group* focus() const { return model.focusGroup(); }
    bool editGroups (const juce::String& name, const std::function<void (engine::Group&)>& change);

    void rebuild();
    void rebuildRules();
    juce::String rulesSignature() const;
    void paintGroupRow (juce::Graphics&, int row, juce::Rectangle<int> area);
    void paintZoneRow (juce::Graphics&, int row, juce::Rectangle<int> area);
    void clickGroup (int row, int column, const juce::ModifierKeys&);
    void clickZone (int row, const juce::ModifierKeys&);
    void selectGroupRange (int row, bool extend, bool toggle);
    void selectZoneRange (int row, bool extend, bool toggle);
    void beginShift (bool groupsList, int row, int column);
    void showRuleMenu (int ruleIndex);
    void askKeys (const juce::String& title, const juce::String& initial, std::function<void (int, int)> apply);
    void askNumber (const juce::String& title, const juce::String& message, const juce::String& initial, int lo, int hi,
                    std::function<void (int)> apply);
    void layoutRules();

    EditorModel& model;
    juce::SharedResourcePointer<Fonts> fonts;
    juce::Random rng;

    RowList groupList { "Groups" }, zoneList { "Zones" };
    ToolButton addRule { "Add rule", Icon::none, "+ Rule" };
    juce::Viewport ruleView;
    juce::Component ruleContent;
    std::vector<Rule> rules;
    juce::String shownRules, ruleTitle;

    std::vector<juce::String> groupOrder, zoneOrder;
    std::vector<int> zoneGroupIndex;        // the group of each zone row, as an index into the instrument
    int groupSort = -1, zoneSort = -1;
    bool groupAscending = true, zoneAscending = true;
    int groupAnchor = -1, zoneAnchor = -1;
    juce::String shownFocusGroup, shownFocusZone;
    bool titleHelpShown = false;
    std::uint64_t builtRevision = 0;

    // The playing marks: which rows have a voice now, compared every frame.
    std::unordered_map<engine::Handle, std::pair<int, int>> rowsOfHandle;   // zone handle → (group row, zone row or −1)
    std::vector<char> groupPlaying, zonePlaying, nextGroupPlaying, nextZonePlaying;

    std::vector<juce::String> shiftZones;
    groupsEdit::Field shiftField = groupsEdit::Field::keys;

    juce::Rectangle<int> titleArea;
};

} // namespace agate::ui
