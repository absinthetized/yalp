#!/usr/bin/env bash
# scripts/check-version.sh — version-truth gate (tier 1, runs first).
#
# WHAT: compares the three places a plugin's version number appears —
#   1. plugins/<plugin>/CMakeLists.txt  project(VERSION x.y.z) ← the
#      single source of truth (JUCE derives JucePlugin_VersionString +
#      bundle metadata from it, so the GUI/binary follow automatically);
#   2. plugins/<plugin>/CHANGELOG.md    top "## vX.Y.Z" heading ← the
#      release section (optional before the plugin's first tag; a
#      tagged HEAD without the file is an ERROR);
#   3. the git tag on HEAD, when there is one                    ← the owner's cut.
#
# Plugin scope: tags are per plugin (`makegain-v0.3.1`). An optional
# plugin argument checks one plugin; without an argument every directory
# under plugins/ is checked (what scripts/docker-check.sh runs). The
# pre-move `vX.Y.Z` tags belong to MakeGain and are still accepted when
# no `makegain-v*` tag is on HEAD or reachable.
#
# WHEN: invoked by scripts/docker-check.sh before any container starts
# (fail fast: no 20-minute lane on a version mismatch), and by hand
# before a tag.
#
# SEVERITY: a tagged HEAD is a release — any mismatch is an ERROR
# (exit 1). An untagged HEAD is normal development (including the
# release PR that bumps the version before the tag exists) — mismatches
# are WARNINGS (exit 0) so drift is visible without blocking work.
#
# This script is not a bumper: bumps stay deliberate one-line edits the
# owner reviews. See doc/ai/backlog.md for the design ruling.

set -euo pipefail

repo_root=$(cd "$(dirname "$0")/.." && pwd)
cd "$repo_root"

if [ "$#" -gt 1 ]; then
    echo "usage: $0 [plugin]" >&2
    exit 2
fi

# One plugin, or every plugin that has a CMakeLists.txt. The names are
# directory names under plugins/ (lowercase by convention: `makegain`).
plugin_list() {
    if [ "$#" -gt 0 ]; then
        printf '%s\n' "$1"
        return
    fi
    find plugins -mindepth 2 -maxdepth 2 -name CMakeLists.txt -print \
        | sed 's|^plugins/||; s|/CMakeLists.txt$||' | sort
}

# check_plugin <name> — prints one summary line, returns 1 on a failure
# that should fail the gate.
check_plugin() {
    local plugin="$1"
    local plugin_dir="plugins/${plugin}"

    if [ ! -f "${plugin_dir}/CMakeLists.txt" ]; then
        echo "VERSION GATE [${plugin}]: FAIL — no ${plugin_dir}/CMakeLists.txt (unknown plugin?)"
        return 1
    fi

    # 1. CMake version. First three-component "VERSION x.y.z" after the
    #    project() call — cmake_minimum_required(VERSION 3.24) is two-
    #    component and does not match this pattern.
    local cmake_ver
    cmake_ver=$(grep -m1 -oE 'VERSION [0-9]+\.[0-9]+\.[0-9]+' "${plugin_dir}/CMakeLists.txt" \
                | awk '{print $2}' || true)
    if [ -z "${cmake_ver:-}" ]; then
        echo "VERSION GATE [${plugin}]: FAIL — cannot read project(VERSION) from ${plugin_dir}/CMakeLists.txt"
        return 1
    fi

    # 2. Top CHANGELOG section heading ("## v0.2.1"). Absent until a
    #    plugin's first tag (release-model.md §CHANGELOG); only read it
    #    when it exists so an untagged plugin does not trip grep.
    local changelog_ver=""
    if [ -f "${plugin_dir}/CHANGELOG.md" ]; then
        changelog_ver=$(grep -m1 -oE '^## v[0-9]+\.[0-9]+\.[0-9]+' "${plugin_dir}/CHANGELOG.md" \
                        | sed 's/^## v//' || true)
    fi

    # 3. Tag state — per-plugin prefix. `git tag --points-at HEAD`
    #    succeeds with an empty list when HEAD is untagged.
    local head_tag last_tag
    head_tag=$(git tag --points-at HEAD \
               | grep -E "^${plugin}-v[0-9]+\.[0-9]+\.[0-9]+$" | head -1 || true)
    if [ -z "${head_tag}" ] && [ "${plugin}" = "makegain" ]; then
        # Legacy pre-move tags (v0.x.y) are MakeGain's history.
        head_tag=$(git tag --points-at HEAD \
                   | grep -E '^v[0-9]+\.[0-9]+\.[0-9]+$' | head -1 || true)
    fi

    # Nearest reachable tag for this plugin; MakeGain falls back to the
    # legacy scheme only until its first `makegain-v*` tag exists.
    last_tag=$(git describe --tags --match "${plugin}-v*" --abbrev=0 2>/dev/null || true)
    if [ -z "${last_tag}" ] && [ "${plugin}" = "makegain" ]; then
        last_tag=$(git describe --tags --match 'v*' --abbrev=0 2>/dev/null || true)
    fi

    # Strip the prefix so only x.y.z remains (handles both schemes).
    local head_ver="${head_tag#${plugin}-v}"
    local last_ver="${last_tag#${plugin}-v}"
    head_ver="${head_ver#v}"
    last_ver="${last_ver#v}"

    local fail=0
    if [ -n "${head_tag}" ]; then
        # Release state: everything must agree.
        if [ "${cmake_ver}" != "${head_ver}" ]; then
            echo "VERSION GATE [${plugin}]: FAIL — tag ${head_tag} but CMakeLists says ${cmake_ver}"
            fail=1
        fi
        if [ ! -f "${plugin_dir}/CHANGELOG.md" ]; then
            echo "VERSION GATE [${plugin}]: FAIL — tag ${head_tag} but ${plugin_dir}/CHANGELOG.md is missing"
            fail=1
        elif [ -n "${changelog_ver}" ] && [ "${changelog_ver}" != "${head_ver}" ]; then
            echo "VERSION GATE [${plugin}]: FAIL — tag ${head_tag} but CHANGELOG top section is v${changelog_ver}"
            fail=1
        fi
        [ "${fail}" -eq 0 ] && echo "VERSION GATE [${plugin}]: OK — cmake ${cmake_ver} = changelog v${changelog_ver:-?} = tag ${head_tag}"
    else
        # Development state: report, never block.
        if [ -n "${changelog_ver}" ] && [ "${changelog_ver}" != "${cmake_ver}" ]; then
            echo "VERSION GATE [${plugin}]: WARN — CMake ${cmake_ver} but CHANGELOG top section is v${changelog_ver} (bump pending?)"
        fi
        echo "VERSION GATE [${plugin}]: OK — cmake ${cmake_ver}, changelog ${changelog_ver:+v}${changelog_ver:-none}, untagged${last_ver:+ (last tag ${last_tag})}"
    fi

    return "${fail}"
}

fail=0
while IFS= read -r plugin; do
    [ -n "${plugin}" ] || continue
    check_plugin "${plugin}" || fail=1
done < <(plugin_list "$@")

if [ "${fail}" -ne 0 ]; then
    exit 1
fi
