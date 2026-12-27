#!/usr/bin/env bash
# Build + run the standalone RLN-membership mapping test (tests/rln_state_test.cpp).
# Needs: cmake, a C++17 compiler, Qt 6 Core. No system Qt: nix shell nixpkgs#qt6.qtbase nixpkgs#cmake nixpkgs#gcc
#
# Usage:  ./tests/run-rln-state-test.sh
set -euo pipefail
HERE="$(cd "$(dirname "$0")/.." && pwd)"
OUT="${TEST_TMP:-${TMPDIR:-/tmp}}/radio-ui-rln-state-test"
mkdir -p "$OUT"

cmake -S "$HERE/tests/rln_state" -B "$OUT/build" -DCMAKE_BUILD_TYPE=Debug >/dev/null
cmake --build "$OUT/build" -j 4 >/dev/null
"$OUT/build/rln_state_test"
