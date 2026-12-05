# MakeGain release table — milestone to tag

MakeGain's milestone→version mapping. The repo-wide rules (branches,
per-plugin tags, pre-tag gate) live in
[`doc/ai/release-model.md`](../../../../doc/ai/release-model.md).

Tag names are `makegain-vX.Y.Z` from the monorepo move; the earlier
`vX.Y.Z` tags are the same release stream and stay as history.

| Milestone | Tag | Content |
|---|---|---|
| M0 | `v0.1.0` | walking skeleton — **macOS-validated scope** (Linux compile/exec validation moved to the `m0-linux-inner-loop` branch + native Asahi session; release notes state the boundary honestly) |
| M1 | `v0.2.0` | MVP compensation |
| M2 | `v0.3.0` | robust analysis + UI |
| M3 | `v1.0.0-rcN` | rc series, workflow/stereo |
| M4 | `v1.0.0` | GA |

`v1.0.0` triggers on substance, not schedule: the first milestone that
completes the entire frozen FR contract is the major.
