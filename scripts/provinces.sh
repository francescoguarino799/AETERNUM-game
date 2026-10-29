#!/usr/bin/env bash
# Runs the province tool from the latest build:
#   scripts/provinces.sh validate [--set ID] [--report FILE]
#   scripts/provinces.sh generate --set ID [--dry-run]
#   ... (see docs/provinces.md for every command)
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
for preset in "${PRESET:-release}" release debug ci; do
  BIN="$ROOT/build/$preset/bin/aeternum_provinces"
  [ -x "$BIN" ] || [ -x "$BIN.exe" ] && break
done
[ -x "$BIN" ] || [ -x "$BIN.exe" ] || { echo "aeternum_provinces not built: run scripts/build.sh first"; exit 2; }
exec "$BIN" "$@" --root "$ROOT"
