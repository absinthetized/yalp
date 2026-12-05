#!/usr/bin/env bash
# scripts/stage-linux-artifacts.sh — the ONLY sanctioned way Tier-2
# artifacts reach the pen / the Asahi box (owner ruling, doc/ai/backlog.md).
#
# WHAT: copies a plugin's lane-built Linux bundles from build/<preset>/
# into a desktop folder named by the commit sha, refuses stale or dirty
# builds, prunes older staging folders for that plugin, and writes a
# MANIFEST.txt + SHA256SUMS so the payload can be verified ON THE TARGET
# with no repo.
#
# WHY: hand-copying once shipped the wrong generation of binaries to a
# Tier-2 test (the folder said one thing, the .so embedded another).
# This script makes provenance part of the copy, not part of memory.
#
# USAGE:
#   scripts/stage-linux-artifacts.sh                    # makegain, arm64 (Asahi)
#   scripts/stage-linux-artifacts.sh --plugin NAME      # another plugin
#   scripts/stage-linux-artifacts.sh --x64              # amd64 lane artifacts
#   scripts/stage-linux-artifacts.sh --out DIR          # alternate destination
#
# REQUIREMENTS for a clean staging:
#   - HEAD is clean (no tracked modifications): a dirty tree cannot have
#     a trustworthy stamp, and the whole point is trustworthy artifacts;
#   - the lane artifacts exist and their embedded build stamp equals the
#     short sha of HEAD. Mismatch = a lane ran on different source: run
#     the lane again, don't hand-fix.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"

PLUGIN="makegain"
PRESET_DIR="build/linux-arm64"
ARCH_DIR="aarch64-linux"
ARCH_LABEL="aarch64-linux (Asahi / arm64 lane)"
OUT_DIR="${HOME}/Desktop"
while [ $# -gt 0 ]; do
    case "$1" in
        --plugin)
            shift
            PLUGIN="${1:-}"
            if [ -z "$PLUGIN" ]; then
                echo "stage: --plugin needs a name (a directory under plugins/)" >&2
                exit 2
            fi
            ;;
        --x64)
            PRESET_DIR="build/linux-x64"
            ARCH_DIR="x86_64-linux"
            ARCH_LABEL="x86_64-linux (amd64 lane, Rosetta - NOT for Asahi)"
            ;;
        --out)
            shift
            OUT_DIR="${1:-}"
            ;;
        *)
            echo "usage: $0 [--plugin NAME] [--x64] [--out DIR]" >&2
            exit 2
            ;;
    esac
    shift
done

# The plugin's own CMakeLists.txt carries both the artifact name and the
# version (project(VERSION) is the single version truth).
PLUGIN_DIR="plugins/${PLUGIN}"
if [ ! -f "${PLUGIN_DIR}/CMakeLists.txt" ]; then
    echo "stage: REFUSED - unknown plugin '${PLUGIN}' (no ${PLUGIN_DIR}/CMakeLists.txt)"
    exit 1
fi
product=$(grep -m1 -oE 'PRODUCT_NAME[[:space:]]+"[^"]+"' "${PLUGIN_DIR}/CMakeLists.txt" \
          | sed -E 's/.*"([^"]+)"$/\1/' || true)
if [ -z "${product:-}" ]; then
    echo "stage: REFUSED - cannot read PRODUCT_NAME from ${PLUGIN_DIR}/CMakeLists.txt"
    exit 1
fi

# --- provenance preconditions ----------------------------------------------
sha=$(git rev-parse --short HEAD)
if [ -n "$(git status --porcelain --untracked-files=no)" ]; then
    echo "stage: REFUSED - tracked modifications present; commit first."
    echo "       (an artifact without a trustworthy stamp is the bug this"
    echo "        script exists to prevent)"
    exit 1
fi

artefacts="$PRESET_DIR/plugins/${PLUGIN}/${product}_artefacts/Release"
vst3_so="$artefacts/VST3/${product}.vst3/Contents/$ARCH_DIR/${product}.so"
clap_so="$artefacts/CLAP/${product}.clap"

for f in "$vst3_so" "$clap_so"; do
    if [ ! -e "$f" ]; then
        echo "stage: REFUSED - lane artifact missing: $f"
        echo "       run scripts/docker-check.sh ${PRESET_DIR##*linux-} first"
        exit 1
    fi
done

# The stamp literal is compiled in as a standalone string (each plugin's
# CMake builds -D<PLUGIN>_BUILD_SHA="<sha>"); an exact-line match proves
# THIS .so was configured from THIS commit.
# NOTE: grep runs WITHOUT -q on purpose. Under `set -o pipefail` the early
# exit of -q closes the pipe, strings dies of SIGPIPE and the pipeline
# reports 141 even when the stamp matched - the guard would refuse every
# good artifact. Full read + /dev/null keeps the pipeline status honest.
for f in "$vst3_so" "$clap_so"; do
    if ! strings "$f" | grep -Fx "$sha" > /dev/null; then
        echo "stage: REFUSED - $f does not embed stamp '$sha'."
        echo "       The lane ran on other source. Re-run the lane at HEAD."
        exit 1
    fi
done

# --- payload ----------------------------------------------------------------
version=$(grep -m1 -oE 'VERSION [0-9]+\.[0-9]+\.[0-9]+' "${PLUGIN_DIR}/CMakeLists.txt" | awk '{print $2}')
# Same pipeline rule as the stamp check above: no -m1/-q on the strings
# side (early exit => SIGPIPE => pipefail swallows/duplicates the value);
# awk reads the whole stream and prints the first JUCE version it saw.
juce_out=$(strings "$vst3_so" | grep -oE 'JUCE v[0-9]+\.[0-9]+\.[0-9]+' | awk 'NR==1{print}')
juce=${juce_out:-JUCE unknown}

dest="$OUT_DIR/${PLUGIN}-linux-arts-$sha"
rm -rf "$dest"
mkdir -p "$dest"
cp -R "$artefacts/VST3/${product}.vst3" "$dest"/
cp -R "$clap_so" "$dest"/
if [ -d "${PLUGIN_DIR}/jsfx" ]; then
    cp -R "${PLUGIN_DIR}/jsfx" "$dest"/
fi

# One staging generation at a time, per plugin: a stale sibling folder is
# exactly how the wrong binaries got tested. Another plugin's folder is
# left alone.
if [ -d "$OUT_DIR" ]; then
    for d in "$OUT_DIR"/"${PLUGIN}"-linux-arts-*; do
        if [ -d "$d" ] && [ "$d" != "$dest" ]; then
            rm -rf "$d"
        fi
    done
fi

# --- verification data that travels with the folder --------------------------
cat > "$dest/MANIFEST.txt" <<EOF
${product} Linux artifacts
========================
plugin:   ${PLUGIN}
version:  ${version}
commit:   ${sha}
build:    ${juce}, ${ARCH_LABEL}, lane-produced
staged:   $(date -u '+%Y-%m-%d %H:%M UTC')
source:   ${artefacts#build/}

Verify ON THE TARGET (no repo needed):
  sha256sum -c SHA256SUMS
  strings ${product}.vst3/Contents/$ARCH_DIR/${product}.so | grep -F "$sha"
  strings ${product}.clap | grep -F "$sha"

Both greps must print the commit line above. A different line = wrong
folder or wrong copy: do not test it; restage from the lane.
EOF

(cd "$dest" && find . -type f ! -name SHA256SUMS -print0 | xargs -0 shasum -a 256 > SHA256SUMS)

echo "stage: OK - $dest"
echo "       ${PLUGIN} ${version}, commit $sha, $juce"
echo "       next: copy the folder to the pen; on the target run"
echo "       'sha256sum -c SHA256SUMS' and the two strings checks (MANIFEST)."
