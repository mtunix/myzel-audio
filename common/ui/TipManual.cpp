#include "common/ui/TipManual.h"

#include "common/ui/Knob.h"
#include "common/ui/LampButton.h"
#include "common/ui/StudioControls.h"

namespace myzel::ui
{

namespace
{
    bool ownsMenu (const juce::Component& c)
    {
        // These put the entry in a menu of their own (a knob's Type a value), or swallow the press (TipButton).
        return dynamic_cast<const Knob*> (&c) != nullptr || dynamic_cast<const StudioSlider*> (&c) != nullptr
               || dynamic_cast<const juce::Button*> (&c) != nullptr;
    }

    bool showsTip (juce::Component& c)
    {
        auto* client = dynamic_cast<juce::TooltipClient*> (&c);
        return client != nullptr && client->getTooltip().isNotEmpty();
    }
}

//==============================================================================
ManualCard::Look tipCardLook (const Palette& pal)
{
    juce::SharedResourcePointer<Fonts> fonts;
    ManualCard::Look l;
    // Opaque, where the bubble may let the panel show through: the card holds a whole section to read.
    l.section = ManualLook::family (pal);
    l.fill = pal.bubbleFill.withAlpha (1.0f);
    l.section.ground = l.fill;
    l.edge = pal.bubbleEdge.withMultipliedAlpha (0.8f);
    l.title = pal.headerLegend;
    l.text = pal.headerLegend;
    l.dim = l.section.dim;
    l.link = pal.accent;
    l.hairline = juce::Colours::white.withAlpha (0.11f);
    l.focus = pal.focusOnDark;
    l.hover = juce::Colours::white.withAlpha (0.08f);
    l.keycapFill = l.fill;
    l.keycapEdge = juce::Colours::white.withAlpha (0.28f);
    l.keycapText = pal.headerLegend;

    // The Tip's type: its title SemiBold 13 stays over the section's headings (SemiBold 12).
    l.titleFont = fonts->legend (13.0f);
    l.tagFont = fonts->legend (9.5f).withExtraKerningFactor (0.08f);
    l.textFont = fonts->label (12.5f);
    l.labelFont = fonts->label (11.0f);
    l.headingFont = fonts->legend (12.0f);
    l.linkFont = fonts->label (11.5f);
    l.keycapFont = fonts->label (9.5f);
    l.keycapHeight = 13.0f;
    l.corner = 5.0f;
    l.padX = (int) TipSections::padX;
    l.padY = 9;
    l.titleLine = 18;
    l.fromLine = 16;
    l.footerLine = 20;
    l.closeSize = 18;
    l.fromLabel = "From the manual";
    l.seeAlsoLabel = "See also";
    return l;
}

//==============================================================================
TipCard::TipCard()
    : ManualCard (tipCardLook (Theme::palette()))
{
}

void TipCard::setTip (const Tip& t)
{
    tip = t;
    sections.reset();
    sectionsKey.clear();
}

const TipSections& TipCard::sectionsFor (int width, bool withSentence) const
{
    // In a window too low for the whole tip, its title row stays. A toggle's tag is its value now, On or Off; any
    // other value follows the tip's own tag on that row.
    Tip drawn;
    if (withSentence)
        drawn = tip;
    else
    {
        drawn.title = tip.title;
        drawn.tag = tip.tag;
        drawn.icon = tip.icon;
        drawn.state = tip.state;
    }
    drawn.manual = {};
    const auto& tag = getContent().tag;
    const auto toggle = drawn.state != Tip::State::none;
    if (drawn.state == Tip::State::button)
        drawn.state = tag == "On" ? Tip::State::on : Tip::State::off;
    if (drawn.title.isEmpty())
        drawn.title = getContent().title;

    TipSections::Card c;
    c.width = (float) (width - 2 * getLook().padX);
    c.tagInset = (float) (getLook().closeSize + 6);
    c.value = toggle || tag == drawn.title ? juce::String() : tag;

    const auto key = drawn.toMarkup() + "\n" + c.value + "\n" + juce::String (c.width);
    if (sections == nullptr || key != sectionsKey)
    {
        sections = std::make_unique<TipSections> (drawn, c);
        sectionsKey = key;
    }
    return *sections;
}

int TipCard::headerHeight (int width, bool withSentence) const
{
    return std::max (getLook().titleLine, sectionsFor (width, withSentence).getHeight());
}

void TipCard::paintHeader (juce::Graphics& g, juce::Rectangle<int> area, bool withSentence) const
{
    // The sections' first line sits where the bubble's would: its text inset under the card's top edge.
    const auto top = (float) (area.getY() - getLook().padY) + TipSections::padY;
    sectionsFor (getWidth(), withSentence).draw (g, { (float) area.getX(), top });
}

int TipCard::getHeaderHeight() const
{
    return getWidth() > 0 && showsSection() ? headerHeight (getWidth(), showsSentence()) : 0;
}

//==============================================================================
TipManual::TipManual (juce::Component& l, TipWindow* t)
    : layer (l), help (l, card, tipCardWidth, cardPlacement::Axis::horizontal), tips (t)
{
    help.valueOf = [] (const juce::Component* source, const ManualHelp::Topic&)
    {
        return source != nullptr ? valueOf (*source) : juce::String();
    };
    // The tip as it is when F1 arrives, by the editor's keys or the window's: a tip changes with its meaning.
    help.onOpening = [this] (const juce::Component* source, ManualHelp::Topic& topic)
    {
        auto& c = *const_cast<juce::Component*> (source);
        topic = topicOf (c);
        card.setTip (tipOf (c));
        if (tips != nullptr)
            tips->hideTip();
    };

    // While the card is open, the tips of the controls around it stay away; the card's own links keep theirs.
    if (tips != nullptr)
        tips->shows = [this] (juce::Component& c) { return ! help.isOpen() || card.isParentOf (&c); };

    layer.addChildComponent (card);
    layer.addMouseListener (this, true);
    juce::Desktop::getInstance().addFocusChangeListener (this);
}

TipManual::~TipManual()
{
    if (tips != nullptr)
        tips->shows = nullptr;
    juce::Desktop::getInstance().removeFocusChangeListener (this);
    layer.removeMouseListener (this);
}

bool TipManual::hasEntry (juce::Component& c)
{
    return showsTip (c) && tipOf (c).manualSection().isNotEmpty();
}

ManualHelp::Topic TipManual::topicOf (juce::Component& c)
{
    const auto tip = tipOf (c);
    const auto title = tip.title.isNotEmpty() ? tip.title : c.getTitle();
    return { tip.manual, title, tip.description };
}

juce::String TipManual::valueOf (const juce::Component& c)
{
    if (auto* knob = dynamic_cast<const Knob*> (&c))
        return knob->getValueText();
    if (auto* slider = dynamic_cast<const StudioSlider*> (&c))
        return slider->getValueText();

    if (auto* button = dynamic_cast<const juce::Button*> (&c))
    {
        const auto tip = tipOf (*const_cast<juce::Component*> (&c));
        auto toggle = tip.state == Tip::State::button || (button->getClickingTogglesState() && button->getRadioGroupId() == 0);
        if (auto* lamp = dynamic_cast<const LampButton*> (button))
            toggle = lamp->getRole() == LampButton::Role::toggle;

        // A select key's value is the choice it stands for: the row its section marks.
        return toggle ? juce::String (button->getToggleState() ? "On" : "Off") : tip.title;
    }
    return {};
}

bool TipManual::open (juce::Component& source, bool fromKeyboard)
{
    return hasEntry (source) && help.open (&source, topicOf (source), fromKeyboard);
}

void TipManual::refreshTopics()
{
    // A tip changes with its meaning (a machine, a mode): the help F1 grows is the tip as it is now.
    if (hovered != nullptr)
    {
        if (showsTip (*hovered))
            help.shown (hovered, topicOf (*hovered), false);
        else
            help.hidden (hovered, false);
    }
    if (focused != nullptr)
    {
        if (hasEntry (*focused))
            help.shown (focused, topicOf (*focused), true);
        else
            help.hidden (focused, true);
    }
}

bool TipManual::keyPressed (const juce::KeyPress& key)
{
    if (key.getKeyCode() == juce::KeyPress::F1Key)
        refreshTopics();
    return help.handleKey (key);
}

void TipManual::frame()
{
    if (! help.isOpen())
        return;

    // The tag follows the value; the header follows the tip (automation relabels Param A while its card is open).
    const auto before = card.getHeaderHeight();
    help.refreshValue();
    auto* source = const_cast<juce::Component*> (help.source());
    auto changed = false;
    if (source != nullptr)
        if (const auto now = tipOf (*source); now.toMarkup() != card.getTip().toMarkup())
        {
            card.setTip (now);
            changed = true;
        }
    if (changed || card.getHeaderHeight() != before)
        help.place();
}

void TipManual::hover (juce::Component* c)
{
    if (c == hovered.getComponent())
        return;

    if (hovered != nullptr)
        help.hidden (hovered, false);
    hovered = nullptr;

    // The control the tooltip window would show the tip of: the one under the pointer, not a parent. One without an
    // entry counts too: resting on it closes an open card, so its own tip can show.
    if (c != nullptr && c != &card && ! card.isParentOf (c) && showsTip (*c))
    {
        hovered = c;
        help.shown (c, topicOf (*c), false);
    }
}

void TipManual::mouseEnter (const juce::MouseEvent& e) { hover (e.eventComponent); }
void TipManual::mouseMove (const juce::MouseEvent& e)  { hover (e.eventComponent); }

void TipManual::mouseExit (const juce::MouseEvent& e)
{
    if (e.eventComponent == hovered.getComponent())
        hover (nullptr);
}

void TipManual::mouseDown (const juce::MouseEvent& e)
{
    // A control with no menu of its own (a display) offers its entry on a right-click; the press goes on to it.
    if (e.mods.isRightButtonDown() && e.eventComponent != nullptr && ! ownsMenu (*e.eventComponent))
        showMenu (*e.eventComponent);
}

void TipManual::globalFocusChanged (juce::Component* now)
{
    if (focused != nullptr && focused.getComponent() != now)
        help.hidden (focused, true);
    focused = nullptr;

    if (now != nullptr && layer.isParentOf (now) && now != &card && ! card.isParentOf (now) && hasEntry (*now))
    {
        focused = now;
        help.shown (now, topicOf (*now), true);
    }
}

//==============================================================================
bool TipManual::addMenuItem (juce::PopupMenu& menu, juce::Component& source)
{
    auto* host = source.findParentComponentOfClass<TipManualHost>();
    if (host == nullptr || ! hasEntry (source))
        return false;

    juce::PopupMenu::Item item (topicOf (source).title + " in the manual");
    item.itemID = tipManualItemId;
    item.shortcutKeyDescription = "F1";
    item.action = [safe = juce::Component::SafePointer<juce::Component> (&source)]
    {
        if (safe != nullptr)
            if (auto* h = safe->findParentComponentOfClass<TipManualHost>())
                h->getTipManual().open (*safe, false);
    };
    menu.addItem (std::move (item));
    return true;
}

bool TipManual::showMenu (juce::Component& source)
{
    juce::PopupMenu menu;
    if (! addMenuItem (menu, source))
        return false;
    menu.showMenuAsync (menuOptionsFor (source));
    return true;
}

} // namespace myzel::ui
