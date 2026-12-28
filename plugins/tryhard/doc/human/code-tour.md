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
```

The build system (`juce_add_plugin`) produces one bundle per format
from the same compiled processor; `clap_juce_extensions_plugin` layers
the CLAP wrapper on top of the same code.

## File map

| Path | Role |
|---|---|
| `CMakeLists.txt` | Plugin target `TryHard`, identity metadata, build stamp `TRYHARD_BUILD_SHA`, formats VST3 + AU (CLAP via the extension), compile definitions, `tryhard_tests`, `tryhard_plugin_tests`, ctest entries `tryhard.*`, `tryhard_dev` lane target. The root `CMakeLists.txt` adds `plugins/tryhard`. |
| `src/plugin/TryHardProcessor.h/.cpp` | The host-facing `AudioProcessor`: owns the APVTS parameter tree, read/writes state version 1, accepts mono→mono and stereo→stereo main buses, leaves the audio untouched in `processBlock` and bit-exact in `processBlockBypassed`, exposes `getBuildStamp()`, and defines `createPluginFilter()` at the bottom. |
| `src/plugin/parameters.h/.cpp` | Single parameter table from TS §5: ten parameter IDs, names, types, ranges, defaults, units, choice lists and automation flags; `createParameterLayout()` feeds the APVTS. |
| `src/plugin/state.h/.cpp` | Session state codec v1: stamps `stateVersion = 1` on the APVTS `ValueTree`, serializes to JUCE's binary-XML blob, and strictly validates root tag plus version on load. |
| `src/ui/TryHardEditor.h/.cpp` | Minimal editor shell that paints `TryHard v<version> / <short-sha>`. The full 780×340 panel, meters and zoom transform are not in this build. |
| `tests/dsp/framework_sanity.cpp` | Catch2 placeholder for the JUCE-free `tryhard_tests` target (sanitizer lane). |
| `tests/plugin/plumbing_test.cpp` | Identity, parameter metadata/types/defaults, state round-trip/default reset/rejection tests. |
| `tests/plugin/buses_bypass_test.cpp` | Mono/stereo bus acceptance/rejection, host bypass bit-exactness and current pass-through tests. |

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
(home of the DSP tests, built with ASan/UBSan when `KIT_SANITIZERS` is
on) and `tryhard_plugin_tests` links the plugin code for JUCE-side
parameter/state/bus/bypass checks. CTest names are prefixed `tryhard.`
so `ctest -R '^tryhard\.'` selects this plugin's suite. All source,
header, test and CMake files carry an SPDX `AGPL-3.0-or-later` header.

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
  untouched.
- **Build stamp macros**: `JucePlugin_VersionString` derives from
  `project(TryHard VERSION ...)` in the plugin `CMakeLists.txt`;
  `TRYHARD_BUILD_SHA` is a private compile definition on the plugin
  target.

## Going deeper (official docs)

- JUCE AudioProcessor class reference: <https://docs.juce.com/master/classAudioProcessor.html>
- JUCE AudioProcessorValueTreeState: <https://docs.juce.com/master/classAudioProcessorValueTreeState.html>
- CLAP format: <https://cleveraudio.org/>
