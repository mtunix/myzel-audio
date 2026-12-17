#include "common/ui/HeaderBar.h"

#include "common/plugin/StartWet.h"
#include "common/ui/KitLookAndFeel.h"
#include "common/ui/Theme.h"

namespace myzel::ui
{

namespace
{
    constexpr float keyHeight = 28.0f;
    constexpr float scales[] = { 0.75f, 1.0f, 1.25f, 1.5f, 1.75f, 2.0f };

    enum MenuIds
    {
        presetBase = 1,          // + entry index
        saveAsId = 10000,
        overwriteId,
        renameId,
        deleteId,
        revealId,
        rescanId,
        mixLockId = HeaderBar::mixLockItemId,
        startWetBase = HeaderBar::startWetItemId,
        scaleBase = 20000       // + index into scales
    };
}

HeaderBar::HeaderBar (plugin::PresetHost& h, plugin::PresetManager& pm, plugin::AbCompare& abCompare, InlineDialog& d, HeaderConfig c)
    : host (h),
      presets (pm),
      ab (abCompare),
      dialog (d),
      config (std::move (c))
{
    for (auto* b : std::initializer_list<juce::Component*> { &prevButton, &presetDisplay, &nextButton, &bypassButton, &slotA, &slotB,
                                                             &copyButton, &undoButton, &redoButton, &settingsButton })
        addAndMakeVisible (b);

    if (config.hasViews)
    {
        addAndMakeVisible (panelViewButton);
        addAndMakeVisible (studioViewButton);
    }

    addChildComponent (saveButton);   // over the right end of the preset field, only with unsaved changes

    setTip (bypassButton, config.bypassTooltip);
    bypassButton.setTitle ("Bypass");
    bypassButton.setClickingTogglesState (false);

    // Not undoable on purpose: bypass is for listening, not part of the sound.
    bypassAttachment = std::make_unique<juce::ParameterAttachment> (
        *host.getState().getParameter (config.bypassId),
        [this] (float v)
        {
            bypassButton.setLit (v >= 0.5f);
            bypassButton.setToggleState (v >= 0.5f, juce::dontSendNotification);
            bypassButton.setDescription (v >= 0.5f ? config.bypassedText : config.activeText);
        });
    bypassButton.setCaution (true);
    bypassAttachment->sendInitialUpdate();
    bypassButton.onClick = [this] { bypassAttachment->setValueAsCompleteGesture (bypassButton.isLit() ? 0.0f : 1.0f); };

    const auto compare = juce::String ("A and B hold two versions of your sound to compare.");
    setTip (prevButton, "Previous preset");
    setTip (nextButton, "Next preset");
    // The kit's keys name their manual entries the same in every plugin: each family map links ab, save and view.
    setTip (slotA, Tip ("Switch to A.").withTitle ("A").withContext (compare).withManual ("ab"));
    setTip (slotB, Tip ("Switch to B.").withTitle ("B").withContext (compare).withManual ("ab"));
    setTip (copyButton, Tip ("Copy the version you're hearing to the other slot.").withTitle ("Copy").withContext (compare).withManual ("ab"));
    setTip (undoButton, "Undo");
    setTip (redoButton, "Redo");
    setTip (settingsButton, config.settingsTooltip);
    settingsButton.setTitle ("Settings");
    setTip (saveButton, Tip ("Save your changes.").withTitle ("Save")
                            .withContext ("Factory presets can't be overwritten, so you'll be asked for a new name.")
                            .withManual ("save"));
    saveButton.setTitle ("Save preset");
    saveButton.setLit (true);
    panelViewButton.setSegment (HeaderButton::Segment::left);
    studioViewButton.setSegment (HeaderButton::Segment::right);
    const auto lastUsed = juce::String ("New instances open in the view you used last.");
    setTip (panelViewButton, Tip ("Switch to the hardware-style panel.").withTitle ("Panel view").withContext (lastUsed).withManual ("view"));
    setTip (studioViewButton, Tip ("Switch to the studio view: every control on one screen, with exact values and meters.")
                                  .withTitle ("Studio view")
                                  .withContext (lastUsed)
                                  .withManual ("view"));
    panelViewButton.setTitle ("Panel view");
    studioViewButton.setTitle ("Studio view");
    slotA.setTitle ("Compare slot A");
    slotB.setTitle ("Compare slot B");
    copyButton.setTitle ("Copy to other compare slot");

    prevButton.onClick = [this] { presets.step (-1); refresh(); };
    nextButton.onClick = [this] { presets.step (1); refresh(); };
    presetDisplay.onClick = [this] { showPresetMenu(); };
    slotA.onClick = [this] { ab.selectSlot (0); refresh(); };
    slotB.onClick = [this] { ab.selectSlot (1); refresh(); };
    copyButton.onClick = [this] { ab.copyActiveToOther(); refresh(); };
    undoButton.onClick = [this] { host.getUndoManager().undo(); refresh(); };
    redoButton.onClick = [this] { host.getUndoManager().redo(); refresh(); };
    saveButton.onClick = [this] { saveCurrent(); };
    settingsButton.onClick = [this] { showSettingsMenu(); };

    auto chooseView = [this] (ViewMode m)
    {
        if (onViewChosen != nullptr)
            onViewChosen (m);
    };
    panelViewButton.onClick = [chooseView] { chooseView (ViewMode::panel); };
    studioViewButton.onClick = [chooseView] { chooseView (ViewMode::studio); };

    refresh();
}

HeaderBar::~HeaderBar() = default;

void HeaderBar::setView (ViewMode mode)
{
    view = mode;
    panelViewButton.setLit (mode == ViewMode::panel);
    studioViewButton.setLit (mode == ViewMode::studio);
}

void HeaderBar::refresh()
{
    presetDisplay.setPreset (presets.getCurrentName(), presets.getCurrentCategory(), presets.isModified());

    if (saveButton.isVisible() != presets.isModified())
    {
        saveButton.setVisible (presets.isModified());
        presetDisplay.setReservedRight (presets.isModified() ? (float) saveButton.getWidth() : 0.0f);
    }

    auto& um = host.getUndoManager();
    undoButton.setEnabled (um.canUndo());
    redoButton.setEnabled (um.canRedo());

    const auto active = ab.getActiveSlot();
    slotA.setLit (active == 0);
    slotB.setLit (active == 1);
    copyButton.setLabel (active == 0 ? juce::String::fromUTF8 ("A\xe2\x86\x92" "B") : juce::String::fromUTF8 ("B\xe2\x86\x92" "A"));
}

void HeaderBar::resized()
{
    background.invalidate();

    const auto y = (getHeight() - keyHeight) * 0.5f;
    auto key = [y] (float x, float w) { return juce::Rectangle<float> (x, y, w, keyHeight).toNearestInt(); };

    // Right to left. The same in both views: nothing moves when the view changes.
    auto x = (float) getWidth() - 16.0f;
    x -= 30.0f; settingsButton.setBounds (key (x, 30.0f));

    if (config.hasViews)
    {
        x -= 12.0f + 60.0f; studioViewButton.setBounds (key (x, 60.0f));
        x -= 54.0f; panelViewButton.setBounds (key (x, 54.0f));
    }

    x -= 22.0f + 28.0f; redoButton.setBounds (key (x, 28.0f));
    x -= 2.0f + 28.0f; undoButton.setBounds (key (x, 28.0f));
    x -= 22.0f + 44.0f; copyButton.setBounds (key (x, 44.0f));
    x -= 4.0f + 28.0f; slotB.setBounds (key (x, 28.0f));
    x -= 2.0f + 28.0f; slotA.setBounds (key (x, 28.0f));
    x -= 22.0f + 64.0f; bypassButton.setBounds (key (x, 64.0f));

    // Preset browser fills the middle.
    const auto right = x - 24.0f;
    const auto left = 168.0f;
    prevButton.setBounds (key (left, 26.0f));
    nextButton.setBounds (key (right - 26.0f, 26.0f));
    presetDisplay.setBounds (juce::Rectangle<float> (left + 30.0f, y - 2.0f, right - left - 60.0f, keyHeight + 4.0f).toNearestInt());

    // SAVE sits inside the preset field, just left of its caret.
    constexpr float saveWidth = 46.0f;
    presetDisplay.setReservedRight (saveWidth);
    saveButton.setBounds (presetDisplay.reservedArea().translated ((float) presetDisplay.getX(), (float) presetDisplay.getY()).toNearestInt());
    presetDisplay.setReservedRight (saveButton.isVisible() ? saveWidth : 0.0f);
}

void HeaderBar::paint (juce::Graphics& g)
{
    background.draw (g, getLocalBounds().toFloat(), [this] (juce::Graphics& lg, juce::Rectangle<float> a, float)
    {
        const auto& pal = Theme::palette();

        // Flat dark rail.
        lg.setGradientFill (juce::ColourGradient (pal.headerTop, 0.0f, a.getY(), pal.headerBottom, 0.0f, a.getBottom(), false));
        lg.fillRect (a);
        lg.setColour (juce::Colour (0x1affffff));
        lg.drawHorizontalLine (0, a.getX(), a.getRight());

        // Bottom edge: the rail overhangs the panel and casts a short shadow onto it (drawn by the panel).
        lg.setColour (juce::Colour (0xff000000));
        lg.drawHorizontalLine ((int) a.getBottom() - 1, a.getX(), a.getRight());

        // The name, set plainly: no emblem, no effects. The version follows it, dimmed, so
        // screenshots and bug reports always say which build they are from.
        const auto nameFont = drawing::tracked (fonts->legend (12.5f), 0.26f);
        const auto& name = config.name;
        lg.setColour (pal.headerLegend);
        lg.setFont (nameFont);
        lg.drawText (name, juce::Rectangle<float> (24.0f, 0.0f, 240.0f, a.getHeight()),
                     juce::Justification::centredLeft, false);

        const auto nameWidth = juce::GlyphArrangement::getStringWidth (nameFont, name);
        lg.setColour (pal.headerLegendDim);
        lg.setFont (drawing::tracked (fonts->label (10.0f), 0.06f));
        lg.drawText ("v" + config.version, juce::Rectangle<float> (24.0f + nameWidth + 8.0f, 1.0f, 80.0f, a.getHeight()),
                     juce::Justification::centredLeft, false);

        // Grooves between groups.
        auto groove = [&lg, &a] (float x)
        {
            lg.setColour (juce::Colour (0xc0000000));
            lg.drawVerticalLine ((int) x, a.getY() + 12.0f, a.getBottom() - 12.0f);
            lg.setColour (juce::Colour (0x14ffffff));
            lg.drawVerticalLine ((int) x + 1, a.getY() + 12.0f, a.getBottom() - 12.0f);
        };

        groove ((float) slotA.getX() - 12.0f);
        groove ((float) bypassButton.getX() - 11.0f);
        groove ((float) undoButton.getX() - 11.0f);
        groove ((float) (config.hasViews ? panelViewButton : settingsButton).getX() - 11.0f);
    });
}

//==============================================================================
juce::PopupMenu::Options HeaderBar::menuOptionsFor (juce::Component& target) const
{
    return ui::menuOptionsFor (target, target.getWidth());
}

void HeaderBar::showPresetMenu()
{
    const auto& entries = presets.getEntries();
    const auto current = presets.getCurrentIndex();

    juce::PopupMenu menu;
    menu.addSectionHeader ("Factory");

    juce::StringArray categories;

    for (const auto& e : entries)
        if (e.isFactory)
            categories.addIfNotAlreadyThere (e.category);

    for (const auto& category : categories)
    {
        juce::PopupMenu sub;
        auto containsCurrent = false;

        for (size_t i = 0; i < entries.size(); ++i)
        {
            if (entries[i].isFactory && entries[i].category == category)
            {
                sub.addItem ((int) i + presetBase, entries[i].name, true, (int) i == current);
                containsCurrent = containsCurrent || (int) i == current;
            }
        }

        menu.addSubMenu (category, sub, true, nullptr, containsCurrent);
    }

    menu.addSectionHeader ("User");
    auto anyUser = false;

    for (size_t i = 0; i < entries.size(); ++i)
    {
        if (! entries[i].isFactory)
        {
            menu.addItem ((int) i + presetBase, entries[i].name, true, (int) i == current);
            anyUser = true;
        }
    }

    if (! anyUser)
        menu.addItem (-1, "No user presets yet", false, false);

    menu.addSeparator();
    menu.addItem (saveAsId, "Save As...");

    const auto isUser = current >= 0 && ! entries[(size_t) current].isFactory;
    menu.addItem (overwriteId, "Save \"" + presets.getCurrentName() + "\"", isUser && presets.isModified());
    menu.addItem (renameId, "Rename...", isUser);
    menu.addItem (deleteId, "Delete...", isUser);
    menu.addSeparator();
    menu.addItem (revealId, "Show Preset Folder");
    menu.addItem (rescanId, "Rescan Presets");

    juce::Component::SafePointer<HeaderBar> safe (this);

    menu.showMenuAsync (menuOptionsFor (presetDisplay), [safe, current] (int result)
    {
        if (safe == nullptr || result == 0)
            return;

        auto& self = *safe;

        if (result >= presetBase && result < saveAsId)
            self.presets.load (result - presetBase);
        else if (result == saveAsId)
            self.promptSaveAs();
        else if (result == overwriteId)
            self.presets.saveUserPreset (self.presets.getCurrentName());
        else if (result == renameId)
            self.promptRename (current);
        else if (result == deleteId)
            self.promptDelete (current);
        else if (result == revealId)
        {
            const auto dir = self.presets.getUserPresetDirectory();
            dir.createDirectory();
            dir.startAsProcess();
        }
        else if (result == rescanId)
            self.presets.scanUserPresets();

        self.refresh();
    });
}

void HeaderBar::promptSaveAs()
{
    InlineDialog::Options o;
    o.title = "Save preset";
    o.message = "Name your preset. It is stored as an XML file in your user preset folder.";
    o.withTextField = true;
    o.initialText = presets.isCurrentUserPreset() ? presets.getCurrentName() : juce::String();
    o.confirmLabel = "Save";

    juce::Component::SafePointer<HeaderBar> safe (this);
    o.onConfirm = [safe] (const juce::String& text) -> juce::String
    {
        if (safe == nullptr)
            return {};

        if (safe->presets.userPresetExists (text.trim()))
            return "A preset called \"" + text.trim() + "\" already exists. Choose another name.";

        const auto result = safe->presets.saveUserPreset (text);
        safe->refresh();
        return result.wasOk() ? juce::String() : result.getErrorMessage();
    };

    dialog.open (std::move (o));
}

void HeaderBar::promptRename (int index)
{
    if (! juce::isPositiveAndBelow (index, (int) presets.getEntries().size()))
        return;

    InlineDialog::Options o;
    o.title = "Rename preset";
    o.message = "Enter a new name for \"" + presets.getEntries()[(size_t) index].name + "\".";
    o.withTextField = true;
    o.initialText = presets.getEntries()[(size_t) index].name;
    o.confirmLabel = "Rename";

    juce::Component::SafePointer<HeaderBar> safe (this);
    o.onConfirm = [safe, index] (const juce::String& text) -> juce::String
    {
        if (safe == nullptr)
            return {};

        const auto result = safe->presets.renameUserPreset (index, text);
        safe->refresh();
        return result.wasOk() ? juce::String() : result.getErrorMessage();
    };

    dialog.open (std::move (o));
}

void HeaderBar::promptDelete (int index)
{
    if (! juce::isPositiveAndBelow (index, (int) presets.getEntries().size()))
        return;

    InlineDialog::Options o;
    o.title = "Delete preset";
    o.message = "Delete \"" + presets.getEntries()[(size_t) index].name + "\"? The file is removed from disk.";
    o.confirmLabel = "Delete";
    o.destructive = true;

    juce::Component::SafePointer<HeaderBar> safe (this);
    o.onConfirm = [safe, index] (const juce::String&) -> juce::String
    {
        if (safe == nullptr)
            return {};

        const auto result = safe->presets.deleteUserPreset (index);
        safe->refresh();
        return result.wasOk() ? juce::String() : result.getErrorMessage();
    };

    dialog.open (std::move (o));
}

void HeaderBar::saveCurrent()
{
    if (presets.isCurrentUserPreset())
    {
        const auto result = presets.saveUserPreset (presets.getCurrentName());

        if (result.failed())
        {
            InlineDialog::Options o;
            o.title = "Could not save";
            o.message = result.getErrorMessage();
            o.confirmLabel = "OK";
            dialog.open (std::move (o));
        }

        refresh();
        return;
    }

    // Factory presets are read-only: save the changes under a new name.
    promptSaveAs();
}

juce::PopupMenu HeaderBar::settingsMenu() const
{
    const auto current = getScale != nullptr ? getScale() : 1.0f;

    juce::PopupMenu menu;

    if (config.addSettings != nullptr)
        config.addSettings (menu);

    if (presets.canLockMix())
    {
        menu.addSectionHeader ("Presets");
        menu.addItem (mixLockId, config.mixLockLabel, true, presets.isMixLocked());

        if (config.startWet)
        {
            using plugin::StartWetMode;
            const auto chosen = plugin::startWetPreference::get (presets.getPluginName());

            juce::PopupMenu startWet;
            for (const auto& [mode, label] : { std::pair (StartWetMode::onReturnTracks, "On return tracks"),
                                               std::pair (StartWetMode::always, "Always"),
                                               std::pair (StartWetMode::never, "Never") })
                startWet.addItem (startWetBase + (int) mode, label, true, mode == chosen);

            menu.addSubMenu ("Start Wet", startWet);
        }
    }

    menu.addSectionHeader ("Window size");

    for (int i = 0; i < (int) std::size (scales); ++i)
        menu.addItem (scaleBase + i, juce::String (juce::roundToInt (scales[i] * 100.0f)) + " %", true,
                      std::abs (scales[i] - current) < 0.01f);

    menu.addSeparator();
    menu.addItem (-1, config.productName + " v" + config.version + " by Myzel Audio", false, false);
    return menu;
}

void HeaderBar::performSettingsItem (int itemId)
{
    if (itemId == mixLockId)
    {
        presets.setMixLocked (! presets.isMixLocked());
        return;
    }

    if (config.startWet && itemId >= startWetBase && itemId <= startWetBase + (int) plugin::StartWetMode::never)
    {
        plugin::startWetPreference::set (presets.getPluginName(), static_cast<plugin::StartWetMode> (itemId - startWetBase));
        return;
    }

    if (itemId < scaleBase || itemId >= scaleBase + (int) std::size (scales) || onScaleChosen == nullptr)
        return;

    onScaleChosen (scales[itemId - scaleBase]);
}

void HeaderBar::showSettingsMenu()
{
    juce::Component::SafePointer<HeaderBar> safe (this);
    settingsMenu().showMenuAsync (menuOptionsFor (settingsButton).withMinimumWidth (170), [safe] (int result)
    {
        if (safe != nullptr)
            safe->performSettingsItem (result);
    });
}

} // namespace myzel::ui
