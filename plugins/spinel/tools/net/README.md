# Training Spinel's network

What it is and why it is trained this way: `../../src/dsp/net/NOTES.md`. Needs Python 3.12 and a CUDA card; nothing here is part
of the build.

```sh
python -m venv venv && venv/bin/pip install torch numpy scipy soundfile pyworld
# LibriSpeech dev-clean: https://www.openslr.org/12 · VocalSet: https://zenodo.org/records/1193957 (both CC BY 4.0)
venv/bin/python prepare.py LibriSpeech VocalSet clips --minutes 50 --part 0/3    # and 1/3, 2/3 beside it
venv/bin/python train.py clips spinel.pt --minutes 20
venv/bin/python export.py spinel.pt ../../src/dsp/net/spinel.net
```

- `model.py`: what the network hears and what it is; the C++ in `src/dsp/analysis` and `src/dsp/net` does the same.
- `voices.py`: sings a recording again as somebody else, at other times.

The shipped weights come from these steps, run by the scripts these were tidied from; a new run gives slightly different ones. Judge
them as `src/dsp/match/NOTES.md` (*Measured*) does, not by the training's own figures: those rose while real takes got worse.
