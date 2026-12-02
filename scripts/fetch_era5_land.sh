#!/usr/bin/env bash
# Superseded: the climatology now comes from CHELSA V2.1 (scripts/fetch_chelsa). The import does not read these files.
# Same as fetch_era5_land.ps1: the ERA5-Land fields of the monthly climatology
# 1991-2020 from the Copernicus Climate Data Store (docs/environment.md), into
# data/geo/raw/environment/era5_land/. Needs a CDS token in ~/.cdsapirc
# ("key: <token>") or CDSAPI_KEY, and the dataset's licence accepted on its page.
# The token is sent only to the CDS and never printed. About 18 GB.
# Requires: curl, python3.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
DIR="$ROOT/data/geo/raw/environment/era5_land"
BASE="https://cds.climate.copernicus.eu/api/retrieve/v1"
DATASET="reanalysis-era5-land-monthly-means"
mkdir -p "$DIR"
TOKEN="${CDSAPI_KEY:-}"
if [ -z "$TOKEN" ] && [ -f "$HOME/.cdsapirc" ]; then TOKEN="$(sed -n 's/^[[:space:]]*key[[:space:]]*:[[:space:]]*\([^[:space:]]*\).*/\1/p' "$HOME/.cdsapirc" | head -n 1)"; fi
[ -n "$TOKEN" ] || { echo "no CDS token: create an account on cds.climate.copernicus.eu, accept the licence of $DATASET, then write 'key: <token>' in ~/.cdsapirc"; exit 1; }
free=$(df -Pk "$DIR" | awk 'NR==2 {print int($4 / 1048576)}')
[ "$free" -ge 36 ] || { echo "not enough disk space: $free GB free, 36 GB needed (twice the download)"; exit 1; }

request() {  # file, json of the inputs
  local target="$DIR/$1"
  [ -f "$target" ] && { echo "ok       $1"; return 0; }
  echo "request  $1"
  local id status href
  id=$(curl -fsS -X POST -H "PRIVATE-TOKEN: $TOKEN" -H "Content-Type: application/json" -d "{\"inputs\":$2}" "$BASE/processes/$DATASET/execution" | python3 -c 'import json,sys; print(json.load(sys.stdin)["jobID"])')
  while true; do
    sleep 60
    status=$(curl -fsS -H "PRIVATE-TOKEN: $TOKEN" "$BASE/jobs/$id" | python3 -c 'import json,sys; print(json.load(sys.stdin)["status"])')
    case "$status" in
      successful) break ;;
      failed|rejected|dismissed) echo "$1: the CDS answered $status"; exit 1 ;;
    esac
  done
  href=$(curl -fsS -H "PRIVATE-TOKEN: $TOKEN" "$BASE/jobs/$id/results" | python3 -c 'import json,sys; print(json.load(sys.stdin)["asset"]["value"]["href"])')
  curl -fsSL --retry 3 -o "$target.part" "$href"
  mv -f "$target.part" "$target"
  echo "fetched  $1 (SHA-256 $(sha256sum "$target" | cut -d' ' -f1))"
}

YEARS=$(python3 -c 'import json; print(json.dumps([str(y) for y in range(1991, 2021)]))')
for m in 01 02 03 04 05 06 07 08 09 10 11 12; do
  request "monthly_$m.grib" "{\"product_type\":[\"monthly_averaged_reanalysis\"],\"variable\":[\"2m_temperature\",\"total_precipitation\"],\"year\":$YEARS,\"month\":[\"$m\"],\"time\":[\"00:00\"],\"data_format\":\"grib\",\"download_format\":\"unarchived\"}"
  request "hours_$m.grib" "{\"product_type\":[\"monthly_averaged_reanalysis_by_hour_of_day\"],\"variable\":[\"2m_temperature\"],\"year\":$YEARS,\"month\":[\"$m\"],\"time\":[\"00:00\",\"03:00\",\"06:00\",\"09:00\",\"12:00\",\"15:00\",\"18:00\",\"21:00\"],\"data_format\":\"grib\",\"download_format\":\"unarchived\"}"
done
echo "ERA5-Land complete in $DIR; now run aeternum_import environment"
