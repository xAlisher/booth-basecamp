#!/usr/bin/env bash
# Build + run the RLN badge parser test (tests/rln_status_test.cpp): every answer shape the
# Relay and Mix rows can get, the top-up fields, and the header badge they add up to.
# Compiles src/rln_status.cpp against Qt Core only; no Basecamp load. Qt Core: nix qtbase from the
# store (override with QT_ROOT / QT_INC), the same lookup as run-registry-test.sh.
set -euo pipefail
HERE="$(cd "$(dirname "$0")/.." && pwd)"
cd "$HERE"

pick() { for d in $(find /nix/store -maxdepth 1 -type d -name "$1" 2>/dev/null | sort); do if [ -e "$d/$2" ]; then echo "$d"; fi; done | tail -1; }
QT_ROOT="${QT_ROOT:-$(pick '*-qtbase-6.*' lib/libQt6Core.so)}"
QT_INC="${QT_INC:-$QT_ROOT/include}"
[ -d "$QT_INC/QtCore" ] || QT_INC="$(find /nix/store -maxdepth 1 -type d -name "$(basename "$QT_ROOT")-dev" | head -1)/include"
if [ ! -d "$QT_INC/QtCore" ]; then
  echo "ERROR: Qt6 Core headers not found. Set QT_ROOT (and QT_INC) to a qtbase prefix." >&2
  exit 2
fi

OUT="${TMPDIR:-/tmp}/booth-rln-test.$$"
g++ -std=c++17 -fPIC -Wall -Wextra -Werror \
  -isystem "$QT_INC" -isystem "$QT_INC/QtCore" -I src -DFIXTURES="\"$HERE/tests/fixtures\"" \
  tests/rln_status_test.cpp src/rln_status.cpp \
  -L "$QT_ROOT/lib" -lQt6Core -Wl,-rpath,"$QT_ROOT/lib" \
  -o "$OUT"
echo "Built. Running..."
"$OUT"; rc=$?
rm -f "$OUT"
exit $rc
