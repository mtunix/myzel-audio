#include "dsp/chain/BasaltChain.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include <algorithm>
#include <cmath>
#include <utility>

namespace basalt::dsp
{

using myzel::dsp::isExactly;

namespace
{
    int samplesFor (double seconds, double rate) noexcept { return std::max (1, (int) std::lround (seconds * rate)); }

    bool leftRight (StereoMode m) noexcept { return m == StereoMode::linked || m == StereoMode::unlinked; }

    size_t lineOf (const LaneConfig& c) noexcept { return c.key == KeySource::external ? 1 : 0; }

    /** A change only a second lane can make: what the detectors hear, not which engine hears it. */
    bool sameKey (const LaneConfig& a, const LaneConfig& b) noexcept
    {
        return a.stereo == b.stereo && a.key == b.key && a.numChannels == b.numChannels;
    }

    /** Multiplies by a smoothed gain, leaving the samples untouched while it is exactly 1. */
    void applyGain (GainSmoother& g, float* const* out, int numChannels, int n) noexcept
    {
        if (g.moving())
        {
            for (int i = 0; i < n; ++i)
                if (const auto v = g.next(); ! isExactly (v, 1.0))
                    for (int c = 0; c < numChannels; ++c)
                        out[c][i] *= v;
            return;
        }

        if (const auto v = g.current(); ! isExactly (v, 1.0))
            for (int c = 0; c < numChannels; ++c)
                juce::FloatVectorOperations::multiply (out[c], v, n);
    }

    float listened (Listen l, float output, float delta, float key) noexcept
    {
        switch (l)
        {
            case Listen::output: return output;
            case Listen::key:    return key;
            case Listen::delta:  return delta;
        }
        return output;
    }

    using Pointers = std::array<float*, 2>;

    template <typename Block>
    Pointers pointersTo (Block& b) noexcept { return { b[0].data(), b[1].data() }; }

    void copy (const Pointers& to, const Pointers& from, int numChannels, int n) noexcept
    {
        for (size_t c = 0; c < (size_t) numChannels; ++c)
            juce::FloatVectorOperations::copy (to[c], from[c], n);
    }

    /** to += weight · (from − to), leaving samples that are equal as they are. */
    void blend (const Pointers& to, const Pointers& from, const float* weight, int numChannels, int n) noexcept
    {
        for (size_t c = 0; c < (size_t) numChannels; ++c)
            for (int i = 0; i < n; ++i)
                if (const auto a = to[c][i], b = from[c][i]; ! isExactly (a, b))
                    to[c][i] = a + weight[i] * (b - a);
    }

    float peakOf (const float* x, int n) noexcept
    {
        const auto r = juce::FloatVectorOperations::findMinAndMax (x, n);
        return std::max (std::abs (r.getStart()), std::abs (r.getEnd()));
    }
}

BasaltChain::BasaltChain()
{
    for (auto& lane : lanes)
        for (int e = 0; e < numEngines; ++e)
            lane.install (e, makeEngine (static_cast<Engine> (e)));
}

int BasaltChain::lookaheadDelaySamples (LatencyMode mode, double rate) noexcept
{
    return mode == LatencyMode::live || ! (rate > 0.0) ? 0 : (int) std::lround (dynamics::maxLookaheadMs * 0.001 * rate);
}

int BasaltChain::characterDelaySamples (LatencyMode mode, double rate) noexcept
{
    return mode == LatencyMode::live || ! (rate > 0.0) ? 0 : Character::delaySamples (rate);
}

int BasaltChain::latencySamples (LatencyMode mode, double rate) noexcept
{
    return lookaheadDelaySamples (mode, rate) + characterDelaySamples (mode, rate);
}

int BasaltChain::latencyFor (LatencyMode mode) const noexcept
{
    return lookaheadDelaySamples (mode, sampleRate) + (mode == LatencyMode::normal ? characterDelay : 0);
}

float BasaltChain::gainFor (float db) noexcept
{
    return isExactly (db, 0.0) ? 1.0f : std::pow (10.0f, db / 20.0f);
}

void BasaltChain::prepare (double rate, int maximumBlockSize, int numChannels, LatencyMode mode)
{
    prepare (rate, maximumBlockSize, numChannels, mode, characterDelaySamples (LatencyMode::normal, rate));
}

void BasaltChain::prepare (double rate, int /*maximumBlockSize*/, int numChannels, LatencyMode mode, int characterDelaySamplesNormal)
{
    sampleRate = rate;
    characterDelay = std::max (0, characterDelaySamplesNormal);

    for (auto& line : keyLines)
    {
        line.eq.prepare (rate);
        line.delay.prepare (2, latencyFor (LatencyMode::normal) + 1);
    }
    for (auto& line : dryDelay)
        line.prepare (latencyFor (LatencyMode::normal), chunk);
    for (auto& line : deltaDelay)
        line.prepare (characterDelay, chunk);
    for (auto* track : { &autoHeard, &autoIncoming })
        track->delay.prepare (characterDelay, chunk);
    for (auto& path : paths)
        for (auto& line : path.standIn)
            line.prepare (characterDelay, chunk);
    for (auto& lane : lanes)
        lane.prepare (rate);

    lookahead.prepare (dynamics::lookaheadGlideMs, rate);
    laneFade.setLength (samplesFor (fadeSeconds, rate));
    keyCapture.prepare (rate);
    displayFeed.prepare (rate, numChannels);
    listenFade.setLength (samplesFor (fadeSeconds, rate));
    pathFade.setLength (samplesFor (fadeSeconds, rate));
    bypassFade.setLength (samplesFor (bypassSeconds, rate));
    latencyGain.setLength (samplesFor (latencyFadeSeconds, rate));
    for (auto* g : { &makeupGain, &makeupIncoming, &mixAmount, &mixIncoming, &outputGain, &outputIncoming })
        g->setTime (outputMs, rate);

    latencyMode = mode;
    reset();
}

void BasaltChain::reset() noexcept
{
    primed = false;
    for (auto& line : keyLines)
    {
        line.eq.reset();
        line.delay.reset();
        line.running = false;
    }
    for (auto& line : dryDelay)
        line.reset();
}

BasaltChain::Placement BasaltChain::placementFor (const ChainSettings& s) noexcept
{
    return s.character == CharacterMode::off ? Placement::off : (s.characterPost ? Placement::post : Placement::pre);
}

void BasaltChain::startPath (WetPath& path, Placement placement, const ChainSettings& s) noexcept
{
    path.placement = placement;
    for (auto& line : path.standIn)
        line.reset();
    if (placement != Placement::off)
        path.character.start (s.character, s.driveDb);
}

void BasaltChain::setLatency (LatencyMode mode, const ChainSettings& s) noexcept
{
    latencyMode = mode;
    latency = latencyFor (mode);
    cellDelay = lookaheadDelaySamples (mode, sampleRate);
    lookahead.jumpTo (lookaheadTarget (s));

    // Character's filters differ between the two, so its paths start again: from silence, at a silent moment.
    for (auto& path : paths)
        path.character.prepare (sampleRate, mode);
    characterDry.prepare (sampleRate, mode);
    characterDryRuns = deltaRuns = false;
    silentLeft = placementFor (s) == Placement::off ? characterDelayNow() : samplesFor (characterWarmUpSeconds, sampleRate);
    activePath = 0;
    pathChanging = false;
    pathFade.jumpTo (false);
    startPath (paths[0], placementFor (s), s);
}

void BasaltChain::applyCell (float* const* audio, int numChannels, int n, bool lanesFading) noexcept
{
    const auto apply = [n, numChannels] (const DynamicsLane& lane, float* const* x)
    {
        const std::array<const float*, 2> g { lane.gains (0), lane.gains (lane.detectorChannels() - 1) };
        dynamics::applyGains (lane.config().stereo, x, numChannels, g.data(), n);
    };

    const Pointers out { audio[0], audio[numChannels - 1] };
    if (lanesFading)
        copy (pointersTo (laneOther), out, numChannels, n);
    apply (lanes[(size_t) activeLane], out.data());

    if (lanesFading)
    {
        const auto incoming = pointersTo (laneOther);
        apply (lanes[(size_t) (1 - activeLane)], incoming.data());
        blend (out, incoming, laneWeight.data(), numChannels, n);
    }
}

LaneConfig BasaltChain::configFor (const ChainSettings& s, int numChannels, bool keyAvailable) const noexcept
{
    LaneConfig c;
    c.engine = static_cast<int> (engineFor (s.model, s.vcaDetector));
    c.numChannels = numChannels;
    c.stereo = numChannels == 2 ? s.stereo : StereoMode::linked;
    c.key = s.key == KeySource::external && keyAvailable ? KeySource::external : KeySource::internal;
    return c;
}

dynamics::ModelParams BasaltChain::paramsFor (const ChainSettings& s) noexcept
{
    dynamics::ModelParams p;
    p.curve = { s.thresholdDb, s.inverseRatio, s.kneeDb, s.rangeDb };
    p.attackMs = s.attackMs;
    p.releaseMs = s.releaseMs;
    p.autoRelease = s.autoRelease;
    p.floorDb = s.floorDb;
    p.vcaRms = s.vcaDetector == VcaDetector::rms;
    p.link = std::clamp (s.link, 0.0, 1.0);
    return p;
}

double BasaltChain::lookaheadTarget (const ChainSettings& s) const noexcept
{
    // Live has no look-ahead; Normal's comes out of the constant delay, so it never moves the latency.
    // Whole samples: a settled tap between two samples would read the key through a linear
    // interpolator, a low-pass that nulls a Nyquist-rate key at half a sample (dynamics/NOTES.md, Look-ahead).
    return std::clamp (std::round (s.lookaheadMs * 0.001 * sampleRate), 0.0, (double) lookaheadDelaySamples (latencyMode, sampleRate));
}

EngineSettings BasaltChain::engineSettingsFor (const ChainSettings& s) noexcept
{
    return { paramsFor (s), s.gainDb, s.autoGain, (float) std::clamp (s.mix, 0.0, 1.0), s.outputDb };
}

void BasaltChain::readAutoGain (AutoTrack& track, const double* makeupDb, int n) noexcept
{
    for (int i = 0; i < n; ++i)
    {
        if (! isExactly (makeupDb[i], track.lastDb))
        {
            track.lastDb = makeupDb[i];
            track.lastGain = gainFor ((float) makeupDb[i]);
        }
        track.gain[(size_t) i] = track.lastGain;
    }
    track.delay.process (track.gain.data(), track.gain.data(), n, characterDelayNow());
}

void BasaltChain::setEngineLevels (const Voice& heard, const ModelFade& fade, int n) noexcept
{
    const auto fading = fade.weight != nullptr;
    if (! fading && std::exchange (levelsFading, false))
    {
        makeupGain = makeupIncoming;        // the switch has landed
        std::swap (autoHeard, autoIncoming);
        mixAmount = mixIncoming;
        outputGain = outputIncoming;
    }

    readAutoGain (autoHeard, heard.makeupDb, n);
    makeupGain.setTarget (gainFor (heard.settings.gainDb));
    mixAmount.setTarget (heard.settings.mix);
    outputGain.setTarget (gainFor (heard.settings.outputDb));
    autoGainDb = (float) heard.settings.autoGainDb (*heard.model);
    if (! fading)
        return;

    const auto& incoming = fade.incoming.settings;
    const auto wanted = gainFor (incoming.gainDb);
    autoGainDb = (float) incoming.autoGainDb (*fade.incoming.model);
    if (! std::exchange (levelsFading, true))
    {
        makeupIncoming.jumpTo (wanted);
        autoIncoming.delay.reset (gainFor ((float) fade.incoming.makeupDb[0]));
        mixIncoming.jumpTo (incoming.mix);
        outputIncoming.jumpTo (gainFor (incoming.outputDb));
    }
    makeupIncoming.setTarget (wanted);
    readAutoGain (autoIncoming, fade.incoming.makeupDb, n);
    mixIncoming.setTarget (incoming.mix);
    outputIncoming.setTarget (gainFor (incoming.outputDb));
}

void BasaltChain::applyLevel (GainSmoother& heard, GainSmoother& incoming, float* const* audio, int numChannels, int n,
                              const ModelFade& fade, const float* heardTimes, const float* incomingTimes) noexcept
{
    const auto times = [] (const float* t, int i) { return t != nullptr ? t[i] : 1.0f; };
    if (fade.weight == nullptr)
    {
        if (heardTimes != nullptr)
            for (int i = 0; i < n; ++i)
                if (! isExactly (heardTimes[i], 1.0f))
                    for (int c = 0; c < numChannels; ++c)
                        audio[c][i] *= heardTimes[i];
        applyGain (heard, audio, numChannels, n);
        return;
    }

    // The incoming model was seeded with the levels' difference on top, so both sides give the level
    // the fade starts from. The gain must blend as they do: in dB, or as the lanes' audio.
    for (int i = 0; i < n; ++i)
    {
        const auto a = heard.next() * times (heardTimes, i), b = incoming.next() * times (incomingTimes, i), w = fade.weight[i];
        const auto g = isExactly (a, b) ? a : (fade.ofAudio ? 1.0f / ((1.0f - w) / a + w / b) : a * std::pow (b / a, w));
        if (! isExactly (g, 1.0f))
            for (int c = 0; c < numChannels; ++c)
                audio[c][i] *= g;
    }
}

void BasaltChain::prime (const ChainSettings& s, int numChannels, bool keyAvailable) noexcept
{
    setLatency (s.latency, s);
    silentLeft = 0;
    latencyGain.jumpTo (true);

    activeLane = 0;
    changing = false;
    laneFade.jumpTo (false);
    const std::array<double, 2> released {};
    const auto settings = engineSettingsFor (s);
    lanes[0].start (configFor (s, numChannels, keyAvailable), settings);
    lanes[0].seed (released.data());
    keyLines[lineOf (lanes[0].config())].start();

    listen = listenBefore = s.listen;
    listenFade.jumpTo (true);
    bypassFade.jumpTo (s.bypass);
    outputGain.jumpTo (gainFor (s.outputDb));
    mixAmount.jumpTo (settings.mix);
    levelsFading = false;
    autoGainDb = (float) settings.autoGainDb (lanes[0].heardModel());
    autoHeard.delay.reset (gainFor (autoGainDb));
    makeupGain.jumpTo (gainFor (settings.gainDb));
    keyMoveLeft = 0;
    primed = true;
}

void BasaltChain::process (float* const* channels, int numChannels, int numSamples, const ChainSettings& s,
                           const float* const* key, int numKeyChannels) noexcept
{
    if (numSamples <= 0 || numChannels <= 0 || channels == nullptr)
        return;

    numChannels = std::min (numChannels, 2);
    numKeyChannels = key != nullptr ? std::clamp (numKeyChannels, 0, 2) : 0;

    if (! primed)
        prime (s, numChannels, numKeyChannels > 0);

    for (auto& line : keyLines)
        if (line.eq.set (s.keyEq) && line.running)
            keyMoveLeft = samplesFor ((dynamics::KeyEq::glideMs + dynamics::keyMoveTailMs) * 0.001, sampleRate) + cellDelay;

    for (int offset = 0; offset < numSamples;)
        offset += processChunk (channels, offset, numSamples - offset, numChannels, s, key, numKeyChannels);

    const auto& heard = lanes[(size_t) (laneFade.moving() ? 1 - activeLane : activeLane)];
    const auto engine = static_cast<Engine> (heard.targetEngine());
    chainStatus.model.store (static_cast<int> (modelOf (engine)), std::memory_order_relaxed);
    chainStatus.vcaDetector.store (static_cast<int> (detectorOf (engine)), std::memory_order_relaxed);
    chainStatus.requestedModel.store (static_cast<int> (s.model), std::memory_order_relaxed);
    chainStatus.latencySamples.store (latency, std::memory_order_relaxed);
    chainStatus.autoGainDb.store (autoGainDb, std::memory_order_relaxed);
}

void BasaltChain::tapKey (const DynamicsLane& lane, double delay, std::array<double, 2>& out) const noexcept
{
    const auto& c = lane.config();
    const auto& line = keyLines[c.key == KeySource::external ? 1 : 0].delay;

    if (c.numChannels == 1)
    {
        out[0] = line.read (0, delay);
        return;
    }

    dynamics::encodeKey (c.stereo, line.read (0, delay), line.read (1, delay), out.data());
}

int BasaltChain::processChunk (float* const* channels, int offset, int available, int numChannels, const ChainSettings& s,
                               const float* const* key, int numKeyChannels) noexcept
{
    // A new latency fades out, switches while silent and fades back in. Until the switch the key
    // tap keeps the look-ahead of the latency the audio has, so the reductions stay lined up.
    if (s.latency != latencyMode)
    {
        if (latencyGain.atZero())
        {
            setLatency (s.latency, s);
        }
        else
        {
            latencyGain.moveTo (false);
        }
    }
    if (s.latency == latencyMode && silentLeft <= 0)
        latencyGain.moveTo (true);
    lookahead.setTarget (lookaheadTarget (s));

    // What the cell takes out waits as long as Character does; Listen fades to it once it is there.
    const auto deltaWanted = s.listen == Listen::delta && listen != Listen::delta;
    if (deltaWanted && ! deltaRuns)
    {
        for (auto& line : deltaDelay)
            line.reset();
        deltaRuns = true;
        deltaFillLeft = characterDelayNow();
    }
    const auto deltaFilling = deltaWanted && deltaFillLeft > 0;

    if (s.listen != listen && ! listenFade.moving() && ! deltaFilling)
    {
        listenBefore = listen;
        listen = s.listen;
        listenFade.jumpTo (false);
        listenFade.moveTo (true);
    }

    // Character switched on, off or moved: a second wet path, heard once its filters are full. A
    // change of its mode stays inside it.
    if (! pathFade.moving())
    {
        const auto wanted = placementFor (s);
        if (wanted == paths[(size_t) activePath].placement)
        {
            pathChanging = false;
        }
        else if (auto& other = paths[(size_t) (1 - activePath)]; ! pathChanging || wanted != other.placement)
        {
            startPath (other, wanted, s);
            pathWarmUpLeft = samplesFor (characterWarmUpSeconds, sampleRate);
            pathChanging = true;
        }
    }

    // A new engine fades in inside its lane; a new key or stereo mode in the other lane, which
    // first follows the key unheard until its level states have settled. The bus changing width
    // starts afresh at once. The settings are those of the engine and lane they ask for: whatever is
    // on its way out keeps the ones it was heard with.
    const auto keyAvailable = numKeyChannels > 0;
    const auto target = configFor (s, numChannels, keyAvailable);
    const auto settings = engineSettingsFor (s);
    {
        auto& active = lanes[(size_t) activeLane];
        auto& other = lanes[(size_t) (1 - activeLane)];

        if (target.numChannels != active.config().numChannels)
        {
            const std::array<double, 2> released {};
            active.start (target, settings);
            active.seed (released.data());
            changing = false;
            laneFade.jumpTo (false);
            if (auto& line = keyLines[lineOf (target)]; ! line.running)
                line.start();
        }
        else if (! laneFade.moving())
        {
            if (sameKey (target, active.config()))
            {
                changing = false;
            }
            else if (! changing || ! (target == other.config()))
            {
                changing = ! active.switching();
                if (changing)
                {
                    other.start (target, settings);
                    warmUpLeft = warmUpSamples (other.targetModel(), settings.params, lookahead.current(), sampleRate);

                    // A key line that was not running starts from rest: the lane follows it once
                    // the latency has filled it.
                    if (auto& line = keyLines[lineOf (target)]; ! line.running)
                    {
                        line.start();
                        warmUpLeft += latency;
                    }
                }
            }
        }

        if (sameKey (target, active.config()) && ! laneFade.moving())
            active.request (target.engine, settings, lookahead.current());
        else
            active.carryOn (lookahead.current());

        if ((changing || laneFade.moving()) && target == other.config())
            other.request (target.engine, settings, lookahead.current());
    }

    auto& active = lanes[(size_t) activeLane];
    auto& other = lanes[(size_t) (1 - activeLane)];
    const auto lanesFading = laneFade.moving();
    const auto otherRuns = changing || lanesFading;
    auto& heard = lanesFading ? other : active;

    // Taken before the lanes run: a fade that lands in this chunk is still this chunk's.
    const Voice modelHeard { &active.heardModel(), active.heardSettings(), active.makeups() };
    ModelFade modelFade;
    if (lanesFading)
        modelFade = { { &other.heardModel(), other.heardSettings(), other.makeups() }, laneWeight.data(), true };
    else if (active.crossfading())
        modelFade = { { &active.targetModel(), active.targetSettings(), active.incomingMakeups() }, active.incomingWeights(), false };
    const auto keyListened = listen == Listen::key || (listenFade.moving() && listenBefore == Listen::key);
    const auto deltaListened = listen == Listen::delta || deltaWanted || (listenFade.moving() && listenBefore == Listen::delta);

    // Every decision above is taken at a chunk's start, so a chunk ends where the next one is due:
    // where a warm-up or a fade ends. The decisions then fall on the same samples whatever the
    // host's blocks, and so does the output.
    auto n = std::min ({ available, chunk, active.samplesToDecision() });
    for (const auto* f : { &latencyGain, &listenFade, &laneFade, &pathFade })
        if (f->moving())
            n = std::min (n, f->remaining());
    if (changing)
        n = std::min (n, warmUpLeft);
    if (pathChanging)
        n = std::min (n, pathWarmUpLeft);
    if (deltaFilling)
        n = std::min (n, deltaFillLeft);
    if (silentLeft > 0)
        n = std::min (n, silentLeft);
    n = std::max (n, 1);
    deltaFillLeft = std::max (deltaFillLeft - n, 0);
    silentLeft = std::max (silentLeft - n, 0);

    // The key lines the lanes hear run; the others stop and start from rest when heard again.
    for (size_t l = 0; l < keyLines.size(); ++l)
        if (lineOf (active.config()) != l && ! (otherRuns && lineOf (other.config()) == l))
            keyLines[l].running = false;

    // The detectors take the key sane (saneKey); the audio and the dry path pass whatever comes in.
    for (size_t l = 0; l < keyLines.size(); ++l)
    {
        auto& line = keyLines[l];
        if (! line.running)
            continue;

        // A lane may still hear the side chain the host has just turned off: silence, until its switch.
        auto& block = line.block;
        if (l == 1 && ! keyAvailable)
        {
            for (auto& ch : block)
                std::fill (ch.begin(), ch.begin() + n, 0.0);
        }
        else if (l == 0)
        {
            for (int c = 0; c < numChannels; ++c)
                for (int i = 0; i < n; ++i)
                    block[(size_t) c][(size_t) i] = dynamics::saneKey (channels[c][offset + i]);
        }
        else if (numChannels == 2)
        {
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < n; ++i)
                    block[(size_t) c][(size_t) i] = dynamics::saneKey (key[std::min (c, numKeyChannels - 1)][offset + i]);
        }
        else
        {
            for (int i = 0; i < n; ++i)
                block[0][(size_t) i] = 0.5 * (dynamics::saneKey (key[0][offset + i]) + dynamics::saneKey (key[numKeyChannels - 1][offset + i]));
        }

        if (displayFeed.keyWanted() && lineOf (heard.config()) == l)
        {
            const std::array<const double*, 2> k { block[0].data(), block[1].data() };
            displayFeed.writeKey (k.data(), numChannels, n);
        }

        if (! line.eq.isFlat())
        {
            std::array<double*, 2> b { block[0].data(), block[1].data() };
            line.eq.process (b.data(), numChannels, n);
        }
    }

    if (lanesFading)
        for (int i = 0; i < n; ++i)
            laneWeight[(size_t) i] = laneFade.next();

    // Listen › Key: the key after the EQ, lined up with the audio; Mid, Side and Mid/Side as M and S.
    const auto keyHeardBy = [&] (const DynamicsLane& lane)
    {
        const auto& line = keyLines[lineOf (lane.config())].delay;
        const auto l = line.read (0, latency), r = numChannels == 2 ? line.read (1, latency) : l;
        const auto ms = numChannels == 2 && ! leftRight (lane.config().stereo);
        return std::array<float, 2> { (float) (ms ? 0.5 * (l + r) : l), (float) (ms ? 0.5 * (l - r) : r) };
    };

    for (int i = 0; i < n; ++i)
    {
        for (auto& line : keyLines)
            if (line.running)
            {
                const std::array<double, 2> frame { line.block[0][(size_t) i], line.block[1][(size_t) i] };
                line.delay.push (frame.data());
            }

        // The gain cell's audio is delayed by the look-ahead's budget, Character's share comes before
        // or after it, so the key is read at that delay less the look-ahead. The gliding tap steps a whole sample at a time:
        // read between two samples, a Nyquist-rate key nulls (dynamics/NOTES.md, Look-ahead).
        const auto la = lookahead.next();
        tap[(size_t) i] = la;
        const auto delay = (double) cellDelay - std::round (la);

        std::array<double, 2> d {};
        tapKey (active, delay, d);
        for (int c = 0; c < active.detectorChannels(); ++c)
            active.key (c)[i] = d[(size_t) c];

        if (otherRuns)
        {
            tapKey (other, delay, d);
            for (int c = 0; c < other.detectorChannels(); ++c)
                other.key (c)[i] = d[(size_t) c];
        }

        if (keyListened)
        {
            auto k = keyHeardBy (active);
            if (lanesFading)
            {
                const auto incoming = keyHeardBy (other);
                for (size_t c = 0; c < 2; ++c)
                    k[c] += laneWeight[(size_t) i] * (incoming[c] - k[c]);
            }
            for (size_t c = 0; c < 2; ++c)
                keyHeard[c][(size_t) i] = k[c];
        }
    }

    {
        const std::array<const double*, 2> k { active.key (0), active.key (1) };
        keyCapture.process (k.data(), active.detectorChannels(), { active.config().stereo, active.config().key, s.keyEq }, n);
    }
    for (auto& lane : lanes)
        lane.setKeyMove (keyMoveLeft);
    keyMoveLeft = std::max (keyMoveLeft - n, 0);
    active.process (tap.data(), n);

    if (lanesFading)
    {
        other.process (tap.data(), n);
    }
    else if (changing)
    {
        other.follow (tap.data(), n);
        if ((warmUpLeft -= n) <= 0)
        {
            const auto from = active.config(), to = other.config();
            const auto* r = active.lastApplied();
            std::array<double, 2> seed {};
            if (active.detectorChannels() == other.detectorChannels() && (from.stereo == to.stereo || (leftRight (from.stereo) && leftRight (to.stereo))))
                seed = { r[0], r[1] };
            else
                seed.fill (active.detectorChannels() == 2 ? std::max (r[0], r[1]) : r[0]);

            for (auto& r1 : seed)
                r1 = carriedOver (r1, active.heardModel(), active.heardSettings(), other.heardModel(), other.heardSettings());

            // A linked pair starts linked: at Link 100 % both channels carry the louder one's
            // reduction, so their gains are identical from the first sample (Settled 32).
            if (to.layout().linked)
                dynamics::linkReductions (seed.data(), other.heardSettings().params.link);

            other.seed (seed.data());
            changing = false;
            laneFade.jumpTo (false);
            laneFade.moveTo (true);
        }
    }

    for (size_t c = 0; c < (size_t) numChannels; ++c)
        dryDelay[c].process (channels[c] + offset, dry[c].data(), n, latency);

    const Pointers out { channels[0] + offset, channels[numChannels - 1] + offset };
    const auto pathsFading = pathFade.moving();
    if (pathsFading)
        for (int i = 0; i < n; ++i)
            pathWeight[(size_t) i] = pathFade.next();

    if (deltaListened && ! deltaRuns)
        for (auto& line : deltaDelay)
            line.reset();
    deltaRuns = deltaListened;

    // The wet path: the input at the gain cell, through Character first (Pre), the cell, then
    // through Character (Post) or the delay that stands in for it. What the cell takes out is taken
    // around the cell itself, whatever Character does.
    const auto runPath = [&] (WetPath& path, const Pointers& x, const Pointers& taken)
    {
        const auto before = path.placement == Placement::pre ? characterDelayNow() : 0;
        for (size_t c = 0; c < (size_t) numChannels; ++c)
            dryDelay[c].read (x[c], n, cellDelay - before);
        if (path.placement == Placement::pre)
            path.character.process (x.data(), numChannels, n, s.character, s.driveDb);

        if (deltaListened)
            copy (taken, x, numChannels, n);
        applyCell (x.data(), numChannels, n, lanesFading);
        if (deltaListened)
            for (size_t c = 0; c < (size_t) numChannels; ++c)
                for (int i = 0; i < n; ++i)
                    taken[c][i] -= x[c][i];

        if (path.placement == Placement::post)
            path.character.process (x.data(), numChannels, n, s.character, s.driveDb);
        else
            for (size_t c = 0; c < (size_t) numChannels; ++c)
                path.standIn[c].process (x[c], x[c], n, characterDelayNow());
    };

    runPath (paths[(size_t) activePath], out, pointersTo (delta));
    if (pathsFading || pathChanging)
    {
        const auto incoming = pointersTo (pathOther), taken = pointersTo (deltaOther);
        runPath (paths[(size_t) (1 - activePath)], incoming, taken);
        if (pathsFading)
        {
            blend (out, incoming, pathWeight.data(), numChannels, n);
            if (deltaListened)
                blend (pointersTo (delta), taken, pathWeight.data(), numChannels, n);
        }
        else if ((pathWarmUpLeft -= n) <= 0)
        {
            pathChanging = false;
            pathFade.jumpTo (false);
            pathFade.moveTo (true);
        }
    }

    if (deltaListened)
        for (size_t c = 0; c < (size_t) numChannels; ++c)
            deltaDelay[c].process (delta[c].data(), delta[c].data(), n, characterDelayNow());

    setEngineLevels (modelHeard, modelFade, n);
    applyLevel (makeupGain, makeupIncoming, out.data(), numChannels, n, modelFade, autoHeard.gain.data(), autoIncoming.gain.data());

    // Mix against the latency-aligned dry path; at exactly 100 % the wet samples stay as they are.
    const auto mixing = modelFade.weight != nullptr || mixAmount.moving() || ! isExactly (mixAmount.current(), 1.0);

    // Live's Character has no plain delay, so the dry samples take the same filters, with the same fades.
    // They run whatever Mix says: started when it moves, they would start where the host's blocks fall.
    const auto coloured = [this] (int path) { return paths[(size_t) path].placement != Placement::off; };
    const auto dryNeedsFilters = latencyMode == LatencyMode::live && (coloured (activePath) || (pathsFading && coloured (1 - activePath)));
    if (dryNeedsFilters)
    {
        if (! characterDryRuns)
            characterDry.reset();
        const auto filtered = pointersTo (dryMix);
        copy (filtered, pointersTo (dry), numChannels, n);
        characterDry.process (filtered.data(), numChannels, n);
        if (pathsFading && ! (coloured (activePath) && coloured (1 - activePath)))
        {
            if (coloured (activePath))
                for (auto& w : pathWeight)
                    w = 1.0f - w;
            for (size_t c = 0; c < (size_t) numChannels; ++c)
                for (int i = 0; i < n; ++i)
                    dryMix[c][(size_t) i] = dry[c][(size_t) i] + pathWeight[(size_t) i] * (dryMix[c][(size_t) i] - dry[c][(size_t) i]);
        }
    }
    characterDryRuns = dryNeedsFilters;
    const auto dryHeard = pointersTo (dryNeedsFilters ? dryMix : dry);

    if (mixing)
    {
        const auto* weight = modelFade.weight;
        const auto moving = weight != nullptr || mixAmount.moving();
        const auto steady = mixAmount.current();
        if (! moving && isExactly (steady, 0.0))
        {
            copy (out, dryHeard, numChannels, n);
        }
        else
        {
            for (int i = 0; i < n; ++i)
            {
                auto m = moving ? mixAmount.next() : steady;
                if (weight != nullptr)
                    if (const auto b = mixIncoming.next(); ! isExactly (m, b))
                        m += weight[i] * (b - m);
                if (isExactly (m, 1.0))
                    continue;
                for (size_t c = 0; c < (size_t) numChannels; ++c)
                    if (const auto o = out[c][i], d = dryHeard[c][i]; ! isExactly (o, d))
                        out[c][i] = d + m * (o - d);
            }
        }
    }

    if (listen != Listen::output || listenFade.moving())
    {
        for (int i = 0; i < n; ++i)
        {
            const auto w = listenFade.next();
            for (size_t c = 0; c < (size_t) numChannels; ++c)
            {
                const auto o = out[c][i], d = delta[c][(size_t) i], k = keyHeard[c][(size_t) i];
                auto v = listened (listen, o, d, k);
                if (w < 1.0f)
                {
                    const auto before = listened (listenBefore, o, d, k);
                    v = before + w * (v - before);
                }
                out[c][i] = v;
            }
        }
    }

    applyLevel (outputGain, outputIncoming, out.data(), numChannels, n, modelFade);

    bypassFade.moveTo (s.bypass);
    if (bypassFade.moving())
    {
        for (int i = 0; i < n; ++i)
        {
            const auto b = bypassFade.next();
            for (size_t c = 0; c < (size_t) numChannels; ++c)
            {
                const auto d = dry[c][(size_t) i];
                out[c][i] = b >= 1.0f ? d : (b <= 0.0f ? out[c][i] : out[c][i] + b * (d - out[c][i]));
            }
        }
    }
    else if (bypassFade.atOne())
    {
        for (int c = 0; c < numChannels; ++c)
            juce::FloatVectorOperations::copy (out[(size_t) c], dry[(size_t) c].data(), n);
    }

    if (! latencyGain.atOne())
        for (int i = 0; i < n; ++i)
            if (const auto level = latencyGain.next(); level < 1.0f)
                for (size_t c = 0; c < (size_t) numChannels; ++c)
                    out[c][i] *= level;

    // During a lane fade the meters follow the lane coming in.
    const auto& metered = heard;
    for (int c = 0; c < numChannels; ++c)
    {
        chainMeters.input[(size_t) c].note (peakOf (dry[(size_t) c].data(), n));
        chainMeters.output[(size_t) c].note (peakOf (out[(size_t) c], n));
    }
    for (int c = 0; c < metered.detectorChannels(); ++c)
    {
        const auto* r = metered.reductions (c);
        const auto [lo, hi] = std::minmax_element (r, r + n);
        chainMeters.reductionDb[(size_t) c].note ((float) std::max (*hi, 0.0));
        chainMeters.liftDb[(size_t) c].note ((float) std::max (-*lo, 0.0));
    }
    {
        const std::array<const float*, 2> in { dry[0].data(), dry[1].data() }, sent { out[0], out[1] };
        const std::array<const double*, 2> k { heard.key (0), heard.key (1) }, r { heard.reductions (0), heard.reductions (1) };
        displayFeed.write (in.data(), sent.data(), numChannels, k.data(), r.data(), heard.detectorChannels(), n);
    }
    chainMeters.detectorChannels.store (metered.detectorChannels(), std::memory_order_relaxed);
    chainMeters.stereo.store (static_cast<int> (metered.config().stereo), std::memory_order_relaxed);

    if (pathsFading && pathFade.atOne())
    {
        activePath = 1 - activePath;
        pathFade.jumpTo (false);
    }
    if (lanesFading && laneFade.atOne())
    {
        activeLane = 1 - activeLane;
        laneFade.jumpTo (false);
    }
    return n;
}

} // namespace basalt::dsp
