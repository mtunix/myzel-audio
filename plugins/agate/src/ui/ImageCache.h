#pragma once

#include "common/ui/workbench/DrawCache.h"

#include <functional>

namespace agate::ui
{

/**
    One opaque image of a part's static drawing (common/DESIGN.md, Workbench, Rendering), rendered again only when its
    key changes: the key names everything the picture depends on (size, scale, theme, data). The render paints every pixel.
*/
class ImageCache
{
public:
    void draw (juce::Graphics& g, const juce::String& key, juce::Rectangle<int> area, float scale,
               const std::function<void (juce::Graphics&)>& render)
    {
        if (key != cachedKey || ! image.isValid())
        {
            image = myzel::workbench::opaque::make (juce::roundToInt ((float) area.getWidth() * scale),
                                                    juce::roundToInt ((float) area.getHeight() * scale), scale);
            juce::Graphics ig (image);
            ig.addTransform (juce::AffineTransform::scale (scale));
            render (ig);
            cachedKey = key;
            ++renders;
        }
        myzel::workbench::opaque::draw (g, image, area.getX(), area.getY(), scale);
    }

    void invalidate() noexcept { cachedKey = {}; }

    /** How often the picture was rendered: the self-test's check that a frame does not. */
    int renderCount() const noexcept { return renders; }

private:
    juce::Image image;
    juce::String cachedKey;
    int renders = 0;
};

} // namespace agate::ui
