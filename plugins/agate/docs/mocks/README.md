# Agate UI mocks

Mocks for M4 (`../../PLAN.md`, *UI: the workbench*), drawn 2026-12-02. The live canvas is
https://claude.ai/artifact/QRiMR4YPYH3qP8TwJQn68k. These files are a copy of it: the PNGs are what to
build against, and `source/` holds the exact sizes, tokens and copy.

**Status:** direction A with the lavender accent, settled 2026-12-02 (`../../PLAN.md`, *Settled* 6);
board 02 (direction B) is kept for the record. Each mock is a reference for layout, hierarchy and tokens, not for exact
pixels, as Halite's mock E was for Halite.

## Boards

| PNG | Board (source) | What it shows |
|---|---|---|
| `01-a-map.png` | A · Tabs, Map (`Main.dc.html`) | Direction A. The key map (velocity up, C1–C7) with three velocity groups; the selected zone with handles and its chip; zones lit while they play; the keyboard strip; the Groups sidebar (groups, the group's rules, the zone list) |
| `02-b-one-window.png` | B · One window (`Stacked.dc.html`) | Direction B, Logic's way. A group and zone tree on the left; the map pane above the zone pane (waveform, loop, Auto-loop); panes fold |
| `03-a-wave.png` | A · Wave (`Wave.dc.html`) | The zone's waveform with Start, loop, crossfade and End markers, voice playheads, the loop-seam close-up, the ranked Auto-loop candidates, the zone inspector |
| `04-a-quick-slice.png` | A · Quick (`Quick.dc.html`) | Quick in Slice mode: a drum loop cut into 16 slices at its transients, slice tags with their keys, Flex with Follow tempo (96 → 120 BPM) and Speed, slice settings, Drag MIDI, Open as instrument |
| `05-a-mod.png` | A · Mod (`Mod.dc.html`) | The mod matrix (source curve, target, bipolar amount, Via; one slot bypassed) and Envelope 2's editor |
| `06-a-drop.png` | A · Drop (`Drop.dc.html`) | Twelve files dragged over the map: five drop targets (Optimized hot; Slice and Zone per note dimmed for many files), the root-key order, layering |
| `07-a-browser.png` | A · Browser (`Browser.dc.html`) | The sidebar in Browser mode (360 px): places, search, path, the file list (types, in-use dots, multi-select, previewing), the preview strip, Send to |
| `08-a-map-light.png` | A · Map, Light (`MainLight.dc.html`) | `01` in the Light theme |

Shared parts, used by every board: `PartHeader` (no Bypass; a voices and memory read-out),
`PartToolbar` (Quick · Map · Wave · Mod tabs, scope breadcrumb), `PartControlBar` (*Edit at*
Instrument · Group · Zone, Pitch, Filter 1, Amp envelope, Macros, More), `PartStatus`, `PartKeys`.

## Tokens

Every source file carries the same token tables at the top of its script: `TOK` (Halite's Navy tokens,
Dark and Light, from `plugins/halite/src/ui/DESIGN.md`), `ACC` (the three accent candidates: lavender,
the default; blue lace; carnelian; each with fill, ink and tint per theme) and `GT` (the muted group
tints for the key map). The base size is 1200 × 720, as Halite's: header 44, toolbar 32, display 488,
control bar 128, status line 28; sidebar 280 (Groups) or 360 (Browser).

## Re-rendering the PNGs

`source/*.dc.html` is the canvas's component format: an `<x-dc>` template with `{{holes}}`, `<sc-for>`,
`<sc-if>` and `<dc-import>`, and a `renderVals()` script. `source/render.html` is a small stand-alone
renderer for exactly these files:

```bash
cd plugins/agate/docs/mocks/source
google-chrome --headless=new --allow-file-access-from-files --hide-scrollbars \
  --user-data-dir="$(mktemp -d)" --window-size=1200,720 --virtual-time-budget=8000 \
  --screenshot=/tmp/Main.png "file://$PWD/render.html?b=Main"        # ?theme=light for Light
```

It needs network access for the Inter and JetBrains Mono web fonts. After changing a source, republish
it to the canvas too, so the two stay the same.
