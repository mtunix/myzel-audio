#include "common/ui/Theme.h"

#include <MyzelAssets.h>

namespace myzel::ui
{

Fonts::Fonts()
    : medium   (juce::Typeface::createSystemTypefaceFor (MyzelAssets::InterMedium_otf,
                                                         (size_t) MyzelAssets::InterMedium_otfSize)),
      semiBold (juce::Typeface::createSystemTypefaceFor (MyzelAssets::InterSemiBold_otf,
                                                         (size_t) MyzelAssets::InterSemiBold_otfSize)),
      black    (juce::Typeface::createSystemTypefaceFor (MyzelAssets::InterDisplayBlack_otf,
                                                         (size_t) MyzelAssets::InterDisplayBlack_otfSize)),
      monoRegular (juce::Typeface::createSystemTypefaceFor (MyzelAssets::JetBrainsMonoRegular_ttf,
                                                            (size_t) MyzelAssets::JetBrainsMonoRegular_ttfSize))
{
}

juce::Font Fonts::legend (float height) const
{
    return juce::Font (juce::FontOptions (semiBold).withHeight (height));
}

juce::Font Fonts::label (float height) const
{
    return juce::Font (juce::FontOptions (medium).withHeight (height));
}

juce::Font Fonts::display (float height) const
{
    return juce::Font (juce::FontOptions (black).withHeight (height));
}

juce::Font Fonts::mono (float height) const
{
    return juce::Font (juce::FontOptions (monoRegular).withHeight (height));
}

} // namespace myzel::ui
