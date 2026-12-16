#include "common/ui/workbench/PresetMenus.h"

#include "common/ui/workbench/Widgets.h"

namespace myzel::workbench
{

PresetMenus::PresetMenus (EditorShell& shell, Header& header, Controller& c, Dialog& d, Options o)
    : controller (c),
      dialog (d),
      options (std::move (o))
{
    header.onPresetMenu = [this, &shell, &header] { shell.showMenu (header.getPresetName(), presetMenu(), [this] (int r) { performPresetItem (r); }); };
    header.onSettingsMenu = [&shell, &header] { shell.showMenu (header.getSettings(), shell.settingsMenu(), [&shell] (int r) { shell.performSettingsItem (r); }); };
    header.onAbMenu = [this, &shell, &header]
    {
        auto m = abMenu();
        juce::PopupMenu manual;
        if (addManualItem (manual, header.getAb(), header.getAb().getHelp()))
        {
            m.addSeparator();
            for (juce::PopupMenu::MenuItemIterator it (manual); it.next();)
                m.addItem (it.getItem());
        }
        shell.showMenu (header.getAb(), std::move (m), [this] (int r) { performAbItem (r); });
    };
    controller.getPresets().onChange = [&header] { header.update(); };
}

PresetMenus::~PresetMenus()
{
    controller.getPresets().onChange = nullptr;
}

void PresetMenus::report (const juce::String& title, const juce::String& message, bool failed)
{
    if (options.statusLine)
    {
        controller.flash (title, message);
        return;
    }

    if (! failed)
        return;

    Dialog::Options o;
    o.title = title + " not saved";
    o.message = message;
    o.confirmLabel = "Close";
    o.withCancel = false;
    dialog.open (o);
}

juce::PopupMenu PresetMenus::presetMenu() const
{
    auto& pm = controller.getPresets();
    const auto& entries = pm.getEntries();
    const auto current = pm.getCurrentIndex();

    juce::PopupMenu m;
    juce::String category;

    for (int i = 0; i < (int) entries.size(); ++i)
    {
        const auto& e = entries[(size_t) i];
        const auto c = e.isFactory ? e.category : juce::String ("User");

        if (c != category)
        {
            m.addSectionHeader (c.isEmpty() ? juce::String ("Factory") : c);
            category = c;
        }

        m.addItem (i + 1, e.name, true, i == current);
    }

    m.addSeparator();
    if (pm.isCurrentUserPreset() && pm.isModified())
        m.addItem (saveItem, "Save");
    m.addItem (saveAsItem, "Save as...");
    m.addItem (renameItem, "Rename...", pm.isCurrentUserPreset() && current >= 0);
    m.addItem (deleteItem, "Delete...", pm.isCurrentUserPreset() && current >= 0);
    return m;
}

void PresetMenus::performPresetItem (int id)
{
    auto& pm = controller.getPresets();
    const auto current = pm.getCurrentIndex();

    if (id >= 1 && id <= (int) pm.getEntries().size())
    {
        pm.load (id - 1);
        return;
    }

    if (id == saveItem && current >= 0)
    {
        const auto result = pm.saveUserPreset (pm.getCurrentName());
        report ("Preset", result.wasOk() ? "Saved " + pm.getCurrentName() : result.getErrorMessage(), result.failed());
    }
    else if (id == saveAsItem)
    {
        savePresetAs();
    }
    else if (id == renameItem && current >= 0)
    {
        Dialog::Options o;
        o.title = "Rename preset";
        o.message = "A new name for " + pm.getCurrentName() + ".";
        o.withTextField = true;
        o.initialText = pm.getCurrentName();
        o.confirmLabel = "Rename";
        o.onConfirm = [this, current] (const juce::String& name) -> juce::String
        {
            if (name.isEmpty())
                return "A preset needs a name.";
            const auto r = controller.getPresets().renameUserPreset (current, name);
            return r.wasOk() ? juce::String() : r.getErrorMessage();
        };
        dialog.open (o);
    }
    else if (id == deleteItem && current >= 0)
    {
        Dialog::Options o;
        o.title = "Delete preset";
        o.message = "Delete " + pm.getCurrentName() + "? Its file is removed from your user preset folder.";
        o.confirmLabel = "Delete";
        o.onConfirm = [this, current] (const juce::String&) -> juce::String
        {
            const auto r = controller.getPresets().deleteUserPreset (current);
            return r.wasOk() ? juce::String() : r.getErrorMessage();
        };
        dialog.open (o);
    }
}

void PresetMenus::savePresetAs()
{
    auto& pm = controller.getPresets();

    Dialog::Options o;
    o.title = "Save preset";
    o.message = options.saveAsMessage;
    o.withTextField = true;
    o.initialText = pm.isCurrentUserPreset() ? pm.getCurrentName() : juce::String();
    o.confirmLabel = "Save";
    o.onConfirm = [this] (const juce::String& name) -> juce::String
    {
        auto& presets = controller.getPresets();

        if (name.isEmpty())
            return "A preset needs a name.";

        if (presets.userPresetExists (name))
        {
            Dialog::Options replace;
            replace.title = "Replace preset";
            replace.message = name + " exists. Replace it with the current sound?";
            replace.confirmLabel = "Replace";
            replace.onConfirm = [this, name] (const juce::String&) -> juce::String
            {
                const auto r = controller.getPresets().saveUserPreset (name);
                return r.wasOk() ? juce::String() : r.getErrorMessage();
            };
            dialog.open (replace);
            return {};
        }

        const auto r = presets.saveUserPreset (name);
        return r.wasOk() ? juce::String() : r.getErrorMessage();
    };
    dialog.open (o);
}

juce::PopupMenu PresetMenus::abMenu() const
{
    juce::PopupMenu m;
    m.addItem (abCopyItem, controller.getAb().getActiveSlot() == 0 ? "Copy A to B" : "Copy B to A");
    return m;
}

void PresetMenus::performAbItem (int id)
{
    if (id != abCopyItem)
        return;

    // The slots are UI state, as the family's A/B keeps them: a copy is no undo step.
    auto& ab = controller.getAb();
    ab.copyActiveToOther();
    if (options.statusLine)
        controller.flash ("A/B", ab.getActiveSlot() == 0 ? "Copied A to B" : "Copied B to A");
}

} // namespace myzel::workbench
