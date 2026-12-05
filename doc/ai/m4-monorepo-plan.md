# M4-monorepo plan — `yalp` plugin kit + monorepo layout (2026-12-05)

> Audience: AI/owner process material (ledger). Sits beside `m4-plan.md`
> and `m4-ci-plan.md`. **Status: layout ruled, all calls closed, nothing
> moved, nothing committed. Implementation starts on `m4-monorepo`.**

## Why

A second C++/JUCE plugin is coming, built the same way as MakeGain. Most
of what exists is not MakeGain's: the build lane, the JUCE pin, the
presets, the sanitizer wiring, the container lane, the K-weighting /
BS.1770 DSP, the visual grammar, and the collaboration rules. Two
separate repos would force a kit repo plus pinned consumption for every
shared change; one repo makes sharing a directory.

M4 (`m4-plan.md`) keeps its CI/CD scope; this plan is its first slice,
because the CI paths and tag triggers depend on the final layout.

## Rulings in force (owner, 2026-12-05)

- **Repo name `yalp`** — "yet another linux plugin". The GitHub repo is
  renamed by the owner; redirects keep old URLs working. Plugin brand
  (`MakeGain`) is unaffected.
- **Repo rename timing** — at the end of PR A, before its final push:
  the owner renames GitHub and updates the local remote; the agent
  updates the in-repo name references in a final docs commit of the
  same PR (README title, `build.md` clone lines, the FR header). The
  agent never touches remotes.
- New plugins are **C++/JUCE, same approach** — the kit is JUCE-plugin
  shaped, not general C++ tooling.
- **Monorepo**: one repo, `plugins/<name>/`, shared kit at the root.
- **Tag scheme `<plugin>-v*`** (`makegain-v0.3.0`, `other-v0.1.0`).
  Existing `v0.x.y` tags stay as published history.
- **Visual grammar is kit material** (same panel language family);
  brand and content per plugin.
- **Kit location: repo root**, not a separate kit repo.
- **Per-plugin docs live with the plugin** (`plugins/makegain/doc/`), so
  a plugin subtree is self-contained apart from the kit and the repo
  ledgers; the M0–M4→version table and `m0..m3-plan.md` move with it,
  and `doc/ai/README.md` indexes the ledger filenames.
- **`KIT_SANITIZERS`** replaces `MAKEGAIN_SANITIZERS` in presets and
  CMake.
- **`COMPANY_NAME "yalp authors"`** in every plugin's
  `juce_add_plugin` (MakeGain moves from "auto-make-gain"). Bundle IDs
  and `PLUGIN_MANUFACTURER_CODE` are per-plugin identity and do not
  change unless separately ruled.
- **MakeGain identity stays frozen**: `BUNDLE_ID
  org.auto-make-gain.makegain`, `PLUGIN_MANUFACTURER_CODE Amkg` and
  `PLUGIN_CODE Mkn1` do not change — hosts key on them. New plugins use
  `org.yalp.*` and their own codes.
- **Build shape (owner, 2026-12-05)**: target-scoped development on one
  configure tree per platform — all plugins configured, the inner loop
  builds `<plugin>_dev`, `check-all.sh --plugin` scopes the lane. No
  per-plugin configure trees.
- **DSP threshold (owner, 2026-12-05)** — recorded as a rule, see
  "DSP dependency threshold" below. Everything past the threshold
  (naming, structure, library adoption, a standalone DSP build entry)
  waits for a real problem; no speculative work.

## Target layout

```
yalp/
├── AGENTS.md                  kit-wide binding rules + MakeGain pointer
├── CMakeLists.txt             orchestrator: pins, libs, plugins/*
├── CMakePresets.json          macos / linux-arm64 / linux-x64 (+ -sanitize)
├── cmake/
│   ├── deps-pins.cmake        JUCE, clap-juce-extensions, Catch2
│   └── warnings.cmake         per-source -Wall -Wextra -Werror helper
├── libs/dsp/                  shared, JUCE-free
│   ├── k_weighting.{h,cpp}
│   ├── loudness_meter.{h,cpp}
│   ├── tests/{k_weighting,loudness_meter}_test.cpp
│   └── CMakeLists.txt         target kit_dsp (+ kit_dsp_tests)
├── plugins/makegain/
│   ├── CMakeLists.txt         juce_add_plugin MakeGain, dev target
│   ├── src/plugin/, src/ui/, src/dsp/{gain_computer,fast_level}.*
│   ├── tests/dsp/
│   ├── jsfx/MakeGainTap*.jsfx
│   ├── CHANGELOG.md
│   └── doc/
│       ├── human/             FR, usage, code-tour, install
│       └── ai/                TS, m0..m3 plans
├── scripts/                   shared lane, names unchanged
│   ├── bootstrap.sh, check-all.sh, docker-check.sh
│   ├── check-version.sh       → plugin-aware
│   └── stage-linux-artifacts.sh → plugin-aware
├── docker/fedora-dev.Dockerfile
├── doc/ai/                    repo ledgers (decisions, backlog,
│                              release-model, visual-grammar, m4-*)
├── doc/human/                 repo-level build/contribute
└── .opencode/skills/plugin-kit/SKILL.md   thin, repo-local
```

The root CMake project is `yalp`; the plugin project inside
`plugins/makegain/CMakeLists.txt` stays `project(MakeGain VERSION …)`
so version truth and bundle metadata are unchanged.

## Move map

| Current | Target | Tier |
|---|---|---|
| `src/dsp/k_weighting.*` | `libs/dsp/` | kit |
| `src/dsp/loudness_meter.*` | `libs/dsp/` | kit |
| `tests/dsp/k_weighting_test.cpp`, `loudness_meter_test.cpp` | `libs/dsp/tests/` | kit |
| `src/dsp/gain_computer.*`, `fast_level.*` | `plugins/makegain/src/dsp/` | MakeGain (not proven shared) |
| `tests/dsp/{gain_computer,fast_level}_test.cpp`, `framework_sanity.cpp` | `plugins/makegain/tests/dsp/` | MakeGain |
| `src/plugin/`, `src/ui/` | `plugins/makegain/src/` | MakeGain |
| `jsfx/` | `plugins/makegain/jsfx/` | MakeGain |
| `CHANGELOG.md` | `plugins/makegain/CHANGELOG.md` | MakeGain |
| `doc/human/MakeGain_FR.md`, `usage.md`, `code-tour.md`, `install.md` | `plugins/makegain/doc/human/` | MakeGain |
| `doc/ai/MakeGain_TS-v0.1.md`, `m0..m3-plan.md` | `plugins/makegain/doc/ai/` | MakeGain history |
| `doc/human/build.md` | stays, generalized | kit |
| `doc/ai/visual-grammar.md` | stays, wording kit-wide | kit |
| `doc/ai/m4-plan.md`, `m4-ci-plan.md`, `m4-monorepo-plan.md` | stay | repo process |
| `scripts/`, `docker/`, `cmake/deps-pins.cmake` | stay | kit |

Rule applied: extract only what is actually shared. `gain_computer` and
`fast_level` stay in the plugin until plugin #2 proves they are common;
their parameters (80 Hz floor, ramp constants) are MakeGain design, not
library facts. The DSP namespace question is deferred with that decision.

## Build system — ruling (owner, 2026-12-05)

**The shape: one configure tree per platform preset, all plugins
configured; selective builds are target selection, not separate trees.**

"One tree builds all plugins" does not mean every build builds all
plugins. CMake configures the graph once; Ninja builds the targets you
name. During development the inner loop is:

| Task | Command |
|---|---|
| build one plugin, all formats | `cmake --build build/macos --target makegain_dev` |
| one plugin's tests | `ctest --test-dir build/macos -R '^makegain\.'` |
| one plugin, full lane | `./scripts/check-all.sh --plugin makegain` |
| everything (pre-PR / CI) | `./scripts/check-all.sh` |

Each plugin adds one aggregated target `<plugin>_dev` in its
`CMakeLists.txt` (`add_custom_target(makegain_dev DEPENDS MakeGain
MakeGain_CLAP makegain_tests)`), because `juce_add_plugin` does not
include the CLAP bundle in the plugin target (the known trap). Test
names are namespaced (`makegain.framework`, `kitdsp.framework`), so
`ctest -R` selects one plugin.

`check-all.sh` gains `--plugin <name>`: build `<plugin>_dev` instead of
the default all-target and pass the matching ctest regex; no flag means
all, which is what the pre-PR lane and CI run.

**Why not a configure tree per plugin:**

- Each configure tree fetches JUCE, clap-juce-extensions and Catch2 into
  its own `build/<preset>/_deps` — hundreds of MB per tree, and the
  count grows with plugins × presets.
- Presets would multiply (3 platforms × 2 sanitizer variants per plugin)
  and the lane script would need a plugin→preset map.
- Dev-scope trees and the full lane trees drift; two configs of the same
  plugin can disagree.
- Ninja's incremental per-target behaviour already gives the fast loop;
  the only "build everything" path is the default target, which CI and
  the pre-PR lane should run anyway.

**Accepted costs:** configure parses every plugin (sub-second each once
JUCE is local); a shared-lib change is picked up by whichever target is
built; one JUCE line serves all plugins.

**Escape hatch (not now):** if a plugin's configure ever gets heavy or
needs a different dependency set, add `-DYALP_PLUGINS=<list>` scoping or
a git-ignored `CMakeUserPresets.json` per developer. Not repo policy.

## Build model changes (the source work)

1. **Root `CMakeLists.txt` becomes an orchestrator**: `project(yalp)`
   without a version, `include(cmake/deps-pins.cmake)`, FetchContent as
   today, `add_subdirectory(libs/dsp)`, `add_subdirectory(plugins/makegain)`.
2. **`plugins/makegain/CMakeLists.txt`** keeps `project(MakeGain VERSION
   x.y.z)`, `juce_add_plugin`, the plugin/test targets and the build
   stamp. The stamp reads the repo root: `CMAKE_SOURCE_DIR` for the
   `.git` test and the `git` working directory.
3. **`KIT_SANITIZERS`** in `CMakePresets.json` and the plugin/test
   targets (replaces `MAKEGAIN_SANITIZERS`).
4. **Warning flags become a helper** (`cmake/warnings.cmake`) matching
   source paths under `libs/` and `plugins/` (not the old `src|tests`
   root pattern), applied per target so bundled JUCE/opus stays exempt.
5. **Tests**: `kit_dsp_tests` for the shared units, `makegain_tests` for
   plugin units; one `add_test` each; test names namespaced.
6. **Artefacts** move to
   `build/<preset>/plugins/makegain/MakeGain_artefacts/Release/` — the
   CI packaging step in `m4-ci-plan.md` must use that path (one-line
   change when that plan resumes).

## DSP dependency threshold (owner, 2026-12-05)

Applies to `libs/dsp` and any future shared DSP. Hand-write a unit only
when all of these hold:

- it is small (≈≤300 lines) and specified by a standard or paper with
  published test vectors (BS.1770 K-weighting, a windowed loudness
  meter, a one-pole follower);
- it can be allocation-, lock- and I/O-free after construction;
- no dependency already in the tree does the job.

Inside plugins, `juce_dsp` is fine where it fits; the JUCE-free rule
governs the shared library's API, not plugin-internal code.

Anything larger (FFT, resampling, convolution, gated integrated
loudness, true peak, time-stretch) gets a pinned library behind a
plain-C++ interface — MIT/BSD preferred, RT safety verified rather than
assumed. DSP tests link Catch2 only, so the red/green loop stays in
seconds; the compile itself rejects a JUCE include in `libs/dsp`.

Not recorded, on purpose: library choices, a standalone DSP build
entry, naming and structure. Each waits for the problem that needs it.

## Version, tags, release model

- `scripts/check-version.sh [plugin]`: read
  `plugins/<plugin>/CMakeLists.txt` `project(VERSION)`,
  `plugins/<plugin>/CHANGELOG.md` top heading, and the HEAD tag matching
  `<plugin>-v*`; no argument iterates all plugins (what `docker-check.sh`
  calls). A legacy `v*` tag maps to `makegain` for pre-move tags.
- `scripts/stage-linux-artifacts.sh`: add `--plugin` (default
  `makegain`), point at the new artefact path, read the plugin's
  `CMakeLists.txt`/`CHANGELOG.md`. Backlog item 3 (build-input digest)
  stays a separate ruling but should use plugin-scoped input paths.
- `doc/ai/release-model.md`: repo-wide rules (branches, PRs, tags,
  draft-only publication). The milestone→version table (M0 `v0.1.0` …
  M4 `v1.0.0`) is MakeGain's and moves into `plugins/makegain/doc/ai/`.
- GitHub releases attach to tags, so per-plugin tags give per-plugin
  releases in one repo. Required checks stay the three repo-level
  `ci / <preset>` cells after M4.

## Docs and skills split

- **Global skill** (`~/.config/opencode/skills/juce-plugin-standards/`):
  rules that hold for any JUCE plugin — session start, branch/commit
  gates, red/green, comment standard, entry-point/code-tour pattern,
  presets and formats, lane reading, doc split. Short; no repo paths.
- **Repo `AGENTS.md`**: stays binding and self-contained (a clone must
  work without `$HOME`). MakeGain facts (FR path, version, tag prefix,
  brand, tier-2 provenance) become a pointer table.
- **Repo skill** `.opencode/skills/plugin-kit/SKILL.md`: thin — "read
  AGENTS.md; kit facts are X; MakeGain facts live in
  `plugins/makegain/doc/`".
- `doc/ai/README.md` index: stable map of ledger filenames, so
  references from moved plans stay resolvable (rule 12).

## Phases, branches, commits

Branch `m4-monorepo` from `main@e32480d` (created 2026-12-05) — PR A:

1. `docs: monorepo plan and rulings` — this file (docs-exempt).
2. `build: yalp layout, libs/dsp and plugins/makegain, dev targets` —
   moves + CMake wiring, pure-rename content except the CMake files and
   the `CMAKE_SOURCE_DIR` stamp fix. Checkpoint: `check-all.sh` green
   (both presets), `docker-check.sh` green, version gate OK, one
   `--plugin` lane run. Rename-heavy diff; git rename detection makes
   it reviewable — justify the file-count metric in the PR description.
3. `build: COMPANY_NAME "yalp authors"` — MakeGain's metadata change,
   kept separate from the layout diff because it is user-visible.
4. `docs: repo renamed to yalp` — README title, `build.md` clone
   lines, FR header. Written after the owner's GitHub rename, before
   the final push; the remote change itself is the owner's.

Branch `m4-kit-docs` from `main` after PR A merges — PR B:

1. `scripts: version gate and staging are plugin-aware` — source gate;
   checkpoint output quoted (MakeGain OK; unknown plugin rejected).
2. `docs: kit vs plugin doc split; release model per-plugin tags` —
   moves + link sweep + snapshot-hygiene scan.
3. `skills: plugin-kit skill, MakeGain pointers` — repo side only.

Then `m4-ci` (the stashed `m4-ci-plan.md`) resumes on top, adapted:
`tags: ['*-v*']`, per-plugin packaging path, same three cells.

The DSP naming work waits for plugin #2 or a real problem.

Global skill write (machine-local, shown as a diff in chat, no commit)
rides with PR B.

## Deferred, not blocking (owner, 2026-12-05)

- **DSP naming/structure, library adoption, standalone DSP build
  entry** — wait for plugin #2 or a real problem; the threshold above is
  the only recorded rule.
- **Debug preset** — presets force Release; add a `-debug` variant only
  if the inner loop needs it.
- **Second plugin** — name, identity and scope are its own plan.

## Risks / checks

- Build stamp after the move: `.git` test and git working directory
  must be the repo root, not the plugin subdir.
- `COPY_PLUGIN_AFTER_BUILD` keeps copying to the host plugin dirs —
  local behaviour unchanged.
- CI cache keys keep working (`_deps` lives under `build/<preset>`).
- Doc link sweep: `grep` for every moved filename before PR B is shown.
- The stashed publication ruling (draft-only, no publish before
  `v1.0.0`) is orthogonal and lands with M4 after the move.

## What this plan does not do

No plugin #2 code, no separate kit repo, no CI implementation (next
slice), no signing/notarization, no preset per plugin, no splitting
`gain_computer`/`fast_level` into the kit, no DSP namespace rename, no
DSP library adoption or standalone DSP build entry before a real
problem, no repo rename performed by the agent.
