#include "dsp/machines/clean/CleanMachine.h"

#include "dsp/MachineInfo.h"

namespace mulberry::dsp
{

namespace
{
    constexpr double glideTauMs = 200.0;
    constexpr double glideAccelMs = 30.0;
    constexpr double glideMaxSlew = 0.5;        // samples per sample: at most an octave down / +50 % up

    bool equal (double a, double b) noexcept { return ! (a < b) && ! (a > b); }

    /** One read's share of the buses: a feedback tap adds v (the forward read), an output out. */
    void addRead (std::array<float, numBuses>& bus, const ReadList::Entry& e, int k, float v, float out) noexcept
    {
        const auto weights = weightsAt (e, k);
        if (e.feedback)
        {
            bus[feedback0] += v * weights[feedback0];
            bus[feedback1] += v * weights[feedback1];
        }
        bus[outLeft] += out * weights[outLeft];
        bus[outRight] += out * weights[outRight];
    }
}

void CleanMachine::prepare (double sampleRate, SlotMemory& memory)
{
    fs = sampleRate;
    for (size_t l = 0; l < 2; ++l)
    {
        rings[l].attach (memory.audio[l].data(), memory.capacity);
        times[l].glide.prepare (fs, glideTauMs, glideAccelMs, glideMaxSlew);
        lfo[l].setStartPhase (l == 0 ? 0.0f : 0.37f);
        drift[l].setSeed (randomSeed * 7919u + 13u * (uint32_t) (l + 1));
        noise[l].setSeed (randomSeed * 104729u + 31u * (uint32_t) (l + 1));
    }
    reverse.prepare (fs, reverseGlideMs, reverseAccelMs, 1.0 / (0.01 * fs));
    seamSamples = (double) msToSamples (seamMs, fs);
    // No window is shorter than the shortest Time: Pattern's steps under 1 ms reverse over 1 ms.
    shortestWindow = (double) msToSamples (maps::minTimeMs, fs);
    // A reversed read reaches back two windows and a seam; the wobble's swing stays inside the margin.
    longestWindow = 0.5 * (double) (rings[0].capacity() - MirroredRing::guard - WindowedSinc::half) - seamSamples - 0.05 * fs;
    reset();
}

void CleanMachine::reset() noexcept
{
    for (size_t l = 0; l < 2; ++l)
    {
        rings[l].restart();
        times[l] = LineTime { times[l].glide };
        times[l].glide.snap (0.0);
        limiters[l].reset();
        lfo[l].reset();
        drift[l].reset();
        noise[l].reset();
        modNow[l] = modStep[l] = 0.0f;
        for (auto& w : windows[l])
            w = {};
        activeCount[l] = nextDue[l] = seaming[l] = 0;
    }
    mirrored = false;
    dualMix = 0.0f;
    clock = 0.0;
    reverse.snap (0.0);
    wasReversing = false;
    gridLocked = false;
    gridPpq = gridSamplesPerBeat = 0.0;
    gridBlock = 0;
    snapNext = true;
}

void CleanMachine::updateTime (LineTime& t, double target, float glide, bool snap) noexcept
{
    if (snap)
    {
        t.glide.snap (target);
        t.jumpNow = t.jumpTarget = t.jumpFrom = 0.0;
        t.fade = 1.0f;
        t.lastTarget = target;
        return;
    }

    const auto change = target - t.lastTarget;
    if (std::abs (change) > 0.0)
    {
        t.glide.setTarget (t.glide.getTarget() + glide * change);
        t.jumpTarget += (1.0 - glide) * change;
        t.lastTarget = target;
    }

    if (! t.fading() && std::abs (t.jumpTarget - t.jumpNow) > 1.0e-3)
    {
        t.jumpFrom = t.jumpNow;
        t.jumpNow = t.jumpTarget;
        t.fade = 0.0f;
        t.fadeStep = 1.0f / std::max (1.0f, msToSamples (crossfadeMs, fs));
    }
}

double CleanMachine::windowLength (float fraction, size_t line) const noexcept
{
    return std::clamp ((double) fraction * times[line].lastTarget, shortestWindow, longestWindow);
}

void CleanMachine::placeWindow (Window& w, double t, double length, const Grid& grid, bool atNow) const noexcept
{
    if (grid.sync)
    {
        // A window of L beats starts where ppq is a whole multiple of L.
        const auto beats = length / grid.samplesPerBeat;
        const auto from = (atNow || w.lengthBeats <= 0.0) ? grid.ppq : w.startBeat + w.lengthBeats;
        const auto nearest = std::round (from / beats) * beats;
        const auto beat = std::abs (from - nearest) * grid.samplesPerBeat <= 0.5 ? nearest : std::floor (from / beats) * beats;
        w.startBeat = beat;
        w.lengthBeats = beats;
        w.start = t - (grid.ppq - beat) * grid.samplesPerBeat;
    }
    else
    {
        w.lengthBeats = 0.0;
        w.start = atNow ? t - std::fmod (t, length) : w.end;
    }
    w.end = w.start + length;
    w.relock = false;
}

void CleanMachine::nextWindow (Window& w, double t, double length, const Grid& grid) const noexcept
{
    if (w.relock)
    {
        // A relock onto the window already playing (a loop of whole windows) keeps it: a seam would add the read to itself.
        auto placed = w;
        placeWindow (placed, t, length, grid, true);
        if (std::abs (placed.start - w.start) <= gridToleranceSamples)
        {
            w.startBeat = placed.startBeat;
            w.lengthBeats = placed.lengthBeats;
            w.end = placed.end;
            w.relock = false;
            return;
        }
    }

    w.oldStart = w.start;
    w.seam = 0.0f;
    w.seamStep = 1.0f / (float) std::max (1.0, std::min (seamSamples, 0.5 * length));
    placeWindow (w, t, length, grid, w.relock);
}

void CleanMachine::assignWindows (const std::array<ReadList, 2>& reads, const Grid& grid, bool jumped, double msScale,
                                  bool oneTransport) noexcept
{
    for (size_t l = 0; l < 2; ++l)
    {
        auto& own = windows[l];
        for (auto& w : own)
        {
            w.referenced = false;
            w.lead = std::numeric_limits<double>::max();
            // A seam already running finishes first; a relock is due once it has.
            w.relock = grid.sync && w.used && (w.relock || jumped);
        }

        const auto& list = reads[l];
        for (int i = 0; i < list.count; ++i)
        {
            const auto& e = list.entries[(size_t) i];
            const auto& wt = e.read.weights;
            // A plan read is a feedback tap or an output, never both (TapPlan): only outputs reverse.
            const auto output = ! same (wt[outLeft], 0.0f) || ! same (wt[outRight], 0.0f)
                             || (e.ramp && (! same (e.weightStep[outLeft], 0.0f) || ! same (e.weightStep[outRight], 0.0f)));
            windowOf[l][(size_t) i] = -1;
            if (e.feedback || ! output)
                continue;

            int found = -1, free = -1;
            for (int j = 0; j < maxWindows && found < 0; ++j)
            {
                if (own[(size_t) j].used && same (own[(size_t) j].fraction, e.read.fraction))
                    found = j;
                else if (! own[(size_t) j].used && free < 0)
                    free = j;
            }
            if (found < 0 && free >= 0)
            {
                // A new fraction starts on its place in the free run or the grid; its read fades in with the plan or B.
                auto& w = own[(size_t) free];
                w = {};
                w.fraction = e.read.fraction;
                w.used = true;
                placeWindow (w, clock, windowLength (w.fraction, l), grid, true);
                found = free;
            }
            if (found >= 0)
            {
                auto& w = own[(size_t) found];
                w.referenced = true;
                w.lead = std::min (w.lead, (double) e.read.offsetMs * msScale);
                windowOf[l][(size_t) i] = (int8_t) found;
            }
        }

        activeCount[l] = 0;
        nextDue[l] = std::numeric_limits<int>::max();
        seaming[l] = 0;
        for (int j = 0; j < maxWindows; ++j)
        {
            auto& w = own[(size_t) j];
            w.used = w.used && w.referenced;
            if (! w.used)
                continue;
            // On the grid a window ends on its beat, so a tempo change moves its end, never its read.
            if (grid.sync && ! w.relock && w.lengthBeats > 0.0)
            {
                w.end = clock + (w.startBeat + w.lengthBeats - grid.ppq) * grid.samplesPerBeat;
                // A slower tempo stretches the window; past the memory's reach it re-aligns at its length in samples.
                if (w.end - w.start > longestWindow + gridToleranceSamples)
                    w.relock = true;
            }
            w.due = w.relock ? 0 : dueIn (w.end);
            nextDue[l] = std::min (nextDue[l], w.due);
            if (w.seam < 1.0f)
                busy[l][(size_t) seaming[l]++] = (int8_t) j;
            activeWindows[l][(size_t) activeCount[l]++] = (int8_t) j;
        }
    }

    // Line 1 the same as line 0 (one transport, the same reads, windows and times): its windows are line 0's, advanced once.
    mirrored = oneTransport && reads[0].count == reads[1].count && activeCount[0] == activeCount[1] && same (modNow[0], modNow[1])
            && same (modStep[0], modStep[1]) && equal (times[0].lastTarget, times[1].lastTarget);
    for (int i = 0; mirrored && i < reads[0].count; ++i)
    {
        const auto& a = reads[0].entries[(size_t) i];
        const auto& b = reads[1].entries[(size_t) i];
        mirrored = windowOf[0][(size_t) i] == windowOf[1][(size_t) i] && a.feedback == b.feedback && a.steady == b.steady
                && same (a.read.fraction, b.read.fraction) && same (a.read.offsetMs, b.read.offsetMs)
                && same (a.fadeStart, b.fadeStart) && same (a.fadeStep, b.fadeStep);
    }
    for (int j = 0; mirrored && j < activeCount[0]; ++j)
    {
        const auto index = (size_t) activeWindows[0][(size_t) j];
        mirrored = activeWindows[1][(size_t) j] == activeWindows[0][(size_t) j] && sameWindow (windows[0][index], windows[1][index]);
    }
}

void CleanMachine::advanceWindows (const Grid& grid, int k) noexcept
{
    const auto t = clock + (double) k;
    for (size_t l = 0; l < (mirrored ? 1u : 2u); ++l)
    {
        // Until the first window end only running seams move: each read follows from its window's start.
        const auto ending = k >= nextDue[l];
        const auto count = ending ? activeCount[l] : seaming[l];
        const auto& list = ending ? activeWindows[l] : busy[l];
        auto due = ending ? std::numeric_limits<int>::max() : nextDue[l];
        auto running = 0;
        for (int j = 0; j < count; ++j)
        {
            const auto index = list[(size_t) j];
            auto& w = windows[l][(size_t) index];
            // Windows change only between seams: a seam always runs to its end.
            if (w.seam >= 1.0f && k >= w.due)
            {
                auto here = grid;
                here.ppq += grid.sync ? (double) k / grid.samplesPerBeat : 0.0;
                nextWindow (w, t, windowLength (w.fraction, l), here);
                w.due = dueIn (w.end);
            }
            if (w.seam < 1.0f)
            {
                // The new read fades in only once it has left the sinc's minimum delay, where it would turn round.
                if (w.seam > 0.0f || 2.0 * (t - w.start) + w.lead + (double) w.fraction * (double) modNow[l] >= (double) WindowedSinc::half)
                    w.seam = std::min (1.0f, w.seam + w.seamStep);
                const auto eased = w.seam * w.seam * (3.0f - 2.0f * w.seam);
                w.newGain = quarterSine (eased);
                w.oldGain = quarterSine (1.0f - eased);
                w.oldDelay = 2.0 * (t - w.oldStart);
                if (w.seam < 1.0f)
                    busy[l][(size_t) running++] = index;
            }
            if (ending)
                due = std::min (due, w.due);
        }
        nextDue[l] = due;
        seaming[l] = running;
    }
}

void CleanMachine::readEntry (const std::array<ReadList, 2>& reads, const Heads& heads, size_t l, int i, int k, float forwardGain,
                              float reverseGain, double msScale, double feedbackOffset, std::array<float, numBuses>& bus) const noexcept
{
    constexpr auto limitedDelay = (double) (Limiter::latency + 1 + WindowedSinc::half);
    const auto& list = reads[l];
    const auto& ring = rings[l];
    const auto& e = list.entries[(size_t) i];
    const auto gain = planGain (e, k);
    if (gain <= 0.0f)
        return;

    const auto fr = (double) e.read.fraction;
    const auto fast = ! e.feedback && list.count > 8;
    const auto window = windowOf[l][(size_t) i];
    const auto forward = [&] (double offset, double least)
    {
        auto v = ring.read (std::max (fr * heads.now[l] + offset, least), fast);
        if (heads.fading[l])
            v = heads.gainNow[l] * v + heads.gainThen[l] * ring.read (std::max (fr * heads.then[l] + offset, least), fast);
        return v * gain;
    };

    if (window < 0)
    {
        // Feedback taps read forward, exactly as with Reverse off: the loop never reverses.
        const auto v = forward ((double) e.read.offsetMs * msScale + (e.feedback ? feedbackOffset : 0.0), e.feedback ? limitedDelay : 0.0);
        addRead (bus, e, k, v, v);
        return;
    }

    // An output read (TapPlan): no in-loop offset, and the ring floors it at the sinc's minimum delay.
    const auto offset = (double) e.read.offsetMs * msScale;
    const auto& w = windows[mirrored ? 0 : l][(size_t) window];
    // At B 1 the forward share is silent: it is not read.
    const auto v = forwardGain > 0.0f ? forward (offset, 0.0) : 0.0f;
    const auto at = offset + fr * (double) modNow[l];
    auto r = w.newGain * ring.read (at + 2.0 * (clock + (double) k - w.start), fast);
    if (w.oldGain > 0.0f)
        r += w.oldGain * ring.read (at + w.oldDelay, fast);
    addRead (bus, e, k, v, forwardGain * v + reverseGain * gain * r);
}

void CleanMachine::readReversed (const std::array<ReadList, 2>& reads, const Heads& heads, int k, float forwardGain,
                                 float reverseGain, double msScale, double feedbackOffset, bool oneTransport,
                                 std::array<float, numBuses>& bus) const noexcept
{
    constexpr auto limitedDelay = (double) (Limiter::latency + 1 + WindowedSinc::half);

    // One transport moves both lines alike: a read the same on both lines is taken for both at once.
    const auto pairLines = oneTransport && reads[0].count == reads[1].count && ! heads.fading[0] && ! heads.fading[1]
                        && same (modNow[0], modNow[1]) && equal (heads.now[0], heads.now[1]);
    if (! pairLines)
    {
        for (size_t l = 0; l < 2; ++l)
            for (int i = 0; i < reads[l].count; ++i)
                readEntry (reads, heads, l, i, k, forwardGain, reverseGain, msScale, feedbackOffset, bus);
        return;
    }

    const auto fast = reads[0].count > 8;
    for (int i = 0; i < reads[0].count; ++i)
    {
        const auto& e0 = reads[0].entries[(size_t) i];
        const auto& e1 = reads[1].entries[(size_t) i];
        const auto window0 = windowOf[0][(size_t) i], window1 = windowOf[1][(size_t) i];
        const auto* w0 = window0 >= 0 ? &windows[0][(size_t) window0] : nullptr;
        const auto* w1 = window1 >= 0 ? &windows[mirrored ? 0 : 1][(size_t) window1] : nullptr;
        const auto gain0 = planGain (e0, k), gain1 = planGain (e1, k);
        const auto alike = gain0 > 0.0f && gain1 > 0.0f
                        && (mirrored || (e0.feedback == e1.feedback && same (e0.read.fraction, e1.read.fraction)
                                         && same (e0.read.offsetMs, e1.read.offsetMs) && (w0 == nullptr) == (w1 == nullptr)
                                         && (w0 == nullptr || (equal (w0->start, w1->start) && equal (w0->oldDelay, w1->oldDelay)
                                                               && same (w0->newGain, w1->newGain) && same (w0->oldGain, w1->oldGain)))));
        if (! alike)
        {
            readEntry (reads, heads, 0, i, k, forwardGain, reverseGain, msScale, feedbackOffset, bus);
            readEntry (reads, heads, 1, i, k, forwardGain, reverseGain, msScale, feedbackOffset, bus);
            continue;
        }

        const auto fr = (double) e0.read.fraction;
        if (w0 == nullptr)
        {
            const auto offset = (double) e0.read.offsetMs * msScale + (e0.feedback ? feedbackOffset : 0.0);
            const auto least = e0.feedback ? limitedDelay : 0.0;
            float v0, v1;
            rings[0].readPair (rings[1], std::max (fr * heads.now[0] + offset, least), fast && ! e0.feedback, v0, v1);
            v0 *= gain0;
            v1 *= gain1;
            addRead (bus, e0, k, v0, v0);
            addRead (bus, e1, k, v1, v1);
            continue;
        }

        const auto offset = (double) e0.read.offsetMs * msScale;
        auto v0 = 0.0f, v1 = 0.0f;
        if (forwardGain > 0.0f)
        {
            rings[0].readPair (rings[1], fr * heads.now[0] + offset, fast, v0, v1);
            v0 *= gain0;
            v1 *= gain1;
        }
        const auto at = offset + fr * (double) modNow[0];
        float r0, r1;
        rings[0].readPair (rings[1], at + 2.0 * (clock + (double) k - w0->start), fast, r0, r1);
        r0 *= w0->newGain;
        r1 *= w0->newGain;
        if (w0->oldGain > 0.0f)
        {
            float q0, q1;
            rings[0].readPair (rings[1], at + w0->oldDelay, fast, q0, q1);
            r0 += w0->oldGain * q0;
            r1 += w0->oldGain * q1;
        }
        addRead (bus, e0, k, v0, forwardGain * v0 + reverseGain * gain0 * r0);
        addRead (bus, e1, k, v1, forwardGain * v1 + reverseGain * gain1 * r1);
    }
}

void CleanMachine::process (LoopContext& loop, const std::array<ReadList, 2>& reads,
                            const MachineSettings& s, int n) noexcept
{
    const auto glide = character::glide (s.paramA);

    for (size_t l = 0; l < 2; ++l)
    {
        const auto ms = std::clamp (s.timeMs[l], maps::minTimeMs, maps::maxTimeMs);
        updateTime (times[l], (double) msToSamples (ms, fs), glide, snapNext);
    }

    // Wobble: a chorus on the read position, one transport for both lines unless Dual.
    const auto scale = maps::wobbleScale (s.wobble);
    const auto rate = wobbleHz * std::clamp (s.wobbleRate, 0.1f, 8.0f);
    const auto shape = shapeGains (s.wobbleShape, wobbleRandom);
    const auto depth = scale * wobbleDeviation * (float) fs / (myzel::dsp::twoPi * rate);
    // Dual decorrelates the right line's wobble; the change blends over 100 ms, so it never jumps.
    const auto dualStep = (float) n / msToSamples (100.0f, fs);
    dualMix = snapNext ? (s.twoTransports ? 1.0f : 0.0f)
                       : std::clamp (dualMix + (s.twoTransports ? dualStep : -dualStep), 0.0f, 1.0f);
    std::array<float, 2> ends {};
    for (size_t l = 0; l < 2; ++l)
    {
        lfo[l].setRate (rate, fs);
        drift[l].setRate (rate * 1.3f, fs);
        const auto sine = lfo[l].advance (n), rnd = drift[l].advance (n);
        ends[l] = depth * ((1.0f - wobbleRandom) * shape.periodic * sine + wobbleRandom * shape.random * rnd);
    }
    ends[1] = ends[0] + dualMix * (ends[1] - ends[0]);
    for (size_t l = 0; l < 2; ++l)
    {
        if (snapNext)
            modNow[l] = ends[l];
        modStep[l] = (ends[l] - modNow[l]) / (float) n;
    }

    // Reverse: B glides per sample; at exactly 0 (and not moving) nothing below reads backwards.
    if (snapNext)
        reverse.snap ((double) character::reverse (s.paramB));
    else
        reverse.setTarget ((double) character::reverse (s.paramB));
    const auto reversing = reverse.isMoving() || reverse.get() > 0.0;

    // The host's grid: a position off its expected place (start, jump, loop) re-aligns the windows.
    Grid grid;
    grid.sync = s.gridValid && usableGrid (s.gridPpq, s.gridBpm);
    auto jumped = false;
    if (grid.sync)
    {
        grid.samplesPerBeat = 60.0 * fs / s.gridBpm;
        const auto expected = gridPpq + (gridSamplesPerBeat > 0.0 ? (double) gridBlock / gridSamplesPerBeat : 0.0);
        jumped = ! gridLocked || std::abs (s.gridPpq - expected) * grid.samplesPerBeat > gridToleranceSamples;
        gridPpq = s.gridPpq;
        gridSamplesPerBeat = grid.samplesPerBeat;
        gridBlock = n;
    }
    gridLocked = grid.sync;

    if (reversing)
    {
        if (! wasReversing)
            for (auto& line : windows)
                for (auto& w : line)
                    w.used = false;
        grid.ppq = s.gridPpq;
        assignWindows (reads, grid, jumped, fs * 0.001, ! s.twoTransports);
    }
    wasReversing = reversing;

    const auto noiseLevel = noiseGain (s.noise) * dbToGain (noiseDb);
    const auto feedbackOffset = s.feedbackOffsetSamples;
    const auto msScale = fs * 0.001;
    constexpr auto limitedDelay = (double) (Limiter::latency + 1 + WindowedSinc::half);
    snapNext = false;

    for (int k = 0; k < n; ++k)
    {
        std::array<double, 2> now {}, then {};
        std::array<float, 2> gainNow {}, gainThen {};
        std::array<bool, 2> fading {};

        for (size_t l = 0; l < 2; ++l)
        {
            auto& t = times[l];
            const auto base = t.glide.next() + (double) (modNow[l] += modStep[l]);
            now[l] = base + t.jumpNow;
            then[l] = base + t.jumpFrom;
            fading[l] = t.fading();
            if (fading[l])
            {
                // Equal power, eased so the gains start and end with zero slope: no kink.
                t.fade = std::min (1.0f, t.fade + t.fadeStep);
                const auto eased = t.fade * t.fade * (3.0f - 2.0f * t.fade);
                const auto x = eased * 0.5f * std::numbers::pi_v<float>;
                gainNow[l] = std::sin (x);
                gainThen[l] = std::cos (x);
            }
        }

        std::array<float, numBuses> bus {};

        if (reversing)
        {
            // Equal power between the forward and the reversed share of every output read.
            auto forwardGain = 1.0f, reverseGain = 0.0f;
            const auto b = (float) reverse.next();
            if (b >= 1.0f)
            {
                forwardGain = 0.0f;
                reverseGain = 1.0f;
            }
            else if (b > 0.0f)
            {
                forwardGain = std::cos (b * 0.5f * std::numbers::pi_v<float>);
                reverseGain = std::sin (b * 0.5f * std::numbers::pi_v<float>);
            }

            advanceWindows (grid, k);
            readReversed (reads, { now, then, gainNow, gainThen, fading }, k, forwardGain, reverseGain, msScale, feedbackOffset,
                          ! s.twoTransports, bus);
        }
        else
        {
            for (size_t l = 0; l < 2; ++l)
            {
                const auto& list = reads[l];
                const auto& ring = rings[l];

                for (int i = 0; i < list.count; ++i)
                {
                    const auto& e = list.entries[(size_t) i];
                    const auto gain = planGain (e, k);
                    if (gain <= 0.0f)
                        continue;

                    const auto offset = (double) e.read.offsetMs * msScale + (e.feedback ? feedbackOffset : 0.0);
                    const auto fr = (double) e.read.fraction;
                    // Output-only heads of a dense pattern pass once: the nearest tabulated fraction.
                    const auto fast = ! e.feedback && list.count > 8;
                    // The loop only reads samples whose limiting has arrived; outputs read anything.
                    const auto least = e.feedback ? limitedDelay : 0.0;
                    auto v = ring.read (std::max (fr * now[l] + offset, least), fast);
                    if (fading[l])
                        v = gainNow[l] * v + gainThen[l] * ring.read (std::max (fr * then[l] + offset, least), fast);
                    v *= gain;
                    const auto weights = weightsAt (e, k);
                    if (e.feedback)
                    {
                        for (size_t b = 0; b < (size_t) numBuses; ++b)
                            bus[b] += v * weights[b];
                    }
                    else
                    {
                        // An output read feeds nothing back (TapPlan): only the two output buses.
                        bus[outLeft] += v * weights[outLeft];
                        bus[outRight] += v * weights[outRight];
                    }
                }
            }
        }

        float rec0, rec1;
        loop.step (k, bus[feedback0], bus[feedback1], bus[outLeft], bus[outRight], rec0, rec1);

        // The sample goes in as recorded; its limiting arrives Limiter::latency samples later.
        const std::array<float, 2> rec { rec0, rec1 };
        std::array<double, 2> residual;
        Limiter::processPair (limiters[0], limiters[1], (double) rec0, (double) rec1, residual[0], residual[1]);
        for (size_t l = 0; l < 2; ++l)
        {
            rings[l].write (rec[l] + (noiseLevel > 0.0f ? noiseLevel * noise[l].next() : 0.0f));
            rings[l].addAt (Limiter::latency + 1, (float) residual[l], safetyCeiling);
        }
    }

    if (reversing && mirrored)
        for (int j = 0; j < activeCount[0]; ++j)
            windows[1][(size_t) activeWindows[0][(size_t) j]] = windows[0][(size_t) activeWindows[0][(size_t) j]];

    clock += (double) n;
}

double CleanMachine::predictedPassGain (double, const MachineSettings&) const noexcept
{
    return (double) WindowedSinc::instance().dcGain();
}

float CleanMachine::currentTimeMs (int line) const noexcept
{
    const auto& t = times[(size_t) std::clamp (line, 0, 1)];
    return (float) ((t.glide.get() + t.jumpNow) * 1000.0 / fs);
}

} // namespace mulberry::dsp
