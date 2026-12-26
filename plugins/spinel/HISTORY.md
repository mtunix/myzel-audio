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
