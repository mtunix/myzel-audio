#include "ui/views/wave/WavePanes.h"

#include "common/ui/workbench/Widgets.h"
#include "ui/Help.h"
#include "ui/Theme.h"
#include "ui/views/wave/WaveMarkers.h"
#include "ui/views/wave/WaveView.h"

#include <cmath>

namespace agate::ui
{

namespace
{
    constexpr float headerHeight = 22.0f, rowHeight = 21.0f, padX = 10.0f, padY = 8.0f;

    void paintCard (juce::Graphics& g, juce::Rectangle<float> r)
    {
        const auto& t = theme::current();
        g.setColour (t.panel);
        g.fillRoundedRectangle (r, 6.0f);
        g.setColour (t.lineSoft);
        g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);
    }

    juce::String errorText (float db)
    {
        return withMinus (juce::String (juce::roundToInt (db))) + " dB";
    }
}

//==============================================================================
WaveSeamPane::WaveSeamPane (WaveView& v) : view (v)
{
    setOpaque (true);
    setTitle ("Loop seam");
    setDescription (helpFor ("waveSeam").text);
}

bool WaveSeamPane::current (const WaveExcerpt* e, std::int64_t centre) const noexcept
{
    return e != nullptr && e->start == centre - half && (std::int64_t) e->mono.size() == 2 * half;
}

void WaveSeamPane::update()
{
    const auto* z = view.zone();
    const auto frames = view.fileFrames();
    const auto rate = view.fileRate();
    const auto src = view.source();

    if (z != nullptr && wave::loops (*z) && frames > 0 && rate > 0.0 && src.has_value())
    {
        // 12 ms a side; past 1.3 MHz, which only a wrong header says, no longer than that.
        half = std::clamp<std::int64_t> ((std::int64_t) std::llround (0.012 * rate), 64, 16384);
        loopStart = wave::markerFrame (*z, wave::Marker::loopStart, frames);
        loopEnd = wave::markerFrame (*z, wave::Marker::loopEnd, frames);
        crossfade = z->loop.crossfade;

        if (auto e = view.peaks().excerpt (*src, loopEnd - half, (int) (2 * half), 0))
            endSide = std::move (e);
        if (auto s = view.peaks().excerpt (*src, loopStart - half, (int) (2 * half), 1))
            startSide = std::move (s);
    }
    else
    {
        loopStart = loopEnd = -1;
        endSide.reset();
        startSide.reset();
    }

    errorDb.reset();
    if (current (endSide.get(), loopEnd) && current (startSide.get(), loopStart))
    {
        // The measure Auto-loop ranks by, over ±10 ms of the two sides (../../../dsp/analysis/NOTES.md, Auto-loop).
        const auto h = std::min<std::int64_t> (half, (std::int64_t) std::llround (0.010 * rate));
        double ab = 0.0, aa = 0.0, bb = 0.0;
        for (auto i = half - h; i < half + h; ++i)
        {
            const double a = endSide->mono[(size_t) i], b = startSide->mono[(size_t) i];
            ab += a * b;
            aa += a * a;
            bb += b * b;
        }
        if (aa > 0.0 && bb > 0.0)
            errorDb = (float) (10.0 * std::log10 (std::max (1.0e-7, 1.0 - juce::jlimit (-1.0, 1.0, ab / std::sqrt (aa * bb)))));
    }

    juce::String sig;
    sig << getWidth() << "x" << getHeight() << "/" << (int) theme::currentName() << "/" << loopStart << "," << loopEnd << ","
        << crossfade << "/" << (juce::pointer_sized_int) endSide.get() << "," << (juce::pointer_sized_int) startSide.get() << "/"
        << (errorDb.has_value() ? juce::String (*errorDb, 1) : "-");
    if (sig != shown)
    {
        shown = sig;
        repaint();
    }
}

void WaveSeamPane::paint (juce::Graphics& g)
{
    const auto& t = theme::current();
    g.fillAll (t.background);
    const auto card = getLocalBounds().toFloat();
    paintCard (g, card);

    auto inner = card.reduced (padX, padY);
    auto header = inner.removeFromTop (headerHeight - 4.0f);
    inner.removeFromTop (4.0f);

    g.setColour (t.text);
    g.setFont (fonts->sansSemiBold (12.0f));
    g.drawText ("Loop seam", header, juce::Justification::centredLeft, false);

    // The legend from the right: the error, then the two sides' strokes.
    {
        auto legend = header;
        const auto mono = fonts->mono (type::label);
        g.setFont (mono);
        const auto put = [&] (const juce::String& text, juce::Colour c)
        {
            const auto w = juce::GlyphArrangement::getStringWidth (mono, text);
            g.setColour (c);
            g.drawText (text, legend.removeFromRight (w), juce::Justification::centredRight, false);
        };
        const auto stroke = [&] (juce::Colour c, bool dashed)
        {
            auto r = legend.removeFromRight (16.0f).withSizeKeepingCentre (12.0f, 2.0f);
            g.setColour (c);
            if (dashed)
            {
                g.fillRect (r.withWidth (4.0f));
                g.fillRect (r.withTrimmedLeft (7.0f).withWidth (4.0f));
            }
            else
                g.fillRect (r);
        };
        if (errorDb.has_value())
        {
            put (errorText (*errorDb), t.text);
            put (juce::String::fromUTF8 (" \xc2\xb7 seam error "), t.secondary);
        }
        stroke (t.accentText, true);
        put (" start", t.secondary);
        put (juce::String::fromUTF8 (" \xc2\xb7 "), t.secondary);
        stroke (t.signalCore, false);
        put (" end", t.secondary);
    }

    const auto plotArea = inner;
    const auto messageArea = [&plotArea] { return plotArea.withTrimmedBottom (plotArea.getHeight() * 0.5f + 6.0f); };
    g.setColour (t.grid);
    g.fillRect (plotArea.getX(), std::floor (plotArea.getCentreY()), plotArea.getWidth(), 1.0f);

    const auto* z = view.zone();
    if (z == nullptr || ! wave::loops (*z))
    {
        g.setColour (t.secondary);
        g.setFont (fonts->sans (type::label));
        g.drawFittedText ("The zone does not loop: choose a loop mode, or a candidate.", messageArea().toNearestInt(), juce::Justification::centredBottom, 2);
        return;
    }
    if (endSide == nullptr || startSide == nullptr || half <= 0)
    {
        g.setColour (t.secondary);
        g.setFont (fonts->sans (type::label));
        g.drawText (loopStart < 0 ? juce::String ("The sample's audio is not available.") : juce::String::fromUTF8 ("Reading the seam\xe2\x80\xa6"),
                    messageArea(), juce::Justification::centredBottom, false);
        return;
    }

    const auto seamX = plotArea.getCentreX();
    const auto pxPerFrame = plotArea.getWidth() / (float) (2 * half);

    if (crossfade > 0)
    {
        const auto left = std::max (plotArea.getX(), seamX - (float) crossfade * pxPerFrame);
        const auto shade = juce::Rectangle<float>::leftTopRightBottom (left, plotArea.getY(), seamX, plotArea.getBottom());
        g.setColour (t.accentFill.withAlpha (0.16f));
        g.fillRect (shade);
        if (shade.getWidth() > 56.0f)
        {
            g.setColour (t.secondary);
            g.setFont (fonts->mono (type::axis));
            g.drawText ("crossfade", shade.reduced (3.0f, 1.0f), juce::Justification::bottomLeft, false);
        }
    }

    float peak = 1.0e-4f;
    for (const auto* e : { endSide.get(), startSide.get() })
        for (const auto v : e->mono)
            peak = std::max (peak, std::abs (v));
    const auto amp = plotArea.getHeight() * 0.45f / peak;

    const auto curve = [&] (const WaveExcerpt& e)
    {
        juce::Path p;
        const auto n = (int) e.mono.size();
        const auto stepFrames = std::max (1, (int) std::floor ((float) n / (plotArea.getWidth() * 2.0f)));
        for (int i = 0; i < n; i += stepFrames)
        {
            const auto x = plotArea.getX() + ((float) i + 0.5f) * pxPerFrame;
            const auto y = plotArea.getCentreY() - e.mono[(size_t) i] * amp;
            if (i == 0)
                p.startNewSubPath (x, y);
            else
                p.lineTo (x, y);
        }
        return p;
    };

    g.setColour (t.signalCore);
    g.strokePath (curve (*endSide), juce::PathStrokeType (1.6f));

    juce::Path dashed;
    const float dashes[] { 4.0f, 3.0f };
    juce::PathStrokeType (1.6f).createDashedStroke (dashed, curve (*startSide), dashes, 2);
    g.setColour (t.accentText);
    g.fillPath (dashed);

    g.setColour (t.text);
    const float seamDashes[] { 2.0f, 3.0f };
    g.drawDashedLine ({ seamX, plotArea.getY(), seamX, plotArea.getBottom() }, seamDashes, 2, 1.0f);
    g.setColour (t.secondary);
    g.setFont (fonts->mono (type::axis));
    g.drawText ("seam", juce::Rectangle<float> (seamX + 4.0f, plotArea.getY(), 40.0f, 12.0f), juce::Justification::centredLeft, false);
}

void WaveSeamPane::mouseEnter (const juce::MouseEvent&)
{
    myzel::workbench::reportHelp (*this, helpFor ("waveSeam"), true, false);
}

void WaveSeamPane::mouseExit (const juce::MouseEvent&)
{
    myzel::workbench::reportHelp (*this, helpFor ("waveSeam"), false, false);
}

//==============================================================================
WaveCandidateList::WaveCandidateList (WaveView& v) : view (v)
{
    setOpaque (true);
    setTitle ("Auto-loop candidates");
    setDescription (helpFor ("waveCandidates").text);
    setWantsKeyboardFocus (true);
    setMouseClickGrabsKeyboardFocus (false);
}

float WaveCandidateList::errorDbOf (float ncc) noexcept
{
    return (float) (10.0 * std::log10 (std::max (1.0e-7, 1.0 - (double) juce::jlimit (-1.0f, 1.0f, ncc))));
}

int WaveCandidateList::visibleRows() const
{
    return std::max (1, (int) ((getHeight() - 2.0f * padY - headerHeight) / rowHeight));
}

juce::Rectangle<float> WaveCandidateList::rowArea (int candidate) const
{
    const auto r = getLocalBounds().toFloat().reduced (padX, padY);
    return { r.getX(), r.getY() + headerHeight + (float) (candidate - first) * rowHeight, r.getWidth(), rowHeight };
}

int WaveCandidateList::rowAt (juce::Point<float> p) const
{
    const auto* result = view.candidates();
    if (result == nullptr)
        return -1;
    for (int i = first; i < std::min ((int) result->candidates.size(), first + visibleRows()); ++i)
        if (rowArea (i).contains (p))
            return i;
    return -1;
}

void WaveCandidateList::scrollTo (int index)
{
    if (index < first)
        first = index;
    else if (index >= first + visibleRows())
        first = index - visibleRows() + 1;
    first = std::max (0, first);
}

void WaveCandidateList::update()
{
    const auto* result = view.candidates();
    const auto n = result != nullptr ? (int) result->candidates.size() : 0;
    cursor = juce::jlimit (0, std::max (0, n - 1), cursor);
    first = juce::jlimit (0, std::max (0, n - visibleRows()), first);

    juce::String sig;
    sig << getWidth() << "x" << getHeight() << "/" << (int) theme::currentName() << "/" << (juce::pointer_sized_int) result << "/" << n
        << "/" << view.chosenCandidate() << "/" << view.previewCandidate() << "/" << hovered << "/" << cursor << "/" << first << "/"
        << view.candidatesStatus() << "/" << view.fileRate() << (hasKeyboardFocus (false) ? "f" : "");
    if (sig != shown)
    {
        shown = sig;
        repaint();
    }
}

void WaveCandidateList::paint (juce::Graphics& g)
{
    const auto& t = theme::current();
    g.fillAll (t.background);
    paintCard (g, getLocalBounds().toFloat());

    auto inner = getLocalBounds().toFloat().reduced (padX, padY);
    auto header = inner.removeFromTop (headerHeight - 4.0f);

    g.setColour (t.text);
    g.setFont (fonts->sansSemiBold (12.0f));
    g.drawText ("Auto-loop candidates", header, juce::Justification::centredLeft, false);

    const auto* result = view.candidates();
    const auto status = view.candidatesStatus();
    g.setColour (t.secondary);
    g.setFont (fonts->sans (type::label));
    g.drawText (result != nullptr && ! result->candidates.empty() ? juce::String ("best first, seam error") : status, header,
                juce::Justification::centredRight, true);

    if (result == nullptr || result->candidates.empty())
    {
        if (result != nullptr)
        {
            g.drawFittedText ("No loop was found in this zone's sustain.", inner.withTrimmedTop (4.0f).toNearestInt(),
                              juce::Justification::centredTop, 2);
        }
        return;
    }

    const auto rate = view.fileRate();
    const auto chosen = view.chosenCandidate();
    const auto mono = fonts->mono (type::control);
    const auto focused = hasKeyboardFocus (false);
    for (int i = first; i < std::min ((int) result->candidates.size(), first + visibleRows()); ++i)
    {
        const auto& c = result->candidates[(size_t) i];
        const auto row = rowArea (i);
        if (i == chosen)
        {
            g.setColour (t.selectedTint);
            g.fillRoundedRectangle (row, 4.0f);
        }
        else if (i == hovered || i == view.previewCandidate())
        {
            g.setColour (t.hover);
            g.fillRoundedRectangle (row, 4.0f);
        }
        if (focused && i == cursor)
            myzel::workbench::draw::focusRing (g, *this, row, 4.0f);

        auto cells = row.reduced (6.0f, 0.0f);
        g.setFont (mono);
        g.setColour (t.secondary);
        g.drawText (juce::String (i + 1), cells.removeFromLeft (24.0f), juce::Justification::centredLeft, false);
        auto tag = cells.removeFromRight (60.0f);
        auto quality = cells.removeFromRight (70.0f);
        g.setColour (t.text);
        g.drawText (rate > 0.0 ? juce::String ((double) c.start / rate, 3) + juce::String::fromUTF8 (" \xe2\x80\x93 ") + wave::timeText (c.end, rate)
                               : juce::String (c.start) + juce::String::fromUTF8 (" \xe2\x80\x93 ") + juce::String (c.end),
                    cells, juce::Justification::centredLeft, true);
        g.setColour (t.secondary);
        g.drawText (errorText (errorDbOf (c.ncc)), quality, juce::Justification::centredRight, false);
        if (i == chosen)
        {
            g.setColour (t.accentText);
            g.drawText ("chosen", tag, juce::Justification::centredRight, false);
        }
    }
}

void WaveCandidateList::mouseMove (const juce::MouseEvent& e)
{
    const auto r = rowAt (e.position);
    if (r != hovered)
    {
        hovered = r;
        view.setPreviewCandidate (r);
    }
    myzel::workbench::reportHelp (*this, helpFor ("waveCandidates"), true, false);
}

void WaveCandidateList::mouseExit (const juce::MouseEvent&)
{
    hovered = -1;
    view.setPreviewCandidate (hasKeyboardFocus (false) ? cursor : -1);
    myzel::workbench::reportHelp (*this, helpFor ("waveCandidates"), false, false);
}

void WaveCandidateList::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu())
        return;
    if (const auto r = rowAt (e.position); r >= 0)
    {
        cursor = r;
        view.chooseCandidate (r);
    }
}

void WaveCandidateList::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w)
{
    const auto* result = view.candidates();
    if (result == nullptr)
        return;
    first = juce::jlimit (0, std::max (0, (int) result->candidates.size() - visibleRows()), first + (w.deltaY < 0.0f ? 1 : -1));
    update();
}

bool WaveCandidateList::keyPressed (const juce::KeyPress& key)
{
    const auto* result = view.candidates();
    const auto n = result != nullptr ? (int) result->candidates.size() : 0;
    if (n == 0)
        return false;

    if (key.getKeyCode() == juce::KeyPress::upKey || key.getKeyCode() == juce::KeyPress::downKey)
    {
        cursor = juce::jlimit (0, n - 1, cursor + (key.getKeyCode() == juce::KeyPress::downKey ? 1 : -1));
        scrollTo (cursor);
        view.setPreviewCandidate (cursor);
        return true;
    }
    if (key.getKeyCode() == juce::KeyPress::returnKey)
    {
        view.chooseCandidate (cursor);
        return true;
    }
    return false;
}

void WaveCandidateList::focusGained (FocusChangeType)
{
    const auto chosen = view.chosenCandidate();
    if (chosen >= 0)
        cursor = chosen;
    view.setPreviewCandidate (cursor);
    myzel::workbench::reportHelp (*this, helpFor ("waveCandidates"), true, true);
}

void WaveCandidateList::focusLost (FocusChangeType)
{
    view.setPreviewCandidate (-1);
    myzel::workbench::reportHelp (*this, helpFor ("waveCandidates"), false, true);
}

} // namespace agate::ui
