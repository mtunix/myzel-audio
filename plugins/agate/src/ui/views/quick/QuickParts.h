#pragma once

#include "common/ui/PressOwner.h"
#include "common/ui/workbench/Widgets.h"
#include "ui/EditorModel.h"
#include "ui/Help.h"

#include <functional>
#include <optional>

namespace agate::ui::quick
{

/** "C1", "F#3": a key's name with middle C (60) as C3, as the keyboard strip names it. */
juce::String keyName (int key);

/** A key typed as a name ("F#1", "Db2") or a number (36); none when it reads as neither. */
std::optional<int> parseKey (const juce::String&);

/**
    A value of the Quick sound as a field's or a slider's (src/ui/DESIGN.md, Quick): read from the instrument, written
    into a copy of it as one undo step (EditorModel::edit), a drag or a burst of steps as one gesture. `set` returns
    false to refuse a value (nothing changes; it may say why in the status line).
*/
class QuickBinding final : public myzel::workbench::ValueBinding
{
public:
    struct Spec
    {
        juce::String helpId, editName;
        juce::NormalisableRange<float> range;
        float defaultValue = 0.0f;
        float stepSize = 0.025f;
        std::function<std::optional<float> (const EditorModel&)> get;     // none: nothing to edit now (the control dims)
        std::function<bool (EditorModel&, engine::Instrument&, float)> set;
        std::function<juce::String (float)> format;
        std::function<std::optional<float> (const juce::String&)> parse;  // none: the number typed, "ms" as thousandths
    };

    QuickBinding (EditorModel&, Spec);

    bool available() const { return spec.get (model).has_value(); }
    float value() const;

    myzel::workbench::HelpText help() const override { return helpFor (spec.helpId); }
    float position() const override;
    float defaultPosition() const override { return spec.range.convertTo0to1 (spec.defaultValue); }
    void begin() override;
    void setPosition (float travel) override;
    void end() override;
    juce::String text() const override { return spec.format (value()); }
    void setFromText (const juce::String&) override;
    float step() const override { return spec.stepSize; }
    float stepFrom (float position, float travel) const override;
    juce::StringArray parameterIds() const override { return {}; }

private:
    void write (float v);

    EditorModel& model;
    Spec spec;
};

/**
    A value that is committed once, when the hand lets go (Sensitivity starts a slicing job): a drag or a burst of
    steps shows the value as it goes and `commit`s it at the end, one operation and one undo step.
*/
class DeferredBinding final : public myzel::workbench::ValueBinding
{
public:
    struct Spec
    {
        juce::String helpId;
        juce::NormalisableRange<float> range;
        float defaultValue = 0.5f;
        float stepSize = 0.05f;
        std::function<float()> get;
        std::function<void (float)> commit;
        std::function<juce::String (float)> format;
    };

    explicit DeferredBinding (Spec);

    bool isHeld() const noexcept { return held; }

    myzel::workbench::HelpText help() const override { return helpFor (spec.helpId); }
    float position() const override { return spec.range.convertTo0to1 (shown()); }
    float defaultPosition() const override { return spec.range.convertTo0to1 (spec.defaultValue); }
    void begin() override;
    void setPosition (float travel) override;
    void end() override;
    juce::String text() const override { return spec.format (shown()); }
    void setFromText (const juce::String&) override;
    float step() const override { return spec.stepSize; }
    float stepFrom (float position, float travel) const override;
    juce::StringArray parameterIds() const override { return {}; }

private:
    float shown() const { return held ? pending : spec.get(); }

    Spec spec;
    bool held = false;
    float pending = 0.0f, startValue = 0.0f;
};

/** A horizontal slider with its label and read-out over the track (Sensitivity, Threshold): a click or drag sets the value where the pointer is. */
class QuickSlider final : public myzel::workbench::ValueControl
{
public:
    QuickSlider (myzel::workbench::ValueBinding&, const juce::String& label);
    ~QuickSlider() override;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    juce::Rectangle<float> trackArea() const;

private:
    juce::Rectangle<int> entryArea() const override;
    bool doubleClickResets() const override { return true; }
    float travelAt (float x) const;
    void endSlide();

    juce::String label;
    bool sliding = false;
    myzel::ui::PressOwner owner;        // of the slide: the kit's own press stays private
};

/** The Record input's level (dBFS) and the threshold that starts a take, as a bar. */
class LevelMeter final : public myzel::workbench::Control
{
public:
    LevelMeter();

    /** Peak in dBFS (−90 … 0) and the threshold (none when the take starts at once); repaints only on a change. */
    void setLevel (float db, std::optional<float> thresholdDb);
    float shownLevel() const noexcept { return level; }

    void paint (juce::Graphics&) override;

private:
    float level = -90.0f;
    std::optional<float> threshold;
};

/** A bordered button with a small mark and a word, that starts a drag of a file out of the editor (Drag MIDI). */
class DragOutButton final : public myzel::workbench::HelpedButton
{
public:
    explicit DragOutButton (const juce::String& text);

    /** Makes the file to drag; none: nothing to drag (said in the status line by the caller). */
    std::function<juce::File()> makeFile;

    /** The last file a drag carried (the self-test reads it). */
    const juce::File& lastFile() const noexcept { return dragged; }

    float idealWidth() const;
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
    void mouseDrag (const juce::MouseEvent&) override;

private:
    juce::String text;
    juce::File dragged;
    bool dragStarted = false;
};

/** A check mark and a word: an on/off choice that reads as a sentence (Follow tempo). */
class CheckButton final : public myzel::workbench::HelpedButton
{
public:
    explicit CheckButton (const juce::String& text);

    float idealWidth() const;
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

private:
    juce::String text;
};

} // namespace agate::ui::quick
