#include "ui/DisabledCover.h"

#include "ui/Theme.h"

namespace agate::ui
{

namespace wb = myzel::workbench;

DisabledCover::DisabledCover (juce::Button& b, std::function<juce::String()> text) : button (b), label (std::move (text))
{
    setInterceptsMouseClicks (false, false);
    setOpaque (false);
    jassert (button.getParentComponent() != nullptr);
    if (auto* parent = button.getParentComponent())
        parent->addChildComponent (*this);
    button.addComponentListener (this);
    follow();
}

DisabledCover::~DisabledCover()
{
    button.removeComponentListener (this);
}

void DisabledCover::follow()
{
    setBounds (button.getBounds());
    const auto show = button.isVisible() && ! button.isEnabled();
    if (show != isVisible())
        setVisible (show);
    if (show)
    {
        toFront (false);
        repaint();
    }
}

void DisabledCover::paint (juce::Graphics& g)
{
    const auto& t = theme::current();
    const auto area = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (t.panel);
    g.fillRoundedRectangle (area.expanded (0.5f), wb::draw::buttonCorner);
    g.setColour (t.line);
    g.drawRoundedRectangle (area, wb::draw::buttonCorner, 1.0f);
    g.setColour (t.faint);
    g.setFont (fonts->sans (type::button));
    g.drawText (label(), area.reduced (8.0f, 0.0f), juce::Justification::centred, true);
}

} // namespace agate::ui
