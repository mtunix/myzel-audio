#include "ui/GalenaEditor.h"

#include "plugin/PluginProcessor.h"

namespace galena
{

using namespace ui;
using myzel::workbench::Dialog;
using myzel::workbench::HelpText;

GalenaEditor::GalenaEditor (GalenaProcessor& p)
    : EditorShell (p, { minWidth, minHeight, maxWidth, maxHeight, defaultWidth, defaultHeight, windowSizes }),
      processor (p),
      controller (std::make_unique<GalenaController> (p)),
      model (p.getChain().feed()),
      header (*controller, params::bypass),
      toolbar (*controller),
      scope (*controller, model),
      meters (model),
      controlBar (*controller),
      presetMenus (*this, header, *controller, dialog,
                   { "Name your preset. It is stored as a file in your user preset folder, with the oversampling.", false }),
      vblank (this, [this] (double t)
              {
                  if (vblankClock)
                      animateFrame (t);
              })
{
    setTitle ("Galena");

    for (auto* c : std::initializer_list<juce::Component*> { &header, &toolbar, &scope, &meters, &controlBar })
        addAndMakeVisible (c);
    addChildComponent (helpCard);
    addChildComponent (dialog);

    // Keyboard order follows the window top to bottom; the scope is a picture, its lines are the Ceiling knob's.
    header.setExplicitFocusOrder (1);
    toolbar.setExplicitFocusOrder (2);
    controlBar.setExplicitFocusOrder (3);

    toolbar.showMenu = [this] (juce::Component& target, juce::PopupMenu m, std::function<void (int)> chosen)
    {
        showMenu (target, std::move (m), std::move (chosen));
    };

    controller->addListener (this);
    followSession (processor.getState().state);

    restoreWindowSize();
    animateFrame (0.0);
}

GalenaEditor::~GalenaEditor()
{
    closing();

    // Learn ends with the editor: its gesture on Input closes, and nothing moves Input afterwards.
    controller->stopLearn();
    controller->removeListener (this);
}

//==============================================================================
void GalenaEditor::computeLayout()
{
    Layout l;
    l.compact = getHeight() < compactHeight;
    controlBar.setCompact (l.compact);

    auto area = getLocalBounds();
    l.header = area.removeFromTop (l.compact ? 40 : 44);
    l.controlBar = area.removeFromBottom (controlBar.preferredHeight());

    // The mock's content padding: 10 over the toolbar, 12 at the sides and over the bar.
    area = area.withTrimmedTop (l.compact ? 6 : 10).withTrimmedBottom (l.compact ? 8 : 12).reduced (12, 0);
    l.toolbar = area.removeFromTop (28);
    area.removeFromTop (8);
    l.meters = area.removeFromRight (MeterStrip::width);
    area.removeFromRight (8);
    l.scope = area;

    layout = l;
}

void GalenaEditor::resized()
{
    if (getWidth() <= 0 || getHeight() <= 0)
        return;

    computeLayout();

    header.setBounds (layout.header);
    toolbar.setBounds (layout.toolbar);
    scope.setBounds (layout.scope);
    meters.setBounds (layout.meters);
    controlBar.setBounds (layout.controlBar);
    dialog.setBounds (getLocalBounds());
    dialog.toFront (false);
    helpCard.clear();
    repaint();
}

void GalenaEditor::paint (juce::Graphics& g)
{
    g.fillAll (theme::current().background);
}

//==============================================================================
void GalenaEditor::animateFrame (double timeSeconds)
{
    const auto dt = frameStep (timeSeconds);

    controller->tick ((float) dt);
    controller->tickLearn();
    model.update (dt, controller->mode(), controller->bypassed());

    header.update();
    toolbar.update();
    scope.update();
    meters.update (dt, controller->bypassed());
    controlBar.update();

    // The grown card stands in for the small one while it is open.
    const auto pressed = juce::Desktop::getInstance().getMainMouseSource().isDragging() || scope.isDragging();
    helpCard.tick (dt, pressed || dialog.isOpen() || manualHelp.isOpen());
}

//==============================================================================
void GalenaEditor::helpShown (const juce::Component* source, const HelpText& help, bool fromFocus)
{
    if (source == nullptr || dialog.isOpen())
        return;

    if (fromFocus)
    {
        focusSource = source;
        focusHelp = help;
    }

    auto anchor = getLocalArea (source, source->getLocalBounds());
    // Over a large part (the scope, the meters) the card follows the pointer rather than the part's edge.
    if (! fromFocus && anchor.getHeight() > 120)
        anchor = juce::Rectangle<int> (0, 0, 1, 16).withPosition (getMouseXYRelative()).translated (0, 4);

    helpCard.follow (source, help, anchor, layout.controlBar.intersects (anchor), hasManual (help));
}

void GalenaEditor::helpHidden (const juce::Component* source, bool fromFocus)
{
    if (fromFocus && source == focusSource)
    {
        focusSource = nullptr;
        focusHelp = {};
    }

    if (helpCard.source() != source)
        return;

    // Leaving a control under the pointer gives the card back to the one in focus, if any.
    if (! fromFocus && focusSource != nullptr && focusSource != source)
        helpShown (focusSource, focusHelp, true);
    else
        helpCard.clear();
}

void GalenaEditor::uiChanged()
{
    toolbar.update();
    scope.update();
}

void GalenaEditor::sessionRestored()
{
    // The host restored a session while the editor is open: its UI state (the scope's window) comes with it.
    dialog.close();
    helpCard.clear();
    resized();
    animateFrame (lastFrameTime());
}

bool GalenaEditor::dismiss()
{
    if (dialog.isOpen())
        dialog.close();
    else if (helpCard.isShowing())
        helpCard.clear();
    else
        return false;
    return true;
}

//==============================================================================
void GalenaEditor::menuOpening()
{
    helpCard.clear();
}

void GalenaEditor::openHelp()
{
    helpCard.clear();
    Dialog::Options o;
    o.title = "Using Galena";
    o.message = "Drag a knob up or down; Shift drags finely and the wheel steps. Double-click a knob to reset it; Alt-click or "
                "Return types a value, right-click offers both. In the scope, drag either dashed line to set the Ceiling, "
                "double-click one to reset it. Learn listens while you play the loudest part and sets Input to bring its peak "
                "to 0 dBFS; click it again to stop. Tab moves between controls and the arrow keys change them. Rest the pointer "
                "on anything for a moment to see what it does, and press F1 for its part of the manual; click a meter to reset its hold.";
    o.confirmLabel = "Close";
    o.withCancel = false;
    o.linkLabel = juce::String (juce::CharPointer_UTF8 ("Manual \xe2\x86\x97"));
    o.onLink = [this] { openManualOnline(); };
    dialog.open (o);
}

juce::String GalenaEditor::helpValueFor (const juce::Component* source, const HelpText& help) const
{
    // The toolbar's fields show the factor in effect, which is what the card names.
    if (auto* field = dynamic_cast<const FieldButton*> (source))
        return field->getValue();
    return EditorShell::helpValueFor (source, help);
}

} // namespace galena
