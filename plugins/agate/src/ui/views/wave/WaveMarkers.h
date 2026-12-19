#pragma once

#include "dsp/engine/Instrument.h"

#include <juce_core/juce_core.h>

namespace agate::ui::wave
{

/** What the Wave view's markers stand for (src/ui/DESIGN.md, Wave, Markers): each a frame of the zone's file. */
enum class Marker
{
    none,
    start,
    fadeIn,         // its handle at start + fadeIn
    loopStart,
    crossfade,      // its handle at loopEnd − crossfade (the crossfade comes before the loop's end)
    loopEnd,
    fadeOut,        // its handle at end − fadeOut
    end,
    anchor,
    loop            // the loop's chip: both ends together
};

/** The markers in keyboard order (Up and Down step through them on the waveform). */
inline constexpr Marker keyboardMarkers[] { Marker::start, Marker::fadeIn, Marker::loopStart, Marker::crossfade,
                                            Marker::loopEnd, Marker::fadeOut, Marker::end, Marker::anchor };

/** The shortest region and loop the markers leave: the player needs a frame; the hand needs a few. */
inline constexpr std::int64_t minimumSpan = 16;

inline bool loops (const engine::Zone& z) noexcept { return z.loop.mode != engine::LoopMode::off && ! z.oneShot; }

/** The region's end in the file (the zone's `end`, or the file's length for "to the end"). */
inline std::int64_t regionEnd (const engine::Zone& z, std::int64_t fileFrames) noexcept
{
    return z.end < 0 ? fileFrames : std::min (z.end, fileFrames);
}

inline std::int64_t loopEndOf (const engine::Zone& z, std::int64_t fileFrames) noexcept
{
    return z.loop.end < 0 ? regionEnd (z, fileFrames) : std::min (z.loop.end, regionEnd (z, fileFrames));
}

/** Where a marker sits in the file, in frames. */
inline std::int64_t markerFrame (const engine::Zone& z, Marker m, std::int64_t fileFrames) noexcept
{
    const auto end = regionEnd (z, fileFrames);
    switch (m)
    {
        case Marker::start:     return z.start;
        case Marker::fadeIn:    return std::min (z.start + z.fadeIn, end);
        case Marker::loopStart:
        case Marker::loop:      return std::clamp (z.loop.start, z.start, end);
        case Marker::crossfade: return std::max (loopEndOf (z, fileFrames) - z.loop.crossfade, z.start);
        case Marker::loopEnd:   return loopEndOf (z, fileFrames);
        case Marker::fadeOut:   return std::max (end - z.fadeOut, z.start);
        case Marker::end:       return end;
        case Marker::anchor:    return std::clamp (z.anchor, z.start, std::max (z.start, end - 1));
        case Marker::none:      break;
    }
    return 0;
}

/** Whether the marker exists on this zone now (the loop's only while it loops). */
inline bool shows (const engine::Zone& z, Marker m) noexcept
{
    switch (m)
    {
        case Marker::loopStart:
        case Marker::loopEnd:
        case Marker::crossfade:
        case Marker::loop:      return loops (z);
        case Marker::none:      return false;
        case Marker::start:
        case Marker::fadeIn:
        case Marker::fadeOut:
        case Marker::end:
        case Marker::anchor:    return true;
    }
    return false;
}

/** Markers a drag snaps to the nearest zero crossing (the toolbar's Snap): the ends of the region and of the loop. */
inline bool snaps (Marker m) noexcept
{
    return m == Marker::start || m == Marker::end || m == Marker::loopStart || m == Marker::loopEnd || m == Marker::loop;
}

/**
    Moves a marker to `frame` (for Marker::loop, the loop's start, its length kept), inside what the zone allows: the
    region at least minimumSpan long and holding the loop, fades inside the region, the loop inside the region with its
    crossfade no longer than the loop and than the frames before the loop's start (the engine's own bounds,
    InstrumentModel's validation). A crossfade the new loop no longer holds shrinks to fit.
*/
inline void moveMarker (engine::Zone& z, Marker m, std::int64_t frame, std::int64_t fileFrames) noexcept
{
    const auto end = regionEnd (z, fileFrames);
    const auto looping = loops (z);
    auto& l = z.loop;
    const auto loopStart = std::clamp (l.start, z.start, end);
    const auto loopEnd = loopEndOf (z, fileFrames);

    const auto fitCrossfade = [&z, &l] (std::int64_t s, std::int64_t e)
    { l.crossfade = std::clamp<std::int64_t> (l.crossfade, 0, std::max<std::int64_t> (0, std::min (e - s, s - z.start))); };
    const auto fitFades = [&z] (std::int64_t length)
    {
        z.fadeIn = std::clamp<std::int64_t> (z.fadeIn, 0, length);
        z.fadeOut = std::clamp<std::int64_t> (z.fadeOut, 0, length - z.fadeIn);
    };

    switch (m)
    {
        case Marker::start:
        {
            const auto hi = looping ? loopStart : end - minimumSpan;
            z.start = std::clamp<std::int64_t> (frame, 0, std::max<std::int64_t> (0, hi));
            if (looping)
                fitCrossfade (loopStart, loopEnd);
            fitFades (end - z.start);
            z.anchor = std::clamp (z.anchor, z.start, end - 1);
            break;
        }
        case Marker::end:
        {
            const auto lo = looping ? loopEnd : z.start + minimumSpan;
            const auto e = std::clamp<std::int64_t> (frame, std::min (lo, fileFrames), fileFrames);
            z.end = e >= fileFrames ? engine::endOfSample : e;
            fitFades (e - z.start);
            z.anchor = std::clamp (z.anchor, z.start, e - 1);
            break;
        }
        case Marker::fadeIn:
            z.fadeIn = std::clamp<std::int64_t> (frame - z.start, 0, std::max<std::int64_t> (0, end - z.start - z.fadeOut));
            break;
        case Marker::fadeOut:
            z.fadeOut = std::clamp<std::int64_t> (end - frame, 0, std::max<std::int64_t> (0, end - z.start - z.fadeIn));
            break;
        case Marker::loopStart:
        {
            const auto s = std::clamp<std::int64_t> (frame, z.start, std::max (z.start, loopEnd - minimumSpan));
            l.start = s;
            l.end = loopEnd;
            fitCrossfade (s, loopEnd);
            break;
        }
        case Marker::loopEnd:
        {
            const auto e = std::clamp<std::int64_t> (frame, std::min (loopStart + minimumSpan, end), end);
            l.start = loopStart;
            l.end = e;
            fitCrossfade (loopStart, e);
            break;
        }
        case Marker::crossfade:
            l.start = loopStart;
            l.end = loopEnd;
            l.crossfade = std::clamp<std::int64_t> (loopEnd - frame, 0, std::max<std::int64_t> (0, std::min (loopEnd - loopStart, loopStart - z.start)));
            break;
        case Marker::loop:
        {
            const auto length = loopEnd - loopStart;
            const auto s = std::clamp<std::int64_t> (frame, z.start, std::max (z.start, end - length));
            l.start = s;
            l.end = s + length;
            fitCrossfade (s, s + length);
            break;
        }
        case Marker::anchor:
            z.anchor = std::clamp<std::int64_t> (frame, z.start, std::max (z.start, end - 1));
            break;
        case Marker::none:
            break;
    }
}

/** The undo step's name for a drag of the marker. */
inline juce::String editName (Marker m)
{
    switch (m)
    {
        case Marker::start:     return "Move zone start";
        case Marker::end:       return "Move zone end";
        case Marker::fadeIn:    return "Set zone fade in";
        case Marker::fadeOut:   return "Set zone fade out";
        case Marker::loopStart: return "Move loop start";
        case Marker::loopEnd:   return "Move loop end";
        case Marker::crossfade: return "Set loop crossfade";
        case Marker::loop:      return "Move loop";
        case Marker::anchor:    return "Move anchor";
        case Marker::none:      break;
    }
    return {};
}

/** The marker's help ID (WaveHelp.cpp). */
inline const char* helpId (Marker m)
{
    switch (m)
    {
        case Marker::start:     return "waveStart";
        case Marker::end:       return "waveEnd";
        case Marker::fadeIn:    return "waveFadeIn";
        case Marker::fadeOut:   return "waveFadeOut";
        case Marker::loopStart: return "waveLoopStart";
        case Marker::loopEnd:   return "waveLoopEnd";
        case Marker::crossfade: return "waveCrossfadeHandle";
        case Marker::loop:      return "waveLoopChip";
        case Marker::anchor:    return "waveAnchor";
        case Marker::none:      break;
    }
    return "waveDisplay";
}

/** A number with exactly `decimals` places (juce::String's 0 means "as many as needed"). */
inline juce::String fixed (double x, int decimals)
{
    return decimals <= 0 ? juce::String (juce::roundToInt (x)) : juce::String (x, decimals);
}

/** A time in the file as the markers' chips and the inspector read it: "2.104 s", "1:02.104" from a minute. */
inline juce::String timeText (std::int64_t frame, double rate, int decimals = 3)
{
    if (rate <= 0.0)
        return {};
    const auto seconds = (double) frame / rate;
    if (seconds >= 60.0)
    {
        const auto minutes = (int) (seconds / 60.0);
        const auto rest = seconds - 60.0 * minutes;
        return juce::String (minutes) + ":" + (rest < 10.0 ? "0" : "") + fixed (rest, decimals);
    }
    return fixed (seconds, decimals) + " s";
}

/** A length as "120 ms", "1.20 s". */
inline juce::String lengthText (std::int64_t frames, double rate)
{
    if (rate <= 0.0)
        return {};
    const auto seconds = (double) frames / rate;
    if (seconds < 1.0)
        return (seconds < 0.01 ? juce::String (seconds * 1000.0, 1) : juce::String (juce::roundToInt (seconds * 1000.0))) + " ms";
    return juce::String (seconds, 2) + " s";
}

/** A key's name with middle C (60) as C3, as the keyboard strip names it. */
inline juce::String keyName (int key)
{
    static const char* const names[] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    key = juce::jlimit (0, 127, key);
    return juce::String (names[key % 12]) + juce::String (key / 12 - 2);
}

/** A key typed as a name ("E3", "f#-1", "Db4") or a number; −1 when it is neither. */
inline int keyFromText (const juce::String& text)
{
    const auto t = text.trim().replace (juce::String::fromUTF8 ("\xe2\x88\x92"), "-");
    if (t.isEmpty())
        return -1;
    if (t.containsOnly ("0123456789"))
        return juce::jlimit (0, 127, t.getIntValue());

    static const int steps[] { 9, 11, 0, 2, 4, 5, 7 };      // A … G
    const auto letter = juce::CharacterFunctions::toUpperCase (t[0]);
    if (letter < 'A' || letter > 'G')
        return -1;
    auto key = steps[letter - 'A'];
    auto rest = t.substring (1);
    if (rest.startsWithChar ('#')) { ++key; rest = rest.substring (1); }
    else if (rest.startsWithChar ('b')) { --key; rest = rest.substring (1); }
    if (rest.isEmpty() || ! rest.trimCharactersAtStart ("-").containsOnly ("0123456789"))
        return -1;
    return juce::jlimit (0, 127, key + 12 * (rest.getIntValue() + 2));
}

} // namespace agate::ui::wave
