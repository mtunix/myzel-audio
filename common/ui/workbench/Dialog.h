#pragma once

#include "common/ui/FocusReturn.h"
#include "common/ui/workbench/Theme.h"

namespace myzel::workbench
{

/**
    A small card inside the editor (save, rename, delete, help): no extra OS window, so it behaves the
    same in every host. In the workbench style, both themes; Return confirms, Escape cancels.
*/
class Dialog final : public juce::Component
{
public:
    struct Options
    {
        juce::String title, message;
        bool withTextField = false;
        juce::String initialText;
        juce::String confirmLabel = "OK";
        bool withCancel = true;

        /** A link at the left of the buttons (Help's "Manual ↗"); none without a label. Closes the dialog first. */
        juce::String linkLabel;
        std::function<void()> onLink;

        /** Return an error message to keep the dialog open, or an empty string to close it. */
        std::function<juce::String (const juce::String& text)> onConfirm;
    };

    Dialog();
    ~Dialog() override;

    void open (Options);
    void close();
    bool isOpen() const noexcept { return isVisible(); }

    /** Types into the field (if any) and confirms, as Return would (the self-test). */
    void confirmForTest (const juce::String& text);

    juce::Button& getLink() noexcept;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    void confirm();
    juce::Rectangle<float> card() const;
    juce::TextLayout messageLayout (float width) const;

    juce::SharedResourcePointer<Fonts> fonts;
    Options options;
    juce::String error;
    int generation = 0;     // bumped by open(): a confirm that opened another dialog leaves it open
    juce::TextEditor field;
    ui::FocusReturn focus;
    class Link;
    std::unique_ptr<juce::Button> okButton, cancelButton;
    std::unique_ptr<Link> linkButton;
};

} // namespace myzel::workbench
