# Spinel: Project Plan

Beside this plan, read on demand: `DECISIONS.md` (the decision log, *Settled N*) and `HISTORY.md`
(full status entries).

> Plugin: **Spinel** (`Spnl`; working name, one web search on 2026-12-25, trademark registers not
> checked, *Open* 1) · Vendor: **Myzel Audio** · A plugin of the **third lane** (the tools)

Puts doubled vocals in time with the lead. Insert Spinel on the lead and on every double, press
**Learn**, play the section once, and from then on each double plays with its words where the lead's
are. **Tightness** says how much of the natural looseness may stay.

- **Learn once, then live.** Learn finds the timing; the session keeps it, and no audio. The double's
  own track is what plays, shifted.
- **Untouched between joins.** A double is moved in whole pieces, joined where its voice repeats
  itself. Between two joins every sample is the recording's (Settled 21).
- **Timing only.** No pitch, no level, no tone (Settled 2).

## Decisions

| Topic | Decision |
|---|---|
| Licence, framework | **AGPLv3**; JUCE 9, C++20, CMake + CPM, Catch2, from the repository root |
| Platforms, formats | **Linux first**; VST3, CLAP, LV2, no Standalone: it needs a host's timeline |
| Use | Sung or rapped doubles, harmonies and ad-libs that share the lead's words (Settled 1) |
| Roles | One plugin, **Lead** or **Double**; the first inserted is the Lead (Settled 4, 18) |
| Link | Shared memory between instances, as Calcite's (Settled 4) |
| Method | Learn a timing map, then play the live track through a look-ahead delay (Settled 3) |
| Matching | A small neural network of our own hears which moments are the same (Settled 25), then dynamic programming |
| Moving audio | Splices at whole pitch periods; Bungee compared and not used (Settled 21) |
| Sections that do not match | The user marks them; Spinel never decides it (Settled 8) |

## Controls

| Control | Where | What |
|---|---|---|
| Role | both | Lead or Double |
| Name | both | what the other Spinels call it |
| Follow | Double | which lead; a sole lead is picked by itself |
| Learn | Double | listens while the song plays, then works out the timing; one undo step (Settled 35) |
| Learn all | Lead | the same for every double that follows it |
| Tightness | Double | 0 untouched … 100 fully on the lead; default 80, which lets 15 ms stay |
| Range | Double | the largest shift: 100, 250 (default) or 500 ms; sets the latency |
| Keep, Remove, Leave alone | Double | settle a match, take one out, play a part as sung (Settled 33) |
| Clear edits | Double | drops all of these and the points moved or added |
| Bypass | both | keeps the latency; in the lead, every double's (Settled 34) |

Only Tightness and Bypass are automatable.

Looseness allowed at Tightness T (0 … 1): `60 ms · (1 − T) / T`, never under 4 ms. The other
candidate, Tightness as a share of each word's lateness, stays in the align tool (`--share`).

## Signal flow

```
Lead     in ──────────────────────────────► out   (bit-identical, no latency)
             └► mono ► shared memory, by song position

Double   in ─► history ─► read at song time + offset ─► out   (latency: Range + 40 ms)
             └► mono ► while learning
Learn    both monos ► analysis ► network ► matching ► points + room     (worker thread)
Plan     points + room + splice frames + Tightness ► joins              (worker thread)
```

## Quality gates

| Gate | Target | M0 |
|---|---|---|
| Word starts at Tightness 100 | 90 % within 20 ms of the lead | **missed on harmonies**, see below |
| Harm | a word already within 20 ms is not moved further out (over 20 ms and by more than 5) | 0.5 % of words at Tightness 100, 4.3 % at 80 (exact truth); see below |
| Tightness 0 | bit-identical, delayed | met (tool) |
| Joins | sounding joins whose sides correlate under 0.5: at most 0.25 a second on same-singer takes | 0.23 |

M0's figures, Tightness 100, words within 20 / 30 ms after rendering. The holdout half was scored
once, after the constants were fixed; the tuning half chose them, so it flatters.

| Pairs | Tuning half | Holdout (three parts) |
|---|---|---|
| One recording, known shifts, speech | 88 / 99 % | none in the holdout |
| the same, sung | 95 / 99 % | none in the holdout |
| the same as a harmony (+4 or −3 semitones), speech | none | 79 / 89, 82 / 97, 75 / 94 % |
| the same as a harmony, sung | see note | 76 / 92, 93 / 94, 86 / 93 % |
| Two people, speech | 67 / 82 % | 57 / 73, 61 / 77, 65 / 76 % |
| Two people, sung | 53 / 69 % | 56 / 69, 78 / 83, 58 / 72 % |
| One singer's two takes (all looked at) | 74 / 82 % | the same pairs in both |

**Harm**, measured after M1 on the tuning half (`score.py` over `SpinelAlign`), Tightness 100 / 80, of all words: one recording with
known shifts 0.5 / 4.3 % (395 words); two people, speech 8.1 / 11.1 % (422); two people, sung 6.2 / 6.9 % (144); one singer's
two takes 12.8 / 14.1 % (234). At 80 a word may end up to 15 ms off by design, so a small error more counts as harm. How much of the
last three is the labels' own error is not known.

**Now** (the network, Settled 25): 99 to 100 % of the matcher's points within 20 ms on the exact tuning pairs, 90 to 99 % of words after
planning, a quarter fewer sounding joins. The holdout, run once more: harmonies 80.7 % in speech and 85.4 % sung, so the gate is
**still missed** there. `src/dsp/match/NOTES.md`, *Measured*.

Two-person and two-take truths come from a speech aligner's labels, which are themselves unsure
where one vowel runs into the next (`src/dsp/match/NOTES.md`, *Labels*).

## Milestones

- **M0, prototype: done, go** (2026-12-26). `HISTORY.md`.
- **M1, the plugin: done** (2026-12-26): link, Learn, alignment, sessions, the generic window. `HISTORY.md`.
- **M2, the workbench editor: done** (2026-12-26). `HISTORY.md`, `src/ui/DESIGN.md`.
- **M3, manual, validation, host tests: done** (2026-12-26). `HISTORY.md`. 0.1.0 prepared for Myzel Audio 0.5.0, not yet published.
- **M4, a network for the matching, fewer joins: done** (2026-12-26). `HISTORY.md`.
- **M5, correcting and steering: done** (2026-12-26). Below, and `HISTORY.md`.
- **M6, changes noticed, and a window that says what to do: done** (2026-12-26). Settled 31 to 37, `HISTORY.md`.

## M5: correcting and steering

From a comparison with the market's usual aligner. Two halves, built side by side and reviewed together.

**A, the double's display** (`ui/TimingView`, `ui/SpinelController`, `Engine::plan`)

| | What | Done when |
|---|---|---|
| A1 | **Add a match by hand** (Settled 28): double-click beside the points, *Add a match here*, or A at the playhead. It lands on the line through that spot, so the timing stays until it is moved; reset takes it out again | added, dragged, undone, saved and reset, by mouse and keyboard |
| A2 | **Sung / Aligned** (Settled 29): a switch in the track row, or V. Aligned draws the double where it will be heard, from the plan that plays, with the lead's outline over it | the drawn shift equals the played one; Tightness and edits redraw it |
| A3 | **Matches to check** in the status, with their number and key; until now only the menu showed the way | the number falls as they are settled |
| A4 | **The view turns the page** when the playhead leaves it while playing, never while a drag lasts or when the user looks elsewhere | self-test |
| A5 | **Escape ends a drag** and puts the point back | self-test |

**B, the lead's window** (`dsp/link`, `plugin`, `ui/Parts`, the editor's lead half)

| | What | Done when |
|---|---|---|
| B1 | **Each double's Tightness in its row**, to be changed there (Settled 30) | the double's parameter follows, its window closed or in another process (tested with two processes) |
| B2 | **Tightness for all**, a knob beside Learn all: one value for every double; differing ones show as *mixed* until it is moved | one undo step in the lead brings every old value back |
| B3 | **Matches to check** per row, so the lead says which double to open | |

**Then:** one review by an agent that wrote none of it, manual, design notes and screenshots, the full gate, REAPER.

**Not in it:** ARA (a project of its own, after a first release), flexibility rules and pitch (Settled 2, 6).

## Settled

In `DECISIONS.md`.

## Open

1. Name: trademark registers by hand. Root `LEGAL.md` (local) has the open questions.
2. More listening, on the user's own songs. The first pass, on the listening kit, was good (Settled 23).
3. The word-start gate on harmonies.
4. Two projects at once: a lead in another host or project makes a new song's first Spinel a Double of it. Leads in the same
   process are no answer alone: a host may give each plugin its own process. Pressing Lead there offers a lead of its own first (Settled 36).
5. Bitwig, Ardour, plugins in separate processes, Windows, macOS.
