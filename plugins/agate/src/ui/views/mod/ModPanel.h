#pragma once

#include "ui/views/mod/EnvelopeEditor.h"
#include "ui/views/mod/LfoEditor.h"

namespace agate::ui::mod
{

/**
    The Mod view's own right column (View::ownPanel; src/ui/DESIGN.md, Mod): tabs for the three envelopes and four LFOs,
    the chosen one's name and what uses it, and its page. Not a child of the view: the editor adopts it.
*/
class ModPanel final : public juce::Component
{
public:
    explicit ModPanel (EditorModel&);
    ~ModPanel() override;

    static constexpr int numPages = engine::numEnvelopes + engine::numLfos;

    /** 0 … 2 the envelopes, 3 … 6 the LFOs. */
    int page() const noexcept { return shownPage; }
    void showPage (int);

    /** Once per frame while shown: the controls compare and repaint what changed. */
    void update();

    /** The page a slot's source, Via or target belongs to, or −1. */
    static int pageFor (const engine::MatrixSlot&);

    myzel::workbench::Segmented& getTabs() noexcept { return tabs; }
    EnvelopePage& getEnvelope (int e) noexcept { return *envelopes[(size_t) e]; }
    LfoPage& getLfo (int l) noexcept { return *lfos[(size_t) l]; }

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    juce::String title() const;
    juce::String info() const;

    EditorModel& model;
    myzel::workbench::Segmented tabs { "Modulators", { "Env 1", "Env 2", "Env 3", "LFO 1", "LFO 2", "LFO 3", "LFO 4" } };
    std::array<std::unique_ptr<EnvelopePage>, engine::numEnvelopes> envelopes;
    std::array<std::unique_ptr<LfoPage>, engine::numLfos> lfos;
    int shownPage = 1;
    juce::String shownInfo;
    juce::Rectangle<int> titleArea;
};

} // namespace agate::ui::mod
