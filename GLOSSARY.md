# Myzel Audio

The language of the Myzel Audio plugins: what the controls, stages and modes are called, so issues,
docs and code use one word for one thing.

## Mulberry

**Machine**:
One of Mulberry's eight echo devices (Clean, Rack, Bucket, Delta, Oil Can, Drum, Loop, Reel); it sets
the medium the echoes repeat through. Its spec is one entry in `MachineInfo.h` and one in
`ui/MachineFace.h`.
_Avoid_: model, engine, algorithm

**Drive circuit**:
The fitted saturation circuit that Drive pushes the input into before the loop: Desk, Class A or
Valve. The control that picks it is called Circuit.
_Avoid_: saturator, drive model, drive type

**By machine**:
The Circuit choice that takes the Drive circuit from the machine in use (Desk for Clean, Rack, Delta
and Reel; Class A for Bucket and Loop; Valve for Oil Can and Drum).
_Avoid_: auto, default circuit
