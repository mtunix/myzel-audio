#include "ui/views/quick/QuickParts.h"

#include "common/plugin/TypedNumber.h"
#include "ui/InstrumentBinding.h"
#include "ui/Theme.h"

#include <utility>

namespace agate::ui::quick
{

using namespace myzel::workbench;

namespace
{
    const char* const noteNames[] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
}

juce::String keyName (int key)
{
    const auto octave = (key >= 0 ? key / 12 : (key - 11) / 12) - 2;
    return juce::String (noteNames[((key % 12) + 12) % 12]) + juce::String (octave);
}

std::optional<int> parseKey (const juce::String& typed)
{
    const auto t = typed.trim().replace (juce::String::fromUTF8 ("\xe2\x88\x92"), "-").replace (juce::String::fromUTF8 ("\xe2\x99\xaf"), "#")
                       .replace (juce::String::fromUTF8 ("\xe2\x99\xad"), "b");
    if (t.isEmpty())
        return std::nullopt;

    if (t.containsOnly ("0123456789"))
        return juce::jlimit (0, 127, t.getIntValue());

    static const int semis[] { 9, 11, 0, 2, 4, 5, 7 };     // A B C D E F G
    const auto letter = juce::CharacterFunctions::toUpperCase (t[0]);
    if (letter < 'A' || letter > 'G')
        return std::nullopt;

    auto semitone = semis[letter - 'A'];
    auto rest = t.substring (1);
    if (rest.startsWithChar ('#'))
    {
        ++semitone;
        rest = rest.substring (1);
    }
    else if (rest.startsWithChar ('b'))
    {
        --semitone;
        rest = rest.substring (1);
    }

    if (rest.isEmpty() || ! rest.trim().containsOnly ("-0123456789"))
        return std::nullopt;

    const auto key = (rest.getIntValue() + 2) * 12 + semitone;
    if (key < 0 || key > 127)
        return std::nullopt;
    return key;
}

//==============================================================================
QuickBinding::QuickBinding (EditorModel& m, Spec s) : model (m), spec (std::move (s)) {}

float QuickBinding::value() const
{
    return spec.get (model).value_or (spec.defaultValue);
}

float QuickBinding::position() const
{
    return spec.range.convertTo0to1 (juce::jlimit (spec.range.start, spec.range.end, value()));
}

void QuickBinding::begin()
{
    model.beginGesture (spec.editName);
}

void QuickBinding::write (float v)
{
    v = spec.range.snapToLegalValue (juce::jlimit (spec.range.start, spec.range.end, v));
    const auto apply = [this, v] (engine::Instrument& i)
    {
        auto copy = i;
        if (spec.set (model, copy, v))
            i = std::move (copy);
    };

    if (model.inGesture())
        model.gestureEdit (apply);
    else
        model.edit (spec.editName, apply);
}

void QuickBinding::setPosition (float travel)
{
    write (spec.range.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, travel)));
}

float QuickBinding::stepFrom (float p, float travel) const
{
    return visibleStep (p, travel, [this] (float t)
                        { return spec.format (spec.range.snapToLegalValue (spec.range.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, t)))); });
}

void QuickBinding::end()
{
    model.endGesture();
}

void QuickBinding::setFromText (const juce::String& entered)
{
    const auto typed = withShownUnit (entered, text());
    std::optional<float> v;
    if (spec.parse != nullptr)
        v = spec.parse (typed);
    else
    {
        const auto cleaned = myzel::plugin::plainNumber (typed).trim();
        if (cleaned.containsAnyOf ("0123456789"))
            v = cleaned.getFloatValue() / (cleaned.endsWithIgnoreCase ("ms") ? 1000.0f : 1.0f);
    }

    if (v.has_value())
    {
        model.endGesture();
        write (*v);
    }
}

//==============================================================================
DeferredBinding::DeferredBinding (Spec s) : spec (std::move (s)) {}

void DeferredBinding::begin()
{
    held = true;
    pending = startValue = spec.get();
}

void DeferredBinding::setPosition (float travel)
{
    const auto v = spec.range.snapToLegalValue (spec.range.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, travel)));
    if (held)
        pending = v;
    else if (! juce::approximatelyEqual (v, spec.get()))
        spec.commit (v);
}

float DeferredBinding::stepFrom (float p, float travel) const
{
    return visibleStep (p, travel, [this] (float t)
                        { return spec.format (spec.range.snapToLegalValue (spec.range.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, t)))); });
}

void DeferredBinding::end()
{
    if (! held)
        return;
    held = false;
    if (! juce::approximatelyEqual (pending, startValue))
        spec.commit (pending);
}

void DeferredBinding::setFromText (const juce::String& typed)
{
    const auto cleaned = myzel::plugin::plainNumber (typed).trim();
    if (! cleaned.containsAnyOf ("0123456789"))
        return;
    auto v = cleaned.getFloatValue();
    if (spec.range.end <= 1.0f && cleaned.endsWithChar ('%'))
        v /= 100.0f;
    v = spec.range.snapToLegalValue (juce::jlimit (spec.range.start, spec.range.end, v));
    if (! juce::approximatelyEqual (v, spec.get()))
        spec.commit (v);
}

//==============================================================================
QuickSlider::QuickSlider (ValueBinding& b, const juce::String& text) : ValueControl (b), label (text)
{
    setTitle (text);
    setWantsKeyboardFocus (true);
}

juce::Rectangle<float> QuickSlider::trackArea() const
{
    auto area = getLocalBounds().toFloat();
    area.removeFromTop (14.0f);
    return area.reduced (7.0f, 0.0f).withSizeKeepingCentre (area.getWidth() - 14.0f, 4.0f);
}

juce::Rectangle<int> QuickSlider::entryArea() const
{
    return getLocalBounds().removeFromTop (16).removeFromRight (64);
}

float QuickSlider::travelAt (float x) const
{
    const auto track = trackArea();
    return juce::jlimit (0.0f, 1.0f, (x - track.getX()) / std::max (1.0f, track.getWidth()));
}

QuickSlider::~QuickSlider()
{
    endSlide();
}

void QuickSlider::endSlide()
{
    owner.release();
    if (std::exchange (sliding, false))
        binding.end();
}

void QuickSlider::mouseDown (const juce::MouseEvent& e)
{
    if (owner.blocks (e))
        return;

    endSlide();
    ValueControl::mouseDown (e);
    if (e.mods.isPopupMenu() || e.mods.isAltDown() || e.mods.isCommandDown() || e.mods.isCtrlDown() || isEntryOpen())
        return;

    owner.take (e);
    sliding = true;
    binding.begin();
    binding.setPosition (travelAt ((float) e.x));
    update();
}

void QuickSlider::mouseDrag (const juce::MouseEvent& e)
{
    if (! sliding || ! owner.owns (e))
        return;
    binding.setPosition (travelAt ((float) e.x));
    update();
}

void QuickSlider::mouseUp (const juce::MouseEvent& e)
{
    ValueControl::mouseUp (e);
    if (! sliding || ! owner.owns (e))
        return;
    endSlide();
    update();
}

void QuickSlider::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    if (! sliding)
        ValueControl::mouseWheelMove (e, wheel);
}

void QuickSlider::paint (juce::Graphics& g)
{
    const auto& t = theme::current();
    auto top = getLocalBounds().toFloat().removeFromTop (14.0f);

    g.setFont (fonts->sans (type::label));
    g.setColour (hovering ? t.text : t.secondary);
    g.drawText (label, top, juce::Justification::centredLeft, false);
    g.setFont (fonts->mono (type::label));
    g.setColour (isDimmed() ? t.secondary : t.text);
    g.drawText (binding.text(), top, juce::Justification::centredRight, false);

    const auto track = trackArea();
    const auto p = binding.position();
    g.setColour (t.line);
    g.fillRoundedRectangle (track, 2.0f);
    g.setColour (isDimmed() ? t.faint : t.accentText);
    g.fillRoundedRectangle (track.withWidth (track.getWidth() * p), 2.0f);

    const auto thumb = juce::Rectangle<float> (14.0f, 14.0f).withCentre ({ track.getX() + track.getWidth() * p, track.getCentreY() });
    g.setColour (t.raised);
    g.fillEllipse (thumb);
    g.setColour (isDimmed() ? t.faint : (sliding ? t.focus : t.accentText));
    g.drawEllipse (thumb.reduced (0.75f), 1.5f);

    if (hasKeyboardFocus (false))
        draw::focusRing (g, *this, thumb.expanded (3.0f), 9.0f);
}

//==============================================================================
LevelMeter::LevelMeter()
{
    setHelp (helpFor ("quickInput"));
    setTitle ("Input level");
}

void LevelMeter::setLevel (float db, std::optional<float> thresholdDb)
{
    // Half a dB is under a pixel on the widest meter: no repaint for less.
    db = std::round (juce::jlimit (-90.0f, 0.0f, db) * 2.0f) / 2.0f;
    if (juce::approximatelyEqual (db, level) && thresholdDb == threshold)
        return;
    level = db;
    threshold = thresholdDb;
    repaint();
}

void LevelMeter::paint (juce::Graphics& g)
{
    const auto& t = theme::current();
    auto area = getLocalBounds().toFloat();
    auto top = area.removeFromTop (14.0f);

    g.setFont (fonts->sans (type::label));
    g.setColour (hovering ? t.text : t.secondary);
    g.drawText ("Input", top, juce::Justification::centredLeft, false);
    g.setFont (fonts->mono (type::label));
    g.setColour (t.text);
    g.drawText (level <= -89.5f ? juce::String::fromUTF8 ("\xe2\x88\x92\xe2\x88\x9e dB") : withMinus (juce::String (level, 1) + " dB"),
                top, juce::Justification::centredRight, false);

    // Level on a dB scale from −60: the threshold's whole range a take would start at stays readable.
    const auto bar = area.withSizeKeepingCentre (area.getWidth(), 8.0f);
    const auto at = [&] (float db) { return bar.getX() + bar.getWidth() * juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f); };
    g.setColour (t.track);
    g.fillRect (bar);
    g.setColour (t.meterRms);
    g.fillRect (bar.withRight (at (level)));
    if (threshold.has_value())
    {
        g.setColour (t.accentText);
        g.fillRect (juce::Rectangle<float> (2.0f, bar.getHeight() + 6.0f).withCentre ({ at (*threshold), bar.getCentreY() }));
    }
}

//==============================================================================
DragOutButton::DragOutButton (const juce::String& t) : HelpedButton (t), text (t)
{
    setTitle (t);
    setMouseCursor (juce::MouseCursor::DraggingHandCursor);
}

float DragOutButton::idealWidth() const
{
    return std::ceil (textWidth (fonts->sans (type::button), text)) + 52.0f;
}

void DragOutButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    const auto& t = theme::current();
    const auto area = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (draw::buttonFill (t, false, down));
    g.fillRoundedRectangle (area, draw::buttonCorner);
    g.setColour (highlighted ? t.zeroLine : t.line);
    g.drawRoundedRectangle (area, draw::buttonCorner, 1.0f);

    // Three notes stepping down: the pattern the drag carries.
    auto content = area.reduced (12.0f, 0.0f);
    const auto mark = content.removeFromLeft (14.0f).withSizeKeepingCentre (14.0f, 10.0f);
    g.setColour (isEnabled() ? t.accentText : t.faint);
    g.fillRoundedRectangle ({ mark.getX(), mark.getY(), 3.0f, 2.0f }, 0.5f);
    g.fillRoundedRectangle ({ mark.getX() + 4.0f, mark.getY() + 4.0f, 4.0f, 2.0f }, 0.5f);
    g.fillRoundedRectangle ({ mark.getX() + 9.0f, mark.getY() + 8.0f, 3.0f, 2.0f }, 0.5f);
    content.removeFromLeft (6.0f);

    g.setColour (isEnabled() ? t.text : t.faint);
    g.setFont (fonts->sans (type::button));
    g.drawText (text, content, juce::Justification::centredLeft, false);

    if (hasKeyboardFocus (false))
        draw::focusRing (g, *this, area, draw::buttonCorner);
}

void DragOutButton::mouseDrag (const juce::MouseEvent& e)
{
    HelpedButton::mouseDrag (e);
    if (e.mods.isPopupMenu() || dragStarted || e.getDistanceFromDragStart() < 4 || makeFile == nullptr)
        return;

    dragStarted = true;
    const auto file = makeFile();
    if (file == juce::File() || ! file.existsAsFile())
        return;

    dragged = file;
    juce::Component::SafePointer<DragOutButton> safe (this);
    juce::DragAndDropContainer::performExternalDragDropOfFiles ({ file.getFullPathName() }, false, this, [safe]
    {
        if (safe != nullptr)
            safe->dragStarted = false;
    });
}

//==============================================================================
CheckButton::CheckButton (const juce::String& t) : HelpedButton (t), text (t)
{
    setTitle (t);
    setClickingTogglesState (false);
    setToggleable (true);
}

float CheckButton::idealWidth() const
{
    return std::ceil (textWidth (fonts->sans (type::control), text)) + 22.0f;
}

void CheckButton::paintButton (juce::Graphics& g, bool highlighted, bool)
{
    const auto& t = theme::current();
    auto area = getLocalBounds().toFloat();
    const auto box = area.removeFromLeft (14.0f).withSizeKeepingCentre (12.0f, 12.0f);
    const auto on = getToggleState();

    if (on)
    {
        juce::Path tick;
        tick.startNewSubPath (box.getX() + 2.5f, box.getY() + 6.2f);
        tick.lineTo (box.getX() + 4.7f, box.getY() + 8.4f);
        tick.lineTo (box.getX() + 9.5f, box.getY() + 3.4f);
        g.setColour (t.accentText);
        g.strokePath (tick, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    else
    {
        g.setColour (highlighted ? t.zeroLine : t.line);
        g.drawRoundedRectangle (box.reduced (1.0f), 2.5f, 1.0f);
    }

    area.removeFromLeft (6.0f);
    g.setColour (on || highlighted ? t.text : t.secondary);
    g.setFont (fonts->sans (type::control));
    g.drawText (text, area, juce::Justification::centredLeft, false);

    if (hasKeyboardFocus (false))
        draw::focusRing (g, *this, getLocalBounds().toFloat(), 4.0f);
}

} // namespace agate::ui::quick
