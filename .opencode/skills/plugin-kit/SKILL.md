---
name: Plugin kit
description: Working in the yalp monorepo — kit layout, lane commands, the new-plugin workflow, and where per-plugin facts live
---

# YALP plugin kit

**`AGENTS.md` at the repo root is the binding contract.** Read it first;
this skill only orients you in the layout and points at per-plugin facts.
On any conflict, AGENTS.md wins.

## Layout

- One repo, one kit: build lane, presets, `libs/dsp`, visual grammar and
  collaboration rules live at the root.
- Plugins live in `plugins/<name>/`, each with its own `CMakeLists.txt`
  (version truth), tests, `CHANGELOG.md`, `doc/human/` (snapshot) and
  `doc/ai/` (ledger).

## Lane

- Inner loop: `cmake --build build/<preset> --target <plugin>_dev`,
  `ctest --test-dir build/<preset> -R '^<plugin>\.'`.
- One plugin, full lane: `scripts/check-all.sh --plugin <name>`.
- Everything, pre-PR: `scripts/check-all.sh` and
  `scripts/docker-check.sh`. Read the one-line summary; open only the
  failing step's log.
- Tags are per plugin: `<plugin>-vX.Y.Z` — `doc/ai/release-model.md`.

## New plugin

A new plugin (`AGENTS.md` rule 16) runs three stages. Each stage is its
own fresh session (freeze the brief between stages, resume at the start)
and its own branch following `doc/ai/release-model.md`. A stage never
shares a session with another stage; one that does not fit a single
session splits across fresh sessions at a clean point. One fact, one
doc: the FR is a human snapshot (requirement numbers `FR-n` stable and
never reused); the TS is a ledger (dated decision log, amendments
appended); rulings go in `doc/ai/decisions.md` at decision time.
`doc/ai/visual-grammar.md` binds from stage 1.

| Stage | Mode | Deliverable | Close when |
|---|---|---|---|
| 1. Functional requirements + UX/UI | interview | `plugins/<plugin>/doc/human/<Plugin>_FR.md` | contract complete, no product question open, owner freezes |
| 2. Technical specification | interview, reuse-first | `plugins/<plugin>/doc/ai/<Plugin>_TS-v0.1.md` | every `[assumed]` item resolved, no technical question open, owner freezes |
| 3. Implementation (fresh session per milestone) | plan → red/green | `plugins/<plugin>/doc/ai/mN-plan.md` + code + docs | milestone checkpoints green, PR lands |

- **Interview mode (stages 1–2):** ask questions in batches and keep
  asking until the owner says stop or every open question is closed.
  Offer options with trade-offs; never guess a ruling. Open questions
  live in a named list; at close it is empty or the rest are explicitly
  owner-deferred. No code is written in either stage.
- **Stage 1** fixes the working name; the directory is
  `plugins/<lowercase-name>/` from then on. It covers product story,
  non-goals, user workflow, quality requirements, formats/distribution
  stance, UX/UI in words against the visual grammar, and `FR-n` IDs.
  Algorithms, libraries, structure and host identity are left to the TS.
- **Stage 2** reuses the kit before writing new. Third-party fragments
  must be AGPLv3-compatible (LSP is a named candidate for DSP fragments)
  and carry mandatory attribution: a provenance row in the TS (project,
  version/commit, files, licence, copyright holder), the licence header
  and attribution in the source, required licence text kept. The DSP
  dependency threshold in `doc/ai/m4-monorepo-plan.md` decides
  hand-written unit vs library; RT safety is verified. The TS also
  decides host identity (`org.yalp.<name>`, own
  `PLUGIN_MANUFACTURER_CODE` / `PLUGIN_CODE`) and the `M0..Mn` milestone
  roadmap with exit criteria mapped to FR numbers.
- **Stage 3:** the milestone plan (goal and exit criteria, branch and
  base commit, commit breakdown, checkpoints) is approved before coding.
  Then rule 8 red/green, the comment standard, quiet lane summaries,
  `CHANGELOG.md` in the behaviour PR, user docs with the milestone, the
  plugin's `release-table.md`.
- **Milestone-exit manual checkpoint (AGENTS.md rule 17):** container
  lanes (`check-all.sh`, `docker-check.sh` arm64 + `--x64`) cover
  compile/tests only. Every milestone exit also runs **both** manual host
  checks: macOS host smoke on the auto-installed bundles and bare-metal
  Asahi Tier-2 smoke on artifacts staged with
  `scripts/stage-linux-artifacts.sh --plugin <name>` at the current HEAD.
  Record both outcomes in the milestone plan before closing the exit.

## Ledgers

Repo ledgers live in `doc/ai/`; the stable file map is
[`doc/ai/README.md`](../../../doc/ai/README.md). Human docs are
current-state snapshots only (AGENTS.md rule 12).

## MakeGain

MakeGain facts (FR contract, tech spec, milestone plans, host identity,
release table) live in `plugins/makegain/doc/`; the pointer table is at
the end of `AGENTS.md`.
