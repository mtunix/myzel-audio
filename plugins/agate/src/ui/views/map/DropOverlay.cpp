#include "ui/views/map/DropOverlay.h"

#include "formats/Import.h"
#include "ui/Help.h"
#include "ui/Theme.h"

namespace agate::ui
{

namespace
{
    // The mock's icons (docs/mocks/source/Drop.dc.html), drawn on a 30 × 24 grid.
    constexpr const char* iconPaths[] {
        "M2 20h5v-4h5v-4h5V8h5V4h6",
        "M2 12h3l2-7 3 14 3-10 2 6 2-3h3 M22 6l2.5 2.5L29 3",
        "M3 4h24M3 10h24M3 16h24M3 22h24 M15 1v22",
        "M2 12h2l2-8 2 16 2-10 2 4 2-2h2l2-6 2 12 2-8 2 4h2 M9 1v22 M19 1v22",
        "M4 20a3 2.2 0 1 0 6 0a3 2.2 0 1 0 -6 0 M10 20V4 M18 16a3 2.2 0 1 0 6 0a3 2.2 0 1 0 -6 0 M24 16V2 M10 4l14-2",
    };

    constexpr const char* descriptions[] {
        "One key per file from C1. Loops from the file headers.",
        "Finds each file's pitch, layers by loudness, loops what sustains, crops silence.",
        "Every file on one key, split into layers by loudness.",
        "One file cut at its transients, one slice per key.",
        "One long file split at its notes, each on its own pitch.",
    };

    bool isAudioName (const juce::String& path)
    {
        static const juce::StringArray audio { ".wav", ".wave", ".bwf", ".aif", ".aiff", ".aifc", ".flac", ".ogg", ".oga", ".mp3", ".w64", ".caf" };
        return audio.contains (juce::File (path).getFileExtension().toLowerCase());
    }

    juce::String countOf (int n, const char* one, const char* more)
    {
        return juce::String (n) + " " + (n == 1 ? one : more);
    }

    using myzel::workbench::textWidth;
}

DropOverlay::DropOverlay()
{
    setInterceptsMouseClicks (false, false);
    setOpaque (false);
    setAccessible (false);
    for (size_t i = 0; i < icons.size(); ++i)
        icons[i] = juce::Drawable::parseSVGPath (iconPaths[i]);
}

int DropOverlay::indexOf (build::DropTarget t) noexcept
{
    for (size_t i = 0; i < targets.size(); ++i)
        if (targets[i] == t)
            return (int) i;
    return 0;
}

juce::String DropOverlay::nameOf (build::DropTarget t)
{
    switch (t)
    {
        case build::DropTarget::chromatic:     return "Chromatic";
        case build::DropTarget::optimized:     return "Optimized";
        case build::DropTarget::velocityStack: return "Velocity stack";
        case build::DropTarget::slice:         return "Slice";
        case build::DropTarget::zonePerNote:   return "Zone per note";
    }
    return {};
}

juce::String DropOverlay::helpIdOf (build::DropTarget t)
{
    switch (t)
    {
        case build::DropTarget::chromatic:     return "mapDropChromatic";
        case build::DropTarget::optimized:     return "mapDropOptimized";
        case build::DropTarget::velocityStack: return "mapDropVelocityStack";
        case build::DropTarget::slice:         return "mapDropSlice";
        case build::DropTarget::zonePerNote:   return "mapDropZonePerNote";
    }
    return {};
}

juce::String DropOverlay::pattern (const juce::StringArray& list)
{
    if (list.isEmpty())
        return {};
    if (list.size() == 1)
        return juce::File (list[0]).getFileName();

    // The names' common start and end around a star: "felt_mf_*.flac".
    auto head = juce::File (list[0]).getFileName();
    auto tail = head;
    auto shortest = head.length();
    for (const auto& p : list)
    {
        const auto name = juce::File (p).getFileName();
        int n = 0;
        while (n < head.length() && n < name.length() && head[n] == name[n])
            ++n;
        head = head.substring (0, n);
        int m = 0;
        while (m < tail.length() && m < name.length() && tail[tail.length() - 1 - m] == name[name.length() - 1 - m])
            ++m;
        tail = tail.substring (tail.length() - m);
        shortest = std::min (shortest, name.length());
    }
    // The start and end must not share letters of the shortest name ("aa.wav", "aaa.wav").
    tail = tail.substring (std::max (0, head.length() + tail.length() - shortest));
    return head + "*" + tail;
}

void DropOverlay::begin (const juce::StringArray& list, bool intoEmpty)
{
    paths = list;
    intoEmptyInstrument = intoEmpty;
    openOnly = paths.size() == 1 && formats::instrumentFormatOfName (juce::File (paths[0]).getFileName()).has_value();
    const auto folders = (int) std::count_if (paths.begin(), paths.end(), [] (const auto& p) { return juce::File (p).isDirectory(); });
    load = folders == 0 ? countOf (paths.size(), "file", "files")
         : folders == paths.size() ? countOf (folders, "folder", "folders") : countOf (paths.size(), "item", "items");
    counted = folders == 0;
    many = paths.size() != 1 || ! isAudioName (paths[0]);
    hot.reset();
    active = true;
    setVisible (true);
    repaint();
}

void DropOverlay::end()
{
    active = false;
    hot.reset();
    paths.clear();
    setVisible (false);
}

bool DropOverlay::enabled (build::DropTarget t) const noexcept
{
    if (openOnly)
        return false;
    return ! (many && (t == build::DropTarget::slice || t == build::DropTarget::zonePerNote));
}

std::optional<build::DropTarget> DropOverlay::targetAt (juce::Point<float> p) const
{
    if (! active || openOnly)
        return std::nullopt;
    for (size_t i = 0; i < targets.size(); ++i)
        if (cards[i].contains (p) && enabled (targets[i]))
            return targets[i];
    return std::nullopt;
}

juce::Rectangle<int> DropOverlay::pillArea() const
{
    const auto w = textWidth (fonts->monoMedium (type::control), load) + 20.0f;
    auto r = juce::Rectangle<float> (pointer.x + 10.0f, pointer.y + 16.0f, w, 24.0f);
    // Over a card the pill drops under the card's caption ("release to map") where it would hide it, onto the card's
    // foot: the one place there that holds no text.
    if (const auto over = targetAt (pointer))
        if (const auto caption = cardOf (*over).reduced (14.0f).removeFromBottom (16.0f); r.intersects (caption))
            r.setY (caption.getBottom() + 4.0f);
    r = r.constrainedWithin (getLocalBounds().toFloat().reduced (4.0f));
    return r.getSmallestIntegerContainer().expanded (1);
}

void DropOverlay::pointerAt (juce::Point<float> p)
{
    if (! active || p == pointer)
        return;

    const auto oldPill = pillArea();
    pointer = p;
    repaint (oldPill);
    repaint (pillArea());

    const auto next = targetAt (p);
    if (next != hot)
    {
        if (hot.has_value())
            repaint (cardOf (*hot).getSmallestIntegerContainer().expanded (2));
        hot = next;
        if (hot.has_value())
            repaint (cardOf (*hot).getSmallestIntegerContainer().expanded (2));
    }
}

void DropOverlay::resized()
{
    const auto bounds = getLocalBounds().toFloat();
    const auto pad = bounds.getWidth() >= 760.0f ? 36.0f : 20.0f;
    const auto gap = 12.0f;
    const auto cardWidth = juce::jlimit (96.0f, 160.0f, (bounds.getWidth() - 2.0f * pad - 4.0f * gap) / 5.0f);

    titleArea = { pad, bounds.getHeight() >= 360.0f ? 34.0f : 16.0f, bounds.getWidth() - 2.0f * pad, 38.0f };
    const auto cardTop = titleArea.getBottom() + (bounds.getHeight() >= 360.0f ? 24.0f : 12.0f);
    const auto cardHeight = juce::jlimit (120.0f, 182.0f, bounds.getHeight() - cardTop - 90.0f);
    for (size_t i = 0; i < cards.size(); ++i)
        cards[i] = { pad + (float) i * (cardWidth + gap), cardTop, cardWidth, cardHeight };

    // The two orders side by side need about 700 px; narrower, the layers' order takes a second row.
    const auto optionsWidth = bounds.getWidth() - 2.0f * pad;
    optionsArea = { pad, cardTop + cardHeight + 20.0f, optionsWidth, optionsWidth >= 720.0f ? 24.0f : 56.0f };
    noteArea = { pad, optionsArea.getBottom() + 16.0f, bounds.getWidth() - 2.0f * pad, 16.0f };
}

void DropOverlay::paintCard (juce::Graphics& g, int i)
{
    const auto& t = theme::current();
    const auto target = targets[(size_t) i];
    const auto isHot = hot == target;
    const auto isOn = enabled (target);
    const auto area = cards[(size_t) i];

    if (! isOn)
        g.beginTransparencyLayer (0.45f);

    g.setColour (isHot ? t.selectedTint : t.raised);
    g.fillRoundedRectangle (area, 8.0f);
    g.setColour (isHot ? t.accentText : t.line);
    g.drawRoundedRectangle (area.reduced (isHot ? 1.0f : 0.5f), 8.0f, isHot ? 2.0f : 1.0f);

    auto inner = area.reduced (14.0f);
    const auto iconArea = inner.removeFromTop (24.0f).withWidth (30.0f);
    auto icon = icons[(size_t) i];
    icon.applyTransform (juce::AffineTransform::translation (iconArea.getX(), iconArea.getY()));
    g.setColour (isHot ? t.accentText : t.secondary);
    g.strokePath (icon, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    inner.removeFromTop (12.0f);
    g.setColour (t.text);
    g.setFont (fonts->sansSemiBold (13.0f));
    g.drawText (nameOf (target), inner.removeFromTop (18.0f), juce::Justification::centredLeft, true);
    inner.removeFromTop (6.0f);

    const auto n = paths.size();
    const auto narrow = inner.getWidth() < 120.0f;
    juce::String meta;
    if (isHot)
        meta = "release to map";
    else if (! isOn)
        meta = "one file only";
    else
        switch (target)
        {
            case build::DropTarget::chromatic:     meta = ! counted ? juce::String ("a key per file") : countOf (n, "key", "keys"); break;
            case build::DropTarget::optimized:     meta = ! counted ? juce::String ("each file analysed") : (narrow ? juce::String (n) : countOf (n, "file", "files")) + " analysed"; break;
            case build::DropTarget::velocityStack: meta = (narrow ? juce::String() : juce::String ("1 key, ")) + (! counted ? juce::String ("a layer per file") : countOf (n, "layer", "layers")); break;
            case build::DropTarget::slice:         meta = "one slice per key"; break;
            case build::DropTarget::zonePerNote:   meta = "a zone per note"; break;
        }

    const auto metaArea = inner.removeFromBottom (16.0f);
    g.setColour (t.secondary);
    g.setFont (fonts->sans (type::button));
    const auto lines = std::max (1, (int) (inner.getHeight() / 16.0f));
    g.drawFittedText (descriptions[i], inner.toNearestInt(), juce::Justification::topLeft, lines, 1.0f);

    g.setColour (isHot ? t.accentText : t.secondary);
    g.setFont (fonts->mono (type::label));
    g.drawText (meta, metaArea, juce::Justification::centredLeft, true);

    if (! isOn)
        g.endTransparencyLayer();
}

void DropOverlay::paint (juce::Graphics& g)
{
    if (! active)
        return;

    const auto& t = theme::current();
    g.setColour (t.canvas.withAlpha (0.88f));
    g.fillAll();

    auto title = titleArea;
    g.setColour (t.text);
    g.setFont (fonts->sansSemiBold (16.0f));
    const auto name = pattern (paths);
    if (openOnly)
        g.drawText ("Open " + juce::File (paths[0]).getFileNameWithoutExtension(), title.removeFromTop (22.0f), juce::Justification::centredLeft, true);
    else
        g.drawText ("Drop " + load, title.removeFromTop (22.0f), juce::Justification::centredLeft, true);

    g.setColour (t.secondary);
    g.setFont (fonts->mono (type::control));
    const auto into = openOnly ? juce::String ("replaces the instrument: release anywhere to open it")
                    : intoEmptyInstrument ? juce::String ("into the empty instrument") : juce::String ("into a new group");
    g.drawText (name + juce::String::fromUTF8 (" \xc2\xb7 ") + into, title.removeFromTop (16.0f), juce::Justification::centredLeft, true);

    if (! openOnly)
    {
        for (int i = 0; i < numTargets; ++i)
            paintCard (g, i);

        // The order the analysis takes (analysis::Options, its defaults): what Optimized reads first.
        if (optionsArea.getBottom() <= (float) getHeight())
        {
            auto row = optionsArea.withHeight (24.0f);
            const auto font = fonts->sans (type::button);
            g.setFont (font);
            const auto label = [&] (const juce::String& text, juce::Colour c)
            {
                g.setColour (c);
                const auto w = textWidth (font, text);
                g.drawText (text, row.removeFromLeft (w + 8.0f), juce::Justification::centredLeft, false);
            };
            const auto pill = [&] (const juce::String& text)
            {
                const auto w = textWidth (font, text) + 20.0f;
                const auto r = row.removeFromLeft (w);
                g.setColour (t.raised);
                g.fillRoundedRectangle (r, 12.0f);
                g.setColour (t.line);
                g.drawRoundedRectangle (r.reduced (0.5f), 12.0f, 1.0f);
                g.setColour (t.text);
                g.drawText (text, r, juce::Justification::centred, false);
                row.removeFromLeft (8.0f);
            };
            const auto chain = [&] (std::initializer_list<const char*> items)
            {
                auto first = true;
                for (const auto* item : items)
                {
                    if (! first)
                        label (juce::String::fromUTF8 ("\xe2\x80\xba"), t.secondary);
                    pill (item);
                    first = false;
                }
            };
            label ("Root key from", t.secondary);
            chain ({ "File header", "File name", "Analysis" });
            row.removeFromLeft (14.0f);
            if (optionsArea.getHeight() > 24.0f)
                row = optionsArea.withTrimmedTop (32.0f).withHeight (24.0f);
            label ("Layers by", t.secondary);
            chain ({ "File header", "File name", "Loudness" });
        }

        if (noteArea.getBottom() <= (float) getHeight())
        {
            g.setColour (t.secondary);
            g.setFont (fonts->sans (type::button));
            g.drawText ("The originals are never changed: crops, loops and levels are the zones' own settings.", noteArea,
                        juce::Justification::centredLeft, true);
        }
    }

    // The files under the pointer, in the accent: what is being placed.
    if (getLocalBounds().contains (pointer.toInt()))
    {
        const auto pill = pillArea().toFloat().reduced (1.0f);
        chips.draw (g, pill, load, t.accentFill, t.onAccent, fonts->monoMedium (type::control), 12.0f);
    }
}

//==============================================================================
DropProgress::DropProgress()
{
    setOpaque (false);
    setVisible (false);
    setTitle ("Drop progress");
    cancel.setHelp (helpFor ("mapDropCancel"));
    cancel.onClick = [this]
    {
        if (op != nullptr)
            op->cancel();
    };
    addAndMakeVisible (cancel);
}

void DropProgress::follow (std::shared_ptr<build::Operation> operation)
{
    op = std::move (operation);
    name = op != nullptr ? op->name() : juce::String();
    shownPixels = -1;
    update();
}

void DropProgress::update()
{
    const auto running = op != nullptr && ! op->finished();
    if (running != isVisible())
        setVisible (running);
    if (! running)
        return;

    const auto px = juce::roundToInt (bar.getWidth() * juce::jlimit (0.0f, 1.0f, op->progress()));
    if (px != shownPixels)
    {
        shownPixels = px;
        repaint (bar.getSmallestIntegerContainer().expanded (1));
    }
}

void DropProgress::resized()
{
    auto r = getLocalBounds().reduced (10, 6);
    cancel.setBounds (r.removeFromRight (juce::roundToInt (cancel.idealWidth())).withSizeKeepingCentre (juce::roundToInt (cancel.idealWidth()), 22));
    r.removeFromRight (10);
    bar = r.removeFromBottom (4).toFloat();
}

void DropProgress::paint (juce::Graphics& g)
{
    const auto& t = theme::current();
    const auto area = getLocalBounds().toFloat();
    g.setColour (t.raised);
    g.fillRoundedRectangle (area, 6.0f);
    g.setColour (t.line);
    g.drawRoundedRectangle (area.reduced (0.5f), 6.0f, 1.0f);

    auto text = juce::Rectangle<float> (bar.getX(), area.getY() + 5.0f, bar.getWidth(), 16.0f);
    g.setColour (t.text);
    g.setFont (fonts->sans (type::control));
    g.drawText (name, text, juce::Justification::centredLeft, true);

    g.setColour (t.track);
    g.fillRoundedRectangle (bar, 2.0f);
    if (shownPixels > 0)
    {
        g.setColour (t.accentText);
        g.fillRoundedRectangle (bar.withWidth ((float) shownPixels), 2.0f);
    }
}

} // namespace agate::ui
