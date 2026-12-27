#include "common/ui/PluginEditor.h"

#include "common/plugin/UiState.h"
#include "common/ui/FocusReturn.h"
#include "common/ui/HostKeys.h"
#include "common/ui/StudioTheme.h"

namespace myzel::ui
{

namespace
{
    float clampScale (float s)
    {
        return juce::jlimit (metrics::minScale, metrics::maxScale, s);
    }

    /** JUCE's order (Base), with the padlock moved to just after the view's Mix control. */
    template <typename Base>
    class MixLockOrder final : public juce::ComponentTraverser
    {
    public:
        MixLockOrder (juce::Component& badgeIn, juce::Component* mixIn, juce::Component* (juce::Component::*findContainerIn)() const)
            : badge (badgeIn), mix (mixIn), findContainer (findContainerIn)
        {
        }

        juce::Component* getDefaultComponent (juce::Component* parent) override
        {
            const auto all = getAllComponents (parent);
            return all.empty() ? nullptr : all.front();
        }

        juce::Component* getNextComponent (juce::Component* current) override     { return neighbour (current, 1); }
        juce::Component* getPreviousComponent (juce::Component* current) override { return neighbour (current, -1); }

        std::vector<juce::Component*> getAllComponents (juce::Component* parent) override
        {
            auto all = base.getAllComponents (parent);
            auto badgeAt = std::find (all.begin(), all.end(), &badge);

            if (badgeAt == all.end() || std::find (all.begin(), all.end(), mix) == all.end())
                return all;

            all.erase (badgeAt);
            all.insert (std::next (std::find (all.begin(), all.end(), mix)), &badge);
            return all;
        }

    private:
        juce::Component* neighbour (juce::Component* current, int step)
        {
            const auto all = getAllComponents ((current->*findContainer)());
            const auto at = std::find (all.begin(), all.end(), current);

            if (at == all.end())
                return nullptr;

            const auto index = std::distance (all.begin(), at) + step;
            return index >= 0 && index < (std::ptrdiff_t) all.size() ? all[(size_t) index] : nullptr;
        }

        Base base;
        juce::Component& badge;
        juce::Component* mix;
        juce::Component* (juce::Component::*findContainer)() const;
    };
}

PluginEditor::PluginEditor (juce::AudioProcessor& p, std::unique_ptr<EditorController> c, int width,
                            HeaderConfig headerConfig, ViewFactory factory)
    : juce::AudioProcessorEditor (p),
      host (c->getHost()),
      controller (std::move (c)),
      makeView (std::move (factory)),
      header (host, controller->getPresets(), controller->getAb(), dialog, headerConfig),
      baseWidth (width),
      vblank (this, [this] (double t) { animateFrame (t); })
{
    // First, so a session restored on another thread from here on is followed once the editor stands.
    host.getState().state.addListener (this);

    setLookAndFeel (&lookAndFeel);
    setOpaque (true);

    // Read the stored scale first: setting resize limits resizes (and so re-stores the scale).
    const auto storedScale = clampScale ((float) host.getUiState().getProperty (plugin::uistate::scale, 1.0f));
    scale = storedScale;

    setResizable (true, false);

    header.getScale = [this] { return scale; };
    header.onScaleChosen = [this] (float s) { setScale (s); };
    header.onViewChosen = [this] (ViewMode m)
    {
        if (m != getViewMode())
            setView (m);
    };

    mixLockBadge.setTooltips (headerConfig.mixLockOffTooltip, headerConfig.mixLockOnTooltip);
    mixLockBadge.onClick = [this]
    {
        auto& presets = controller->getPresets();
        presets.setMixLocked (! presets.isMixLocked());
    };

    // Screen readers ask the editor for its children, so they get the padlock's place after Mix too. Tab goes round its
    // controls and never stops at the editor itself, which draws no ring.
    setFocusContainerType (FocusContainerType::keyboardFocusContainer);
    setWantsKeyboardFocus (true);   // with no control in focus: a host's wrapper would swallow F1

    // Keyboard order: the header and the dialog before the view's controls.
    header.setExplicitFocusOrder (1);
    dialog.setExplicitFocusOrder (2);

    content.addAndMakeVisible (header);
    content.addChildComponent (mixLockBadge);
    content.addChildComponent (dialog);
    addAndMakeVisible (content);

    tooltips = std::make_unique<TipWindow> (&content, 900);
    tooltips->setOpaque (false);
    manual = std::make_unique<TipManual> (content, tooltips.get());

    controller->getPresets().onChange = [this]
    {
        header.refresh();
        updateMixLockBadge();
    };

    // The session remembers the view it was edited in (the user's default if it has none yet).
    const auto mode = controller->getView();
    host.getUiState().setProperty (plugin::uistate::view, toString (mode), nullptr);
    showView (mode);
    applyBaseSize (storedScale);
}

PluginEditor::~PluginEditor()
{
    host.getState().state.removeListener (this);
    cancelPendingUpdate();
    controller->getPresets().onChange = nullptr;
    manual.reset();
    tooltips.reset();
    view.reset();
    setLookAndFeel (nullptr);
}

void PluginEditor::showView (ViewMode mode)
{
    if (view != nullptr && view->getMode() == mode)
        return;

    if (manual != nullptr)
        manual->getHelp().close();
    if (view != nullptr)
        FocusReturn().giveBack (*view);
    view.reset();
    view = makeView (mode, *controller);

    view->onBaseSizeChanged = [this] { applyBaseSize (scale); };
    view->refreshHeader = [this] { header.refresh(); };

    content.addAndMakeVisible (*view, 0);   // under the header, the badge and the dialog

    header.setView (mode);
    header.refresh();
    updateMixLockBadge();

    // A new view starts its frame clock afresh.
    lastFrameTime = -1.0;
    framesSinceRefresh = 0;

    if (getConstrainer() != nullptr && getWidth() > 0)
        applyBaseSize (scale);   // the panel with its deck open is taller than the studio view

    resized();
    repaint();
}

void PluginEditor::updateMixLockBadge()
{
    if (view == nullptr)
        return;

    const auto placement = view->getMixLockPlacement();
    const auto& presets = controller->getPresets();

    if (view->getMode() == ViewMode::studio)
        mixLockBadge.setInks ({ Theme::studio().textDim, Theme::studio().text, Theme::studio().accent });
    else
        mixLockBadge.setInks ({ Theme::palette().legendDim, Theme::palette().legend, Theme::palette().focus });

    if (placement.has_value())
        mixLockBadge.place (placement->glyphCentre, placement->hitArea);

    mixLockBadge.setLocked (presets.isMixLocked());
    mixLockBadge.setVisible (placement.has_value() && presets.canLockMix());
}

juce::Component* PluginEditor::mixControl() const
{
    if (view == nullptr)
        return nullptr;

    const auto placement = view->getMixLockPlacement();
    return placement.has_value() ? placement->mix : nullptr;
}

std::unique_ptr<juce::ComponentTraverser> PluginEditor::createKeyboardFocusTraverser()
{
    return std::make_unique<MixLockOrder<juce::KeyboardFocusTraverser>> (mixLockBadge, mixControl(), &juce::Component::findKeyboardFocusContainer);
}

std::unique_ptr<juce::ComponentTraverser> PluginEditor::createFocusTraverser()
{
    return std::make_unique<MixLockOrder<juce::FocusTraverser>> (mixLockBadge, mixControl(), &juce::Component::findFocusContainer);
}

void PluginEditor::applyBaseSize (float newScale)
{
    // Width sets the scale; the height follows the view (the panel's Advanced deck adds a strip).
    newScale = clampScale (newScale);
    const auto w = (double) baseWidth, h = (double) view->getBaseHeight();
    setResizeLimits (juce::roundToInt (w * metrics::minScale), juce::roundToInt (h * metrics::minScale),
                     juce::roundToInt (w * metrics::maxScale), juce::roundToInt (h * metrics::maxScale));

    if (auto* c = getConstrainer())
        c->setFixedAspectRatio (w / h);

    scale = newScale;
    setSize (juce::roundToInt (w * scale), juce::roundToInt (h * scale));
    resized();
}

void PluginEditor::setView (ViewMode mode)
{
    controller->setView (mode);
    showView (mode);
}

void PluginEditor::animateFrame (double timeSeconds)
{
    const auto dt = lastFrameTime < 0.0 ? (1.0f / 60.0f)
                                        : (float) juce::jlimit (0.0, 0.1, timeSeconds - lastFrameTime);
    lastFrameTime = timeSeconds;

    view->animateFrame (dt);
    manual->frame();

    // Undo history and the preset's modified flag change behind the header's back.
    if (++framesSinceRefresh >= 6)
    {
        framesSinceRefresh = 0;
        header.refresh();
    }
}

void PluginEditor::valueTreeRedirected (juce::ValueTree&)
{
    // A session a host restored off the message thread (JUCE's LV2 wrapper does) is taken in here, perhaps in the
    // middle of an edit or of this editor's constructor: followed a message later.
    if (! plugin::SessionSnapshot::isAdopting())
        followSession();
    else
        triggerAsyncUpdate();
}

void PluginEditor::followSession()
{
    // The host restored a session while the editor is open: re-read it, then follow its view.
    view->sessionRestored();
    header.refresh();
    updateMixLockBadge();

    const auto mode = controller->getView();

    juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<PluginEditor> (this), mode]
    {
        if (safe != nullptr)
            safe->showView (mode);
    });
}

void PluginEditor::setScale (float newScale)
{
    applyBaseSize (newScale);
}

bool PluginEditor::keyPressed (const juce::KeyPress& key)
{
    // F1, Tab to the first control, while the card is open Escape, and what the host must not get; the rest goes on to it.
    return manual->keyPressed (key) || tabIntoEditor (*this, key) || isDeletion (key) || isSpentFieldUndo (key);
}

void PluginEditor::paint (juce::Graphics& g)
{
    g.fillAll (view != nullptr && view->getMode() == ViewMode::studio ? Theme::studio().background
                                                                       : Theme::palette().panelBottom);
}

void PluginEditor::resized()
{
    if (view == nullptr || getWidth() <= 0)
        return;

    scale = clampScale ((float) getWidth() / (float) baseWidth);

    const auto bounds = juce::Rectangle<int> (baseWidth, view->getBaseHeight());
    content.setTransform (juce::AffineTransform::scale (scale));
    content.setBounds (bounds);
    view->setBounds (bounds);
    header.setBounds (juce::Rectangle<float> ((float) baseWidth, metrics::headerHeight).toNearestInt());
    dialog.setBounds (bounds);

    host.getUiState().setProperty (plugin::uistate::scale, scale, nullptr);
}

} // namespace myzel::ui
