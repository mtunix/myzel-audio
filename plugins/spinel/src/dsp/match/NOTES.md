# Match: analysis and matching

> Working notes kept by the AI agents that build Myzel Audio: research, design and measurements,
> not user documentation (that is each plugin's README and manual). The plan they cite is the
> plugin's `PLAN.md`; its decisions (*Settled N*) are in `DECISIONS.md` where the plugin has one.

## Features

`analysis/Analysis`: 5 ms hops, 25 ms Hann, 26 mel bands from 120 Hz, twelve cepstral coefficients
normalised to the take's own mean and spread. That drops level, microphone and most of the pitch.
Every band is floored 50 dB under the loudest, so room noise looks like silence.

Another voice has its formants elsewhere. The double is analysed at five band scalings
(`match::voices`) and the one with the cheapest match is kept.

## Matching

Dynamic time warping over (lead frame, shift), the shift within ±Range. A frame of the lead never
waits: the shift moves by at most one frame per frame and pays for it. Constants: `MatchTuning`, from
a random search on M0's tuning half.

## Points

Lead onsets, settled up to three frames from the path on how well the two takes' onset curves agree;
phrase ends; and wherever the path bends more than 4.5 ms off the line between two points. Without
that last kind the points were worse than the path itself.

## Labels

Truth for two different takes comes from pocketsphinx word labels. Against known truth, on the same
recording, they are off by 4 ms (median) and 12–13 ms (90th percentile). Between two takes they are
worse where a vowel runs into a sonorant: in "row row row" spectrograms the matcher held the /r/'s dip
while the labels sat up to 120 ms apart from it. "Boat", "but", "dream" and "is" agree nearly always.

A check without labels: lead → A → B against lead → B, over three speakers. Median 9 ms for three
matches chained, so about 5 ms each if their errors are independent; but the 90th percentile is
68 ms, so about one word in ten is truly mismatched. The one gross error looked at was a
syllable slipped inside "merrily merrily".
