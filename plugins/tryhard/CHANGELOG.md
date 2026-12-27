# Changelog — TryHard

One section per tag (`doc/ai/release-model.md`). Entries are drafted
in advance by the agent; the owner validates them (strikes, retunes)
and freezes the section at the tag commit. Entries carry only facts
(what appears, changes, disappears for the *user*) — rationale and
process live in the ledgers (`doc/ai/`), not here.

## v0.1.0

### Added

- **TryHard** plugin shell builds and loads in hosts as VST3, CLAP and
  AU from one shared code target (JUCE 9.0.5; CLAP via
  clap-juce-extensions; automatic install into the user's plug-in
  folders on macOS).
- Host identity: product name **TryHard**, company **yalp authors**,
  bundle ID `org.yalp.tryhard`, manufacturer code `Yalp`, plug-in code
  `TryH`, CLAP ID `org.yalp.tryhard` with feature `audio-effect`.
- Ten host parameters: **Global Gain**, **Side Trim**, **Waveshaper**,
  **Steepness**, **Clipper**, **Mode**, **Ceiling**, **Release**,
  **Link** and **Zoom**, with the ranges, defaults, labels and
  automation flags of the TryHard contract. Global Gain, Side Trim,
  Steepness and Link are automatable; the other six parameters are not.
- Session state version 1 persists all ten parameters (including Zoom).
  State blobs with a missing or unknown version, a wrong root tag or
  malformed bytes are ignored, leaving the loaded parameters unchanged.
- Mono and stereo main buses; no aux, sidechain or MIDI buses.
- Host bypass passes audio through bit-exact, with no internal bypass
  parameter.
- Minimal editor shell showing the build stamp
  (`TryHard v<version> / <short-sha>`).
- Catch2 test targets `tryhard_tests` (framework-free lane with
  sanitizers) and `tryhard_plugin_tests` (parameter metadata, state,
  buses, host bypass); `tryhard_dev` builds all formats and tests;
  `scripts/check-all.sh --plugin tryhard` runs the lane.
- AGPLv3/SPDX headers on every source, header, test and build file.
- Documentation: TryHard code tour, release table and this changelog;
  docs-map and build-guide pointers.

### Notes

- Audio passes through the processor unchanged: the gain, waveshaper,
  clipper and limiter stages and the control panel are not part of
  this release.
