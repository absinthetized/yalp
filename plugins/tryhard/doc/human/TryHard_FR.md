# TryHard — Functional Requirements (FR)

> Product: final-loudness channel strip for the master bus (an ordinary
> insert anywhere).
> Working name: **TryHard** · repo: `YALP`
>
> This document is the contract as it stands: what the plugin must do
> now. The reasoning and dated rulings live in `doc/ai/` ledgers and in
> git. Requirement numbers (FR-n) and section numbers (§10.x) are stable
> identifiers used by code comments and ledgers; a number that no current
> requirement uses is never reused.

---

## 1. Product story

TryHard is a short stereo channel strip for final loudness. It sits at
the end of a master chain — most often on the 2-bus, but it is an
ordinary insert that can be placed on any track or bus — and makes the
last decibels without EQ, colour or repair. Its signal flow is fixed:

    Global Gain -> Side Trim -> Waveshaper (optional)
                -> Clipper (optional) -> Limiter (always on)

**Global Gain** sets how hard the chain is driven. **Side Trim** balances
mid against side for width and width movement. **Waveshaper** bends peaks
along one smooth saturating curve to raise density.
**Clipper** shaves the largest spikes with a tiny soft knee at a fixed
ceiling above 0 dBFS.
**Limiter** catches what remains and holds the output ceiling. Every stage
except the Limiter may be switched off; the host's bypass turns the whole
plugin off. There is no output compensation: the user sets drive, the
ceiling is the natural limit.

The name is an ironic joke about maxxing culture; the tool itself stays
subtle.

## 2. Non-goals

- No EQ, no tone shaping, no colour saturation (tape/tube/transformer)
  stage.
- No transient shaper.
- No multiband processing.
- No glue compressor, no dynamics repair.
- No adaptive or automatic processing: no psychoacoustic maximisation
  of distortion or pumping, no dry-side feedback width correction, no
  automatic side correction.
- No delivery loudness targeting or normalisation (LUFS targets,
  streaming presets); no loudness meter.
- No mid gain control; no per-stage gain controls beyond Global Gain.
- No reorderable stage chain: the order is fixed.
- No output or loudness compensation after the chain.
- No internal global bypass control; host bypass is the full bypass.
- No plots or curve displays (transfer-curve plots, scopes, spectra,
  history plots).
- No factory presets or preset system beyond saved host-session state.
- No installers or packages in v0.
- No aux/sidechain inputs, no M/S output mode, no surround/multichannel.

## 3. Quality requirements

- **FR-1 Real-time safety** — the audio path is lock-free and
  allocation-free; no clickouts or glitches at any UI or parameter rate.
- **FR-2 Determinism** — offline render and realtime playback of the
  same session produce the same audio.
- **FR-3 Persistence** — every parameter persists with the host session
  and survives plugin-instance restart; loading the session on another
  host on the same platform yields identical state. Persisted state is
  the parameter set only.
- **FR-4 Latency reporting** — any processing delay is reported to the
  host and is deterministic for the active limiter mode and oversampling
  state (whether a nonlinear stage is active in Peak mode); host delay
  compensation aligns the output.

## 4. Distribution, formats, platforms

- **FR-5 Formats** — VST3 and CLAP are the shipping pair. AU is built and
  shipped as a best-effort build with no validated-behaviour claims (same
  standing as the x86_64 lane).
- **FR-6 Platforms and hosts** — macOS arm64 and Linux aarch64 (Asahi)
  are primary; Linux x86_64 is best-effort. Hosts of record: **Reaper**
  (macOS, Linux) and **Ardour** (macOS, Linux).
- **FR-7 Distribution (v0)** — source in this public repository;
  "install" means clone and build locally.
- **FR-8 Open source** — the repository is public from day one; the
  license follows the framework route (AGPLv3, see `LICENSE`).

## 5. User workflow

The user inserts TryHard at the end of a master chain or on any bus, in
the default state the plugin adds no gain and catches only peaks above
0 dBFS. Raising **Global Gain** drives the chain: the Waveshaper (when
enabled) bends peaks, the Clipper (when enabled) clips the tallest spikes
at its fixed ceiling, and the Limiter catches what remains at its ceiling.
Side Trim adjusts width without touching the mono sum. Section-level moves
are available through host automation of Global Gain, Side Trim and
Waveshaper Steepness. For printing, the limiter mode, ceiling, release
and character are set per session (Peak or True Peak; ceiling 0 to
−3 dBFS; release 10 ms to 1000 ms; character Aggressive, Quick, Smooth
or Calm). Host bypass is the full A/B bypass.

---

## 10. Engine contract

### 10.1 Chain, bypass, state

- **FR-9 Fixed chain** — the signal flow is fixed:
  **Global Gain → Side Trim (M/S) → Waveshaper → Clipper → Limiter**.
  No stage can be reordered and no other processing stage exists. A stage
  that is switched off is absent from the path.
- **FR-10 Bypass model** — Waveshaper and Clipper are optional toggles
  (default OFF). Global Gain and Side Trim are always in the path (0 dB
  is their neutral value). The Limiter is always in the path and cannot
  be bypassed from inside the plugin. Host bypass is the only full bypass
  and must pass audio bit-exact with no processing, including the
  Limiter. No internal global bypass control exists.
- **FR-11 Default state** — Global Gain 0 dB; Side Trim 0 dB; Waveshaper
  OFF, Steepness 0%; Clipper OFF; Limiter Mode Peak; Limiter Ceiling
  0 dBFS; Limiter Link 100%; Limiter Release 100 ms; Limiter Character
  Smooth; panel zoom 100%.
- **FR-20 Stage identity** — a switched-off Waveshaper or Clipper produces
  output bit-exact with its input (no gain, curve, filtering, latency or
  other processing).

Parameter summary:

| Parameter | Range | Default | Automatable | Notes |
|---|---|---|---|---|
| Global Gain | −24 … +24 dB | 0 dB | yes | Input gain before every stage (FR-12) |
| Side Trim | −3 … +3 dB | 0 dB | yes | Side only, 0 dB neutral (FR-13) |
| Waveshaper enable | OFF / ON | OFF | no | Checkbox; off overrides Steepness automation (FR-15) |
| Waveshaper Steepness | 0 … 100 % | 0 % | yes | 0 % = identity (FR-15, FR-16) |
| Clipper enable | OFF / ON | OFF | no | Checkbox; fixed ceiling above 0 dBFS (FR-17) |
| Limiter Mode | Peak / True Peak | Peak | no | Two-state modality (FR-18) |
| Limiter Ceiling | 0 … −3 dBFS | 0 dBFS | no | Limiter threshold and output ceiling (FR-18) |
| Limiter Link | 0 … 100 % | 100 % | yes | Limiter channel link (FR-19) |
| Limiter Release | 10 … 1000 ms (log) | 100 ms | no | Limiter gain-release time (FR-18) |
| Limiter Character | Aggressive / Quick / Smooth / Calm | Smooth | no | Limiter release geometry (FR-18) |
| Panel zoom | 75 / 100 / 125 / 150 / 200 % | 100 % | no | UI-only (FR-29) |

### 10.2 Stages

- **FR-12 Global Gain** — input gain applied before every other stage,
  continuous over **±24 dB**, default **0 dB**. No output compensation
  exists: the user's gain stays where set. Global Gain is always active
  and is the main drive control into the Waveshaper, Clipper and Limiter.
- **FR-13 Side Trim** — a mid/side matrix scales the **side only**:
  `M = (L + R) / 2`, `S = (L − R) / 2`, scale `S` by `k` (the dB control,
  **±3 dB**, default **0 dB** neutral), decode `L' = M + k·S`,
  `R' = M − k·S`. No mid gain exists. Minus cuts side, plus boosts side;
  the control never inverts polarity. The stage is linear and memoryless,
  adds no phase shift or latency, sits after Global Gain and before the
  Waveshaper, and never changes the mono sum (`L' + R' = 2M`).
- **FR-14 Side Trim on mono** — on a **mono input** (mono bus), Side
  Trim has no audible effect; the control is shown inert
  (greyed, no clicks), retains its value, and lights back up on a stereo
  bus. On any **stereo bus** Side Trim is live regardless of content —
  including stereo material with no side component (for example identical
  L and R); managing that is the user's responsibility, and no automatic
  no-side detector exists.
- **FR-15 Waveshaper stage** — optional (checkbox, default OFF), with a
  single **Steepness** rotary, range **0–100 %**, default **0 %**.
  Processing is memoryless per-sample (no envelope, no pumping), applies
  the same curve to each channel independently, and has no other
  parameters. At 0 % the curve is exact identity; at OFF the stage is
  bit-exact identity (FR-20). While OFF, the Steepness parameter may
  still follow host automation silently (incoming control updates the
  stored value) but the stage remains bit-exact identity; enabling it
  resumes with the current Steepness value, and the value is not reset
  by toggling. To automate the shaping away within a song, automate
  Steepness down to 0 % (exact identity) rather than expecting the enable
  checkbox to switch automatically.
- **FR-16 Waveshaper curve** — one family of continuous, monotone,
  odd-symmetric, memoryless saturating curves parameterised only by
  Steepness. Audible goal: raise density/loudness by smoothly rounding
  and bending waveform peaks — nearly transparent at low Steepness,
  obvious saturation at high Steepness — without gating, expanding or
  quietening low-level content and without turning into a hard square or
  step at the top of its range. Invariants: silence maps to silence;
  +0 dBFS maps to +0 dBFS; 0 % is exact linear identity; increasing
  Steepness deforms the curve continuously without folds, overshoot, hard
  corners or cliffs; no DC bias exists. Above +0 dBFS the curve keeps
  bending: output stays above +0 dBFS and rises monotonically toward a
  finite ceiling above 0 dBFS — +3 dBFS at 100 % Steepness, higher at
  lower Steepness, unbounded at 0 % — so headroom above zero survives
  into the Clipper. The exact curve family is a technical specification
  item; harmonic generation is a consequence of the shaping, not a colour
  feature, and there are no tone, curve or bias controls.
- **FR-17 Clipper** — optional (checkbox, default OFF), with no user
  control beyond on/off. It is a soft clipper at a fixed ceiling **above
  0 dBFS** with a tiny fixed knee: below the knee region the signal
  passes unchanged; inside the knee one continuous monotone smooth blend
  joins the linear region to the ceiling; at and above the ceiling the
  output is flat at the ceiling and never exceeds it. The ceiling is
  fixed and does not track Limiter Ceiling, so the Limiter remains the
  final output ceiling below the Clipper. The curve is symmetric about
  zero (no even-order/DC bias). The knee is small enough that the stage
  behaves as a clipper, not as a saturator or limiter (it does not bend
  signal well below the ceiling), and its width is not a user parameter.
  Processing is memoryless per-sample, per channel. The ceiling guarantee
  holds at the plugin output after any oversampling decimation. The exact
  ceiling level, knee constants and oversampling guard margin are
  technical specification items.
- **FR-18 Limiter mode, ceiling, release and character** — always in the
  path. **Mode** is a two-state modality: **Peak** (default, sample-peak
  limiting) or **True Peak** (inter-sample-aware limiting). **Ceiling**
  is continuous over **0 … −3 dBFS**, default **0 dBFS**, and is also the
  limiter threshold: signals at or below the ceiling pass unchanged,
  above it gain reduction holds sample peaks (Peak mode) or inter-sample
  true peaks (True Peak mode) at or below the ceiling. **Release** is
  continuous over **10 … 1000 ms** (logarithmic), default **100 ms**, and
  sets how fast gain reduction recovers after peaks fall below the
  ceiling; it is the 63.2 % gain-reduction recovery time in every
  character. **Character** is a four-position release-geometry selector:
  **Aggressive**, **Quick**, **Smooth** (default) and **Calm**; it
  changes only the shape of the release recovery, from fast initial
  return (Aggressive) to slowest onset and fastest settle after Release
  (Calm). Attack/lookahead, detector, release curve and oversampling
  details are technical specification items. Mode, ceiling, release and
  character are not automatable; no other limiter controls exist. The
  ceiling guarantee holds at the plugin output after any oversampling
  decimation.
- **FR-19 Limiter channel link** — continuous **0–100 %**, default
  **100 %**. At 100 % gain reduction is fully shared between channels
  (stereo-linked, image stays put); at 0 % the channels limit
  independently (dual-mono); intermediate values blend the two. Link
  affects only limiter gain reduction, in both limiter modes; Waveshaper
  and Clipper are unaffected. Link is automatable: moving it across
  sections is a usable creative effect (stereo image reactiveness
  follows limiting).

### 10.3 Automation

- **FR-21 Automatable controls** — **Global Gain**, **Side Trim**,
  **Waveshaper Steepness** and **Limiter Link** are automatable. Every
  other parameter is UI-only and non-automatable: Waveshaper enable,
  Clipper enable, Limiter Mode, Limiter Ceiling, Limiter Release, Limiter
  Character, panel zoom. Each automatable control carries the amber ring
  (one ring per automatable control; four rings in the panel).

### 10.4 Channel layouts

- **FR-22 Channels** — the plugin accepts **mono and stereo** main
  buses; channel count in equals channel count out (mono stays mono,
  stereo stays stereo). No aux/sidechain inputs and no M/S output mode
  exist. All stages run per available channel; Side Trim is inert on a
  mono bus (FR-14). Intended use is the stereo 2-bus finaliser; placement
  on any track, bus or insert is allowed.

### 10.5 Host and format matrix

Hosts of record are **Reaper** (macOS, Linux) and **Ardour** (macOS,
Linux). Format and platform standing is FR-5/FR-6.

### 10.6 UI

- **FR-23 Panel layout** — a horizontal strip in signal order with five
  stage columns drawn left to right: **Global Gain | Side | Waveshaper |
  Clipper | Limiter**. There is no hero-central element: each stage shows
  its own controls and meter/readout, all stages stay visible even when
  switched off, and text is clamped inside its own column. The output
  peak meter sits at the strip end; the zoom selector sits in the
  status-bar corner.
- **FR-24 Control skins and visual grammar** — follows the shared visual
  grammar (`doc/ai/visual-grammar.md`), with the strip layout and
  multiple automation rings above. Continuous values are rotaries with a
  name + unit caption below; on/off booleans are checkboxes with caption
  below that dims when off; the limiter mode is a two-position sliding
  pill whose caption never dims (modality has no off state); limiter
  Character is a four-position stepped rotary selector captioned
  `Character` with no amber ring. Amber rings mark only the four
  automatable controls. TryHard's signature accent is
  violet (`#9b7ede`) on the shared dark base: it is used only for
  non-semantic panel identity chrome (title, stage headers, hover/focus
  styling) and never carries state meaning. Green means running/on and
  slate means off/rest; ice is unused (no hold state exists); red is
  reserved for faults and never marks clipping or limiting (both are
  intentional here). Captions are title case, units keep native casing,
  drawn strings are plain ASCII. The pre-shaper over-0 lamp (FR-31) is the
  fault-colour use on this panel.
- **FR-25 Clipper metering** — two real-time readouts on the Clipper
  stage, neither latched nor reset-based: (a) a **clip-duty bar** hanging
  downward from the top, 0–100 %, showing the fraction of samples clipped
  over a rolling window (~300 ms); (b) a continuous real-time
  **clip-depth / peak-reduction** numeric readout in dB, showing how far
  incoming peaks are reduced to reach the Clipper ceiling, smoothed
  over a rolling window (~300 ms, possibly slower for readability). Both
  fall to zero when the Clipper is untouched. No max-hold latch and no
  reset control.
- **FR-26 Limiter metering** — a **gain-reduction bar hanging downward
  from the top** (reads as reduction, not gain increase), in dB, with a
  numeric current gain-reduction readout in dB.
- **FR-27 Output peak meter** — a live output peak meter at the strip
  end, growing upward as level behaves: continuous peak bar with fast
  attack and slow release (~300 ms), plus a numeric hold maximum with
  click reset. It measures sample peak (dBFS) in Peak mode and true peak
  (dBTP) in True Peak mode. No loudness/LUFS meter exists.
- **FR-28 Side Trim on mono** — while the input bus is mono, the Side
  Trim rotary greys to alpha ≈ 0.35 and stops accepting clicks; its
  stored value is kept and the control becomes live again on a stereo
  bus. On a stereo bus it stays live regardless of content (FR-14).
- **FR-29 Panel zoom** — manual zoom control in the status-bar corner:
  75 / 100 / 125 / 150 / 200 %, default 100 % (native rendering, no
  transform). Zoom applies as a uniform whole-window transform to a child
  panel while the editor stays at identity; the grid, column clamps and
  visual grammar hold at every step; no auto-DPI guessing; the level
  persists with the session.
- **FR-30 No plots** — no transfer-curve, clipping, pumping, scope,
  spectrum or history plots exist in the panel.
- **FR-31 Pre-shaper over-0 lamp** — a single lamp sits in the Waveshaper
  column, anchored to its input (left) edge so it reads as a warning about
  the stages before it. It monitors sample peaks immediately after Global
  Gain and Side Trim, on the decoded L/R channels (mono: the single
  channel), and lights on any sample with `|x| > 0 dBFS` (exactly 0 dBFS
  does not trip it). It is armed only while the Waveshaper is enabled;
  with the Waveshaper OFF it is greyed/off. The lamp is red (the grammar's
  fault colour), captioned `Over 0 dB` with the action hint
  `Lower Gain/Side`, making clear the fix is upstream gain staging —
  Global Gain and/or Side Trim — not a control inside the Waveshaper. It
  stays lit for ~500 ms after the last over (auto-release, no click reset,
  no latch) and has no numeric or bar readout. The detector is
  feed-forward only and never alters the audio.

---

## 11. Open items and hand-off to the technical specification

The product contract above is complete. The questions below are technical
specification items (not open product requirements); the TS resolves each
one and records its decision in its decision log.

- **Third-party code and licence compatibility.** The plugin is AGPLv3
  (FR-8) and reuse-first: a third-party fragment may enter the codebase
  only if its licence is compatible with AGPLv3 and it carries mandatory
  attribution (provenance row, licence header, copyright holder, required
  licence text). **Attribution alone is not permission.** If a candidate
  source carries an incompatible licence (for example non-commercial or
  GPLv2-only terms), the TS flags the conflict before any code is
  written; the code does not enter the repository even with attribution.
  The TS records the chosen path: a different compatible source,
  an independent reimplementation from the behaviour, or an explicit
  owner ruling (for example seeking the author's permission). The same
  licence audit covers libraries and frameworks the plugin links.
  Reuse candidates to verify include LSP Plugins (LGPL-3.0) and
  Airwindows (licence to verify); the owner clones candidate
  repositories locally when source inspection or reuse needs them.
- **Mono / stereo bus handling** — the rule behind FR-14 and FR-28:
  confirm how the host exposes the main bus channel layout (mono vs
  stereo); Side Trim is greyed only on a mono bus; stereo buses stay live
  regardless of side content, with no no-side detector.
- **Waveshaper curve** — the exact smooth saturating curve family
  parameterised by Steepness (FR-16; a normalised tanh-like family is a
  candidate, not fixed); behaviour beyond +0 dBFS; symmetry/DC policy;
  proof of monotonicity, continuity in signal and in Steepness, the
  silence / +0 dBFS endpoints, and absence of hard corners or cliffs;
  per-sample CPU cost.
- **Clipper kernel** — the exact sine-knee shape, fixed ceiling level
  above 0 dBFS and tiny fixed width (FR-17), verifying the LSP Clipper
  sine-knee source and Airwindows clipping kernels for fit; proof that
  the ceiling never exceeds the clipper ceiling, signals below the knee
  are untouched, and the knee does not bend signal well below the
  ceiling; attribution if reused.
- **LSP Clipper link** — inspect LSP Clipper's link control (it appears
  to affect clipping): what it links, its semantics and whether it is
  reusable with attribution; confirm the limiter channel-link
  implementation for FR-19 and record whether any clipper channel link
  is warranted (FR-17 is per-channel independently today).
- **Limiter** — Peak and True Peak detectors, oversampling factor/filter,
  ceiling guarantee (including inter-sample peaks), channel-link
  implementation for the automatable 0–100 % control, attack/release
  behaviour, latency reporting (FR-4).
- **Oversampling / aliasing policy** — whether the Waveshaper, Clipper
  and Limiter run oversampled, the factor and filter, resulting latency
  and CPU cost on target hardware.
- **Metering mechanics** — exact rolling-window length for clip duty and
  the real-time clip-depth / peak-reduction readout, peak-meter
  ballistics and hold, the pre-shaper over-0 lamp hold (~500 ms) and
  its UI transport, and the lock-free audio-to-UI transport.
- **Host identity and parameter plumbing** — bundle ID
  (`org.yalp.tryhard`), manufacturer code, plugin code, parameter IDs and
  names, state serialisation version, automation smoothing/interpolation.
- **Panel implementation** — exact column grid and sizes, meter drawing,
  application of the violet signature palette and its rule in
  `doc/ai/visual-grammar.md`, zoom as a child-panel transform, ASCII
  string rendering; the grammar amendments for the strip layout and four
  automation rings.
