# TryHard release table — milestones (tags deferred)

TryHard's milestone list (TryHard_TS-v0.1.md §8). The repo-wide rules
(branches, per-plugin tags, pre-tag gate) live in
[`doc/ai/release-model.md`](../../../../doc/ai/release-model.md).

Development is untagged: no tag, no version bump and no `CHANGELOG.md`
until the release milestone (M5). Tag names, when the owner cuts the
first one, will be `tryhard-vX.Y.Z`.

| Milestone | Tag | Content |
|---|---|---|
| M0 | untagged | plugin scaffold, identity, parameter/state plumbing, mono/stereo buses, bit-exact host bypass |
| M1 | untagged | core chain + Peak limiter (Global Gain, Side Trim, Peak limiter, 20 ms smoothing, latency); first multiarch checkpoint (Linux arm64 + x64) |
| M2 | untagged | Waveshaper (base-rate integration, stability matrix, `waveshaper.md`) |
| M3 | untagged | Clipper (sine knee, new above-0 dBFS fixed ceiling from the clipper-ceiling bug ruling, ringing guard, base-rate integration, clip duty/depth detectors) |
| M4 | untagged | True Peak + 4× oversampling (shared polyphase resampler, topology transitions, latency matrix, guard values finalized) |
| M5 | first tag (owner cut) | 780×340 panel, meters, host matrix, full FR contract — first user-usable release |

The first tag triggers on substance, not schedule: the milestone that
completes the entire frozen FR contract is the release.
