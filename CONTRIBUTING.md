# Contributing

Thanks for looking. The plugins are in beta, and the most useful thing you can do is use them
and tell me what goes wrong.

## Reporting a problem

[Open an issue](https://github.com/mtunix/myzel-audio/issues/new/choose) and pick a template:

- **Bug report:** something sounds wrong, looks wrong, crashes or does not load. Name the plugin
  and its version, the format (VST3, CLAP, LV2, AU, Standalone), your host and its version, and
  your system. A short project or audio file that shows the problem helps.
- **Idea or request:** something you are missing, or a way a plugin could work better.
- **macOS install report:** how the installer went on your Mac, good or bad. I have little Mac
  setups to test on.

"This sounds wrong" is a real bug report. Say what you played through it, the settings, and
what you expected to hear. If you can compare it to hardware or another plugin you trust, say
which one.

## Pull requests

Small fixes are welcome as they are: a typo, a broken link, a build fix for your distribution.
For anything bigger, open an issue first so we can agree on it before you spend time on it.
Each plugin has a plan that records what it should be, and I'd rather discuss a change against
that plan than turn down finished work.

**AI-written pull requests are fine**, since the project itself is built that way (see
[AI usage](README.md#ai-usage)). Say so in the pull request, and make sure you have built it,
run its tests and tried it in a host yourself.

### Before you start

- Read the docs for the part you touch. [CLAUDE.md](CLAUDE.md) lists which ones, and the
  conventions for code, comments and commits. It is written for the agents, but it holds for
  people too.
- Building and testing: [DEVELOPMENT.md](DEVELOPMENT.md). Run the tests for what you changed
  (CLAUDE.md, *Verify what you changed*), then the plugin's full suite.
- Golden files catch any change in sound. Re-record them only for an intended change, and say so
  in the pull request. A golden failure after a refactor is a bug.
- UI changes: render the plugin's snapshots and include a before/after image.
- If your change alters what a doc describes (the plan, the manual, a NOTES.md), update it in the
  same pull request.

### Hardware and legal

Hardware and company names appear only in the developer notes, and only to say which circuit a
model was studied from. Don't add them to the plugins, presets or manuals. Don't contribute
schematics, service manuals or anything else you didn't write and can't license. Your own
netlists and measurements are fine. See [NOTICE](NOTICE).

## Licence

Your contributions are licensed under the project's licence, AGPLv3 ([LICENSE](LICENSE)). There
is no contributor agreement to sign.
