#include "ui/views/mod/ModRow.h"

#include "ui/Help.h"
#include "ui/Theme.h"

#include <cmath>

namespace agate::ui::mod
{

using engine::ModSource;
using engine::ModTarget;
using myzel::workbench::HelpedButton;
using myzel::workbench::ValueControl;

namespace
{
    const juce::String arrow = juce::String::fromUTF8 ("\xe2\x86\x92");
    const juce::String dot = juce::String::fromUTF8 (" \xc2\xb7 ");

    bool isEnv (ModSource s) { return s == ModSource::env1 || s == ModSource::env2 || s == ModSource::env3; }
    int lfoIndex (ModSource s) { return s >= ModSource::lfo1 && s <= ModSource::lfo4 ? (int) s - (int) ModSource::lfo1 : -1; }

    /** One cycle of an LFO shape at phase 0 … 1, as the engine NOTES' table; the random shapes as fixed steps for the picture. */
    float shapeAt (engine::LfoShape shape, float phase)
    {
        constexpr float pi = juce::MathConstants<float>::pi;
        const auto p = phase - std::floor (phase);
        switch (shape)
        {
            case engine::LfoShape::sine:     return std::sin (2.0f * pi * p);
            case engine::LfoShape::triangle: return 4.0f * std::abs (std::fmod (p + 0.75f, 1.0f) - 0.5f) - 1.0f;
            case engine::LfoShape::sawUp:    return 2.0f * std::fmod (p + 0.5f, 1.0f) - 1.0f;
            case engine::LfoShape::sawDown:  return 1.0f - 2.0f * std::fmod (p + 0.5f, 1.0f);
            case engine::LfoShape::square:   return p < 0.5f ? 1.0f : -1.0f;
            case engine::LfoShape::sampleHold:
            case engine::LfoShape::smoothRandom:
            {
                static constexpr float steps[] { 0.3f, -0.6f, 0.8f, -0.2f };
                const auto i = std::min (3, (int) (p * 4.0f));
                if (shape == engine::LfoShape::sampleHold)
                    return steps[i];
                const auto u = p * 4.0f - (float) i;
                const auto next = steps[(i + 1) % 4];
                return steps[i] + (next - steps[i]) * 0.5f * (1.0f - std::cos (pi * u));
            }
        }
        return 0.0f;
    }

    void tag (juce::Graphics& g, juce::Rectangle<float> area, const juce::String& text, const myzel::workbench::Fonts& fonts)
    {
        const auto& t = theme::current();
        g.setColour (t.track);
        g.fillRoundedRectangle (area, 3.0f);
        g.setColour (t.secondary);
        g.setFont (fonts.mono (myzel::workbench::type::axis));
        g.drawText (text, area, juce::Justification::centred, false);
    }

    void ringIfFocused (juce::Graphics& g, const juce::Component& c, float corner = 4.0f)
    {
        if (c.hasKeyboardFocus (false))
            myzel::workbench::draw::focusRing (g, c, c.getLocalBounds().toFloat().reduced (1.0f), corner);
    }
}

Columns Columns::forWidth (int width)
{
    Columns c;
    const auto rest = std::max (0, width - c.bypass - c.spark - c.menu);
    c.amount = juce::jlimit (120, 300, juce::roundToInt ((float) rest * 0.25f));
    c.source = juce::jlimit (100, 180, juce::roundToInt ((float) rest * 0.21f));
    c.target = juce::jlimit (110, 200, juce::roundToInt ((float) rest * 0.25f));
    // Via takes the rest, so the slot menu sits at the row's right end however wide the view.
    c.via = std::max (90, rest - c.amount - c.source - c.target);
    return c;
}

void drawSourceSpark (juce::Graphics& g, juce::Rectangle<float> r, const engine::MatrixSlot::Source& src, const engine::Instrument& instrument,
                      juce::Colour ink)
{
    juce::Path p;
    const auto x = [&r] (float u) { return r.getX() + u * r.getWidth(); };
    const auto y = [&r] (float v) { return r.getBottom() - v * r.getHeight(); };      // v 0 … 1 bottom to top

    if (src.source == ModSource::none)
    {
        g.setColour (ink.withMultipliedAlpha (0.5f));
        g.fillRect (juce::Rectangle<float> (r.getX() + 2.0f, r.getCentreY() - 0.5f, r.getWidth() - 4.0f, 1.0f));
        return;
    }

    if (isEnv (src.source))
    {
        // The mock's envelope outline: attack, decay to the held level, release.
        p.startNewSubPath (x (0.0f), y (0.0f));
        p.lineTo (x (0.15f), y (1.0f));
        p.quadraticTo (x (0.3f), y (0.45f), x (0.6f), y (0.45f));
        p.lineTo (x (0.78f), y (0.45f));
        p.quadraticTo (x (0.85f), y (0.05f), x (1.0f), y (0.0f));
    }
    else if (const auto l = lfoIndex (src.source); l >= 0)
    {
        const auto shape = instrument.voice.lfo[(size_t) l].shape;
        const auto stepped = shape == engine::LfoShape::square || shape == engine::LfoShape::sampleHold;
        constexpr int n = 48;
        for (int i = 0; i <= n; ++i)
        {
            const auto u = (float) i / (float) n;
            auto v = shapeAt (shape, u);
            if (src.invert)
                v = -v;
            const auto py = y (0.5f + 0.5f * v);
            if (i == 0)
                p.startNewSubPath (x (u), py);
            else if (stepped)
            {
                p.lineTo (x (u), p.getCurrentPosition().y);
                p.lineTo (x (u), py);
            }
            else
                p.lineTo (x (u), py);
        }
    }
    else if (src.source == ModSource::random)
    {
        static constexpr float steps[] { 0.25f, 0.8f, 0.1f, 0.65f, 0.4f };
        p.startNewSubPath (x (0.0f), y (steps[0]));
        for (int i = 0; i < 5; ++i)
        {
            p.lineTo (x ((float) (i + 1) / 5.0f), y (steps[i]));
            if (i < 4)
                p.lineTo (x ((float) (i + 1) / 5.0f), y (steps[i + 1]));
        }
    }
    else
    {
        // The source over its range after the slot's curve and invert: what the slot does with it.
        const auto bipolar = engine::infoOf (src.source).bipolar;
        constexpr int n = 40;
        for (int i = 0; i <= n; ++i)
        {
            const auto u = (float) i / (float) n;
            const auto in = bipolar ? 2.0f * u - 1.0f : u;
            const auto out = shapedSource (src, in);
            const auto v = bipolar ? 0.5f + 0.5f * out : out;
            if (i == 0)
                p.startNewSubPath (x (u), y (v));
            else
                p.lineTo (x (u), y (v));
        }
    }

    g.setColour (ink);
    g.strokePath (p, juce::PathStrokeType (1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

//==============================================================================
class SlotRow::Bypass final : public HelpedButton
{
public:
    explicit Bypass (SlotRow& r) : HelpedButton ("Slot on"), row (r) { setHelp (helpFor ("modSlotBypass")); }

    void setBypassed (bool b)
    {
        if (b == bypassed)
            return;
        bypassed = b;
        setTitle (b ? "Slot bypassed" : "Slot on");
        repaint();
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu())
            row.openSlotMenu (*this);
        else
            HelpedButton::mouseDown (e);
    }

    void paintButton (juce::Graphics& g, bool highlighted, bool) override
    {
        const auto& t = theme::current();
        const auto circle = juce::Rectangle<float> (12.0f, 12.0f).withCentre (getLocalBounds().toFloat().getCentre());
        if (bypassed)
        {
            g.setColour (highlighted ? t.secondary : t.faint);
            g.drawEllipse (circle.reduced (0.75f), 1.5f);
        }
        else
        {
            g.setColour (t.accentText);
            g.fillEllipse (circle);
        }
        if (hasKeyboardFocus (false))
            myzel::workbench::draw::focusRing (g, *this, circle.expanded (4.0f), 10.0f);
    }

private:
    SlotRow& row;
    bool bypassed = false;
};

class SlotRow::SourceButton final : public HelpedButton
{
public:
    explicit SourceButton (SlotRow& r) : HelpedButton ("Source"), row (r) { setHelp (helpFor ("modSource")); }

    void show (const engine::MatrixSlot& slot, const engine::Instrument& instrument, int spark)
    {
        source = slot.source;
        name = sourceName (slot.source.source, slot.source.number, instrument);
        sparkWidth = spark;
        instrumentRef = &instrument;
        setTitle ("Source: " + name);
        repaint();
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu())
            row.openSlotMenu (*this);
        else
            HelpedButton::mouseDown (e);
    }

    void paintButton (juce::Graphics& g, bool, bool) override
    {
        const auto& t = theme::current();
        auto area = getLocalBounds().toFloat();
        auto sparkArea = area.removeFromLeft ((float) sparkWidth).withSizeKeepingCentre (26.0f, 14.0f).translated (-2.0f, 0.0f);
        if (instrumentRef != nullptr)
            drawSourceSpark (g, sparkArea, source, *instrumentRef, t.signalCore);

        const auto none = source.source == ModSource::none;
        const auto font = fonts->sansMedium (myzel::workbench::type::button);
        const auto tagWidth = source.invert ? 28.0f : 0.0f;
        const auto nameArea = area.withTrimmedRight (6.0f);
        const auto shown = fitted (none ? juce::String ("Choose a source") : name, font, nameArea.getWidth() - tagWidth);
        g.setColour (none ? t.secondary : t.text);
        g.setFont (font);
        g.drawText (shown, nameArea, juce::Justification::centredLeft, false);
        if (source.invert)
            tag (g, juce::Rectangle<float> (nameArea.getX() + myzel::workbench::textWidth (font, shown) + 6.0f, nameArea.getCentreY() - 7.0f, 24.0f, 14.0f),
                 "INV", *fonts);
        ringIfFocused (g, *this);
    }

private:
    SlotRow& row;
    engine::MatrixSlot::Source source;
    const engine::Instrument* instrumentRef = nullptr;
    juce::String name;
    int sparkWidth = 34;
};

class SlotRow::TargetButton final : public HelpedButton
{
public:
    explicit TargetButton (SlotRow& r) : HelpedButton ("Target"), row (r) { setHelp (helpFor ("modTarget")); }

    void show (const engine::MatrixSlot& slot, const engine::Instrument& instrument)
    {
        target = slot.target;
        scope = {};
        tint = -1;
        if (slot.scopeGroupId.isNotEmpty())
        {
            const auto index = instrument.groupIndex (slot.scopeGroupId);
            if (index >= 0)
            {
                const auto& group = instrument.groups[(size_t) index];
                scope = group.name.isNotEmpty() ? group.name : "Group " + juce::String (index + 1);
                tint = group.tint;
            }
            else
                scope = "deleted group";
        }
        setTitle ("Target: " + targetName (target) + (scope.isEmpty() ? juce::String() : ", " + scope + " only"));
        repaint();
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu())
            row.openSlotMenu (*this);
        else
            HelpedButton::mouseDown (e);
    }

    void paintButton (juce::Graphics& g, bool, bool) override
    {
        const auto& t = theme::current();
        auto area = getLocalBounds().toFloat().withTrimmedRight (6.0f);
        const auto font = fonts->sans (myzel::workbench::type::button);
        g.setFont (font);
        g.setColour (t.secondary);
        const auto arrowWidth = myzel::workbench::textWidth (font, arrow + " ");
        g.drawText (arrow, area.removeFromLeft (arrowWidth), juce::Justification::centredLeft, false);

        const auto none = target == ModTarget::none;
        const auto small = fonts->sans (myzel::workbench::type::label);
        const auto scopeWidth = scope.isEmpty() ? 0.0f : std::min (area.getWidth() * 0.45f, 14.0f + myzel::workbench::textWidth (small, scope));
        const auto name = fitted (none ? juce::String ("Choose a target") : targetName (target), font, area.getWidth() - scopeWidth);
        g.setColour (none ? t.secondary : t.text);
        g.drawText (name, area, juce::Justification::centredLeft, false);

        if (scope.isNotEmpty())
        {
            // Scoped to one group: its colour as a mark, always with its name (Settled 33).
            auto s = area.removeFromRight (scopeWidth);
            const auto swatch = s.removeFromLeft (12.0f).withSizeKeepingCentre (7.0f, 7.0f);
            g.setColour (tint >= 0 ? theme::groupTint (t, tint).text : t.secondary);
            if (tint >= 0)
                g.fillEllipse (swatch);
            else
                g.drawEllipse (swatch, 1.0f);
            g.setColour (t.secondary);
            g.setFont (small);
            g.drawText (fitted (scope, small, s.getWidth()), s, juce::Justification::centredLeft, false);
        }
        ringIfFocused (g, *this);
    }

private:
    SlotRow& row;
    ModTarget target = ModTarget::none;
    juce::String scope;
    int tint = -1;
};

class SlotRow::ViaButton final : public HelpedButton
{
public:
    explicit ViaButton (SlotRow& r) : HelpedButton ("Via"), row (r) { setHelp (helpFor ("modVia")); }

    void show (const engine::MatrixSlot& slot, const engine::Instrument& instrument)
    {
        via = slot.via;
        name = via.source == ModSource::none ? juce::String() : sourceName (via.source, via.number, instrument);
        setTitle ("Via: " + (name.isEmpty() ? juce::String ("none") : name));
        repaint();
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu())
            row.openSlotMenu (*this);
        else
            HelpedButton::mouseDown (e);
    }

    void paintButton (juce::Graphics& g, bool, bool) override
    {
        const auto& t = theme::current();
        const auto area = getLocalBounds().toFloat().withTrimmedRight (4.0f);
        const auto font = fonts->sans (myzel::workbench::type::control);
        g.setFont (font);
        if (name.isEmpty())
        {
            g.setColour (t.secondary);
            g.drawText (juce::String::fromUTF8 ("\xe2\x80\x94"), area, juce::Justification::centredLeft, false);
        }
        else
        {
            const auto tagWidth = via.invert ? 28.0f : 0.0f;
            const auto shown = fitted (name, font, area.getWidth() - tagWidth);
            g.setColour (t.text);
            g.drawText (shown, area, juce::Justification::centredLeft, false);
            if (via.invert)
                tag (g, juce::Rectangle<float> (area.getX() + myzel::workbench::textWidth (font, shown) + 6.0f, area.getCentreY() - 7.0f, 24.0f, 14.0f),
                     "INV", *fonts);
        }
        ringIfFocused (g, *this);
    }

private:
    SlotRow& row;
    engine::MatrixSlot::Via via;
    juce::String name;
};

class SlotRow::MenuDots final : public HelpedButton
{
public:
    MenuDots() : HelpedButton ("Slot menu") { setHelp (helpFor ("modSlotMenu")); }

    void paintButton (juce::Graphics& g, bool highlighted, bool) override
    {
        const auto& t = theme::current();
        const auto c = getLocalBounds().toFloat().getCentre();
        g.setColour (highlighted ? t.text : t.secondary);
        for (int i = -1; i <= 1; ++i)
            g.fillEllipse (juce::Rectangle<float> (3.0f, 3.0f).withCentre ({ c.x + 5.0f * (float) i, c.y }));
        ringIfFocused (g, *this);
    }
};

//==============================================================================
AmountBar::AmountBar (SlotAmountBinding& b, SlotRow& r) : ValueControl (b), row (r) {}

juce::Rectangle<float> AmountBar::barArea() const
{
    auto area = getLocalBounds().toFloat();
    return area.removeFromLeft (std::max (40.0f, area.getWidth() - 74.0f)).reduced (2.0f, 0.0f);
}

juce::Rectangle<float> AmountBar::textArea() const
{
    auto area = getLocalBounds().toFloat();
    area.removeFromLeft (barArea().getRight() + 8.0f);
    return area.reduced (0.0f, 7.0f);
}

void AmountBar::paint (juce::Graphics& g)
{
    const auto& t = theme::current();
    auto& b = static_cast<SlotAmountBinding&> (binding);
    const auto bar = barArea();
    const auto track = bar.withSizeKeepingCentre (bar.getWidth(), 4.0f);
    // The well in the divider colour: the segmented controls' track vanishes on the canvas.
    g.setColour (t.line);
    g.fillRoundedRectangle (track, 2.0f);

    const auto xAt = [&track] (float travel) { return track.getX() + travel * track.getWidth(); };
    const auto mid = xAt (0.5f);
    const auto pos = xAt (b.position());
    g.setColour (isDimmed() ? t.faint : t.accentText);
    g.fillRoundedRectangle (juce::Rectangle<float> (std::min (mid, pos), track.getY(), std::max (2.0f, std::abs (pos - mid)), track.getHeight()), 2.0f);

    // Via scales the amount from its value at Via's minimum: a mark there shows the range the slot moves through.
    if (viaMark >= 0.0f)
    {
        g.setColour (t.secondary);
        g.fillRect (juce::Rectangle<float> (xAt (viaMark) - 1.0f, track.getY() - 3.0f, 2.0f, track.getHeight() + 6.0f));
    }

    g.setColour (hovering || isDragging() ? t.text : t.zeroLine);
    g.fillRect (juce::Rectangle<float> (mid - 0.5f, bar.getCentreY() - 5.0f, 1.0f, 10.0f));

    if (! isEntryOpen())
    {
        g.setColour (isDimmed() ? t.secondary : t.text);
        g.setFont (fonts->mono (myzel::workbench::type::control));
        g.drawText (myzel::workbench::withMinus (b.text()), textArea(), juce::Justification::centredLeft, false);
    }
    ringIfFocused (g, *this);
}

void AmountBar::mouseDown (const juce::MouseEvent& e)
{
    if (! e.mods.isPopupMenu())
    {
        ValueControl::mouseDown (e);
        return;
    }
    row.openSlotMenu (*this);
}

//==============================================================================
ViaAmountField::ViaAmountField (SlotAmountBinding& b, SlotRow& r) : ValueControl (b), row (r) {}

void ViaAmountField::paint (juce::Graphics& g)
{
    const auto& t = theme::current();
    if (! isEntryOpen())
    {
        const auto area = getLocalBounds().toFloat();
        const auto label = fonts->sans (myzel::workbench::type::label);
        const auto value = fonts->mono (myzel::workbench::type::label);
        const auto prefix = juce::String ("from ");
        const auto w = myzel::workbench::textWidth (label, prefix);
        g.setFont (label);
        g.setColour (t.secondary);
        g.drawText (prefix, area.withWidth (w), juce::Justification::centredLeft, false);
        g.setFont (value);
        g.setColour (hovering || isDragging() ? t.text : t.secondary);
        g.drawText (fitted (myzel::workbench::withMinus (binding.text()), value, area.getWidth() - w), area.withTrimmedLeft (w),
                    juce::Justification::centredLeft, false);
    }
    ringIfFocused (g, *this);
}

void ViaAmountField::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu())
        row.openSlotMenu (*this);
    else
        ValueControl::mouseDown (e);
}

//==============================================================================
SlotRow::SlotRow (EditorModel& m, Host& h, juce::String slotId)
    : model (m), host (h), id (std::move (slotId)), amountBinding (m, id, false), viaAmountBinding (m, id, true)
{
    setOpaque (true);
    bypass = std::make_unique<Bypass> (*this);
    source = std::make_unique<SourceButton> (*this);
    target = std::make_unique<TargetButton> (*this);
    amountBar = std::make_unique<AmountBar> (amountBinding, *this);
    via = std::make_unique<ViaButton> (*this);
    viaAmount = std::make_unique<ViaAmountField> (viaAmountBinding, *this);
    menuButton = std::make_unique<MenuDots>();

    for (auto* c : std::initializer_list<juce::Component*> { bypass.get(), source.get(), target.get(), amountBar.get(), via.get(), menuButton.get() })
        addAndMakeVisible (c);
    addChildComponent (*viaAmount);

    // Tab walks a row left to right: the dot, source, target, amount, Via and its amount, the menu.
    int order = 1;
    for (auto* c : std::initializer_list<juce::Component*> { bypass.get(), source.get(), target.get(), amountBar.get(), via.get(), viaAmount.get(), menuButton.get() })
        c->setExplicitFocusOrder (order++);
    setFocusContainerType (FocusContainerType::focusContainer);

    bypass->onClick = [this]
    {
        if (const auto* s = data())
        {
            const auto off = ! s->bypass;
            choose (off ? "Bypass modulation slot" : "Enable modulation slot", [off] (engine::MatrixSlot& x) { x.bypass = off; });
        }
    };
    source->onClick = [this] { host.showActionMenu (*source, sourceMenu()); };
    target->onClick = [this] { host.showActionMenu (*target, targetMenu()); };
    via->onClick = [this] { host.showActionMenu (*via, viaMenu()); };
    menuButton->onClick = [this] { openSlotMenu (*menuButton); };

    // A click on any cell selects the slot, before the cell acts.
    addMouseListener (this, true);
}

SlotRow::~SlotRow() = default;

juce::Button& SlotRow::getBypass() noexcept { return *bypass; }
juce::Button& SlotRow::getSource() noexcept { return *source; }
juce::Button& SlotRow::getTarget() noexcept { return *target; }
juce::Button& SlotRow::getVia() noexcept { return *via; }
juce::Button& SlotRow::getMenuButton() noexcept { return *menuButton; }

const engine::MatrixSlot* SlotRow::data() const
{
    return findSlot (model.instrument(), id);
}

void SlotRow::choose (const juce::String& stepName, const std::function<void (engine::MatrixSlot&)>& change)
{
    editSlot (model, id, stepName, change);
}

void SlotRow::update (bool isSelected, const Columns& c)
{
    const auto* s = data();
    if (s == nullptr)
        return;

    if (c.via != columns.via || c.source != columns.source || c.target != columns.target || c.amount != columns.amount)
    {
        columns = c;
        resized();
    }

    if (isSelected != selected)
    {
        selected = isSelected;
        repaint();
    }

    if (model.instrumentRevision() != shownRevision)
    {
        shownRevision = model.instrumentRevision();
        const auto& instrument = model.instrument();
        const auto number = slotIndex (instrument, id) + 1;
        static_cast<Bypass&> (*bypass).setBypassed (s->bypass);
        bypass->setTitle ((s->bypass ? "Slot " + juce::String (number) + " bypassed" : "Slot " + juce::String (number) + " on"));
        source->show (*s, instrument, columns.spark);
        target->show (*s, instrument);
        via->show (*s, instrument);
        amountBar->setDimmed (s->target == ModTarget::none);
        amountBar->setTitle ("Amount, slot " + juce::String (number));
        viaAmount->setTitle ("Amount at Via minimum, slot " + juce::String (number));
        const auto hasVia = s->via.source != ModSource::none;
        if (viaAmount->isVisible() != hasVia)
            viaAmount->setVisible (hasVia);
        amountBar->viaMark = hasVia ? amountToTravel (s->target, s->amountAtViaMin) : -1.0f;
        amountBar->repaint();

        if (s->bypass != shownBypassed)
        {
            // A bypassed slot reads as set aside: its cells quieter, its dot still clear to switch it back on.
            shownBypassed = s->bypass;
            for (auto* cell : std::initializer_list<juce::Component*> { source.get(), target.get(), amountBar.get(), via.get(), viaAmount.get() })
                cell->setAlpha (shownBypassed ? 0.45f : 1.0f);
        }
    }

    amountBar->update();
    viaAmount->update();
}

void SlotRow::resized()
{
    const auto h = height - 1;
    bypass->setBounds (0, 0, columns.bypass, h);
    source->setBounds (columns.bypass, 0, columns.spark + columns.source, h);
    target->setBounds (columns.targetX(), 0, columns.target, h);
    amountBar->setBounds (columns.amountX(), 0, columns.amount - 8, h);
    // The amount at Via's minimum is a value and keeps room for "from −12.0 st"; the name takes what is left.
    const auto viaName = juce::jlimit (40, 150, columns.via - 100);
    via->setBounds (columns.viaX(), 0, viaName, h);
    viaAmount->setBounds (columns.viaX() + viaName, 0, columns.via - viaName, h);
    menuButton->setBounds (columns.viaX() + columns.via, 0, columns.menu, h);
}

void SlotRow::paint (juce::Graphics& g)
{
    const auto& t = theme::current();
    g.fillAll (selected ? t.selectedTint : t.canvas);
    g.setColour (t.lineSoft);
    g.fillRect (0, getHeight() - 1, getWidth(), 1);
}

void SlotRow::mouseDown (const juce::MouseEvent& e)
{
    host.selectSlot (id);
    if (e.eventComponent == this && e.mods.isPopupMenu())
        openSlotMenu (*this);
}

void SlotRow::focusOfChildComponentChanged (FocusChangeType)
{
    if (hasKeyboardFocus (true))
        host.selectSlot (id);
}

void SlotRow::openSlotMenu (juce::Component& at)
{
    host.selectSlot (id);
    auto menu = slotMenu();

    // On an amount the kit's control menu comes first (type a value, reset), then the slot's.
    if (auto* control = dynamic_cast<ValueControl*> (&at))
    {
        menu = std::make_shared<ActionMenu>();
        juce::Component::SafePointer<ValueControl> safe (control);
        menu->add (menu->menu, "Type a value...", [safe] { if (safe != nullptr) safe->openTextEntry(); });
        menu->add (menu->menu, "Reset to default", [safe]
                   {
                       if (safe != nullptr)
                           safe->getBinding().setAsEdit (safe->getBinding().defaultPosition());
                   });
        menu->menu.addSeparator();
        fillSlotMenu (*menu);
    }

    host.showActionMenu (at, menu);
}

//==============================================================================
std::shared_ptr<ActionMenu> SlotRow::slotMenu()
{
    auto m = std::make_shared<ActionMenu>();
    fillSlotMenu (*m);
    return m;
}

void SlotRow::fillSlotMenu (ActionMenu& into)
{
    auto* m = &into;
    const auto* s = data();
    if (s == nullptr)
        return;

    const auto& instrument = model.instrument();
    const auto number = slotIndex (instrument, id) + 1;
    m->menu.addSectionHeader ("Slot " + juce::String (number) + dot + sourceName (s->source.source, s->source.number, instrument) + " " + arrow + " "
                              + targetName (s->target));

    const auto bypassed = s->bypass;
    m->add (m->menu, "Slot on", [this, bypassed] { choose (bypassed ? "Enable modulation slot" : "Bypass modulation slot", [bypassed] (engine::MatrixSlot& x) { x.bypass = ! bypassed; }); },
            true, ! bypassed);
    m->menu.addSeparator();

    const auto invert = s->source.invert;
    m->add (m->menu, "Invert source", [this, invert] { choose ("Invert modulation source", [invert] (engine::MatrixSlot& x) { x.source.invert = ! invert; }); },
            s->source.source != ModSource::none, invert);

    juce::PopupMenu curves;
    for (auto c : { engine::CurvePreset::linear, engine::CurvePreset::slowStart, engine::CurvePreset::fastStart, engine::CurvePreset::step })
        m->add (curves, curveName (c), [this, c] { choose ("Set modulation curve", [c] (engine::MatrixSlot& x) { x.source.curve = c; x.source.points.clear(); }); },
                true, s->source.points.empty() && s->source.curve == c);
    if (! s->source.points.empty())
        curves.addItem (-1, "Custom (imported breakpoints)", false, true);
    m->menu.addSubMenu ("Source curve", curves);

    const auto viaInvert = s->via.invert;
    const auto hasVia = s->via.source != ModSource::none;
    m->add (m->menu, "Invert Via", [this, viaInvert] { choose ("Invert modulation Via", [viaInvert] (engine::MatrixSlot& x) { x.via.invert = ! viaInvert; }); },
            hasVia, viaInvert);
    m->add (m->menu, "Remove Via", [this] { choose ("Set modulation Via", [] (engine::MatrixSlot& x) { x.via = {}; }); }, hasVia);

    juce::PopupMenu scope;
    m->add (scope, "All voices", [this] { choose ("Set modulation scope", [] (engine::MatrixSlot& x) { x.scopeGroupId = {}; }); }, true,
            s->scopeGroupId.isEmpty());
    for (size_t i = 0; i < instrument.groups.size(); ++i)
    {
        const auto gid = instrument.groups[i].id;
        const auto name = juce::String ((int) i + 1) + dot + (instrument.groups[i].name.isNotEmpty() ? instrument.groups[i].name : "Group");
        m->add (scope, name, [this, gid] { choose ("Set modulation scope", [gid] (engine::MatrixSlot& x) { x.scopeGroupId = gid; }); }, true,
                s->scopeGroupId == gid);
    }
    m->menu.addSubMenu ("Applies to", scope);

    m->menu.addSeparator();
    const auto copy = *s;
    m->add (m->menu, "Duplicate slot", [this, copy]
            {
                const auto added = addSlot (model, &copy, "Duplicate modulation slot");
                if (added.isNotEmpty())
                    host.selectSlot (added);
            },
            (int) instrument.matrix.size() < engine::numMatrixSlots);
    m->add (m->menu, "Clear slot", [this] { clearSlot (model, id); });
}

std::shared_ptr<ActionMenu> SlotRow::sourceMenu()
{
    auto m = std::make_shared<ActionMenu>();
    const auto* s = data();
    if (s == nullptr)
        return m;

    addSourceItems (*m, m->menu, model.instrument(), s->source.source, s->source.number,
                    [this] (ModSource src, int number)
                    {
                        choose ("Set modulation source", [src, number] (engine::MatrixSlot& x)
                        {
                            x.source.source = src;
                            x.source.number = number;
                        });
                    });
    m->menu.addSeparator();
    m->add (m->menu, "No source", [this] { choose ("Set modulation source", [] (engine::MatrixSlot& x) { x.source.source = ModSource::none; x.source.number = 0; }); },
            true, s->source.source == ModSource::none);
    const auto invert = s->source.invert;
    m->add (m->menu, "Invert source", [this, invert] { choose ("Invert modulation source", [invert] (engine::MatrixSlot& x) { x.source.invert = ! invert; }); },
            s->source.source != ModSource::none, invert);
    return m;
}

std::shared_ptr<ActionMenu> SlotRow::targetMenu()
{
    auto m = std::make_shared<ActionMenu>();
    const auto* s = data();
    if (s == nullptr)
        return m;

    addTargetItems (*m, m->menu, s->target, [this] (ModTarget t)
    {
        choose ("Set modulation target", [t] (engine::MatrixSlot& x)
        {
            x.amount = carryAmount (x.target, t, x.amount);
            x.amountAtViaMin = carryAmount (x.target, t, x.amountAtViaMin);
            x.target = t;
        });
    });
    m->menu.addSeparator();
    m->add (m->menu, "No target", [this] { choose ("Set modulation target", [] (engine::MatrixSlot& x) { x.target = ModTarget::none; x.amount = x.amountAtViaMin = 0.0f; }); },
            true, s->target == ModTarget::none);
    return m;
}

std::shared_ptr<ActionMenu> SlotRow::viaMenu()
{
    auto m = std::make_shared<ActionMenu>();
    const auto* s = data();
    if (s == nullptr)
        return m;

    m->add (m->menu, "No Via", [this] { choose ("Set modulation Via", [] (engine::MatrixSlot& x) { x.via = {}; }); }, true, s->via.source == ModSource::none);
    m->menu.addSeparator();
    addSourceItems (*m, m->menu, model.instrument(), s->via.source, s->via.number,
                    [this] (ModSource src, int number)
                    {
                        choose ("Set modulation Via", [src, number] (engine::MatrixSlot& x)
                        {
                            x.via.source = src;
                            x.via.number = number;
                        });
                    });
    m->menu.addSeparator();
    const auto invert = s->via.invert;
    m->add (m->menu, "Invert Via", [this, invert] { choose ("Invert modulation Via", [invert] (engine::MatrixSlot& x) { x.via.invert = ! invert; }); },
            s->via.source != ModSource::none, invert);
    return m;
}

} // namespace agate::ui::mod
