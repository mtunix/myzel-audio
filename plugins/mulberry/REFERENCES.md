# Mulberry: References

The sources moved out of PLAN.md; the name screening is in the local `LEGAL.md`.
Read it when a citation points here.

## References

Models used directly:

- C. Raffel, J. O. Smith, *Practical Modeling of Bucket-Brigade Device Circuits*, DAFx-10 (Graz):
  BBD nonlinearity, insertion loss, companding and filter circuits.
- M. Holters, J. D. Parker, *A Combined Model for a Bucket Brigade Device and its Input and Output
  Filters*, DAFx-18: the clocked-domain model (Bucket, Rack, Delta).
- S. Arnardottir, J. S. Abel, J. O. Smith, *A Digital Model of the Echoplex Tape Delay*, AES 125th
  Convention (2008), paper 7649: read/write/erase pointers, the measured delay trajectory split
  into capstan and pinch-wheel components and drift; the movable head.
- V. Välimäki, S. Bilbao, J. O. Smith, J. S. Abel, J. Pakarinen, D. Berners, *Virtual Analog
  Effects*, ch. 12 of U. Zölzer (ed.), *DAFX*, 2nd ed., Wiley 2011: §12.5 tape-based echo
  simulation, §12.6 antiquing.
- J. Chowdhury, *Real-Time Physical Modelling for Analog Tape Machines*, DAFx-19: hysteresis and
  tape loss (already the basis of Umber's Reel).
- H. N. Bertram, *Theory of Magnetic Recording*, Cambridge University Press 1994: gap, spacing
  (Wallace) and thickness loss.
- O. Mikkonen, A. Wright, E. Moliner, V. Välimäki, *Neural Modeling of Magnetic Tape Recorders*,
  DAFx-23 (arXiv 2305.16862): measured delay trajectories of a real reel-to-reel deck (dataset on
  Zenodo). We use their published statistics to calibrate wow/flutter spectra, not their neural
  model; check the dataset licence before using its data in tests.
- V. Välimäki, S. González, O. Kimmelma, J. Parviainen, *Digital Audio Antiquing*, JAES 56(3),
  2008: bandwidth and bit reduction (Rack).
- K. Pohlmann, *Principles of Digital Audio*: floating-point (gain-ranging) converters (Rack).
- NE570/571 compandor datasheet: detector and gain-cell behaviour (Bucket).

Blocks and measurement:

- T. Laakso, V. Välimäki, M. Karjalainen, U. Laine, *Splitting the Unit Delay*, IEEE SPM 1996:
  fractional delay interpolators.
- J. Dattorro, *Effect Design Part 2: Delay-Line Modulation and Chorus*, JAES 1997.
- J. D. Parker, V. Zavalishin, E. Le Bihan, *Reducing the Aliasing of Nonlinear Waveshaping Using
  Continuous-Time Convolution*, DAFx-16; S. Bilbao, F. Esqueda, J. D. Parker, V. Välimäki,
  *Antiderivative Antialiasing for Memoryless Nonlinearities*, IEEE SPL 24(7), 2017: ADAA.
- AES6-2008 (identical to IEC 60386): weighted peak flutter, measured on a 3150 Hz tone.

Open source to read, never to copy: ChowMatrix (BSD-3, BBD delay lines), ChowTapeModel (GPLv3,
wow/flutter and loss), Surge XT effects (GPLv3), Airwindows (MIT).
