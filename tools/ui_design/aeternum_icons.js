#!/usr/bin/env node
// Phase 2.9: AETERNUM's own icons, drawn here for symbols that the Lucide release in use does not have in a neutral
// form (assets/ui/icons/aeternum.json, same format as lucide.json: polylines over the 24-unit grid, stroke 2, the
// Lucide style). Original work of the project, no third-party source.
//   node tools/ui_design/aeternum_icons.js assets/ui/icons/aeternum.json
//
// aeternum-sanctuary: a domed sanctuary (walls, a dome, a finial, an arched door) for the religion map. Lucide has
// only "church" (a Christian church), wrong for a world of 1444 with many faiths; a dome over a hall is a shape shared
// by churches, mosques and other sanctuaries, and carries no sign of any one faith.
'use strict';
const fs = require('fs');

const round = (v) => Math.round(v * 1000) / 1000;
// Points of a circular arc from angle a0 to a1 (degrees, 0 = east, 90 = north on screen), centre (cx, cy), radius r.
function arc(cx, cy, r, a0, a1, step = 15) {
  const pts = [];
  const n = Math.max(2, Math.ceil(Math.abs(a1 - a0) / step));
  for (let i = 0; i <= n; ++i) {
    const a = ((a0 + ((a1 - a0) * i) / n) * Math.PI) / 180;
    pts.push([round(cx + r * Math.cos(a)), round(cy - r * Math.sin(a))]);
  }
  return pts;
}
const flat = (pts) => pts.flat();

const icons = {
  'aeternum-sanctuary': [
    { closed: false, points: flat([[3, 21], [21, 21]]) },                          // the ground
    { closed: false, points: flat([[5, 21], [5, 13], [19, 13], [19, 21]]) },       // the hall
    { closed: false, points: flat(arc(12, 13, 5.5, 180, 0)) },                     // the dome
    { closed: false, points: flat([[12, 7.5], [12, 4]]) },                         // the finial
    { closed: false, points: flat([[10.5, 21], ...arc(12, 18, 1.5, 180, 0), [13.5, 21]]) },  // the door
  ],
};

const out = {
  source: 'AETERNUM, original icons of the project (tools/ui_design/aeternum_icons.js); no third-party source',
  version: '1',
  generated_by: 'tools/ui_design/aeternum_icons.js',
  grid: 24,
  stroke: 2,
  icons,
};
fs.writeFileSync(process.argv[2], JSON.stringify(out, null, 1) + '\n');
console.log(`${Object.keys(icons).length} icons written to ${process.argv[2]}`);
