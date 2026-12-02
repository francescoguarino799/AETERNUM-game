#!/usr/bin/env python3
"""Intersects HYDE 3.3 rasters with the provinces of AETERNUM, weighting by the area shared.

HYDE 3.3 (Klein Goldewijk et al., CC BY 4.0, DOI 10.24416/UU01-94FNH0) gives 5 arc-minute grids of
modelled estimates. This tool only redistributes those values over the provinces: it invents nothing
and is not a statement of what any province harvested in 1444.

  hyde_provinces.py RAW_DIR ROOT sample            what the sample of provinces gets, from the rasters present
  hyde_provinces.py RAW_DIR ROOT table OUT.json    the table for the game, with its quality report in OUT.json

A raster is RAW_DIR/<variable>_ce_<year>.asc. A year between two rasters is interpolated linearly.
"""
import json
import math
import os
import sys

import numpy as np

SUB = 3            # subcells per side of a HYDE cell
CELL_DEG = 5 / 60
ROWS, COLS = 2160, 4320
YEAR = 1444
BELOW, ABOVE = 1400, 1500
VARIABLES = {"cropland": "cropland_km2", "rurc": "rural_people", "popc": "people", "tot_rice": "rice_km2"}
SAMPLE = {
    "agricultural plain": ["milano", "cremona", "fra_seien_et_marne", "hun_great_southern_plain", "pol_greater_poland"],
    "dense": ["bel_west_flanders", "nld_zuid_holland", "napoli", "fra_nord", "venezia"],
    "mountain": ["che_graubunden", "aut_tirol", "che_valais", "aosta", "andorra"],
    "arid": ["esp_almeria", "esp_murcia", "esp_zaragoza", "tun_tataouine", "dza_ouargla"],
    "forest": ["swe_norrbotten", "fin_lapland", "swe_jamtland", "rus_komi", "rus_arkhangel_sk"],
}


def provinces(root):
    out = {}
    for name in ("mondo", "italia_pilota"):
        path = os.path.join(root, "data", "world", "provinces", name, "provinces.geojson")
        with open(path, encoding="utf-8") as handle:
            for feature in json.load(handle)["features"]:
                geometry = feature["geometry"]
                polygons = geometry["coordinates"] if geometry["type"] == "MultiPolygon" else [geometry["coordinates"]]
                out[feature["properties"]["id"]] = (feature["properties"], polygons)
    return out


def fill(grid, index, polygon):
    """Even-odd scanline fill of one polygon, at the centres of the subcells."""
    xs, ys = [], []
    for ring in polygon:
        ring = np.asarray(ring, dtype=np.float64)[:, :2]
        a, b = ring[:-1], ring[1:]
        keep = a[:, 1] != b[:, 1]
        a, b = a[keep], b[keep]
        low = np.minimum(a[:, 1], b[:, 1])
        high = np.maximum(a[:, 1], b[:, 1])
        step = CELL_DEG / SUB
        first = np.ceil((90 - high) / step - 0.5).astype(np.int64)
        last = np.floor((90 - low) / step - 0.5).astype(np.int64)
        for k in np.nonzero(last >= first)[0]:
            rows = np.arange(first[k], last[k] + 1)
            lat = 90 - (rows + 0.5) * step
            t = (lat - a[k, 1]) / (b[k, 1] - a[k, 1])
            inside = (t >= 0) & (t < 1)
            xs.append(a[k, 0] + t[inside] * (b[k, 0] - a[k, 0]))
            ys.append(rows[inside])
    if not xs:
        return
    x = np.concatenate(xs)
    y = np.concatenate(ys)
    order = np.lexsort((x, y))
    x, y = x[order], y[order]
    step = CELL_DEG / SUB
    i = 0
    while i < len(y):
        j = i
        while j < len(y) and y[j] == y[i]:
            j += 1
        row = int(y[i])
        if 0 <= row < grid.shape[0]:
            for p in range(i, j - 1, 2):
                c0 = int(math.ceil((x[p] + 180) / step - 0.5))
                c1 = int(math.floor((x[p + 1] + 180) / step - 0.5))
                if c1 >= c0:
                    grid[row, max(c0, 0):min(c1 + 1, grid.shape[1])] = index
        i = j


def read_asc(path):
    with open(path, encoding="ascii") as handle:
        header = {}
        for _ in range(6):
            key, value = handle.readline().split()
            header[key.lower()] = float(value)
        values = np.fromstring(handle.read(), dtype=np.float32, sep=" ")
    if int(header["ncols"]) != COLS or int(header["nrows"]) != ROWS or values.size != ROWS * COLS:
        raise SystemExit(f"{path}: not the expected 5 arc-minute grid")
    if abs(header["xllcorner"] + 180) > 1e-6 or abs(header["yllcorner"] + 90) > 1e-6:
        raise SystemExit(f"{path}: unexpected origin")
    grid = values.reshape(ROWS, COLS)
    grid[grid == header["nodata_value"]] = 0
    return grid, int((values == header["nodata_value"]).sum())


def raster_of_year(raw, variable):
    below = os.path.join(raw, f"{variable}_ce_{BELOW}.asc")
    above = os.path.join(raw, f"{variable}_ce_{ABOVE}.asc")
    a, _ = read_asc(below)
    if not os.path.exists(above):
        return a, f"{BELOW} only"
    b, _ = read_asc(above)
    t = (YEAR - BELOW) / (ABOVE - BELOW)
    return a * (1 - t) + b * t, f"linear {BELOW}-{ABOVE}"


class Overlay:
    """Which share of each cell belongs to which province."""

    def __init__(self, shapes):
        self.ids = sorted(shapes)
        grid = np.zeros((ROWS * SUB, COLS * SUB), dtype=np.uint16)
        for i, pid in enumerate(self.ids, 1):
            for polygon in shapes[pid][1]:
                fill(grid, i, polygon)
        cell = (np.repeat(np.arange(ROWS), SUB)[:, None] * COLS + np.repeat(np.arange(COLS), SUB)[None, :]).ravel()
        owner = grid.ravel()
        del grid
        keep = owner > 0
        self.cell = cell[keep]
        self.owner = owner[keep]
        self.assigned = np.bincount(self.cell, minlength=ROWS * COLS).astype(np.float64)
        self.subcells = np.bincount(self.owner, minlength=len(self.ids) + 1)

    def sums(self, raster):
        values = raster.ravel().astype(np.float64)
        # Within a cell the value goes to the subcells on land of some province, so that a cell
        # cut by the coast loses nothing. A cell touched by no province is reported as lost.
        share = values[self.cell] / self.assigned[self.cell]
        totals = np.bincount(self.owner, weights=share, minlength=len(self.ids) + 1)[1:]
        lost = float(values[self.assigned == 0].sum())
        return totals, lost, float(values.sum())


def area_km2(rows):
    lat = 90 - (rows + 0.5) * CELL_DEG
    side = 111.32 * CELL_DEG
    return side * side * np.cos(np.radians(lat))


def main():
    if len(sys.argv) < 4:
        raise SystemExit(__doc__)
    raw, root, mode = sys.argv[1], sys.argv[2], sys.argv[3]
    shapes = provinces(root)
    overlay = Overlay(shapes)
    columns = {}
    quality = {"cell_deg": CELL_DEG, "subcells_per_cell": SUB, "crs": "geographic lat/lon, same grid origin -180,-90"}
    for variable, name in VARIABLES.items():
        if not os.path.exists(os.path.join(raw, f"{variable}_ce_{BELOW}.asc")):
            continue
        raster, how = raster_of_year(raw, variable)
        totals, lost, world = overlay.sums(raster)
        columns[name] = totals
        quality[name] = {"year": how, "world": round(world, 1), "outside_provinces": round(lost, 1), "outside_share": round(lost / world, 5) if world else 0}
    per_row = area_km2(np.arange(ROWS, dtype=np.float64)) / (SUB * SUB)
    area = np.bincount(overlay.owner, weights=per_row[overlay.cell // COLS], minlength=len(overlay.ids) + 1)[1:]
    index = {pid: i for i, pid in enumerate(overlay.ids)}
    declared = np.array([shapes[pid][0].get("area_km2") or 0.0 for pid in overlay.ids], dtype=np.float64)
    ratio = np.divide(area, declared, out=np.zeros_like(area), where=declared > 0)
    no_cell = [pid for pid in overlay.ids if overlay.subcells[index[pid] + 1] == 0]
    quality["provinces"] = len(overlay.ids)
    quality["provinces_without_any_subcell"] = no_cell
    quality["area_ratio_percentiles"] = {str(p): round(float(np.percentile(ratio[ratio > 0], p)), 3) for p in (1, 5, 50, 95, 99)}
    quality["small_provinces_under_10_subcells"] = int(((overlay.subcells[1:] > 0) & (overlay.subcells[1:] < 10)).sum())
    if mode == "sample":
        for kind, ids in SAMPLE.items():
            print(f"--- {kind}")
            for pid in ids:
                if pid not in index:
                    print(f"  {pid}: not a province id")
                    continue
                i = index[pid]
                values = " ".join(f"{name}={columns[name][i]:.0f}" for name in columns)
                share = columns["cropland_km2"][i] / area[i] * 100 if area[i] > 0 else 0
                print(f"  {pid:20s} area={area[i]:9.0f} km2  {values}  cropland/area={share:5.1f}%")
        print(json.dumps(quality, indent=1))
        return
    if mode == "table":
        rows = {}
        for pid in overlay.ids:
            i = index[pid]
            row = {"area_km2": round(float(area[i]), 1)}
            for name, values in columns.items():
                row[name] = round(float(values[i]), 1)
            rows[pid] = row
        out = {
            "_doc": "Derived from HYDE 3.3 (Klein Goldewijk et al.; CC BY 4.0; DOI 10.24416/UU01-94FNH0), modified: linear interpolation to 1444 between the rasters of 1400 and 1500, summed over the provinces of AETERNUM with tools/validation/hyde_provinces.py. Modelled estimates, not historical records; cropland is not a harvest.",
            "year": YEAR,
            "licence": "CC BY 4.0",
            "cite": "Klein Goldewijk, K., Beusen, A., Doelman, J., Stehfest, E. (2017), Earth System Science Data 9, 927-953, DOI 10.5194/essd-9-927-2017; dataset HYDE 3.3, DOI 10.24416/UU01-94FNH0",
            "quality": quality,
            "provinces": rows,
        }
        with open(sys.argv[4], "w", encoding="utf-8", newline="\n") as handle:
            json.dump(out, handle, ensure_ascii=False, indent=0, sort_keys=True)
            handle.write("\n")
        print(json.dumps(quality, indent=1))
        return
    raise SystemExit(__doc__)


if __name__ == "__main__":
    main()
