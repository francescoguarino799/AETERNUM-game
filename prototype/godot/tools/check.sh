#!/usr/bin/env bash
# Full local/CI verification: import, compile check, unit tests, smoke test.
#   tools/check.sh            (uses .godot-bin, see tools/setup_godot.sh)
#   GODOT=/path/to/godot tools/check.sh
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
VERSION="$(tr -d '[:space:]' < "$ROOT/tools/godot_version.txt")"
GODOT="${GODOT:-$ROOT/.godot-bin/Godot_v${VERSION}_linux.x86_64}"

echo "== import"
"$GODOT" --headless --path "$ROOT" --import
echo "== compile check"
"$GODOT" --headless --path "$ROOT" -s res://tools/check_scripts.gd
echo "== unit tests"
"$GODOT" --headless --path "$ROOT" -s res://tests/run_tests.gd
echo "== smoke test"
"$GODOT" --headless --fixed-fps 60 --path "$ROOT" -s res://tools/smoke_test.gd
