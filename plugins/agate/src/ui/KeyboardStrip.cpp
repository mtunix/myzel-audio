#include "ui/KeyboardStrip.h"

#include "ui/Help.h"
#include "ui/Theme.h"

namespace agate::ui
{

namespace
{
    // White-key index of each pitch class, and which are black.
    constexpr int whiteIndex[12] { 0, 0, 1, 1, 2, 3, 3, 4, 4, 5, 5, 6 };
    constexpr bool black[12] { false, true, false, true, false, false, true, false, true, false, true, false };

    int whitesBefore (int key) noexcept
    {
        const auto octave = key >= 0 ? key / 12 : (key - 11) / 12;
        return octave * 7 + whiteIndex[((key % 12) + 12) % 12];
    }

    bool bit (const std::uint64_t* words, int key) noexcept
    {
        return key >= 0 && key < 128 && ((words[key >> 6] >> (key & 63)) & 1u) != 0;
    }

    void setBit (std::uint64_t* words, int key) noexcept
    {
        if (key >= 0 && key < 128)
            words[key >> 6] |= std::uint64_t (1) << (key & 63);
    }
}

bool KeyboardStrip::Geometry::isBlack (int key) noexcept { return black[((key % 12) + 12) % 12]; }

int KeyboardStrip::Geometry::whiteCount() const noexcept
{
    return whitesBefore (hi + 1) - whitesBefore (lo);
}

juce::Range<float> KeyboardStrip::Geometry::keySpan (int key) const noexcept
{
    const auto w = whiteWidth();
    const auto x = (float) (whitesBefore (isBlack (key) ? key + 1 : key) - whitesBefore (lo)) * w;
    if (! isBlack (key))
        return { x, x + w };
    const auto bw = w * 0.6f;
    return { x - bw * 0.5f, x + bw * 0.5f };
}

int KeyboardStrip::Geometry::keyAt (float x, bool upperHalf) const noexcept
{
    const auto w = whiteWidth();
    const auto index = (int) std::floor (x / w) + whitesBefore (lo);
    auto key = lo;
    while (key < hi && (whitesBefore (key) < index || isBlack (key)))
        ++key;

    if (upperHalf)
        for (const auto candidate : { key - 1, key + 1 })
            if (candidate >= lo && candidate <= hi && isBlack (candidate) && keySpan (candidate).contains (x))
                return candidate;
    return juce::jlimit (lo, hi, key);
}

//==============================================================================
KeyboardStrip::KeyboardStrip (EditorModel& m) : model (m)
{
    setOpaque (true);
    setHelp (helpFor ("keyboard"));
    setTitle ("Keyboard");
    setWantsKeyboardFocus (true);
}

void KeyboardStrip::setKeys (juce::Range<int> keys)
{
    // Whole octaves, C to B, so the strip never begins or ends on a black key.
    const auto newLo = juce::jlimit (0, 120, keys.getStart() - ((keys.getStart() % 12) + 12) % 12);
    auto newHi = juce::jlimit (newLo + 11, 127, keys.getEnd() - 1);
    newHi = std::min (127, newHi + (11 - newHi % 12));
    if (newLo == lo && newHi == hi)
        return;
    lo = newLo;
    hi = newHi;
    keysCache.invalidate();
    repaint();
}

void KeyboardStrip::readKeys()
{
    const auto& instrument = model.instrument();
    std::uint64_t sw[2] {};
    auto low = 128, high = -1;
    for (const auto& g : instrument.groups)
    {
        if (g.rules.keySwitch.has_value())
            for (int k = g.rules.keySwitch->lo; k <= g.rules.keySwitch->hi; ++k)
                setBit (sw, k);
        for (const auto& z : g.zones)
        {
            low = std::min (low, z.keyLo);
            high = std::max (high, z.keyHi);
        }
    }
    if (instrument.voice.keySwitch.has_value())
        for (int k = instrument.voice.keySwitch->lo; k <= instrument.voice.keySwitch->hi; ++k)
            setBit (sw, k);

    const auto range = high >= low ? juce::Range<int> (low, high + 1) : juce::Range<int>();
    if (sw[0] != switches[0] || sw[1] != switches[1] || range != playable)
    {
        switches[0] = sw[0];
        switches[1] = sw[1];
        playable = range;
        keysCache.invalidate();
        repaint();
    }
}

void KeyboardStrip::frame()
{
    // A release can get lost, when the window goes away under the pointer: the note ends here.
    if (pressSource.has_value() && ! pressSource->isDragging())
        release();

    if (model.instrumentRevision() != instrumentSeen)
    {
        instrumentSeen = model.instrumentRevision();
        readKeys();
    }

    const auto& t = model.telemetry();
    if (t.heldKeys != held || t.keySwitch != latched)
    {
        held = t.heldKeys;
        latched = t.keySwitch;
        ++frameRepaintCount;
        repaint();
    }
}

void KeyboardStrip::resized()
{
    keysCache.invalidate();
}

void KeyboardStrip::paint (juce::Graphics& g)
{
    const auto& t = theme::current();
    const auto geo = geometry();
    const auto bounds = getLocalBounds().toFloat();
    const auto keysTop = (float) rangeBar + 1.0f;
    const auto keysHeight = bounds.getHeight() - keysTop;
    const auto blackHeight = keysHeight * 0.6f;

    // The keys without what plays: one opaque image per size, scale, theme, range and switches.
    const auto scale = std::max (0.25f, g.getInternalContext().getPhysicalPixelScaleFactor());
    const auto key = juce::String (getWidth()) + "x" + juce::String (getHeight()) + "@" + juce::String (scale) + "/"
                     + juce::String ((int) theme::currentName()) + "/" + juce::String (lo) + "-" + juce::String (hi) + "/"
                     + juce::String::toHexString ((juce::int64) switches[0]) + juce::String::toHexString ((juce::int64) switches[1])
                     + "/" + juce::String (playable.getStart()) + "-" + juce::String (playable.getEnd());

    keysCache.draw (g, key, getLocalBounds(), scale, [&] (juce::Graphics& ig)
    {
        ig.fillAll (t.panel);

        // The instrument's playable range, a bar over the keys.
        if (! playable.isEmpty())
        {
            const auto from = geo.keySpan (std::max (lo, playable.getStart())).getStart();
            const auto to = geo.keySpan (std::min (hi, playable.getEnd() - 1)).getEnd();
            if (to > from)
            {
                ig.setColour (t.secondary);
                ig.fillRect (juce::Rectangle<float> (from, 1.0f, to - from, (float) rangeBar - 1.0f));
            }
        }

        for (int k = lo; k <= hi; ++k)
            if (! Geometry::isBlack (k))
            {
                const auto span = geo.keySpan (k);
                const auto r = juce::Rectangle<float> (span.getStart(), keysTop, span.getLength(), keysHeight);
                ig.setColour (bit (switches, k) ? t.secondFill : theme::whiteKey (t));
                ig.fillRect (r.reduced (0.5f, 0.0f));
            }

        // After every white key: on a narrow key the C's name starts at it and runs on under the black keys' tips.
        ig.setColour (t.secondary);
        ig.setFont (fonts->mono (type::axis));
        for (int k = lo; k <= hi; ++k)
            if (k % 12 == 0)
            {
                const auto span = geo.keySpan (k);
                const auto r = juce::Rectangle<float> (span.getStart(), keysTop, span.getLength(), keysHeight);
                if (r.getWidth() * 7.0f < 26.0f)
                    continue;
                const auto narrow = r.getWidth() < 18.0f;
                const auto label = narrow ? r.withX (r.getX() + 1.0f).withWidth (26.0f) : r;
                ig.drawText ("C" + juce::String (k / 12 - 2), label.withTrimmedTop (keysHeight - 14.0f),
                             narrow ? juce::Justification::centredLeft : juce::Justification::centred, false);
            }

        for (int k = lo; k <= hi; ++k)
            if (Geometry::isBlack (k))
            {
                const auto span = geo.keySpan (k);
                ig.setColour (bit (switches, k) ? t.secondFill : theme::blackKey (t));
                ig.fillRect (juce::Rectangle<float> (span.getStart(), keysTop, span.getLength(), blackHeight));
            }
    });

    // What plays now: the held keys in the accent, the latched key switch outlined.
    for (int k = lo; k <= hi; ++k)
    {
        const auto isHeld = model.telemetry().keyHeld (k) || k == playing;
        if (! isHeld && k != latched)
            continue;

        const auto span = geo.keySpan (k);
        const auto isBlackKey = Geometry::isBlack (k);
        auto r = juce::Rectangle<float> (span.getStart(), keysTop, span.getLength(), isBlackKey ? blackHeight : keysHeight).reduced (0.5f, 0.0f);
        if (! isBlackKey)
            r = r.withTrimmedTop (blackHeight);     // under the black keys: a white key's lower part lights

        if (isHeld)
        {
            g.setColour (theme::heldKey (t, isBlackKey));
            g.fillRect (r);
        }
        if (k == latched)
        {
            g.setColour (t.secondText);
            g.drawRect (r, 1.5f);
        }
    }

    if (hasKeyboardFocus (false))
    {
        const auto span = geo.keySpan (focusKey);
        myzel::workbench::draw::focusRing (g, *this, juce::Rectangle<float> (span.getStart(), keysTop, span.getLength(), keysHeight).reduced (1.0f), 2.0f);
    }
}

int KeyboardStrip::keyUnder (juce::Point<float> p, float& velocity) const
{
    const auto keysTop = (float) rangeBar + 1.0f;
    const auto keysHeight = (float) getHeight() - keysTop;
    const auto upper = p.y < keysTop + keysHeight * 0.6f;
    const auto k = geometry().keyAt (p.x, upper);
    const auto fullHeight = Geometry::isBlack (k) ? keysHeight * 0.6f : keysHeight;
    // Lower on the key is louder, toward the front edge where a key is struck (as JUCE's and Logic's on-screen keys).
    velocity = juce::jlimit (0.15f, 1.0f, 0.15f + (p.y - keysTop) / std::max (1.0f, fullHeight) * 0.85f);
    return k;
}

void KeyboardStrip::play (int key, float velocity)
{
    if (key == playing)
        return;
    if (playing >= 0)
        model.playKey (playing, 0.0f, false);
    playing = key;
    focusKey = key;
    model.playKey (key, velocity, true);
    repaint();
}

void KeyboardStrip::release()
{
    press.release();
    pressSource.reset();
    stopNote();
}

void KeyboardStrip::stopNote()
{
    if (playing < 0)
        return;
    model.playKey (playing, 0.0f, false);
    playing = -1;
    repaint();
}

KeyboardStrip::~KeyboardStrip()
{
    release();
}

void KeyboardStrip::focusLost (FocusChangeType cause)
{
    // Space or Return held when the focus moves: its key-up goes to the new focus, so the note ends here.
    stopNote();
    Control::focusLost (cause);
    repaint();
}

void KeyboardStrip::visibilityChanged()
{
    if (! isVisible())
        release();
}

void KeyboardStrip::mouseDown (const juce::MouseEvent& e)
{
    if (press.blocks (e))
        return;

    release();
    press.take (e);
    if (e.source.isDragging())
        pressSource = e.source;
    float velocity = 0.0f;
    const auto k = keyUnder (e.position, velocity);
    play (k, velocity);
}

void KeyboardStrip::mouseDrag (const juce::MouseEvent& e)
{
    if (! press.owns (e))
        return;
    if (! getLocalBounds().toFloat().contains (e.position))
        return stopNote();
    float velocity = 0.0f;
    const auto k = keyUnder (e.position, velocity);
    if (k != playing)
        play (k, velocity);
}

void KeyboardStrip::mouseUp (const juce::MouseEvent& e)
{
    if (press.owns (e))
        release();
}

bool KeyboardStrip::keyPressed (const juce::KeyPress& key)
{
    // Left and right move the key in focus, Space or Return plays it while held.
    if (key == juce::KeyPress::leftKey || key == juce::KeyPress::rightKey)
    {
        focusKey = juce::jlimit (lo, hi, focusKey + (key == juce::KeyPress::leftKey ? -1 : 1));
        repaint();
        return true;
    }
    if (key == juce::KeyPress::spaceKey || key == juce::KeyPress::returnKey)
    {
        play (focusKey, 0.8f);
        return true;
    }
    return false;
}

bool KeyboardStrip::keyStateChanged (bool isKeyDown)
{
    if (! isKeyDown && playing >= 0 && ! juce::KeyPress::isKeyCurrentlyDown (juce::KeyPress::spaceKey)
        && ! juce::KeyPress::isKeyCurrentlyDown (juce::KeyPress::returnKey))
    {
        stopNote();
        return true;
    }
    return false;
}

} // namespace agate::ui
