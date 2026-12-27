#include "ui/MatchBar.h"

namespace spinel::ui
{

MatchBar::MatchBar (SpinelController& c, TimingView& t)
    : controller (c), timing (t)
{
    setTitle ("Match");
    setFocusContainerType (FocusContainerType::focusContainer);
    for (auto* b : { &back, &next, &keep, &remove, &alone, &clear, &out, &in, &all })
        addChildComponent (b);
    for (const auto& [button, id] : std::initializer_list<std::pair<wb::ToolButton*, const char*>> { { &back, "step" }, { &next, "step" }, { &keep, "keep" }, { &remove, "remove" }, { &alone, "leaveAlone" }, { &clear, "clearEdits" }, { &out, "zoom" }, { &in, "zoom" }, { &all, "zoom" } })
        button->setHelp (controller.help (id));
    back.onClick = [this] { timing.step (false); };
    next.onClick = [this] { timing.step (true); };
    keep.onClick = [this] { timing.keepSelected(); };
    remove.onClick = [this] { timing.removeSelected(); };
    alone.onClick = [this] { timing.toggleAlone(); };
    clear.onClick = [this] { controller.clearEdits(); };
    out.onClick = [this] { timing.zoom (1.0 / 0.6); };
    in.onClick = [this] { timing.zoom (0.6); };
    all.onClick = [this] { timing.fit(); };
}

void MatchBar::update()
{
    const auto any = ! controller.learned().regions.empty();
    const auto point = timing.selectedPoint(), section = timing.selectedSection();
    const auto* chosen = point >= 0 ? &controller.points()[static_cast<std::size_t> (point)] : nullptr;
    const auto span = timing.chosenSpan().has_value();

    back.setVisible (any);
    next.setVisible (any);
    keep.setVisible (chosen != nullptr && chosen->toCheck());
    remove.setVisible (chosen != nullptr);
    remove.setText (chosen != nullptr && chosen->edited && controller.returnsWithout (*chosen) ? "Put back" : "Remove");
    alone.setVisible (span || (chosen == nullptr && section >= 0));
    alone.setText (span ? "Leave alone" : "Follow the lead");
    clear.setVisible (any && chosen == nullptr && ! span && section < 0 && controller.hasEdits());
    for (auto* b : { &out, &in, &all })
        b->setVisible (any);

    strong = chosen != nullptr || span || section >= 0;
    auto now = strong ? timing.selectionText()
             : ! any ? juce::String()
             : timing.isDense() ? juce::String ("How far each word is off. Click to look closer.")
             : timing.isAligned() ? juce::String ("Choose a match to see what is left of it.")
                                  : juce::String ("Drag a point to correct it, double-click to add one.");
    if (std::exchange (words, now) != now)
        repaint();
    resized();
}

void MatchBar::resized()
{
    auto area = getLocalBounds();
    const auto place = [&] (wb::ToolButton& b, bool right, int least = 0)
    {
        if (! b.isVisible())
            return;
        const auto width = std::max (least, static_cast<int> (std::ceil (b.idealWidth())));
        b.setBounds ((right ? area.removeFromRight (width) : area.removeFromLeft (width)).withSizeKeepingCentre (width, 24));
        right ? area.removeFromRight (4) : area.removeFromLeft (4);
    };
    place (back, false, 24);
    place (next, false, 24);
    place (all, true);
    place (in, true, 26);
    place (out, true, 26);
    area.removeFromRight (8);
    for (auto* b : { &clear, &alone, &remove, &keep })
        place (*b, true);
    wordsArea = area.withTrimmedLeft (6);
}

void MatchBar::paint (juce::Graphics& g)
{
    const auto& t = wb::theme::current();
    const auto font = fonts->sans (wb::type::button);
    g.setFont (font);
    g.setColour (strong ? t.text : t.secondary);
    g.drawText (wb::fitted (words, font, static_cast<float> (wordsArea.getWidth())), wordsArea, juce::Justification::centredLeft, false);
}

} // namespace spinel::ui
