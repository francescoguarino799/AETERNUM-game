#!/usr/bin/env bash
# One command from a clean checkout to a verified build on Linux/macOS:
#   scripts/build.sh [preset]        (default preset: release)
# Environment: SKIP_DATA=1 to skip fetch/import, SKIP_TESTS=1 to skip tests,
# SKIP_SMOKE=1 to skip the render smoke test (needs OpenGL 3.3).
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
PRESET="${1:-release}"
BIN="$ROOT/build/$PRESET/bin"
cd "$ROOT"

echo "== configure"; cmake --preset "$PRESET"
echo "== build"; cmake --build --preset "$PRESET"
echo "== validate sources and provenance"; "$BIN/aeternum_validate" --root "$ROOT" ${VALIDATE_FLAGS:-}
echo "== verified province geometries unchanged"; "$BIN/aeternum_provinces" check-verified --root "$ROOT" ${VALIDATE_FLAGS:-}
if [ "${SKIP_DATA:-0}" != "1" ]; then
  echo "== fetch Natural Earth"; scripts/fetch_natural_earth.sh
  echo "== import"; "$BIN/aeternum_import" --root "$ROOT"
  echo "== terrain images"; "$BIN/aeternum_import" terrain --root "$ROOT"
  # 0 clean, 3 only non-blocking findings (docs/topology.md), 1 blocking errors.
  echo "== validate provinces"
  status=0
  "$BIN/aeternum_provinces" validate --root "$ROOT" --report build/reports/provinces/validate.txt ${VALIDATE_FLAGS:-} || status=$?
  if [ "$status" = 3 ]; then echo "   non-blocking findings: see build/reports/provinces/validate.md"; elif [ "$status" != 0 ]; then exit "$status"; fi
  # Data consistency (same checks as scripts/build.ps1): historical dataset,
  # world_1444 rebuilt and compared without writing (exit 3 on a difference),
  # heraldry, sea network against the geometries.
  echo "== validate historical dataset"; "$BIN/aeternum_history" validate --root "$ROOT"
  echo "== world_1444 reproducible from the dataset"; "$BIN/aeternum_history" build --root "$ROOT" --check
  echo "== heraldry files, provenance and licences"; "$BIN/aeternum_heraldry" check --root "$ROOT"
  # Registry rebuilt from the versioned inputs, offline, compared (needs Node.js).
  if command -v node >/dev/null 2>&1; then
    echo "== heraldry pipeline reproducible"; node "$ROOT/scripts/heraldry/build.js" "$ROOT" --offline --check
  else
    echo "== heraldry pipeline reproducible: NOT CHECKED (node not found)"
  fi
  echo "== sea network matches the geometries"
  status=0
  "$BIN/aeternum_provinces" navigation --verify --root "$ROOT" || status=$?
  if [ "$status" = 3 ]; then echo "   non-blocking findings (human review)"; elif [ "$status" != 0 ]; then exit "$status"; fi
fi
if [ "${SKIP_TESTS:-0}" != "1" ]; then
  echo "== unit and integration tests"; ctest --preset "$PRESET"
  if [ "${SKIP_DATA:-0}" != "1" ] && [ "${SKIP_SMOKE:-0}" != "1" ]; then
    mkdir -p build/shots
    echo "== render smoke test"; "$BIN/aeternum" --root "$ROOT" --screenshot build/shots/smoke.bmp
  fi
fi
echo "Done. Run the game with: $BIN/aeternum"
