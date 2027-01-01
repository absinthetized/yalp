# TryHard — Technical Specification

> **Audience: AI/owner process material.** Technical spec + decision log +
> milestone roadmap. Humans: start at the docs map.
>
> Version: v0.1 — 2026-12-27; amended 2026-12-28 (Clipper milestone,
> untagged development, multiarch timing; limiter linear-dB preview
> attack ramps and release Character selector; Clipper ceiling moved
> above 0 dBFS with exact level and ringing guard deferred to M3;
> Waveshaper enable switch removed, Steepness 0 % is exact identity,
> Clipper keeps its checkbox).
> Source of truth: [../human/TryHard_FR.md](../human/TryHard_FR.md) (the
> contract). Owner rulings live in [doc/ai/decisions.md](../../../../doc/ai/decisions.md);
> this document holds the implementation decisions that resolve FR §11.
> Convention: section numbers are cited by the decision register and future
> milestone plans.

---

## 1. Language, framework, build, plugin layout

| Item | Decision | Notes |
|---|---|---|
| Language | **C++20**, C++17-compatible features only | Same rule as MakeGain: JUCE 9 still declares `cxx_std_17` on its targets; no C++20-only construct without a comment. |
| Framework | **JUCE 9** (repo pin, `cmake/deps-pins.cmake`, currently `9.0.5`) | VST3 + CLAP + AU from one codebase; same as MakeGain. |
| Build | **CMake ≥ 3.24 + Ninja**, repo presets `macos`, `linux-arm64`, `linux-x64` (+ `KIT_SANITIZERS`) | One configure tree; `plugins/tryhard/CMakeLists.txt` adds `TryHard`, `tryhard_dev`, test targets. |
| UI toolkit | JUCE component system, software-drawn, no OpenGL | De-risks Asahi/Mesa; matches MakeGain. |
| Toolkit reuse | JUCE `LookAndFeel`/components and JUCE `AudioProcessorValueTreeState`; **no JUCE in `src/dsp/`** | DSP is plain C++20, Catch2-testable without JUCE. `juce_dsp` is not needed for the kernels; the 4× FIR is implemented in-repo (§3.5). |
| Shared kit | No new `libs/dsp` unit in v1.0; TryHard DSP stays plugin-local | MakeGain's K-weighting/loudness units are unrelated. Extract shared units only when a second consumer exists. |

Plugin target identity (M0; from `doc/ai/decisions.md` 2026-12-26):

| Field | Value |
|---|---|
| `PRODUCT_NAME` | `TryHard` |
| `COMPANY_NAME` | `yalp authors` |
| `BUNDLE_ID` | `org.yalp.tryhard` |
| `PLUGIN_MANUFACTURER_CODE` | `Yalp` |
| `PLUGIN_CODE` | `TryH` |
| CLAP extension | `CLAP_ID "org.yalp.tryhard"`, `CLAP_FEATURES audio-effect` |
| Formats | `VST3 AU` in `juce_add_plugin`; CLAP via `clap_juce_extensions_plugin`; `IS_SYNTH FALSE`, no MIDI, no standalone |
| Version truth | `project(TryHard VERSION x.y.z)` in `plugins/tryhard/CMakeLists.txt`; development marker only until the release milestone (§8 — no tag and no CHANGELOG.md before it) |
| Build stamp | `TRYHARD_BUILD_SHA` compiled in from git short sha (`unknown` outside a checkout; `+dirty` only for tracked-file modifications), same pattern as MakeGain |

Directory shape:

```
plugins/tryhard/
├── CMakeLists.txt
├── src/
│   ├── dsp/                 # JUCE-free; pure C++20
│   │   ├── constants.h      # curve/guard/meter constants, all in one place
│   │   ├── smoother.h       # one-pole per-sample parameter smoothers
│   │   ├── gain_stage.{h,cpp}      # Global Gain + Side Trim
│   │   ├── waveshaper.{h,cpp}      # FR-15/16 curve
│   │   ├── clipper.{h,cpp}         # FR-17 curve + clip detectors
│   │   ├── oversampler.{h,cpp}     # 4x polyphase FIR up/down
│   │   ├── limiter.{h,cpp}         # FR-18/19 gain computer + lookahead
│   │   ├── meters.{h,cpp}          # GR, output peak/hold, over-0 lamp
│   │   └── chain.{h,cpp}           # fixed chain, topology routing, fades
│   ├── plugin/
│   │   ├── TryHardProcessor.{h,cpp}
│   │   ├── parameters.{h,cpp}      # APVTS layout, single ID table
│   │   └── state.{h,cpp}           # state version 1 codec
│   └── ui/
│       ├── TryHardEditor.{h,cpp}   # shell + zoom + 30 Hz poll
│       ├── MainPanel.{h,cpp}       # 780x340 logical panel, child transform
│       └── PanelLookAndFeel.{h,cpp}# scoped skins per control nature
├── tests/
│   ├── dsp/                 # Catch2, JUCE-free: all kernels, chain, meters
│   └── plugin/              # optional JUCE-linked APVTS round-trip tests
└── doc/
    ├── human/               # TryHard_FR.md, usage/install/build/code-tour, waveshaper.md
    └── ai/                  # this TS, milestone plans, release-table.md
```

- CMake target: `TryHard`, `tryhard_dev` depends on `TryHard`, `TryHard_VST3`,
  `TryHard_CLAP`, `TryHard_AU`, `tryhard_tests`. Tests are namespaced
  `tryhard.*` so `ctest -R '^tryhard\.'` and
  `scripts/check-all.sh --plugin tryhard` select the plugin.
- All source files carry SPDX AGPLv3 headers from M0.
- Root orchestrator adds `add_subdirectory(plugins/tryhard)`.

## 2. Licensing and third-party audit (FR §11 item 1)

**TryHard is AGPLv3**, same as the repository (`LICENSE`). Runtime
dependencies stay at the same three as MakeGain:

| Dependency | Version policy | Why | Licence |
|---|---|---|---|
| JUCE | repo pin (currently 9.0.5) | framework / plugin formats / UI | AGPLv3 or GPLv3 (or commercial) |
| clap-juce-extensions | pinned commit | CLAP target | MIT |
| Catch2 | pinned tag, fetched on demand | DSP unit tests | BSL-1.0 |

No resampler, DSP or metering library is added. The FIR resampler is
written in-repo (§3.5), so the SBOM does not grow.

### 2.1 Candidate audit

| Candidate | Licence | What was inspected | Decision |
|---|---|---|---|
| LSP Plugins / `lsp-plugins-clipper` (`~/Documents/lsp-plugins-clipper`) | LGPL-3.0-or-later | `modules/lsp-dsp-units/src/main/misc/sigmoid.cpp`, `src/main/plug/clipper.cpp`, `modules/lsp-dsp-units/src/main/dynamics/Limiter.cpp`, limiter/oversampler/true-peak units | **Eligible for reuse.** LGPL-3.0-or-later is AGPLv3-compatible; code may be reused with the provenance row, copyright/licence header and LGPL-3.0 text kept (FR §11). Study of the LSP limiter plugin front-end is still wanted (clone `lsp-plugins` or use the `dspu::Limiter` unit already in the clipper clone). Any imported fragment is recorded in the provenance table (§2.4); formulas currently written in §3.3–§3.6 are original. |
| Airwindows (`airwindows/airwindows`) | **MIT** (verified: repo `LICENSE`, Copyright 2018 Chris Johnson) | licence verified from upstream; source not cloned locally (`~/Documents/Airwindows` holds DAW data only) | **Eligible for reuse and worth studying.** MIT is AGPLv3-compatible with attribution (keep copyright notice + MIT text). Relevant clipping/limiting kernels to inspect: `ClipOnly2/3`, `ClipSoftly`, `FinalClip`, `OneCornerClip`, `ADClip7/8/9`, `PurestSaturation`, `Density`, `Drive`. Any imported fragment is recorded in §2.4. |
| JUCE `dsp` / `juce::dsp::Oversampling` | AGPLv3 route | considered | Not used; the 4× path needs explicit integer latency and guard/clamp control, so the FIR is in-repo. |

### 2.2 LSP Clipper link finding (FR §11 item 5)

LSP Clipper's `slink` link control affects its **sidechain/ODP detector**,
not the stereo audio clip curve; the clip kernel itself is per-channel.
TryHard's Clipper is per-channel independent as FR-17 states; **no clipper
channel link is added**. TryHard's Limiter Link (FR-19) is its own
implementation (§3.6), not copied from LSP.

### 2.3 Provenance rule going forward

The plugin is AGPLv3 and **reuse-first** (FR §11, AGENTS.md rule 16): a
well-tested third-party fragment may enter the codebase whenever its
licence is AGPLv3-compatible and it carries mandatory attribution — a
provenance row (project, version/commit, files, licence, copyright
holder), the licence header and attribution in the source, and the
required licence text kept in the repository. Licence compatibility is
the only gate; there is no blanket ban on third-party DSP and no
"reference-only" policy. An incompatible licence (non-commercial,
GPLv2-only, etc.) excludes the code even with attribution; the TS then
chooses another source, an independent implementation, or flags the
conflict for an owner ruling. The earlier "reference-only" wording in
this TS and in the 2026-12-26 decision row was a misreading of FR §11 and
is superseded in `doc/ai/decisions.md`.

### 2.4 Provenance table (third-party code actually imported)

Empty at v0.1: no third-party DSP source is imported into TryHard yet.
Every future import adds a row here before the code lands:

| Source | Version/commit | Files | Licence | Copyright holder | Local copy |
|---|---|---|---|---|---|

### 2.5 Study findings and reuse decision (2026-12-27)

Source study performed on local clones; **no third-party code is reused
verbatim in v0.1** (the §2.4 table stays empty). Both projects are cited
as inspiration/reference in the repository `README.md`.

- **LSP limiter** — `lsp-plugins/lsp-plugins-limiter` @ `74fee388`
  (Release 1.0.39, 2026-12-20; `src/main/plug/limiter.cpp`,
  `src/main/meta/limiter.cpp`, `include/private/meta/limiter.h`,
  `include/private/plugins/limiter.h`) and the `dspu::Limiter` unit in
  the existing `lsp-plugins-clipper` clone
  (`modules/lsp-dsp-units/src/main/dynamics/Limiter.cpp`); all
  LGPL-3.0-or-later (© Linux Studio Plugins / Vladimir Sadovnikov).
  Findings: a gain-buffer patch engine — iteratively scans for peaks
  above threshold and stamps shaped gain dips (Hermite cubic,
  exponential or linear × thin/wide/tail/duck), lookahead 0.1–20 ms
  default 5 ms, attack/release 0.25–20 ms, automatic level regulation
  (ALR), knee ±12 dB, oversampling none or Lanczos 2–8× (16/24-bit)
  with a sample-rate-dependent True Peak factor (8× below 22.05 kHz down
  to none at ≥176.4 kHz), stereo link blended in linear gain (at 100 %
  both channels take the lower linear gain = greater reduction).
  Confirms our link semantics; architecture is different from our
  preview-envelope limiter and depends on LSP's own DSP/math stack,
  so not a drop-in. Decision: keep our own limiter (§3.6); retain fixed
  4× / 64-sample latency rather than LSP's rate-aware factor; no code
  imported.
- **Airwindows** — `airwindows/airwindows` @ `2b01569f` (2026-12-19),
  MIT (© 2018 Chris Johnson; `LICENSE` verified). Inspected
  `plugins/LinuxVST/src/{ClipOnly,ClipOnly2,ClipOnly3,ClipSoftly,FinalClip,ADClip8,ADClip9,OneCornerClip,PurestSaturation,PurestWarm,Density3,Drive}/*Proc.cpp`.
  Findings: the ClipOnly family is a stateful "chase" clipper, not
  memoryless (ClipOnly2 uses the Dottie number 0.7390851332… as hardness,
  softness 1 − hardness, refclip 0.9549925859; the in-code comment says
  "−0.2 dB" but its linear value is ≈ −0.400 dBFS); ClipOnly3 adds
  noise-randomised thresholds, spacing average and a slew-dependent
  post-clip ceiling; FinalClip uses the golden ratio; ClipSoftly is a
  global sine clipper `sin(clamp(x, ±π/2))·0.9549925859` with a
  `softSpeed` blend; PurestSaturation is an odd dyadic-coefficient
  polynomial clamped at ±2.0326104469; OneCornerClip/PurestWarm are
  asymmetric half-wave shapers; Density3/Drive add colour. None are
  memoryless with a strict deterministic ceiling, so none fit FR-15/17
  directly. Prior-art note: our local sine-knee Clipper is a refinement
  of classic global sine clipping (ClipSoftly). Decision: no code
  imported; kept only as reference/inspiration and credits.
- **Reuse rule for future sessions:** if a later milestone wants to
  adopt a fragment from either project, it first adds a §2.4 provenance
  row (project, version/commit, files, licence, copyright holder), the
  copyright/licence header at the source, and the licence text in the
  repository; licence compatibility is satisfied for both (LGPL-3.0-or-later
  and MIT are AGPLv3-compatible).

## 3. DSP specification

Maps to FR-9..FR-19 and FR-22; quality FR-1, FR-2, FR-4.

### 3.1 Chain, sample rates, channels, bypass

Fixed signal flow (no reorder, no other stages):

```
Global Gain -> Side Trim (M/S) -> Waveshaper (Steepness, 0% = identity) -> [Clipper] -> Limiter
```

- **Sample rates:** algorithms are sample-rate algebraic; `prepareToPlay`
  derives every coefficient/delay from the host `sampleRate` and resets
  all state. Matrix tested at 44.1, 48, 96 and 192 kHz; no fixed-rate
  assumption.
- **Channel layouts:** one main input bus and one main output bus; mono or
  stereo, input count == output count. `isBusesLayoutSupported` accepts
  mono→mono and stereo→stereo only; all other layouts rejected. No aux,
  sidechain or MIDI buses. Layout is read every block; a layout change
  updates an atomic `isMonoBus` flag for the UI and switches the Side Trim
  matrix off/on. Mono is a single-channel path; stereo runs per-channel
  stages with M/S Side Trim.
- **Processing contract:** `processBlock` is allocation-free and lock-free.
  All buffers (delay lines, 4× scratch, meter rings) are allocated in
  `prepareToPlay`; blocks larger than prepared `samplesPerBlock` are split
  into sub-blocks, never reallocated. State is reset deterministically in
  `prepareToPlay` (no random, no wall-clock, no unordered iteration).
- **Host bypass (FR-10):** `processBlockBypassed` copies input to output
  bit-exact and runs no stage, no limiter, no resampler, no final clamp
  and no meter update. Host bypass is the only full bypass.
- **Stage identity (FR-20):** a disabled Clipper returns its own input
  sample bit-exact (truth-table branch, no multiply by a smoothed gain);
  Clipper enable/disable transitions are click-free (§3.7). The Waveshaper
  is always in the path and has no enable switch: at `s == 0` its kernel
  returns the input bit-exact (identity branch, §3.3); Steepness reaches
  identity through its 20 ms smoother and snaps to exact 0.

### 3.2 Global Gain and Side Trim (FR-12, FR-13, FR-14, FR-28)

**Global Gain** (always active):

```
g_dB = global_gain parameter in [-24, +24]       // default 0
g    = 10^(g_dB/20)                              // smoothed, 20 ms one-pole
y    = x * g
```

At 0 dB after smoothing snap, `g == 1.0` exactly; the multiply is exact
for finite float samples. Smoothing tau = 20 ms per sample at base rate,
target read from the atomic parameter; a parameter change never steps.

**Side Trim** (stereo only; inert on mono):

```
k_dB = side_trim parameter in [-3, +3]           // default 0
k    = 10^(k_dB/20)                              // smoothed, 20 ms one-pole

L' = (L+R)/2 + k*(L-R)/2
R' = (L+R)/2 - k*(L-R)/2
```

- Equivalently `M=(L+R)/2`, `S=(L-R)/2`, `S'=k*S`, `L'=M+S'`, `R'=M-S'`.
  Mono sum is unchanged: `L'+R' = 2M = L+R`. No mid gain, no polarity
  inversion. At `k == 1.0` exactly (after snap) the stage returns L, R
  bit-exact (skip the matrix arithmetic).
- Implementation uses double arithmetic for the matrix and casts back to
  float deterministically.
- **Mono bus:** the matrix is not applied; the single channel passes
  bit-exact. The stored parameter still updates (`Side Trim` is
  automatable) and the smoother keeps tracking its target. The UI greys
  the rotary to alpha 0.35 and blocks clicks while `isMonoBus` is true;
  when a stereo bus returns, the current value is live immediately.
- **Stereo bus:** live regardless of content, including L == R; no
  no-side detector exists.

### 3.3 Waveshaper (FR-15, FR-16)

One fixed S-shaped family parameterised only by Steepness. Owner-approved
curve (decision register 2026-12-27). **Provenance:** the exact family is
original to this TS — it is not copied from LSP Plugins, Airwindows, or a
named published curve. It is built from standard, textbook pieces: the
quartic bump window `u²(1-u)²` (smoothstep-type interpolation basis) and
the exponential soft-knee saturation
`1 + (A-1)(1 - exp(-(u-1)/(A-1)))`, the same exponential-knee form used
in gain-computer literature (D. Giannoulis, M. Massberg, J. D. Reiss,
"Digital Dynamic Range Compressor Design — A Tutorial and Analysis",
J. Audio Eng. Soc. 60(6), 2012; U. Zölzer (ed.), *DAFX: Digital Audio
Effects*, 2nd ed., Wiley, 2011, waveshaping/saturation chapters). The
`expm1` stable forms follow the C standard library design and standard
one-pole smoothing (J. O. Smith III, CCRMA online books). The curve was
designed backwards from the FR-15/16 constraints: odd symmetry, identity
at 0 %, quiet lift, +0 dBFS at +0 dBFS, +3 dBFS asymptote at 100 %,
monotone and C1. No citation is claimed for the family as a whole; the
derivation is this document.

**References (building blocks; carried into the human doc at M2):**

1. D. Giannoulis, M. Massberg, J. D. Reiss, "Digital Dynamic Range
   Compressor Design — A Tutorial and Analysis," *Journal of the Audio
   Engineering Society*, vol. 60, no. 6, pp. 399–408, 2012. (Exponential
   soft-knee / gain-computer curves.)
2. U. Zölzer (ed.), *DAFX: Digital Audio Effects*, 2nd ed., Wiley, 2011,
   ISBN 978-0-470-66599-2. (Waveshaping and saturation nonlinearities.)
3. J. O. Smith III, *Introduction to Digital Filters with Audio
   Applications* and *Physical Audio Signal Processing*, CCRMA online
   books, <https://ccrma.stanford.edu/~jos/>. (One-pole smoothing and
   stable filter forms.)
4. ISO/IEC 9899 (C standard library, `expm1`), for the cancellation-free
   `expm1` evaluation used above.

Constants:

```
C = 10^(3/20) = 1.4125375446...        // +3 dBFS asymptote at 100 %
q = 1 - 1/C   = 0.2920542156...
b = 3                                   // bump depth
lnq = ln(q)   = -1.2308158240...        // precomputed double
```

Evaluation for input sample `x` (double), steepness `s` in `[0, 1]`
(`s = Steepness[%] / 100`):

```
if (s < 1e-6) return x;                // exact identity, includes s == 0

A = 1.0 / (-expm1(s * lnq));           // = 1/(1 - q^s), finite for s >= 1e-6
u = |x|;

if (u <= 1.0)
    g = u + s * b * u*u * (1-u)*(1-u);
else
    g = 1.0 + (A - 1.0) * (-expm1(-(u - 1.0) / (A - 1.0)));

return sign(x) * g;                    // x == 0 returns 0 exactly
```

Properties proved/checked by tests (§7):

- **Odd symmetry:** `f_s(-x) = -f_s(x)`; `f(0) = 0`; no DC bias.
- **Endpoints:** `f_s(0) = 0`, `f_s(±1) = ±1` for every `s` (branch
  identity at `|x| == 1`: `1 + 3s·1·0 = 1`). `s == 0` is the exact linear
  identity `f_0(x) = x`.
- **Monotonicity:** on `[0,1]`,
  `g'(u) = 1 + 6s·u(1-u)(1-2u)`. For `s ∈ [0,1]` the minimum is at
  `s=1`, `u=(3+√3)/6`, giving `g'(u) ≥ 1 - 1/√3 ≈ 0.4226 > 0`. For
  `u > 1`, `g'(u) = exp(-(u-1)/(A-1)) ∈ (0, 1]`. No folds, no
  non-monotone region, no negative slope.
- **Continuity at the join `u=1`:** left value `1`, right value `1`;
  left slope `1 + 6s·1·0·(-1) = 1`, right slope `exp(0) = 1`. C1
  continuous; the second derivative has a finite step (curvature change,
  not a corner or cliff). The origin join is linear/C1 as well (`g(0)=0`,
  `g'(0)=1`).
- **Lift and asymptote:** for `s > 0`, on `(0,1)` `g_s(u) > u`; at
  `s=1`: ≈ +0.25 dB at −40 dBFS, ≈ +3.0 dB around −12 dBFS, ≈ +2.8 dB
  around −6 dBFS. On `u > 1`, `g_s(u) > 1` and rises monotonically toward
  `A(s)`; `A(1) = C` (+3 dBFS), `A(s) > C` for `s < 1`, and
  `A(s) → ∞` as `s → 0+`. The signal at +0 dBFS stays +0 dBFS; headroom
  above 0 survives and is compressed toward the asymptote, never folded
  back to 0 dBFS.
- **Continuity in Steepness / numerical stability:** as `s → 0+`, `A ≈
  1/(-s·lnq) → ∞` and `g_s(x) → x` everywhere (bounded difference on
  compact ranges); the `s < 1e-6` branch avoids evaluating the
  mathematically infinite `A(0)`. Both exponentials use `expm1`, so
  `1 - q^s` and `1 - exp(-z)` are evaluated without catastrophic
  cancellation for small arguments. All test ranges (including ±24 and
  +27 dBFS inputs and dense `s` grids) produce finite outputs, no NaN/Inf.
  - **Where over/underflow could occur:** both `expm1` arguments are
    bounded — `s·lnq ∈ [-1.2308, 0]` for `s ∈ [0,1]`, and
    `-(u-1)/(A-1)` is at most ≈ 52 at `s = 1`, `u = +27 dBFS`
    (`A-1 = 0.4125`), where `expm1` saturates cleanly to `-1`. `A`
    itself only overflows in double once `s` is near `1e-308`
    (denormal), far below any usable Steepness; `A` at `s = 1e-6` is
    ≈ 8.1e5, harmless. There is no over/underflow risk anywhere in the
    audio range; the branch is a shortcut and an exactness guard, not an
    overflow fix.
  - **Why `1e-6` is a solid threshold:** for `0 < u ≤ 1` the deviation
    from identity is `s·b·u²(1-u)² ≤ 3s/16`; at `s = 1e-6` that is
    ≤ 1.875e-7 (≈ 3 float32 ulps at 0.5, about −134 dBFS absolute), and
    for `u > 1` the deviation is even smaller until `u` approaches the
    far-off asymptote `A`. The smallest nonzero parameter step is
    0.1 % (`s = 1e-3`), three decades above the threshold. Returning `x`
    below `1e-6` is therefore indistinguishable from evaluating the
    formula, and the switching point is smooth/below float resolution
    (no click). If bit-exact float identity were wanted further down, the
    threshold could be `1e-7` (≤ 0.3 ulp at 0.5); no numerical reason
    forces a change.
  - **Low-level aliasing:** the curve is odd and smooth, so its lowest
    nonlinear term is `O(s·u²)`; at −40 dBFS (`u = 0.01`) the product
    level is around −80 dBFS before the 0.25 dB lift, and the shared 4×
    path's 257-tap FIR (≈ 85 dB stopband) removes imaging. Quiet signals
    are lifted by ≤ 0.25 dB, not gated; there is no DC term (odd
    symmetry) and the M4 alias-floor measurement records the residual
    (see §7).
- **Parameter mapping:** Steepness 0…100 % with 0.1 % parameter step;
  smoothed 20 ms one-pole in `s`. There is no separate stage enable: at
  `s == 0` (and below the `1e-6` guard) the kernel returns `x` bit-exact,
  which is the stage's off/identity state (FR-20). Steepness follows host
  automation at all times; the smoother snaps to exact `0` when within
  its snap epsilon, so identity is bit-exact after settling.
- **Reset/routing:** memoryless, so no per-stage state to clear. At 4×
  processing the same formula is evaluated on the 4× samples (§3.5).
- **Cost:** one `expm1` always, plus one `expm1` when `|x| > 1`, per
  sample per channel, in double; no division-free loops or allocations.
- **Human doc:** `plugins/tryhard/doc/human/waveshaper.md` is an M2
  deliverable: explains the curve's audible shape (mid lift, quiet
  nearly untouched, above-0 headroom), the closed-form formula and its
  invariants for a human reader, and carries a "Sources and inspiration"
  section reproducing the reference list above (authors, publications,
  links) and stating that the curve family itself is original. This TS
  remains the normative source.

### 3.4 Clipper (FR-17, FR-25)

Fixed soft clipper; its only user control is its enable checkbox (FR-17,
default OFF; curve, ceiling and knee are fixed); per-channel independent;
memoryless; symmetric about zero. Owner ruling 2026-12-28 (supersedes the 2026-12-26
ceiling of −0.1 dBFS): the clipper ceiling is **fixed above 0 dBFS**,
independent of the Limiter Ceiling (does not track it). The exact
ceiling level, knee constants and guard margin are set in the M3
milestone plan with recorded measurements; this section fixes the
behavioural form. The 0.25 dB sine-knee width from the 2026-12-26 ruling
is retained until M3 confirms the constants.

Contract constants (symbolic; M3 fixes `C_clip_dB > 0`):

```
C_clip = 10^(C_clip_dB/20) > 1.0      // contract ceiling above 0 dBFS
T_clip = C_clip * 10^(-0.25/20)       // linear edge (-0.25 dB below ceiling)
K_clip = C_clip - T_clip
```

Transfer function for magnitude `u = |x|`, sign restored:

```
if (u <= T)
    y = x;                                             // untouched
else if (u < T + pi*K/2)
    y = sign(x) * (T + K * sin((u - T) / K));          // sine knee
else
    y = sign(x) * C;                                   // flat ceiling
```

- **Knee:** starts at `T` (0.25 dB below `C_clip`) and ends at input
  `T + πK/2` (about 0.14 dB above `C_clip` in dB terms), reaching
  amplitude `C_clip`. The output span of the knee is exactly 0.25 dB;
  input span is ~0.39 dB. Continuity: at `u=T`, value `T`, slope
  `cos(0)=1`; at the upper edge, value `T+K=C_clip`, slope `cos(π/2)=0`;
  outside slope 0. C1 continuous, monotone non-decreasing, never exceeds
  `C_clip` in exact arithmetic. Signals at or below `T` pass bit-exact.
- **Fixed, not tracking:** the ceiling is fixed above 0 dBFS and does not
  follow the Limiter Ceiling. Since Limiter Ceiling is 0…−3 dBFS, the
  clipper ceiling is always higher; the Limiter remains the final output
  ceiling and catches what remains at its lower ceiling (§3.5).
- **4× guard (owner ruling 2026-12-28, supersedes the 0.05 dB/−0.15 dBFS
  cap tied to the retired −0.1 dBFS ceiling):** the ringing guard is
  retained as an M3-tuned margin. FIR decimation can ring above a flat
  top; the Clipper's 4× processing uses an internal working ceiling
  slightly below the contract clipper ceiling:

  ```
  C_work = C_clip * 10^(-kClipGuardDb/20)
  T_work = C_work * 10^(-0.25/20)      // preserves the 0.25 dB knee shape
  K_work = C_work - T_work
  ```

  The same closed-form curve is evaluated with `C_work/T_work/K_work`
  inside the 4× path. Purpose of the guard: keep the post-decimation
  peak overshoot close to the nominal clipper ceiling so the base-rate
  limiter does not have to absorb extra ringing peaks (which would
  diminish the clipper's contribution); it does not remove the ringing
  waveform itself. The exact `kClipGuardDb` and any post-downsample
  handling at `C_clip` in the Peak clipper path are fixed in M3 with
  recorded measurements (adversarial flat-topped signals at
  44.1/48/96 kHz). The final plugin output ceiling is the Limiter's
  (§3.5); the clipper's ceiling guarantee at plugin output is met because
  the limiter ceiling is always lower. Tests verify the clipper contract
  ceiling after downsampling on every path.
- **No Waveshaper guard:** the Waveshaper has no ceiling (it deliberately
  maps above 0 dBFS toward its +3 dBFS asymptote), and inside the shared
  4× path there is no decimation between Waveshaper and Clipper. No
  guard is applied to the Waveshaper; a decimation guard belongs only at
  a decimation boundary whose output must respect a ceiling (§3.5).
  Guards are never stacked stage after stage: the final base-rate clamp
  is the single strict enforcement stage.
- **Metering signals for FR-25 readouts:** clip duty counts samples where
  the active clipper curve is nonlinear, i.e. `|x| > T_work` at the
  clipper processing rate; clip depth is `max(0, 20·log10(P_peak /
  C_work))` where `P_peak` is the incoming peak. Exact windows and
  ballistics are in §3.8. Both readouts are zero when the Clipper is OFF
  or untouched.
- **Stage bypass:** Clipper OFF returns its input bit-exact; no curve, no
  filter, no latency inside the stage.

### 3.5 Oversampling and True Peak (FR-4, FR-17, FR-18, FR-20, §11 item 7)

Owner ruling 2026-12-27: fixed 4×, no user control; one 4× path per mode,
never cascaded resamplers.

| Limiter mode | Nonlinear path active | Path | Latency (base samples) |
|---|---|---|---|
| Peak | neither | base-rate chain, **no resampler** (bit-exact path) | `L` |
| Peak | either/both | base → shared 4× up → WS (if Steepness > 0) → Clip (if on) → 4× down → base limiter → final clamp | `64 + L` |
| True Peak | neither | base → 4× up → bypass stages → 4× limiter → 4× down → final clamp | `64 + L` |
| True Peak | either/both | base → 4× up → WS (if active) → Clip (if on) → 4× limiter → 4× down → final clamp | `64 + L` |

- `activeNonlinear = shaperActive || clip_enable`, where `shaperActive =
  (ws_steepness > 0) || (smoothed s > 0)`: the shared 4× path is needed
  whenever the Waveshaper is not exact identity (including while its
  smoother glides back to 0) or the Clipper is on. With Clipper OFF and
  Steepness exactly 0 % the stage is exact identity and the Peak path has
  no resampler (bit-exact).
- `L = max(1, lround(0.0015 * sampleRate))` base samples: the **1.5 ms**
  lookahead (§3.6). In the 4× limiter the lookahead is `4*L` 4× samples
  (same 1.5 ms). (100 ms is the default Release time constant, not the
  lookahead; total reported latency is `L` or `64 + L` base samples.)
- `getLatencySamples()` returns `L` for the all-inactive Peak path
  (Steepness 0 %, Clipper OFF) and `64 + L` for every other path; the value is a pure function of
  sampleRate, limiter mode and `activeNonlinear` (FR-4). Changing
  topology updates a lock-free `desiredLatency` atomic; the processor's
  message-thread timer (30 Hz) calls `setLatencySamples()` (and host
  notification) when it changes. No host call/host notification runs on
  the audio thread.
- **Peak mode semantics:** limiter operates at base rate on base-rate
  samples; sample-peak ceiling is exact at the final output. If
  `activeNonlinear` is true, only the nonlinear section is oversampled
  (shared 4× path); the limiter stays base-rate.
- **True Peak semantics:** the entire chain from the nonlinear stages
  through the limiter runs at 4×; the limiter detector sees 4× samples
  (sample peak at 4× = BS.1770-style inter-sample estimate). After the
  limiter the signal is decimated and clamped at base rate.

#### 4× resampler

- **Fixed factor 4**, linear-phase polyphase FIR; same prototype shape
  for up and down; implemented in-repo in `oversampler.{h,cpp}` (double
  internal arithmetic, float I/O). No allocation after `prepareToPlay`.
- **Prototype:** 257-tap Kaiser-windowed sinc at the 4× rate, cutoff at
  base Nyquist (`0.5*fs` → normalized 0.125 cycles/4×-sample), Kaiser
  `beta = 8.5` (≈85 dB stopband attenuation, transition ~0.08*fs around
  Nyquist). Symmetric odd length ⇒ integer group delay **128 samples at
  4× = 32 base samples per pass**.
- **Gain normalization:** upsampler multiplies by 4 (each polyphase
  branch sums to unity DC gain); downsampler prototype sums to unity
  (prototype / 4). Round-trip DC gain is exactly 1.0 in tests.
- **Latency:** up + down = 64 base samples (128 + 128 at 4×), independent
  of mode and rate in base samples. No second resampler is ever
  cascaded.
- **Coefficients:** generated deterministically in `prepareToPlay`
  from the normalized formula/window (or a committed table); tests
  verify DC gain, linear-phase symmetry, stopband attenuation and image
  rejection. No arch-specific SIMD intrinsics.

#### Hard ceiling rule (all paths)

1. Guard margins sit only at decimation boundaries, never stage after
   stage. The Waveshaper carries no guard (no ceiling, and no decimation
   between Waveshaper and Clipper). The Clipper carries the M3-tuned
   working margin of §3.4 (`C_work`; exact `kClipGuardDb` fixed in M3).
   In True Peak mode the 4× limiter targets `C_lim_work =
   C_lim * 10^(-kLimiterGuardDb/20)` with provisional
   `kLimiterGuardDb = 0.10 dB`, same tuning rule as §3.4. This aims
   normal decimation ringing under the contract ceiling. There is no
   separate stricter guard stage after each stage; the always-on final
   base-rate clamp below is the one strict stage.
2. At the plugin output (base rate, after any downsampling and after the
   limiter), a memoryless **final clamp** enforces the contract limiter
   ceiling exactly per channel:

   ```
   C_final = C_lim
   y = clamp(y, -C_final, +C_final)
   ```

   The Clipper ceiling is fixed above 0 dBFS and Limiter Ceiling is
   0…−3 dBFS, so the Limiter ceiling is always the stricter final
   ceiling; the final clamp is `C_lim` in every path, with or without
   the Clipper. It only catches residual FIR ringing, rounding or
   smoothing residue; it is always active and cannot be disabled. Tests
   measure how often it is active; the M3/M4 evidence tunes the guard
   values within the recorded limits. In the Peak-mode Clipper path,
   whether a base-rate clamp at `C_clip` is also applied immediately
   after the clipper downsample (before the base-rate limiter) is settled
   with the guard in M3; the final output ceiling stays `C_lim`.
3. **True Peak guarantee:** after the 4× limiter and final downsample,
   tests verify the output's true peak with an independent 4×/8×
   reference estimator on adversarial inter-sample-peak signals (fs/4
   and 997 Hz sines with phase shifts, clipped bright waves, square-like
   flat tops) at 44.1/48/96 kHz. M4 exit requires true peak ≤ contract
   limiter ceiling for every case and records the guard constant used;
   if the provisional guard is insufficient, it is raised before exit and
   the value is updated in this TS/decision log. The final sample clamp
   is always part of the guarantee for sample peaks.
4. Guard margins make steady limited/clipped stage peaks sit up to the
   guard dB below their stage contract ceilings; the plugin output
   contract *never* allows exceeding the active Limiter ceiling. Guard
   values are the minimum that pass the M3/M4 ceilings tests.

### 3.6 Limiter (FR-18, FR-19, FR-26)

Always in the path; ceiling is threshold. No attack user control; Release
and Character are the only time controls.

#### Parameters and domain

- Ceiling `C_dB ∈ [-3, 0]` dBFS, default 0; `C_lim = 10^(C_dB/20)`.
  Ceiling is used immediately: the stored required reductions in the
  lookahead window are recomputed with the current `C_work` so the new
  ceiling holds at the emerging sample synchronously. Ceiling is not
  audio-smoothed; an abrupt ceiling drop can cause an immediate gain
  step, and the final clamp still enforces the ceiling.
- Release `R ∈ [10, 1000]` ms log, default 100 ms; `R_s = R / 1000`
  seconds. `R` is the **gain-reduction recovery time constant in dB**:
  after a peak leaves the lookahead window, the remaining reduction
  decays to 63.2 % of its starting dB value after `R` ms, for every
  Character. Release time is smoothed 20 ms (one-pole per sample on
  `R_s`, snapped on prepare/load).
- Character: four-position discrete release-geometry choice, default
  **Smooth**, non-automatable:

  | Choice | `p` | Curve character |
  |---|---|---|
  | Aggressive | 1.0 | classic exponential dB release; fastest initial return |
  | Quick | 1.25 | slightly slower onset, faster settle |
  | Smooth | 1.5 | gentle onset, decisive settle |
  | Calm | 2.0 | slowest onset, fastest settle after `R` |

  Release recovery from anchor reduction `D0` (dB) over `t` samples is
  `D_rel(t) = D0 * exp(-(t / (R_s * fr))^p)`; at `t = R_s * fr` the
  reduction is `D0 * e^-1` (63.2 % recovered in dB). Changing Character
  mid-release restarts the release segment from the current reduction
  (value continuous, no step). Changing Release mid-release keeps the
  anchor `D0` and elapsed count `t` and feeds only the smoothed `R_s[n]`
  into the formula (no re-anchor, no phase accumulation): raising
  Release can raise `D_rel` back toward `D0` while `R_s` glides.
  Accepted (Release is a setup control, not moved during playback);
  ceiling safety is unaffected because `D_ch[n] >= A_ch[n]` always.
- Link `ℓ ∈ [0, 1]` (0–100 %, default 100 %), smoothed 20 ms at the
  limiter processing rate.
- Processing rate `fr`: base rate in Peak mode; 4× base rate in True Peak
  mode. Lookahead `L_proc`: `L_base = L` in Peak; `L_proc = 4*L` in True
  Peak (same 1.5 ms).

#### Required reduction, lookahead and envelope

For each processing sample `n` per channel (mono: one channel), with
`C_work = C_lim` in Peak mode and `C_lim_work` (guard, §3.5) in True Peak:

```
R_ch[n] = max(0, 20 * log10(|x_ch[n]| / C_work))     // required reduction, dB
```

`R` is zero at or below the ceiling. A preallocated ring of `L_proc+1`
required reductions per channel holds `R_ch[n-m]` for `m = 0..L_proc`
(initialized zero). The audio is delayed by `L_proc` samples, so at
processing sample `n` the emerging sample is `x_ch[n - L_proc]` (zero
for `n < L_proc`) and the window `R_ch[n-m]` is known. Each sample
contributes a **linear-in-dB preview ramp** that starts at 0 dB when it
enters the window (`m = 0`) and reaches its required reduction at its
deadline (`m = L_proc`):

```
A_ch[n] = max over m = 0..L_proc of (m / L_proc) * R_ch[n - m]
```

Properties:

- The `m = L_proc` term gives `A_ch[n] >= R_ch[n - L_proc]`: the preview
  envelope already meets the emerging sample's required reduction, so
  the ceiling holds by construction without a gain step.
- The `m = 0` term has weight 0, so `A_ch[n] >= 0` and a new peak starts
  its ramp from 0 dB at window entry.
- Classic linear-in-dB attack over the lookahead: a required reduction
  `D` is reached exactly at the deadline, with slope `D / L_proc` dB per
  sample; no ease or C1/C2 shaping. Active ramps combine by `max`, so
  the envelope is continuous in value; slope corners where the dominant
  ramp switches are accepted.
- `A` is computed from the preallocated ring in `O(L_proc)` per sample
  per channel; no allocation in `processBlock` (no deque is needed).
- When the ceiling changes, the stored window reductions are recomputed
  from the stored input window with the new `C_work` before evaluating
  `A`, so the new ceiling takes effect at the emerging sample
  immediately.

The per-channel reduction envelope `D_ch[n]` (dB, `>= A_ch[n]`) combines
the preview with release. State: `releaseActive`, anchor `D0`, start
sample `n_start`, Character `p`:

```
if A_ch[n] >= D_ch[n - 1]:
    D_ch[n] = A_ch[n]                       // attack: follow preview ramp
    releaseActive = false
else:
    if !releaseActive:
        releaseActive = true
        D0 = D_ch[n - 1]
        n_start = n
    t = n - n_start
    D_rel = D0 * exp(-(t / (R_s * fr))^p)
    if A_ch[n] >= D_rel:
        D_ch[n] = A_ch[n]                   // preview caps; release ends
        releaseActive = false
    else:
        D_ch[n] = D_rel

if D_ch[n] < 1e-6:
    D_ch[n] = 0.0                           // exact unity snap
    releaseActive = false
```

Changing Character while a release segment is active restarts the
segment from the current reduction (`D0 = D_ch[n - 1]`, `n_start = n`,
new `p`), so the value is continuous. Initial state: delay lines
silent/zero, required-reduction rings zero, reduction history zero,
`D_ch[-1] = 0`, `releaseActive = false`. Per-channel gain is
`g_safe_ch = 10^(-D_ch[n] / 20)`. Since
`D_ch[n] >= A_ch[n] >= R_ch[n - L_proc]`,
`|x[n - L_proc] * g_safe_ch| <= C_work` in exact arithmetic; the output
multiply and final clamp keep the ceiling with rounding guard only.
While all samples in the window are below ceiling and no release is
active, `A = D = 0`, `g = 1.0` exactly, and the output is the delayed
sample multiplied by 1.0 (bit-exact pass-through in the Peak base path
apart from the reported lookahead latency). In True Peak mode the
signal traverses the linear 4× resampler; "unchanged below ceiling"
means no gain reduction (unity DC/passband transfer, fixed latency).

#### Channel link (FR-19)

For stereo, after the per-channel envelopes:

```
g_shared = min(g_safe_L, g_safe_R)            // worst-case linear gain
GR_own_ch  = 20*log10(g_safe_ch)              // <= 0 dB
GR_shared  = 20*log10(g_shared)               // <= GR_own_ch
GR_eff_ch  = GR_own_ch + ell * (GR_shared - GR_own_ch)
g_eff_ch   = 10^(GR_eff_ch / 20)
```

- `ℓ = 0`: per-channel independent gain reduction; `ℓ = 1`: both
  channels get the **same linear gain = `min(g_safe_L, g_safe_R)`** —
  i.e. the *larger* required attenuation / the deeper gain reduction
  (the more negative `GR`, equivalently `max` reduction, never the
  smaller one); intermediate values blend in dB, exactly as ruled.
- Safety: `GR_shared <= GR_own_ch` and `ℓ ∈ [0,1]` ⇒
  `GR_eff_ch <= GR_own_ch` ⇒ `g_eff_ch <= g_safe_ch`, so the ceiling
  holds for every link value and every channel.
- Mono: one channel, `g_eff = g_safe`; link has no effect.
- Meter source: worst-channel `GR_eff` (§3.8).

#### Output and True Peak

- Multiply the delayed input by `g_eff_ch` (double multiply, cast to
  float). In Peak mode the final clamp at `C_final` enforces the exact
  sample ceiling.
- In True Peak mode the same algorithm runs at 4× with `C_work` guard;
  after decimation the final base-rate clamp enforces sample ceiling and
  the M4 tests enforce dBTP ceiling per §3.5.

### 3.7 Stage transitions, bypass and latency changes (FR-1, FR-4, FR-10, FR-20)

Three topology cases:

1. **Host bypass** (§3.1): copy bit-exact, no processing.
2. **Clipper toggle without topology change** (True Peak mode: 4× path
   always present; Peak mode with `shaperActive` already true, so the
   shared nonlinear path is already active): 5 ms linear dry/wet crossfade
   inside the fixed path between the Clipper's exact input (bypass) and
   its processed output; after the fade the disabled Clipper executes the
   exact bypass branch, and the enabled Clipper is fully active. Checkbox
   state is immediate; the crossfade is an audio-transition state
   machine, not a delaying of the persisted parameter.
3. **Topology change** (Peak mode toggling `activeNonlinear` false→true
   or true→false — Clipper toggled while Steepness is 0 %, or Steepness
   leaving/returning to exact 0 % while Clipper is OFF; Limiter Mode
   Peak↔True Peak): output latency changes
   and/or limiter domain changes. The chain fades the output to zero over
   5 ms, swaps to the new topology, clears the new path's transient state
   (delay lines, required-reduction rings, envelopes to unity, oversampler history,
   meter window; parameter values/smoothers keep tracking), publishes the
   new `desiredLatency`, then fades in over 5 ms. A mode change also
   resets the output-peak hold (FR-27). If the target changes again
   mid-transition, the transition restarts toward the latest target; no
   hard switch or stale latency state occurs.
- **Clipper toggle vs FR-20:** after the 5 ms transition completes,
  Clipper OFF is the exact bypass branch; tests confirm bit-exact
  equality of Clipper output to its input when OFF. Waveshaper identity
  is the exact `s == 0` kernel branch (no crossfade; the 20 ms smoother
  takes Steepness there and snaps).
- **Limiter mode** is the modality pill; switching Peak↔True Peak always
  follows case 3.
- **Ceiling/Release/Character changes** while playing: ceiling takes
  effect immediately in the recomputed window reductions and `C_final`
  (an abrupt ceiling drop may step the gain; the clamp always enforces
  the ceiling); Release time is smoothed 20 ms; Character change restarts
  the release segment from the current reduction (value continuous).
- **Parameter smoothing** for automatable continuous controls (Global
  Gain, Side Trim, Steepness, Link): one-pole 20 ms per sample at the
  parameter's stage rate, initialized/snap-reset to the stored target on
  prepare/state load. Parameter reads are atomic; no locks.

### 3.8 Metering and lock-free telemetry (FR-25, FR-26, FR-27, FR-31)

All meter values are computed on the audio thread from the actual
processed signal (feed-forward; never alter audio), written to
`std::atomic` slots, and polled by the editor at **30 Hz**. No locks, no
allocations, no wall-clock reads in DSP (lamp/meter hold counters use
sample counts so offline and realtime renders agree). Meter state resets
deterministically in `prepareToPlay` and on topology changes as noted.

| Readout | Source / definition | Window and ballistics | Scale / display | Reset |
|---|---|---|---|---|
| **Clip duty** (Clipper) | Fraction of processing-rate frames/samples where the active curve is nonlinear: `|x| > T_work` at Clipper input, averaged over channels (mono: 1 channel; stereo: per frame max or summed fraction of channel-samples). Ring of window length `round(0.3 * fr)` frames; running count / (window * channels). | 300 ms rolling window; no latch; disabled/untouched resets to 0 and drains after activity stops. | Bar hanging downward from top, 0–100 % linear; `0 %` when untouched. | None (auto). |
| **Clip depth** (Clipper) | Incoming peak `P_max` over rolling 300 ms (monotonic deque of per-frame max `|x|` across channels) at Clipper input; `raw_db = max(0, 20*log10(P_max / C_work))`; smoothed in dB by one-pole `tau = 300 ms` at clipper rate; snap to 0 when `< 0.01 dB`. | 300 ms rolling max + 300 ms smoothing. Zero when curve untouched (below `T_work` or below ceiling); disabled resets to 0. | Numeric uncapped dB, one decimal, ASCII (e.g. `+12.3 dB` / `0.0 dB`); no bar. | None (auto). |
| **Limiter gain reduction** | Effective applied gain reduction: `GR = -20*log10(min_ch(g_eff_ch))` (worst channel, ≥ 0 dB; mono single channel). | Fast attack (instantaneous per processing block/sample); release one-pole `tau = 300 ms` in dB. | Bar hanging downward from top, scale 0 dB at top to −10 dB at bottom; numeric exact dB readout uncapped beyond −10 (one decimal). | None (auto). |
| **Output peak** | Peak mode: sample peak `max|y_ch|` of the final output after final clamp (dBFS). True Peak mode: true-peak estimate `max|y4|` from a dedicated 4× monitor interpolator (same §3.5 FIR class) on the final clamped base-rate output (dBTP). | Bar law: per-sample peak, instant attack to that sample's dB peak, one-pole release `tau = 300 ms` in dB toward it; block-size invariant. Numeric hold = maximum since last reset, updated audio-side with lock-free max; floor display at −60.0; reset request consumed at block boundary. | Bar grows upward, scale −24…0 dB linear in dB; numeric hold down to −60.0, unit label `dBFS` (Peak) / `dBTP` (True Peak). | Click numeric hold resets; limiter mode switch resets hold; plugin/state prepare resets. |
| **Pre-shaper over-0 lamp** | Sample peak immediately after Global Gain + Side Trim, on decoded L/R (mono single channel): trips on strictly `|x| > 1.0` (exactly 0 dBFS does not trip). Armed only while the Waveshaper is active (Steepness target or smoothed `s` above 0); at exact Steepness 0 % (`s == 0`) lamp is greyed/off and detector reset. | Hold `round(0.5 * sampleRate)` samples after last over sample, auto-release; no latch/reset; no numeric/bar. | Single red fault lamp in Waveshaper column, anchored to input/left edge; captions `Over 0 dB` and `Lower Gain/Side` (ASCII); grey/off when disarmed. | None (auto). |

- Lock-free transport: audio-thread writes block maxima / smoothed values
  to atomics; UI reads atomics on its 30 Hz timer. UI click sets an atomic
  reset flag; audio thread consumes it at the next block boundary. No
  message-thread reads of DSP buffers.
- Output peak hold and mode switch: audio thread detects a limiter mode
  change and clears the hold; UI reflects the cleared value at the next
  poll.
- `Clipper` readouts are zero when the Clipper is OFF; when enabled they
  run at the clipper processing rate (4×).
- No other meters exist (no loudness/LUFS, no plots).

## 4. Plugin architecture

- **`TryHardProcessor`** owns APVTS, parameter layout, state codec, the
  DSP `Chain` object, and the message-thread 30 Hz timer (latency publish
  + host display refresh). Buses: `BusesProperties().withInput("Input",
  stereo, true).withOutput("Output", stereo, true)` plus mono layout
  support via `isBusesLayoutSupported` (mono→mono, stereo→stereo).
- **Audio thread:** `processBlock` reads parameter atomics into a plain
  snapshot struct, checks channel layout and topology/latency targets,
  runs fixed sub-blocks through `Chain`, updates meters, writes atomics.
  Never allocates, computes layout, calls host notification, or touches
  UI objects. `processBlockBypassed` copies input to output.
- **`Chain`** encapsulates the stages, 4× resampler, topology routing,
  transition state machine, final clamp and meter accumulators. Its
  configuration is a value struct (sample rate, channel count, max block)
  passed in `prepare`; all buffers allocated there.
- **Parameters** (`parameters.{h,cpp}`): a single table of IDs, ranges,
  defaults, units, automation flags and choice labels; APVTS layout built
  from it. IDs/ranges are in §5.
- **State** (`state.{h,cpp}`): APVTS ValueTree copy with a `stateVersion`
  property; version 1 contains parameters only (including zoom). Unknown
  version is ignored (current state retained).
- **UI** (`TryHardEditor`): editor shell owns zoom transform of a child
  `MainPanel` and the 30 Hz poll; `MainPanel` is pure drawing/control
  components; `PanelLookAndFeel` holds scoped skins. No DSP calls from
  message thread except parameter access and atomic reads.

## 5. Parameters, state, smoothing

All parameter IDs, ranges, defaults and automation flags (FR-11, FR-21):

| ID | Type | Range / choices | Default | Automatable | Unit / label | Notes |
|---|---|---|---|---|---|---|
| `global_gain` | float | −24 … +24 | 0 | **yes** | dB / `Global Gain` | step 0.01; 20 ms one-pole linear gain |
| `side_trim` | float | −3 … +3 | 0 | **yes** | dB / `Side Trim` | step 0.01; 20 ms one-pole k; mono inert |
| `ws_steepness` | float | 0 … 100 | 0 | **yes** | % / `Steepness` | step 0.1; maps `s = value/100`; 20 ms smoothing; 0 % = exact identity (no enable parameter) |
| `clip_enable` | bool | OFF / ON | OFF | no | `Clipper` | checkbox; default off |
| `lim_mode` | choice | `Peak` (0), `True Peak` (1) | Peak | no | `Mode` | pill; path/latency transition §3.7 |
| `lim_ceiling` | float | −3 … 0 | 0 | no | dBFS / `Ceiling` | step 0.01; immediate ceiling target |
| `lim_release` | float | 10 … 1000 (log) | 100 | no | ms / `Release` | log mapping (100 ms midpoint); dB recovery time constant §3.6; release time smoothed 20 ms |
| `lim_character` | choice | `Aggressive` (0), `Quick` (1), `Smooth` (2), `Calm` (3) | Smooth (index 2) | no | `Character` | release geometry `p = 1.0/1.25/1.5/2.0`, see §3.6 |
| `lim_link` | float | 0 … 100 | 100 | **yes** | % / `Link` | step 0.1; maps `ℓ = value/100`; 20 ms smoothing |
| `zoom` | choice | `75%`, `100%`, `125%`, `150%`, `200%` | 100% (index 1) | no | `Zoom` | UI only; persists (FR-29) |

- APVTS `ParameterID` version hints all `1`; names plain ASCII, title
  case as in FR; `AudioParameterChoiceAttributes().withAutomatable(false)`
  / `AudioParameterFloatAttributes().withAutomatable(false)` for
  UI-only controls; bools non-automatable except none (all four
  automatable are Global Gain, Side Trim, Steepness, Link).
- **State version 1:** `getStateInformation` writes the APVTS state
  ValueTree with `stateVersion = 1`; `setStateInformation` validates the
  version and applies all parameters (including zoom). Nothing else is
  saved (no envelope/meter/limiter state; FR-3 persisted state is the
  parameter set only). On load/prepare all smoothers snap to stored
  targets and all DSP state resets, so load renders identically offline
  or realtime and across hosts on the platform.
- **Smoothing summary:** automatable continuous controls and Release
  time use per-sample one-pole; 20 ms unless stated; exact snap at
  targets when within `1e-7` (or `1e-6` for unity gain/link) so neutral
  values are exact and bit-exact paths exist. Character is a discrete
  choice whose change restarts the release segment from current
  reduction. Limiter-mode and Clipper-enable transitions are §3.7 state
  machines; Steepness reaches identity through its smoother with exact
  snap at 0; zoom is UI-only.

## 6. UI specification (FR-23..FR-31; `doc/ai/visual-grammar.md`)

Follows `visual-grammar.md` plus TryHard's owner-approved deviations:
horizontal strip, no hero-central element, violet signature chrome,
four amber rings, downward clip/GR meters, red over-0 fault lamp.

### 6.1 Geometry (logical 100 % = 780 × 340)

Owner accepted this initial size for M5 demo; exact geometry is the TS
baseline subject to owner eyeball iteration at M5 (the grammar's
iteration discipline). Panel logical coordinates:

- Margins: 12 px left/right, 12 px top.
- Stage strip: `y = 12 … 302` (290 px tall), six columns of height 290:
  - five stage columns width 126, gap 10:
    `Global Gain` x=12, `Side` x=148, `Waveshaper` x=284,
    `Clipper` x=420, `Limiter` x=556;
  - `Output` column width 76 at x=692 … 768.
- Status bar: `y = 308 … 330` (22 px tall), x=12 … 768, 6 px below the
  stage strip.
- Stage column structure: violet header row (22 px) at the column top;
  content area below. Controls and readouts stay inside their own column
  rects (clamped text); no element overlaps a neighbor.
- Editor shell: child `MainPanel` logical 780×340 with
  `setTransform(AffineTransform::scale(z))`; editor `setSize(round(780*z),
  round(340*z))`; editor itself stays at identity (same pattern as
  MakeGain). Zoom levels 75/100/125/150/200 %; initial 100 % sets editor
  size in the constructor (unchanged-value guard is not relied on).

### 6.2 Appearance and skins

- **Palette:** shared dark base; signature violet `#9b7ede` for
  non-semantic chrome only (title, stage headers, hover/focus styling);
  amber `#a8762a` thin ring around each of the four automatable rotaries
  (Global Gain, Side Trim, Steepness, Link) and nowhere else; green
  `#5e9e6f` running/on (checkbox tick fill, active pill side); slate
  `#2c333c` off/rest; ice unused; red reserved for the over-0 fault lamp
  (and faults); neutral meter data/track uses active text `#e8e4dc` /
  inactive `#8a9099` / dark base — meters carry no state hue.
- **Controls by nature:** continuous → rotary + caption below (title
  case name + native unit); on/off → checkbox with caption below dimming
  when off (green tick/slate track); limiter mode → sliding pill with
  labels `Peak` / `True Peak`, active side green, caption never dims;
  dependent control (Side Trim on mono) greys to alpha ≈0.35 and ignores
  clicks (retains value; lights on stereo).
- **Plain ASCII strings** for all drawn text; captions title case; units
  native (`dB`, `dBFS`, `dBTP`, `ms`, `%`). No plots (FR-30).

### 6.3 Column contents

- **Global Gain:** amber-ringed rotary, caption `Global Gain` / `dB`.
- **Side:** amber-ringed rotary, caption `Side Trim` / `dB`; mono grey
  state per FR-28.
- **Waveshaper:** amber-ringed rotary `Steepness` / `%` (no enable
  checkbox; 0 % = identity); over-0 lamp anchored to the column's
  left/input edge with `Over 0 dB` and `Lower Gain/Side`; red when lit,
  grey/off when disarmed (Steepness 0 %).
- **Clipper:** checkbox caption `Clipper` (dims off); clip-duty bar
  hanging downward from top (0–100 %, caption/unit `Duty %`); clip-depth
  numeric (caption `Depth dB`), no bar; both zero when untouched.
- **Limiter:** mode pill `Peak` / `True Peak` (caption `Mode`, never
  dims); non-automatable rotaries `Ceiling` / `dBFS`, `Release` / `ms`;
  non-automatable four-position stepped rotary `Character` (choices
  `Aggressive`, `Quick`, `Smooth`, `Calm`, caption `Character`);
  amber-ringed rotary `Link` / `%`; gain-reduction bar hanging downward
  from top (0 at top to −10 dB at bottom, caption `GR dB`) with numeric
  exact readout; no amber ring on non-automatable controls.
- **Output:** header `Output`; upward output peak bar (−24…0 dB scale,
  neutral fill) with numeric hold readout (`dBFS` in Peak, `dBTP` in
  True Peak); click numeric to reset hold; reset on limiter mode switch.
- **Status bar:** left build/version stamp (`TryHard v… · sha`, violet
  chrome), right zoom selector (75/100/125/150/200 %, default 100 %),
  title/headers violet. Values clamped inside their column; font can
  shrink but never overwrite a neighbor.

### 6.4 UI loop

Editor timer 30 Hz: apply persisted zoom to child panel/editor size;
read meter atomics and update bars/numerics/lamp states; reflect mono
flag for Side Trim greying; parameter attachments handle user controls.
No audio-thread interaction beyond atomics/APVTS parameter objects.
Meter click reset sets the atomic reset flag; UI clears its own hold
display on next poll/write.

## 7. Testing strategy and TDD gates (FR-1, FR-2; AGENTS.md rule 8)

- **Red/green discipline:** every test-covered application unit lands as
  a RED commit (tests + honest compiling stub, failing checkpoint output
  quoted) then a GREEN commit (implementation, same tests passing output
  quoted). The owner reviews test assertions before implementation in
  each milestone plan.
- **Framework:** Catch2, JUCE-free DSP tests (link Catch2 only, fast);
  sanitizer variant `KIT_SANITIZERS` compiles the test targets (and the
  DSP source files they compile directly) with
  `-fsanitize=address,undefined -fno-omit-frame-pointer -g`. Coverage
  confirmed from the MakeGain/kit lane: ASan detects use-after-free
  (reuse of deallocated memory), heap/stack/global buffer overflow and
  double-free; UBSan detects undefined behaviour (signed overflow,
  invalid shifts, misaligned access, out-of-bounds on fixed arrays).
  LeakSanitizer is active on the Linux lanes; Apple Clang's ASan on macOS
  has no LSan, so leak checking is a Linux-lane gate. Plugin targets are
  not built under sanitizers (same as MakeGain); audio-thread paths are
  covered through the JUCE-free DSP tests and stress tests. TryHard's
  `tryhard_tests` target compiles its `src/dsp/` sources with the same
  pattern so the sanitizer lane instruments the actual DSP code.
  Optional plugin tests for APVTS/state round-trip. Test names
  `tryhard.*`; lane checkpoints use
  `scripts/check-all.sh --plugin tryhard` and `ctest --test-dir
  build/<preset> -R '^tryhard\.'`.
- **Determinism/chunking:** process the same signal in whole and split
  blocks (including odd sizes) and assert bit-identical output; no
  test depends on wall-clock/random.

### Mandatory numerical-stability and contract test matrix

**Waveshaper (M2; owner-mandated numerical stability gate):**

- `s == 0` and `s < 1e-6` exact identity on a dense grid (positive,
  negative, ±0, denormals/near-zero, ±1, ±24/+27 dBFS); no branch
  evaluates `A(0)`; `s = 0` never produces NaN/Inf.
- Silence→silence (`f(0)=0`), `f(±1)=±1` within double tolerance and
  exact branch at ±1; odd symmetry across dense symmetric grid.
- Monotonicity: dense grid `x ∈ [-largest, +largest]` including ±24/+27
  dBFS; strict non-decreasing output; numeric/analytic derivative
  `g'(u) >= 0.42` on [0,1] at worst steepness; derivative > 0 for u>1;
  no folds/reversals.
- Continuity/C1 at origin and at `u=1`: left/right values and slopes
  match within tolerance; second derivative finite jump documented, no
  discontinuity in value/slope; no hard corner.
- Steepness sweep dense in `[0,1]` plus near-zero (`1e-6, 1e-5, ...`),
  near-one, exactly 1; no NaN/Inf; continuity of `f_s(x)` as `s→0` to
  identity on compact x; `A` finite on all evaluated positive s.
- Shape invariants: for `s > 0` and `0<u<1`, `g_s(u) > u`; at `s=1`
  quiet lift ≈+0.25 dB at −40 dBFS and mid lift ≈+3 dB around
  −12…−6 dBFS within stated tolerances; for `u>1`, `g_s(u)>1`,
  monotone rising toward finite `A(s)` with `A(1)=C` (+3 dBFS) and
  `A(s)>C` for `s<1`.
- Float-vs-double comparison: kernel in double vs float reference within
  tolerance; no NaN/Inf for all finite test inputs; output deterministic
  across chunking and sample rates.

**Clipper (M3/M4):** below `T` bit-exact identity; ceiling never exceeded
(dense inputs incl ±24 dBFS); odd symmetry; monotonic; C1 value/slope
matches at `T` and upper knee edge; flat at `C` above edge; exact
constants (fixed in M3); no NaN/Inf; float/double tolerance; per-channel
independence; after 4× downsample (M4) adversarial flat-topped signals
stay within the clipper's measured guard/clamp contract and final output
never exceeds the Limiter ceiling; record guard value, clamp activation
count, alias/ringing floor. Clipper OFF bit-exact identity test.

**Global Gain / Side Trim (M1):** range endpoints, 0 dB exact identity
(after snap), ±24/±3 dB values; Side Trim mono sum invariant
`L'+R'=2M`; L==R stereo unchanged at 0 dB; mono bus bit-exact
pass-through; smoothing has no step (monotone bounded per-sample change);
automation at rapid rate no clicks/NaN; chunk invariance.

**Limiter (M1 Peak; M4 True Peak):**

- Ceiling: dense impulses, DC, sines, square, noise, ramps at ceilings
  0, −0.5, −1, −3 dBFS; Peak output sample `|y| <= C` mathematically
  after clamp; no overshoot from attack/release; below-ceiling signal no
  gain reduction (unity gain exact after lookahead; Peak bit-exact
  multiply by 1.0).
- Attack/lookahead: linear-in-dB preview ramps `A[n] = max_m (m/L_proc)
  * R[n-m]` land exactly on the required reduction at the deadline with
  no gain step; `A[n] >= R[n-L_proc]` keeps the ceiling by construction;
  gain reduction begins in the lookahead window before peak output;
  ramp values/slopes linear in dB (no ease smoothing); slope corners at
  dominant-ramp switches allowed; dense ceilings 0, −0.5, −1, −3 dBFS
  with impulses, DC, sines, square, deterministic noise, ramps; output
  finite everywhere.
- Release/Character: dB-domain curve `D_rel(t) = D0 * exp(-(t/(R_s*fr))^p)`
  for Character `p = 1.0/1.25/1.5/2.0` (Aggressive/Quick/Smooth/Calm,
  default Smooth); at `t = R` ms every choice recovers 63.2 % of the dB
  reduction; shape ordering (slower onset for larger `p`); `R=10` and
  `R=1000 ms` endpoints; monotonic in `R`; release-time smoothing 20 ms
  (no slope step on change); release starts after peak output; Character
  change mid-release restarts the segment from current reduction with no
  value step; snap to exact 0 dB below `1e-6` dB resumes bit-exact
  unity.
- Lookahead/latency: impulse at output after exactly `L` (Peak base) or
  `64+L` (True Peak / Peak nonlinear) base samples; no output before
  latency; reported `getLatencySamples` matches formula for every
  mode/active state and sample rate.
- Link: `ℓ=0` channels independent (gain differences preserved when one
  channel peaks); `ℓ=1` both channels same gain = min; `ℓ=0.5` matches
  `GR_own + 0.5*(GR_shared-GR_own)` tolerance; ceiling holds at every
  ℓ; mono link irrelevant; automation of Link smooth.
- Peak/True Peak paths: True Peak inter-sample test signals (phase-
  shifted fs/4 and 997 Hz sines, clipped bright signals, flat tops) at
  44.1/48/96 kHz: output true peak ≤ contract ceiling by independent
  reference estimator (M4 exit gate); sample clamp exact; oversampler
  DC gain 1.0, stopband/image rejection, linear-phase symmetry,
  round-trip latency exactly 64 base samples.
- Topology/transitions: host bypass bit-exact; Clipper OFF bit-exact
  stage output; Steepness 0 % bit-exact identity; Clipper enable/disable
  crossfade continuous (bounded sample discontinuity), topology
  fade-swap-fade no click, latency atomic updates, meter hold reset on
  mode switch; rapid toggle/automation stress no NaN/Inf/leak/double-free
  (sanitizer).
- Smoothing/state: state version round-trip includes all ten
  parameters (incl. `lim_character` and zoom; no `ws_enable`), defaults
  FR-11, unknown version ignored; smoothers snap on prepare/load;
  offline == realtime chunks.

**Meters (M2/M3/M5):** duty window 300 ms exact fraction/count; clears to
zero; depth formula/clamp/smoothing zero when untouched; GR worst-channel
and scaling 0…−10/numeric beyond; output peak bar scale and 300 ms
release; hold reset click and mode-switch reset; over-0 lamp strictly
`>1.0` (1.0 exact does not trip), armed only while effective Steepness
> 0 %, 500 ms sample-based hold; atomics no locks; disabled stages read
zero; no meter changes
audio (bit-exact audio with/without meter reads).

**Host/manual checkpoints:** every milestone exit runs both manual host
checks — macOS host smoke on the auto-installed bundles (Reaper
CLAP/VST3/AU as applicable) and bare-metal Asahi Tier-2 (Reaper/Ardour)
on arm64 artifacts staged at HEAD with
`scripts/stage-linux-artifacts.sh --plugin tryhard`; containers cover
compile/tests only and never replace either check. **M5 host/manual
matrix:** Reaper macOS/Linux and Ardour macOS/Linux on preset artifacts;
AU best-effort smoke; offline vs realtime playback comparison (FR-2);
persistence across instance/session restart (FR-3); host bypass (FR-10);
control/meter behavior at all zoom steps; mono bus Side Trim grey/live;
monitor ceiling for setting values; shell commands logged with quoted
checkpoint summaries.

## 8. Milestones and exit criteria (FR mapping)

Each milestone runs in its own fresh session on a branch `tryhard-mN`
from the then-current merged `main`, with an `mN-plan.md` (goal, exit
criteria, branch/base, commit breakdown, checkpoints) approved before
coding.

**Untagged development:** no tag, no version release and no
`CHANGELOG.md` until the release milestone (M5, the first build usable by
an end user). `project(VERSION)` stays at its development marker
(`0.1.0`) and is not bumped per milestone; `plugins/tryhard/doc/ai/release-table.md`
lists the milestones with tags deferred until the owner cuts the first
one at M5.

**Multiarch timing:** the Linux arm64 lane ran green at M0. The first
x64 lane (`--x64`) and bare-metal Asahi Tier-2 staging begin at M1,
once the Peak limiter (the first DSP stage) exists; from M1 on the
milestone-exit checkpoint is: Linux arm64 + x64 container lanes green
**and** the manual macOS + bare-metal Asahi host checks completed
(AGENTS.md rule 17; artifacts staged at HEAD with
`scripts/stage-linux-artifacts.sh --plugin tryhard`).

| Milestone | Goal / scope | Exit criteria (FR) | Release state |
|---|---|---|---|
| **M0 — scaffold, identity, plumbing** | Plugin directory/CMake, identity metadata, buses (mono/stereo), parameter table/APVTS, state v1, host bypass, test scaffold, SPDX headers, AGPLv3 notices, lane wiring (`tryhard_dev`, `check-all --plugin tryhard`), initial docs. | Builds VST3/CLAP/AU in macOS preset; plugin loads with identity; `tryhard.*` test lane green; state round-trip all ten params/defaults; host bypass bit-exact; params persistence (FR-3, FR-5, FR-6, FR-7, FR-8, FR-10, FR-11, FR-21 metadata, FR-22 buses). | untagged |
| **M1 — core chain, Peak limiter** | Global Gain, Side Trim (mono inert logic), Peak limiter (ceiling/release/link/character, linear-dB preview lookahead, final clamp), 20 ms smoothing, latency reporting Peak, GR/output meter detector internals; red/green tests. | FR-12, FR-13, FR-14 DSP/processor behavior, FR-18 Peak limiter behavior including Character, FR-19 link (min+dB), FR-4 Peak latency, FR-21 DSP automation smoothing, FR-1/FR-2 tests; limiter ceiling/release/character/link/latency/state tests green; first multiarch checkpoint (Linux arm64 + x64 lanes green) and manual host checkpoint (macOS + bare-metal Asahi). True Peak mode selection may persist but processes as Peak until M4. | untagged |
| **M2 — Waveshaper** | Waveshaper curve + numerical stability TDD; base-rate Peak integration of the stage (no oversampling yet); `plugins/tryhard/doc/human/waveshaper.md` human doc delivered; tests. | FR-15, FR-16 with full stability matrix, FR-20 Steepness 0 % bit-exact identity; owner reviews assertions before implementation; human waveshaper doc current; curve tests green under sanitizers; multiarch checkpoint. | untagged |
| **M3 — Clipper** | Clipper sine-knee curve + ceiling proof; base-rate Peak integration (no oversampling yet); clip duty/depth detector internals; tests. | FR-17 static ceiling/knee, FR-20 Clipper OFF bit-exact, FR-25 clip detector math; owner reviews assertions before implementation; ceiling tests green under sanitizers; multiarch checkpoint. | untagged |
| **M4 — True Peak + oversampling** | Shared 4× polyphase FIR resampler; Peak nonlinear path becomes 4× through WS/Clip then downsampled before the base-rate limiter; True Peak mode runs one 4× path through WS/Clip/Limiter, downsampled after the limiter; guards + final base-rate clamp; topology transitions/latency updates; true-peak meter source; Waveshaper and Clipper base-rate ceiling tests re-run after decimation; adversarial ceiling/aliasing measurements recorded and guard values finalized. | FR-4 latency matrix; FR-17/18/20 ceilings after decimation; FR-18 True Peak mode with dBTP ceiling gate; FR-1 click-free topology transitions; FR-25/26/27 meter sources available; oversampler tests green; multiarch checkpoint. | untagged |
| **M5 — panel, meters, host matrix, full contract** | 780×340 panel + all controls/meters/over-0 lamp/violet grammar; zoom child transform; 30 Hz readout loop; manual host matrix (Reaper/Ardour macOS+Linux; AU best-effort); user docs (usage/install/build/code-tour); owner eyeball iterations (size/visual). | Full FR contract: FR-1…FR-31 checked; FR-23..FR-31 UI/zoom/meters/lamp; FR-4 host latency matrix; FR-5/6 formats/platforms; FR-3 persistence; manual host matrix + offline/realtime evidence; `check-all.sh --plugin tryhard` green; multiarch checkpoint. | **first release** — owner cuts the first tag and CHANGELOG section (usable by end user) |

- M2's and M3's base-rate integrations are intermediate milestone
  states; M4 is the milestone that installs the single-4× architecture
  of §3.5 and re-verifies both the Waveshaper and the Clipper after
  decimation. No milestone claims a full FR contract before M5.
- Milestone plans record commit breakdowns (atomic; source commits keep
  the per-commit eyeball gate; docs-only commits may land directly per
  AGENTS.md rule 4).

## 9. Risks and handling

| Risk | Handling |
|---|---|
| FIR decimation ringing exceeds Clipper/Limiter ceilings | Guard margins inside 4× paths + always-on final base-rate clamp at the Limiter ceiling (§3.4/§3.5); adversarial ceilings tests are M3/M4 exit gates; guard constants tuned by recorded measurement; no "bleeding" above configured Limiter ceiling; Clipper guard keeps decimation overshoot near its own nominal above-zero ceiling so the limiter does not absorb extra reduction. |
| Guard makes steady peaks sit slightly below contract ceiling | Clipper guard is an M3-tuned margin (exact value fixed with the above-zero ceiling; no Waveshaper guard); True Peak limiter guard provisional 0.10 dB; tuned to minimum passing measurements; documented in TS/decision log; final base-rate clamp at Limiter ceiling remains strict. |
| True-peak ceiling after final decimation (inter-sample) | 4× module guard + final base-rate clamp; M4 independent true-peak reference tests on phase-rotated/inter-sample workloads must pass before exit; guard raised if needed. |
| Latency changes when toggling Peak nonlinear stages or Limiter Mode | Deterministic formula plus fade-to-zero topology swap and message-thread `setLatencySamples` publish; tests verify exact sample delay and host update; Fade masks audio discontinuity. |
| 4× double-precision CPU on Asahi/Linux arm64 | Polyphase FIR keeps cost ~260 mult per pass per channel; measure M4 CPU; no arch intrinsics; plain portable loops first; optimize only with measured need. |
| Waveshaper numerical cliff near Steepness 0 | `s == 0` branch, `s < 1e-6` guard, `expm1` stable forms; dense numerical TDD gate before implementation; float/double comparison tests. |
| Hidden ceiling overshoot in smoothing/rounding | Preview landing `A[n] >= R[n-L_proc]` by construction; floating-point rounding guard; final hard clamp always active; tests assert exact ceiling in dense adversarial suites. |
| Mono/stereo layout mis-detection or stale Side Trim UI | Atomic mono flag updated per block/prepare; DSP pass-through on mono; UI polls 30 Hz; tests for mono bus and layout switch. |
| Meter thread-safety/click latency | Lock-free atomics only, audio writes/UI reads; reset flags consumed audio-side; no allocation or locks in audio path; sanitizer tests. |
| Panel size/styles differ from owner expectation | 780×340 logical baseline fixed; M5 owner eyeball iterations per visual-grammar process; clamps keep text in columns at every zoom. |
| Third-party provenance/attribution confusion | Reuse permitted for AGPLv3-compatible sources (LSP LGPL-3.0-or-later, Airwindows MIT verified); §2.3 rule + §2.4 provenance table; every import carries provenance row, headers and licence text. |

## 10. Decision log and FR §11 resolution

### 10.1 Owner rulings already in the decision register

`doc/ai/decisions.md` records (newest first, dated 2026-12-26/28):
host identity; reuse permitted for AGPLv3-compatible sources with
attribution (supersedes the reference-only row; LSP LGPL-3.0-or-later
and Airwindows MIT eligible, study/reuse allowed); Waveshaper enable
switch removed (Steepness 0 % is exact identity; Clipper keeps its
checkbox as its only control, fixed curve/ceiling); Clipper fixed above
0 dBFS with 0.25 dB sine knee, not tracking Limiter Ceiling, ringing
guard retained for M3 tuning (supersedes the fixed −0.1 dBFS ceiling and
its 0.05 dB/−0.15 dBFS cap); True Peak 4× ITU-style linear-phase FIR
(superseded architecture row); limiter link shared worst-case linear
gain (minimum of the two = greater attenuation, max reduction) + dB
blend; limiter ceiling threshold + Release rotary 10–1000 ms
log/default 100 ms non-automatable; limiter attack linear-in-dB
preview ramps landing at the lookahead deadline and non-automatable
Character selector (4 dB-domain release geometries, default Smooth);
waveshaper above-0 +3 dBFS
asymptote; S-shaped Waveshaper curve; meter scales/duty/depth/30 Hz;
ceilings hard at output via guard + final base-rate clamp, no
Waveshaper guard and no per-stage guard cascade; oversampling
architecture fixed 4×, dedicated to True Peak and shared by nonlinear
stages in Peak; pre-shaper over-0 lamp; panel strip layout; new-plugin
workflow. Where this TS adds
implementation constants (FIR taps, lookahead 1.5 ms, 20 ms smoothing,
300 ms meter windows, panel grid), those are TS decisions frozen with
this document, not product rulings; the owner may veto at review.

### 10.2 FR §11 open items resolved

| FR §11 item | Resolution | Section |
|---|---|---|
| Third-party code and licence compatibility | Reuse-first per FR §11: LSP LGPL-3.0-or-later and Airwindows MIT are AGPLv3-compatible and eligible for reuse/study with attribution; no new deps; provenance rule + table recorded; no third-party DSP imported at v0.1. | §2 |
| Mono / stereo bus handling | Buses accept mono→mono and stereo→stereo only; layout read per block + atomic mono flag; Side Trim bypass on mono, grey/blocked UI, lives again on stereo; no no-side detector. | §3.1, §3.2, §6 |
| Waveshaper curve | Original S-curve derivation with cited textbook building blocks, constants, `expm1` stability/threshold rationale, identity branch at Steepness 0 % (the stage's off state, no enable parameter), low-level alias discussion, C1/monotonicity/endpoints/asymptote proofs/tests; cost; human doc M2. | §3.3 |
| Clipper kernel | Fixed sine-knee formula C/T/K with ceiling above 0 dBFS (exact level fixed in M3), C1 monotone ceiling proof, below-knee identity; ringing guard retained as an M3-tuned margin + final clamp at Limiter ceiling; no Waveshaper guard; LSP sine-knee checked for fit but independently written. | §3.4, §3.5 |
| LSP Clipper link | `slink` affects sidechain/ODP detector, not clip curve; no clipper link in TryHard; limiter link independently implemented. | §2.2, §3.6 |
| Limiter | Peak and True Peak detectors, 4× BS.1770-style FIR, ceiling/lookahead/attack/release law, link min+dB, latency matrix (FR-4), guards/clamp. | §3.5, §3.6 |
| Oversampling / aliasing policy | Fixed 4×: dedicated True Peak all-through path; Peak shared 4× for WS/Clip only when active; all-inactive Peak no resampler; 257-tap FIR, 64-sample base roundtrip latency; guard/clamp; CPU risk; tests. | §3.5, §7, §9 |
| Metering mechanics | Exact windows/ballistics for duty/depth/GR/output/lamp; atomics transport; 30 Hz UI poll. | §3.8, §6.4 |
| Host identity and parameter plumbing | Identity values; ten parameter IDs/ranges/defaults/automation (no `ws_enable`); state v1 params only incl. zoom; 20 ms smoothing; state load snap. | §1, §5 |
| Panel implementation | 780×340 logical grid/columns, violet palette rule, amber rings, meter drawing/skins, zoom child transform, ASCII strings, four automation rings. | §6 |

### 10.3 Open items

One owner-deferred technical item: the Clipper's exact fixed ceiling
above 0 dBFS (the above-zero direction is ruled), its knee constants,
the ringing guard margin `kClipGuardDb`, and whether the Peak-mode
Clipper path keeps a base-rate clamp at `C_clip` after its downsample
are fixed in the M3 milestone plan with recorded measurements. Origin
bug of the above-zero ruling: the retired −0.1 dBFS ceiling sat below the
default 0 dBFS Limiter Ceiling, so with the Clipper ON the Limiter saw
nothing above its threshold and stayed idle while the Clipper alone set
the output ceiling; the next MR (M3 Clipper) sets the new ceiling. All other
non-product technical choices are fixed above; implementation
measurement constants (guard dB, filter/alias evidence) are verification
gates in M3/M4 with the initial values stated in §3.4 and §3.5, and
guard values only move in the safe direction (more margin) unless the
owner rules otherwise. Owner freeze of this TS closes stage 2; stage 3
implementation starts only on explicit owner "go".
