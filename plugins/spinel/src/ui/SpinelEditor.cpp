#include "ui/SpinelEditor.h"

#include "dsp/learn/Status.h"
#include "plugin/Parameters.h"
#include "plugin/PluginProcessor.h"

namespace spinel
{

using namespace ui;

namespace
{
    constexpr int headerHeight = 40, trackRowHeight = 44, controlBarHeight = 104, statusHeight = 26, pad = 12;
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
      matchBar (controller, timing),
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
    for (auto* c : std::initializer_list<juce::Component*> { &header, &role, &nameField, &follow, &view, &status, &matchBar, &timing, &doublesPort, &tightness, &range, &learn, &again, &statusLine })
        addAndMakeVisible (c);
    addAndMakeVisible (allTightness);
    addChildComponent (dialog);
    auto order = 1;
    for (auto* c : std::initializer_list<juce::Component*> { &header, &role, &nameField, &follow, &view, &matchBar, &timing, &doublesPort, &tightness, &range, &again, &learn })
        c->setExplicitFocusOrder (order++);
    allTightness.setExplicitFocusOrder (doublesPort.getExplicitFocusOrder());

    header.getSettings().onClick = [this] { showMenu (header.getSettings(), settingsMenu(), [this] (int r) { performSettingsItem (r); }); };

    role.setHelp (controller.help ("role"));
    role.getIndex = [this] { return processor.getRole() == Role::lead ? 0 : 1; };
    role.setIndex = [this] (int i) { pressRole (i == 0 ? Role::lead : Role::dbl); };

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
    again.setHelp (controller.help ("learnAgain"));
    learn.onClick = [this] { checking ? timing.checkNext() : pressLearn(); };
    again.onClick = [this] { pressLearn(); };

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
        showLabel = getWidth() >= 800 ? row.removeFromRight (38) : juce::Rectangle<int>();
        follow.setBounds (row.removeFromLeft (std::min (190, row.getWidth() - 16)));
    }

    const auto body = area.reduced (pad, 0);
    auto display = body;
    matchBar.setBounds (display.removeFromTop (controller.learned().regions.empty() ? 0 : 30));
    timing.setBounds (display);
    doublesPort.setBounds (body);
    doubles.setSize (doublesPort.getMaximumVisibleWidth(), std::max (body.getHeight(), doubles.preferredHeight()));

    auto bar = controlBar.reduced (pad, 0);
    const auto centred = [&bar] (int width, int height) { return bar.removeFromRight (width).withSizeKeepingCentre (width, height); };
    again.setBounds ({});
    if (learn.isVisible() || ! again.isVisible())
    {
        learn.setBounds (centred (112, 32));
        bar.removeFromRight (10);
    }
    if (again.isVisible())
    {
        again.setBounds (centred (static_cast<int> (std::ceil (again.idealWidth())), 28));
        bar.removeFromRight (10);
    }
    const auto knob = wb::RingKnob::heightFor (tightness.getDiameter(), false);
    if (isLead())
    {
        allTightness.setBounds (centred (78, knob));
        bar.removeFromRight (16);
    }
    else
    {
        const auto cell = bar.removeFromLeft (78);
        tightness.setBounds (cell.withSizeKeepingCentre (78, knob).translated (0, -6));
        withinLabel = cell.withTop (tightness.getBottom() - 1).withHeight (13);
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
    {
        g.drawText ("Follow", followLabel, juce::Justification::centredLeft, false);
        g.drawText ("Show", showLabel, juce::Justification::centredLeft, false);
        const auto within = edit::allowedLooseness (controller.plain (params::tightness) / 100.0);
        g.drawText (within > 0.5 ? juce::String ("as sung") : "within " + juce::String (juce::roundToInt (1000.0 * within)) + " ms", withinLabel, juce::Justification::centred, false);
    }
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
        for (auto* c : std::initializer_list<juce::Component*> { &follow, &view, &timing, &tightness, &range })
            c->setVisible (! lead);
        matchBar.setVisible (! lead && ! controller.learned().regions.empty());
        header.setLead (lead);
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

    if (processor.getSwap() == SpinelProcessor::Swap::unanswered)
    {
        processor.forgetSwap();
        wb::Dialog::Options o;
        o.title = "The lead did not answer";
        o.message = "Open Spinel on that track and set it to Double there, then press Lead here.";
        o.confirmLabel = "Close";
        o.withCancel = false;
        dialog.open (o);
    }
}

void SpinelEditor::pressRole (Role wanted)
{
    if (wanted == Role::lead && processor.getRole() == Role::dbl && processor.getEngine().followedLead() != 0)
        return askToSwap();
    processor.setRole (wanted);
}

void SpinelEditor::askToSwap()
{
    juce::String name ("The lead");
    auto here = true;
    for (const auto& l : link::listLeads())
        if (l.linkId == processor.getEngine().followedLead())
        {
            name = juce::String::fromUTF8 (l.name.c_str());
            here = l.sameProcess;
        }
    const auto swap = [this] { processor.swapWithLead(); };
    const auto add = [this] { processor.setRole (Role::lead); };
    wb::Dialog::Options o;
    o.title = "Make this track the lead?";
    o.message = name + " is the lead now. Swap them, and it becomes a double; every double then follows this track, and has to learn it.";
    o.confirmLabel = "Swap";
    o.linkLabel = "Add as a second lead";
    if (! here)
    {
        // It may be another project's, which a swap would change behind the user's back.
        o.message = name + " is the lead now. If it belongs to another project, add this track as a lead of its own. If it is in this one, swap them.";
        o.confirmLabel = "Add as lead";
        o.linkLabel = "Swap them";
    }
    o.onConfirm = [act = here ? std::function<void()> (swap) : std::function<void()> (add)] (const juce::String&)
    {
        act();
        return juce::String();
    };
    o.onLink = here ? std::function<void()> (add) : std::function<void()> (swap);
    dialog.open (o);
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

void SpinelEditor::showSteps (bool learnFirst, int toCheck)
{
    // One filled button: the next thing to do. Learning over what is learned is never that.
    checking = ! learnFirst && toCheck > 0 && ! isLead();
    const auto filled = learnFirst || checking;
    if (checking)
        learn.setText ("Check next");
    learn.setHelp (controller.help (checking ? "checkNext" : isLead() ? "learnAll" : "learn"));
    if (learn.isVisible() != filled || again.isVisible() == learnFirst)
    {
        learn.setVisible (filled);
        again.setVisible (! learnFirst);
        resized();
    }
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
    auto learned = 0, toCheck = 0, withChecks = 0, changed = 0, leadChanged = 0;
    link::Parts newLead;
    auto anotherLead = false;
    for (const auto& d : link::listDoubles (processor.getLinkId()))
    {
        const auto state = static_cast<learn::Status> (d.status);
        anyLearning = anyLearning || learn::isLearning (state);
        learned += state == learn::Status::learned ? 1 : 0;
        rows.push_back ({ d.id, juce::String::fromUTF8 (d.name.c_str()), d.status, d.toCheck, d.tightness, d.flags, d.learned, d.changed });
        changed += state == learn::Status::changed ? 1 : 0;
        if (state == learn::Status::leadChanged && ++leadChanged > 0 && d.changed.count > 0)
        {
            newLead = d.changed;
            anotherLead = anotherLead || differsThroughout (d.learned, d.changed);
        }
        if (state == learn::Status::learned && d.toCheck > 0)
        {
            toCheck += d.toCheck;
            ++withChecks;
        }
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
    else if (anotherLead && ! anyLearning)
        status.show ({ "Lead changed", "a different lead: Learn all, then play the song", false, true });
    else if (leadChanged > 0 && ! anyLearning)
        status.show ({ "Lead changed", (newLead.count == 1 ? SpinelController::spanText (newLead.from, newLead.to) + ": " : juce::String()) + "Learn all, then play " + (newLead.count == 1 ? "that part" : "what changed"), false, true });
    else
    {
        ui::StatusText text { juce::String (learned) + " of " + juce::String (count) + " learned", {}, learned == count && toCheck == 0, changed > 0 && ! anyLearning };
        if (anyLearning)
            text.detail = "listening while the song plays";
        else if (controller.flag (params::bypass))
            text.detail = "the doubles play as recorded";
        else if (changed > 0)
            text.detail = juce::String (changed) + (changed == 1 ? " double has" : " doubles have") + " changed since";
        else if (toCheck > 0)
            text.detail = juce::String (toCheck) + (toCheck == 1 ? " match" : " matches") + " to check in " + juce::String (withChecks) + (withChecks == 1 ? " double" : " doubles");
        status.show (text);
    }
    again.setText ("Learn all again");
    showSteps (count == 0 || learned < count || anyLearning, 0);
}

void SpinelEditor::updateDouble()
{
    timing.update();
    auto& engine = processor.getEngine();
    const auto state = engine.status();
    auto text = describe (static_cast<std::uint32_t> (state), engine.learnedExtent(), engine.changedExtent());
    if (state == learn::Status::noLead && link::listLeads().size() > 1)
        text = { "Choose a lead", juce::String (link::listLeads().size()) + " tracks are leads: pick one under Follow", false, true };
    if (const auto hearing = engine.hearing(); state == learn::Status::listening && hearing != nullptr && (hearing->leadSilent || hearing->doubleSilent))
        text = { "Listening", hearing->leadSilent ? "but the lead is silent" : "but this double is silent", false, true };
    else if (state == learn::Status::listening)
        text.detail = SpinelController::timeText (engine.secondsHeard()) + " heard; " + text.detail;
    if (const auto unsettled = controller.numToCheck(); state == learn::Status::learned && unsettled > 0)
        text = { "Learned", juce::String (unsettled) + (unsettled == 1 ? " match to check" : " matches to check"), false, true };
    if (const auto byLead = engine.isBypassedByLead(); (controller.flag (params::bypass) || byLead) && (state == learn::Status::learned || state == learn::Status::changed || state == learn::Status::leadChanged))
        text = { "Bypassed", byLead ? "in the lead: plays as recorded" : "plays as recorded" };
    status.show (text);
    follow.setAccented (text.title == "Choose a lead");

    learn.setText (learn::isLearning (state) ? (state == learn::Status::working ? "Working" : "Stop") : "Learn");
    enableLearn (state != learn::Status::noLead && state != learn::Status::working);
    again.setText ("Learn again");
    showSteps (state != learn::Status::learned, controller.numToCheck());
    if (const auto any = ! controller.learned().regions.empty(); matchBar.isVisible() != any || (matchBar.getHeight() > 0) != any)
    {
        matchBar.setVisible (any);
        resized();
    }
    matchBar.update();
    tightness.update();
    if (const auto now = controller.plain (params::tightness); ! juce::exactlyEqual (std::exchange (shownTightness, now), now))
        repaint (withinLabel);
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
        follow.setText (id == 0 && link::listLeads().size() > 1 ? juce::String ("Choose a lead") : name);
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
                "the doubles now follow the lead. Learn again only what changes. In the timing display, drag a point to correct a match, double-click beside the points to add one, and drag across the "
                "double to choose a part to leave alone. The wheel zooms, Shift and the wheel move along the song. With the display in focus, Left and Right choose a "
                "match, with Shift a part; Up and Down move the match, K keeps it, Delete removes it or puts it back, L leaves the part alone; N goes to the next one to check, V shows the result. Press F1 on any control for its part of the manual.";
    o.confirmLabel = "Close";
    o.withCancel = false;
    o.linkLabel = juce::String (juce::CharPointer_UTF8 ("Manual \xe2\x86\x97"));
    o.onLink = [this] { openManualOnline(); };
    dialog.open (o);
}

juce::AudioProcessorEditor* SpinelProcessor::createEditor() { return new SpinelEditor (*this); }

} // namespace spinel
