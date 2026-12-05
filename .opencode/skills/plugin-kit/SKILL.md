---
name: Plugin kit
description: Working in the yalp monorepo — kit layout, lane commands, and where per-plugin facts live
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

## Ledgers

Repo ledgers live in `doc/ai/`; the stable file map is
[`doc/ai/README.md`](../../../doc/ai/README.md). Human docs are
current-state snapshots only (AGENTS.md rule 12).

## MakeGain

MakeGain facts (FR contract, tech spec, milestone plans, host identity,
release table) live in `plugins/makegain/doc/`; the pointer table is at
the end of `AGENTS.md`.
