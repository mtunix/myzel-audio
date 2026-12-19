#include "ModFixture.h"

#include "common/testing/UiTestKit.h"

namespace
{
using namespace agate;
using namespace agate::snapshot;
using T = wb::ThemeChoice;
namespace uistate = agate::ui::uistate;

void showMod (AgateProcessor&, juce::ValueTree& ui)
{
    ui.setProperty (uistate::displayView, "mod", nullptr);
}

void board (AgateEditor& e)
{
    mod::boardMatrix (e.getModel());
    e.animateFrame (0.0);
}

Scene modScene (const juce::String& name, T theme, std::function<void (AgateEditor&)> after = nullptr)
{
    return scene (name, theme, showMod, [after] (AgateEditor& e)
    {
        board (e);
        if (after != nullptr)
            after (e);
    });
}

std::pair<juce::Component*, juce::PopupMenu> rowMenu (AgateEditor& e, int row, int which)
{
    auto& v = mod::modView (e);
    v.frame (0.0);
    auto& r = v.row (row);
    switch (which)
    {
        case 0:  return { &r.getSource(), r.sourceMenu()->menu };
        case 1:  return { &r.getTarget(), r.targetMenu()->menu };
        default: return { &r.getMenuButton(), r.slotMenu()->menu };
    }
}

void dragHandle (AgateEditor& e, ui::mod::EnvelopeEditor& graph, ui::mod::EnvelopeEditor::Handle h, juce::Point<float> by)
{
    juce::ignoreUnused (e);
    const auto at = graph.handlePosition (h);
    graph.mouseMove (myzel::testing::makeEvent (graph, at, {}));
    graph.mouseDown (myzel::testing::makeEvent (graph, at, juce::ModifierKeys::leftButtonModifier));
    graph.mouseDrag (myzel::testing::makeEvent (graph, at + by * 0.5f, juce::ModifierKeys::leftButtonModifier, 1, true));
    graph.mouseDrag (myzel::testing::makeEvent (graph, at + by, juce::ModifierKeys::leftButtonModifier, 1, true));
}

const SceneRegistration modScenes { "mod", []
{
    std::vector<Scene> s;

    auto matrixDark = modScene ("mod-01-matrix-dark", T::dark);
    matrixDark.scales = { 1.0f, 2.0f };
    matrixDark.named = "Ensemble";
    s.push_back (matrixDark);
    s.push_back (modScene ("mod-01-matrix-light", T::light));

    s.push_back (modScene ("mod-02-env1-dark", T::dark, [] (AgateEditor& e)
    {
        e.getModel().setUiValue (uistate::modSlot, "m00000109");
        mod::modView (e).getPanel().showPage (0);
        hover (e, mod::modView (e).getPanel().getEnvelope (0).getGraph());
    }));
    s.push_back (modScene ("mod-03-lfo1-dark", T::dark, [] (AgateEditor& e)
    {
        e.getModel().setUiValue (uistate::modSlot, "m00000105");
    }));
    s.push_back (modScene ("mod-04-lfo2-sync-light", T::light, [] (AgateEditor& e)
    {
        e.getModel().edit ("Scene LFO 2", [] (engine::Instrument& i)
        {
            auto& l = i.voice.lfo[1];
            l.shape = engine::LfoShape::sampleHold;
            l.sync = true;
            l.syncRate = { engine::SyncDivision::sixteenth, engine::SyncFeel::triplet };
            l.poly = false;
            l.delay = 1.0f;
            l.fade = 0.0f;
        });
        mod::modView (e).getPanel().showPage (4);
    }));
    s.push_back (modScene ("mod-05-full-dark", T::dark, [] (AgateEditor& e)
    {
        e.getModel().edit ("Scene full", [] (engine::Instrument& i)
        {
            for (int n = (int) i.matrix.size(); n < engine::numMatrixSlots; ++n)
            {
                auto slot = mod::slotOf ("", (engine::ModSource) (1 + n % 20), (engine::ModTarget) (1 + (n * 7) % 41), 0.0f, 1 + n % 8);
                slot.id = "m" + juce::String::toHexString (0x200 + n).paddedLeft ('0', 8);
                slot.amount = 0.3f * engine::infoOf (slot.target).amountLimit * (n % 2 == 0 ? 1.0f : -1.0f);
                i.matrix.push_back (slot);
            }
        });
        e.getModel().setUiValue (uistate::modSlot, "m00000217");
    }));
    s.push_back (scene ("mod-06-empty-light", T::light, showMod, [] (AgateEditor& e)
    {
        e.getModel().edit ("Scene empty", [] (engine::Instrument& i) { i.matrix.clear(); });
    }));

    auto minimum = modScene ("mod-07-minimum-dark", T::dark);
    minimum.width = 960;
    minimum.height = 600;
    s.push_back (minimum);

    auto wide = modScene ("mod-08-wide-dark", T::dark);
    wide.width = 1920;
    wide.height = 760;
    s.push_back (wide);

    s.push_back (scene ("mod-09-panel-closed-light", T::light, [] (AgateProcessor& p, juce::ValueTree& ui)
    {
        showMod (p, ui);
        ui.setProperty (uistate::sidebarOpen, false, nullptr);
    }, board));

    auto source = modScene ("mod-10-menu-source", T::dark);
    source.menu = [] (AgateEditor& e) { return rowMenu (e, 2, 0); };
    s.push_back (source);
    auto target = modScene ("mod-11-menu-target", T::light);
    target.menu = [] (AgateEditor& e) { return rowMenu (e, 2, 1); };
    s.push_back (target);
    auto slot = modScene ("mod-12-menu-slot", T::dark);
    slot.menu = [] (AgateEditor& e) { return rowMenu (e, 7, 2); };
    s.push_back (slot);

    s.push_back (modScene ("mod-13-help-dark", T::dark, [] (AgateEditor& e)
    {
        auto& v = mod::modView (e);
        v.frame (0.0);
        hover (e, v.row (2).getVia());
    }));
    s.push_back (modScene ("mod-14-focus-light", T::light, [] (AgateEditor& e)
    {
        auto& v = mod::modView (e);
        v.frame (0.0);
        v.row (3).getAmount().grabKeyboardFocus();
    }));
    s.push_back (modScene ("mod-15-drag-dark", T::dark, [] (AgateEditor& e)
    {
        auto& graph = mod::modView (e).getPanel().getEnvelope (1).getGraph();
        dragHandle (e, graph, ui::mod::EnvelopeEditor::Handle::decay, { 30.0f, -40.0f });
    }));
    s.push_back (modScene ("mod-16-env3-light", T::light, [] (AgateEditor& e)
    {
        e.getModel().edit ("Scene ENV 3", [] (engine::Instrument& i)
        {
            auto& x = i.voice.env[2];
            x.delay = 0.08f;
            x.attack = 0.4f;
            x.hold = 0.2f;
            x.decay = 1.5f;
            x.sustain = 0.55f;
            x.release = 2.0f;
            x.attackCurve = -0.6f;
            x.releaseCurve = 0.3f;
        });
        mod::modView (e).getPanel().showPage (2);
    }));
    // The integration's sizes (src/ui/DESIGN.md, Snapshot tool): XL in both themes, the minimum in the other theme.
    for (const auto theme : { T::dark, T::light })
    {
        auto x = modScene (juce::String ("mod-20-xl-") + (theme == T::dark ? "dark" : "light"), theme);
        x.width = AgateEditor::windowSizes[3].width;
        x.height = AgateEditor::windowSizes[3].height;
        s.push_back (x);
    }
    auto minimumLight = modScene ("mod-21-minimum-light", T::light);
    minimumLight.width = AgateEditor::minWidth;
    minimumLight.height = AgateEditor::minHeight;
    s.push_back (minimumLight);

    return s;
} };

} // namespace
