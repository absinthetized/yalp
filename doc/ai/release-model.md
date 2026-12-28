# Release & branching model

> **Audience: AI/owner process material** — collaboration rules (who may
> commit, push, tag, merge). Humans cutting releases: this is the how.

> Owner-ratified 2026-10-17 (in force from the commit that introduces this
> file — see AGENTS.md §6). Supersedes the m0-plan's placeholder "tag m0".

Tags are **per plugin**: one repository, one release stream per plugin.

## Branches

- **Permanent:** `main` only. Always green.
- **Unit of work = branch = PR.** A milestone is the largest PR we open;
  patches and docs are tiny PRs. No `develop`, no long-lived branches.
- Naming: `mN[-descriptor]` for milestone phases (e.g. `m1-mvp`,
  `m1-loudness-kernel`), plain descriptive names otherwise
  (`m0-release-model` for this file), `fix-*` for patches.
- `main` is protected on GitHub: everything beyond the pre-2026-10-18
  pushes goes through branch + PR (owner-set rule). The owner personally
  remains exempt from history rules: force-push allowed for the owner.
- AI agents never push and never merge; they commit on a work branch and
  hand the push/PR/merge to the owner (AGENTS.md §2 and §6).

## Versions & tags

- Semver per plugin, with pre-1.0 semantics. One tag scheme:
  **`<plugin>-vX.Y.Z`** (`makegain-v0.3.1`, `other-v0.1.0`).
- The existing `vX.Y.Z` tags are MakeGain's pre-move history. They stay
  as history; the version gate maps them to `makegain` until the first
  `makegain-v*` tag exists.
- Milestones map onto a plugin's minor versions unless the milestone is
  the one that completes that plugin's contract. MakeGain's
  milestone→tag table lives in
  [`plugins/makegain/doc/ai/release-table.md`](../../plugins/makegain/doc/ai/release-table.md).
- **A plugin's `v1.0.0` triggers on substance, not schedule:** the first
  milestone that completes the entire frozen FR contract is that
  plugin's major. Breaking changes may promote any future milestone to a
  major, but nothing before the full-FR point gets a number ≥ 1.
- Patch tags (`<plugin>-vX.Y.Z`) for bugfix strands between milestones.
- Tags are created by the owner post-merge (annotated), after checkpoint
  rows in the milestone plan go green.
- **Pre-tag gate:** `scripts/check-version.sh <plugin>` must print OK
  before the tag is created (CMake `project(VERSION)` = the plugin's
  CHANGELOG top section; the same check runs as tier-1 step `[0/2]` for
  every plugin once HEAD is tagged). Bumping `project(VERSION)` is part
  of the release PR.

## GitHub Releases

- GitHub releases attach to tags, so per-plugin tags give per-plugin
  releases in one repository.
- **No GitHub Releases object for a plugin until that plugin's
  `v1.0.0`.** Distribution before v1 is "clone and build" (FR-18). From
  `v1.0.0-rcN`, Releases objects carry per-OS zipped artifacts, produced
  by CI (backlog item) — this is also the point where proper code
  signing is decided.
- Required checks stay the three repo-level `ci / <preset>` cells after
  M4.

## CHANGELOG

`plugins/<plugin>/CHANGELOG.md` exists from that plugin's first tag
commit (absent before it is normal; the version gate fails a tagged
HEAD that has no changelog); one section per tag. The agent writes the
entry in the **same PR that changes the behaviour**, under the version
section the PR decides
(a version bump, when the PR carries one, is part of that same review);
the owner retunes it (strikes/retunes) and freezes the section at the
tag commit — fact-only entries; rationale stays in the ledgers. Release
notes for future releases are derived from it.

## Protection tightening schedule

| Phase | Rules on `main` |
|---|---|
| now (no CI) | PRs required; no other gates enforced (force-push owner-exempt) |
| after CI enablement | CI green required on PRs; agents land via PRs only; owner direct-push grace retained |
