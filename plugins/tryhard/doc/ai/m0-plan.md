# TryHard M0 Implementation Plan — scaffold, identity, plumbing

> **Audience: AI/owner process material** — milestone plan and checkpoint
> ledger. Humans: start at the docs map.
>
> v1 — 2026-12-27. Branch **`tryhard-m0`**, base **`main@528f2a3`**
> (merged `TryHard_TS-v0.1.md`). Commit policy per `AGENTS.md`: plan
> approved by the owner before coding; source commits keep the per-commit
> eyeball gate; docs-only commits may land directly; red/green per rule 8.

## Goal (TS §8 M0)

A first TryHard plugin skeleton that builds in VST3, CLAP and AU on the
macOS preset, loads with the frozen host identity, exposes the ten
parameter definitions, persists them through state version 1, supports
mono and stereo main buses, and passes host bypass bit-exact. No DSP
stages, no panel, no meters.

### Exit criteria (TS §8 M0, mapped to FR)

- CMake build of `TryHard` VST3 + CLAP + AU in the `macos` preset;
  artifacts auto-install on macOS.
- Host identity: `PRODUCT_NAME TryHard`, `COMPANY_NAME yalp authors`,
  `BUNDLE_ID org.yalp.tryhard`, `PLUGIN_MANUFACTURER_CODE Yalp`,
  `PLUGIN_CODE TryH`, `CLAP_ID org.yalp.tryhard`, `CLAP_FEATURES
  audio-effect`; build stamp `TRYHARD_BUILD_SHA` compiled in (short sha,
  `unknown` outside a checkout); version truth `project(TryHard VERSION
  0.1.0)` (FR-5, FR-6, FR-8).
- Ten parameters with IDs, types, ranges, defaults, units/labels and
  automation flags exactly as TS §5 (FR-11, FR-21 metadata): four
  automatable (`global_gain`, `side_trim`, `ws_steepness`, `lim_link`),
  six non-automatable (`ws_enable`, `clip_enable`, `lim_mode`,
  `lim_ceiling`, `lim_release`, `zoom`).
- State version 1: `getStateInformation` writes the APVTS value tree with
  `stateVersion = 1`; `setStateInformation` validates the version and
  applies all ten parameters (including `zoom`); unknown or missing
  version leaves the current state untouched; malformed input leaves the
  current state untouched (FR-3).
- Buses: one main input and one main output, mono→mono and stereo→stereo
  accepted, every other layout rejected; no aux, sidechain or MIDI buses
  (FR-22).
- Host bypass: `processBlockBypassed` copies input to output bit-exact,
  no internal bypass control, `getBypassParameter() == nullptr` (FR-10).
- Test scaffold: Catch2 `tryhard_tests` (JUCE-free placeholder) and
  `tryhard_plugin_tests` (JUCE-linked plumbing tests); ctest names
  `tryhard.framework`, `tryhard.identity`, `tryhard.parameters`,
  `tryhard.state`, `tryhard.buses`, `tryhard.bypass`; `tryhard_dev` builds
  all three formats + both test targets;
  `scripts/check-all.sh --plugin tryhard` selects the lane.
- SPDX `AGPL-3.0-or-later` headers on every new source, header, test and
  CMake file; root AGPLv3 licence notice referenced in the docs.
- Initial docs: `plugins/tryhard/CHANGELOG.md` (`## v0.1.0`),
  `plugins/tryhard/doc/ai/release-table.md`, `plugins/tryhard/doc/human/
  code-tour.md` (M0 file map + entry-point chain, rule 7); root README,
  `doc/ai/README.md` and `doc/human/build.md` pointers updated.

Version at exit: `0.1.0` (owner tag `tryhard-v0.1.0`; tags are
owner-only and not created by the agent).

## Scope

Deliverables (paths under `plugins/tryhard/` unless noted):

| Path | M0 contents |
|---|---|
| `CMakeLists.txt` | `project(TryHard VERSION 0.1.0)`, build stamp, `juce_add_plugin` identity/formats, CLAP extension, warnings, `tryhard_tests`, `tryhard_plugin_tests`, ctest names, `tryhard_dev`; root `CMakeLists.txt` adds the subdirectory |
| `src/plugin/parameters.{h,cpp}` | Single parameter table (IDs, types, ranges, defaults, units/labels, automation, choice labels) + APVTS layout builder |
| `src/plugin/state.{h,cpp}` | State version 1 codec: stamp `stateVersion = 1`, binary XML encode/decode, version validation |
| `src/plugin/TryHardProcessor.{h,cpp}` | Host-facing processor: APVTS owner, state read/write, mono/stereo buses, host bypass copy, `createPluginFilter`; `processBlock` is a no-DSP pass-through in M0 |
| `src/ui/TryHardEditor.{h,cpp}` | Minimal editor shell showing build stamp (`TryHard v0.1.0 / <sha>`); full panel is M4 |
| `tests/dsp/framework_sanity.cpp` | Catch2 toolchain placeholder (JUCE-free target) |
| `tests/plugin/plumbing_test.cpp` | Parameter metadata/defaults + state round-trip/version tests |
| `tests/plugin/buses_bypass_test.cpp` | Bus layout acceptance/rejection + host bypass bit-exact tests |
| `CHANGELOG.md`, `doc/ai/release-table.md`, `doc/human/code-tour.md` | Initial docs |

Explicit non-goals of M0:

- No DSP stages, smoothers, limiter, oversampling or latency reporting
  (M1–M3): `processBlock` leaves audio untouched; parameters are stored
  and persisted but not applied yet.
- No panel controls, meters, over-0 lamp, zoom transform or 30 Hz poll
  (M4): only the minimal editor shell with the build stamp.
- No changes to the frozen FR or TS; no dependency pin changes; no
  `libs/dsp` changes; no new third-party code (§2.4 provenance table
  stays empty).
- No tag, push, PR or merge from the agent (owner-only).

## Test assertions (owner review before GREEN)

All plugin tests construct `TryHardProcessor` directly and drive the
public APVTS/processor API; assertions are exact for IDs/defaults/flags
and tolerance-based for float values.

**`tryhard.parameters`** (`tests/plugin/plumbing_test.cpp`):

1. APVTS exposes exactly ten parameters, IDs in TS §5 order:
   `global_gain`, `side_trim`, `ws_enable`, `ws_steepness`,
   `clip_enable`, `lim_mode`, `lim_ceiling`, `lim_release`, `lim_link`,
   `zoom`.
2. Display names match TS §5: `Global Gain`, `Side Trim`, `Waveshaper`,
   `Steepness`, `Clipper`, `Mode`, `Ceiling`, `Release`, `Link`, `Zoom`;
   units/labels where present (`dB`, `dB`, `%`, `dBFS`, `ms`, `%`).
3. Ranges/endpoints and steps: `global_gain` [-24, 24] step 0.01;
   `side_trim` [-3, 3] step 0.01; `ws_steepness` [0, 100] step 0.1;
   `lim_ceiling` [-3, 0] step 0.01; `lim_release` [10, 1000] with 100 at
   normalized 0.5 (log mapping); `lim_link` [0, 100] step 0.1.
4. Choices: `lim_mode` = {Peak, True Peak} default index 0;
   `zoom` = {75%, 100%, 125%, 150%, 200%} default index 1.
5. Booleans `ws_enable`, `clip_enable` default false.
6. Defaults for all ten (FR-11): `global_gain` 0, `side_trim` 0,
   `ws_enable` off, `ws_steepness` 0, `clip_enable` off, `lim_mode` 0,
   `lim_ceiling` 0, `lim_release` 100, `lim_link` 100, `zoom` 1.
7. Automation flags: only `global_gain`, `side_trim`, `ws_steepness`,
   `lim_link` are automatable; the other six are not.
8. Parameter types: six `AudioParameterFloat` (`global_gain`,
   `side_trim`, `ws_steepness`, `lim_ceiling`, `lim_release`,
   `lim_link`), two `AudioParameterBool` (`ws_enable`, `clip_enable`),
   two `AudioParameterChoice` (`lim_mode`, `zoom`) — same count check
   from owner review: the toggles cannot be plain 0–1 floats.

**`tryhard.identity`** (`tests/plugin/plumbing_test.cpp`):

1. `getName() == "TryHard"`, `hasEditor() == true`, no MIDI, no tail,
   one program.
2. `TryHardProcessor::getBuildStamp()` has the shape
   `TryHard v<version> / <sha>` (non-empty stamp, `" / "` separator,
   non-empty sha part).

**`tryhard.state`** (`tests/plugin/plumbing_test.cpp`):

1. Round-trip: set all ten parameters to non-default values, call
   `getStateInformation`, load the blob into a fresh processor, assert
   all ten values match; the saved XML root has `stateVersion = 1` and
   only parameter children (ten children).
2. Default state resets a non-default target: fill a processor with
   non-default values, load the default blob, assert all ten return to
   their defaults.
3. Unknown version (`stateVersion = 2`), missing `stateVersion`, a valid
   XML tree with a wrong root tag (`NOT_STATE`) and garbage/non-XML
   blobs are ignored: the processor retains every current parameter
   value.

**`tryhard.buses`** (`tests/plugin/buses_bypass_test.cpp`):

1. One input bus (`Input`) and one output bus (`Output`), both stereo by
   default.
2. `isBusesLayoutSupported`: mono→mono true, stereo→stereo true;
   mono→stereo, stereo→mono, 5.1→5.1, disabled bus and no-bus layouts
   false.
3. No aux/sidechain buses exist.

**`tryhard.bypass`** (`tests/plugin/buses_bypass_test.cpp`):

1. `getBypassParameter() == nullptr` and no parameter list entry is a
   bypass control.
2. For mono and stereo buffers filled with deterministic arbitrary float
   bit patterns (including ±0, subnormal, large and normal musical
   values), `processBlockBypassed` leaves every input sample bit-exact
   in the output buffer (compared as raw 32-bit patterns, not `==`).
   Layout failure in the RED scaffold is non-fatal so the bit-exact
   check still runs and fails in RED.
3. M0 pass-through: `processBlock` leaves the same buffers untouched
   until M1 adds DSP stages.

**`tryhard.framework`** (`tests/dsp/framework_sanity.cpp`): Catch2
placeholder proving the JUCE-free target and sanitizer lane run.

**Conscious manual coverage gaps:** bundle metadata (`BUNDLE_ID`,
manufacturer code `Yalp`, plugin code `TryH`, CLAP ID/features) and the
compiled build stamp in the binaries are verified by `strings`/plist
checks and the owner's host load; the editor's visual stamp rendering is
checked in the host. `getName()` and the build-stamp string itself are
covered by `tryhard.identity` to catch CMake/define typos early.

## Commit breakdown

| # | Commit | Contents | Checkpoint |
|---|---|---|---|
| C1 | `docs: TryHard M0 implementation plan` | this file only (docs-only) | owner approves this plan before any source edit |
| C2 | `tryhard: RED — M0 plumbing tests and compiling scaffold` | root `CMakeLists.txt` subdir; `plugins/tryhard/CMakeLists.txt`; compiling stubs for parameters/state/processor/editor; `tests/dsp/framework_sanity.cpp`; `tests/plugin/plumbing_test.cpp`; `tests/plugin/buses_bypass_test.cpp`; SPDX headers | build succeeds; `tryhard.framework` passes; `tryhard.identity`, `tryhard.parameters`, `tryhard.state`, `tryhard.buses`, `tryhard.bypass` fail as expected (failing summary/output quoted in the commit message) |
| C3 | `tryhard: GREEN — identity, parameter table, state v1, buses, host bypass` | real `parameters`, `state`, `TryHardProcessor` implementation; editor shell; same tests pass | `./scripts/check-all.sh --plugin tryhard` (`macos` + `macos-sanitize`) ALL GREEN, six `tryhard.*` ctest entries pass; built bundles present at the documented artifact paths with identity strings visible |
| C4 | `docs: TryHard M0 docs — CHANGELOG, release table, code tour, docs map` | `CHANGELOG.md` v0.1.0; `doc/ai/release-table.md`; `doc/human/code-tour.md`; root `README.md`, `doc/ai/README.md`, `doc/human/build.md` pointers (snapshot hygiene scan over human-doc diff) | `./scripts/check-version.sh tryhard` OK; `./scripts/check-all.sh --plugin tryhard` still ALL GREEN; human-doc diff scanned for history markers |

## Checkpoints / commands

- Plan approval (owner): before C2.
- RED checkpoint (C2): `./scripts/check-all.sh --plugin tryhard` — build
  OK, expected test failures quoted.
- GREEN checkpoint (C3): `./scripts/check-all.sh --plugin tryhard` —
  ALL GREEN (both presets); confirm artifacts:
  `build/macos/plugins/tryhard/TryHard_artefacts/Release/VST3/TryHard.vst3`,
  `.../CLAP/TryHard.clap`, `.../AU/TryHard.component`, and identity via
  `strings`/plist check (`org.yalp.tryhard`, `Yalp`, `TryH`, version
  `0.1.0`, build sha).
- Version gate (after C4): `./scripts/check-version.sh tryhard` reports
  OK (`cmake 0.1.0 = changelog v0.1.0`, untagged).
- Owner manual host check (Tier 2, per milestone exit): load
  VST3/CLAP/AU in Reaper (macOS), confirm plugin name/identity, stereo
  default and mono layout accepted, editor shell shows the build stamp;
  host bypass passes audio unchanged. Linux container lane is
  owner-run/pre-PR where needed; macOS preset is the M0 exit criterion.
- Tag `tryhard-v0.1.0` and PR/merge are owner-only after checkpoints go
  green.

## Post-exit addendum (2026-12-28)

- **Owner host check (Tier 2):** the macOS CLAP loads in Reaper, the
  parameter system works, and values reload correctly in a new session.
- **No tag cut:** per the 2026-12-28 ruling (`doc/ai/decisions.md`),
  TryHard development is untagged until the release milestone — no
  `tryhard-v0.1.0` tag and no version bump; the C4 `CHANGELOG.md` was
  deleted with the TS amendment, and the "Tag `tryhard-v0.1.0`" line
  above is superseded.
- **Multiarch:** Linux arm64 lane ran green at M0 (configure, build,
  ctest, sanitizer preset); first x64 lane at M1.
