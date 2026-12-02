#!/usr/bin/env bash
# ModE-RA ensemble mean and spread of 2 m temperature and precipitation, and the spread
# of its prior ModE-Sim, into data/geo/raw/environment/modera/ (docs/environment.md). Six
# NetCDF files, about 3.1 GB, from the public NOAA NCEI paleoclimate archive: no account, no token. The
# WDCC holds the same set behind a login. Interrupted, it resumes where it stopped.
#   scripts/fetch_modera.sh
# Then aeternum_import verify-modera checks them and pins them in data/geo/modera.lock.
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
dir="${1:-$root/data/geo/raw/environment/modera}"
base="https://www.ncei.noaa.gov/pub/data/paleo/gcmoutput/ModE"
mkdir -p "$dir"
fetch() {
    [ -f "$dir/$2" ] && return 0
    curl -fsS --retry 5 --retry-delay 5 --connect-timeout 30 -C - -o "$dir/$2.part" "$base/$1/$2"
    mv -f "$dir/$2.part" "$dir/$2"
    echo "fetched $2"
}
for variable in temp2 totprec; do
    fetch ModE-RA/ensstat "ModE-RA_ensmean_${variable}_anom_wrt_1901-2000_1421-2008_mon.nc"
    fetch ModE-RA/ensstat "ModE-RA_ensstd_${variable}_anom_wrt_1901-2000_1421-2008_mon.nc"
    fetch ModE-Sim "ModE-Sim_ensstd_${variable}_anom_wrt_1901-2000_1421-2008_mon.nc"
done
