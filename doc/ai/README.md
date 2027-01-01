# Ledger index

> Stable map of the repo's ledger and snapshot files, so references from
> moved plans stay resolvable (AGENTS.md rule 12). `doc/ai/` and
> `plugins/*/doc/ai/` are ledgers; `doc/human/` and
> `plugins/*/doc/human/` are current-state snapshots.

## Repo ledgers (kit + process)

| File | Holds |
|---|---|
| [`decisions.md`](decisions.md) | flat register of owner rulings, newest first |
| [`backlog.md`](backlog.md) | decided-but-not-started work |
| [`release-model.md`](release-model.md) | branches, per-plugin tags, release rules |
| [`visual-grammar.md`](visual-grammar.md) | shared panel language for every plugin |
| [`m4-plan.md`](m4-plan.md) | M4 CI/CD + release plan |
| [`m4-monorepo-plan.md`](m4-monorepo-plan.md) | monorepo layout plan and rulings |
| `m4-ci-plan.md` | M4 CI plan (lands with the CI branch) |

## Per-plugin ledgers

MakeGain (`plugins/makegain/doc/ai/`):

| File | Holds |
|---|---|
| [`MakeGain_TS-v0.1.md`](../../plugins/makegain/doc/ai/MakeGain_TS-v0.1.md) | technical spec + decision log |
| [`m0-plan.md`](../../plugins/makegain/doc/ai/m0-plan.md) … [`m3-plan.md`](../../plugins/makegain/doc/ai/m3-plan.md) | milestone plans and rulings |
| [`release-table.md`](../../plugins/makegain/doc/ai/release-table.md) | MakeGain milestone → tag table |

TryHard (`plugins/tryhard/doc/ai/`):

| File | Holds |
|---|---|
| [`TryHard_TS-v0.1.md`](../../plugins/tryhard/doc/ai/TryHard_TS-v0.1.md) | technical spec + decision log |
| [`m0-plan.md`](../../plugins/tryhard/doc/ai/m0-plan.md) | M0 plan, assertions and checkpoints |
| [`m1-plan.md`](../../plugins/tryhard/doc/ai/m1-plan.md) | M1 plan, assertions and checkpoints |
| [`release-table.md`](../../plugins/tryhard/doc/ai/release-table.md) | TryHard milestone list (tags deferred until release) |

## Human snapshots

| Area | Files |
|---|---|
| Kit | [`doc/human/build.md`](../human/build.md), [`CONTRIBUTING.md`](../../CONTRIBUTING.md), [`README.md`](../../README.md) |
| MakeGain | `plugins/makegain/doc/human/`: FR contract, usage, install, code tour |
| TryHard | `plugins/tryhard/doc/human/`: FR contract, code tour |
