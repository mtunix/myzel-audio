# Match: which moment belongs to which

> Working notes kept by the AI agents that build Myzel Audio: research, design and measurements,
> not user documentation (that is each plugin's README and manual). The plan they cite is the
> plugin's `PLAN.md`; its decisions (*Settled N*) are in `DECISIONS.md` where the plugin has one.

## Evidence

`Evidence`: for every lead frame and every shift within ±Range, about −log of how likely the double sings that frame there.

- **From the network** (`../net/NOTES.md`): the products of the two takes' vectors, as a likelihood among all shifts within half a
  second, from the lead's side and from the double's, half of each. At most 6; a frame that says nothing costs 5.3 everywhere. A
  held vowel is as cheap over a wide stretch, a consonant only where it is.
- **Sound against silence:** 4 for every 10 dB the levels differ beyond 6, each against its take's peak and limited to −45 … −15 dB.
  The network hears what is sung and hardly minds silence: without this and the next point, an earlier network left 44 % of sung
  phrase starts over 50 ms off.
- **Outside the recording** the double counts as silent and unknown. When that was free, paths left the file at its start.

## Path and points

The cheapest path over (lead frame, shift), moving one frame per frame at most and paying for it. Points stand at the lead's syllable
starts (settled on the two onset curves), phrase starts and phrase ends, and wherever the path bends more than 4.5 ms off the line
between two. Then every point moves to where the evidence along the lines beside it is best, and a point that explains less than 8
goes. Constants: `MatchTuning`.

## Room

How far each frame could shift and be less likely by no more than 0.5, up to 60 ms each way. The planner lets it stray that far for
nothing, so joins gather where nobody could tell. The session keeps it. Around a point the user moved there is none.

## Doubt

The evidence's mean cost along the line within 150 ms of a point. From 4 up the display marks the match (`Point::unsure`); nothing
else uses it (Settled 8 stands: Spinel decides nothing about what does not match).

**The double sings something else**, real voices, share of matches marked (another sentence, or another part of the song):

| | the same words | other words |
|---|---|---|
| Two people, speech | 10 % | 70 % |
| Two people, sung | 7 % | 43 % |
| One singer's takes | 4 % | 41 % |

**The same words, matched wrongly:** a weaker sign. On the triples below, a word counts as marked when any of its three matches is:
21 % are, and of those 24 % close their loop over 60 ms off, against 9 % of all. They hold 21 of the 39 such words. 37 of the 39 are
speech, so for singing this says nothing. The 4 was chosen on these triples.

## Measured

Points against the exact truth, before any join, and after planning at Tightness 100 (joins per word). *Before* is version 0.1.0's
first matcher: cepstral coefficients in five formant scalings, one of them chosen.

| Exact pairs | words | points within 10 / 20 ms, before | now | joins, before | now |
|---|---|---|---|---|---|
| One recording, bent, speech | 179 | 90 / 98 % | 88 / 99 % | 1.93 | 1.60 |
| the same, sung | 108 | 93 / 98 % | 94 / 99 % | 3.06 | 2.51 |
| the same as a harmony, sung | 108 | 88 / 99 % | 87 / 99 % | 3.25 | 2.46 |
| Another voice (resynthesis), speech | 396 | 95 / 99 % | 98 / 100 % | 1.63 | 1.29 |
| the same, sung | 162 | 86 / 93 % | 91 / 99 % | 3.00 | 2.41 |

After planning, 20 ms is met by 90, 98, 93, 99 and 97 % (before: 91, 95, 94, 98 and 93 %).

**Two real takes, no labels.** Of three takes A, B and C, A → B → C must end where A → C does (27 triples). Over 74 sounding sung
words the loop closes within 10 ms for 84 % (before: 57) and 20 ms for 93 % (84), over 60 ms for 1 % (1); over 270 spoken ones
61 % (53), 78 % (69) and 11 % (10). Sung phrase starts, from the levels alone: 96 % within 20 ms (84), none over 50 ms (12 %). The
same in speech says little: its 15 "starts" are mostly breaths and clicks.

**The held-back pairs** (53, scored once more on 2026-12-26 with matcher and network fixed, `stray` still 50), within 20 ms / over
50 ms / joins per word, Tightness 100:

| | first matcher | now |
|---|---|---|
| Harmony, speech | 78.6 / 2.6 / 1.69 | 80.7 / 0.5 / 1.51 |
| Harmony, sung | 84.8 / 1.0 / 2.94 | 85.4 / 0.5 / 2.13 |
| Two people, speech (labels) | 62.9 / 12.5 / 2.81 | 62.9 / 12.3 / 2.42 |
| Two people, sung (labels) | 64.4 / 11.1 / 5.36 | 60.0 / 12.2 / 5.12 |

The first matcher's joins there already use the 40 ms lag.

**Known mistakes**, judged blind on spectrograms (Tightness 80, the listening kit's passages): "the" in take-sung-02 at 5.4 s is 50 to
80 ms early, and in real-sung-04 at 6.0 s a phrase starts 200 ms early, laid under the end of the lead's previous word. The first
matcher had both right. Each has a marked point next to it. "merrily" in take-sung-11 at 7.0 s is over 200 ms off in both.

**Tried and dropped:** 1 to 3 % of sung points stick to the search's edge, though hardly a word is that late. Asking more of a point
there (`pointCost` 8 → 16 … 1000) changed no figure beyond noise: they stand between words.

## Labels

Truth for two different takes comes from a speech aligner's word labels. Against known truth, on the same recording, they are off by
4 ms (median) and 12–13 ms (90th percentile); between two takes far more where a vowel runs into a sonorant. Of 15 words where matcher
and label disagreed by over 30 ms, judged blind on spectrograms, the matcher was right in 10. Old and new matcher agree within
20 ms on 212 of 234 words of one singer's two takes, yet score 74 and 66 % against the labels: below 20 ms those pairs measure the
labels. Judge by the exact pairs and the loop.
