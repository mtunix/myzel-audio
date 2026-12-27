# Spinel: History

## M0, prototype (2026-12-26): go

`SpinelAlign` (`tools/align/`) runs the plugin's own analysis, matcher and planner on two WAV files.

- **Matching** reached 95–98 % of word starts within 20 ms where the truth is exact (the tuning half).
  Fitting the double's analysis to the lead's voice (five formant scalings) took sung harmonies there
  from 96 to 99 %.
- **The first planner** cut after every small wobble: 22 joins a second, one a second of them poor. One
  search over the whole take, weighing lateness against how audible a join is, brought that to 7–8
  and 0.23 on same-singer takes. Set too cautious it lost accuracy (exact speech from 89 to 66 %), so
  the balance was swept; the constants are in `edit/Plan.h`.
- **Bungee** on the same points: Settled 21.
- **The holdout** was scored once, with the constants fixed. It holds every pitch-shifted speech pair
  and no unshifted one, so it is the harder half by construction.
- Judged by measurement. Nobody has listened yet; the kit is `m0/listen/` in the local cache.

Test material, none of it in the repository: VCTK 0.92 and VocalSet (both CC BY 4.0).

## M1, the plugin (2026-12-26)

- **Built:** the link (`src/dsp/link`), the streaming analysis (byte-identical points and plan to M0's on
  take-sung-13), the live player, the worker, sessions. The window is JUCE's generic one.
- **Shared memory** moved out of Calcite into `common/link`. All 79 Calcite cases pass; its sources only delegate.
- **Tests:** 16 cases. One found a real fault: the first join after a section left alone began its fade up to 6 ms inside it.
  Joins now keep half the longest fade away (`edit/Plan.cpp`).
- **REAPER 7** (VST3, headless, dummy audio, private config; Learn all pressed through the segment by a helper, since Learn is no
  parameter): learned during live playback, saved, reopened, rendered offline. One pair with known truth, 20 words, Tightness 80:
  median distance 91 ms before, 15.5 ms after (the looseness Tightness 80 allows is 15 ms), signed median -3.4 ms, so the
  host's latency compensation puts no offset in the match. The same figures as `SpinelAlign` offline, and with the double's track
  above the lead's. The worst word stays 74 ms off, offline too: the matcher's error, not the host's.
- A render started mid-take equals the whole render from 35 ms in; before that the material was never played to the plugin.
- **Not covered:** a live loop or seek in REAPER (the tests drive both), other hosts, other formats, macOS, Windows.

## M2, the workbench editor (2026-12-26)

- **Built:** one window for both roles (`src/ui/DESIGN.md`): the timing display with draggable matches and parts left alone, the
  lead's list of doubles, the manual's sections in the help card. Parameters and edits share one undo history.
- **Self-test:** 99 checks in both themes, run six times in a row without a failure. It found an undo that did not reach the
  parameters (now `ParameterUndoRecorder`, as the siblings).
- **Looked at:** 17 scenes, both roles, both themes, 640 × 360 to 1400 × 700. Fixed from the pictures: advice cut short at the
  minimum size, labels cut at the display's edge, Learn looking active while disabled, one hint for every empty state.
- A full repaint of the double's window takes 2.4 ms warm at 860 × 460.
- **Not covered:** a screen reader, a real mouse in a host.

## M3, validation (2026-12-26)

- **pluginval 1.0.4** at strictness 10: the VST3 and the LV2 pass.
- **clap-validator 0.4.1**: 44 tests, 32 pass, 11 skipped, none fail, one warning (`state-invalid-random`, the wrapper's, as the
  siblings'). It first failed `state-reproducibility-binary`: loading added an empty name. The session is now saved in one fixed
  order without empty properties, with a test.
- **REAPER 7**, headless with the windows open, each of VST3, CLAP and LV2: Learn all during playback, a one-second loop for four
  seconds, a seek while playing; the double stays "Learned" throughout, and removing both plugins frees their slots.
- **Package:** `tools/package.sh spinel` makes the tarball.
- **Gate:** every target and test of Spinel and Calcite, the two plugins that compile a file this work changed. The other plugins
  were configured, not rebuilt.
- Registered as in development (README, CLAUDE.md, NOTICE). Not in the installers, the changelog or the website.
- **Found by accident:** REAPER run beside pluginval learned nothing, since pluginval's instance held the user's one Lead and both of
  REAPER's became its Doubles. Alone, the final build gives M1's figures again (91 ms before, 15.5 after). PLAN.md, *Open* 4.

## M4, the network and fewer joins (2026-12-26)

After the maintainer's listening pass on the kit ("quite good"; wanted: more precise, fewer artefacts, a model).

- **Joins up to 40 ms** (Settled 24), priced by their louder side. **The network** (Settled 25) and **room** (Settled 26).
- **Tried and dropped:** ready-made speech models, learning from real pairs, the first matcher's distance beside the network's.
- **The measuring was wrong too.** The labels on real pairs understated the first matcher, and a first set of resynthesised pairs
  flattered the network. New: resynthesised pairs with honest held notes, and two tests without labels (`src/dsp/match/NOTES.md`).
- **Speed:** after Learn, a 3-minute song is matched in about 2 s and planned in 2 to 3 s (i7-7700K, busy).
- **Tests:** the network's file, its reach, matching at three rates, room and edits, the 40 ms lag.
- **Matches to check** (Settled 27): dashed lines, N steps through them. On real voices other words are marked four to ten times as
  often as the same ones; a wrong match of the same words is marked about half the time.
- **Gate:** 111 tests of Spinel and Calcite, 102 editor checks, pluginval 10 (VST3, LV2), clap-validator (32 pass, 11 skipped, one
  warning as before). REAPER 7: learned, saved, reopened, rendered; loop and seek in VST3, CLAP and LV2. Its pair with known truth:
  91 ms before, 16.0 after (first matcher 15.5), the worst word 49 ms off (74).
- **The kit's ten passages**, Tightness 80, by the labels: mean 31 → 29 ms, words over 50 ms off 25 → 21 of 178, joins 679 → 465.
  Better in most, not in all (`src/dsp/match/NOTES.md`, *Known mistakes*). The blind A/B kit awaits the maintainer's ears.

## M5, correcting and steering (2026-12-26)

From a comparison with the market's usual aligner. PLAN.md, *M5* has the parts; Settled 28 to 30 the decisions.

- **The double's window:** matches added by hand, *Sung / Aligned*, matches to check in the status, a view that follows, Escape.
- **The lead's window:** each double's Tightness, one knob for all, matches to check per double. The link's layout is version 2.
- **The review** (an agent that wrote none of it) found nine defects, most shown by running them. Fixed: the selection and a drag went by place in
  the list and could act on another match; a match set by hand could vanish 30 ms from its neighbour, or under a narrower Range; the playhead
  and A stood ahead of what is heard by the latency; a window closed or a session loaded during a drag; a lead's request beating a loaded
  session; the view not following after a stop; *Aligned* while bypassed; a slow drag passing over matches. Left as it is: a match moved over
  80 ms on both sides (`src/ui/DESIGN.md`, *Known*).
- **Found on the way:** a learned double that was a lead for a while said "Not learned".
- **Gate:** 121 tests of Spinel and Calcite (one skipped: CalciteTap's LV2 bypass), 198 editor checks, pluginval 10 (VST3, LV2),
  clap-validator (32 pass, 11 skipped, one warning as before). REAPER 7: learned, saved, reopened and rendered, 91 ms before, 16.0 after,
  the worst word 49 ms off, as in M4; loop and seek in VST3, CLAP and LV2, each obeying a Tightness asked for from another process.

## M6, changes noticed, and a window that says what to do (2026-12-26)

From a critique of the M5 windows with songs of real length, on a prototype first. Settled 31 to 37.

- **Found by the critique:** with another lead playing, a double was still moved in 110 of 111 moments and nothing said so; *Changed* showed only
  while the changed spot played; Bypass in the lead did nothing; pressing Lead in a double made two leads, and every double followed none;
  a three-minute song drew as a solid block of lines; a match could be settled only by moving it; a muted lead was noticed after the song.
- **Built:** `learn::Watch` on both tracks; the lead's Bypass; Swap; Keep and Remove, saved; Learn as an undo step; the song's curve, the strip,
  the row over the display, live levels while listening; every new action by key. The link's layout is version 3, the session's stays 1.
- **Measured** (the shipped code on the tuning half of the pairs, `src/dsp/learn/NOTES.md`): a part moved by 20 to 50 ms noticed in 108 of 108, a
  part sung again in 35 of 36, no false mark on the same take, plain, driven or compressed 4:1.
- **On the way:** a plan for three minutes takes 1.5 to 2 s on a busy machine, and the lead's Bypass waited for it. The audio thread now reads
  the lead's flag itself.
- **An older fault, found in REAPER:** the shared ring gave out audio of the pass before when the host rendered the double ahead of the lead. In
  the new test a lead edited between two passes was learned with a quarter of the old take's levels, and *Changed* came and went a pass late. Every
  frame now carries when it was written (`src/dsp/link/NOTES.md`, *The ring's tags*). Learn also waits for a lead that begins after its double.
- **Gate:** 50 test cases, 227 self-test checks, pluginval 10 (VST3, LV2), clap-validator (32 pass, 11 skipped, one warning as before). REAPER 7: a lead
  moved by 50 ms is reported, and no longer once it is back; a muted lead is no change; Bypass in the lead reaches the double and lets go; learned, looped
  and sought in VST3, CLAP and LV2. The render is M5's: 91 ms before, 16.0 after.
- **Not covered:** other hosts, macOS, Windows, a real session, two projects in one host. How it sounds is still to be judged by ear.

## Sessions restored on any thread (2026-12-27, issue #101)

- **Before:** a restore on a host's thread wrote the live tree and replaced the lead's endpoint while the message thread used both. The new stress test
  crashed the old code; an undo step or a drag from before the restore changed the restored timing; two restores at once mixed their parameters.
- **Now:** `src/plugin/NOTES.md`, *Restoring on any thread*. Ten test cases, `[restore]`: seven of them passed on the old code too and guard what holds.
- **ThreadSanitizer** (GCC 15, the `[restore]`, `[roles]`, `[link]`, `[learn]`, `[state]` and `[edits]` cases) found one fault more: a restore dropped
  the lead's waiting request through an endpoint a role change could be deleting. No report since. For such a build `dsp/net/Net.cpp` is compiled
  without the sanitizer and the allocation counter left out: `target_clones` resolves before the sanitizer has started, and the program crashes.
- **Gate:** Spinel's suite, 227 self-test checks, pluginval 10 (VST3, LV2), clap-validator as before. *Not covered:* a host that restores off its
  message thread, Windows, macOS.

## Typed text (2026-12-27, issue #103)

- The shared readers and checks (Settled 39). Before, text without a number set Tightness to 0, "-5" to 5, and any other spelling of a Range chose
  100 ms. IDs, ranges, defaults and saved values are unchanged.
- **Gate:** Spinel's suite with three new `[parameters]` cases, 228 self-test checks, pluginval 10 (VST3, LV2), clap-validator as before.

## A different lead (2026-12-27)

- **Before:** of 20 synthetic leads that shared nothing with the learned one, 5 passed unnoticed, and most were marked in part only. One real singer's
  second take was marked over 38 %, so the windows asked to learn one part of a lead that was new throughout.
- **Now:** Settled 40; `src/dsp/learn/NOTES.md`, *Another take*: 92 % of such a take, nothing more marked under ordinary effects. Sessions are unchanged.
- **Gate:** Spinel's suite with two `[watch]` cases more, 230 self-test checks, pluginval 10 (VST3, LV2), clap-validator as before. *Not covered:* a host,
  a real session.
