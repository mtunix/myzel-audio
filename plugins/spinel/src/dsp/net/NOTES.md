# Net: the matcher's ear

> Working notes kept by the AI agents that build Myzel Audio: research, design and measurements,
> not user documentation (that is each plugin's README and manual). The plan they cite is the
> plugin's `PLAN.md`; its decisions (*Settled N*) are in `DECISIONS.md` where the plugin has one.

A small convolutional network that turns every 5 ms of a take into 48 numbers. Where the product of two takes' numbers is
large, they sing the same moment of the same words. It replaced twelve cepstral coefficients (Settled 25).

## What it is

- **In:** 64 mel bands, 60 Hz to 7.6 kHz, 25 ms Hann, every 5 ms (`analysis::TakeAnalysis::bands`), defined in Hz and seconds so
  every sample rate gives the same. `prepared`: against the take's own loudest (60 dB of range) and its own colour.
- **Layers:** a convolution over 5 frames to 96 channels; eight blocks (a filter along time per channel, 9 taps, spacing 1 2 4 8 1 2
  4 8; layer norm; 96 → 192 → 96 with a ReLU; added to its input); layer norm; 96 → 48. 342,000 weights, a frame hears 0.6 s.
- **File:** `spinel.net`, 378 KB: dense weights in 8 bits with a scale per row, the rest floats (`tools/net/export.py`). Every
  read of it is checked.
- **Code:** plain C++, no library. Products are never fused with sums (`-ffp-contract=off` in the build, no intrinsics), so AVX2,
  SSE2, GCC, Clang and the plain loops give the same bits (checked with all four). The inner loop names its eight-float vectors:
  left alone, GCC vectorised along the inputs and took eight times as long.
- **Cost:** 0.6 s of an i7-7700K core for 3 minutes of one take. Both takes run side by side.

## How it was trained

`tools/net/` (its README has the steps). Not on pairs with labels: those labels are wrong too often (`../match/NOTES.md`,
*Labels*). A recording is sung again by another voice through the WORLD vocoder, along a time map drawn at random and so known
exactly: other formants, melody, vibrato, breath, microphone, room and noise. The network is asked, for a frame of one, which
frame within half a second of the other is the same; from both sides.

- **Material:** LibriSpeech dev-clean and VocalSet (both CC BY 4.0), 1,366 clips of up to 9 s, two new voices each. Never trained on:
  VocalSet's female2, female8, male3 and male9, every "row your boat" (the test song), and all of VCTK (the test speech).
- **20 minutes** on a GTX 1070.

What mattered, in the order it was found:

1. **Held vowels must be honest.** Plain resynthesis copies every small wobble of a held note into the "second singer". The network
   learned to match those, looked excellent on its own test and needed 8 to 9 joins a word on real takes. Now a held sound is
   smoothed and gets wobbles of its own, so nothing can tell where in it one is, and the network says so.
2. **Pauses.** Phrases that start together out of silence, some ended earlier in one take, are cut into the clips.
3. **Learning from real pairs did not help.** 855 pairs of different people with the same words (CMU ARCTIC, VocalSet), the network's
   own smoothed guess as the target: sung phrase starts within 20 ms fell from 84 to 60 %. Dropped.
4. **Size.** 96 channels do as well as 160 (898,000 weights).

Off-the-shelf speech models (HuBERT, DistilHuBERT, ContentVec) were tried first, untrained for this: 95 to 96 % of words within 20 ms
where the hand-made features had 94, for 90 MB and more.
