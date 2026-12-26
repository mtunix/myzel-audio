#pragma once

#include "Programme.h"
#include "plugin/ScanControl.h"

/** The programme as a song Blocks has scanned, for the scenes, the timing and the self-test: played through the processor
    under a transport, ScanControl served as its timer does. */
class ScannedSong
{
public:
    explicit ScannedSong (halite::HaliteProcessor& p) : processor (p) {}

    /** Blocks on, and the song scanned from `from` for `seconds`; the transport then stands still. */
    void scan (double seconds, double from = 0.0)
    {
        processor.getScan().setOn (true);
        begin (from);
        processor.getScan().start();
        play (seconds);
        stop();
    }

    /** The same audio again from the song's start, up to `seconds`: the host plays, or stands there. */
    void playTo (double seconds, bool playing)
    {
        begin (0.0);
        play (seconds);
        if (! playing)
            stop();
    }

    /** The transport starts at a place, the programme from its beginning. */
    void begin (double from)
    {
        programme.reset();
        programme = std::make_unique<Programme>();
        programme->prepare (processor);
        programme->playTransport (processor, from);
    }

    void play (double seconds)
    {
        constexpr auto poll = 1.0 / halite::ScanControl::pollHz;
        for (auto left = seconds; left > 1.0e-9; left -= poll)
        {
            programme->play (processor, std::min (left, poll));
            processor.getScan().service();
        }
    }

    void stop()
    {
        programme->setPlaying (false);
        play (0.75);
    }

    Programme& getProgramme() noexcept { return *programme; }

private:
    halite::HaliteProcessor& processor;
    std::unique_ptr<Programme> programme;
};
