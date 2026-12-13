# Halite: References

The sources moved out of PLAN.md; the name screening is in the local `LEGAL.md`.
Read it when a citation points here.

## References

Filled in M0 (2026-11-13). `src/dsp/detector/NOTES.md` holds what each source gives (or that it
is background only), how far it was read, the measurements made from it and the open-source
survey; `tools/corpus/README.md` the corpus tooling. Cite papers and datasets,
never copy their text, figures or incompatibly licensed code. Every item below was opened or has a
publisher or Crossref record; "abstract only" marks those whose full text was not read.

**Sibilant acoustics**

- A. Jongman, R. Wayland, S. Wong, *Acoustic Characteristics of English Fricatives: I. Static
  Cues*, Working Papers of the Cornell Phonetics Laboratory 12, 195–205, 1998 (Zenodo record
  3733338): peak locations, durations, noise-to-vowel levels.
- A. Jongman, R. Wayland, S. Wong, *Acoustic characteristics of English fricatives*, JASA 108(3),
  1252–1263, 2000, doi:10.1121/1.1288413 (abstract only).
- L. L. Koenig, C. H. Shadle, J. L. Preston, C. R. Mooshammer, *Toward Improved Spectral Measures
  of /s/: Results From Adolescents*, JSLHR 56(4), 1175–1189, 2013,
  doi:10.1044/1092-4388(2012/12-0038).
- R. A. Fox, S. L. Nissen, *Sex-Related Acoustic Changes in Voiceless English Fricatives*, JSLHR
  48(4), 753–765, 2005, doi:10.1044/1092-4388(2005/052) (abstract only).
- J. M. Heinz, K. N. Stevens, *On the Properties of Voiceless Fricative Consonants*, JASA 33(5),
  589–596, 1961, doi:10.1121/1.1908734 (cited through Jongman 1998).
- B. B. Monson, A. J. Lotto, B. H. Story, *Analysis of high-frequency energy in long-term average
  spectra of singing, speech, and voiceless fricatives*, JASA 132(3), 1754–1764, 2012,
  doi:10.1121/1.4742724 (abstract only).
- B. B. Monson, E. J. Hunter, A. J. Lotto, B. H. Story, *The perceptual significance of
  high-frequency energy in the human voice*, Frontiers in Psychology 5:587, 2014,
  doi:10.3389/fpsyg.2014.00587.
- J. Pincas, P. J. B. Jackson, *Amplitude modulation of turbulence noise by voicing in fricatives*,
  JASA 120(6), 3966–3977, 2006, doi:10.1121/1.2358004 (abstract only).
- P. Howell, S. Rosen, *Production and perception of rise time in the voiceless
  affricate/fricative distinction*, JASA 73(3), 976–984, 1983, doi:10.1121/1.389023 (abstract
  only).

**Harshness**

- J. Sundberg, *Articulatory interpretation of the "singing formant"*, JASA 55(4), 838–844, 1974,
  doi:10.1121/1.1914609 (record only).
- ISO 226:2023, *Acoustics: Normal equal-loudness-level contours* (record only).

**Spectral flatness and voicing cues**

- A. H. Gray, J. D. Markel, *A spectral-flatness measure for studying the autocorrelation method of
  linear prediction of speech analysis*, IEEE Trans. ASSP 22(3), 207–217, 1974,
  doi:10.1109/TASSP.1974.1162572 (abstract only).
- J. D. Johnston, *Transform coding of audio signals using perceptual noise criteria*, IEEE JSAC
  6(2), 314–323, 1988, doi:10.1109/49.608 (record only).
- S. Dubnov, *Generalization of Spectral Flatness Measure for Non-Gaussian Linear Processes*, IEEE
  Signal Processing Letters 11(8), 698–701, 2004, doi:10.1109/LSP.2004.831663 (abstract only).
- N. Madhu, *Note on measures for spectral flatness*, Electronics Letters 45(23), 1195–1196, 2009,
  doi:10.1049/el.2009.1977 (abstract only).
- D. W. Griffin, J. S. Lim, *Multiband excitation vocoder*, IEEE Trans. ASSP 36(8), 1223–1235, 1988,
  doi:10.1109/29.1651 (abstract only): per-band voiced/unvoiced decisions.

**Dynamics, STFT processing, musical noise**

- D. Giannoulis, M. Massberg, J. D. Reiss, *Digital Dynamic Range Compressor Design: A Tutorial and
  Analysis*, JAES 60(6), 399–408, 2012 (record only).
- J. B. Allen, *Short term spectral analysis, synthesis, and modification by discrete Fourier
  transform*, IEEE Trans. ASSP 25(3), 235–238, 1977, doi:10.1109/TASSP.1977.1162950 (record only).
- D. Griffin, J. Lim, *Signal estimation from modified short-time Fourier transform*, IEEE Trans.
  ASSP 32(2), 236–243, 1984, doi:10.1109/TASSP.1984.1164317 (record only).
- J. O. Smith III, *Spectral Audio Signal Processing*, W3K Publishing, 2011, online at
  https://ccrma.stanford.edu/~jos/sasp/ (weighted overlap-add).
- S. Boll, *Suppression of acoustic noise in speech using spectral subtraction*, IEEE Trans. ASSP
  27(2), 113–120, 1979, doi:10.1109/TASSP.1979.1163209 (record only).
- Y. Ephraim, D. Malah, *Speech enhancement using a minimum-mean square error short-time spectral
  amplitude estimator*, IEEE Trans. ASSP 32(6), 1109–1121, 1984, doi:10.1109/TASSP.1984.1164453
  (record only).
- O. Cappé, *Elimination of the musical noise phenomenon with the Ephraim and Malah noise
  suppressor*, IEEE Trans. Speech and Audio Processing 2(2), 345–349, 1994, doi:10.1109/89.279283
  (record only).
- C. Breithaupt, T. Gerkmann, R. Martin, *A novel a priori SNR estimation approach based on
  selective cepstro-temporal smoothing*, ICASSP 2008, 4897–4900, doi:10.1109/ICASSP.2008.4518755
  (record only).
- T. Esch, P. Vary, *Efficient musical noise suppression for speech enhancement systems*, ICASSP
  2009, 4409–4412, doi:10.1109/ICASSP.2009.4960607 (record only).
- B. R. Glasberg, B. C. J. Moore, *Derivation of auditory filter shapes from notched-noise data*,
  Hearing Research 47(1–2), 103–138, 1990, doi:10.1016/0378-5955(90)90170-T (the ERB formula).

**Filters (Split near Nyquist)**

- M. Vicanek, *Matched Second Order Digital Filters*, 2016,
  https://www.vicanek.de/articles/BiquadFits.pdf.
- S. J. Orfanidis, *Digital Parametric Equalizer Design with Prescribed Nyquist-Frequency Gain*,
  JAES 45(6), 444–455, 1997 (record only).
- M. Massberg, *Digital Low-Pass Filter Design with Analog-Matched Magnitude Response*, AES 131st
  Convention, paper 8551, 2011 (record only).
- V. Välimäki, J. D. Reiss, *All About Audio Equalization: Solutions and Frontiers*, Applied
  Sciences 6(5):129, 2016, doi:10.3390/app6050129 (record only).
- P. Regalia, S. Mitra, *Tunable digital frequency response equalization filters*, IEEE Trans. ASSP
  35(1), 118–120, 1987, doi:10.1109/TASSP.1987.1165037 (record only).
- A. Simper, *Linear Trap Integrated SVF*, Cytomic, 2013 (updated 2016),
  https://cytomic.com/files/dsp/SvfLinearTrapOptimised2.pdf: bells and shelves from the SVF outputs.
- V. Zavalishin, *The Art of VA Filter Design*, rev. 2.1.0, Native Instruments, 2018 (record only).

**Data** (licences as stated by the publisher)

- VCTK 0.92: J. Yamagishi, C. Veaux, K. MacDonald, *CSTR VCTK Corpus*, University of Edinburgh,
  2019, doi:10.7488/ds/2645, https://datashare.ed.ac.uk/handle/10283/3443. CC BY 4.0. 48 kHz.
- LibriSpeech: V. Panayotov, G. Chen, D. Povey, S. Khudanpur, *Librispeech: An ASR corpus based on
  public domain audio books*, ICASSP 2015, 5206–5210, doi:10.1109/ICASSP.2015.7178964,
  https://www.openslr.org/12/. CC BY 4.0. 16 kHz.
- VocalSet & Annotated VocalSet, deposited by S. Donaher, 2023, doi:10.5281/zenodo.10200775.
  CC BY 4.0. What `tools/corpus` fetches: VocalSet 1.0 with the Annotated-VocalSet revised by
  manual corrections (missing files, notes and other fixes).
- VocalSet 1.0: J. Wilkins, P. Seetharaman, A. Wahl, B. Pardo, *VocalSet: A Singing Voice Dataset*,
  doi:10.5281/zenodo.1193957 (the version the deposit above cites; 1.2, doi:10.5281/zenodo.1442513,
  adds file layouts); paper at ISMIR 2018, 468–474, doi:10.5281/zenodo.1492453. CC BY 4.0.
- Annotated-VocalSet: B. Faghih, J. Timoney, Applied Sciences 12(18):9257, 2022,
  doi:10.3390/app12189257; data doi:10.5281/zenodo.7061507. CC BY 4.0.
- LibriSpeech alignments: L. Lugosch, *LibriSpeech Alignments*, 2019, doi:10.5281/zenodo.2619474,
  CC BY 4.0: made with the Montreal Forced Aligner and its LibriSpeech model. The record asks for
  citation of L. Lugosch, M. Ravanelli, P. Ignoto, V. S. Tomar, Y. Bengio, *Speech Model
  Pre-Training for End-to-End Spoken Language Understanding*, Interspeech 2019, 814–818,
  doi:10.21437/Interspeech.2019-2396, and of the MFA paper below.
- Hi-Fi TTS (candidate corpus with more bandwidth): E. Bakhturina, V. Lavrukhin, B. Ginsburg,
  Y. Zhang, *Hi-Fi Multi-Speaker English TTS Dataset*, Interspeech 2021, 2776–2780,
  doi:10.21437/Interspeech.2021-1599, https://www.openslr.org/109/. CC BY 4.0. 44.1 kHz, from
  LibriVox; recordings selected for at least 13 kHz bandwidth.
- Not usable under the CC BY rule: EARS (J. Richter et al., Interspeech 2024,
  doi:10.21437/Interspeech.2024-153), CC BY-NC 4.0.

**Aligners**

- pocketsphinx 5.0.4, Carnegie Mellon University, https://github.com/cmusphinx/pocketsphinx;
  BSD-style. Its bundled en-us acoustic model (BSD-style, Alpha Cephei) and CMUdict
  (https://github.com/cmusphinx/cmudict, BSD-style). Aligns VCTK and the committed excerpts.
- Montreal Forced Aligner: M. McAuliffe, M. Socolof, S. Mihuc, M. Wagner, M. Sonderegger,
  Interspeech 2017, 498–502, doi:10.21437/Interspeech.2017-1386,
  https://github.com/MontrealCorpusTools/Montreal-Forced-Aligner. MIT. Not run in M0: its output
  is used through the LibriSpeech alignments above; `fetch.sh` can run it for VCTK.

**Open-source de-essers** (read, never copied; survey in the NOTES)

- LSP Plugins Deesser (LGPL-3.0), https://lsp-plug.in; Calf Studio Gear Deesser (LGPL-2.1,
  end-of-life), https://github.com/calf-studio-gear/calf; TAP DeEsser (GPL-2.0, LV2 port
  https://github.com/mod-audio/tap-lv2); mda DeEss in mda-lv2 (GPL-3.0-or-later),
  https://gitlab.com/drobilla/mda-lv2; Airwindows DeEss and DeBess (MIT),
  https://github.com/airwindows/airwindows; ZamDynamicEQ in zam-plugins (GPL-2.0),
  https://github.com/zamaudio/zam-plugins; ZL Equalizer (AGPL-3.0),
  https://github.com/ZL-Audio/ZLEqualizer.
- No de-esser: x42-plugins, https://github.com/x42/x42-plugins (its `plugin.list`, 2026-11-13).
- Newer, self-described and untested: Nebula De-Esser (AGPL-3.0),
  https://github.com/subhankardas15071992-cloud/Nebula-De-Esser; Axell Velvet (AGPL-3.0),
  https://github.com/zmardanian/axell-velvet; Reckless DeEsser (AGPL-3.0, no Linux build),
  https://github.com/RecklessBoise/reckless-deesser; LookaheadDeEsser (GPL-2.0, 2014),
  https://github.com/magnetophon/LookaheadDeEsser.
- Ardour forum threads (anecdotal): *This is the best open-source de-esser plugin!* (2022),
  https://discourse.ardour.org/t/this-is-the-best-open-source-de-esser-plugin/107235; *De-esser
  plugin - DeBess alternative* (2024),
  https://discourse.ardour.org/t/de-esser-plugin-debess-alternative/110258.

**Products** (capability references only; never named in the product)

- FabFilter Pro-DS (detection modes, split/wide, look-ahead; vendor help).
- Softube Deesser (a relative, level-independent threshold; vendor page).
- Sleepy-Time DSP Lisp (level-independent detection; secondary descriptions only, unverified).
- Waves Sibilance (spectral reduction; the "level-free operation" named in the intro is
  unverified, its tutorial describes a level threshold).
- oeksound soothe (dynamic resonance suppression; soothe2 is succeeded by soothe3).

### Name screening (2026-11-13)

Moved to the local `LEGAL.md` at the repository root (kept out of the repository).
