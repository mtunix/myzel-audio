#include "ui/tap/TapEditor.h"

#include "common/ui/workbench/UserSettings.h"
#include "tap/TapProcessor.h"

#include <cmath>

namespace calcite
{

using namespace ui;

namespace
{
    constexpr int pad = 12, labelWidth = 34, barGap = 4, scaleHeight = 10, channelLabel = 14;
    constexpr float peakFallDbPerSecond = 26.0f, rmsSeconds = 0.3f;

    float toDb (float gain, float floor)
    {
        return gain > 0.0f ? juce::jlimit (floor, 0.0f, 20.0f * std::log10 (gain)) : floor;
    }
}

TapEditor::TapEditor (TapProcessor& p)
    : juce::AudioProcessorEditor (p),
      processor (p),
      vblank (this, [this] (double t) { animateFrame (t); })
{
    applyTheme();
    setLookAndFeel (&look);
    setOpaque (true);
    setTitle ("Calcite Tap");
    setFocusContainerType (FocusContainerType::keyboardFocusContainer);

    addAndMakeVisible (header);
    addAndMakeVisible (nameField);

    nameField.setTitle ("Name");
    nameField.setDescription ("The name Calcite Switch lists this Tap under.");
    nameField.setFont (fonts->sans (wb::type::control));
    nameField.setIndents (8, 0);
    nameField.setJustification (juce::Justification::centredLeft);
    nameField.setInputRestrictions (tapState::maxNameLength);
    nameField.setSelectAllWhenFocused (true);
    nameField.setText (processor.getTapName(), false);
    nameField.onTextChange = [this] { nameEdited = true; };
    nameField.onReturnKey = [this] { commitName(); unfocusAllComponents(); };
    nameField.onFocusLost = [this] { commitName(); };
    nameField.onEscapeKey = [this]
    {
        nameEdited = false;
        nameField.setText (processor.getTapName(), false);
        unfocusAllComponents();
    };

    header.getSettings().setHelp ({ "Settings", "Theme and window size." });
    header.getSettings().onClick = [this]
    {
        settingsMenu().showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&header.getSettings()),
                                      [safe = juce::Component::SafePointer<TapEditor> (this)] (int result)
                                      {
                                          if (safe != nullptr && result > 0)
                                              safe->performSettingsItem (result);
                                      });
    };

    themeEvents->addChangeListener (this);
    juce::Desktop::getInstance().addDarkModeSettingListener (this);

    setResizable (true, true);
    setResizeLimits (minWidth, minHeight, maxWidth, maxHeight);
    const auto stored = wb::userSettings::windowSize ("tap");
    const auto valid = stored.getWidth() >= minWidth && stored.getHeight() >= minHeight;
    setSize (valid ? std::min (stored.getWidth(), maxWidth) : minWidth, valid ? std::min (stored.getHeight(), maxHeight) : minHeight);

    animateFrame (0.0);
}

TapEditor::~TapEditor()
{
    // A name typed and never confirmed is kept when the window closes, as leaving the field would.
    commitName();

    if (isTimerRunning())
        timerCallback();

    juce::Desktop::getInstance().removeDarkModeSettingListener (this);
    themeEvents->removeChangeListener (this);
    setLookAndFeel (nullptr);
}

void TapEditor::resized()
{
    if (getWidth() <= 0 || getHeight() <= 0)
        return;

    Layout l;
    auto area = getLocalBounds();
    l.header = area.removeFromTop (headerHeight);
    area = area.reduced (pad, 10);

    auto nameRow = area.removeFromTop (26);
    l.nameLabel = nameRow.removeFromLeft (labelWidth);
    nameRow.removeFromLeft (10);
    l.name = nameRow;

    area.removeFromTop (9);
    l.lamp = area.removeFromTop (13);

    // The meter keeps to the bottom; a taller window gives its bars the space, up to 14 px each.
    barHeight = juce::jlimit (6, 14, 6 + (getHeight() - minHeight) / 6);
    l.meter = area.removeFromBottom (2 * barHeight + barGap + 3 + scaleHeight);
    layout = l;

    header.setBounds (l.header);
    nameField.setBounds (l.name);

    startTimer (600);
    repaint();
}

void TapEditor::paint (juce::Graphics& g)
{
    const auto& t = wb::theme::current();
    g.fillAll (t.background);

    g.setFont (fonts->sans (wb::type::label));
    g.setColour (t.secondary);
    g.drawText ("Name", layout.nameLabel, juce::Justification::centredLeft, false);

    // The lamp and its words.
    auto lamp = layout.lamp.toFloat();
    drawLamp (g, { lamp.getX() + 3.5f, lamp.getCentreY() }, 7.0f, shownLit);
    lamp.removeFromLeft (14.0f);

    const auto titleFont = fonts->sansSemiBold (wb::type::control);
    const auto titleWidth = wb::textWidth (titleFont, shownTitle) + 1.0f;
    g.setFont (titleFont);
    g.setColour (t.text);
    g.drawText (shownTitle, lamp.removeFromLeft (titleWidth), juce::Justification::centredLeft, false);
    lamp.removeFromLeft (6.0f);
    g.setFont (fonts->sans (wb::type::control));
    g.setColour (t.secondary);
    g.drawText (wb::fitted (shownText, g.getCurrentFont(), lamp.getWidth()), lamp, juce::Justification::centredLeft, false);

    // The send meter: L and R, peak behind RMS, on a dB scale from the floor to 0 dBFS.
    auto meter = layout.meter.toFloat();
    const auto bars = meter.withTrimmedLeft ((float) channelLabel);
    auto x = [&] (float db) { return bars.getX() + bars.getWidth() * (db - meterFloorDb) / -meterFloorDb; };

    g.setFont (fonts->mono (wb::type::meter));
    for (int ch = 0; ch < 2; ++ch)
    {
        const auto row = meter.withY (meter.getY() + (float) ch * (barHeight + barGap)).withHeight ((float) barHeight);
        g.setColour (t.secondary);
        g.drawText (ch == 0 ? "L" : "R", row.withWidth ((float) channelLabel).expanded (0.0f, 3.0f), juce::Justification::centredLeft, false);

        const auto track = row.withTrimmedLeft ((float) channelLabel);
        g.setColour (t.track);
        g.fillRoundedRectangle (track, 1.0f);
        g.setColour (t.meterPeak);
        g.fillRoundedRectangle (track.withRight (x (peakDb[ch])), 1.0f);
        g.setColour (t.meterRms);
        g.fillRoundedRectangle (track.withRight (x (rmsDb[ch])), 1.0f);
    }

    g.setColour (t.secondary);
    const auto scaleRow = meter.removeFromBottom ((float) scaleHeight);
    for (const auto db : { -48.0f, -36.0f, -24.0f, -12.0f, 0.0f })
    {
        const auto text = db < 0.0f ? wb::withMinus (juce::String ((int) db)) : juce::String ("0");
        const auto w = wb::textWidth (g.getCurrentFont(), text) + 2.0f;
        auto at = x (db) - w * 0.5f;
        at = juce::jlimit (bars.getX(), bars.getRight() - w, at);
        g.drawText (text, juce::Rectangle<float> (at, scaleRow.getY(), w, scaleRow.getHeight()),
                    juce::Justification::centred, false);
    }
}

//==============================================================================
void TapEditor::animateFrame (double timeSeconds)
{
    const auto dt = lastFrameTime < 0.0 ? (1.0 / 60.0) : juce::jlimit (0.0, 0.1, timeSeconds - lastFrameTime);
    lastFrameTime = timeSeconds;

    followTheme (dt);

    // A session restored while the editor is open brings its name; typing is left alone.
    if (! nameEdited && nameField.getText() != processor.getTapName())
        nameField.setText (processor.getTapName(), false);

    juce::String title, text;
    auto lit = false;
    switch (processor.getLinkState())
    {
        case TapProcessor::LinkState::linked:
            title = "Linked";
            text = "a Switch reads it";
            lit = true;
            break;
        case TapProcessor::LinkState::waiting:
            title = "Waiting";
            text = "no Switch has read it in the last second";
            break;
        case TapProcessor::LinkState::unavailable:
            title = "Unavailable";
            text = "the system refused the shared memory";
            break;
    }

    if (title != shownTitle || text != shownText || lit != shownLit)
    {
        shownTitle = title;
        shownText = text;
        shownLit = lit;
        repaint (layout.lamp);
    }

    followMeters ((float) dt);
}

void TapEditor::followMeters (float dt)
{
    const auto levels = processor.takeSendLevels();
    auto changed = false;

    for (int ch = 0; ch < 2; ++ch)
    {
        // The peak jumps up and falls back; the RMS is smoothed over 300 ms.
        const auto peak = std::max (toDb (levels.peak[ch], meterFloorDb), peakDb[ch] - peakFallDbPerSecond * dt);
        meanSquare[ch] += (1.0f - std::exp (-dt / rmsSeconds)) * (levels.meanSquare[ch] - meanSquare[ch]);
        const auto rms = toDb (std::sqrt (meanSquare[ch]), meterFloorDb);

        changed = changed || std::abs (peak - peakDb[ch]) > 0.05f || std::abs (rms - rmsDb[ch]) > 0.05f;
        peakDb[ch] = peak;
        rmsDb[ch] = rms;
    }

    if (changed)
        repaint (layout.meter);
}

void TapEditor::commitName()
{
    // Only typing is stored: a field left untouched never writes over a name the host restored.
    if (! nameEdited)
        return;

    nameEdited = false;
    processor.setTapName (nameField.getText());
    nameField.setText (processor.getTapName(), false);
}

//==============================================================================
juce::PopupMenu TapEditor::settingsMenu() const
{
    return ui::settingsMenu (windowSizes, getLocalBounds(), false);
}

void TapEditor::performSettingsItem (int id)
{
    if (id >= themeItem && id <= themeItem + (int) wb::ThemeChoice::system)
        setThemeChoice ((wb::ThemeChoice) (id - themeItem));
    else if (id >= sizeItem && id < sizeItem + (int) std::size (windowSizes))
        setWindowSize (windowSizes[id - sizeItem].width, windowSizes[id - sizeItem].height);
}

void TapEditor::setWindowSize (int width, int height)
{
    setSize (juce::jlimit (minWidth, maxWidth, width), juce::jlimit (minHeight, maxHeight, height));
    timerCallback();
}

void TapEditor::changeListenerCallback (juce::ChangeBroadcaster*)
{
    applyTheme();
}

void TapEditor::darkModeSettingChanged()
{
    if (wb::userSettings::theme() == wb::ThemeChoice::system)
        applyTheme();
}

void TapEditor::timerCallback()
{
    stopTimer();
    wb::userSettings::setWindowSize ({ getWidth(), getHeight() }, "tap");
}

void TapEditor::followTheme (double dt)
{
    // Tap and Switch are two binaries, each with its own copy of the theme: one chosen in the other
    // plugin reaches this one through the settings file.
    themeAge += dt;
    if (themeAge < 1.0)
        return;

    themeAge = 0.0;
    if (wb::theme::resolve (wb::userSettings::theme()) != wb::theme::currentName())
        applyTheme();
}

void TapEditor::applyTheme()
{
    wb::theme::apply (wb::theme::resolve (wb::userSettings::theme()));
    look.refresh();
    nameField.applyColourToAllText (wb::theme::current().text);
    nameField.applyFontToAllText (fonts->sans (wb::type::control));
    repaint();
}

} // namespace calcite
