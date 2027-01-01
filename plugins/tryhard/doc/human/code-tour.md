# TryHard codebase tour — for the JUCE-newcomer

> Goal: a musician-programmer who knows C++ but has never seen JUCE (or
> any plugin format) can read this plugin and know where things happen,
> *without* prior framework knowledge. Kept current with the code
> (AGENTS.md rule 7). The behavioural contract is
> [`TryHard_FR.md`](TryHard_FR.md); the technical spec is
> [`TryHard_TS-v0.1.md`](../ai/TryHard_TS-v0.1.md).

## The one shock: **there is no `main()`**

A plugin is a *library the DAW loads*. The host owns the process, the
event loop and the audio devices. Our binary is a dynamic library
exposing a tiny format-specific ABI (VST3, CLAP or AU). JUCE ships that
ABI glue for every format and needs exactly **one function from our
code**:

```
createPluginFilter()            ← in src/plugin/TryHardProcessor.cpp
```

The generated wrapper(s) call this factory once per loaded instance,
get our `TryHardProcessor` object back, and drive its virtual methods
for the rest of the plugin's life:

```
host (DAW) ──loads──▶ VST3/CLAP/AU wrapper (JUCE-generated)
                           │ calls createPluginFilter()
                           ▼
                    TryHardProcessor ──▶ (createEditor) ──▶ TryHardEditor
                    (audio thread)             │                (UI thread)
                                               ▼
                                         build-stamp shell

audio thread inside TryHardProcessor::processBlock:
  APVTS atomics ──readSnapshot()──▶ ParamSnapshot
                                      │
                                      ▼
  buffer ──▶ Chain::process ──▶ GainStage (Global Gain, Side Trim)
                                      │
                                      ▼
                                  PeakLimiter (lookahead, release, link)
                                      │
                                      ▼
                                  final clamp at ceiling ──▶ MeterBank
                                      │                        │
                                      ▼                        ▼
                                 output buffer       atomic meter readouts
                                                     (UI reads lock-free)
```

The build system (`juce_add_plugin`) produces one bundle per format
from the same compiled processor; `clap_juce_extensions_plugin` layers
the CLAP wrapper on top of the same code.

## File map

| Path | Role |
|---|---|
| `CMakeLists.txt` | Plugin target `TryHard`, identity metadata, build stamp `TRYHARD_BUILD_SHA`, formats VST3 + AU (CLAP via the extension), compile definitions, `tryhard_tests`, `tryhard_plugin_tests`, ctest entries `tryhard.*`, `tryhard_dev` lane target. The root `CMakeLists.txt` adds `plugins/tryhard`. |
| `src/plugin/TryHardProcessor.h/.cpp` | The host-facing `AudioProcessor`: owns the APVTS parameter tree and the DSP `Chain`, reads parameter atomics per block, prepares the chain and reports latency in `prepareToPlay`, runs the chain in `processBlock`, keeps host bypass bit-exact in `processBlockBypassed`, reads/writes state version 1, exposes lock-free meter accessors and `getBuildStamp()`, and defines `createPluginFilter()` at the bottom. |
| `src/plugin/parameters.h/.cpp` | Single parameter table from TS §5: ten parameter IDs, names, types, ranges, defaults, units, choice lists and automation flags; `createParameterLayout()` feeds the APVTS. |
| `src/plugin/state.h/.cpp` | Session state codec v1: stamps `stateVersion = 1` on the APVTS `ValueTree`, serializes to JUCE's binary-XML blob, and strictly validates root tag plus version on load. |
| `src/dsp/constants.h` | DSP constants in one place: smoothing and lookahead times, meter release and display floor, default ceiling/release/link/character values, snap epsilons, magnitude guard. |
| `src/dsp/smoother.h` | Header-only `OnePoleSmoother`: per-sample one-pole glide, target, exact snap on epsilon, settled check. |
| `src/dsp/gain_stage.h/.cpp` | `GainStage`: Global Gain linear gain and stereo M/S Side Trim matrix with 20 ms smoothing, mono-inert side path, double-precision matrix arithmetic. |
| `src/dsp/limiter.h/.cpp` | `PeakLimiter`: lookahead ring buffers, linear-in-dB preview attack ramps, dB-domain release curve with Character exponent, smoothed Release time and link blend, ceiling-change window recompute, final gain application. |
| `src/dsp/meters.h/.cpp` | `MeterBank`: gain-reduction and output-peak detectors (instant attack, 300 ms dB release), numeric peak hold and lock-free atomic readouts. |
| `src/dsp/chain.h/.cpp` | `Chain`: fixed DSP path Global Gain → Side Trim → Peak limiter → final clamp → meters; `ParamSnapshot`, sub-block splitting, prepare/reset, latency and meter pass-through. |
| `src/ui/TryHardEditor.h/.cpp` | Minimal editor shell that paints `TryHard v<version> / <short-sha>`. The full 780×340 panel, meters and zoom transform are not in this build. |
| `tests/dsp/framework_sanity.cpp` | Catch2 placeholder for the JUCE-free `tryhard_tests` target (sanitizer lane). |
| `tests/dsp/smoother_test.cpp` | `tryhard.smoother`: one-pole law, snap behavior, monotonicity and sample-rate scaling. |
| `tests/dsp/gain_stage_test.cpp` | `tryhard.gain`: Global Gain and Side Trim formulas, smoothing, mono inertness and chunk invariance. |
| `tests/dsp/limiter_test.cpp` | `tryhard.limiter`: latency, ceiling, preview attack, release curve and Character, link, ceiling change, determinism. |
| `tests/dsp/meters_test.cpp` | `tryhard.meters`: gain-reduction and output-peak ballistics, hold reset/mode switch, lock-free reads. |
| `tests/dsp/chain_test.cpp` | `tryhard.chain`: path ordering, default snapshot, oversized blocks, reset and rapid-change stress. |
| `tests/plugin/plumbing_test.cpp` | Identity, parameter metadata/types/defaults, state round-trip/default reset/rejection tests. |
| `tests/plugin/buses_bypass_test.cpp` | Mono/stereo bus acceptance/rejection and host bypass bit-exactness tests. |
| `tests/plugin/dsp_wiring_test.cpp` | `tryhard.wiring`: processor latency, gain/trim/limiter path, mono/stereo bus behavior, state-load reset, block splitting, meter accessors and bypass isolation. |

## How the build folds together (CMakeLists.txt orientation)

`juce_add_plugin(...)` creates the shared plugin code target plus one
bundle per format listed in `FORMATS`. The identity keys
(`PRODUCT_NAME`, `BUNDLE_ID`, `PLUGIN_MANUFACTURER_CODE`, `PLUGIN_CODE`)
are what the host reads from the bundle manifest; they must stay
stable across builds. `clap_juce_extensions_plugin(...)` adds the CLAP
wrapper for the same processor — do not list `CLAP` in `FORMATS`.
`COPY_PLUGIN_AFTER_BUILD` copies fresh bundles into the user's plug-in
folders on macOS.

The build stamp (`TRYHARD_BUILD_SHA`) comes from git at configure time
(short HEAD sha, with `+dirty` for modified tracked files; `"unknown"`
outside a checkout). It is compiled into the processor and shown in the
editor shell so a loaded binary can be identified.

Tests have two targets: `tryhard_tests` is the JUCE-free Catch2 lane
(home of the DSP tests and `src/dsp/*.cpp`, built with ASan/UBSan when
`KIT_SANITIZERS` is on) and `tryhard_plugin_tests` links the plugin code
for JUCE-side parameter/state/bus/bypass and DSP wiring checks. CTest
names are prefixed `tryhard.` so `ctest -R '^tryhard\.'` selects this
plugin's suite. All source, header, test and CMake files carry an SPDX
`AGPL-3.0-or-later` header.

## Where the non-obvious JUCE lessons live

- **APVTS state shape**: `apvts.copyState()` serializes the parameter
  tree as `<STATE stateVersion="1">` with one `<PARAM id="..." value="..."/>`
  child per parameter. APVTS inserts those children in sorted
  `std::map` order; the `ValueTree` itself preserves insertion order, so
  state tests match children by `id`, not by position.
- **Bypass is the host's job**: `getBypassParameter()` returns `nullptr`
  and there is no bypass parameter in the layout. With one same-size
  main input/output bus JUCE passes one in-place buffer, so
  `processBlockBypassed` doing nothing to the samples is the exact
  bit-for-bit copy (no stage, limiter, resampler, clamp or meter update).
- **Parameter version hints**: every `ParameterID` carries version hint
  `1`. Hosts use it to decide whether old automation lanes still match;
  incompatible range/meaning changes bump that hint.
- **Log release control**: `Release` uses `setSkewForCentre(100.0)` so
  the musical midpoint (100 ms) sits at normalized 0.5 over 10–1000 ms.
- **All-or-nothing state load**: `state::decode` validates the root tag
  and `stateVersion` before the processor calls
  `apvts.replaceState`, so a bad blob leaves the current parameters
  untouched. An accepted load sets `dspResetPending_`; the next
  `processBlock` consumes it and snaps the chain.
- **Audio thread contract**: `prepareToPlay` allocates all DSP memory
  (chain rings, scratch vectors, meter atomics). `processBlock` reads
  APVTS raw atomics into a plain `ParamSnapshot`, runs `Chain::process`
  in place, and never allocates or locks. Host-to-audio handoffs
  (mono-bus flag, state-load reset) are atomics.
- **Meters across threads**: `MeterBank` keeps detector state on the
  audio thread and publishes three atomic floats (`gainReduction`,
  `outputPeakBar`, `outputPeakHold`) at the end of each block; the reset
  request is an atomic flag consumed at block start.
- **Build stamp macros**: `JucePlugin_VersionString` derives from
  `project(TryHard VERSION ...)` in the plugin `CMakeLists.txt`;
  `TRYHARD_BUILD_SHA` is a private compile definition on the plugin
  target.

## Going deeper (official docs)

- JUCE AudioProcessor class reference: <https://docs.juce.com/master/classAudioProcessor.html>
- JUCE AudioProcessorValueTreeState: <https://docs.juce.com/master/classAudioProcessorValueTreeState.html>
- CLAP format: <https://cleveraudio.org/>
