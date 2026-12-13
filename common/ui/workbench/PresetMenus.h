#pragma once

#include "common/ui/workbench/Dialog.h"
#include "common/ui/workbench/EditorShell.h"
#include "common/ui/workbench/Header.h"

namespace myzel::workbench
{

/**
    The kit Header's menus for an editor that keeps presets: the preset list by category with Save, Save as,
    Rename and Delete (their dialogs in the editor's Dialog), A/B's copy, and ⚙ from the shell. Declared
    after the controller, the header and the dialog, so it goes first.
*/
class PresetMenus
{
public:
    struct Options
    {
        juce::String saveAsMessage;     // the Save as dialog's sentence: where the preset goes, what stays out
        bool statusLine = false;        // saves and copies flash there; without one only a failed save says so, in a dialog
    };

    PresetMenus (EditorShell&, Header&, Controller&, Dialog&, Options);
    ~PresetMenus();

    juce::PopupMenu presetMenu() const;
    void performPresetItem (int itemId);
    juce::PopupMenu abMenu() const;
    void performAbItem (int itemId);

    static constexpr int abCopyItem = 500;
    static constexpr int saveAsItem = 10001, saveItem = 10002, renameItem = 10003, deleteItem = 10004;

private:
    void savePresetAs();
    void report (const juce::String& title, const juce::String& message, bool failed);

    Controller& controller;
    Dialog& dialog;
    Options options;

    JUCE_DECLARE_NON_COPYABLE (PresetMenus)
};

} // namespace myzel::workbench
