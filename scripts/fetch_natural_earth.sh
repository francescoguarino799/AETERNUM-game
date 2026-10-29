#!/usr/bin/env bash
# Downloads the Natural Earth datasets listed in data/geo/sources.json into
# data/geo/raw/ and verifies each against the git blob hash of the pinned tag.
# Requires: curl, git, python3 (to read the manifest).
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
RAW="$ROOT/data/geo/raw"
mkdir -p "$RAW"

python3 - "$ROOT/data/geo/sources.json" <<'PY' > "$RAW/.manifest.tsv"
import json, sys
m = json.load(open(sys.argv[1]))
for d in m["datasets"]:
    print(f'{m["base_url"]}{d["file"]}\t{d["file"]}\t{d["git_blob_sha1"]}')
PY

failed=0
while IFS=$'\t' read -r url file sha; do
  target="$RAW/$file"
  if [ -f "$target" ] && [ "$(git hash-object "$target")" = "$sha" ]; then
    echo "ok       $file"; continue
  fi
  curl -fsSL -o "$target" "$url"
  actual="$(git hash-object "$target")"
  if [ "$actual" != "$sha" ]; then
    echo "MISMATCH $file: expected $sha, got $actual"; rm -f "$target"; failed=$((failed + 1))
  else
    echo "fetched  $file"
  fi
done < "$RAW/.manifest.tsv"
rm -f "$RAW/.manifest.tsv"
[ "$failed" -eq 0 ] || { echo "$failed dataset(s) failed verification"; exit 1; }
echo "All datasets verified in $RAW"

# Rasters of the physical map (data/geo/rasters.json, docs/cartography.md): each
# zip checked by SHA-256, then unpacked into its own folder raster/<id>/. Requires unzip.
RASTER="$RAW/raster"
mkdir -p "$RASTER"
python3 - "$ROOT/data/geo/rasters.json" <<'PY' > "$RASTER/.manifest.tsv"
import json, sys
m = json.load(open(sys.argv[1]))
for d in m["datasets"]:
    print(f'{m["base_url"]}{d["file"]}\t{d["file"]}\t{d["sha256"]}\t{d["id"]}')
PY
while IFS=$'\t' read -r url file sha id; do
  zip="$RASTER/$file"
  if [ -f "$zip" ] && [ "$(sha256sum "$zip" | cut -d' ' -f1)" = "$sha" ]; then
    echo "ok       $file"
  else
    curl -fsSL -o "$zip" "$url"
    actual="$(sha256sum "$zip" | cut -d' ' -f1)"
    if [ "$actual" != "$sha" ]; then echo "MISMATCH $file: expected $sha, got $actual"; rm -f "$zip"; exit 1; fi
    echo "fetched  $file"
  fi
  if [ -z "$(find "$RASTER/$id" -name "$id.tif" 2>/dev/null | head -n 1)" ]; then
    mkdir -p "$RASTER/$id"
    unzip -q -o "$zip" -d "$RASTER/$id"
    echo "unpacked $id"
  fi
done < "$RASTER/.manifest.tsv"
rm -f "$RASTER/.manifest.tsv"
echo "Natural Earth rasters: all verified in $RASTER"
