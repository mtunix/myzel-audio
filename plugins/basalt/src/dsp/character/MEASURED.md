# Character: Measured

> Working notes kept by the AI agents that build Myzel Audio: research, design and measurements,
> not user documentation (that is each plugin's README and manual). The plan they cite is the
> plugin's `PLAN.md`; its decisions (*Settled N*) are in `DECISIONS.md` where the plugin has one.

The measurement records moved out of NOTES.md, verbatim and in their order there: what was measured,
how, and the figures. NOTES.md holds the design and the implementation as built; read this for a
past number, or before changing what a section measured.

## Measured in M0

Method (**measured (simulation)**): full-scale sines (peak 1.0) at coherent frequencies (an odd
bin of a 2¹⁵-sample period, so every alias lands on its own bin), periodic steady state, the
oversampling filters applied as their exact responses on the FFT grid, the shape in the time
domain at the oversampled rate with second-order ADAA, C5 included, Warm's bias at its
steady-state value. Worst alias = the largest bin at or below 20 kHz that is neither a harmonic
nor DC, re the fundamental. Drive 0, 12, 24, and **+30**, which is the curves at a 0 dB input
offset instead of −6 (reported, not gated).

### Worst alias ≤ 20 kHz, fundamentals swept 200 Hz … 5 kHz in 100 Hz steps (the gate)

| Rate, factor | Mode | Drive 0 | Drive 12 | Drive 24 | +30 (reported) |
|---|---|---|---|---|---|
| 44.1 kHz 4×, Normal | Warm | −140.1 @ 0.5k | −134.9 @ 4.3k | −106.2 @ 4.9k | −78.6 @ 4.9k |
| 44.1 kHz 4×, Normal | Iron | −248.7 @ 4.5k | −233.1 @ 4.9k | −185.2 @ 4.9k | −161.7 @ 4.9k |
| 44.1 kHz 4×, Normal | Edge | −139.5 @ 0.5k | −129.0 @ 4.9k | −90.5 @ 4.5k | −78.7 @ 4.8k |
| 48 kHz 4×, Normal | Warm | −137.0 @ 0.6k | −136.1 @ 4.7k | −111.1 @ 4.8k | −85.2 @ 4.8k |
| 48 kHz 4×, Normal | Iron | −248.1 @ 4.6k | −248.1 @ 4.6k | −224.1 @ 4.1k | −189.0 @ 4.1k |
| 48 kHz 4×, Normal | Edge | −136.4 @ 0.6k | −146.8 @ 3.4k | −94.9 @ 4.7k | −84.0 @ 5.0k |
| 88.2 kHz 2×, Normal | Warm | −139.8 @ 0.5k | −181.4 @ 0.3k | −106.2 @ 4.8k | −78.7 @ 4.9k |
| 88.2 kHz 2×, Normal | Iron | −253.7 @ 4.9k | −253.7 @ 4.9k | −253.7 @ 4.9k | −249.7 @ 4.0k |
| 88.2 kHz 2×, Normal | Edge | −139.2 @ 0.5k | −171.1 @ 4.8k | −90.5 @ 4.5k | −78.7 @ 4.8k |
| 96 kHz 2×, Normal | Warm | −137.0 @ 0.6k | −164.5 @ 0.3k | −111.2 @ 4.8k | −85.2 @ 4.8k |
| 96 kHz 2×, Normal | Iron | −254.5 @ 3.9k | −254.5 @ 3.9k | −254.5 @ 3.9k | −254.5 @ 3.9k |
| 96 kHz 2×, Normal | Edge | −136.4 @ 0.6k | −178.3 @ 5.0k | −94.9 @ 4.7k | −84.0 @ 5.0k |
| 176.4 kHz 1× | Warm | −140.0 @ 0.5k | −178.8 @ 0.3k | −106.3 @ 4.9k | −78.8 @ 4.9k |
| 176.4 kHz 1× | Iron | −260.0 @ 4.3k | −260.0 @ 4.3k | −260.0 @ 4.3k | −260.0 @ 4.3k |
| 176.4 kHz 1× | Edge | −139.5 @ 0.5k | −171.4 @ 4.8k | −90.6 @ 4.5k | −79.0 @ 4.8k |
| 192 kHz 1× | Warm | −136.8 @ 0.6k | −164.8 @ 0.3k | −111.0 @ 4.8k | −85.1 @ 4.8k |
| 192 kHz 1× | Iron | −261.8 @ 3.9k | −261.8 @ 3.9k | −261.8 @ 3.9k | −261.8 @ 3.9k |
| 192 kHz 1× | Edge | −136.2 @ 0.6k | −178.2 @ 5.0k | −94.8 @ 5.0k | −83.9 @ 5.0k |
| 44.1 kHz 4×, Live | Warm | −140.0 @ 0.5k | −126.2 @ 4.1k | −106.2 @ 4.9k | −78.6 @ 4.9k |
| 44.1 kHz 4×, Live | Iron | −248.7 @ 4.5k | −231.0 @ 4.9k | −183.2 @ 4.9k | −159.6 @ 4.9k |
| 44.1 kHz 4×, Live | Edge | −139.5 @ 0.5k | −122.2 @ 4.9k | −90.5 @ 4.5k | −78.7 @ 4.8k |
| 48 kHz 4×, Live | Warm | −137.0 @ 0.6k | −126.6 @ 4.8k | −111.1 @ 4.8k | −85.2 @ 4.8k |
| 48 kHz 4×, Live | Iron | −248.1 @ 4.6k | −248.1 @ 4.6k | −219.9 @ 4.1k | −184.9 @ 4.1k |
| 48 kHz 4×, Live | Edge | −136.4 @ 0.6k | −132.6 @ 3.2k | −94.9 @ 4.7k | −84.0 @ 5.0k |
| 96 kHz 2×, Live | Warm | −137.0 @ 0.6k | −164.5 @ 0.3k | −111.2 @ 4.8k | −85.2 @ 4.8k |
| 96 kHz 2×, Live | Iron | −254.5 @ 3.9k | −254.5 @ 3.9k | −254.5 @ 3.9k | −254.5 @ 3.9k |
| 96 kHz 2×, Live | Edge | −136.4 @ 0.6k | −171.3 @ 4.6k | −94.9 @ 4.7k | −84.0 @ 5.0k |

Entries: worst dBc @ the fundamental (kHz) where it occurs. The Drive 0 entries are second-order
ADAA's numerical floor (ε = 10⁻⁴), not the curves' aliasing; first order reads −170 dBc and lower
there.

The named fundamentals miss the worst spots: Edge (k = 2) with first-order ADAA read −79.8 dBc at
5 kHz but −75.5 at 4.8 kHz (44.1 kHz, Drive 24). The gate sweeps (*Gates*).

### Worst alias ≤ 20 kHz at the named fundamentals (dBc; 1, 3, 5, 8, 12 kHz)

| Rate, factor | Mode | Drive | 1 kHz | 3 kHz | 5 kHz | 8 kHz | 12 kHz |
|---|---|---|---|---|---|---|---|
| 44.1 kHz 4×, Normal | Warm | 0 | −160.1 | −187.6 | −190.1 | −158.7 | −156.7 |
| 44.1 kHz 4×, Normal | Warm | +12 | −204.2 | −156.1 | −142.8 | −133.0 | −124.4 |
| 44.1 kHz 4×, Normal | Warm | +24 | −160.6 | −131.5 | −110.4 | −93.9 | −75.6 |
| 44.1 kHz 4×, Normal | Warm | +30 | −146.4 | −98.2 | −83.0 | −76.2 | −72.7 |
| 44.1 kHz 4×, Normal | Iron | 0 | −265.6 | −256.0 | −251.6 | −251.6 | −214.6 |
| 44.1 kHz 4×, Normal | Iron | +12 | −265.6 | −256.0 | −251.2 | −251.6 | −190.6 |
| 44.1 kHz 4×, Normal | Iron | +24 | −265.6 | −253.3 | −203.3 | −217.3 | −166.6 |
| 44.1 kHz 4×, Normal | Iron | +30 | −249.7 | −207.4 | −179.8 | −193.5 | −154.6 |
| 44.1 kHz 4×, Normal | Edge | 0 | −159.6 | −187.0 | −188.6 | −174.9 | −162.7 |
| 44.1 kHz 4×, Normal | Edge | +12 | −207.2 | −146.8 | −147.7 | −130.9 | −121.0 |
| 44.1 kHz 4×, Normal | Edge | +24 | −160.8 | −115.9 | −95.7 | −98.4 | −88.8 |
| 44.1 kHz 4×, Normal | Edge | +30 | −139.8 | −98.3 | −85.5 | −91.3 | −77.6 |
| 48 kHz 4×, Normal | Warm | 0 | −157.9 | −185.4 | −197.6 | −170.9 | −181.1 |
| 48 kHz 4×, Normal | Warm | +12 | −201.9 | −176.2 | −150.7 | −141.8 | −152.1 |
| 48 kHz 4×, Normal | Warm | +24 | −168.7 | −132.8 | −115.0 | −103.7 | −87.6 |
| 48 kHz 4×, Normal | Warm | +30 | −140.9 | −108.6 | −92.9 | −80.0 | −78.4 |
| 48 kHz 4×, Normal | Iron | 0 | −270.1 | −259.6 | −255.5 | −249.6 | −242.0 |
| 48 kHz 4×, Normal | Iron | +12 | −270.3 | −259.6 | −255.5 | −249.6 | −238.7 |
| 48 kHz 4×, Normal | Iron | +24 | −272.5 | −259.9 | −241.0 | −245.7 | −216.2 |
| 48 kHz 4×, Normal | Iron | +30 | −276.0 | −246.5 | −205.6 | −224.9 | −204.4 |
| 48 kHz 4×, Normal | Edge | 0 | −157.4 | −184.8 | −197.0 | −210.1 | −188.4 |
| 48 kHz 4×, Normal | Edge | +12 | −218.7 | −160.7 | −151.2 | −143.6 | −111.9 |
| 48 kHz 4×, Normal | Edge | +24 | −162.2 | −118.1 | −94.9 | −104.2 | −81.1 |
| 48 kHz 4×, Normal | Edge | +30 | −139.5 | −102.0 | −84.0 | −93.2 | −77.7 |
| 96 kHz 2×, Normal | Warm | 0 | −158.5 | −185.4 | −197.6 | −210.8 | −219.0 |
| 96 kHz 2×, Normal | Warm | +12 | −202.0 | −231.8 | −229.1 | −203.3 | −150.9 |
| 96 kHz 2×, Normal | Warm | +24 | −224.9 | −154.3 | −115.1 | −103.8 | −87.6 |
| 96 kHz 2×, Normal | Warm | +30 | −188.8 | −108.8 | −92.9 | −80.0 | −78.4 |
| 96 kHz 2×, Normal | Iron | 0 | −266.3 | −262.0 | −270.1 | −258.1 | −253.5 |
| 96 kHz 2×, Normal | Iron | +12 | −266.3 | −262.0 | −270.1 | −258.1 | −253.5 |
| 96 kHz 2×, Normal | Iron | +24 | −266.3 | −262.0 | −269.9 | −258.1 | −253.5 |
| 96 kHz 2×, Normal | Iron | +30 | −264.6 | −259.2 | −258.2 | −258.2 | −246.6 |
| 96 kHz 2×, Normal | Edge | 0 | −157.9 | −184.8 | −197.0 | −210.2 | −211.7 |
| 96 kHz 2×, Normal | Edge | +12 | −224.4 | −216.1 | −178.3 | −146.6 | −111.9 |
| 96 kHz 2×, Normal | Edge | +24 | −197.8 | −118.2 | −95.0 | −104.1 | −81.1 |
| 96 kHz 2×, Normal | Edge | +30 | −139.3 | −102.2 | −84.0 | −93.1 | −77.6 |
| 192 kHz 1× | Warm | 0 | −157.9 | −184.2 | −199.7 | −210.8 | −218.2 |
| 192 kHz 1× | Warm | +12 | −202.0 | −227.5 | −237.9 | −203.1 | −152.0 |
| 192 kHz 1× | Warm | +24 | −222.7 | −154.6 | −115.0 | −103.6 | −87.6 |
| 192 kHz 1× | Warm | +30 | −201.3 | −109.0 | −92.8 | −79.9 | −78.4 |
| 192 kHz 1× | Iron | 0 | −282.1 | −277.9 | −263.3 | −261.1 | −263.0 |
| 192 kHz 1× | Iron | +12 | −282.1 | −277.9 | −263.3 | −261.1 | −263.0 |
| 192 kHz 1× | Iron | +24 | −282.2 | −277.9 | −263.3 | −261.1 | −263.0 |
| 192 kHz 1× | Iron | +30 | −280.5 | −277.9 | −263.3 | −261.1 | −263.0 |
| 192 kHz 1× | Edge | 0 | −157.3 | −183.6 | −199.1 | −210.3 | −217.6 |
| 192 kHz 1× | Edge | +12 | −220.0 | −242.2 | −178.2 | −146.7 | −111.9 |
| 192 kHz 1× | Edge | +24 | −205.0 | −118.5 | −94.8 | −104.2 | −81.0 |
| 192 kHz 1× | Edge | +30 | −139.8 | −102.4 | −83.9 | −93.3 | −77.5 |
| 44.1 kHz 4×, Live | Warm | 0 | −160.0 | −186.9 | −181.2 | −146.4 | −135.5 |
| 44.1 kHz 4×, Live | Warm | +12 | −203.8 | −142.1 | −136.8 | −119.9 | −114.5 |
| 44.1 kHz 4×, Live | Warm | +24 | −136.4 | −115.3 | −110.4 | −93.9 | −75.6 |
| 44.1 kHz 4×, Live | Warm | +30 | −122.2 | −98.2 | −83.0 | −76.2 | −72.7 |
| 44.1 kHz 4×, Live | Iron | 0 | −265.6 | −256.0 | −251.6 | −251.6 | −202.1 |
| 44.1 kHz 4×, Live | Iron | +12 | −265.6 | −256.0 | −236.4 | −248.2 | −178.1 |
| 44.1 kHz 4×, Live | Iron | +24 | −265.6 | −241.7 | −188.5 | −200.3 | −154.1 |
| 44.1 kHz 4×, Live | Iron | +30 | −234.8 | −195.8 | −164.9 | −176.4 | −142.2 |
| 44.1 kHz 4×, Live | Edge | 0 | −159.5 | −186.3 | −172.2 | −158.9 | −142.7 |
| 44.1 kHz 4×, Live | Edge | +12 | −190.3 | −132.7 | −131.5 | −118.2 | −114.0 |
| 44.1 kHz 4×, Live | Edge | +24 | −135.4 | −111.8 | −95.7 | −98.4 | −88.8 |
| 44.1 kHz 4×, Live | Edge | +30 | −118.2 | −98.3 | −85.5 | −91.3 | −77.6 |

### First order, for the record (worst over 200 Hz … 5 kHz, Normal)

| Rate | Mode | Drive 0 | Drive 12 | Drive 24 | +30 |
|---|---|---|---|---|---|
| 44.1 kHz 4×, Normal | Warm | −180.2 @ 4.4k | −133.9 @ 4.4k | −85.9 @ 4.8k | −60.4 @ 4.9k |
| 48 kHz 4×, Normal | Warm | −180.6 @ 4.8k | −134.4 @ 4.8k | −91.6 @ 4.8k | −65.6 @ 4.8k |
| 44.1 kHz 4×, Normal | Edge | −171.8 @ 4.9k | −130.7 @ 4.9k | −71.7 @ 4.8k | −59.3 @ 4.8k |
| 48 kHz 4×, Normal | Edge | −204.1 @ 4.8k | −144.7 @ 4.8k | −73.9 @ 5.0k | −62.6 @ 5.0k |

First order without droop compensation, Edge at k = 2.5.

### 5 … 12 kHz: aliases and ANMR (fundamentals in 250 Hz steps)

| Rate, factor | Mode | Drive | Worst alias (dBc) | ANMR at 60 dB SPL (worst band) | at 75 | at 90 |
|---|---|---|---|---|---|---|
| 44.1 kHz 4×, Normal | Warm | +12 | −120.5 | −78.5 (band −65.0) | −63.8 (band −50.0) | −48.8 (band −35.0) |
| 44.1 kHz 4×, Normal | Warm | +24 | −75.6 | −38.1 (band −24.2) | −23.1 (band −9.2) | −8.1 (band 5.8) |
| 44.1 kHz 4×, Normal | Warm | +30 | −70.4 | −31.1 (band −17.1) | −16.1 (band −2.1) | −1.1 (band 12.9) |
| 44.1 kHz 4×, Normal | Edge | +12 | −105.8 | −65.3 (band −51.4) | −50.3 (band −36.4) | −35.3 (band −21.4) |
| 44.1 kHz 4×, Normal | Edge | +24 | −71.5 | −32.3 (band −18.3) | −17.3 (band −3.3) | −2.3 (band 11.7) |
| 44.1 kHz 4×, Normal | Edge | +30 | −65.4 | −25.9 (band −12.0) | −10.9 (band 3.0) | 4.1 (band 18.0) |
| 48 kHz 4×, Normal | Warm | +12 | −124.5 | −84.3 (band −70.5) | −69.3 (band −55.5) | −54.3 (band −40.5) |
| 48 kHz 4×, Normal | Warm | +24 | −77.4 | −38.2 (band −24.2) | −23.2 (band −9.2) | −8.2 (band 5.8) |
| 48 kHz 4×, Normal | Warm | +30 | −70.8 | −31.0 (band −17.1) | −16.1 (band −2.1) | −1.1 (band 12.9) |
| 48 kHz 4×, Normal | Edge | +12 | −111.9 | −73.4 (band −59.4) | −58.4 (band −44.4) | −43.4 (band −29.4) |
| 48 kHz 4×, Normal | Edge | +24 | −78.9 | −41.3 (band −27.4) | −26.3 (band −12.4) | −11.3 (band 2.6) |
| 48 kHz 4×, Normal | Edge | +30 | −71.1 | −31.8 (band −17.8) | −16.8 (band −2.8) | −1.8 (band 12.2) |
| 96 kHz 2×, Normal | Warm | +12 | −148.2 | −112.8 (band −99.5) | −98.3 (band −84.5) | −83.4 (band −69.5) |
| 96 kHz 2×, Normal | Warm | +24 | −77.4 | −38.2 (band −24.2) | −23.2 (band −9.2) | −8.2 (band 5.8) |
| 96 kHz 2×, Normal | Warm | +30 | −70.8 | −31.0 (band −17.1) | −16.0 (band −2.1) | −1.0 (band 12.9) |
| 96 kHz 2×, Normal | Edge | +12 | −111.9 | −73.4 (band −59.5) | −58.4 (band −44.5) | −43.4 (band −29.5) |
| 96 kHz 2×, Normal | Edge | +24 | −78.9 | −41.3 (band −27.4) | −26.3 (band −12.4) | −11.3 (band 2.6) |
| 96 kHz 2×, Normal | Edge | +30 | −71.0 | −31.7 (band −17.8) | −16.7 (band −2.8) | −1.7 (band 12.2) |
| 192 kHz 1× | Warm | +12 | −148.3 | −115.0 (band −102.8) | −100.0 (band −87.8) | −85.2 (band −73.1) |
| 192 kHz 1× | Warm | +24 | −77.4 | −38.2 (band −24.2) | −23.2 (band −9.2) | −8.2 (band 5.8) |
| 192 kHz 1× | Warm | +30 | −70.8 | −31.1 (band −17.1) | −16.1 (band −2.1) | −1.1 (band 12.9) |
| 192 kHz 1× | Edge | +12 | −111.9 | −73.4 (band −59.4) | −58.4 (band −44.4) | −43.4 (band −29.4) |
| 192 kHz 1× | Edge | +24 | −78.9 | −41.4 (band −27.4) | −26.4 (band −12.4) | −11.4 (band 2.6) |
| 192 kHz 1× | Edge | +30 | −71.1 | −31.8 (band −17.9) | −16.8 (band −2.9) | −1.8 (band 12.1) |
| 44.1 kHz 4×, Live | Warm | +12 | −111.5 | −65.4 (band −51.5) | −50.5 (band −36.5) | −35.5 (band −21.5) |
| 44.1 kHz 4×, Live | Warm | +24 | −75.6 | −38.1 (band −24.2) | −23.1 (band −9.2) | −8.1 (band 5.8) |
| 44.1 kHz 4×, Live | Warm | +30 | −70.4 | −31.1 (band −17.1) | −16.1 (band −2.1) | −1.1 (band 12.9) |
| 44.1 kHz 4×, Live | Edge | +12 | −105.8 | −65.3 (band −51.4) | −50.3 (band −36.4) | −35.3 (band −21.4) |
| 44.1 kHz 4×, Live | Edge | +24 | −71.5 | −32.3 (band −18.3) | −17.3 (band −3.3) | −2.3 (band 11.7) |
| 44.1 kHz 4×, Live | Edge | +30 | −65.4 | −25.9 (band −12.0) | −10.9 (band 3.0) | 4.1 (band 18.0) |

Iron, every configuration: ANMR at 60 dB SPL ≤ −106.4 dB.

Worst over the fundamentals 5 … 12 kHz, each figure maximised separately; ANMR in dB. Drive 0
was not part of the final run; an earlier run (Edge at k = 2.5, without C5) read ANMR ≤ −65 dB at
90 dB SPL there.
