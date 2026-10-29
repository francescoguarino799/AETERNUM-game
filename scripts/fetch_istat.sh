#!/usr/bin/env bash
# Downloads the ISTAT reference boundaries listed in data/reference/sources.json,
# verifies the archive (SHA-256), extracts it into data/reference/raw/<id>/ and
# writes derived WGS84 GeoJSON copies to data/reference/build/<id>/ for the
# province editor. The original files are never modified.
#   scripts/fetch_istat.sh [preset]      (needs curl, unzip, sha256sum and node or jq-free parsing below)
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
PRESET="${1:-release}"
TOOL="$ROOT/build/$PRESET/bin/aeternum_provinces"
[ -x "$TOOL" ] || [ -x "$TOOL.exe" ] || { echo "build the tools first (scripts/build.sh): $TOOL not found"; exit 1; }

# The manifest has one dataset; its fields are read with grep to avoid extra tools.
MANIFEST="$ROOT/data/reference/sources.json"
ID=istat_2026_g
URL=$(grep -o '"url": "[^"]*"' "$MANIFEST" | head -1 | cut -d'"' -f4)
SHA=$(grep -o '"sha256": "[^"]*"' "$MANIFEST" | head -1 | cut -d'"' -f4)
SOURCE=$(grep -o '"source": "[^"]*"' "$MANIFEST" | head -1 | cut -d'"' -f4)
RAW="$ROOT/data/reference/raw/$ID"
OUT="$ROOT/data/reference/build/$ID"
mkdir -p "$RAW" "$OUT"
ZIP="$RAW/$(basename "$URL")"
if [ ! -f "$ZIP" ] || [ "$(sha256sum "$ZIP" | cut -d' ' -f1)" != "$SHA" ]; then
  curl -fsSL -o "$ZIP" "$URL"
  ACTUAL=$(sha256sum "$ZIP" | cut -d' ' -f1)
  if [ "$ACTUAL" != "$SHA" ]; then rm -f "$ZIP"; echo "MISMATCH $ID: expected $SHA, got $ACTUAL"; exit 1; fi
  echo "fetched  $ID (sha256 ok)"
else
  echo "ok       $ID (sha256 ok)"
fi
unzip -oq "$ZIP" -d "$RAW"
grep -o '{ "id": "[a-z]*", "shp": "[^"]*", "id_field": "[^"]*", "name_field": "[^"]*" }' "$MANIFEST" |
while IFS= read -r layer; do
  LID=$(echo "$layer" | cut -d'"' -f4); SHP=$(echo "$layer" | cut -d'"' -f8)
  IDF=$(echo "$layer" | cut -d'"' -f12); NAMEF=$(echo "$layer" | cut -d'"' -f16)
  "$TOOL" import-reference --root "$ROOT" --shp "$RAW/$SHP" --out "$OUT/$LID.geojson" \
    --source "$SOURCE" --id-field "$IDF" --name-field "$NAMEF"
done
