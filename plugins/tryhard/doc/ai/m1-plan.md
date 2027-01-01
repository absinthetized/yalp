# TryHard M1 Implementation Plan — core chain, Peak limiter

> **Audience: AI/owner process material** — milestone plan and checkpoint
> ledger. Humans: start at the docs map.
>
> v1.2 — 2026-12-28. Branch **`tryhard-m1`**, base **`main@6ad9906`**
> (merged `TryHard_TS-v0.1.md` with the M1 multiarch ruling). Owner
> rulings after v1: limiter attack is linear-in-dB preview ramps landing
> exactly at the lookahead deadline (no ease); limiter gains a
> non-automatable four-position Character release selector with a
> dB-domain release curve; Waveshaper enable checkbox removed (Steepness
> 0 % is exact identity; Clipper keeps its checkbox as its only control),
> so the parameter table stays ten IDs — `ws_enable` out, `lim_character`
> in. TS §3.6, FR-18/FR-21/FR-24, FR-9..FR-31, TS §5 and this plan carry
> the amended contract (docs-only C1b/C1c). Commit policy per `AGENTS.md`:
> plan approved by the owner before coding; source commits keep the
> per-commit eyeball gate; docs-only commits may land directly;
> red/green per rule 8.

## Goal (TS §8 M1)

Put the first real signal path inside TryHard: **Global Gain → Side Trim →
Peak limiter → final clamp**, with 20 ms parameter smoothing, the 1.5 ms
lookahead latency reported to the host, and the limiter gain-reduction /
output-peak meter detector internals behind lock-free atomics. True Peak
mode persists but processes as Peak until M4; Steepness and Clipper
enable parameters persist but no stage exists until M2/M3.

### Exit criteria (TS §8 M1, mapped to FR)

- Global Gain (FR-12): ±24 dB linear gain applied before everything else,
  default 0 dB, 0 dB exact identity after snap, 20 ms one-pole smoothing,
  no compensation.
- Side Trim (FR-13, FR-14): stereo M/S side-only matrix, ±3 dB, default
  0 dB, double arithmetic, mono sum invariant, k == 1.0 bit-exact skip;
  mono bus leaves the single channel untouched while the smoother keeps
  tracking its target; layout updates the atomic `isMonoBus` flag.
- Limiter (FR-18, FR-19): Peak mode always in the path; ceiling is the
  threshold and ceiling (0…−3 dBFS, immediate; window reductions
  recomputed on ceiling change); 1.5 ms lookahead linear-in-dB preview
  attack ramps landing exactly at the deadline (`A[n] = max_m (m/L) *
  R[n-m]`, ceiling by construction); dB-domain release
  `D_rel(t) = D0 * exp(-(t/(R_s*fr))^p)` with Release 10–1000 ms as the
  63.2 % dB recovery time and 20 ms Release-time smoothing applied to
  `R_s` inside that anchored formula (a Release change mid-release
  recomputes from the same anchor); Character
  selector Aggressive/Quick/Smooth/Calm (`p = 1.0/1.25/1.5/2.0`, default
  Smooth, non-automatable; change mid-release restarts from current
  reduction); Link 0–100 % (worst-case linear gain + dB blend) smoothed
  20 ms; final base-rate clamp at the active contract ceiling. True Peak
  selection persists and processes through the same Peak path in M1 (M4
  replaces it).
- Latency (FR-4, Peak): `L = max(1, lround(0.0015 * sampleRate))`; reported
  via `setLatencySamples` in `prepareToPlay` (M1 has no topology change).
- Meter detector internals (FR-26, FR-27 sources): limiter gain reduction
  (worst channel, instant attack, 300 ms dB release) and output peak
  (post-clamp sample peak, 300 ms dB bar release, numeric hold with
  reset flag and mode-switch reset), written to atomics; never alter
  audio.
- Smoothing (FR-21): Global Gain, Side Trim, Link and Release time are
  per-sample one-pole smoothers (20 ms) with exact snap; Character is a
  discrete non-automatable choice; ceiling takes effect immediately.
- Determinism/RT safety (FR-1, FR-2): all DSP buffers allocated in
  `prepareToPlay`; block splitting without reallocation; whole-block vs
  split-block bit-identical output; repeated prepare resets state;
  sanitizer lane runs the DSP sources.
- First multiarch checkpoint (TS §8): Linux arm64 and Linux x64 (`--x64`)
  lanes green through `scripts/docker-check.sh`; manual host checkpoint
  on both macOS (Reaper, auto-installed bundles) and bare-metal Asahi
  (Reaper/Ardour, arm64 artifacts staged at HEAD with
  `scripts/stage-linux-artifacts.sh --plugin tryhard`) (AGENTS.md rule 17).
- Untagged at exit: no tag, no `CHANGELOG.md`, `project(VERSION)` stays
  `0.1.0`.

## Scope

Deliverables (paths under `plugins/tryhard/` unless noted):

| Path | M1 contents |
|---|---|
| `src/dsp/constants.h` | All M1 constants in one place: 20 ms smoothing, 1.5 ms lookahead, 300 ms meter release, −60 dB display floor, default ceiling/release/link/character `p` table, snap epsilons, 1e-12 magnitude guard |
| `src/dsp/smoother.h` | Header-only `OnePoleSmoother` (per-sample one-pole, target, snap, settled check) |
| `src/dsp/gain_stage.{h,cpp}` | `GainStage`: Global Gain + Side Trim M/S matrix, mono-inert branch, double matrix arithmetic |
| `src/dsp/limiter.{h,cpp}` | `PeakLimiter`: input/delay ring `L+1`, required-reduction ring `L+1`, linear-in-dB preview ramps, dB-domain release segment with Character `p`, ceiling-change window recompute, stereo link, output multiply |
| `src/dsp/meters.{h,cpp}` | `GainReductionMeter`, `OutputPeakMeter`, `MeterBank` (detector states + atomic slots + reset flag) |
| `src/dsp/chain.{h,cpp}` | `Chain`: fixed M1 chain Global Gain → Side Trim → Peak limiter → final clamp, block splitting, parameter snapshot (including `lim_character`), meter updates, latency `L` |
| `src/plugin/parameters.cpp` | Remove `ws_enable` (Steepness 0 % is identity; Clipper keeps `clip_enable`) and add `lim_character` choice between `lim_release` and `lim_link` (TS §5 order, labels, default Smooth, non-automatable) |
| `src/plugin/TryHardProcessor.{h,cpp}` | Reads APVTS atomics per block (including `lim_character`), drives `Chain`, splits oversized blocks, resets/snaps on prepare and state load, reports latency, updates `isMonoBus`, exposes lock-free meter accessors/reset for tests and the M5 editor |
| `CMakeLists.txt` | Add `src/dsp/*.cpp` to `TryHard` and `tryhard_tests` as stages land; add M1 test sources; new ctest entries `tryhard.smoother`, `tryhard.gain`, `tryhard.limiter`, `tryhard.chain`, `tryhard.meters`, `tryhard.wiring`; keep existing ctest entries |
| `tests/dsp/smoother_test.cpp`, `gain_stage_test.cpp`, `limiter_test.cpp`, `chain_test.cpp`, `meters_test.cpp` | Catch2 JUCE-free M1 assertions (below) |
| `tests/plugin/plumbing_test.cpp` | M0 parameter/state assertions updated to ten parameters: `ws_enable` removed, `lim_character` added |
| `tests/plugin/dsp_wiring_test.cpp` | JUCE-linked processor wiring assertions (below) |
| `doc/human/code-tour.md`, `doc/ai/README.md`, `doc/ai/m1-plan.md` | Snapshot file map / entry-point chain update (C8); ledger index row |

Explicit non-goals of M1:

- No Waveshaper (M2), no Clipper (M3), no 4× resampler, no True Peak
  processing, no guard constants, no topology-transition state machine or
  fade-swap-fade, no 30 Hz latency publish timer (M4). `ws_steepness`
  and `clip_enable` persist and have no audio effect in M1;
  `lim_mode = True Peak` persists and runs the Peak path; `getLatencySamples`
  is `L` for every mode/enable state in M1 (M4 installs the `64 + L`
  matrix and topology transitions).
- No panel, controls, meters drawing, over-0 lamp or zoom transform (M5);
  the editor stays the build-stamp shell.
- No Clip duty/depth detectors (M3), no true-peak monitor interpolator (M4).
- No changes to the frozen FR or TS, no dependency pin changes, no new
  third-party code (§2.4 provenance table stays empty), no `libs/dsp`
  changes, no tag/push/PR/merge from the agent.

## DSP design notes (implementation contract)

- **`OnePoleSmoother`** — `prepare(sampleRate, timeMs, snapEps)`,
  `snapTo(v)`, `setTarget(v)`, `next()`; recursion
  `y[n] = target + (y[n-1] - target) * exp(-1 / (timeMs * 0.001 * sr))`;
  when `|y - target| <= snapEps` it returns the exact target (and stores
  it). Default snap epsilon `1e-7`; gain and link smoothers use `1e-6`
  per TS §5 so neutral values snap to exact `1.0`. Double state.
- **`GainStage`** — smoothed linear gain `g = 10^(global_gain/20)` and
  side scale `k = 10^(side_trim/20)`. Per sample, both smoothers advance
  (including the side smoother on a mono bus, so it tracks its target).
  Mono: `y = x * g` (skip when `g == 1.0`); side matrix not applied.
  Stereo: apply `g`, then if `k == 1.0` skip the matrix and keep L, R
  unchanged; otherwise double matrix `M=(L+R)/2`, `S=(L-R)/2`,
  `L'=M+k*S`, `R'=M-k*S`, cast to float.
- **`PeakLimiter`** — `prepare(sampleRate, numChannels)` computes
  `L = max(1, lround(0.0015 * sampleRate))` and allocates per channel:
  input ring `L+1` samples (zeroed; supplies both the delayed output
  `x[n-L]` and the window magnitudes) and required-reduction ring `L+1`
  dB (zeroed); reduction state `D = 0`, `releaseActive = false`,
  `D0 = 0`, `n_start = 0`. No deque. `setTargets(ceilingDb, releaseMs,
  linkPercent, character)`: ceiling linear `C_lim = 10^(ceilingDb/20)`
  taken immediately; if `C_lim` changed, recompute the stored `R` ring
  from the input ring with the new ceiling; release time
  `R_s = releaseMs * 0.001` smoothed 20 ms one-pole (snap on
  prepare/reset); `ell = linkPercent/100` smoothed 20 ms; Character
  discrete index `0..3` mapping to `p = 1.0/1.25/1.5/2.0` (change while
  release active restarts segment: `D0 = D_prev`, `n_start = n`, new
  `p`). Per sample and channel: write `x[n]` into the input ring; compute
  `R[n] = max(0, 20 * log10(max(|x[n]|, 1e-12) / C_lim))` (dB, double)
  into the `R` ring; `A = max over m = 0..L of (m/L) * R[n-m]`;
  `R_emerging = R[n-L]`; if `A >= D_prev` → `D = A`,
  `releaseActive = false`; else start/continue release segment with
  `D_rel = D0 * exp(-((t / (R_s * sampleRate))^p))`, `t = n - n_start`,
  `R_s` being the smoothed value for this sample (anchor and `t` stay
  fixed across a Release change; raising Release can raise `D_rel`
  toward `D0` over the 20 ms glide — accepted, Release is a setup
  control, and `D >= A` still bounds the output);
  if `A >= D_rel` → `D = A`, `releaseActive = false`, else `D = D_rel`;
  snap `D < 1e-6` dB to `0.0` and `releaseActive = false`;
  `g_safe = D == 0 ? 1.0 : 10^(-D/20)` (double). Stereo link after both
  channels: `g_shared = min(g_safe_L, g_safe_R)`,
  `GR_own = 20log10(g_safe)`, `GR_shared = 20log10(g_shared)`,
  `GR_eff = GR_own + ell * (GR_shared - GR_own)`,
  `g_eff = 10^(GR_eff/20)`; mono `g_eff = g_safe`. Output
  `float(double(x[n-L]) * g_eff)`; also reports per-sample worst
  `min_ch(g_eff)` for the GR meter. `reset()` clears input/R rings,
  `D = 0`, `releaseActive = false`, `D0 = 0`, snaps smoothers to current
  targets. All memory sized in `prepare`; no allocation in process.
- **`Chain`** — `prepare(Config{sampleRate, numChannels, maxBlockSamples})`
  sizes the per-sample worst-gain scratch to `maxBlockSamples`; `reset`
  clears all stages/meter detector state and snaps smoothers;
  `process(float* const* channels, int numChannels, int numSamples,
  const ParamSnapshot&)` loops sub-blocks of at most `maxBlockSamples`
  (no allocation), runs `GainStage → PeakLimiter → final clamp
  y = clamp(y, -C_lim, +C_lim) → per-sample GR + output-peak meters`,
  while `C_lim` is the float-rounded linear ceiling of the block's
  snapshot. The block start consumes the hold-reset flag and clears the
  hold when `lim_mode` differs from the previous block. Latency is `L`.
  `ws_steepness` / `clip_enable` are not passed to the DSP in M1 (the
  final clamp is `C_lim`; the Clipper ceiling is fixed above 0 dBFS, so
  it never tightens the final clamp).
- **`MeterBank`** — detector state + `std::atomic<float>` slots
  `gainReductionDb`, `outputBarDb`, `outputHoldDb` and
  `std::atomic<bool> holdResetRequest`, written at the end of each
  process call. GR: per sample `gr = max(0, -20log10(max(min_g,1e-12)))`;
  `if (gr >= state) state = gr; else state = gr + (state-gr) *
  exp(-1/(0.3*sampleRate))`; snap to 0 below `1e-6` dB. Output peak: per
  sample post-clamp `|y|`: `barDb` attacks instantly up and releases with
  the same 300 ms one-pole toward the sample's dB; `holdLinear` max since
  reset; `outputBarDb`/`outputHoldDb` written floored at `-60.0` dB;
  reset flag consumed once at block start (clears hold); reset on
  `prepare`/`reset` and on mode change (hold only).
- **`TryHardProcessor`** — `prepareToPlay`: derive channel count from
  the current main bus (`1` mono, `2` stereo), `chain.prepare(sampleRate,
  channels, max(1, samplesPerBlock))`, read the APVTS snapshot and
  `chain.reset(snapshot)` (snap + clear), store `monoBusFlag`, set
  latency `L` via `setLatencySamples` when it changes. `processBlock`:
  guard unprepared zero-channel input, read the block snapshot from
  APVTS atomics (`global_gain`, `side_trim`, `lim_ceiling`, `lim_release`,
  `lim_character`, `lim_link`, `lim_mode`), consume the
  `dspResetRequested` flag from `setStateInformation` (snap + clear) or
  call `chain.setTargets`, update `monoBusFlag`, `chain.process` on the
  write pointers (splitting handled inside Chain). `processBlockBypassed`
  stays untouched. Exposes
  `isMonoBus()`, `getGainReductionDb()`, `getOutputPeakBarDb()`,
  `getOutputPeakHoldDb()`, `requestOutputHoldReset()`.

## Test assertions (owner review before GREEN)

DSP tests live in the JUCE-free `tryhard_tests` (Catch2, sanitizer lane);
processor wiring tests live in `tryhard_plugin_tests`. Deterministic
signals only (fixed LCG noise seed, sines, impulses, DC, ramps); no
wall-clock/random; float comparisons bit-exact with raw bit equality where
claimed, tolerance `1e-5` / 0.1 dB where numeric.

**`tryhard.smoother`** (`tests/dsp/smoother_test.cpp`, tag `[smoother]`):

1. Initial `snapTo(v)` returns `v` exactly; `setTarget` from a snapped
   value glides: response matches `target + (start-target)*exp(-n/tau)`
   within tolerance at n = 1, tau, 2·tau; 63.2 % of the step at 20 ms.
2. Per-sample change is bounded and monotone toward the target (no
   overshoot) for positive and negative steps; parameter jump mid-glide
   retargets without discontinuity; no NaN/Inf over dense target sweeps.
3. Snap: after enough samples `|y-target| <= snapEps` returns the exact
   target and stays there; default epsilon `1e-7`; unity `1e-6` path
   reaches exact `1.0` from below/above; `tau` derived from sample rate
   (44.1/48/96/192 kHz).

**`tryhard.gain`** (`tests/dsp/gain_stage_test.cpp`, tag `[gain]`):

1. Global Gain 0 dB after snap: finite inputs pass bit-exact; ±24 dB
   endpoints scale by `10^(±24/20)` within `1e-5`; +6 dB doubles;
   arbitrary dense inputs (incl. ±0, denormals, ±1, ±16) no NaN/Inf.
2. Smoothing: step 0 → +24 dB matches the 20 ms one-pole law on the
   output/input ratio; per-sample gain change bounded (no step); rapid
   automation (target change every sample/block over the full range) no
   clicks/NaN, output finite.
3. Side Trim stereo: ±3 dB matches `M=(L+R)/2, S=(L-R)/2, L'=M+kS,
   R'=M-kS` within `1e-5`; mono sum invariant `L'+R' = 2M` within
   tolerance; 0 dB (k == 1) returns L, R bit-exact even for dense inputs;
   L == R at 0 dB unchanged bit-exact; 20 ms smoothing law; ±3 dB range
   endpoints.
4. Side Trim mono: single channel bit-exact pass-through at 0 dB global
   with non-zero side trim; with non-zero global gain only global gain
   applies; the side smoother still tracks its target, so after running
   mono with side trim +3 dB then switching to stereo the matrix applies
   +3 dB immediately (within tolerance of the settled value).
5. Chunk invariance: whole buffer vs odd/chunked blocks bit-identical.

**`tryhard.limiter`** (`tests/dsp/limiter_test.cpp`, tag `[limiter]`):

1. Latency: latency constant equals `L = max(1, lround(0.0015*fs))` at
   44.1/48/96/192 kHz (66/72/144/288); an impulse at input index `p`
   appears at output index `p + L`, nothing before (zeros), bit-exact for
   a below-ceiling impulse.
2. Ceiling (ceilings 0, −0.5, −1, −3 dBFS; dense impulses, DC steps,
   997 Hz and fs/4 sines, square, deterministic LCG noise, ramps, +24 dBFS
   extremes): every output sample `|y| <= (float)C_lim` mathematically
   after output cast; no overshoot; steady limited sine/DC peaks sit at
   the ceiling; output finite everywhere.
3. Unity below ceiling: with input at least 0.1 dB below the ceiling
   (DC, sine, noise, silence, impulse) output equals input delayed by `L`
   bit-exact (unity multiply by 1.0); limiter reports worst gain 1.0.
4. Attack preview ramps (linear-in-dB, exact landing): DC 0.25 with a
   single 2.0 impulse at input index `p` (ceiling 0 dB) on top; required
   reduction `R = 20*log10(2.0 / C)`. Before `p`, reduction is 0. For
   `k = 1..L`, at output time `n = p + k` the measured reduction
   `-20*log10(|y[n] / delayed_input[n]|)` equals `(k/L) * R` within
   `1e-4` dB (constant dB slope, linear-in-dB ramp); the last step
   `D(L) - D(L-1)` equals `R/L` within tolerance (no gain step at the
   deadline); `D(L) == R`; reduction begins in the lookahead window
   before the impulse emerges (`D(p+1) > 0`); output at `p + L` respects
   the ceiling. Repeat with ceiling −3 dBFS and with two overlapping
   impulses of different depths: envelope equals the `max` of their ramps
   within tolerance and never exceeds the ceiling.
5. Release curve and Character: impulse 2.0 at `p` followed by DC 0.25;
   peak output at `n0 = p + L`; release segment starts at `n0 + 1`
   (`t = n - n_start`), `D0 = R`. For each Character
   `p = 1.0/1.25/1.5/2.0` the measured dB reduction
   `-20*log10(output / 0.25)` follows
   `D(t) = D0 * exp(-(t / (R_s * fs))^p)` within `1e-4` dB over
   `t = 0..3 R_s fs`; at `t = R_s * fs` (use `R = 100 ms` at 48/96 kHz,
   integer sample count) reduction is `D0 * e^-1` (63.2 % recovered in
   dB) for every Character; shape ordering: at `t = 0.5 R` remaining
   reduction is strictly larger for larger `p`, at `t = 2 R` strictly
   smaller; `R = 10` and `R = 1000 ms` endpoints match their curves;
   smaller `R` recovers faster (monotone in `R`); release only starts
   after the peak output sample (`n0` still at `D = R`, no decay during
   attack).
6. Release-time smoothing: changing `R` from 10 ms to 1000 ms mid-release
   feeds a 20 ms one-pole smoothed `R_s` into the anchored formula:
   measured reduction matches a reference implementation of the
   documented rule (`D = D0 * exp(-(t/(R_s[n]*fs))^p)` with original
   `D0`/`n_start` and the 20 ms one-pole `R_s`) within `1e-4` dB across
   the transition and after the new time constant settles; the upward
   bounce as `R_s` rises is accepted behavior, not clamped away; ceiling
   holds throughout.
7. Character change mid-release: switching e.g. Aggressive → Calm while
   a release segment is active restarts the segment from the current
   reduction: the change sample has the same reduction as the previous
   sample (within `1e-9` dB, no step), subsequent samples follow the new
   `p` curve anchored at that value; switching to a faster Character is
   also continuous; ceiling holds.
8. Link (stereo; L impulse above ceiling, R below): `link = 0` → R output
   bit-exact delayed input, L reduced; `link = 100` → both channels get
   the same gain `min(g_safe_L, g_safe_R)` (applied gains equal within
   `1e-6`), R attenuated by the L reduction; `link = 50` → measured
   `GR_eff_R = GR_own_R + 0.5*(GR_shared - GR_own_R)` within 0.01 dB
   against the own gains from the `link = 0` run; ceiling holds for
   `link ∈ {0, 25, 50, 75, 100}` on dense stereo signals; mono output is
   bit-identical for `link = 0` and `link = 100`; link step 0 → 100 is
   smoothed over 20 ms (no step) and ceiling holds during the transition.
9. Ceiling change immediate: stepping ceiling 0 → −6 dB with a −3 dBFS
   signal recomputes the stored window and applies the new ceiling on
   the very next output sample (gain may step on the abrupt ceiling
   change; envelope/clamp never exceed the new ceiling); also test
   −3 dBFS ceiling with a −3 dBFS signal and returning to 0 dBFS.
10. Determinism/reset: whole vs odd-chunked processing bit-identical;
    `prepare`/`reset` restores the initial state (same input → same
    output bit-identical); stress input with all ranges and all
    Characters no NaN/Inf.

**`tryhard.meters`** (`tests/dsp/meters_test.cpp`, tag `[meters]`):

1. GR meter: value is `-20log10(min_ch(g_eff_ch))` worst channel (≥ 0);
   instantaneous attack (block's worst reduction visible immediately);
   release one-pole 300 ms in dB (after reduction stops, remaining GR at
   300 ms is `e^-1` of the starting value within tolerance); zero/snap to
   0 dB without reduction; mono single channel; reading atomics leaves
   audio bit-identical.
2. Output peak meter: bar attacks instantly to the post-clamp sample
   peak and releases one-pole 300 ms in dB (`e^-1` after 300 ms);
   numeric hold equals maximum post-clamp `|y|` since reset (monotone
   non-decreasing while held); reset request consumed at the next block
   boundary clears hold then tracks the new block; limiter-mode change
   clears hold; prepare/reset clears bar and hold; display floor
   `-60.0` dB on silence; stereo takes the max over channels; True Peak
   mode uses sample peak in M1 (M4 changes the source).
3. Atomics/lock-free transport: accesses from a second thread (reader
   loop) while processing does not block or alter output; bit-exact audio
   with and without meter reads.

**`tryhard.chain`** (`tests/dsp/chain_test.cpp`, tag `[chain]`):

1. Latency equals `L` at 44.1/48/96/192 kHz mono and stereo; impulse
   emerges at `p + L`; first `L` samples of a fresh chain are zero.
2. Full path ordering: Global Gain then Side Trim then limiter; e.g.
   +6 dB into −3 dBFS ceiling clamps/passes at −3 dBFS; stereo side trim
   before limiting (side boost causes the limiter to see more peak);
   final output after clamp never exceeds `(float)C_lim`.
3. Default snapshot (`global 0`, `side 0`, `ceiling 0`, `release 100`,
   `character 2` (Smooth), `link 100`, `Peak`, mono/stereo): input below
   0 dBFS emerges bit-exact delayed by `L`; input above 0 dBFS limited.
4. Oversized block: `Chain::process` with `numSamples > maxBlockSamples`
   produces bit-identical output to splitting at `maxBlockSamples`
   (scratch allocated in prepare, no reallocation).
5. State reset: `reset(snapshot)` snaps smoother targets, clears input and
   reduction rings/envelopes and meter state; subsequent processing
   matches a fresh chain.
6. Rapid change stress (every block changes global gain, side trim,
   ceiling, release across full ranges, link across full range and
   character across all four indices; mono and stereo; dense input):
   output finite, ceiling respected, deterministic on repeat.

**`tryhard.wiring`** (`tests/plugin/dsp_wiring_test.cpp`, tag `[wiring]`):

1. Latency: after `setBusesLayout` (mono/stereo) and `prepareToPlay` at
   44.1/48/96/192 kHz, `processor.getLatencySamples() ==
   max(1, lround(0.0015*fs))` for Peak and True Peak, `clip_enable`
   on/off and `ws_steepness` 0/100 (M1 intermediate formula: always `L`).
2. `processBlock` runs Global Gain, Side Trim and limiter: +6 dB scales a
   below-ceiling sine by 2 within tolerance (latency-aligned); ceiling
   −3 dBFS holds on an over-ceiling signal; default settings pass a
   below-ceiling signal delayed by `L` bit-exact; True Peak selection
   produces output bit-identical to Peak (M1 interim); `clip_enable`
   toggles and `ws_steepness` changes leave audio bit-identical in M1 (no
   stage yet);
   `lim_character` reaches the limiter: same peak/DC input with Calm
   recovers more slowly just after the peak than Aggressive (release
   geometry visible in output).
3. Bus/layout: mono bus passes Side Trim inert (output identical to
   side_trim 0 within bit-exactness; parameter value retained) and
   `isMonoBus()` true; stereo applies Side Trim and `isMonoBus()` false;
   changing layout + re-prepare updates the flag and state; mono sum
   invariant holds on stereo output below ceiling.
4. State load and prepare snaps: running at default 0 dB, load a state
   with `global_gain = +6`, `side_trim = +3`, `lim_ceiling = -1`,
   `lim_character = Calm`: the first block after load applies the new
   gain immediately from sample 0 (no glide), delay lines cleared (first
   `L` samples zero), character target applied from the loaded state, and
   input batched across blocks is bit-identical to one fresh processor
   prepared with that state and fed the whole buffer (whole vs split
   chunk invariance at processor level).
5. Oversized host block: `processBlock` with more samples than prepared
   `samplesPerBlock` equals the same input fed in prepared-size blocks,
   bit-identical.
6. Meter accessors: `getGainReductionDb()`, `getOutputPeakBarDb()`,
   `getOutputPeakHoldDb()` reflect an over-ceiling block (GR > 0, peak
   at ceiling); `requestOutputHoldReset()` clears hold at next block;
   switching `lim_mode` clears hold; host bypass call
   (`processBlockBypassed`) leaves audio bit-exact and meter atomics
   unchanged; reading meters does not alter audio.
7. Repeated `processBlock` on a fresh prepared processor produces
   bit-identical output; `setStateInformation` (valid and rejected blobs)
   leaves DSP state reset only on accepted blobs.

**Updated M0 parameter/state assertions (`tests/plugin/plumbing_test.cpp`,
C4 RED):** the parameter table keeps ten IDs in TS §5 order: `ws_enable`
is removed (owner ruling: Steepness 0 % is exact identity; Clipper keeps
its checkbox) and `lim_character` is added after `lim_release`. Order:
`global_gain`, `side_trim`, `ws_steepness`, `clip_enable`, `lim_mode`,
`lim_ceiling`, `lim_release`, `lim_character`, `lim_link`, `zoom`. Name
`Character`, choices `Aggressive`, `Quick`, `Smooth`, `Calm`, default
index 2 (`Smooth`, raw 2.0), non-automatable; state version 1 round-trip
carries ten `PARAM` children including `lim_character` and no
`ws_enable`. All other M0 parameter/state assertions are updated for the
removed ID.

**Retired M0 scaffold assertion:** `tests/plugin/buses_bypass_test.cpp`
currently has `M0 pass-through: processBlock leaves samples untouched`.
M1 replaces it (removed in the C6 RED commit) because `processBlock` now
delays and limits; the replacement is `tryhard.wiring` above. All M0
identity/parameters/state/buses/host-bypass assertions stay unchanged
apart from the parameter/state update above.

**Conscious coverage gaps:** allocation-free `processBlock`/`process` is
by construction (all vectors sized in `prepare`; no container growth in
the hot path) and exercised under ASan/UBSan/LSan stress tests rather
than with a global `operator new` hook; host latency display and DAW
playback alignment are owner Tier-2 checks; editor rendering is M5.
Meter detector internals are tested; UI drawing/scale clamping is M5.

## Commit breakdown

| # | Commit | Contents | Checkpoint |
|---|---|---|---|
| C1 | `docs: TryHard M1 implementation plan` | this file only (docs-only) | owner approves before any source edit |
| C1b | `docs: TryHard M1 limiter attack and Character amendment` | `doc/ai/decisions.md` owner rulings; `TryHard_FR.md` FR-11/18/21/24 + summary; `TryHard_TS-v0.1.md` §3.6/§3.7/§5/§6/§7/§8/§9/§10; this plan (docs-only) | snapshot hygiene scan over FR diff (no history markers); no source touched |
| C1b2 | `docs: TryHard Clipper ceiling above 0 dBFS ruling` | `doc/ai/decisions.md` ruling row; FR-17/FR-25/§11; TS §3.4/§3.5/§9/§10.3; final-clamp note in this plan (docs-only) | snapshot scan clean; no source touched |
| C1c | `docs: TryHard Waveshaper toggle removal amendment` | `doc/ai/decisions.md` ruling row; `TryHard_FR.md` §1, FR-9/10/11/15/20/21/23/31, summary table; `TryHard_TS-v0.1.md` header, §3.1/3.3/3.4/3.5/3.7/3.8/§5/§6.3/§7/§8/§9/§10; this plan v1.2 (docs-only) | snapshot scan clean; no source touched |
| C2 | `tryhard: RED — M1 smoother and gain-stage tests, compiling stubs` | `tests/dsp/smoother_test.cpp`, `gain_stage_test.cpp`; stubs `src/dsp/constants.h`, `smoother.h`, `gain_stage.{h,cpp}`; CMake test source/ctest entries `tryhard.smoother`, `tryhard.gain`; SPDX headers | build succeeds; `tryhard.smoother` and `tryhard.gain` fail as expected (failing summary quoted in commit message); existing tests stay green |
| C3 | `tryhard: GREEN — 20 ms smoothers, Global Gain and Side Trim` | real `smoother.h`, `gain_stage.{h,cpp}`; CMake adds `gain_stage.cpp` to targets | same tests pass; `scripts/check-all.sh --plugin tryhard` ALL GREEN both presets; ctest entries `tryhard.smoother`, `tryhard.gain` pass |
| C4 | `tryhard: RED — M1 Peak limiter tests and parameter table update, compiling stub` | `tests/dsp/limiter_test.cpp`; stub `src/dsp/limiter.{h,cpp}`; `tests/plugin/plumbing_test.cpp` updated to ten parameters (`ws_enable` removed, `lim_character` added); CMake ctest `tryhard.limiter` and stub source in `tryhard_tests`; SPDX headers | build succeeds; `tryhard.limiter`, `tryhard.parameters`, `tryhard.state` fail as expected (summary quoted); other tests green |
| C5 | `tryhard: GREEN — Peak limiter with preview attack, Character release, link and ceiling` | real `limiter.{h,cpp}`; `src/plugin/parameters.cpp` removes `ws_enable` and adds `lim_character`; CMake source in targets | `tryhard.limiter`, `tryhard.parameters`, `tryhard.state` pass; lane green both presets |
| C6 | `tryhard: RED — M1 chain, meter and processor wiring tests, compiling stubs` | `tests/dsp/chain_test.cpp`, `meters_test.cpp`, `tests/plugin/dsp_wiring_test.cpp`; stubs `chain.{h,cpp}`, `meters.{h,cpp}`; processor accessor stubs (`isMonoBus`, meter getters/reset); remove obsolete M0 pass-through case; CMake sources/ctest `tryhard.chain`, `tryhard.meters`, `tryhard.wiring`; SPDX headers | build succeeds; `tryhard.chain`, `tryhard.meters`, `tryhard.wiring` fail as expected (summary quoted); M0 tests still green |
| C7 | `tryhard: GREEN — chain, meter detectors, processor DSP wiring, latency` | real `chain.{h,cpp}`, `meters.{h,cpp}`, `TryHardProcessor.{h,cpp}` wiring (`prepareToPlay`, `processBlock`, latency, snapshot/reset incl. `lim_character`, atomics); CMake sources in `TryHard` and `tryhard_tests` | `scripts/check-all.sh --plugin tryhard` ALL GREEN (macos + macos-sanitize); all `tryhard.*` ctest entries pass including old M0 ones |
| C8 | `docs: TryHard M1 docs — code tour and ledger map` | `doc/human/code-tour.md` file map/entry-point chain for the DSP chain; `doc/ai/README.md` adds `m1-plan.md`; snapshot hygiene scan over human-doc diff | `scripts/check-version.sh tryhard` OK (untagged, changelog none); `scripts/check-all.sh --plugin tryhard` still ALL GREEN; diff scanned for history markers |

Source-file count exceeds the 5–7 reference warning by the milestone's
nature (TS §1 directory shape introduces constants/smoother/gain/limiter/
meters/chain plus processor and CMake); each commit stays atomic.

## Checkpoints / commands

- Plan approval (owner): before C2; C1 lands as docs-only on
  `tryhard-m1` from `main@6ad9906`.
- RED checkpoints (C2, C4, C6): `./scripts/check-all.sh --plugin tryhard`
  — configure/build OK, the expected new test entries fail (quote only
  the failing summary lines, never the full log; logs at
  `build/<preset>/logs/`).
- GREEN checkpoints (C3, C5, C7): `./scripts/check-all.sh --plugin
  tryhard` — `check-all: ALL GREEN` on `macos` and `macos-sanitize`
  (summary line quoted).
- Targeted DSP loop: `ctest --test-dir build/macos -R
  '^tryhard\.(smoother|gain|limiter|chain|meters|wiring)$'
  --output-on-failure` and the sanitizer preset
  `build/macos-sanitize` (same regex).
- Version gate: `./scripts/check-version.sh tryhard` reports OK
  (`cmake 0.1.0`, `changelog none`, untagged).
- First multiarch checkpoint (milestone exit): `scripts/docker-check.sh`
  (Linux arm64) and `scripts/docker-check.sh --x64` (Linux x64 via
  Rosetta) both report ALL GREEN; logs at `build/docker-arm64/logs/` and
  `build/docker-x64/logs/`. The first `--x64` provisioning can take
  a long time under emulation.
- Owner manual host checkpoint (milestone exit, proposed; AGENTS.md
  rule 17 — both platforms):
  - **macOS Reaper** (auto-installed bundles, CLAP): Global Gain +6 dB
    into Ceiling −1 dBFS: output peaks stay at or below −1 dBFS, host
    delay compensation aligns the output, mono track Side Trim has no
    effect and the parameter is retained.
  - **Bare-metal Asahi** (stage arm64 artifacts at HEAD:
    `scripts/stage-linux-artifacts.sh --plugin tryhard`; load on the
    Asahi box in Reaper/Ardour): same checks on Linux arm64, plus the
    editor stamp matches HEAD (`TryHard v0.1.0 / <sha>`).

PR/merge and tag decisions are owner-only after checkpoints go green.
