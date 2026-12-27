# Halite: Decisions

The decision log moved out of PLAN.md (*Settled*): each entry with its date and reason, numbered as
PLAN.md, the NOTES and the code cite them. Kept local beside PLAN.md (.gitignore). Where an entry
and a PLAN.md section disagree, the entry rules. Search it for the area a task touches (`grep -n`)
rather than reading it whole; new entries are appended here.

## Settled

2026-11-13:

1. **A third and final lane: tools.** Named after **minerals** (rocks), never colours or
   pigments; the workbench look; transparency as the promise (*The third lane*). Chosen to sit
   beside colours (pigments) and fungi (what fruits above): the rock beneath.
2. **Name: Halite**, plugin code `Hlte` (frozen at M0, after the name check). Hosts list it as "Halite De-Esser" (`TYPE De-Esser`, issue #13, 2026-12-03); file names, IDs, presets and settings keep "Halite". Mica was dropped
   (Stemwire Mica).
3. **Free resizing** with a reflowing layout, unlike the family's fixed aspect.
4. **The Harsh band is in v1:** an optional second dynamic band (1.5–6 kHz, default off) with its
   own detector, following Shape (*The Harsh band*).
5. **When to build Halite is the user's call,** made when they want to start it. The plan
   needs nothing from Inkcap or Viridian, so it can start at any time.
6. **UI: layout E** from the mocks, with the Timeline as the default view (*UI*). Chosen over the
   four single directions (Timeline, Lens, Inspector, Ess cloud), each of which gave it a part.
7. **The events sidebar is collapsible and shown by default.**
8. **Three shapes** (Split, Spectral, Wide) and **two detection modes** (Voice, Allround).
9. **Relative threshold as the default**, absolute in Allround.
10. **Two latency settings:** Normal (≈ 10.7 ms, every shape) and Live (0 ms, no Spectral).
11. **No Mix**, no oversampling, no quality modes; the mix lock never shows.
12. **Detection gates on labelled public corpora, in two tiers:** about ten short CC BY excerpts
    committed with attribution for CI and the golden files; the full corpora local only, under
    `[.corpus]`, never committed or shipped.
13. **Focus sits in the control bar** with the Ess band; Ess Speed stays under More.
14. **Harsh Speed** is its own control (`harshSpeedAuto`, `harshRelease`).
15. **Learn:** a live histogram of the last 60 s in the sidebar; Learn shows its 8 s capture,
    marked *Learned*, until the next edit.
16. **Spectral warm start:** a neutral starting curve, the average of the last 2 s of non-sibilant
    frames (finite ring; revised by Settled 30), reset on transport start or jump, grids anchored
    to the host timeline, a Warm-up gate, explained in the manual.
17. **Harsh in Spectral** cuts against a per-frame line across its band, never the learned target.
18. **Side chain in Spectral:** the key sets when and how much, the main signal which bins.
19. **Allround in Spectral:** the target is the signal's own spectrum smoothed over ≈ 1 octave
    and ≈ 300 ms.
20. **Shape changes** crossfade over 30 ms; that peak and the higher sample rates are budgeted.
21. **Meters:** In, Out and Cut in a ≈ 44 px strip at the display's right edge (mock E updated).
22. **Event times:** song position while playing, `~` time since start otherwise; 60 s of
    display history; clicking an older event freezes and scrolls the Timeline to it.
23. **The display's spectrum FFT** runs on the message thread from a lock-free FIFO.
24. **Voicing material: openly licensed recordings only,** licence checked per file, nothing
    committed or shipped.
25. **An open-source de-esser survey in M0** before any claim about the market goes public.
26. **Split near Nyquist:** a high shelf at or above 0.4 · fs, otherwise a magnitude-matched
    bell, with a gate.
27. **Metadata:** VST3 `Fx|Dynamics`, CLAP `audio-effect` (+ a de-esser feature if defined), LV2
    `lv2:DynamicsPlugin`.
28. **Editor:** the shared `PluginEditor` with two new options, free layout and no shared header
    (*Behaviour*). Inkcap can use the header option.
29. **A light theme in v1**, next to the default dark one; ⚙ › Theme: Dark, Light, System.

After M0 (2026-11-13), from the research in `src/dsp/detector/NOTES.md` (*Proposed changes*,
all 13 taken; decided by the build, for the user to confirm):

30. **Detector revised:** body band capped at ≈ 2 kHz (or Detect Low / 2) and held during
    candidates; `B` and `V` on the same detector type, `B` with a ≥ 20 ms release (revised in
    M1: 4 ms averaging and a 5 ms release, *Detection* 1; for the user to confirm); the noise cue
    chosen in M1 between detrended envelope periodicity and long-frame flatness; no
    zero-crossing-rate cue; Harsh also holds on noise-like energy in its band; Spectral smooths
    the level estimate before the gains; the warm start is a finite 2 s window on a timeline-
    anchored grid; /ʃ/-class phonemes reported, /s/ and /z/ gated; Split near Nyquist must meet
    its gate in M2 or come back to the user.
31. **Relative threshold ranges** (`threshold`, `harshThreshold`) are set from the corpus in M1
    and frozen then, not at M0; a typical ess reads below 0 dB.
32. **The market claim** is worded from the survey: the established open de-essers use a fixed
    threshold; two new projects claim relative detection, so never "none".
33. **Corpus tooling:** LibriSpeech labels from Lugosch's published MFA alignments; VCTK and the
    committed excerpts aligned with pocketsphinx 5 (pinned, recorded in `ALIGNER`); twelve
    committed excerpts (VCTK 48 kHz, VocalSet 44.1 kHz). The aligner of the committed tier is
    part of its definition.

After M1 (2026-11-14, the user's decisions on Open 2):

34. **Gates revised:** detection is a separability gate (95 % of /s/ at ≤ 2 % vowel frames by
    detector decision, at the best threshold; other sibilants reported); release tails are gated
    with Speed in M3; level independence holds for voices ≥ 20 dB above the body floor, with the
    share reported (*Measurement and quality gates*).
35. **Threshold's top is +24 dB** (`threshold` −36 … +24 dB), frozen at the end of M1b.
36. **`B` timing:** 4 ms averaging, 0.5 ms attack, 5 ms release (M1), replacing Settled 30's
    ≥ 20 ms release.
37. **M1b before M2:** one more measured detector round, since no threshold met the gates.

After M2 (2026-11-14, the user's decisions on Open 3 and 4):

38. **Split becomes a steeper, flatter cut:** two or more sections (a 4th-order bell in the
    matched family, ρ², or steeper if the gates need it), for the Ess band and the Harsh band,
    built and measured in M2b before M3 voicing. The accuracy and collateral gates stay as
    written; if no cut within the budget meets them, M2b brings the numbers back.
39. **Spectral is gated on the band's own loss:** the reduction is what the Detect band loses in
    all, Range per bin, and the gain stays exactly 1 outside the band. Accuracy: the band's power
    loses the reduction within ±0.5 dB, Range permitting; the landing on `B` (which also hears the
    ess's skirts past the edges) is reported, not gated.
40. **Accepted as measured:** Live's −59.2 dB click with a target that jumps every block (Detect
    automated every block) is Live's attack; the click gate holds for every other Live case. A
    stereo-mode change keeps holding the outgoing mode's last reduction through its fade. Harsh
    accuracy is gated on the Harsh band's power, with `H` reported.

After M2b (2026-11-14; taken on the user's behalf, who delegated the remaining decisions and
asked for one report at the end, with the alternatives):

41. **Split is read as Spectral is (Settled 39):** accuracy is the band's own power losing the
    reduction within ±0.5 dB, Range permitting; the landing on `B` is reported for both shapes.
42. **Split's edges:** the full depth from Detect Low to Detect High, the transition in the third
    of an octave past each edge (M2b). Its ringing (3–3.6 ms on the default band, about 10 ms on a
    low band) is reported and goes to the user's listening pass.
43. **Collateral:** the synthetic gate (≤ 0.1 dB outside the band) holds to 16 dB of cut for every
    band and rate, and at 24 dB everywhere but a top-octave band at 44.1/48 kHz, where the measured
    −0.15 / −0.19 dB near 0.45 · fs is accepted. On real material the share of events within 0.1 dB
    is reported, not gated (the outliers sit in third octaves 18–79 dB under the event).
44. **Spectral's water-fill leaves the skirts out** of its sum (both bands), so the band itself
    loses the reduction and Settled 39's gate holds by construction; its four golden renders are
    re-recorded once for that intended change, at the start of M3, before any voicing. *Qualified
    after the M3 review:* by construction per frame, and on the synthetic gate; on real material the
    gate as `HaliteMeasure` prints it fails, 96.7 % of VCTK's events within ±0.5 dB on tune and 96.9 %
    on holdout (worst −1.95 / −1.79 dB), VocalSet 81.2 % of 16 on tune; the outliers' causes are not
    separated. Its Harsh band at the final defaults on tune: 97.4 % of VCTK's and 99.1 % of
    VocalSet's episodes within ±0.5 dB (holdout 98.0 %).
45. **In-band clicks are reported, not gated:** the click gate stays on the plan's sines; the
    in-band envelope's 3rd-difference crest is reported per shape.
46. **M1b's leftovers (Open 2):** the Harsh gate is read as the pooled mean per corpus on VCTK
    (48 kHz), LibriSpeech (16 kHz, mostly held from the vowel before) reported; the flat-spectrum
    synthetic vowel leaves the bright gate and is reported (no voice has its spectrum), VocalSet
    stays gated; the −60 dBFS body floor stays and level independence reports the share it covers;
    the /ʃ/ class's cost is accepted unless M3's voicing finds a change that keeps the
    separability gate and does not worsen VocalSet; the vowel-frame count reports both with and
    without a 50 ms guard after /t/ and /d/, gated without; the jump keeps its 10 dB × Focus floor.
47. **The release-tail gate (Settled 34, M3):** at the default settings, at most 2 % of vowel
    frames (more than 30 ms from any sibilant label) carry more than 1 dB of Ess reduction, the
    detector's decisions and release tails together, on the holdout split; without cutting an
    ess's own frames short (the share of each ess's label frames reduced is reported beside it).

During M3 (2026-11-14 and 15; taken on the user's behalf, as above):

48. **Ess Speed Auto:** the release is a quarter of the time over threshold, within **15 … 30 ms**
    (the plan's 15 … 80 ms with half of it failed the release-tail gate, 2.86 % on tune, and left Wide
    0.06 dB outside the accuracy gate). The limit sets the landing (a long ess must release in about
    30 ms or less for Wide to land inside ±0.5 dB), the share the tails (1.33 % tune, 1.02 % holdout).
    The tail gate counts vowel frames over 1 dB per hop, as Settled 47 words it; the 300 ms lookback
    of the level gate stays, so its readings compare with M1's.
49. **Fixed releases:** Ess **20 ms** (passes the tail gate, 1.54 % tune, and the landing, −0.36 dB;
    the middle of Auto's range), Harsh **80 ms** kept (passes Settled 46, 0.22 dB).
50. **Harsh Speed Auto as planned** (half the time over, 30 … 150 ms): it stacks 0.17 dB on VCTK
    and dips less on sung vowels than any fixed release that stacks as little.
51. **Look-ahead 5 ms kept:** more look-ahead catches more of an ess's onset and ducks the vowel
    before it (10 ms: up to 1.18 dB), and Spectral cannot use more than about 4.7 ms; the onset is
    limited by the detector's cues (a median 28 ms into an /s/ label), not by the look-ahead.
52. **Spectral's constants kept:** gains 2.5 ms, learning guard 8 ms, voiced rule 20 dB / 1 s,
    neutral curve −8 dB/oct (its holdout check, run once: −8.83 dB/oct median). Each measured
    against what it trades; none had a measured reason to move, and each is a sound change frozen in
    the golden renders.
53. **Focus stays linear, default 70 %** (the default superseded by 167): 70 is the lowest Focus at which every gate that can pass
    does and VocalSet's failure is smallest; above it the decisions gain 0.04–0.06 points for up to
    3.1 points of /ʃ/-class label frames. The VocalSet bright failure does not answer Focus (3.8 dB
    from 50 to 100 %): it is noise under the body floor, not a weak cue.
54. **Learn's rule:** an ess is a run of `S` over −24 dB, 25 ms or more, ended 20 ms under it (Allround:
    `B` over −60 dBFS, also split at a 6 dB fall from its peak), threshold-independent; Threshold =
    max (median − 4 dB, p25), the plan's two conditions as written, from 3 esses up, else Threshold stays
    and the display reports *too few esses*; Harsh Threshold = the loudest 7 % of voiced frames (the
    vowels' tenth in speech), from 1 s of them. Chosen on tune: centred on the rule read from the labels
    (+0.14 dB), no sung-vowel capture sets a threshold, 95 % of 8 s captures do.
55. **Learn is a button, not a parameter:** the frozen set has no `learn` ID, a stored or automated key
    would run Learn on its own at every load or playback (the plan says it never does), and offline
    renders would stop being reproducible. The thresholds it sets are ordinary host-visible gestures;
    `LearnControl::beforeApplying` is where the M4 editor opens the undo transaction. Captures continue
    through a host's reset (a loop or transport start would otherwise restart them forever) and
    through a host's prepare at the same rate, and start over on a new press, a change of Detection or
    a new sample rate (Settled 61).
56. **The live histogram shows ess candidates, not cut events:** the plan's "events in the event
    list" exist only over the threshold, so the esses left alone, which the threshold line and the
    Cloud's grey dots are about, would never show. Both histograms use the same candidates. Whether
    the event list (M4) lists uncut candidates too is the UI's.
57. **Defaults from Learn over a whole corpus, pooled,** so a default is what the button sets on that
    material (Learn's own candidate and voiced-frame histograms over every recording at once):
    Threshold −17.0 dB, Harsh Threshold −9.9 dB (tune split); Harsh Absolute −22.4 dBFS (tune speech at
    −18 dBFS RMS, the common working level). **Absolute −16 dBFS is derived from an assumption, not the
    corpus:** what Learn sets on two soloed synthetic cymbals `HaliteMeasure` generates (hats and ride,
    noise high-passed at 7 and 3 kHz, −18 dBFS RMS), nearly all of whose energy lies in the Detect band;
    on a bus or a mixed track the band sits far lower and the default would do little (*Open* 3, beside
    the −34 dBFS a voice's labelled esses give). *Restated after the M3 review:* this is not the
    reading M1 and M1b called "the rule on the corpus": the labels' rule pooled over every /s/ /z/ token
    still reads −17.59 dB (M1b's −17.6), Learn's pooled histogram −16.96 dB. The move from −17.6 costs,
    tune / holdout: /s/ detected at the default 79.0 → 74.8 % / 74.8 → 71.4 %, /z/ 67.8 → 64.4 % /
    61.4 → 56.5 %, /s/ label frames reduced 54.0 → 50.7 % / 50.3 → 47.1 % (every class in *Measured
    status*, M3 Learn); the tails fall 1.33 → 1.19 % / 1.02 → 0.91 %. Kept (Settled 62). Range 8,
    Harsh Range 4, Detect 4.5 … 12 kHz kept, measured. Learn's per-speaker median (−16.7 / −10.9 dB)
    differs by less than an 8 s capture's spread. Harsh read as the literal tenth of voiced frames
    (−11.8 dB) doubled the stacking (0.18 → 0.33 dB) and the vowel frames it cuts (15.7 → 27.2 %),
    hence Learn's 7 % (Settled 54).
58. **Golden renders not re-recorded:** they run fixed settings, and no constant they read changed
    (Learn adds no sound, the defaults are not theirs, Focus's curve is unchanged).

After the M3 review (2026-11-15; taken on the user's behalf, as above):

59. **A capture counts the esses that begin inside it:** a run open at the press is left out (its peak
    came before it), one still open when the capture stops counts with its peak so far, and a capture
    pressed at once does not count it again. The plan's "the next 8 s" at both ends, each ess once.
    Alternatives: a second peak tracked from the capture's first hop (a straddling ess counts at its
    tail's lower peak, and a run counted at a stop is still counted again, in part, by a capture pressed
    at once); counting every run at its end, as built (counts before the press). Cost on tune: captures
    that set Threshold 95.0 → 94.7 %.
60. **Learn's state follows Threshold:** `LearnState::tooFew` whenever Threshold stays, whether or not
    Harsh Threshold moved in the same step; `result().harshSet` and `result().esses` say the rest for
    the M4 display. Alternatives: a state per band, or a fifth state (*Harsh only*). The plan's rule
    ("with too few esses Threshold stays and the display says so") is about Threshold, and the state is
    not stored, so M4 may still split it.
61. **A host's prepare:** at the same rate (a new block size, a latency change) nothing Learn holds
    changes: a capture runs on, a finished one waits to be read, the live histogram stays. At a new rate
    a running capture starts over for the same press and the live histogram empties; a finished capture
    stays, with the hop length it was counted in. Alternatives: re-run an unread finished capture (8 s
    more for the same answer), or drop it (as built: Learn then listened for good). Settled 55 as
    written.
62. **The Threshold default stays −17.0 dB** (Learn pooled), not M1b's −17.6 (the labels' rule pooled):
    a default the button would also set, and the 0.6 dB between them is under one capture's spread
    (p90 3.5 dB). Going back would mean a fourth holdout reading and new committed-tier bounds for a
    difference the gates do not decide (both pass; −17.6 detects more /s/ and /z/, −17.0 leaves fewer
    tails). Alternative: −17.6 dB. For the listening pass (*Open* 3).

Before M4 (2026-11-15, taken on the user's behalf):

63. **Halite's editor is its own, on the shared `EditorController`** (as Inkcap's, its Settled 9),
    with its own header and a free layout, inside `plugins/halite/src/ui`; `common/ui` stays
    unchanged. This replaces Settled 28's options on `PluginEditor`. Alternative: Settled 28 as
    written (new `PluginEditor` options, every plugin's UI diff). Why: `common/` is shared with live
    parallel sessions, Inkcap set the precedent, and the siblings' pixels cannot move.
64. **VocalSet's bright gate stays failing in v1 until the listening pass:** the candidate fix (no
    ess before a voice has been heard) is a detector change that would move the separability and
    tail readings and every golden; the failure is 0.005 % of tune's frames (one messa di voce).
    Alternative: build the rule now. Why: listening decides whether it is heard.

During M4 (2026-11-15; taken on the user's behalf, as above), the display feed
(`src/dsp/feed/NOTES.md`):

65. **The display feed lives in the chain** (`DisplayFeed`, `HaliteChain::feed()`, beside `events()` and
    `meters()`), every buffer allocated once when the chain is built (about 4 MB), never at
    `prepareToPlay()`, so a reader on any thread never holds moved memory. Alternatives: owned by the
    processor (the chain must still write it, through a pointer), or allocated when the editor opens
    (no history from before it opened; an allocation racing the readers at a host's prepare).
66. **The spectrum's streams:** the latency-aligned input and the plugin's real output (after Listen,
    Output and Bypass), both channels, the channels' powers averaged; the In and Out meters read the
    same streams on the message thread. Alternatives: the raw input (10.7 ms apart from the output, so
    fill and line would not compare), a mono sum (a Side cut would not show), the de-essed signal before
    Output (the line would not be the output). Why: the fill minus the line is what Halite did, and the
    line and the Out meter are what the host receives; the audio thread has no meter code.
67. **The spectrum's scale is band power:** a sixth of an octave around each display point (Spectral's
    level-estimate width), in dB of mean square (a full-scale sine −3.0 dB, as `B` and the Absolute
    thresholds read); FFT 4096 at 44.1/48 kHz scaled with the rate, Hann, attack 20 ms and release 300
    ms in power on the audio clock; 200 Hz–20 kHz, logarithmic. Alternatives: per-bin sine-calibrated
    dB with a fixed tilt (an arbitrary look, and noise would read with the FFT size); 1/12 or 1/3
    octave. Why: physically meaningful (pink noise flat, a sine its mean square), and Spectral's target
    lands on the same scale (−0.06 dB on noise, measured).
68. **The Timeline's history:** a record per detector hop (32 samples) up to 50 kHz and per whole number
    of hops above (≤ 1563 a second, ≥ 84 s held at any rate in 3 MB): S, both reductions, and the input,
    de-essed output and removed peaks, on the audio's clock and numbered by the feed's own clock (input
    samples since it started, never going back; a new rate restarts it and bumps an epoch).
    Alternatives: a record per hop at every rate (12.6 MB per instance at 192 kHz); numbering by the host
    timeline (every loop and jump would break the scroll).
69. **Event time:** the host's song position of the event's start while its transport plays; otherwise
    the time since the feed started, not since the last `prepareToPlay()` (some hosts prepare at every
    start, and the `~` times would restart). Alternative: since the last prepare or reset.
70. **Spectral's cut for the display:** published 60 times a second as each bin's deepest gain since the
    reader's last acknowledged read, carried for at most 100 ms (a closed editor never opens on an old
    cut); Unlinked shows the deeper analysis; up to one frame ahead of its audio. The thin line: Voice,
    the learned target at the current body level (the floor no bin is cut below); Allround, the signal's
    own smoothed spectrum. Alternatives: the newest frame only (a 30 fps display misses seven frames in
    eight and flickers), every frame (375 copies a second for a 30 fps display).
71. **Cut curves and the Cut meter read the history's reductions** (every hop, on the audio's clock), not
    `meters()` (one value per block, on the key's clock); Split and Wide through the analog prototype,
    Spectral through its published gains, the deepest bin under each display point.

During M4 (2026-11-15; taken on the user's behalf, as above), the editor frame (`src/ui/DESIGN.md`):

72. **The processor is a `PresetHost`:** an `UndoManager` with the shared `ParameterUndoRecorder` (Bypass
    and Listen excluded: monitoring, as Umber's Delta), a `PresetManager` (pluginName Halite, tag
    `HalitePreset`, every parameter but Bypass and Listen, no lockable mix) whose factory list holds Init
    until M4's preset part writes the voiced set. The processor, not the editor, opens Learn's undo
    transaction (`LearnControl::beforeApplying`), so Learn is one undo step with no editor open too.
    Alternatives: the editor opening it (LearnControl's comment as M3 wrote it; a capture finishing after
    the editor closed would then be no step); presets as their own part first (the header's browser and A/B
    need a `PresetManager` to exist).
73. **The editor's own kit, dialog and look, not the shared ones:** `Widgets` (ring knob, typed field,
    segmented control, pill, switch, menu, filled and tool buttons), a workbench `Dialog`, and `WorkbenchLook`
    for menus and text fields, all reading the theme at draw time. The shared `InlineDialog` and
    `KitLookAndFeel` take their colours once at construction and draw the family's keys (gradients,
    capitals, white bevels), which a Light theme cannot carry; Settled 63 keeps `common/ui` unchanged. The
    kit moves to `common/` with the second tool (*The third lane*). **Moved 2026-12-10** by Galena M2 to
    `common/ui/workbench` (common/DESIGN.md, *Workbench*), pixel-identical; `essFill` / `essText` are now the
    kit's `accentFill` / `accentText`, Harsh stays Halite's (Galena PLAN.md, Settled 42–).
74. **Window sizes and the settings file:** S 960 × 576, M 1200 × 720 (the default, mock E's base),
    L 1440 × 864, XL 1680 × 1008, free resizing from 720 × 420 to 3840 × 2400 with no fixed aspect; the last
    size, chosen or dragged, opens every new editor. Theme and size live in the family's settings file,
    `Halite.settings` (`viewPreference::getSettingsFile`: the snapshot tool's scratch session redirects it),
    keys `theme`, `windowWidth`, `windowHeight`; PLAN's "`halite.settings`" names this file. Alternatives:
    sizes as scale steps (the family's 75–200 %, which free resizing replaces); a file of its own (the
    scratch session would not redirect it, and the self-test would write the user's).
75. **Reflow, as built:** the sidebar docks from 1000 px wide; narrower, the toolbar's toggle opens it as an
    overlay over the display that is not stored (`eventsShown` changes only where the sidebar can dock, and
    comes back when the window grows). The control bar has three arrangements from its content: wide (1018 px
    and up at regular height), medium (Shape and Detection labels above their wells, tighter gaps) and two
    rows below 872 px (PLAN's ≈ 900). Below 600 px tall the rails go compact (knobs 60 / 46 px). The
    spectrum takes 45 % of the display's height between 120 and 320 px and the main view never less than
    72 px; with the Advanced row open in a window too low for both, the spectrum gives way to 72 px and the
    main view to 48. The meters are 48 px wide (PLAN's ≈ 44) so In, Out and Cut fit under their tracks.
    Alternatives: wrapping at a fixed 900 px (the bar's content fits in one row down to 872 with labels
    above); a stored overlay state (a narrow window would then change a session's stored choice).
76. **Speed is one control** for its two parameters (`speedAuto` and `release`, Harsh's likewise): the first
    eighth of the travel is Auto, the rest the fixed release; typed `auto` or a time. Ess Speed is a field in
    the Advanced row, Harsh Speed a knob in the bar (mock E). Alternatives: an Auto switch beside a release
    knob (one more control in a full bar, and a release knob that does nothing while Auto is on).
77. **Interaction:** knobs reset on a double-click and fields open typed entry on one (PLAN, *Behaviour*);
    on both, Alt, Ctrl or Cmd-click types a value (the family's knob), right-click offers Type and Reset,
    Delete resets, Return or a digit types. 240 px of drag is the whole travel, Shift a fifth; wheel and
    arrow steps are round units per parameter (thresholds 0.5 dB); a burst of wheel or arrow steps within
    400 ms is one gesture and one undo step. Focus rings show for keyboard focus only (a click never takes
    focus). Alternatives: double-click typing on knobs too (PLAN gives knobs the reset), every wheel notch
    its own undo step (a flick would fill the history).
78. **Fonts:** Inter 4.1 (Regular, Medium, SemiBold) and JetBrains Mono 2.304 (Regular, Medium), the official
    release files, bundled as Halite's own binary data (`src/ui/assets/fonts/ATTRIBUTION.md`, 1.8 MB), sized
    in logical px so the host's display scale applies and resizing never scales type. Alternatives: the kit's
    Inter (no Regular weight) and Inkcap's JetBrains Mono (another plugin's binary data).
79. **Themes:** the token table as PLAN gives it, plus derived tokens from the mock (canvas, panel, wells,
    hover, tints, faint, grid, focus) and an **amber caution** for Bypass (#f0c35a dark, #8a5a00 light; the
    accent is salmon). Lines, arcs, the Harsh switch and text take each accent's *line/text* token, areas its
    *fill* (Light's fill reads 2.2:1, so nothing relies on it alone). Every open Halite editor follows a theme
    change. System uses `juce::Desktop::isDarkModeActive()`: JUCE answers dark or not dark and cannot say it
    could not tell, so a desktop that publishes nothing reads as Light under System, not Dark as *Colours and
    themes* words it; Dark stays the default choice. Alternatives: a red caution (too near the salmon), System
    falling back to Dark on Linux always (it would ignore desktops that do publish a light theme).

During M4 (2026-11-15; taken on the user's behalf, as above), the display (`src/ui/DESIGN.md`, *Display*):

80. **One display model per editor** (`DisplayModel`): the editor's one reader of the feed, shared by every
    display part and the events sidebar; it mirrors 131072 history records (83 s or more at any rate, about
    3 MB per open editor), keeps the events and the ess candidates of 60 s, follows the cut, runs the meters
    every frame and the spectrum at 30 fps. Freeze stops the history, the events and the spectrum and leaves
    the meters running; an event older than the view's zoom window freezes it and scrolls back to it in
    whichever view shows (the Cloud's 10 s zoom is shorter than the list's 60 s). Alternatives: each part
    reading the feed (the event ring has one reader; four mirrors); a mirror of the zoom window only (no
    scroll-back after a freeze); freezing the meters too (they show the audio now, which runs on).
81. **One sibilance axis: the threshold parameter's range** (Voice −36 … +24 dB, Allround −60 … 0 dBFS) for
    the Timeline's S line, the Cloud and both threshold lines, so a line drags anywhere its parameter goes
    and sits at the same height in both views. Alternatives: mock E's 0 … +24 dB and the frame's −12 … +24
    (the default threshold −17 dB and a typical /s/ at −13.6 dB fall under them); an axis that follows the
    threshold (the line would not move under the pointer). S under the axis is not drawn (a line clamped to
    the bottom ran through every pause).
82. **The Cloud's dots are ess candidates by Learn's rule** (`dsp::EssCandidates` on the history's S), so an
    ess left alone is a dot too (PLAN's grey dot; every event in the ring was cut, so events alone have
    none); cut by 0.5 dB or more (the event rule's start level), it has the hollow dot at its S, the stem and
    the filled dot at S less its deepest cut. Dots keep what happened; a wash over the threshold shows what
    would be cut now. The Cloud shows the Ess threshold alone (its dots are esses); the Timeline shows Harsh's
    line too while Harsh is on or selected (*Controls*). Alternatives: colouring dots by the current threshold
    (cuts that never happened); both lines in the Cloud (a Harsh line with no data under it).
83. **The Timeline's scales:** the waveform is the sample peak, linear, 0 dBFS at half the plot either side
    (mock E); the Ess cut hangs 40 % of the plot for Range's 24 dB, the Harsh cut rises 16 % for its 12 dB; a
    tag that would overlap the one before or a threshold chip is left out, and a plot under 56 px tall shows
    the cut alone. Alternative: a waveform in dB (vowels and esses alike near full height; the removed part a
    sliver).
84. **Rendering, as measured:** the Timeline is an opaque ring image with the background and grid in it,
    each column whole in itself and drawn straight into the pixels, so a scroll draws only new columns and the
    few under the static grid lines; the Cloud an opaque image shifted per frame with its backdrop in it; the
    spectrum a cached static layer under a path fill and filled ribbons (not stroked paths), 160 points; text
    and dashes cached as images, every blit on whole physical pixels. Tried and measured first: an ARGB data
    image blended over a drawn grid (10 % of a core at 200 %), chips at fractional positions (the renderer's
    resampling path: two thirds of a Timeline repaint), a shifted Timeline image, the spectrum rastered column
    by column (five times slower: every pixel in another row), 384 spectrum points.
85. **PLAN's `[.perf]` UI check is the snapshot tool's display timing**, reported, not gated: the frame
    clock and the parts that asked for a repaint, at 200 % into RGB images, in the drawing thread's CPU time
    so other processes' load does not count, against 3 % of a core at 60 fps. Alternatives: a Catch2
    `[.perf]` case (the tests run without a window system and the editor needs one); wall time (it moved 15 %
    with this machine's load and no code change).
86. **Meters:** the peak falls 20 dB in 1.5 s; the hold is the largest peak since a click reset it (also the
    cut's deepest); the cut is each frame's deepest record released at 30 dB/s; the read-out under the
    labels is the Ess cut now, ten times a second; the strip repaints at most 30 times a second. Alternatives:
    a hold that falls after 2 s (PLAN gives the click the reset); a read-out of the hold (the sidebar's totals
    hold the largest cut).
87. **Spectrum details:** the Harsh centre handle (removed by 169) sits on the 0 dB line beside Ess's handles, not on its
    curve as in mock E (a handle that moves with the cut is hard to grab); grabbing a handle selects its band;
    a click inside an overlap selects the band whose centre is nearer; Spectral's target is dashed (a
    reference, not a signal); the band titles carry the cut they take now (mock E's "ESS −7.0"); level labels
    in the left margin from 110 px of plot. Tokens `signalLine`, `meterPeak`, `meterRms` from mock E (Light
    derived), seven more contrast pairs at 3:1.

During M4 (2026-11-15; taken on the user's behalf, as above), the events sidebar, Learn, presets and settings
(`src/ui/DESIGN.md`, *Events sidebar*):

88. **The event list shows every ess of the last 60 s, caught or left alone** (Settled 56 left it to the UI):
    the events, with the time the chain stamped on them, and the ess candidates by Learn's rule that no event
    overlaps, with — for their cut; newest at the bottom, at most 256 rows. The totals count the caught ones
    (the events). Alternatives: events alone (the plan's "— for none" would never show, and the list would
    hide what the Cloud's grey dots and the histogram show); candidates alone (an event shorter than 25 ms or
    under the −24 dB floor would have a tag in the Timeline and no row).
89. **The feed's transport log** (`src/dsp/feed/TransportLog.h`): one entry per change of the chain's timeline
    offset or of the host playing (a start, a stop, a jump; nothing while it plays straight on), so the editor
    stamps any record as an event is stamped, song position or `~` elapsed time; measured to agree with the
    events' own stamps to the record. Alternatives: a time per history record (+1 MB per instance and per
    editor); `~` elapsed time for the candidates (two clocks in one list while the host plays).
90. **The mark is a span of records, not an event number:** a row, a tag or a dot marks its ess in every view,
    caught or left alone (the Cloud's grey dots can be marked now); one outside the zoom window freezes and
    scrolls back to it (Settled 80). Alternative: events only (a row left alone could not be marked).
91. **The Learn histogram:** Learn's own histograms (the live 60 s the audio thread keeps, or the capture), 24
    bars over Voice −24 … +24 dB (the candidates' floor to Threshold's top) or Allround −60 … 0 dBFS; bars whose
    centre lies over the threshold in the accent's fill, the rest in `signal`; the threshold a 2 px line,
    held at the edge beyond the axis; the median as the read-out; bars scaled to the tallest but never fewer
    than five esses to the full height; while listening "LISTENING", the seconds left and the esses so far,
    and a progress line along the baseline; *Learned* in the accent; *too few esses* with the count and
    "Threshold stays" (Settled 60). Frozen, the live histogram holds with the display; Learn's states always
    show. Alternatives: the threshold's whole range −36 … +24 (a fifth of it always empty), mock E's 0 … +24
    (the default threshold off the axis), the display model's candidates (not what Learn counts).
92. **Learn's result stays until the next edit**, decided in `LearnControl` (the processor's side, so it holds
    with no editor open): a gesture on any sound parameter (a control, a drag in the display, a preset, an undo
    or redo) dismisses it; the host's automation, Bypass and Listen do not; a click, Return or Space on the
    histogram does. Alternatives: the editor watching for edits (no rule without an editor); any parameter
    change (automation would clear it during playback).
93. **The sidebar reads the data four times a second and the mark at once**; its three parts (totals, list,
    histogram) are opaque and repaint alone; a list row is cached as an opaque image. Measured (the snapshot
    tool's timing, 200 %): 0.011 ms a frame, 0.07 % of a core, which puts the Timeline's total just over PLAN's 3 %
    (3.01–3.14 %). Alternatives: every frame (a repaint for each
    change, a quarter more of them); the whole sidebar per change (0.9 ms each, 0.3 %).
94. **Factory presets:** 25, the plan's 22 and Wide band, Bright pop, Centre vocal (a shape, a register and a
    stereo mode the plan's names leave out), from the M3 measurements and the controls' meaning, nobody having
    listened (*Presets*, `README.md`); absolute thresholds assume −18 dBFS RMS; no preset sets the latency.
    The processor still offers the host one program, as the family's do. Alternatives: the 22 alone; host
    programs as Inkcap's (every preset a host program; not the family's convention, and pluginval would
    exercise program changes for every format).
95. **Settings and help:** ⚙ holds Latency, Theme, Window size and Help as the frame built it; the Help dialog
    adds the display, the events list and Learn. Every control's help is a name and one sentence (`Help.cpp`;
    the self-test checks it): segments carry their group's, each meter its own, the display's targets their
    parameter's sentence with how to act on it after a semicolon. Alternative: tooltips (a second place for the
    same words).
96. **Keyboard and accessibility of the sidebar:** Tab runs header, toolbar, sidebar (list, histogram), Advanced
    row, control bar; in the list Up, Down, Page Up, Page Down, Home and End move the mark (and reveal it),
    Return reveals it, Escape clears it; Return or Space on the histogram dismisses a result. The list is an
    accessible list whose value reads the marked row, the histogram and the totals read as text.

During M4 (2026-11-15; taken on the user's behalf, as above), polish, performance and docs (`src/ui/DESIGN.md`,
*Performance*):

97. **The UI check is measured two ways and both are reported:** Settled 85's timing into the editor's own RGB
    images, and the editor in a real window (`timeWindow`: Xvfb's desktop at a global scale of 2 and of 1, its own
    frame clock, the programme played in real time on a second thread, the message thread's CPU time over 10 s).
    The window figure is the one a user meets; it is 31–33 % at 200 % (Settled 106; first reported as 12–13 %),
    about ten times the budget, and stays open for the user (*Open* 4). Alternatives: the image timing alone (blind to JUCE's window path and to repaints asked
    every frame, which a component without a window drops); the window alone (Xvfb's 100 Hz fallback clock and
    no compositor make it a Linux-on-Xvfb figure, not a desktop's).
98. **Every `update()` the frame clock calls repaints on a change only**, the kit's setters and
    `Segmented::update` included (it repainted every segment every frame to follow Spectral's dimming; it now
    compares the chosen index and a mask of dimmed segments). Alternative: repaint and let the renderer skip
    (a real window paints every one of them at the frame rate: 3.7 points of a core idle).
99. **Opaque chips are drawn as three copied pieces and four blended corners; meter bars as a rectangle with short
    rounded ends.** Measured faster (main view 0.02–0.03 ms, meters 0.015 ms a repaint); the look is unchanged.
    Alternatives: square chips (mock E's chips are rounded); filling the spectrum's lines in short runs (tried, no
    change within the spread, not kept).
100. **Low spectra:** the band titles start past the edge handles when the 0 dB line rises to their row; under
    64 px of plot the titles and the caption are left out; the caption is drawn over the input fill. Alternatives:
    a lower 0 dB line in a low spectrum (it would take the cut curves' room and move the tested geometry); no
    caption.
101. **The dialog card grows with its message** (a `TextLayout` of the card's width, at most the window less
    32 px). Alternative: a shorter help text (the help names every way to act on the display).
102. **The snapshot tool's vowels have scattered harmonic phases** (a fixed table; the segment plan and every
    level are as before). In phase they summed to a sawtooth whose peaks a display column shorter than the
    period misses, hatching the waveform at XL. Alternatives: a column peak over a trailing window (it would lag
    the waveform behind its cut by up to 12 ms, about 5 px at a 2 s zoom); leaving it (a look no recorded voice gives
    so strongly).
103. **`docs/screenshots` keeps the same 11 PNGs at 1×, regenerated:** the default in both themes, the minimum,
    the wrapped bar, Harsh, the Advanced row, Spectral, both Cloud bands, Learn listening and learned. The other
    sizes (S, XL, tall) and states stay in the snapshot tool's scenes. Alternative: adding XL and tall shots
    (two more large PNGs for sizes the tool already renders on demand).
104. **Not attempted in M4, left with the measurements for the user** (*Open* 4): repainting only the spectrum's
    changed strips, a 30 fps Timeline, a GPU renderer for the display. Each changes how the display is drawn
    or how it moves, beyond a polish pass.

After the M4 review (2026-11-15; taken on the user's behalf, as above; `src/ui/DESIGN.md`):

105. **The real-window timing counts only on the documented screen and at the scale it claims:** every case
    needs a 2560 × 1600 screen, so a plain `xvfb-run -a` prints no window figure, and the tool prints the scale
    the main view's image was drawn at and refuses a figure whose window did not take the scale it set.
    Alternatives: the old check of the window's size alone (it ran the 100 % case on xvfb-run's 1280 × 1024
    screen and printed 12.93 % as if comparable); a check of the screen's depth (JUCE does not expose it, and
    the depth was never shown to matter).
106. **The real-window figures, re-measured** (nine runs; `src/ui/DESIGN.md`, *Performance*): 31.4–32.7 % for
    the Timeline and 30.4–32.1 % for the Cloud at 200 %, 12.4–13.4 % at 100 %, on performance cores or unpinned;
    about a quarter more on the i9-12900K's efficiency cores. M4's 12.3–13.4 % at 200 % and 5.8–7.5 % at 100 %
    are withdrawn: no run reads 13 % at a verified 200 %, and 13 % is the 100 % cost, which fits a window that
    painted at 1× (not verified; the mode did not come back). *Open* 4 stays open with these numbers.
    Alternative: the review's "13–32 % at 200 %" (a range whose low end no checked run reproduces).
107. **The Timeline's removed part takes the colour of the band that took more in each column** (essFill or
    harshFill, 90 %), so a vowel only Harsh cut no longer reads as the Ess band's work (*Colours*). In Light the
    two fills are close (1.2:1), apart in saturation as the legend's swatches are. Alternatives: the span split
    in proportion (two colours in a pixel column, no clearer); essFill always (as built before the review).
108. **The sibilance line is one value per column, its loudest record, joined to the column before, and fades
    out over the axis' bottom 12 dB** (Voice: under Learn's −24 dB ess floor), running down into the fade where
    S falls under the floor; `text` at 85 % as mock E. Alternatives: every record's min–max span (solid mounds
    where S jitters hop to hop); a column's mean (it would hide the peak that crosses the threshold); a fixed
    cut-off a few dB over the floor (it still ends in bare strokes); a dimmer line (the fade already quiets a
    vowel's low S, and an ess's S is what the line is for).
109. **The Learn histogram's threshold line is knocked out of the bars** by a pixel of panel each side: in Dark
    line and fill are one colour. Alternatives: the line in `text` or `onAccent` over a bar (a second colour
    for one mark); bars kept under a headroom (the line already stands 6 px over the tallest bar; the trouble
    is across a bar, not above it).
110. **Learn listening: the label in `text` over the part still to come and in `onAccent` over the part done**
    (`onAccent` on the 45 % fill was 2.97:1 in Dark). Alternative: a solid remainder dark enough for 4.5:1 (it
    reads as done).
111. **Freeze held takes the accent** (an `essText` border and icon on `selectedTint`) **and shows a play
    mark**; Light's plain "on" fill was 1.1:1 on the toolbar. The events toggle keeps the plain "on": the
    sidebar beside it is its state. Alternatives: a "Frozen" caption over the plot (another mark on the data;
    the time axis already counts the seconds behind); the accent for every "on" tool button (the events toggle
    is on by default, so the accent would sit there always).
112. **A dimmed control that can still be edited keeps its label in `secondary`** (4.5:1); its value read-out
    and arc show the dimming; `faint` stays for inactive marks (disabled buttons, a dimmed arc, the Spectral
    segment in Live). **Light's `signal` is #868c94** (3.05:1 on the background), not PLAN's #9aa0a7 (2.37:1),
    so the waveform and the histogram's bars meet the 3:1 the editor sets for display graphics; three pairs
    join the self-test. Alternatives: `faint` labels (2.31:1 in Light); the old signal with a written
    exception.
113. **A/B's right-click offers the copy its help promised** (*Copy A to B* or *B to A*, from the active slot,
    as the family's header and Inkcap do), confirmed in the status line, **no undo step**: the slots are UI
    state (`AbCompare` writes them without an undo manager) and UI state is never undoable. Alternatives:
    dropping the help's clause; an undo transaction around the copy (it would change nothing a user can hear).
114. **Another edit inside a wheel or arrow burst closes the burst first** (Home, End, Delete, typing, a click,
    the accessibility interface), so it is a step of its own and the arrows after it count. Alternative: folding
    it into the burst (one undo step for Up, Delete, Up: the reset would vanish from the history).
115. **A session restored off the message thread is followed on it** (`AsyncUpdater`), so no component or
    display-model code runs on the host's thread (JUCE's LV2 wrapper restores from `retrieve`). Alternatives:
    `MessageManager::callAsync` with a `SafePointer` (a message allocated per restore, the same effect); the
    family's synchronous follow (a whole frame on the host's thread, racing the frame clock).
116. **Whisper and Audiobook are distinct presets:** Whisper keeps Spectral and Focus 85 with Range 4 (a light
    touch on a voice that is noise throughout); Audiobook takes Split, Threshold −16, Range 6 and a fixed
    40 ms release (an even cut over long listening). Both still unheard (*Open* 3). Alternative: keeping them a
    dB of Range apart and saying in the README that they are provisional twins.

During M4b (2026-11-15; taken on the user's behalf, as above), the editor's CPU in a real window (`src/ui/DESIGN.md`,
*Performance*):

117. **The editor's budget is 5 % of a core at the full clock at 200 % on Linux**, measured by the snapshot tool's
    image timing as JUCE's Linux window paints (ARGB images, each asked area cleared and painted under a clip, the
    frame clock at 60 fps, the clock printed); it read 4.1–4.5 % under a background load. The real window's figure
    is reported with its clock and cycles, not gated (Settled 97 stays). It replaces the plan's 3 %, which the
    image timing met only by leaving out the window's format and its clears. Alternatives: 3 % with the Timeline at
    30 fps (3.7 % measured, a coarser scroll; Settled 121); a budget on the window's own figure (the same build read 12 % under load
    and 31 % on a quiet machine, with the governor's clock); a GPU renderer (Settled 122). Under load the window's own
    cycles, as a share of a core at the full clock, read 5.2–6.1 % (M5 review; Settled 145): 1–2 points over the image
    timing, from what the model leaves out (the X put, the message loop) and what a loaded memory costs in cycles. The
    budget stays on the image timing with that gap in view.
118. **What the window's 31 % was**, measured (Xvfb at 200 %, callgrind over the message loop, per-part cycle
    counters): the governor ran the message thread at 0.85–0.94 GHz under its light load, five times slower than
    the image timing's flat-out 4.9 GHz; JUCE's Linux window paints into an ARGB shared-memory image whenever the
    server has 32-bit pixels, clears each dirty rectangle (3 % of the thread) and takes an RGB image into it pixel by
    pixel (66 %); the spectrum built its paths over its whole height every frame; every part repainted all of
    itself. Not the cause: the shared memory (a second blit in the same paint costs the same) or the X server.
    Alternative: the plan's working theory alone (it named the blend, not the clock).
119. **The display's large cached images are opaque ARGB, copied with the source blend mode, at whole scales**
    (`opaque` in `DrawCache.h`): the Timeline's ring and axis, the Cloud's image and axes, the spectrum's static
    layer, the meters'; drawn only inside the clip. 0.49 M cycles for the Timeline's plot against 2.14 M from RGB
    (hot caches). At a fractional scale they stay RGB and are blended: a part's edge pixels are partly its
    neighbour's there, and a copy would leave them half transparent. Alternatives: ARGB blended (3.7 M cycles);
    painting straight into the window's image (JUCE's internals); RGB everywhere (as built in M4).
120. **Each part asks for the area that changed:** the Timeline its plot and the Cloud its plot with 9 px around it
    when they only scrolled; the spectrum the rows its curves moved in, before and after, across the width, and the
    titles' row when a title changed, with the titles' cut taken in the frame clock so nothing else changes what a
    frame shows; anything else repaints the whole part. One band of rows: 0.41 ms a spectrum repaint at 200 % against
    0.90 whole. Alternatives, measured: strips of 8, 16, 32 and 80 points (0.70, 0.54, 0.45, 0.44 ms: the renderer's
    cost follows the clip's bounds and its rectangles), each strip's column painted under its own clip (no gain), the
    titles' row painted apart (no gain).
121. **The rates stay:** the main view at the display's frame clock, the spectrum and the meters at 30 fps. A 30 fps
    Timeline took the image timing from 4.69 to 3.72 % and scrolls in steps of 5 px at the default 6 s zoom (15 px at
    2 s). Alternative: the 30 fps Timeline (under 4 % but not under 3 % either, against the smooth scroll the
    Timeline is for).
122. **No GPU renderer for the display in v1.** JUCE's `OpenGLContext` would upload the changing ring image as a texture
    every frame through the component path (a scrolling texture needs a custom GL renderer), cannot be measured here
    (Xvfb has only a software GL, whose threads the window timing does not count), is new to the family, and brings a
    GL context into Linux hosts' windows, where JUCE's child-window GL is a known source of host trouble; the software
    path now meets its budget. Alternative: an `OpenGLContext` on the display, measured on a real desktop first (left
    for later, with *Open* 4's remaining points).
123. **The timing reports what it measures:** the image timing prints the clock it ran at; the window timing prints the
    message thread's user-space cycles, its clock, and the share of a core those cycles make at the full clock the
    tool measures flat out (cycles only on performance cores of a hybrid CPU; under load the same frames take more
    cycles, so this is a guide, not a gate). Three self-test checks repaint the Timeline, the Cloud and the spectrum
    only where they asked, frame after frame at 200 %, and compare with a whole repaint pixel for pixel (208 checks; at
    150 % too since the M5 review, 211, Settled 144).
    Alternatives: CPU time alone (it hid the clock); a Catch2 case (the tests run without a window system).

During M5 (2026-11-15; taken on the user's behalf, as above), the manual and the user-facing docs (`docs/MANUAL.md`,
`docs/RELEASE_NOTES.md`, `README.md`):

124. **The version stays 0.1.0 for the first release.** Every released sibling (Cerulean, Umber, Mulberry) shipped
    its first release at 0.1.0, the installer compares these versions (`installer/PLAN.md`: "installed 0.1.0 →
    updates to 0.2.0"), and a 1.0 would claim a maturity that the open listening pass, the unheard presets and the
    untried DAWs do not back. "v1" in this plan names the first release's feature set, not its number. The next
    release that changes Halite bumps `project()` (Logic caches AU validation by version). Alternative: 1.0.0 now,
    as the milestone's name reads (the header shows the version, so every screenshot would be regenerated with it).
125. **The public docs never point to PLAN.md**, which is local only (`.gitignore`): `README.md` and
    `src/ui/DESIGN.md` point to the manual or a NOTES file instead, or say it in place, and the manual and the
    release notes stand alone. The NOTES and about 110 code comments still cite PLAN.md; they are developer notes,
    left for the user to decide (*Open* 5). `tools/corpus/README.md` points to the detector's NOTES since the M5
    review. Alternative: rewriting every citation now (code other work may be touching, and
    comments outside this milestone's docs).
126. **Release notes per plugin, in `docs/RELEASE_NOTES.md`:** the family has no changelog, and the suite release's
    notes (`release.yml`) carry one generated line per plugin, so Halite's notes live beside its manual, where the
    release page can link them. Alternatives: a root `CHANGELOG.md` (shared with every plugin and session); the
    suite's line alone (no place for known issues).
127. **The manual's numbers are the held-out half's**, rounded, with the corpora named; a figure from the tuning half
    says so. The share of /s/ cut at the default (71 %) is given with its reason (the quietest quarter is left
    alone by design), not hidden behind the separability gate. Alternatives: the tune numbers (a little better, not
    independent); no numbers (the lane's promise is that the job is measured).
128. **Nothing public leans on the name or on Open 1's legal questions:** the docs call the plugin Halite and build
    no story on the mineral (no salt metaphor, no accent taken from rock salt), make no trademark, uniqueness or market
    claim ("the only", "none of the open de-essers"), and do not mention the legal checks (`LEGAL.md`).
    A rename touches the word in `README.md`, `docs/MANUAL.md` (and its screenshots' wordmark),
    `docs/RELEASE_NOTES.md`, the root README's row and the code. Alternative: a "working name" note in the README
    (dropped: Open 1 is to be settled before the release, and a release that says its name may change only
    confuses).
129. **The manual shows five of the eleven screenshots** (the default in Dark, the Advanced row in Light, Harsh, the
    Cloud, Learn's result in Light), with a line saying they show the snapshot tool's synthetic voice. First kept
    from M4 on the belief that M4b renders them pixel for pixel; they do not (1–3 levels in 255 in the display, from
    the ARGB images), so after the M5 review all eleven come from the M4b build (Settled 142). Alternatives: M4's
    (invisibly not what the build draws); scenes of a recorded voice (the snapshot tool plays its synthetic
    programme only).
130. **The factory presets' table moves from the README to the manual**, which users read: what each changes and
    what it is for, under the statement that none has been listened to. The README points there. Alternative: both
    (two tables to keep in step).
131. **The editor's CPU, as the manual and the release notes give it:** the drawing's cost at the full clock (about
    4–4.5 % at 200 %), and beside it what a meter shows for the window (9–10 % under load, about 20 % on a quiet
    machine) with the reason (the governor's clock), the 120/144 Hz caveat and what is not measured. Since the M5
    review each says what it is: the quiet figure one run of a pre-release build, the high-refresh one an estimate
    (two to two and a half times), every window figure Xvfb's.
    Alternatives: the budget's figure alone (a user's meter would contradict it); the window's alone (it measures
    the governor as much as the editor).
132. **The README keeps a short *Status* section** (version, what is verified, what is not, where the known issues
    are) in place of the milestone narrative it carried; the siblings' READMEs have none. Alternative: the
    siblings' form without it, which would hide that nobody has listened yet.
133. **Root changes:** the root README's plugin table gets Halite's row in the family's wording, and the root
    `CLAUDE.md` Halite's docs and editor. Left for the user: Halite's line in `installer/plugins.tsv` (another
    session's area); until it is there, the README row and the manual's "use the installer" point at an installer
    without Halite. Alternative: no README row until the installer carries Halite.

During M5 (2026-11-15; taken on the user's behalf, as above), packaging and validators (*Measured status*, M5,
packaging and validators):

134. **The local tarball checks the packaging; the release's comes from CI.** `tools/package.sh halite build-dev` packs
    build-dev's Release build without LTO, as CI's Linux job does on Ubuntu 24.04 with GCC 13, so the release needs glibc
    2.38 and GCC 13's C++ runtime (the release notes say so). Left for the user, since the script is the suite's: it ships
    neither `docs/RELEASE_NOTES.md` nor the screenshots the manual shows, nor the fonts' licence (*Open* 5); the
    manual's install link is absolute since the M5 review (Settled 146). Alternatives: the script's own fresh LTO build
    (a second build directory on a nearly full disk, and not what CI ships); editing `tools/package.sh`.
135. **clap-validator 0.4.1**, the release binary pinned and checked against its published sha256, validates the CLAP.
    Alternatives: building it from source (a Rust toolchain for one check); 0.3.2 (2023, older tests).
136. **A saved session is the same bytes after a reload:** `getStateInformation` adds `stateVersion` again after
    `latencyMode`. A restored tree already carried the version, so a reloaded session saved the two attributes in the
    other order; hosts compare chunks to tell whether a project changed. Keys, values and format are unchanged, and
    sessions saved before load as they did. Alternative: leave it (clap-validator fails it, a reloaded project could
    read as modified).
137. **Two clap-validator warnings are accepted.** *process-audio-denormals* (over 2× in some runs) times the validator
    making denormal input inside its timed loop, 1.65 ms of its own per pass against 0.1 ms for noise, beside about
    2 ms of Halite; a host timing `process()` alone measured denormal input at the cost of silence. *state-invalid-random*:
    clap-juce-extensions reports success after JUCE's `setStateInformation`, which returns nothing; Halite ignores state
    that is not its own (tested). Alternatives: flushing denormal input to zero (the idle output would no longer be the
    input bit for bit); patching the wrapper (a shared dependency).
138. **The Standalone's smoke test** runs where it cannot reach the user's sound: in a user and mount namespace with
    `/dev/snd` hidden, no sound server and a scratch home, ALSA's default being its null device, on Xvfb, closed as its
    close button closes it (`WM_DELETE_WINDOW`); once more under valgrind memcheck for leaks and memory errors.
    Alternatives: the real device (the user's speakers and session); the kernel's dummy card (needs root).
139. **Portability, without Windows or macOS to build on:** the code read for the usual breakers, and every Halite
    source compiled in 32-bit mode, where `int64_t` is `long long` and `size_t` is not `uint64_t`, as on those platforms
    (a probe with both mismatches fails there; Halite's sources pass). Fixed: test names in ASCII, as the siblings', since
    ctest carries them through CMake's and Windows' encodings; Speed Auto's counter `std::int64_t` instead of `long`
    (32 bits on Windows); three missing standard includes; one string in `HaliteMeasure` with bytes cp1252 lacks;
    `plugins/halite/.gitattributes` keeps `.f32` and `.wav` binary (git guesses from a NUL in the first 8000 bytes; the
    sparest golden file has 17). Alternative: `-ffp-contract=off` for Halite on Clang, so Apple silicon rounds as x86
    does (the family passes on macOS CI without it; the golden gate's −60 dB covers last-bit differences).
140. **`ci.yml` is left as it is:** Halite's entries are the family's (Linux: build, tests, self-test, pluginval on the
    VST3 and the LV2, package; Windows and macOS: build, tests; auval on macOS). Proposed for the user: a pinned,
    checksummed clap-validator step in the Linux job with warnings allowed. Alternative: adding it now (another
    session has uncommitted edits in `ci.yml`).

During the M5 review (2026-11-15; taken on the user's behalf, as above; `src/ui/DESIGN.md`, *Measured status*, M5
review):

141. **The opaque images are copied only in JUCE's software renderer** (`opaque::draw` checks the context's type):
    Linux's window and Windows' fallback renderer, the code M4b measured. Direct2D, Windows' default, maps the source
    mode to `D2D1_COMPOSITE_MODE_SOURCE_COPY`, and `DrawImage` in any mode but source-over "will be extended to
    transparent up to the current axis-aligned clip" (Microsoft's documentation; JUCE 9's
    `juce_Direct2DGraphicsContext_windows.cpp` adds no clip of its own), so the Timeline's second ring piece would wipe
    out the first and its axis the plot, and the Cloud's axes its image. Direct2D and CoreGraphics now blend the
    opaque image, which gives the same pixels. Not run on Windows. Linux is unchanged: the scenes render as before and
    the image timing reads 4.10 / 3.94 % (the RGB path read 5.76 % for the Cloud). Alternatives: copies only under
    `JUCE_LINUX` (also blends in Windows' software renderer, where the copy is safe); the clip reduced to the
    destination before the copy (JUCE clips Direct2D with layers too, and nothing here can check how the extension
    meets them); `D2D1_COMPOSITE_MODE_BOUNDED_SOURCE_COPY` (JUCE's mapping, a shared dependency).
142. **`docs/screenshots` regenerated from the M4b build:** at 1× a translucent fill rounds differently on an ARGB
    pixel than on an RGB one, so every screenshot's display differs from M4's by 1–3 levels in 255 (7,550–105,890
    pixels); the same sources built with RGB images reproduce M4's eleven byte for byte, which settles the cause. M4b's
    "pixel for pixel as before" (Settled 129, *Performance*) is corrected. Alternative: keep M4's and only reword
    (invisible, but not what the build draws).
143. **An External key with nothing routed stays silent, and the manual says so:** with the side-chain bus off Halite
    hears the input; on but unrouted, the detectors hear silence and nothing is cut. Alternatives: fall back to the
    input on a silent key (a dry vocal's pauses would let a keyed reverb return be de-essed by its own content, the
    opposite of keying); fall back after a stretch of silence (the same later, and one more constant); neither could be
    tried in a DAW here.
144. **The partial-repaint checks also run at 150 %,** the part a point in from the image's corner so it sits on a half
    pixel, the clip on the asked rectangles' physical pixels as JUCE's Linux window sets it (at 200 % the same as
    before): the RGB path's clipped pieces, resampled, equal a whole repaint for the Timeline, the Cloud and the
    spectrum (0 pixels apart). A piece cut one pixel short at a fractional scale reads 2, 740 and 5818 pixels apart, so
    the check sees such a fault; `shown` stays as it is. 211 checks. Alternative: widening `shown` by a pixel without a
    case that needs it.
145. **The snapshot tool prints the 5 % budget** beside the image timing, and the window's share at the full clock as a
    guide beside it, not against it: that share read 5.2–6.1 % under load (the M5 review's runs; one later run 5.3 %).
    Alternative: judging the window's share by the budget (Settled 117 put the budget on the image timing because the
    window also measures the governor and the load).
146. **The manual's and the release notes' install link is absolute** (the root README's *Installing* on GitHub), so it
    also works in the tarball, which carries no root README. Alternative: the siblings' relative link (dead in the
    tarball).
147. **The release notes' Windows and macOS rows read "pending the first CI run"** and the README's *Status* says no CI
    run has built Halite, until one has. Alternative: "built by CI" (not yet true: the folder is untracked).
148. **The Navy restyle (M4c) as planned** (*UI restyle: Navy*): the user approved the plan on 2026-11-16 ("Looks
     great"), with N1–N8 as recommended: navy canvas and amber accent, Navy as the tools lane's look, Inter and
     JetBrains Mono kept, coral-red caution, disc knobs with the read-out under the disc, the two-tone waveform with
     the feed's `outputRms`, Light's amber split into fill and ink with the removed part's ink edge, class names kept.
     Alternatives are in that section's table.
149. **The Cloud's top margin is filled across the whole width, under the axes image** (M4c, step 1): with the Navy
     tokens the 150 % partial-repaint check read 1 pixel apart (one level in 255), the pixel where that fill and the
     left axes image each cover half at the part's half-pixel offset, two partial coverages that round differently
     under a partial and a whole repaint. With an opaque ground under the seam both read alike (0 pixels apart at
     200 % and 150 %); the fill grows by 32 × 4 px. Alternatives: a tolerance of one level in the check (it would also
     pass a real seam fault of one level); widening the clipped image piece by a pixel at fractional scales (*Settled*
     144's alternative: tried, still 1 pixel apart, so not the cause).
150. **The disc knob's read-out sits under the disc, not under the ring's box** (M4c, step 2): the arc opens at the
     bottom, so the box's lowest 8 px hold only the disc; the read-out starts 3 px under the disc (2 compact) and the
     knob grows by 8 px, not 16: 100 / 80 px (compact 81 / 67) with the label. The bar keeps 128 / 100 px in one row
     and 152 / 130 wrapped (the two rows centred, 6 px apart); disc centres share one line; the Risk's fallback (the
     read-out inside the disc at compact sizes) is not needed. Typed entry opens 4 px taller than the read-out's line,
     over it. Alternative: the read-out under the 76 px box (+16 px), which needs 158 px in the wrapped bar.
151. **The disc knob's details** (M4c, step 2): the large knob reads short (no unit) in the band's ink and the small
     ones with their unit where it fits (`8.0 dB`, `70 %`), short otherwise, as mock N; arcs 2 px, the disc 8 px inside
     the ring's radius, the notch 2 px. The rim is `zeroLine` in both themes (the plan's Dark `meterPeak` #3a4462
     against `zeroLine` #343d57 differ by too little to see, and one token needs no theme test). Alternative: the
     rim per theme as planned.
152. **Bordered buttons are raised** (M4c, step 2): tool buttons, menu buttons and More fill with `raised` and take a
     `zeroLine` border under the pointer, as mock N; "on" (the sidebar toggle, More open) is `trackActive`, or `track`
     where `trackActive` is `raised` itself (Light), as the mock's Light toggle; corners 6 px everywhere (the toolbar's
     22 px buttons were 5). Alternatives: a new token for "on" (the plan fixes the token list); the old transparent
     off state (its "on" fill is invisible on Light's toolbar).
153. **Marks in the band's ink, not its fill** (M4c, step 2, N7): the band pill's dot is the ink, hollow unselected and
     filled selected (selected text SemiBold, unselected pill `raised`); the Harsh switch's track off is a `track`
     well with a `line` rim and a `secondary` knob (the mock's `faint` knob reads 2:1 in Light), on the band's ink;
     the header cube's fill carries a 1 px `removedEdge` outline (Light only). Alternative: the cube as the mock, no
     outline (1.7:1 on Light's header).
154. **The two-tone waveform's core** (M4c, step 3, N6): a column's core is its largest record `outputRms`, held
     inside the peak, and is left out where the column's peak half-height is under 4 px (the mock's rule, per column),
     so quiet passages and a low main view read as one tone. Drawn in one pass: the peak above and below the core,
     then the core, so only the two pixels the core's edges share are blended twice. Alternatives: the core skipped
     only where the whole plot's half-height is under 4 px (quiet columns then show a sliver of core); the core over a
     full peak span (every core pixel drawn twice).
155. **The removed part's edge** (M4c, step 3, N7): 1 logical px of `removedEdge` on the Ess removed part, only where
     that part is at least as thick as the edge (thinner, it read as a dark cap on a vowel's peak), joined to the
     column before inside a run so a steep flank stays outlined. Harsh's removed part has none: its burnt orange
     reads 2.6:1 on Light's paper at its 90 %, but as a broad saturated area with the Harsh cut under the plot
     repeating it, and an ink outline round every vowel Harsh touched cluttered the view. Alternatives: the edge on
     every removed part (Harsh's in `harshText`); edges per column, not joined (dotted on steep flanks).
156. **Chips, dots and totals** (M4c, step 3): event tags and threshold chips are round (corner = height / 2) in
     JetBrains Mono Medium, as the mock's weight 500 (navy on amber reads firmer); `ChipCache` copies a round chip's
     middle and blends its two ends whole, keyed by the corner too. The Cloud's filled dot (where Halite left an ess)
     and the totals' largest cut take `essText`: marks and accent text in ink (N7), as in the mock. The threshold
     dashes are 6 / 4. Alternatives: Regular weight as before; the Cloud dot in `essFill` with a `removedEdge` ring.
157. **Spectrum handles** (M4c, step 3): a 5 px disc in the band's ink (the mock's r 6 with a 2 px stroke) inside a
     2 px `canvas` ring; the other band's handle stays hollow (a 2 px ink ring on canvas), so the selected band still
     reads at a glance; 1.5 px larger under the pointer. The titles' low-spectrum shift counts the ring. Alternative:
     both bands' handles filled, the selection shown by the tint alone.
158. **The hanging cut takes the ink edge** (M4c, review, N7): in Light the Timeline's Ess cut hanging from the top
     read 1.56:1 as bare fill, beside the meter's Cut bar in ink. Its lower outline takes 1 logical px of `removedEdge`
     where the cut is at least that deep, joined to the column before as the removed part's edge is (Dark's token is
     transparent, so Dark is unchanged). Alternative: the cut in `essText` like the meter's bar (a heavy brown block
     over the waveform's top).
159. **An ess left alone in the Cloud is a `signal` dot** (M4c, review): `meterPeak` read 1.42:1 in Light and 1.95:1
     in Dark, and the dots are data. `signal` keeps them grey and quiet at 3.29:1 / 3.26:1 (the waveform's pair). The
     Cloud legend's before and after marks are drawn as the plot draws them, in the ink. Alternative: `secondary`
     (4.5:1, louder than the cut esses' stems).
160. **Light's band tints are 1.3 times Dark's** (M4c, review): the spectrum's tints keep their selected and unselected
     alphas (Ess 0.11 / 0.05, Harsh 0.16 / 0.06), and Light, a paler fill on a paler canvas, multiplies them by 1.3,
     so the selected Ess band lands on the mock's 0.14 and the unselected one stops reading grey. Alternative: one
     alpha per theme as the plan's sentence (0.10 / 0.14), which drops the selected/unselected step.
161. **The dimmed Harsh chip's text is `text`** (M4c, review): with Harsh off the chip's fill is harshFill at 60 %,
     on which `onAccent` read 2.45:1 in Dark; `text` reads 6.37:1 there (8.55:1 in Light, where it equals `onAccent`).
     A contrast pair gates it, with two more the review found unlisted: `text` on an "on" button and `harshText` on
     `raised`. Alternative: keep the chip's fill opaque while Harsh is off (it would no longer show the band is off).
162. **Focus is shown as Vowel Guard** (issue #18, 2026-12-03; the maintainer's decision after a beta tester found
     Focus unclear): the parameter's name, the control bar's label, its accessible name and the docs say Vowel Guard,
     and the help line explains it by ear in one sentence, as every help line is: "Higher: bright vowels and sung
     notes are left alone; lower: every bright sound counts as an ess (Voice only)." The ID `focus`, its range,
     default and behaviour are unchanged, so presets, sessions and automation load as before. The 0.1.0 release
     notes keep Focus; an *Unreleased* section names the change. Alternatives: the issue's three-sentence help line
     (the self-test holds every help text to one sentence); renaming the detector's internal Focus too (the NOTES and
     `DetectorSettings` say Focus for the cue weight; a line in the NOTES maps the two).
163. **Solo buttons in the band pills** (issue #17, 2026-12-03; the maintainer's decision: a solo plays the band's
     trigger, what its detector hears): an "S" in each pill's round end sets `listen` to that band's trigger, or back to
     Output when it already is; it lights whenever `listen` is that trigger (menu, automation), so one at most is lit.
     It drives the parameter alone: no new choice, no stored state, no undo step (Listen's rule), and it never selects
     the band. Harsh's is dimmed while Harsh is off and still works, a step quieter as Spectral's segment in Live: off,
     a `lineSoft` rim and the "S" in `faint` (`line` and `secondary` under the pointer; the "S" is its mark, the status
     line names it); lit, hollow, rim and "S" in the band's ink (review: off, it had looked as Ess's). Look: a 16 px
     disc, `track` well and `line` rim off, the band's ink with a `surface` letter lit (four new contrast pairs: 53
     Dark, 54 Light); hit area 22 × 22. Its accessible role is a toggle button whose press and toggle both click (JUCE's
     own toggle action would flip the button, not Listen). The pills grow from 92 to 116 px, sized from their content
     (dot, Harsh in SemiBold, the switch, the solo), which moves the bar's breakpoints to 1042 (wide) and 896 px
     (wrapped). Alternatives: the S beside each pill's name, the two not aligned (Ess's would sit where Harsh's switch
     is); a separate solo column outside the pills (more width); the dimmed solo's "S" kept in `secondary` while off
     (the label rule; it then looked undimmed); the whole solo at an alpha (the "S" cannot stay at 4.5:1 in Light and
     still look dimmer); the solo also selecting its band (the brief asks only for Listen); a click on a solo restoring
     the Listen choice before it (the brief: back to Output).
164. **The events sidebar resets** (issue #16, 2026-12-03; the maintainer's decision: on a click on the totals and when
     the host's transport starts; the totals, the list and the histogram clear, the display's minute and Learn do not):
     a mark in records (`DisplayModel::resetSidebar`, `sidebarSince`), not a deletion, so the Timeline's tags and the
     Cloud's dots keep their history and a mark older than the minute changes nothing. A click marks the feed's newest
     record and past every ess listed or open; frozen, the sidebar empties at once and the display stays frozen. The
     start comes from the feed's transport log, which already carries the host's playing state per change, read
     lock-free (`dsp::TransportStarts`: an entry that plays after the transport stood still for 0.2 s or more of the
     feed's clock, timed from the entry that stopped it, so a host dropping "playing" for a block or two at a locate or
     a loop wrap resets nothing (two blocks of 4096 at 44.1 kHz last 186 ms); never the first entry of a rate), rather
     than a new atomic: the log marks the start's own record, also for an editor that opens later (a start in the last
     minute carries to a new editor; a click's reset ends with its editor), and adds nothing to the audio thread. A host
     that stops calling `processBlock()` while stopped, with no stopped block, logs no stop and its next start resets
     nothing: documented as a known limitation (feed NOTES, MANUAL), because the feed's clock counts processed samples
     and shows no gap; a wall clock on the audio thread would misread offline bounces slower than real time and hosts
     that suspend silent plugins while playing; a stop noted at `reset()` reaches VST3 alone (JUCE calls it from
     `setProcessing (false)`; CLAP's stop_processing and LV2 do not), on a thread the host picks, and has no length on
     the feed's clock, so the 0.2 s rule would drop it. After a reset the live histogram counts the display's own
     candidates since the mark (Learn's rule on the history's S, as the Cloud's dots) instead of Learn's audio-thread
     histogram, which cannot be cut at a time, until the mark is older than the minute. Learn (its capture, result and
     Learned mark) is not touched. The "tooltip" is the status line, as for every control (Halite has no tooltip
     windows); a hover frame as on a finished Learn histogram; a right-click does nothing. Return or Space with the
     totals in focus (first in the sidebar's Tab order), and the accessible press: the totals are an accessible button
     whose value reads them, so screen readers say they act. The help line puts the action first and fits whole at the
     minimum width: "Click to reset; the esses cut in the last minute or since a reset." (Settled 165 adds Harsh.)
     Wording after a reset: "since the reset" in the empty list, the histogram's empty message and the accessible texts.
     Alternatives: an atomic transport flag polled by the editor (misses a start while the editor is closed or a
     stop-start inside one frame, and marks the frame, not the start); deleting the lists (would clear the views' tags);
     a since-histogram on the audio thread inside Learn (more audio-thread work and a change to Learn for a UI reset);
     resetting the In/Out/Cut meters' holds too (not asked).
165. **A Harsh line in the totals** (issue #15, 2026-12-03; the maintainer's decision: the Harsh band's average cut over
     the time it cut more than 0.5 dB and its largest, while Harsh is on): computed in the editor from the display
     history's records (`harshDb`, already in the feed), over the ess totals' window (the last 60 s, or since a reset)
     at the sidebar's data rate, so no new atomic and nothing on the audio thread. Averaged over records (time), not
     over Harsh "events": the Harsh band has no events of its own. Drawn as an 18 px row under the ess columns, "HARSH"
     under caught, the average under avg, the largest under max, in `harshText`; em dashes while it has cut no more than
     0.5 dB; the totals grow from 60 to 78 px and back at once when Harsh switches. The totals' help line names both
     bands and still fits whole at the minimum width: "Click to reset; Ess and Harsh cuts in the last minute or since a
     reset." Alternatives: a per-block Harsh tally on the audio thread published through atomics (the history already
     carries the figure); a share of time cut as a third figure (not asked); Harsh figures inside the three ess columns
     (two bands in one number).
166. **Help lines say what a control does to the sound** (2026-12-04; the maintainer's decision after a review of
     every plugin's tooltips): each line leads with the effect in a musician's words, then which way to turn it or
     what each choice is for ("Lower it to catch more esses, raise it to catch fewer; …"; Shape and Detection name
     what each option suits), and keeps how to act on it (click to reset, right-click to copy, the shortcuts). Still
     one sentence each. The lines quoted in 162 and 165 now read "Turn it up if bright vowels or sung notes get cut,
     down if Halite misses esses (Voice only)." and "Ess and Harsh cuts in the last minute; click to reset the
     count." The self-test adds that every line, the display's hints included, shows whole in the status line at the
     default size (1200 × 720; `StatusLine::fits`). Where the title already says it (Previous preset, Next preset,
     Settings), the line keeps its wording. Alternatives: two sentences where one is cramped (the one-sentence rule
     keeps the status line to one glance); tooltips beside the status line (162's alternative, still rejected).
167. **Vowel Guard starts at 50 %** (issue #35, 2026-12-07; the maintainer's decision; supersedes 53's default): new
     instances and Init start at 50 %; sessions and user presets keep the value they were saved with, and Choir and
     Backing stack set 70 % (sung, low thresholds, meant to leave sung notes alone). Measured at 50 % (*Measured
     status*, *Vowel Guard 50 %*): every gate that passed at 70 % still passes; what 53 named as 70's reason moves
     as its sweep said: VocalSet's bright failure stays at its size on one recording more on each half, the flat
     synthetic spectrum (reported, Open 2) is cut by up to 5.3 / 6.2 dB, the separability decisions rise 0.08 / 0.05
     points, and the /ʃ/ class gains 0.1–1.5 points of label frames at the default. The default Threshold stays: Learn
     over tune still reads −16.98 dB. The golden renders hold fixed settings at Focus 70 and are unchanged. The
     regression bounds that read the default were re-derived (committed tier, `[m1]`'s tune); the flat-spectrum case
     and the stop's-burst case keep their measured settings at 70 %. Alternatives: 70 % (53); 50 % for Voice presets
     too (Choir and Backing stack would lose the margin their low thresholds rely on); moving the gates' Focus with
     the default only in the plan (the CI bounds would then test a setting nobody starts at).
168. **Band chips in the spectrum** (issue #43, 2026-12-09; the maintainer chose option B of the mocks): each band gets a chip-size copy of its control-bar pill (dot,
     name, Harsh's switch, solo; 22 px tall, so the solo's 22 px hit area fits in the round end), centred under the
     band 4 px above the frequency axis. Always visible and always clickable: they stay in a low spectrum (where the
     titles give way), never overlap (where they would come within 6 px they sit side by side) and stay inside the
     plot; Harsh's stays where its band would be while Harsh is off. They drive what the pills drive: a click selects
     the band, the solo latches Listen to the band's trigger and back (no undo step; lit with the pill's), the switch
     is `harshOn` (one undo step); the S and the switch never select. Being child components, they take the pointer
     before the handles, edges and regions under them. Tab reaches them after the toolbar; they are titled
     "Spectrum: …" apart from the pills. The band titles keep their name and cut. Alternatives (the mocks): A, the
     controls after each band's title (they collide with Ess's title on a narrow Harsh band and share the handles'
     row); C, a fixed legend row by the caption (furthest from the bands, over a loud low end); a right-click menu or
     Alt-click on a band (the maintainer wanted the controls always in view); the solo held while pressed (it latches,
     as the pill's).
169. **A band drags whole from its region** (issue #44, 2026-12-09; the maintainer's request): a drag inside a band's
     tinted region moves the band sideways. Ess moves Detect Low and High by one ratio, its width in octaves kept, both
     in one undo transaction; Harsh moves Freq, Width kept. At the range's ends the band stops whole rather than
     narrowing. A click (under 3 px) still only selects; a drag selects too. Hit order unchanged (chips, handles,
     edges, regions); where regions overlap, the nearer centre, the selected band on a tie. Shift held from the press
     drags fine from the first pixel (it re-anchored on the first move before, the handles included). Alternatives:
     Ess squeezing against the range's end (the band would change width under a move); the region grabbing before
     the edge lines (an edge would be ungrabbable inside an overlapping band). Harsh's centre handle is gone with
     it (the maintainer's decision): the region drags Freq, so the disc only crowded the 0 dB line and the Ess
     handles beside it; its edges still drag Width.
170. **The knobs' focus ring is open at the bottom** (issue #46, 2026-12-11): the kit's full circle crossed the
     read-out under every disc knob. The open arc Galena took (its Settled 98) is now the kit's only focus ring for
     `RingKnob`, the option gone, so Halite, Galena and Basalt's coming editor draw one ring. It lies midway between
     the track and the disc (the review): at the full ring's radius its stroke left the knob's box at the top and was
     cut off at 12 o'clock, and on the compact rail its cap reached into the small knob's read-out. Self-tested as
     Galena's: from the read-out down a knob paints the same focused or not (`focusRepaints`), each knob at 1x and 2x
     on both rails; two focus scenes (`32-focus-light`, `33-focus-compact-dark`). The review also found the editor
     closing with a knob in focus (a host's VST3 `removed()`) handing the focus on as the parts went, into a status
     line already destroyed: the editor now drops the focus first (Galena's and Calcite Switch's too), self-tested.
     Alternatives: `setOpenFocusRing (true)` in Halite alone (a kit option every disc knob would want); the ring
     outside the track with 2 px of room above it in every knob (moves the bounds, the hover area and Galena's help
     card); moving the read-out lower (taller knobs).
171. **The bright gate reads once a voice has been heard** (issue #58, 2026-12-13; the maintainer's decision after
     listening; settles Settled 64 for cold starts): a recording's first note, before the detector knows the voice, is
     reported, not gated. The committed f2 scale, cut mid-scale, loses up to 1.62 dB within its first 0.25 s; the
     maintainer did not hear it (Halite at its defaults, played from the clip's start, Listen Removed and bypass). The
     committed tier gates the sung excerpts after 300 ms and holds the cold start to 1.72 dB. `HaliteMeasure`'s
     bright column still counts cold starts. Alternative: the rule that no ess exists until a voice has been heard
     (*Open* 2), a detector change that moves the separability and tail readings and every golden, for a cut nobody
     heard. VocalSet's mid-take misses are not cold starts and stay in *Open* 2.
172. **Halite's colours became the lane's** (issue #71, 2026-12-15, the user): the amber accent (Dark `#f0b44c`; Light
     fill `#f2b44a`, ink and edge `#8f5600`, tint `#fdf3e1`) and Harsh, now the lane's second accent (`secondFill`,
     `secondText`), moved from Halite's `brand()` and `Tokens` into the workbench kit, which every tool draws with
     (common/DESIGN.md, *Workbench*, *Lane palette*). Halite's own `Tokens` are gone; its contrast pairs are the
     kit's and four of its own. Pixel for pixel: `tools/ui_diff.py halite` showed no difference. Supersedes PLAN.md's
     one accent per tool (N2). Alternative: each tool keeping an accent of its own (Galena's cyan made it read as
     another product).
173. **F1 grows the help into its manual section** (issue #74 of #65, 2026-12-16; the maintainer's brief): the
     kit's manual card (common/DESIGN.md, *Workbench*, *The manual card*), 460 px, for the control under the
     pointer, else in focus; F1 again or Full manual ↗ opens the section online; Escape, the × or a press beside it
     closes it, the pointer leaving does not. The status line gains **Manual ›** and the F1 keycap, every control's
     right-click menu "<Name> in the manual", ⚙ › Help a Manual ↗ link. `ManualMap.tsv` lists every control that
     reports help.
174. **How the card and the status line's link behave in Halite** (issue #74, 2026-12-16; chosen while building
     it, **awaiting the maintainer's review**): the keycap alone where the sentence needs the room, the mode
     summary yielding down to 30 % of the line first; a help lingers 0.8 s after the pointer leaves its control and
     stays while the pointer is on the line, so the link can be reached across the control bar's padding (the
     reviewer found it out of reach otherwise); the display's parts and both spectrum bands mapped (`spectrumEss`,
     `spectrumHarsh`); Shape links *The three shapes* with the current shape's row marked, the thresholds, Range
     and Detect Low / High their *Controls* rows; a display with no room for a card with its section beside it may
     be covered, off the pointer's spot or its top edge; a low window gives a compact card (name, value, links).
     Alternatives: a link reachable only by the keyboard (F1); no linger, the help kept only while the pointer
     crosses nothing; the card never covering a display, compact instead.
175. **A session is saved from a published copy of the state tree** (issue #84, 2026-12-25, to confirm): a host may
     save on any thread, and `apvts.copyState()` there both read the tree the message thread was writing and wrote
     automated values into it; a save during an edit crashed. `getStateInformation` now starts from
     `SessionSnapshot::copyWithParameters()` (common/DESIGN.md, *Presets, A/B, session*) and adds the latency mode and
     the version in the order of Settled 136, so the bytes are the same: 81 sessions written by the old build save
     again byte for byte. Alternatives: a lock around every write to the tree (the preset manager, A/B and undo
     would all have to take it); saving on the message thread and waiting (a deadlock when the host holds it).
176. **Stereo, Shape and Listen changes start their fades at a sample of their own, never at a block's edge** (issue
     #108, 2026-12-26, to confirm): shapes/NOTES.md, *Crossfades*. Steady output is the same bit for bit and the goldens
     are untouched; around a Stereo change the fade starts up to a chunk (256 samples) earlier than before. Alternative:
     a fixed wait after each change, simpler, but as long as the longest look-ahead for every shape.
177. **Release times are whole milliseconds from 10 ms up, and typed text goes through the shared reader** (issue #107,
     2026-12-26, to confirm; common/DESIGN.md, `TypedNumber.h`): "0.2 s" is 200 ms, Shape takes "spectral", and "abc"
     leaves a switch or a choice where it is. "4,500 Hz", refused before as possibly misread, is 4500 Hz as in the
     other plugins; so a lone comma before three digits in a dB value is also a thousands separator.
178. **The display reads audio within the detector's limits** (issue #116, 2026-12-26, to confirm): NaN and Inf as silence, the
     rest clamped to +24 dBFS (feed/NOTES.md, *What is no signal*). A signal above +24 dBFS therefore reads +24 on
     the meters. Alternative: silence past +80 dBFS as Viridian, which left the meters off for longer than four seconds.
179. **Blocks: one gain per ess, inside the plugin** (2026-12-26; the user's request, after a mix engineer's advice; PLAN.md, *Blocks*).
     No plugin format can cut a host's regions; the same edit as a gain curve needs none. A layer over Auto, not a manual mode:
     every ess starts with the cut Threshold and Range give it, and Auto works wherever no valid block does. A session setting,
     not a parameter, so presets, A/B and automation never touch it. Alternatives: two outputs (esses, the rest) for the host's
     own strip silence; blocks written as automation, which would move with regions; ARA, which Logic, by all we found, loads under Rosetta only (not confirmed by Apple).
180. **A block's fade is as fine as the detector's hop** (2026-12-26, confirmed 2026-12-27). Blocks replace the reductions per 32-sample hop,
     so every shape, stereo mode, latency and the display work on them unchanged. The price is a fade up to 9e-4 of the peak off the
     raised cosine the plan asked to meet within 1e-4. Alternative: a gain per sample beside the reductions, for Wide alone.
181. **A block's level is what S reaches for 20 ms in total,** not its peak (2026-12-26, confirmed 2026-12-27): short bursts (the release of a
     /t/) no longer cut as deep as an ess, and at the same Threshold a block comes closer to Auto (`src/dsp/blocks/NOTES.md`, *The level*).
182. **The host is told when blocks change** (2026-12-26): `updateHostDisplay` with the non-parameter state flag, once per
     step and per scan. JUCE's AU wrapper drops that flag. As an AU in Logic, GarageBand and MainStage Halite therefore also
     sends JUCE's default flags (`HaliteProcessor::unsavedChange`, 2026-12-27), which two developers report to mark a Logic
     project as changed (forum.juce.com/t/26050, /t/33830; one in 2015 says it did not, /t/16174). Forwarding the flag in the
     JUCE patch as `ClassInfo` alone is what another reports Logic to ignore (developer.apple.com/forums/thread/814070, read
     as a search summary only), and would touch every plugin. Other AU hosts are left alone: Ableton Live is reported to let
     go of automation at such a notice. JUCE then takes the AU's preset name from the program, so that reads "Untitled", the
     AU's own default. **Not tried in Logic:** whether it asks to save, whether an edit during playback is heard, what its
     preset name shows.
183. **The way of working is called Auto, not Live** (2026-12-27; the user's choice): Live is the latency setting's. Speed's Auto is a value of
     one control and reads apart.
184. **Fade, Curve and Burst Guard are the user's** (2026-12-27; the user's request): the fade's length and shape and the 20 ms of Settled 181, as three options
     for all blocks, their defaults what was fixed before. Not parameters, as everything of Blocks: they are kept with the song, and one automated would mean
     another plan each block. Not per block: the trim and the edges already are. The fade's fineness (Settled 180) stays the hop's. No equal-power
     curve: it would stand 3 dB over one unmoved recording half way.
185. **Harsh's hold on noise ends after 1 s** (2026-12-27; issue #109; confirmed the same day), then its cut goes to none. Before, a click or a bright note left it cutting
     a steady breath until there was a second of silence. 1 s is longer than any "sh" and what the body's gap hold has. Not: follow the breath's own
     level from there, which could start a cut of its own on noise the band is meant to leave alone.
