#!/usr/bin/env bash
# CHELSA V2.1 monthly, 1991-2020, into data/geo/raw/environment/chelsa_monthly/
# (docs/environment.md). tas, tasmin, tasmax, pr: 1440 Cloud Optimized GeoTIFFs,
# 236 GB whole, of which only the start is taken: the header and the overviews up
# to the 2' one the import reads (about 26 GB), by HTTP Range. Public files: no
# account, no token. Interrupted, it resumes where it stopped.
#   fetch_chelsa.sh [--jobs N] [--var VAR] [--first-year Y] [--last-year Y]
# Requires: curl, xargs, an aeternum_import built (for its cog-prefix command).
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
DIR="$ROOT/data/geo/raw/environment/chelsa_monthly"
BASE="https://os.unil.cloud.switch.ch/chelsa02/chelsa/global/monthly"
LEVEL=2  # the 2' overview, EnvironmentOptions::climate_grid in the importer
JOBS=6
VARS="tas tasmin tasmax pr"
FIRST=1991
LAST=2020
while [ $# -gt 0 ]; do
  case "$1" in
    --jobs) JOBS="$2"; shift 2 ;;
    --var) VARS="$2"; shift 2 ;;
    --first-year) FIRST="$2"; shift 2 ;;
    --last-year) LAST="$2"; shift 2 ;;
    *) echo "unknown option $1"; exit 2 ;;
  esac
done
IMPORT="${AETERNUM_IMPORT:-}"
if [ -z "$IMPORT" ]; then
  for candidate in "$ROOT/build/release/bin/aeternum_import.exe" "$ROOT/build/release/bin/aeternum_import" "$ROOT/build/ci/bin/aeternum_import.exe" "$ROOT/build/ci/bin/aeternum_import"; do
    if [ -x "$candidate" ]; then IMPORT="$candidate"; break; fi
  done
fi
[ -n "$IMPORT" ] || { echo "aeternum_import not found: build it first, or set AETERNUM_IMPORT"; exit 1; }
mkdir -p "$DIR"
free=$(df -Pk "$DIR" | awk 'NR==2 {print int($4 / 1048576)}')
[ "$free" -ge 35 ] || { echo "not enough disk space: $free GB free, 35 GB needed"; exit 1; }

fetch_one() {  # variable year month
  local name="CHELSA_$1_$3_$2_V.2.1.tif" folder="$DIR/$1/$2"
  local target="$folder/$name" url="$BASE/$1/$2/$name" part="$folder/$name.part" head="$folder/$name.head"
  [ -f "$target" ] && return 0
  mkdir -p "$folder"
  curl -fsS --retry 5 --retry-delay 5 --connect-timeout 30 -r 0-131071 -o "$head" "$url" || { echo "FAILED $name: header"; return 1; }
  local end
  end=$("$IMPORT" cog-prefix "$head" "$LEVEL" | tr -d '\r') || { echo "FAILED $name: no overview $LEVEL"; rm -f "$head"; return 1; }
  rm -f "$head"
  local have=0
  [ -f "$part" ] && have=$(wc -c < "$part" | tr -d ' ')
  if [ "$have" -gt "$end" ]; then have=0; rm -f "$part"; fi
  if [ "$have" -lt "$end" ]; then
    curl -fsS --retry 5 --retry-delay 5 --connect-timeout 30 -r "$have-$((end - 1))" "$url" >> "$part" || { echo "FAILED $name: download, will resume"; return 1; }
  fi
  [ "$(wc -c < "$part" | tr -d ' ')" = "$end" ] || { echo "FAILED $name: wrong size"; return 1; }
  mv -f "$part" "$target"
}
export -f fetch_one
export DIR BASE LEVEL IMPORT

for v in $VARS; do
  for y in $(seq "$FIRST" "$LAST"); do
    for m in 01 02 03 04 05 06 07 08 09 10 11 12; do
      printf '%s %s %s\n' "$v" "$y" "$m"
    done
  done
done | xargs -P "$JOBS" -L 1 bash -c 'fetch_one "$0" "$1" "$2"' || { echo "some files failed: run the script again to resume"; exit 1; }

count=$(find "$DIR" -name '*.tif' | wc -l | tr -d ' ')
size=$(du -sh "$DIR" | cut -f1)
echo "CHELSA monthly: $count files, $size in $DIR; now run aeternum_import verify-chelsa, then aeternum_import environment"
