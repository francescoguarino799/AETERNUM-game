#!/usr/bin/env node
// The surface of every province, in km², from the official geometries (data/world/provinces/<set>/provinces.geojson).
//   node tools/simulation_lab/province_area.js [--out FILE]
// Two independent methods on the authalic sphere of WGS84 (R = 6371.0072 km, the sphere with the ellipsoid's surface):
//   sphere:  the exact integral of sin(latitude) along edges straight in longitude and latitude, as the map draws them;
//   lambert: the shoelace formula in the cylindrical equal-area projection (x = R λ, y = R sin φ).
// They agree when the edges are short; the dataset's own area_km2 (src/geo/geometry.cpp) is the third check.
// Coordinates are geographic longitude and latitude in degrees (GeoJSON has no other); never a square degree for a km².
'use strict';
const fs = require('fs');
const path = require('path');
const crypto = require('crypto');

const R = 6371.0072;
const RAD = Math.PI / 180;
const ROOT = path.resolve(__dirname, '..', '..');
const SETS = ['mondo', 'italia_pilota'];

function ringSphere(ring) {
  let sum = 0;
  for (let i = 0; i + 1 < ring.length; ++i) {
    const [x1, y1] = ring[i], [x2, y2] = ring[i + 1];
    const dlon = (x2 - x1) * RAD, a = y1 * RAD, b = y2 * RAD, dlat = b - a;
    sum += dlon * (Math.abs(dlat) < 1e-12 ? Math.sin((a + b) / 2) : (Math.cos(a) - Math.cos(b)) / dlat);
  }
  return Math.abs(sum) * R * R;
}
function ringLambert(ring) {
  let sum = 0;
  for (let i = 0; i + 1 < ring.length; ++i) {
    const [x1, y1] = ring[i], [x2, y2] = ring[i + 1];
    sum += (R * x1 * RAD) * (R * Math.sin(y2 * RAD)) - (R * x2 * RAD) * (R * Math.sin(y1 * RAD));
  }
  return Math.abs(sum) / 2;
}

// One province: outer rings minus their holes, part by part; and what is wrong with its geometry, if anything.
function measure(geometry) {
  const out = { sphere: 0, lambert: 0, parts: 0, holes: 0, problems: [] };
  if (!geometry) { out.problems.push('no_geometry'); return out; }
  const polygons = geometry.type === 'MultiPolygon' ? geometry.coordinates : geometry.type === 'Polygon' ? [geometry.coordinates] : null;
  if (!polygons) { out.problems.push('not_a_polygon:' + geometry.type); return out; }
  for (const polygon of polygons) {
    ++out.parts;
    polygon.forEach((ring, k) => {
      if (ring.length < 4) out.problems.push('ring_too_short');
      const first = ring[0], last = ring[ring.length - 1];
      if (first[0] !== last[0] || first[1] !== last[1]) out.problems.push('ring_not_closed');
      for (let i = 1; i < ring.length; ++i) if (Math.abs(ring[i][0] - ring[i - 1][0]) > 180) out.problems.push('crosses_antimeridian');
      const s = ringSphere(ring), l = ringLambert(ring);
      if (k === 0) { out.sphere += s; out.lambert += l; } else { ++out.holes; out.sphere -= s; out.lambert -= l; }
    });
  }
  if (out.sphere <= 0) out.problems.push('no_area');
  out.problems = [...new Set(out.problems)];
  return out;
}

function build() {
  const provinces = {}, sources = {};
  for (const set of SETS) {
    const file = path.join(ROOT, 'data/world/provinces', set, 'provinces.geojson');
    const bytes = fs.readFileSync(file);
    sources[`data/world/provinces/${set}/provinces.geojson`] = crypto.createHash('sha256').update(bytes).digest('hex');
    for (const f of JSON.parse(bytes.toString('utf8')).features) {
      const m = measure(f.geometry);
      const dataset = f.properties.area_km2 ?? null;
      provinces[f.properties.id] = {
        set, km2: Math.round(m.sphere * 10) / 10, km2_lambert: Math.round(m.lambert * 10) / 10, km2_dataset: dataset,
        parts: m.parts, holes: m.holes, problems: m.problems,
        agreement: dataset ? Math.round((m.sphere / dataset - 1) * 1e6) / 1e6 : null,
      };
    }
  }
  return { provinces, sources };
}

module.exports = { ringSphere, ringLambert, measure, R };

if (require.main === module) {
  const outFile = (() => { const i = process.argv.indexOf('--out'); return i >= 0 ? process.argv[i + 1] : path.join(__dirname, 'derived', 'province_area.json'); })();
  const { provinces, sources } = build();
  const values = Object.values(provinces);
  const diff = values.filter(v => v.agreement !== null).map(v => Math.abs(v.agreement)).sort((a, b) => a - b);
  const lambert = values.filter(v => v.km2 > 0).map(v => Math.abs(v.km2_lambert / v.km2 - 1)).sort((a, b) => a - b);
  const pct = (v, q) => v[Math.min(v.length - 1, Math.floor((v.length - 1) * q))];
  const quality = {
    provinces: values.length, multipart: values.filter(v => v.parts > 1).length, with_holes: values.filter(v => v.holes > 0).length,
    with_problems: values.filter(v => v.problems.length).length, problems: values.flatMap(v => v.problems).reduce((a, p) => ({ ...a, [p]: (a[p] || 0) + 1 }), {}),
    total_km2: Math.round(values.reduce((a, v) => a + v.km2, 0)),
    sphere_vs_dataset_relative: { median: pct(diff, 0.5), p99: pct(diff, 0.99), max: diff[diff.length - 1], without_dataset_value: values.filter(v => v.agreement === null).length },
    sphere_vs_lambert_relative: { median: pct(lambert, 0.5), p99: pct(lambert, 0.99), max: lambert[lambert.length - 1] },
    overlaps: 'non verificate qui: le controlla il validatore topologico del progetto (aeternum_provinces validate, fase 2.3)',
  };
  fs.mkdirSync(path.dirname(outFile), { recursive: true });
  fs.writeFileSync(outFile, JSON.stringify({ schema: 'aeternum-province-area/1', method: 'authalic sphere R=6371.0072 km; exact integral for edges straight in lon/lat; checked with the equal-area cylindrical projection and with the area_km2 of the dataset', sources, quality, provinces }, null, 0) + '\n');
  console.log(JSON.stringify(quality, null, 1));
}
