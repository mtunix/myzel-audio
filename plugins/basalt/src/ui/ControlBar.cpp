#include "ui/ControlBar.h"

#include "plugin/PluginProcessor.h"
#include "ui/DisplayParts.h"

namespace basalt::ui
{

namespace
{
    int labelWidth (const juce::String& text)
    {
        const juce::SharedResourcePointer<Fonts> fonts;
        return (int) std::ceil (textWidth (fonts->sans (type::label), text)) + 4;
    }

    /** The models v1 offers; the rest of the frozen list waits for 1.1. */
    juce::StringArray offeredModels()
    {
        auto names = params::modelNames();
        names.removeRange (numOfferedModels, names.size() - numOfferedModels);
        return names;
    }
}

//==============================================================================
MoreButton::MoreButton()
    : HelpedButton ("More")
{
    setHelp (helpFor ("more"));
    setToggleable (true);
}

void MoreButton::setOpen (bool o)
{
    if (open == o)
        return;
    open = o;
    setToggleState (o, juce::dontSendNotification);
    repaint();
}

void MoreButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    const auto& t = theme::current();
    const auto area = getLocalBounds().toFloat().reduced (0.5f);
    const auto ink = open || highlighted ? t.text : t.secondary;

    g.setColour (draw::buttonFill (t, open, down));
    g.fillRoundedRectangle (area, draw::buttonCorner);
    g.setColour (highlighted ? t.zeroLine : t.line);
    g.drawRoundedRectangle (area, draw::buttonCorner, 1.0f);

    // Closed, the caret points up: the row opens above the bar.
    auto content = area.reduced (10.0f, 0.0f);
    draw::icon (g, open ? Icon::caretDown : Icon::caretUp, content.removeFromRight (10.0f).withSizeKeepingCentre (10.0f, 10.0f), ink);
    g.setColour (ink);
    g.setFont (fonts->sans (type::button));
    g.drawText ("More", content, juce::Justification::centredLeft, false);

    if (hasKeyboardFocus (false))
        draw::focusRing (g, area, draw::buttonCorner);
}

LockButton::LockButton()
    : HelpedButton ("Lock Mix")
{
    setHelp (helpFor ("mixLock"));
    setToggleable (true);
}

void LockButton::setLocked (bool on)
{
    if (locked == on)
        return;
    locked = on;
    setToggleState (on, juce::dontSendNotification);
    repaint();
}

void LockButton::paintButton (juce::Graphics& g, bool highlighted, bool)
{
    const auto& t = theme::current();
    const auto area = getLocalBounds().toFloat();
    const auto body = area.withSizeKeepingCentre (10.0f, 7.0f).translated (0.0f, 2.5f);
    g.setColour (locked ? t.accentText : (highlighted ? t.text : t.secondary));

    // Open, the shackle's right leg hangs free.
    juce::Path shackle;
    shackle.startNewSubPath (body.getX() + 2.0f, body.getY());
    shackle.lineTo (body.getX() + 2.0f, body.getY() - 2.5f);
    shackle.addArc (body.getX() + 2.0f, body.getY() - 5.5f, 6.0f, 6.0f, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi);
    if (locked)
        shackle.lineTo (body.getRight() - 2.0f, body.getY());
    g.strokePath (shackle, juce::PathStrokeType (1.3f));
    if (locked)
        g.fillRoundedRectangle (body, 1.5f);
    else
        g.drawRoundedRectangle (body.reduced (0.65f), 1.5f, 1.3f);

    if (hasKeyboardFocus (false))
        draw::focusRing (g, area.reduced (0.5f), 4.0f);
}

//==============================================================================
ControlBar::ControlBar (BasaltController& c)
    : controller (c),
      thresholdValue (c, params::threshold), ratioValue (c, params::ratio), kneeValue (c, params::knee), attackValue (c, params::attack),
      releaseValue (c, params::release), rangeValue (c, params::range), floorValue (c, params::floor), gainValue (c, params::gain),
      mixValue (c, params::mix), driveValue (c, params::drive), targetValue (c, params::target),
      model ("Model", offeredModels()),
      detector ("VCA detector", params::vcaDetectorNames()),
      character ("Character", params::characterNames()),
      placement ("Placement", { "Pre", "Post" }),
      drive (driveValue, "Drive"),
      target (targetValue, "Target"),
      threshold (thresholdValue, "Threshold"), ratio (ratioValue, "Ratio"), knee (kneeValue, "Knee"), attack (attackValue, "Attack"),
      release (releaseValue, "Release"), range (rangeValue, "Range"), floor (floorValue, "Floor"), gain (gainValue, "Gain"), mix (mixValue, "Mix")
{
    setTitle ("Control bar");
    setFocusContainerType (FocusContainerType::focusContainer);

    const auto choice = [this] (Segmented& s, const char* id)
    {
        s.setHelp (helpFor (id));
        s.getIndex = [this, id] { return controller.choice (id); };
        s.setIndex = [this, id] (int i) { if (i != controller.choice (id)) controller.setPlain (id, (float) i); };
    };
    choice (model, params::model);
    choice (detector, params::vcaDetector);
    choice (character, params::character);

    placement.setHelp (helpFor (params::charPost));
    placement.getIndex = [this] { return controller.flag (params::charPost) ? 1 : 0; };
    placement.setIndex = [this] (int i) { if ((i == 1) != controller.flag (params::charPost)) controller.toggle (params::charPost); };

    const auto toggle = [this] (ToolButton& b, const char* id)
    {
        b.setHelp (helpFor (id));
        b.setLatched (Icon::none);
        b.setToggleable (true);
        b.onClick = [this, id] { controller.toggle (id); };
    };
    toggle (driveLink, params::driveLink);
    toggle (autoRelease, params::autoRelease);
    toggle (autoGain, params::autoGain);

    for (auto* v : valueControls())
        v->setHelp (v->getBinding().help());
    drive.setWidths ((float) labelWidth ("Drive"), 64.0f);
    target.setWidths ((float) labelWidth ("Target"), 64.0f);
    gain.setArcOrigin (0.5f);       // a gain around 0 dB
    floor.accent = [] { return theme::current().secondText; };

    learn.setHelp (helpFor ("learn"));
    learn.onClick = [this]
    {
        // Learn waits for an open gesture; a burst of wheel or arrow steps is over with the click.
        controller.endBursts();
        auto& learner = controller.getProcessor().getLearn();
        if (learner.isWorking())
            learner.cancel();
        else
            learner.start();
    };

    listen.setHelp (helpFor (params::listen));
    listen.onClick = [this]
    {
        listenMenu().showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&listen),
                                    [safe = juce::Component::SafePointer<ControlBar> (this)] (int result)
                                    {
                                        if (safe != nullptr && result > 0)
                                            safe->chooseListen (result);
                                    });
    };
    mixLock.onClick = [this]
    {
        auto& presets = controller.getProcessor().getPresets();
        presets.setMixLocked (! presets.isMixLocked());
    };
    more.onClick = [this] { controller.setAdvancedOpen (! controller.isAdvancedOpen()); };

    auto order = 1;
    for (auto* comp : controls())
    {
        addAndMakeVisible (comp);
        comp->setExplicitFocusOrder (order++);
    }
    setCompact (false);
    update();
}

std::vector<ValueControl*> ControlBar::valueControls()
{
    return { &threshold, &ratio, &knee, &attack, &release, &range, &floor, &gain, &mix, &drive, &target };
}

std::vector<juce::Component*> ControlBar::controls()
{
    return { &model, &detector, &character, &drive, &placement, &driveLink, &learn, &target, &threshold, &ratio, &knee, &attack,
             &release, &autoRelease, &range, &floor, &gain, &autoGain, &mix, &mixLock, &listen, &more };
}

void ControlBar::setCompact (bool c)
{
    compact = c;
}

void ControlBar::setLit (ToolButton& b, bool on)
{
    b.setOn (on);
    if (b.getToggleState() != on)
        b.setToggleState (on, juce::dontSendNotification);
}

void ControlBar::resized()
{
    const auto w = getWidth();
    if (w <= 0)
        return;
    dividers.clear();

    const auto pad = w >= wideDiscs ? 16 : 12;
    const auto rowOne = compact ? 34 : 38;
    const auto well = (int) Segmented::wellHeight;
    const auto wellTop = (rowOne - well) / 2 + 2;

    // Row one: the models at the left, Character at the right.
    const auto ideal = [] (const Segmented& s) { return (int) std::ceil (s.wellWidth()); };
    auto x = pad;
    model.setBounds (x, wellTop, ideal (model), well);
    x = model.getRight() + 8;
    detector.setBounds (x, wellTop, ideal (detector), well);
    x = detector.getRight();

    const auto linkWidth = (int) std::ceil (driveLink.idealWidth());
    const auto driveWidth = (int) std::ceil (drive.idealWidth());
    const auto spare = w - pad - x - (ideal (character) + 12 + driveWidth + 12 + ideal (placement) + 6 + linkWidth);
    auto right = w - pad;
    const auto fromRight = [&right] (int width, int gap) { right -= width; const auto at = right; right -= gap; return at; };
    driveLink.setBounds (fromRight (linkWidth, 6), wellTop + 1, linkWidth, well - 2);
    placement.setBounds (fromRight (ideal (placement), 12), wellTop, ideal (placement), well);
    drive.setBounds (fromRight (driveWidth, 12), wellTop + 2, driveWidth, (int) ValueField::height);
    character.setBounds (fromRight (ideal (character), 8), wellTop, ideal (character), well);
    const auto title = labelWidth ("Character");
    characterLabel = spare >= title + 40 ? juce::Rectangle<float> ((float) (right - title), (float) wellTop, (float) title, (float) well)
                                         : juce::Rectangle<float>();

    // Row two: the columns at the ends, the discs spread between them on one line.
    const auto small = compact || w < wideDiscs;
    const auto large = small ? 60.0f : 76.0f, little = small ? 46.0f : 56.0f;
    const auto rowTwo = getHeight() - rowOne;
    const auto largeHeight = RingKnob::heightFor (large, small), littleHeight = RingKnob::heightFor (little, small);
    const auto top = rowOne + (rowTwo - largeHeight) / 2;
    const auto cy = top + (int) (large * 0.5f);         // the line the discs centre on
    const auto middle = rowOne + rowTwo / 2;

    const auto learnWidth = (int) std::ceil (target.idealWidth());
    learn.setBounds (pad, middle - 31, learnWidth, 28);
    target.setBounds (pad, middle + 6, learnWidth, (int) ValueField::height);
    const auto listenWidth = small ? 116 : 126;
    listen.setBounds (w - pad - listenWidth, middle - 31, listenWidth, 28);
    more.setBounds (w - pad - listenWidth, middle + 3, listenWidth, 28);

    const auto autoWidth = (int) std::ceil (autoRelease.idealWidth());
    struct Cell
    {
        RingKnob* knob;
        int width;
        juce::Component* beside;
        int besideWidth;
    };
    std::vector<Cell> cells;
    threshold.setDiameter (large, small);
    cells.push_back ({ &threshold, std::max ((int) large + 8, (int) std::ceil (threshold.labelWidth()) + 4), nullptr, 0 });
    for (auto* k : smallKnobs())
    {
        k->setDiameter (little, small);
        juce::Component* beside = nullptr;
        if (k == &release)
            beside = &autoRelease;
        else if (k == &gain)
            beside = &autoGain;
        else if (k == &mix)
            beside = &mixLock;
        cells.push_back ({ k, std::max ((int) little + 8, (int) std::ceil (k->labelWidth()) + 4), beside, k == &mix ? LockButton::width : autoWidth });
    }

    auto total = 0;
    for (const auto& cell : cells)
        total += cell.width + (cell.beside != nullptr ? cell.besideWidth + 2 : 0);
    const auto left = learn.getRight() + 10, end = listen.getX() - 10;
    const auto space = juce::jlimit (0.0f, 26.0f, (float) (end - left - total) / (float) (cells.size() + 1));
    auto at = (float) left + 0.5f * ((float) (end - left - total) - space * (float) (cells.size() - 1));
    for (const auto& cell : cells)
    {
        const auto big = cell.knob == &threshold;
        const auto height = big ? largeHeight : littleHeight;
        const auto cx = juce::roundToInt (at);
        cell.knob->setBounds (cx, cy - (int) ((big ? large : little) * 0.5f), cell.width, height);
        at += (float) cell.width;
        if (cell.beside != nullptr)
        {
            cell.beside->setBounds (cx + cell.width + 2, cy - 11, cell.besideWidth, 22);
            if (cell.beside == &autoGain)
                autoGainFigure = cell.beside->getBounds().toFloat().translated (0.0f, 24.0f).withHeight (12.0f).expanded (3.0f, 0.0f);
            at += (float) cell.besideWidth + 2.0f;
        }
        at += space;
    }
    dividers.push_back ({ pad, rowOne + 2, w - 2 * pad, 1 });
}

void ControlBar::update()
{
    // A control the model does not read stays editable, drawn quieter; the kit dims a knob or a field by itself.
    constexpr auto unread = 0.45f;
    const auto running = controller.model();
    detector.setAlpha (readsVcaDetector (running) ? 1.0f : unread);
    floor.setDimmed (! readsFloor (running));
    autoRelease.setAlpha (controller.readsAuto() ? 1.0f : unread);
    const auto coloured = controller.character() != CharacterMode::off;
    drive.setDimmed (! coloured);
    placement.setAlpha (coloured ? 1.0f : unread);
    driveLink.setAlpha (coloured ? 1.0f : unread);

    for (auto* v : valueControls())
        v->update();
    for (auto* s : { &model, &detector, &character, &placement })
        s->update();

    setLit (driveLink, controller.flag (params::driveLink));
    setLit (autoRelease, controller.flag (params::autoRelease));
    setLit (autoGain, controller.flag (params::autoGain));

    juce::String figureNow;
    if (controller.flag (params::autoGain))
    {
        const auto db = controller.autoGainDb();
        figureNow = (db >= 0.05f ? "+" : "") + figure (db);
    }
    if (figureNow != autoGainText)
    {
        autoGainText = figureNow;
        repaint (autoGainFigure.getSmallestIntegerContainer());
    }

    mixLock.setLocked (controller.getProcessor().getPresets().isMixLocked());

    auto& learner = controller.getProcessor().getLearn();
    const auto working = learner.isWorking();
    learn.setText (working ? "Listening" : "Learn");
    learn.setProgress (working ? learner.progress() : -1.0f);

    const auto listening = static_cast<int> (controller.listen());
    listen.setText ("Listen: " + params::listenNames()[listening]);
    listen.setAccented (listening != static_cast<int> (Listen::output));
    more.setOpen (controller.isAdvancedOpen());
}

juce::PopupMenu ControlBar::listenMenu() const
{
    juce::PopupMenu menu;
    const auto names = params::listenNames();
    for (int i = 0; i < names.size(); ++i)
        menu.addItem (listenItemBase + i, names[i], true, i == static_cast<int> (controller.listen()));
    return menu;
}

void ControlBar::chooseListen (int itemId)
{
    if (const auto index = itemId - listenItemBase; juce::isPositiveAndBelow (index, numListenModes))
        controller.setPlain (params::listen, (float) index);
}

void ControlBar::paint (juce::Graphics& g)
{
    const auto& t = theme::current();
    g.fillAll (t.surface);
    g.setColour (t.line);
    g.fillRect (0, 0, getWidth(), 1);
    g.setColour (t.lineSoft);
    for (const auto& d : dividers)
        g.fillRect (d);

    if (! characterLabel.isEmpty())
    {
        g.setFont (fonts->sans (type::label));
        g.setColour (t.secondary);
        g.drawText ("Character", characterLabel, juce::Justification::centredLeft, false);
    }
    g.setFont (fonts->mono (type::axis));
    g.setColour (t.text);
    g.drawText (autoGainText, autoGainFigure, juce::Justification::centred, false);
}

//==============================================================================
AdvancedRow::AdvancedRow (BasaltController& c)
    : controller (c),
      lookaheadValue (c, params::lookahead), linkValue (c, params::link), outputValue (c, params::output),
      lookahead (lookaheadValue, "Look-ahead"), link (linkValue, "Stereo link"), output (outputValue, "Output"),
      stereo ("Stereo", params::stereoModeNames()),
      key ("Key", params::keySourceNames())
{
    setTitle ("Advanced");
    setFocusContainerType (FocusContainerType::focusContainer);

    for (auto* f : { &lookahead, &link, &output })
    {
        f->setHelp (f->getBinding().help());
        f->setWidths ((float) labelWidth (f->getTitle()), (float) boxWidth);
    }
    for (const auto& [seg, id] : { std::pair (&stereo, params::stereo), std::pair (&key, params::key) })
    {
        seg->setHelp (helpFor (id));
        seg->setLabel (seg->getTitle(), (float) labelWidth (seg->getTitle()) + 8.0f, false);
        seg->getIndex = [this, id = id] { return controller.choice (id); };
        seg->setIndex = [this, id = id] (int i) { if (i != controller.choice (id)) controller.setPlain (id, (float) i); };
    }

    auto order = 1;
    for (auto* comp : items())
    {
        addAndMakeVisible (comp);
        comp->setExplicitFocusOrder (order++);
    }
}

int AdvancedRow::itemWidth (juce::Component* comp) const
{
    if (auto* f = dynamic_cast<ValueField*> (comp))
        return (int) std::ceil (f->idealWidth());
    if (auto* s = dynamic_cast<Segmented*> (comp))
        return (int) std::ceil (s->idealWidth());
    return comp->getWidth();
}

int AdvancedRow::flow (int w, const std::function<void (juce::Component*, int, int, int)>& place) const
{
    auto row = 0, x = pad;
    for (auto* comp : const_cast<AdvancedRow*> (this)->items())
    {
        const auto iw = itemWidth (comp);
        if (x > pad && x + iw > w - pad)
        {
            ++row;
            x = pad;
        }
        if (place != nullptr)
            place (comp, row, x, iw);
        x += iw + gap;
    }
    return row + 1;
}

int AdvancedRow::preferredHeight (int w) const
{
    const auto rows = flow (w, nullptr);
    return rows * rowHeight() + (rows - 1) * 2 + (compact ? 8 : 10);
}

void AdvancedRow::resized()
{
    const auto top = compact ? 4 : 5;
    flow (getWidth(), [&] (juce::Component* comp, int row, int x, int w) { comp->setBounds (x, top + row * (rowHeight() + 2), w, rowHeight()); });
}

void AdvancedRow::update()
{
    lookahead.setDimmed (controller.latency() == LatencyMode::live);
    link.setDimmed (controller.choice (params::stereo) != static_cast<int> (StereoMode::linked));
    for (auto* v : valueControls())
        v->update();
    stereo.update();
    key.update();
}

void AdvancedRow::paint (juce::Graphics& g)
{
    const auto& t = theme::current();
    g.fillAll (t.surface);
    g.setColour (t.lineSoft);
    g.fillRect (0, 0, getWidth(), 1);
}

} // namespace basalt::ui
