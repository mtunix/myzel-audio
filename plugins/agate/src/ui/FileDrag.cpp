#include "ui/FileDrag.h"

#include "ui/Theme.h"

namespace agate::ui::filedrag
{

juce::var describe (const juce::StringArray& paths)
{
    juce::Array<juce::var> list;
    for (const auto& p : paths)
        list.add (p);
    return list;
}

juce::StringArray filesIn (const juce::var& description)
{
    juce::StringArray paths;
    const auto add = [&paths] (const juce::String& s)
    {
        const auto p = s.trim();
        if (p.isNotEmpty() && juce::File::isAbsolutePath (p))
            paths.add (p);
    };
    if (const auto* list = description.getArray())
        for (const auto& item : *list)
            add (item.toString());
    else if (description.isString())
        for (const auto& line : juce::StringArray::fromLines (description.toString()))
            add (line);
    return paths;
}

juce::ScaledImage image (const juce::StringArray& paths, float scale)
{
    juce::SharedResourcePointer<Fonts> fonts;
    const auto& t = theme::current();
    const auto font = fonts->monoMedium (type::control);
    const auto text = paths.size() == 1 ? juce::File (paths[0]).getFileName() : juce::String (paths.size()) + " files";

    const auto w = std::min (320.0f, textWidth (font, text) + 20.0f), h = 22.0f;
    juce::Image picture (juce::Image::ARGB, juce::roundToInt (w * scale), juce::roundToInt (h * scale), true);
    {
        juce::Graphics g (picture);
        g.addTransform (juce::AffineTransform::scale (scale));
        const juce::Rectangle<float> pill { 0.0f, 0.0f, w, h };
        g.setColour (t.accentFill);
        g.fillRoundedRectangle (pill.reduced (0.5f), h * 0.5f);
        g.setColour (t.onAccent);
        g.setFont (font);
        g.drawFittedText (text, pill.reduced (10.0f, 0.0f).toNearestInt(), juce::Justification::centred, 1, 1.0f);
    }
    return { picture, scale };
}

} // namespace agate::ui::filedrag
