# Viridian release notes

> Working notes kept by the AI agents that build Myzel Audio: research, design and measurements,
> not user documentation (that is each plugin's README and manual). The plan they cite is the
> plugin's `PLAN.md`; its decisions (*Settled N*) are in `DECISIONS.md` where the plugin has one.

## 0.1.0: the first release

Viridian is an analogue EQ. Five circuits share one panel: a passive valve program EQ, a class-A
module with coils and transformers, a discrete module whose bands narrow as you push them, a console
channel EQ with two generations of curves, and a clean mastering parametric. The curves, the way
the knobs pull on each other and the colour all come from the circuit you pick. How to use it: the
[manual](MANUAL.md).

### What is in it

- **Five models on the same knobs.** Changing the model never moves a knob; the legends and scales
  change with it, and what a model does not have dims.
- **A curve window that shows the real thing:** the response the circuit runs, each band behind it, and
  a live analyser (post, or pre and post).
- **Drive** pushes the signal into the amps, coils and transformers and keeps the level where it was. Turn **Auto Gain** off and it gets
  louder as well, as on the hardware.
- **EQ In** takes out the curve and leaves the circuit in; **Stereo** puts the curve on both sides, the
  middle or the sides alone.
- **Two views:** a hardware-style panel, and a studio view with exact values, meters and nodes you
  drag on the curve.
- **Tolerance** lets left and right differ as two real units do, **Noise** adds the circuit's own hiss and hum.
  Both are off by default.
- **40 factory presets**, A/B compare, undo, a window from 75 to 200 %, and the manual inside the
  plugin (**F1** over any control).

### Good to know

- The latency is small, constant and the same for every model; your host compensates for it.
- Passive lifts the highs by about half a decibel when it is flat, Inductor and Proportional the very top by up to a
  quarter, Console by a tenth. That is the circuit, not a fault. Mastering is flat.
- There is no published schematic for the Mastering and Proportional kinds of EQ: those two are our
  own circuits, built to the behaviour their makers describe.
