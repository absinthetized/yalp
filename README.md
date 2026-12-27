# YALP: yet another (bunch of) Linux plugins

YALP is a plugin kit and monorepo.

**MakeGain** is a DAW plugin (VST3 + CLAP + AU, JUCE/C++) that keeps your
processing chain's loudness steady: it listens for the gain differences a
plugin chain introduces and compensates them automatically, so A/B
comparisons and level matching stay honest.

**TryHard** is a second DAW plugin (VST3 + CLAP + AU, JUCE/C++): a
final-loudness channel strip. The current build is its plugin shell —
host identity, the ten-parameter layout and session state, mono/stereo
main buses and a minimal build-stamp editor; the signal-processing
stages and control panel are not in this build.

*License: **AGPLv3*** — see [`LICENSE`](LICENSE).
Platforms: macOS arm64, Linux aarch64 (Fedora Asahi), Linux x86_64
(best-effort).

> This repository is also an exercise in **agentic development**: the code
> is written and documented by an AI agent under a strict human-sized
> commit policy, while the human owner freezes requirements, rules every
> decision and merges. That process material lives in `doc/ai/` and
> [`AGENTS.md`](AGENTS.md); the docs below describe the *plugin as it is
> now*, not the journey.

## Documentation (read top to bottom as far as your goal takes you)

| Level | I want to… | Go to |
|---|---|---|
| 1 | **use the plugin** in my DAW — load it, route it, DAW-specific quirks | [`plugins/makegain/doc/human/usage.md`](plugins/makegain/doc/human/usage.md) |
| 2 | **install** a build I received as a bundle (unsigned) or onto a bare machine | [`plugins/makegain/doc/human/install.md`](plugins/makegain/doc/human/install.md) |
| 3 | **build it from source** on a fresh machine | [`doc/human/build.md`](doc/human/build.md) |
| 4 | **contribute** — assumptions, architecture, the working rhythm | [`CONTRIBUTING.md`](CONTRIBUTING.md) |
| 5 | **read the internals** — a framework-first tour of the code (new to JUCE?) | [`plugins/makegain/doc/human/code-tour.md`](plugins/makegain/doc/human/code-tour.md) |
| — | know what it must do — the behavioral contract | [`plugins/makegain/doc/human/MakeGain_FR.md`](plugins/makegain/doc/human/MakeGain_FR.md) |

**TryHard** docs (plugin shell): [behavioural contract](plugins/tryhard/doc/human/TryHard_FR.md),
[code tour](plugins/tryhard/doc/human/code-tour.md),
[technical spec](plugins/tryhard/doc/ai/TryHard_TS-v0.1.md),
[changelog](plugins/tryhard/CHANGELOG.md).

Agent/owner process material (plans, decision registers, the visual
grammar, release rules): [`doc/ai/`](doc/ai/) — append-only ledgers by
design; `doc/human/` above is always the current-state snapshot.

See [`plugins/makegain/CHANGELOG.md`](plugins/makegain/CHANGELOG.md) and
[`plugins/tryhard/CHANGELOG.md`](plugins/tryhard/CHANGELOG.md) for what changed per release.

## Acknowledgements

TryHard's DSP design draws inspiration and reference from two
open-source projects, with thanks to their authors:

- **LSP Plugins** — Linux Studio Plugins by Vladimir Sadovnikov and the
  LSP Plugins project (<https://github.com/lsp-plugins>), studied for
  limiter, clipper and oversampling design. LGPL-3.0-or-later.
- **Airwindows** — by Chris Johnson (<https://github.com/airwindows/airwindows>),
  studied for clipping and saturation kernels. MIT.

No third-party source code is copied verbatim; see
[`plugins/tryhard/doc/ai/TryHard_TS-v0.1.md`](plugins/tryhard/doc/ai/TryHard_TS-v0.1.md) §2 for the licence audit and study notes.
