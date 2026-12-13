# Agate: References

The sources moved out of PLAN.md; the name screening is in the local `LEGAL.md`.
Read it when a citation points here.

## References

Gathered 2026-12-02 by three research passes. Not every item was read in full; marked where not.

**Logic Pro (primary: Apple's Logic Pro for Mac User Guide 13.0,
`https://support.apple.com/guide/logicpro/<page>/mac`):** Sampler overview `lgsifc860d24`; group view
`lgcp420be8ac`; advanced group selections `lgsifc8629e9`; group crossfades `lgsifc8649f5`;
articulations `lgcp4f103162`; Synth pane `lgcp24400b22`; filter types `lgcpa702fcc1`; envelopes
`lgsifc8612a5`; LFOs `lgsi4a0d2a84`; mod matrix `lgsifc8644a6`, sources `lgsifc864fec`, targets
`lgsifc864734`, via `lgsifc864b55`; unison and polyphony `lgcpe4ea2c32`; mapping and zone panes
`lgsifc8617c2`; drag and drop `lgsifc8654f8`; zone view `lgcp7431220e`; mapping commands
`lgcp70bb8459`; zone pane `lgcpf20dcf10`; Quick Sampler `lgcp5af33756` and its modes
(`lgcpb1f3f01c`, `lgcp35eefd58`, `lgcp18515788`, `lgcpa8e3df79`); Flex in Quick Sampler
`lgcpe3d7978d`; Auto Sampler `lgced6eded3c`; Logic 11 release notes https://support.apple.com/en-us/126835;
13.0 https://support.apple.com/en-us/109503. Reviews: Sound On Sound (Logic Pro X 10.5 review;
"Introducing Sampler"), MusicRadar (Logic Pro X 10.5 review).

**Landscape:** sfizz https://github.com/sfztools/sfizz (archived 2026-06-21), status
https://sfz.tools/sfizz/development/status/; Shortcircuit XT https://github.com/surge-synthesizer/shortcircuit-xt;
Decent Sampler https://www.decentsamples.com/product/decent-sampler-plugin/, developer guide
https://decentsampler-developers-guide.readthedocs.io/en/stable/; TX16Wx https://www.tx16wx.com/ and
KVR's 3.7 news; TAL-Sampler https://tal-software.com/products/tal-sampler; samplv1
https://samplv1.sourceforge.io/; liquidsfz https://github.com/swesterfeld/liquidsfz; LinuxSampler
https://linuxsampler.org/faq; LSP Multi-Sampler https://lsp-plug.in/?page=manuals&section=multisampler_x12;
Just a Sample https://binyaminf.itch.io/just-a-sample; Bitwig multisample spec
https://github.com/bitwig/multisample; ConvertWithMoss https://github.com/git-moss/ConvertWithMoss;
user threads: https://discourse.ardour.org/t/searching-a-good-sampler-for-linux/107871,
https://discourse.ardour.org/t/soundfont-player-with-adsr-envelope-legato-for-linux-sf2-sfz/108472,
https://www.kvraudio.com/forum/viewtopic.php?p=8957942.

**Engineering:** Niemitalo, *Polynomial Interpolators for High-Quality Resampling of Oversampled
Audio* (2001) http://yehar.com/blog/wp-content/uploads/2009/08/deip.pdf (read); J. O. Smith,
*Digital Audio Resampling* https://ccrma.stanford.edu/~jos/resample/; sfizz sources (`FilePool`,
`Interpolators`, `ModMatrix`, voice stealing); Shortcircuit XT `src/scxt-core/dsp/generator.cpp`;
HISE sample settings https://docs.hise.audio/; R. Bristow-Johnson on loop splicing (music-dsp list);
Fink, Holters & Zölzer, *Signal-matched power-complementary cross-fading*, DAFx 2016; Böck & Widmer,
*Maximum filter vibrato suppression for onset detection* (SuperFlux), DAFx 2013; de Cheveigné &
Kawahara, YIN, JASA 2002; Mauch & Dixon, pYIN, ICASSP 2014; McLeod & Wyvill, MPM, ICMC 2005; CLAP
`events.h`, `state-context`, `thread-pool`, `voice-info`; LV2 state https://lv2plug.in/ns/ext/state
and the eg-sampler example; Signalsmith Stretch (MIT), Bungee (MPL-2.0), Rubber Band (GPL-2+ or
commercial).

**Added in M0** (each area's NOTES has its *Sources* table with what was read):

- **Player:** J. O. Smith, *Digital Audio Resampling Home Page*, the Implementation, Theory, Table
  Size, Interpolation Resolution and Conclusions pages (read); sfizz `Interpolators.hpp` and
  `WindowedSinc.h` (read); the half-band of `common/dsp/Oversampler2x.h` (read).
- **Engine:** sfizz at `f5c6e29`, `Config.h`, `VoiceManager.cpp`, `VoiceStealing.cpp`,
  `Defaults.cpp`, `Voice.cpp` (read); Shortcircuit XT at `9a98426`, `configuration.h`, `voice/voice.h`
  (read); CLAP 1.2.7 `events.h` (read); Parker, Zavalishin &
  Le Bivic, *Reducing the aliasing of nonlinear waveshaping using continuous-time convolution*,
  DAFx-16 (record only); V. Zavalishin, *The Art of VA Filter Design* (record only).
- **Flex:** Bungee `61f52bf` (v2.4.39, MPL-2.0) with Eigen `c29c800` and PFFFT `02fe771`; Signalsmith
  Stretch `88061fd` and Signalsmith Linear 0.6.6 (MIT); Rubber Band `e4296ac` (GPL-2+); all built and
  measured (`src/dsp/flex/NOTES.md`).
- **Analysis:** M. Fink, M. Holters, U. Zölzer, *Signal-matched power-complementary cross-fading
  and dry-wet mixing*, DAFx-16 (read; the title the first draft shortened); the pYIN paper (not
  read: the fetch failed; the constants are Agate's); NSynth (Engel et al., 2017), E-GMD 1.0.0
  (Callender, Hawthorne, Engel, 2020) and VSCO 2 Community Edition as labelled material (read:
  their pages and licences, `tests/corpus/ATTRIBUTION.md`).
- **Formats:** the SoundFont 2.04 specification; FluidSynth's SF3 loader; sfzformat's `syntax.yml`;
  sfizz's parser; the xxHash specification; JUCE 9.0.5 `juce_ZipFile`; Creative Commons
  *Attribution 3.0 Unported* legal code; VCSL, Osiris Piano and the Salamander Grand Piano
  repositories and archive.org item (read, `src/formats/NOTES.md`, *Sources*).
- **Hosting:** clap-juce-extensions `6bde108` with CLAP 1.2.7 (read); JUCE 9.0.5's VST3, LV2 and
  Standalone wrappers (read); the LV2 state and Worker specifications (record only).

**Not verified in the research:** Decent Sampler's current version; TX16Wx's Linux status on its
own homepage; whether Shortcircuit XT's sinc scales with the ratio; several libraries' licences
quoted from memory (libsndfile, dr_libs, SoundTouch, libsamplerate, FluidSynth, LSP). What JUCE 9's
CLAP and LV2 wrappers expose was answered in M0 (*Expression*, *Formats*).
