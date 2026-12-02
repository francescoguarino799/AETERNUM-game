#!/usr/bin/env bash
# Downloads the sources of the geographic environment (data/geo/environment_sources.json,
# docs/environment.md) into data/geo/raw/environment/ (not in the repository).
# Same steps as fetch_environment.ps1:
#   1. ETOPO 2022 30", Koppen-Geiger 2018, GRWL: SHA-256 checked, needed members unpacked;
#   2. the tiles of the plan written by `aeternum_import environment`
#      (data/geo/build/environment_tiles.txt): GLO-90 tiles whole, WorldCover
#      tiles only up to the overview the import reads; absent tiles listed in
#      absent.txt, fetched tiles pinned in data/geo/environment_tiles.lock.
# Sequence: this script, aeternum_import environment, this script, aeternum_import environment.
# Requires: curl, python3 (to read the manifest), unzip, sha256sum.
#   scripts/fetch_environment.sh [--skip-tiles] [--importer PATH] [--parallel N]
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
RAW="$ROOT/data/geo/raw/environment"
mkdir -p "$RAW"
SKIP_TILES=0
IMPORTER=""
PARALLEL=8
while [ $# -gt 0 ]; do
  case "$1" in
    --skip-tiles) SKIP_TILES=1 ;;
    --importer) IMPORTER="$2"; shift ;;
    --parallel) PARALLEL="$2"; shift ;;
    *) echo "unknown argument: $1"; exit 2 ;;
  esac
  shift
done

need_space() {  # bytes, what
  local free; free=$(df -Pk "$RAW" | awk 'NR==2 {print $4 * 1024}')
  if [ "$(python3 -c "print(1 if $free < 2 * $1 else 0)")" = "1" ]; then
    echo "not enough disk space for $2: $(( 2 * $1 / 1073741824 )) GB needed (twice the download), $(( free / 1073741824 )) GB free"; exit 1
  fi
}

# ------------------------------------------------------------------ fixed files
python3 - "$ROOT/data/geo/environment_sources.json" <<'PY' > "$RAW/.manifest.tsv"
import json, sys
m = json.load(open(sys.argv[1]))
for d in m["datasets"]:
    if "file" in d:
        print("\t".join([d["url"], d["file"], d["sha256"], str(d["bytes"]), " ".join(d.get("extract", []))]))
PY
while IFS=$'\t' read -r url file sha bytes extract; do
  target="$RAW/$file"
  mkdir -p "$(dirname "$target")"
  if [ -f "$target" ] && { [ "$sha" = "PENDING" ] || [ "$(sha256sum "$target" | cut -d' ' -f1)" = "$sha" ]; }; then
    echo "ok       $file"
  else
    need_space "$bytes" "$file"
    curl -fsSL --retry 3 -o "$target.part" "$url"
    mv -f "$target.part" "$target"
    actual="$(sha256sum "$target" | cut -d' ' -f1)"
    if [ "$sha" != "PENDING" ] && [ "$actual" != "$sha" ]; then echo "MISMATCH $file: expected $sha, got $actual"; rm -f "$target"; exit 1; fi
    echo "fetched  $file (SHA-256 $actual)"
  fi
  [ "$sha" = "PENDING" ] && echo "WARNING  $file: no SHA-256 pinned in the manifest yet; computed $(sha256sum "$target" | cut -d' ' -f1)"
  for member in $extract; do
    dir="$(dirname "$target")"
    if [ ! -f "$dir/$member" ]; then
      unzip -q -j -o "$target" "*$member" -d "$dir"
      echo "unpacked $member"
    fi
  done
done < "$RAW/.manifest.tsv"
rm -f "$RAW/.manifest.tsv"
[ "$SKIP_TILES" -eq 1 ] && exit 0

# ------------------------------------------------------------------ tiles of the plan
PLAN="$ROOT/data/geo/build/environment_tiles.txt"
if [ ! -f "$PLAN" ]; then echo "no tile plan yet: run aeternum_import environment, then this script again"; exit 0; fi
if [ -z "$IMPORTER" ]; then
  for c in build/release/bin/aeternum_import build/ci/bin/aeternum_import build/release/bin/aeternum_import.exe build/ci/bin/aeternum_import.exe; do
    if [ -x "$ROOT/$c" ]; then IMPORTER="$ROOT/$c"; break; fi
  done
fi
[ -n "$IMPORTER" ] || { echo "aeternum_import not found: build it or pass --importer"; exit 1; }
read -r GLO_TEMPLATE WC_TEMPLATE WC_LEVEL < <(python3 - "$ROOT/data/geo/environment_sources.json" <<'PY'
import json, sys
m = {d["id"]: d for d in json.load(open(sys.argv[1]))["datasets"]}
print(m["copernicus_glo90"]["url_template"], m["esa_worldcover_2021"]["url_template"], m["esa_worldcover_2021"]["overview_level"])
PY
)
LOCK="$ROOT/data/geo/environment_tiles.lock"
touch "$LOCK"

batch() {  # config file -> lines "code url"
  curl -sL --retry 3 --parallel --parallel-max "$PARALLEL" -K "$1"
}
sep() {  # "next" between transfers only: a final "next" without a URL is an error
  [ -s "$1" ] && echo "next" >> "$1"
  return 0
}

# A tile is complete when it holds every block of the level the import reads
# (an interrupted transfer can still end with HTTP 200).
complete() {  # file level
  local end; end=$("$IMPORTER" cog-prefix "$1" "$2" 2>/dev/null | tr -d '\r') || return 1
  [ "$end" -le "$(wc -c < "$1" | tr -d ' ')" ]
}

for kind in glo90 worldcover; do
  dir="$RAW/$kind"; mkdir -p "$dir"; touch "$dir/absent.txt"
  mapfile -t planned < <(awk -v k="$kind" '$1 == k {print $2}' "$PLAN")
  if [ "$kind" = glo90 ]; then level=0; else level="$WC_LEVEL"; fi
  for name in "${planned[@]}"; do
    if [ -f "$dir/$name" ] && ! complete "$dir/$name" "$level"; then
      rm -f "$dir/$name"
      awk -v k="$kind" -v n="$name" '!($1 == k && $2 == n)' "$LOCK" > "$LOCK.tmp" && mv -f "$LOCK.tmp" "$LOCK"
      echo "incomplete $name: removed, fetched again"
    fi
  done
  todo=()
  for name in "${planned[@]}"; do
    [ -f "$dir/$name" ] && continue
    grep -qxF "$name" "$dir/absent.txt" && continue
    todo+=("$name")
  done
  echo "$kind: ${#planned[@]} tiles in the plan, ${#todo[@]} to fetch"
  if [ "${#todo[@]}" -gt 0 ]; then
    if [ "$kind" = glo90 ]; then need_space $(( ${#todo[@]} * 5242880 )) "${#todo[@]} $kind tiles"; else need_space $(( ${#todo[@]} * 1048576 )) "${#todo[@]} $kind tiles"; fi
  fi
  for ((start = 0; start < ${#todo[@]}; start += 200)); do
    chunk=("${todo[@]:start:200}")
    cfg="$RAW/.curl_batch.txt"; : > "$cfg"
    for name in "${chunk[@]}"; do
      if [ "$kind" = glo90 ]; then
        stem="${name%.tif}"; url="${GLO_TEMPLATE//\{stem\}/$stem}"; url="${url//\{name\}/$name}"
        sep "$cfg"; printf 'url = "%s"\noutput = "%s"\nwrite-out = "%%{http_code} %%{url}\\n"\n' "$url" "$dir/$name.part" >> "$cfg"
      else
        url="${WC_TEMPLATE//\{name\}/$name}"
        sep "$cfg"; printf 'url = "%s"\noutput = "%s"\nrange = "0-65535"\nwrite-out = "%%{http_code} %%{url}\\n"\n' "$url" "$dir/$name.head" >> "$cfg"
      fi
    done
    declare -A code=()
    while read -r c u; do code["$u"]="$c"; done < <(batch "$cfg")
    second="$RAW/.curl_second.txt"; : > "$second"
    for name in "${chunk[@]}"; do
      if [ "$kind" = glo90 ]; then
        stem="${name%.tif}"; url="${GLO_TEMPLATE//\{stem\}/$stem}"; url="${url//\{name\}/$name}"
        case "${code[$url]:-000}" in
          200) if complete "$dir/$name.part" 0; then mv -f "$dir/$name.part" "$dir/$name"; else rm -f "$dir/$name.part"; echo "failed   $name (incomplete)"; fi ;;
          403|404) rm -f "$dir/$name.part"; echo "$name" >> "$dir/absent.txt" ;;
          *) rm -f "$dir/$name.part"; echo "failed   $name (HTTP ${code[$url]:-none})" ;;
        esac
      else
        url="${WC_TEMPLATE//\{name\}/$name}"
        case "${code[$url]:-000}" in
          200|206)
            if end=$("$IMPORTER" cog-prefix "$dir/$name.head" "$WC_LEVEL" | tr -d '\r'); then
              sep "$second"; printf 'url = "%s"\noutput = "%s"\nrange = "0-%s"\nwrite-out = "%%{http_code} %%{url}\\n"\n' "$url" "$dir/$name.part" "$((end - 1))" >> "$second"
            else echo "failed   $name: unreadable header"; fi ;;
          403|404) echo "$name" >> "$dir/absent.txt" ;;
          *) echo "failed   $name (HTTP ${code[$url]:-none})" ;;
        esac
        rm -f "$dir/$name.head"
      fi
    done
    if [ "$kind" = worldcover ] && [ -s "$second" ]; then
      declare -A code2=()
      while read -r c u; do code2["$u"]="$c"; done < <(batch "$second")
      for name in "${chunk[@]}"; do
        url="${WC_TEMPLATE//\{name\}/$name}"
        [ -f "$dir/$name.part" ] || continue
        case "${code2[$url]:-000}" in
          200|206) if complete "$dir/$name.part" "$WC_LEVEL"; then mv -f "$dir/$name.part" "$dir/$name"; else rm -f "$dir/$name.part"; echo "failed   $name (incomplete)"; fi ;;
          *) rm -f "$dir/$name.part"; echo "failed   $name (HTTP ${code2[$url]:-none})" ;;
        esac
      done
      unset code2
    fi
    unset code
    rm -f "$cfg" "$second"
    echo "  $kind: $(( start + ${#chunk[@]} )) of ${#todo[@]} done"
  done
  # Pin every tile present; check those already pinned.
  for name in "${planned[@]}"; do
    f="$dir/$name"; [ -f "$f" ] || continue
    sha="$(sha256sum "$f" | cut -d' ' -f1)"; bytes="$(wc -c < "$f" | tr -d ' ')"
    pinned="$(awk -v k="$kind" -v n="$name" '$1 == k && $2 == n {print $3" "$4}' "$LOCK")"
    if [ -n "$pinned" ]; then
      [ "$pinned" = "$bytes $sha" ] || { rm -f "$f"; echo "MISMATCH $kind $name: the lock says $pinned; removed, fetch again"; exit 1; }
    else
      echo "$kind $name $bytes $sha" >> "$LOCK"
    fi
  done
done
{ echo "# Tiles fetched by scripts/fetch_environment: kind, name, bytes, SHA-256 (sorted). Checked on every run."; grep -v '^#' "$LOCK" | sort -u; } > "$LOCK.tmp" && mv -f "$LOCK.tmp" "$LOCK"
echo "tiles pinned in $LOCK: $(grep -vc '^#' "$LOCK")"
