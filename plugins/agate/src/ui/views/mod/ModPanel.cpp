#include "ui/views/mod/ModPanel.h"

#include "ui/Help.h"
#include "ui/Theme.h"

namespace agate::ui::mod
{

using engine::ModSource;

ModPanel::ModPanel (EditorModel& m) : model (m)
{
    setOpaque (true);
    setTitle ("Envelopes and LFOs");
    setFocusContainerType (FocusContainerType::focusContainer);

    tabs.setHelp (helpFor ("modPanelTabs"));
    tabs.setCompact (true);
    tabs.getIndex = [this] { return shownPage; };
    tabs.setIndex = [this] (int i) { showPage (i); };
    addAndMakeVisible (tabs);
    tabs.setExplicitFocusOrder (1);

    for (int e = 0; e < engine::numEnvelopes; ++e)
    {
        envelopes[(size_t) e] = std::make_unique<EnvelopePage> (model, e);
        addChildComponent (*envelopes[(size_t) e]);
        envelopes[(size_t) e]->setExplicitFocusOrder (2);
        envelopes[(size_t) e]->setFocusContainerType (FocusContainerType::focusContainer);
    }
    for (int l = 0; l < engine::numLfos; ++l)
    {
        lfos[(size_t) l] = std::make_unique<LfoPage> (model, l);
        addChildComponent (*lfos[(size_t) l]);
        lfos[(size_t) l]->setExplicitFocusOrder (2);
        lfos[(size_t) l]->setFocusContainerType (FocusContainerType::focusContainer);
    }
    envelopes[(size_t) shownPage]->setVisible (true);
}

ModPanel::~ModPanel() = default;

int ModPanel::pageFor (const engine::MatrixSlot& slot)
{
    const auto ofSource = [] (ModSource s)
    {
        if (s >= ModSource::env1 && s <= ModSource::env3)
            return (int) s - (int) ModSource::env1;
        if (s >= ModSource::lfo1 && s <= ModSource::lfo4)
            return engine::numEnvelopes + (int) s - (int) ModSource::lfo1;
        return -1;
    };

    if (const auto p = ofSource (slot.source.source); p >= 0)
        return p;
    if (const auto p = ofSource (slot.via.source); p >= 0)
        return p;

    const auto t = (int) slot.target;
    if (t >= (int) engine::ModTarget::lfo1Rate && t <= (int) engine::ModTarget::lfo4Rate)
        return engine::numEnvelopes + t - (int) engine::ModTarget::lfo1Rate;
    if (t >= (int) engine::ModTarget::lfo1Depth && t <= (int) engine::ModTarget::lfo4Depth)
        return engine::numEnvelopes + t - (int) engine::ModTarget::lfo1Depth;
    if (t >= (int) engine::ModTarget::env1Delay && t <= (int) engine::ModTarget::env3Release)
        return (t - (int) engine::ModTarget::env1Delay) / 5;
    if (t >= (int) engine::ModTarget::env1Sustain && t <= (int) engine::ModTarget::env3Sustain)
        return t - (int) engine::ModTarget::env1Sustain;
    return -1;
}

void ModPanel::showPage (int p)
{
    p = juce::jlimit (0, numPages - 1, p);
    if (p == shownPage)
        return;

    const auto pageComponent = [this] (int i) -> juce::Component&
    {
        if (i < engine::numEnvelopes)
            return *envelopes[(size_t) i];
        return *lfos[(size_t) (i - engine::numEnvelopes)];
    };
    pageComponent (shownPage).setVisible (false);
    shownPage = p;
    pageComponent (shownPage).setVisible (true);
    tabs.update();
    update();
    repaint();
}

juce::String ModPanel::title() const
{
    return shownPage < engine::numEnvelopes ? "Envelope " + juce::String (shownPage + 1) : "LFO " + juce::String (shownPage - engine::numEnvelopes + 1);
}

juce::String ModPanel::info() const
{
    const auto dot = juce::String::fromUTF8 (" \xc2\xb7 ");
    const auto& instrument = model.instrument();
    juce::String what;
    ModSource source;
    if (shownPage < engine::numEnvelopes)
    {
        what = shownPage == 0 ? "amplitude" + dot + "per voice" : juce::String ("per voice");
        source = (ModSource) ((int) ModSource::env1 + shownPage);
    }
    else
    {
        const auto l = shownPage - engine::numEnvelopes;
        what = instrument.voice.lfo[(size_t) l].poly ? "per voice" : "one for all voices";
        source = (ModSource) ((int) ModSource::lfo1 + l);
    }
    const auto n = slotsUsing (instrument, source);
    return what + dot + (n == 0 ? juce::String ("in no slot") : "used by " + juce::String (n) + (n == 1 ? " slot" : " slots"));
}

void ModPanel::update()
{
    tabs.update();
    if (shownPage < engine::numEnvelopes)
        envelopes[(size_t) shownPage]->update();
    else
        lfos[(size_t) (shownPage - engine::numEnvelopes)]->update();

    if (const auto text = info(); text != shownInfo)
    {
        shownInfo = text;
        repaint (titleArea);
    }
}

void ModPanel::paint (juce::Graphics& g)
{
    const auto& t = theme::current();
    g.fillAll (t.panel);

    juce::SharedResourcePointer<myzel::workbench::Fonts> fonts;
    auto area = titleArea.toFloat();
    g.setColour (t.text);
    g.setFont (fonts->sansSemiBold (13.0f));
    const auto name = title();
    const auto nameWidth = myzel::workbench::textWidth (fonts->sansSemiBold (13.0f), name);
    g.drawText (name, area.removeFromLeft (nameWidth + 8.0f), juce::Justification::centredLeft, false);
    g.setColour (t.secondary);
    g.setFont (fonts->sans (myzel::workbench::type::control));
    g.drawText (fitted (shownInfo, fonts->sans (myzel::workbench::type::control), area.getWidth()), area, juce::Justification::centredRight, false);
}

void ModPanel::resized()
{
    const auto compact = getHeight() < 400;
    auto area = getLocalBounds().reduced (16, compact ? 8 : 10);
    tabs.setBounds (area.removeFromTop ((int) myzel::workbench::Segmented::wellHeight));
    area.removeFromTop (compact ? 6 : 10);
    titleArea = area.removeFromTop (18);
    area.removeFromTop (compact ? 6 : 8);
    for (auto& e : envelopes)
    {
        e->setCompact (compact);
        e->setBounds (area);
    }
    for (auto& l : lfos)
    {
        l->setCompact (compact);
        l->setBounds (area);
    }
}

} // namespace agate::ui::mod
