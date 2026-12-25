#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

/**
    The editor at `scale` with a menu drawn open under `target`, by the editor's look's own menu drawing (a real pop-up
    window does not stay open on a headless display without a window manager).
*/
inline juce::Image snapshotWithMenu (juce::Component& editor, juce::Component& target, const juce::PopupMenu& menu, float scale)
{
    auto image = editor.createComponentSnapshot (editor.getLocalBounds(), true, scale);
    auto& look = editor.getLookAndFeel();

    struct Row
    {
        juce::PopupMenu::Item item;
        int height;
    };
    std::vector<Row> rows;
    auto width = 0, height = 0;
    for (juce::PopupMenu::MenuItemIterator it (menu); it.next();)
    {
        const auto& item = it.getItem();
        int w = 0, h = 0;
        look.getIdealPopupMenuItemSize (item.text, item.isSeparator, 0, w, h);
        rows.push_back ({ item, h });
        width = std::max (width, w);
        height += h;
    }

    const auto border = look.getPopupMenuBorderSize();
    const auto anchor = editor.getLocalArea (&target, target.getLocalBounds());
    const auto menuArea = juce::Rectangle<int> (anchor.getX(), anchor.getBottom() + 2, std::max (width + 2 * border, anchor.getWidth()), height + 2 * border)
                              .constrainedWithin (editor.getLocalBounds());

    juce::Graphics g (image);
    g.addTransform (juce::AffineTransform::scale (scale));
    g.setOrigin (menuArea.getPosition());
    g.reduceClipRegion (menuArea.withZeroOrigin());
    look.drawPopupMenuBackground (g, menuArea.getWidth(), menuArea.getHeight());

    auto y = border;
    for (const auto& row : rows)
    {
        const auto area = juce::Rectangle<int> (border, y, menuArea.getWidth() - 2 * border, row.height);
        if (row.item.isSectionHeader)
            look.drawPopupMenuSectionHeader (g, area, row.item.text);
        else
            look.drawPopupMenuItem (g, area, row.item.isSeparator, row.item.isEnabled, false, row.item.isTicked, false, row.item.text, {}, nullptr, nullptr);
        y += row.height;
    }
    return image;
}

/** Moves the real pointer to the screen's bottom right corner, off a window at the top left (xvfb starts it in the
    middle of the screen, over the editor, where it would hover a control and steal the help card). */
inline void parkPointer (const juce::Component& window)
{
    const auto screen = juce::Desktop::getInstance().getDisplays().getTotalBounds (true);
    const auto corner = screen.getBottomRight() - juce::Point<int> (1, 1);
    juce::Desktop::getInstance().getMainMouseSource().setScreenPosition (corner.toFloat());
    if (window.getBounds().contains (corner))
        std::printf ("warning: the screen (%d x %d) is too small to park the pointer off a %d x %d window\n", screen.getWidth(),
                     screen.getHeight(), window.getWidth(), window.getHeight());
}

inline void writePng (const juce::Image& image, const juce::File& file)
{
    file.deleteFile();
    juce::FileOutputStream out (file);
    if (out.openedOk())
    {
        juce::PNGImageFormat().writeImageToStream (image, out);
        std::printf ("wrote %s (%dx%d)\n", file.getFullPathName().toRawUTF8(), image.getWidth(), image.getHeight());
    }
}
