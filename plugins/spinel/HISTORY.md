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
