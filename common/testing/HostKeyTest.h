#pragma once

#include "common/testing/UiTestKit.h"

#if JUCE_LINUX
 #include <dlfcn.h>
#endif

namespace myzel::testing
{

#if JUCE_LINUX
/** A plain X11 window that holds an editor as a host's does, and real key presses through XTEST. The functions are
    loaded by hand: X11's headers clash with JUCE's names. */
class HostWindow
{
public:
    HostWindow()
    {
        if (x11 == nullptr || xtst == nullptr)
            return;

        display = call<void* (*) (const char*)> (x11, "XOpenDisplay") (nullptr);
        if (display == nullptr)
            return;

        window = call<Window (*) (void*, Window, int, int, unsigned, unsigned, unsigned, unsigned long, unsigned long)> (x11, "XCreateSimpleWindow") (
            display, call<Window (*) (void*)> (x11, "XDefaultRootWindow") (display), 0, 0, 1200, 800, 0, 0, 0);
        call<int (*) (void*, Window, long)> (x11, "XSelectInput") (display, window, keyMask);
        call<int (*) (void*, Window)> (x11, "XMapWindow") (display, window);
        sync();
    }

    ~HostWindow()
    {
        if (display != nullptr)
            call<int (*) (void*)> (x11, "XCloseDisplay") (display);
    }

    bool works() const noexcept { return display != nullptr; }
    void* handle() const noexcept { return (void*) window; }

    /** Presses and lets go of a key with the editor's window in focus; false where the focus stayed elsewhere. */
    bool type (juce::Component& editor, unsigned long keysym)
    {
        if (! press (editor, keysym))
            return false;
        release();
        return true;
    }

    /** Presses a key and holds it: the X server repeats it after 0.7 s. */
    bool press (juce::Component& editor, unsigned long keysym)
    {
        const auto target = (Window) editor.getWindowHandle();
        call<int (*) (void*, Window, int, unsigned long)> (x11, "XSetInputFocus") (display, target, 2 /* RevertToParent */, 0);
        sync();

        Window focused = 0;
        int revert = 0;
        call<int (*) (void*, Window*, int*)> (x11, "XGetInputFocus") (display, &focused, &revert);
        if (focused != target)
            return false;

        lastKey = call<unsigned char (*) (void*, unsigned long)> (x11, "XKeysymToKeycode") (display, keysym);
        fakeKey (true);
        return true;
    }

    void release() { fakeKey (false); }

    /** Clicks at a place in the window, with the keyboard focus on the window itself before. */
    void click (int x, int y)
    {
        call<int (*) (void*, Window, int, unsigned long)> (x11, "XSetInputFocus") (display, window, 2 /* RevertToParent */, 0);
        call<int (*) (void*, int, int, int, unsigned long)> (xtst, "XTestFakeMotionEvent") (display, -1, x, y, 0);
        for (const auto down : { 1, 0 })
        {
            call<int (*) (void*, unsigned, int, unsigned long)> (xtst, "XTestFakeButtonEvent") (display, 1, down, 0);
            sync();
            juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
        }
    }

    /** The events of the last key that reached the window since the last call: { presses, releases }. */
    std::pair<int, int> received()
    {
        sync();
        std::pair<int, int> count;
        Event event {};
        while (call<int (*) (void*, Window, long, Event*)> (x11, "XCheckWindowEvent") (display, window, keyMask, &event) != 0)
            if (event.key.keycode == lastKey)
                ++(event.key.type == 2 /* KeyPress */ ? count.first : count.second);
        return count;
    }

private:
    using Window = unsigned long;
    static constexpr long keyMask = 3;   // KeyPressMask | KeyReleaseMask

    union Event
    {
        struct
        {
            int type;
            unsigned long serial;
            int sendEvent;
            void* display;
            Window window, root, subwindow;
            unsigned long time;
            int x, y, xRoot, yRoot;
            unsigned state, keycode;
            int sameScreen;
        } key;
        long pad[24];
    };

    template <typename Fn>
    static Fn call (void* library, const char* name) { return reinterpret_cast<Fn> (dlsym (library, name)); }

    void fakeKey (bool down)
    {
        call<int (*) (void*, unsigned, int, unsigned long)> (xtst, "XTestFakeKeyEvent") (display, lastKey, down, 0);
        sync();
        juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
    }

    void sync() const { call<int (*) (void*, int)> (x11, "XSync") (display, 0); }

    void* x11 = dlopen ("libX11.so.6", RTLD_LAZY);
    void* xtst = dlopen ("libXtst.so.6", RTLD_LAZY);
    void* display = nullptr;
    Window window = 0;
    unsigned lastKey = 0;

    JUCE_DECLARE_NON_COPYABLE (HostWindow)
};

/** An editor in a host's window (Linux): the keys it has no use for reach the host, press and release, and those it uses
    don't (cmake/patches/juce-x11-host-keys.patch). */
inline void checkHostKeys (juce::Component& editor)
{
    std::printf ("Keys in a host's window\n");
    HostWindow host;
    if (! host.works())
    {
        std::printf ("  skipped: no X11 display with libXtst.so.6\n");
        return;
    }

    struct UsesA final : juce::Component
    {
        bool keyPressed (const juce::KeyPress& key) override
        {
            if (key == juce::KeyPress::escapeKey)
                return ++escapes == 1;   // as a dialog that goes with the first
            return key.getTextCharacter() == 'a' && ++used > 0;
        }
        int used = 0, escapes = 0;
    } part;
    part.setSize (200, 100);
    part.addToDesktop (0, host.handle());
    part.setVisible (true);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (100);

    const auto typedA = host.type (part, 'a');
    check (typedA && part.used == 1 && host.received() == std::pair (0, 0), "a key the editor uses stays with it");
    const auto typedB = host.type (part, 'b');
    check (typedB && host.received() == std::pair (1, 1), "a key it has no use for goes on to the host, press and release, once");

    constexpr auto untilRepeats = 1200;
    const auto heldEscape = host.press (part, 0xff1b);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (untilRepeats);
    host.release();
    check (heldEscape && part.escapes > 1 && host.received() == std::pair (0, 0), "a held key whose first press the editor used stays with it, repeats and all");

    const auto heldB = host.press (part, 'b');
    juce::Component overlay;
    part.addAndMakeVisible (overlay);
    overlay.enterModalState (false);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (untilRepeats);
    host.release();
    overlay.exitModalState (0);
    const auto [presses, releases] = host.received();
    check (heldB && presses > 0 && releases == 1, "a key the host has is let go there too, though a menu opened meanwhile");

    part.setWantsKeyboardFocus (true);
    part.setMouseClickGrabsKeyboardFocus (false);
    juce::Component::unfocusAllComponents();
    host.click (100, 50);
    check (part.hasKeyboardFocus (false), "after a click the editor has the keys, though it takes no focus by the click itself");
    part.removeFromDesktop();

    editor.addToDesktop (0, host.handle());
    editor.setVisible (true);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
    editor.grabKeyboardFocus();
    const auto typedSpace = host.type (editor, ' ');
    check (typedSpace && host.received() == std::pair (1, 1), "Space with no control in focus goes to the host: its transport plays");
    const auto typedDelete = host.type (editor, 0xffff);
    const auto typedBackspace = host.type (editor, 0xff08);
    check (typedDelete && typedBackspace && host.received() == std::pair (0, 0), "Delete and Backspace never reach the host, which would delete a track");

    juce::TextEditor field;
    editor.addAndMakeVisible (field);
    field.setBounds (0, 0, 60, 20);
    field.grabKeyboardFocus();
    const juce::KeyPress undo ('z', juce::ModifierKeys::commandModifier, 0);
    check (field.hasKeyboardFocus (false) && editor.getPeer()->handleKeyPress (undo), "undo in a text field with nothing to undo ends there");
    editor.removeChildComponent (&field);
    editor.removeFromDesktop();
}
#else
inline void checkHostKeys (juce::Component&) {}
#endif

} // namespace myzel::testing
