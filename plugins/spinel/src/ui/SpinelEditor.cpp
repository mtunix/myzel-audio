#include "ui/SpinelEditor.h"

#include "dsp/learn/Status.h"
#include "plugin/Parameters.h"
#include "plugin/PluginProcessor.h"

namespace spinel
{

using namespace ui;

namespace
{
    constexpr int headerHeight = 40, trackRowHeight = 44, controlBarHeight = 96, statusHeight = 26, pad = 12;
    constexpr double listSeconds = 0.25;
    constexpr int automaticLead = 1, firstLead = 2;
}

SpinelEditor::SpinelEditor (SpinelProcessor& p)
    : EditorShell (p, { minWidth, minHeight, maxWidth, maxHeight, defaultWidth, defaultHeight, windowSizes }),
      processor (p),
      kitHost (p),
      controller (p, kitHost),
      header (controller),
      timing (controller),
      doubles (controller),
      allTightness (doubles.everyTightness(), "Tightness"),
      tightnessBinding (controller, params::tightness),
      tightness (tightnessBinding, "Tightness"),
      statusLine (controller),
      vblank (this, [this] (double t)
              {
                  if (vblankClock)
                      animateFrame (t);
              })
{
    setTitle ("Spinel");
    doublesPort.setViewedComponent (&doubles, false);
    doublesPort.setScrollBarsShown (true, false);
    for (auto* c : std::initializer_list<juce::Component*> { &header, &role, &nameField, &follow, &view, &status, &timing, &doublesPort, &tightness, &range, &clearEdits, &learn, &statusLine })
        addAndMakeVisible (c);
    addAndMakeVisible (allTightness);
    addChildComponent (dialog);
    auto order = 1;
    for (auto* c : std::initializer_list<juce::Component*> { &header, &role, &nameField, &follow, &view, &timing, &doublesPort, &tightness, &range, &clearEdits, &learn })
        c->setExplicitFocusOrder (order++);
    allTightness.setExplicitFocusOrder (doublesPort.getExplicitFocusOrder());

    header.getSettings().onClick = [this] { showMenu (header.getSettings(), settingsMenu(), [this] (int r) { performSettingsItem (r); }); };

    role.setHelp (controller.help ("role"));
    role.getIndex = [this] { return processor.getRole() == Role::lead ? 0 : 1; };
    role.setIndex = [this] (int i) { processor.setRole (i == 0 ? Role::lead : Role::dbl); };

    nameField.setTitle ("Name");
    nameField.setDescription (controller.help ("name").text);
    nameField.setFont (fonts->sans (wb::type::control));
    nameField.setIndents (8, 0);
    nameField.setJustification (juce::Justification::centredLeft);
    nameField.setInputRestrictions (stateTags::maxNameLength);
    nameField.setSelectAllWhenFocused (true);
    nameField.setText (processor.getUserName(), false);
    nameField.onTextChange = [this] { nameEdited = true; };
    nameField.onReturnKey = [this] { commitName(); unfocusAllComponents(); };
    nameField.onFocusLost = [this] { commitName(); };
    nameField.onEscapeKey = [this]
    {
        nameEdited = false;
        nameField.setText (processor.getUserName(), false);
        unfocusAllComponents();
    };

    follow.setHelp (controller.help ("follow"));
    follow.onClick = [this] { showMenu (follow, followMenu(), [this] (int item) { performFollowItem (item); }); };

    view.setHelp (controller.help ("view"));
    view.getIndex = [this] { return timing.isAligned() ? 1 : 0; };
    view.setIndex = [this] (int i) { timing.setAligned (i == 1); };
    timing.showMenu = [this] (juce::PopupMenu menu, std::function<void (int)> chosen) { showMenu (timing, std::move (menu), std::move (chosen)); };

    tightness.setHelp (controller.help (params::tightness));
    tightness.setDiameter (50.0f, false);
    allTightness.setTitle ("Tightness for all doubles");
    allTightness.setDiameter (50.0f, false);
    range.setHelp (controller.help (params::range));
    range.setLabel ("Range", 0.0f, true);
    range.getIndex = [this] { return controller.choice (params::range); };
    range.setIndex = [this] (int i) { controller.setPlain (params::range, static_cast<float> (i)); };
    clearEdits.setHelp (controller.help ("clearEdits"));
    clearEdits.onClick = [this] { controller.clearEdits(); };
    learn.onClick = [this] { pressLearn(); };

    restoreWindowSize();
    themeApplied();     // the shell applied it before there was anything here to colour
    animateFrame (0.0);
}

SpinelEditor::~SpinelEditor()
{
    // A name typed and never confirmed is kept when the window closes, as leaving the field would.
    commitName();
    closing();
}

void SpinelEditor::resized()
{
    if (getWidth() <= 0 || getHeight() <= 0)
        return;

    auto area = getLocalBounds();
    dialog.setBounds (area);
    header.setBounds (area.removeFromTop (headerHeight));
    statusLine.setBounds (area.removeFromBottom (statusHeight));
    trackRow = area.removeFromTop (trackRowHeight);
    controlBar = area.removeFromBottom (controlBarHeight);

    auto row = trackRow.reduced (pad, 0).withSizeKeepingCentre (trackRow.getWidth() - 2 * pad, 26);
    const auto roleWidth = static_cast<int> (std::ceil (role.idealWidth()));
    role.setBounds (row.removeFromLeft (roleWidth));
    row.removeFromLeft (16);
    nameLabel = row.removeFromLeft (38);
    nameField.setBounds (row.removeFromLeft (std::min (200, getWidth() / 4)));
    row.removeFromLeft (16);
    followLabel = {};
    if (! isLead())
    {
        followLabel = row.removeFromLeft (44);
        const auto width = static_cast<int> (std::ceil (view.idealWidth()));
        view.setBounds (row.removeFromRight (width));
        follow.setBounds (row.removeFromLeft (std::min (190, row.getWidth() - 16)));
    }

    const auto body = area.reduced (pad, 0);
    timing.setBounds (body);
    doublesPort.setBounds (body);
    doubles.setSize (doublesPort.getMaximumVisibleWidth(), std::max (body.getHeight(), doubles.preferredHeight()));

    auto bar = controlBar.reduced (pad, 0);
    const auto centred = [&bar] (int width, int height) { return bar.removeFromRight (width).withSizeKeepingCentre (width, height); };
    learn.setBounds (centred (112, 32));
    bar.removeFromRight (10);
    const auto knob = wb::RingKnob::heightFor (tightness.getDiameter(), false);
    if (isLead())
    {
        allTightness.setBounds (centred (78, knob));
        bar.removeFromRight (16);
    }
    else
    {
        clearEdits.setBounds (centred (static_cast<int> (std::ceil (clearEdits.idealWidth())), 26));
        bar.removeFromRight (16);
        tightness.setBounds (bar.removeFromLeft (78).withSizeKeepingCentre (78, knob));
        bar.removeFromLeft (14);
        const auto width = static_cast<int> (std::ceil (range.idealWidth())), height = static_cast<int> (std::ceil (range.idealHeight()));
        range.setBounds (bar.removeFromLeft (width).withSizeKeepingCentre (width, height));
        bar.removeFromLeft (20);
    }
    status.setBounds (bar.withSizeKeepingCentre (bar.getWidth(), std::min (bar.getHeight(), 52)));
    repaint();
}

void SpinelEditor::paint (juce::Graphics& g)
{
    const auto& t = wb::theme::current();
    g.fillAll (t.background);
    g.setFont (fonts->sans (wb::type::label));
    g.setColour (t.secondary);
    g.drawText ("Name", nameLabel, juce::Justification::centredLeft, false);
    if (! isLead())
        g.drawText ("Follow", followLabel, juce::Justification::centredLeft, false);
}

void SpinelEditor::animateFrame (double timeSeconds)
{
    const auto dt = frameStep (timeSeconds);
    sinceList += dt;
    controller.tick (static_cast<float> (dt));

    if (const auto now = processor.getRole(); now != shownRole || timing.isVisible() == doublesPort.isVisible())
    {
        shownRole = now;
        const auto lead = isLead();
        doublesPort.setVisible (lead);
        allTightness.setVisible (lead);
        for (auto* c : std::initializer_list<juce::Component*> { &follow, &view, &timing, &tightness, &range, &clearEdits })
            c->setVisible (! lead);
        learn.setHelp (controller.help (lead ? "learnAll" : "learn"));
        sinceList = listSeconds;
        resized();
    }
    if (! nameEdited && nameField.getText() != processor.getUserName())
        nameField.setText (processor.getUserName(), false);
    if (const auto shown = processor.getDisplayName(); nameField.getTextToShowWhenEmpty() != shown)
        nameField.setTextToShowWhenEmpty (shown, wb::theme::current().secondary);

    header.update();
    role.update();
    if (isLead())
        updateLead();
    else
        updateDouble();
    statusLine.update();
}

void SpinelEditor::enableLearn (bool enabled)
{
    learn.setEnabled (enabled);
    // The kit's filled button draws no disabled state.
    learn.setAlpha (enabled ? 1.0f : 0.4f);
}

bool SpinelEditor::keyPressed (const juce::KeyPress& key)
{
    if (timing.isDragging())
        return timing.keyPressed (key);
    // The display's letters work wherever the focus is; its arrows need it.
    if (! isLead() && ! dialog.isOpen() && juce::CharacterFunctions::isLetter (key.getTextCharacter()) && timing.keyPressed (key))
        return true;
    return EditorShell::keyPressed (key);
}

void SpinelEditor::updateLead()
{
    doubles.update();
    allTightness.update();
    if (sinceList < listSeconds)
        return;
    sinceList = 0.0;

    std::vector<DoublesList::Row> rows;
    anyLearning = false;
    auto learned = 0;
    for (const auto& d : link::listDoubles (processor.getLinkId()))
    {
        const auto state = static_cast<learn::Status> (d.status);
        anyLearning = anyLearning || learn::isLearning (state);
        learned += state == learn::Status::learned ? 1 : 0;
        rows.push_back ({ d.id, juce::String::fromUTF8 (d.name.c_str()), d.status, d.toCheck, d.tightness });
    }
    const auto count = static_cast<int> (rows.size());
    doubles.show (rows);
    allTightness.setEnabled (count > 0);
    allTightness.setDimmed (count == 0);
    doubles.setSize (doublesPort.getMaximumVisibleWidth(), std::max (doublesPort.getHeight(), doubles.preferredHeight()));

    learn.setText (anyLearning ? "Stop" : "Learn all");
    enableLearn (count > 0);
    if (! processor.isLinked())
        status.show ({ "Not linked", "the system refused the shared memory", false, true });
    else if (count == 0)
        status.show ({ "Lead", "the other tracks follow this one" });
    else
        status.show ({ juce::String (learned) + " of " + juce::String (count) + " learned", anyLearning ? "listening while the song plays" : "", learned == count });
}

void SpinelEditor::updateDouble()
{
    timing.update();
    auto& engine = processor.getEngine();
    const auto state = engine.status();
    auto text = describe (static_cast<std::uint32_t> (state));
    if (state == learn::Status::listening)
        text.detail = SpinelController::timeText (engine.secondsHeard()) + " heard; " + text.detail;
    if (const auto unsettled = controller.numToCheck(); state == learn::Status::learned && unsettled > 0)
        text.detail = juce::String (unsettled) + (unsettled == 1 ? " match to check: press N" : " matches to check: press N");
    status.show (text);

    learn.setText (learn::isLearning (state) ? (state == learn::Status::working ? "Working" : "Stop") : "Learn");
    enableLearn (state != learn::Status::noLead && state != learn::Status::working);
    clearEdits.setEnabled (controller.hasEdits());
    tightness.update();
    range.update();
    view.update();

    if (sinceList >= listSeconds)
    {
        sinceList = 0.0;
        const auto id = engine.followedLead();
        auto name = juce::String (id == 0 ? "No lead" : "Lead");
        for (const auto& l : link::listLeads())
            if (l.linkId == id)
                name = juce::String::fromUTF8 (l.name.c_str());
        follow.setText (name);
    }
}

juce::PopupMenu SpinelEditor::followMenu()
{
    leads = link::listLeads();
    juce::PopupMenu menu;
    const auto chosen = processor.getChosenLead();
    menu.addItem (automaticLead, "The only lead", true, chosen == 0);
    menu.addSeparator();
    for (int i = 0; i < static_cast<int> (leads.size()); ++i)
    {
        const auto& l = leads[static_cast<std::size_t> (i)];
        menu.addItem (firstLead + i, juce::String::fromUTF8 (l.name.c_str()), true, l.linkId == chosen);
    }
    if (leads.empty())
        menu.addItem (-1, "No Spinel is a lead", false);
    return menu;
}

void SpinelEditor::performFollowItem (int item)
{
    if (item == automaticLead)
        processor.setChosenLead (0);
    else if (item >= firstLead && item - firstLead < static_cast<int> (leads.size()))
        processor.setChosenLead (leads[static_cast<std::size_t> (item - firstLead)].linkId);
    sinceList = listSeconds;
}

void SpinelEditor::pressLearn()
{
    if (isLead())
        processor.learnAll (! anyLearning);
    else
        processor.getEngine().learn (! learn::isLearning (processor.getEngine().status()));
}

void SpinelEditor::commitName()
{
    // Only typing is stored: a field left untouched never writes over a name the host restored.
    if (! nameEdited)
        return;
    nameEdited = false;
    processor.setUserName (nameField.getText());
    nameField.setText (processor.getUserName(), false);
}

void SpinelEditor::themeApplied()
{
    nameField.applyColourToAllText (wb::theme::current().text);
    nameField.applyFontToAllText (fonts->sans (wb::type::control));
    auto& bar = doublesPort.getVerticalScrollBar();
    bar.setColour (juce::ScrollBar::thumbColourId, wb::theme::current().line);
    bar.setColour (juce::ScrollBar::trackColourId, juce::Colours::transparentBlack);
}

void SpinelEditor::helpShown (const juce::Component* source, const wb::HelpText& help, bool fromFocus)
{
    fromFocus ? controller.setFocusHelp (source, help) : controller.setHover (source, help);
}

void SpinelEditor::helpHidden (const juce::Component* source, bool fromFocus)
{
    fromFocus ? controller.clearFocusHelp (source) : controller.clearHover (source);
}

bool SpinelEditor::dismiss()
{
    if (! dialog.isOpen())
        return false;
    dialog.close();
    return true;
}

void SpinelEditor::openHelp()
{
    wb::Dialog::Options o;
    o.title = "Using Spinel";
    o.message = "Put Spinel on the lead vocal and on each double. Press Learn (or Learn all in the lead), play the part once and stop: "
                "the doubles now follow the lead. In the timing display, drag a point to correct a match and double-click it to put it back; double-click beside the points to add one; drag across the "
                "double to leave that part alone. The wheel zooms, Shift and the wheel move along the song. With the display in focus, Left and Right choose a "
                "match, Up and Down move it, Delete resets it; N goes to the next one to check, V shows the result. Press F1 on any control for its part of the manual.";
    o.confirmLabel = "Close";
    o.withCancel = false;
    o.linkLabel = juce::String (juce::CharPointer_UTF8 ("Manual \xe2\x86\x97"));
    o.onLink = [this] { openManualOnline(); };
    dialog.open (o);
}

juce::AudioProcessorEditor* SpinelProcessor::createEditor() { return new SpinelEditor (*this); }

} // namespace spinel
