# Galena: References

The sources moved out of PLAN.md; the name screening is in the local `LEGAL.md`.
Read it when a citation points here.

### Name screening (2026-12-04, web only)

Moved to the local `LEGAL.md` at the repository root (kept out of the repository).

## References

- elphnt, **CLIP: A Creative Clipper For Ableton Live**, https://elphnt.io/store/clip/ (read
  2026-12-04): Ceiling ("pull down the Ceiling control to start shaving peaks"), peak-matched
  Auto Gain, Hard and Soft plus five creative modes, an Activity Scope. No ranges, oversampling
  or latency given on the page.
- Slate Digital, **Bus Clipper**, https://slatedigital.com/bus-clipper/ (read 2026-12-04): two
  stages, 2–16× oversampling with linear or minimum phase, a true-peak limiter at the end, Delta
  Listen. A reference for what a commercial clipper offers, not a target.
- J. D. Parker, V. Zavalishin, E. Le Bivic, *Reducing the Aliasing of Nonlinear Waveshaping Using
  Continuous-Time Convolution*, DAFx-16, 2016 (ADAA).
- S. Bilbao, F. Esqueda, J. D. Parker, V. Välimäki, *Antiderivative Antialiasing for Memoryless
  Nonlinearities*, IEEE Signal Processing Letters 24 (7), 2017.
- D. T. Yeh, *Digital Implementation of Musical Distortion Circuits by Analysis and Simulation*,
  PhD thesis, Stanford University, 2009: symmetric clippers give odd harmonics only; 8× as
  typically sufficient for hard clipping (cited in Basalt's references).
- F. Esqueda, S. Bilbao, V. Välimäki, *Aliasing Reduction in Clipped Signals*, IEEE Transactions
  on Signal Processing 64 (20), 2016 (polyBLAMP; abstract read): a candidate for Off in 1.1.
- Bilbao et al. 2017 above: formula checked numerically in M0, paper not read.
- **Survey of open-source clippers** (read 2026-12-04; NOTES, *Survey*): OpenClip Multiband (ADAA,
  1–64×, true-peak-safe ceiling, Delta), IronClip (hard clip, linear-phase FIR to 8×, Delta, auto
  gain), PeakEater (six functions, to 32×), LSP Clipper, Airwindows ClipOnly2 / ADClip8. The
  release text claims neither "first" nor "only", and no true peak.
- ITU-R BS.1770-5, Annex 2 (true-peak measurement), for *Open* 2.
