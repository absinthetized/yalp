# TryHard release table — milestone to tag

TryHard's milestone→version mapping (TryHard_TS-v0.1.md §8). The
repo-wide rules (branches, per-plugin tags, pre-tag gate) live in
[`doc/ai/release-model.md`](../../../../doc/ai/release-model.md).

Tag names are `tryhard-vX.Y.Z`.

| Milestone | Tag | Content |
|---|---|---|
| M0 | `tryhard-v0.1.0` | plugin scaffold, identity, parameter/state plumbing, mono/stereo buses, bit-exact host bypass |
| M1 | `tryhard-v0.2.0` | core chain + Peak limiter (Global Gain, Side Trim, Peak limiter, 20 ms smoothing, latency) |
| M2 | `tryhard-v0.3.0` | Waveshaper + Clipper (base-rate integration, knees/ceiling, detector internals) |
| M3 | `tryhard-v0.4.0` | True Peak + 4× oversampling (shared polyphase resampler, topology transitions, latency matrix) |
| M4 | `tryhard-v1.0.0` | 780×340 panel, meters, host matrix, full FR contract |

`tryhard-v1.0.0` triggers on substance, not schedule: the first
milestone that completes the entire frozen FR contract is the major.
