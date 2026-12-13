# Basalt: References

The sources moved out of PLAN.md; the name screening is in the local `LEGAL.md`.
Read it when a citation points here.

### Name screening (2026-11-17)

Moved to the local `LEGAL.md` at the repository root (kept out of the repository).

## References

Gathered 2026-11-16 by four research passes: dynamics literature, the reference units, saturation and
antialiasing, and the open-source survey. Each item was opened or has a publisher, Crossref or AES
e-library record. Marks:

- **(read):** the full text was read.
- **(abstract only):** only the abstract was read.
- **(record only):** only the bibliographic record was seen.

JAES papers before 2015 have no DOIs, so their AES e-library number is given. aes.org and dafx.de
blocked automated fetches, so several AES and DAFx items are "record only" until M0 reads them. M0
(2026-11-17) re-read Giannoulis 2012 and 2013 (the authors' copies), Parker et al. 2016 and Kahles et
al. 2019 in full, and added the items marked M0.
Cite, never copy text, figures or incompatibly licensed code. Manuals are cited by maker, model,
document number and revision. Links go only to the maker's own site, never to third-party scan hosts
(Viridian's rule and the root `NOTICE`).

**Compressor design: the engine**

- D. Giannoulis, M. Massberg, J. D. Reiss, *Digital Dynamic Range Compressor Design—A Tutorial and
  Analysis*, JAES 60(6), 399–408, June 2012, AES e-lib 16354 (read; re-read in full in M0): what Basalt takes:
  - the soft knee (eq. 4);
  - the detector taxonomy and its artefacts: the decoupled detector's release ≈ τA + τR, and the
    branching detector's plateaus and slope discontinuity;
  - the recommendation of a smooth decoupled detector in the log domain after the gain computer;
  - feed-forward vs feedback (§3.1): feedback has no look-ahead and no ∞:1, and the digital feedback
    of §3.1.1 / eq. 18.
- D. Giannoulis, M. Massberg, J. D. Reiss, *Parameter Automation in a Dynamic Range Compressor*, JAES
  61(10), 716–726, Oct. 2013, AES e-lib 16965 (read; re-read in full in M0): crest-factor auto attack and release, auto
  knee, and two auto make-up methods compared with listeners (*Auto Gain*). An erratum to eq. 3 was
  posted Feb. 2014 (not seen).
- G. W. McNally, *Dynamic Range Control of Digital Audio Signals*, JAES 32(5), 316–327, May 1984,
  AES e-lib 4505 (abstract only): zipper noise and adaptive smoothing of the gain signal.
- E. F. Stikvoort, *Digital Dynamic Range Compressor for Audio*, JAES 34(1/2), 3–9, Jan./Feb. 1986,
  AES e-lib 5287 (abstract only): an early feed-forward design with independent attack, release and
  static curve.
- P. Hämäläinen, *Smoothing of the Control Signal Without Clipped Output in Digital Peak Limiters*,
  Proc. DAFx-02, Hamburg, 195–198, 2002 (abstract only): look-ahead gain smoothing without overshoot.
- J. D. Reiss, A. McPherson, *Audio Effects: Theory, Implementation and Application*, CRC Press,
  2014, ISBN 978-1-4665-6028-4, doi:10.1201/b17593. Ch. 6 *Dynamics Processing*, 156–181,
  doi:10.1201/b17593-9 (record only). A 2nd edition (2026, doi:10.1201/9781003593942) exists.
- P. Dutilleux, K. Dempwolf, M. Holters, U. Zölzer, *Nonlinear Processing*, ch. 4 of U. Zölzer (ed.),
  *DAFX: Digital Audio Effects*, 2nd ed., Wiley, 2011, 101–138, ISBN 978-0-470-66599-2,
  doi:10.1002/9781119991298.ch4 (record only).
- U. Zölzer, *Dynamic Range Control*, ch. 7 of *Digital Audio Signal Processing*, 2nd ed., Wiley,
  2008, 225–239, ISBN 978-0-470-99785-7, doi:10.1002/9780470680018.ch7 (record only).
- D. Lemire, *Streaming Maximum-Minimum Filter Using No More than Three Comparisons per Element*,
  Nordic Journal of Computing 13(4), 328–339, 2006, arXiv:cs/0610046 (abstract only; M0): the
  running maximum for the look-ahead window.
- MathWorks, Audio Toolbox documentation, *Dynamic Range Control* (read; M0): attack and release as
  10–90 % times, cited only to contrast with Basalt's 63 % definition.

**Feedback topology and detector time constants**

- F. Floru, *Attack and Release Time Constants in RMS-Based Compressors and Limiters*, AES 99th
  Convention, preprint 4054, 1995, AES e-lib 7712 (read; copy on thatcorp.com): time- and
  frequency-domain models of the RMS detector.
- F. Floru, *Attack and Release Time Constants in RMS-Based Feedback Compressors*, AES 104th
  Convention, preprint 4703, 1998 (read; copy on thatcorp.com); journal version JAES 47(10), 788–804,
  Oct. 1999, AES e-lib 12090 (abstract only): ratio = loop gain + 1 (eqs. 45–46), and the loop
  dividing the time constant by the ratio.
- J. S. Abel, D. P. Berners, *On Peak-Detecting and RMS Feedback and Feedforward Compressors*, AES
  115th Convention, paper 5914, Oct. 2003, AES e-lib 12380 (abstract only): feedback as feed-forward
  with a level-dependent time constant.
- O. Kröning, K. Dempwolf, U. Zölzer, *Analysis and Simulation of an Analog Guitar Compressor*, Proc.
  DAFx-11, Paris, 205–208, 2011 (read): the delay-free loop broken with a one-sample delay.
- THAT Corporation, *Design Note 01A: The Mathematics of Log-Based Dynamic Processors*, doc. 600047
  rev. 02, 2009, https://thatcorp.com/datashts/dn01A.pdf (read): ratio maths for feed-forward and
  feedback layouts.

**Reference units: VCA**

- THAT Corporation, *2180 Series Blackmer Pre-Trimmed IC VCAs*, doc. 600029 rev. 02, 2008,
  https://thatcorp.com/datashts/THAT_2180-Series_Datasheet.pdf (read): exponential gain law
  (−6.1 mV/dB), > 120 dB range.
- THAT Corporation, *2252 IC RMS-Level Detector*, doc. 600032 rev. 03,
  https://thatcorp.com/datashts/THAT_2252_Datasheet.pdf (read; part discontinued): a log RMS detector
  with one time constant. Attack and release "are locked in relationship".
- THAT Corporation, *THAT4301 Analog Engine Dynamics Processor*, doc. 600069 rev. 10, 2017,
  https://thatcorp.com/datashts/THAT_4301_Datasheet.pdf (read; not for new designs, the 4305
  succeeds it): a Blackmer VCA, a log RMS detector and three op-amps.
- THAT Corporation, *Design Note 00A: Basic Compressor/Limiter*, doc. 600135 rev. 01, 2009,
  https://thatcorp.com/datashts/dn00A.pdf (read): hard- and soft-knee feed-forward designs, ≈30 ms
  RMS integration.
- Solid State Logic, *XLogic G-Series Stereo Compressor Owner's Manual*, 82S6XL051A, rev. 0A, June
  2005 (read),
  and *500 Series G Comp Module User Guide*, rev. 2.0, June 2020 (read), both on
  solidstatelogic.com: the attack, release and ratio steps, peak detection, stereo dominant.
- dbx, *160A Compressor/Limiter* specification sheet (read; a dealer's copy, so no link): true RMS,
  program-dependent attack, 125 dB/s release, the soft knee (OverEasy®, a registered mark).
- Solid State Logic, *THE BUS+ User Guide*, rev. 1.1, April 2022, on solidstatelogic.com (read in
  M0: the bus-compressor sections and specifications): Auto as two stages, 100 ms and 12 s, the Auto
  of every SSL bus compressor (Auto 2 50 ms / 6 s); a feedback loop inside a side chain fed from a
  feed-forward position; THAT 2181 VCAs.
- THAT Corporation, *THAT4305 Analog Engine Dynamics Processor*, doc. 600067 rev. 02, 2015, on
  thatcorp.com (read in M0: the detector and the feed-forward and feedback topologies): a typical
  32 ms RMS constant; feedback limited to about 20:1, its loop shortening the attack as the ratio
  rises.

**Reference units: FET**

- Universal Audio, *Model 1176LN Solid-State Limiting Amplifier* manual, P/N 65-00046, 2009 (read; a
  dealer's copy; read in full in M0, with the partial schematic, Figure 5): 20–800 µs attack,
  50–1100 ms release, ratios 4/8/12/20 with the threshold rising, all-buttons between 12:1 and 20:1,
  the side chain taken after the gain reduction (p. 31).
- Universal Audio, *Model 2-1176 Dual 1176LN Limiting Amplifier* manual, P/N 65-00047 (read in M0:
  the front panel and the all-buttons section): the ALL position.
- UREI, *Model 1178 Dual Peak Limiter* manual, 1980 (read: §1–§4; the schematic, Figure 6-2, not
  read): theory of operation, with the side chain taken from the preamp output after the FET (§4.4);
  the threshold at −30, −26, −25, −24 dB ±2 dB for 4, 8, 12, 20:1 and the release defined on 63 %
  recovery (specifications, p. 2).
- E. Gerat, F. Eichas, U. Zölzer, *Virtual Analog Modeling of a UREI 1176LN Dynamic Range Control
  System*, AES 143rd Convention, paper 9852, Oct. 2017, AES e-lib 19249 (abstract only): a grey-box
  model fitted to a circuit clone.
- F. Eichas, E. Gerat, U. Zölzer, *Virtual Analog Modeling of Dynamic Range Compression Systems*, AES
  142nd Convention, paper 9752, May 2017 (record only).

**Reference units: Opto**

- Universal Audio, *Model LA-2A Leveling Amplifier* manual, P/N LA2A-M01 rev. 1.3 (read): "very fast" attack, ≈0.06 s to 50 % and 0.5–5 s to full release depending on
  previous reduction, the 40–80 ms half-resistance drop, a feed-forward side chain, Compress/Limit
  without figures. Figures 3 (p. 7) and 5 (p. 9) show the side chain fed in parallel; p. 11 calls
  the unit "feed-back style", contradicting them (M0).
- Advanced Photonix, *NSL-32SR2 Optocoupler* datasheet, rev. 12-02-15 (read; mirror): resistance vs.
  current, rise ≈5 ms to 63 %, decay 5 ms typical to 100 kΩ after 16 mA is removed (legible in M0),
  ≤ 40 Ω at 20 mA, 140 Ω typical at 1 mA.
- Excelitas, *Low Cost Axial Vactrols VTL5C9, 5C10* datasheet, catalogue pp. 55–56 (read;
  distributor's copy): turn-on to 63 % 4.0 and 1.0 ms typical; decay to 100 kΩ
  50 ms (5C9) and 1.5 s (5C10) max, specified after 24 h light adaptation (light history).
- F. Eichas, U. Zölzer, *Modeling of an optocoupler-based audio dynamic range control circuit*, Proc.
  SPIE 9948, 99480W, 2016, doi:10.1117/12.2235686 (record only).
- J. Parker, S. D'Angelo, *A Digital Model of the Buchla Lowpass-Gate*, Proc. DAFx-13, Maynooth, 2013
  (abstract only; pages unverified): a vactrol model.
- A. Wright, V. Välimäki, *Grey-Box Modelling of Dynamic Range Compression*, Proc. DAFx20in22,
  304–311, 2022, CC BY (read): an LA-2A-type feed-forward model on the SignalTrain data;
  Compress-mode curves at 2–4:1 hard-knee or 5–10:1 with a 19–27 dB knee (Fig. 7); learned attack
  3.6–14 ms, release 63.5 and 78.8 ms (Fig. 8).
- C. J. Steinmetz, J. D. Reiss, *Efficient Neural Networks for Real-Time Modeling of Analog Dynamic
  Range Compression*, AES 152nd Convention, paper 10596, 2022, arXiv:2102.06200 (abstract only):
  background only, since Basalt fits no neural models.
- R. Simionato, S. Fasciani, *Modeling Time-Variant Responses of Optical Compressors With Selective
  State Space Models*, JAES 73(3), 144–165, 2025, doi:10.17743/jaes.2022.0194 (abstract only):
  background on the opto's time variance.

**Reference units: Vari-mu**

- Fairchild Recording Equipment Corp., *Instruction Manual, Model 670 Stereo Limiter*, December 1959,
  feature page DS-670-659, with the *670 Dual Limiter Schematic*, drawing A-96039 (last digit
  uncertain in the scan); its *Input vs. Output Curves* graph dated December 1959 (superseding March
  1959), the IM graph 3/59 (read, every page from the images in M0; archive copy), and *Technical
  Bulletin Model 660, 670* (read):
  six time-constant positions, two or three of them automatic (the manual and the bulletin differ),
  0.2/0.4 ms attack (the cover says 1/10 000 s, the bulletin 1/5 000 s), 8 × 6386.
- Manley Laboratories, *Stereo Variable-Mu Limiter/Compressor Owner's Manual* (read; a third-party
  copy): 25/50/70 ms attack, 0.2–8 s release, 1.5:1 soft and 4:1 Limit rising to 20:1 above 12 dB;
  the gain-control chain called a feedback circuit (p. 10).
- JJ Electronic, *6386 LGP* datasheet (read; a distributor's copy): a twin triode with "exponential
  transfer characteristics", μ = 18, transfer tested at −2 … −30 V grid; the transfer graph read in
  M0.
- P. Raffensperger, *Toward a Wave Digital Filter Model of the Fairchild 670 Limiter*, Proc. DAFx-12,
  York, 2012 (abstract only; the archive lists the title as *A Wave Digital Filter Model…*, pages
  unverified): a 6386 model. His GPL code (zam-plugins' ZamChild670) offers feed-forward and feedback.
  Read, never copied.

**Reference units: Diode bridge and PWM (1.1)**

- AMS Neve, *33609/N Dual Compressor / Limiter User Manual*, 527-409 issue 1.0, 2015, on ams-neve.com
  (read), and *33609/J Technical
  Handbook*, 527-149 issue 3, 2002 (read): times, ratios, the progressive knee, the
  auto releases (they differ between /N and /J), side chains after the bridge.
- C. V. Pines, *Real-Time Virtual Analog Modelling of Diode-Based VCAs*, Proc. DAFx25, Ancona, 2025,
  on dafx25.dii.univpm.it (skimmed): cites the 2254/E (schematic B185/A, 1974) and the 33609/J.
- EMT, *PDM-Compressor EMT 156 / 156 TV* manual, March 1978 (read, poor OCR; archive copy; the panel
  drawings and their release scales are illegible): pulse-duration modulation, the attack and release
  figures, the two auto-release rules.

**Upward: prior art** (M0; the manual pages only, no code read)

- LSP Project, *Compressor* plugin manual, lsp-plug.in (LSP Plugins, LGPL-3.0) (read: the manual
  page): its upward mode holds a constant boost below the boost threshold.
- ZL-Audio, *ZL Compressor* manual, zl-audio.github.io (AGPL-3.0 per its README) (read: the manual
  page and the README): Inflate is its upward mode, returning to the unprocessed signal below its
  Floor.

**Character: saturation**

- J. Pakarinen, D. T. Yeh, *A Review of Digital Techniques for Modeling Vacuum-Tube Guitar
  Amplifiers*, Computer Music Journal 33(2), 85–100, 2009, doi:10.1162/comj.2009.33.2.85 (read): how
  symmetry and asymmetry set the harmonics, bias shift with level (Warm).
- N. Koren, *Improved Vacuum Tube Models for SPICE Simulations*, Glass Audio 8(5), 18, 1996 (read;
  the author's reprint; an erratum gives no. 6): the triode equation.
- D. T. Yeh, *Digital Implementation of Musical Distortion Circuits by Analysis and Simulation*, PhD
  thesis, Stanford University, 2009 (read): symmetric clippers give odd harmonics only; 8×
  oversampling as typically sufficient for hard clipping.
- D. T. Yeh, J. S. Abel, J. O. Smith, *Simulation of the Diode Limiter in Guitar Distortion Circuits
  by Numerical Solution of Ordinary Differential Equations*, Proc. DAFx-07, Bordeaux, 2007 (read; pages
  unverified): the symmetric diode clipper (Edge).
- M. Holters, U. Zölzer, *Circuit Simulation with Inductors and Transformers Based on the
  Jiles-Atherton Model of Magnetization*, Proc. DAFx-16, Brno, 55–60, 2016 (read): saturation growing
  as frequency falls (Iron).
- J. Mačák, *Real-time Digital Simulation of Guitar Amplifiers as Audio Effects*, PhD thesis, Brno
  University of Technology, 2012 (read): output-transformer distortion below ≈120 Hz, hysteresis
  adding little, and the ABX result.
- M. van der Veen, *Signal Level and Frequency Dependant Losses Inside Audio Signal Transformers and
  How to Prevent Those*, AES 130th Convention, paper 8360, 2011 (read): B = √2·V / (2π·f·N·A).
- B. Whitlock, *Audio Transformers*, ch. 11 of G. Ballou (ed.), *Handbook for Sound Engineers*, Focal
  Press, 3rd/4th ed. (record only).

**Character: antialiasing**

- J. D. Parker, V. Zavalishin, E. Le Bivic, *Reducing the Aliasing of Nonlinear Waveshaping Using
  Continuous-Time Convolution*, Proc. DAFx-16, Brno, 137–144, 2016 (read; re-read in M0). What
  Basalt takes:
  - first-order ADAA, with log cosh as tanh's antiderivative (Basalt runs second order, below);
  - the ill-conditioning fallback (§2.3);
  - the half-sample delay and its low-pass effect (§4, eq. 17), and removing the delay (§6);
  - Table 1: 4× with ADAA matching 12× without.
- S. Bilbao, F. Esqueda, J. D. Parker, V. Välimäki, *Antiderivative Antialiasing for Memoryless
  Nonlinearities*, IEEE Signal Processing Letters 24(7), 1049–1053, 2017,
  doi:10.1109/LSP.2017.2675541 (abstract only; the open copy was not reachable in M0): second-order
  ADAA, which Basalt uses in the form usually quoted, its linear response and accuracy checked in
  `src/dsp/character/NOTES.md`.
- S. Bilbao, F. Esqueda, V. Välimäki, *Antiderivative Antialiasing, Lagrange Interpolation and
  Spectral Flatness*, IEEE WASPAA 2017, 141–145, doi:10.1109/WASPAA.2017.8170011 (abstract only):
  designing out ADAA's droop.
- M. Holters, *Antiderivative Antialiasing for Stateful Systems*, Proc. DAFx-19, Birmingham, 2019
  (read; pages unverified); extended in Applied Sciences 10(1), 20, 2020, doi:10.3390/app10010020
  (read): the midpoint fallback (eq. 4), 2× oversampling against the delay and droop, and the
  1.5-sample loop delay for stateful paths (Iron, if built as a flux state).
- D. Albertini, A. Bernardini, A. Sarti, *Antiderivative Antialiasing Techniques in Nonlinear Wave
  Digital Structures*, JAES 69(7/8), 448–464, 2021, doi:10.17743/jaes.2021.0017 (abstract only;
  the DAFx2020 version read): delay compensation, and 2× with ADAA matching 6× without on a diode
  clipper.
- P. P. La Pastina, S. D'Angelo, L. Gabrielli, *Arbitrary-Order IIR Antiderivative Antialiasing*,
  Proc. DAFx20in21, 9–16, 2021, doi:10.23919/DAFx51585.2021.9768266 (abstract only): the upgrade
  path.
- J. Kahles, F. Esqueda, V. Välimäki, *Oversampling for Nonlinear Waveshaping: Choosing the Right
  Filters*, JAES 67(6), 440–449, 2019, doi:10.17743/jaes.2019.0012 (read; re-read in M0 from Aalto's
  CC BY copy): the aliasing metric (ideal harmonics resynthesised and subtracted, the residual as
  A-weighted noise-to-mask ratio, audible above −10 dB).
- H.-M. Lehtonen, J. Pekonen, V. Välimäki, *Audibility of Aliasing Distortion in Sawtooth Signals and
  Its Implications for Oscillator Algorithm Design*, JASA 132(4), 2721–2733, Oct. 2012,
  doi:10.1121/1.4748964 (abstract only; M0): listening tests at 60 dB SPL and 44.1 kHz behind the
  A-weighted noise-to-mask ratio; its masking model not read.
- K. Brandenburg, *Evaluation of Quality for Audio Encoding at Low Bit Rates*, AES 82nd Convention,
  preprint 2433, 1987 (record only; M0, from Kahles et al.'s references): the noise-to-mask ratio.

**Loudness**

- ITU-R BS.1770-5 (11/2023), *Algorithms to measure audio programme loudness and true-peak audio
  level* (record only; in force; a draft revision of 2026-08 is unpublished).
- EBU R 128 (2023), v5.0 (front matter read); EBU Tech 3341 v4.0, Nov. 2023 (read): Momentary
  0.4 s and Short-term 3 s windows for the meters.

**Test material** (M0; `tools/corpus/README.md`, `tests/corpus/ATTRIBUTION.md`)

- T. McKenzie, E. Moliner, A. Wright, *AlbumDB: A multitrack dataset of a ten-song album with stereo
  and immersive 7.1.4 masters*, v1.0, Zenodo, 2026, doi:10.5281/zenodo.19683001, CC BY 4.0 (the
  record and the data; the paper, AES 160th Convention, May 2026, record only): Basalt's main music
  source.
- H. E. Pedroza Villalobos, T. Taheri, W. Abreu, R. Corey, I. R. Roman, *Guitar-TECHS: An Electric
  Guitar Dataset Covering Techniques, Musical Excerpts, Chords and Scales Using a Diverse Array of
  Hardware*, Proc. ICASSP 2025, doi:10.1109/ICASSP49660.2025.10887996 (record only); data: Zenodo
  record 14963133, 2025, CC BY 4.0: electric guitar as DI and miked amp. The record warns of up to
  100 ms of misalignment between its signals.
- Q. Xi, R. M. Bittner, J. Pauwels, X. Ye, J. P. Bello, *GuitarSet: A Dataset for Guitar
  Transcription*, Proc. ISMIR 2018 (record only); data doi:10.5281/zenodo.3371780, v1.1.0, CC BY 4.0:
  acoustic guitar, full tier only.
- J. Yamagishi, C. Veaux, K. MacDonald, *CSTR VCTK Corpus: English Multi-speaker Corpus for CSTR Voice
  Cloning Toolkit* (version 0.92), University of Edinburgh, CSTR, 2019, doi:10.7488/ds/2645, CC BY 4.0
  (the licence from the DataShare record): read speech.

**Category reference**

- FabFilter, *Pro-C 3 Help: Style and Character*,
  https://www.fabfilter.com/help/pro-c/using/styleandcharacter (read): 14 styles in three groups
  described as behaviours and topologies, no unit named; Character Off/Tube/Diode/Bright, Drive,
  Pre/Post (Post default), Drive reverse-linked to Threshold, the direction not stated (re-read in
  M0). Released 2026-01-15 (FabFilter news).

**Open-source survey** (2026-11-16; the licence read in each repository's LICENSE/COPYING; read
for behaviour, never copied)

| Project | Licence | Formats | State | Relevant to Basalt |
|---|---|---|---|---|
| ZL Compressor (ZL-Audio), github.com/ZL-Audio/ZLCompressor | AGPL-3.0 | VST3, LV2, AU, Standalone (no CLAP) | v0.6.1, 2026-09 | Modern resizable UI, curve, analyser, side-chain EQ, M/S, look-ahead, upward (Inflate), styles Clean/Classic/Optical/Vocal, make-up learn |
| Multi-Comp (Dusk Audio, ex Luna Co.), github.com/dusk-audio/dusk-audio-plugins | GPL-3.0 (the website says GPL-2.0, the file says 3) | VST3, LV2, CLAP, AU | v1.3.9, 2026-10, "legacy collection" | Eight models (opto, FET, VCA, bus, digital, multiband), hardware-knob UI, no curve, no upward |
| LSP Compressor and Dynamics Processor, github.com/lsp-plugins/lsp-plugins | LGPL-3.0 | CLAP, LV2, VST2, VST3, LADSPA, JACK | 1.2.37, 2026-11 | Feed-forward/feedback, peak/RMS/LPF/SMA detectors, upward and boost, curve and history; lab-like UI |
| Calf compressors, github.com/calf-studio-gear/calf | LGPL-2.1 | LV2, LADSPA, JACK | maintenance | Curve; GTK2 skeuomorphic |
| x42 darc, github.com/x42/darc.lv2 | GPL-3.0 | LV2, JACK | v0.7.4, 2026-09 | Loudness-constant make-up; minimal UI |
| ZamComp / ZamCompX2 / ZaMultiComp, github.com/zamaudio/zam-plugins | GPL-2.0 | LV2, LADSPA, VST2, VST3, CLAP, AU, JACK | 4.5, 2026-04 | Side-chain input; dated UI. ZamChild670 is a 670-type model |
| Airwindows (Pressure, Pop, ButterComp, Logical, …), github.com/airwindows/airwindows | MIT | VST2/AU per plugin; Consolidated adds CLAP/VST3/LV2 | daily | Many single-character compressors, generic UI |
| master_me, github.com/trummerschlunk/master_me | GPL-3.0 | CLAP, VST2, VST3, AU, LV2, JACK | 1.3.1, 2025-07 | A mastering chain with a target-loudness leveller |
| Squeezer, github.com/mzuther/Squeezer | GPL-3.0 | VST2, VST3, Standalone | unmaintained (2020) | Feed-forward/feedback, opto/FET/linear detectors |
| CTAGDRC, github.com/p-hlp/CTAGDRC | GPL-3.0 | VST3, AU | dormant (2020) | Look-ahead, auto attack/release and make-up |
| WetCompressor, github.com/yonie/WetCompressor | MIT | VST3 | 2026-10 | One FET-type compressor, photo-rendered UI |
| MatchingCompressor, github.com/justonem0reuser/MatchingCompressor | AGPL-3.0 | VST3, AU | active, 2026-11 | Settings derived from a reference recording: the nearest prior art to Learn |
| ComPressure, github.com/pelennor2170/ComPressure | none (source-available) | iPlug2 | 2022 | Pressure5-based |
| Freeware, not open: TDR Kotelnikov, Klanghelm DC1A, Xfer OTT, MCompressor, ReaComp | | | | Category references only |
