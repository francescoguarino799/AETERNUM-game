#!/usr/bin/env node
// Phase 2.2b: the Lucide icons the interface uses, from a recorded release of the npm package lucide-static (ISC),
// as polylines over the 24-unit grid (assets/ui/icons/lucide.json, read by src/ui/icons.cpp). Done once, when the
// icon set changes: the game reads the JSON and never parses SVG.
//   node tools/ui_design/lucide_to_json.js PACKAGE_DIR OUT.json --tarball FILE.tgz name1 name2 ...
// PACKAGE_DIR is the extracted "package" folder (icon-nodes.json, LICENSE, package.json). The tarball's SHA-512 is
// written into the output so the release can be checked again.
'use strict';
const fs = require('fs');
const path = require('path');
const crypto = require('crypto');

const args = process.argv.slice(2);
if (args.length < 4) {
  console.error('usage: lucide_to_json.js PACKAGE_DIR OUT.json --tarball FILE.tgz name...');
  process.exit(2);
}
const [dir, out] = args;
let tarball = null;
const names = [];
for (let i = 2; i < args.length; ++i) {
  if (args[i] === '--tarball') tarball = args[++i];
  else names.push(args[i]);
}

const pkg = JSON.parse(fs.readFileSync(path.join(dir, 'package.json'), 'utf8'));
const nodes = JSON.parse(fs.readFileSync(path.join(dir, 'icon-nodes.json'), 'utf8'));
const round = (v) => Math.round(v * 1000) / 1000;

// Points of an arc from the current point to (x, y), SVG endpoint parameterisation (SVG 1.1, appendix F.6).
function arcPoints(x1, y1, rx, ry, phiDeg, largeArc, sweep, x2, y2) {
  if (rx === 0 || ry === 0) return [[x2, y2]];
  const phi = (phiDeg * Math.PI) / 180, cos = Math.cos(phi), sin = Math.sin(phi);
  const dx = (x1 - x2) / 2, dy = (y1 - y2) / 2;
  const xp = cos * dx + sin * dy, yp = -sin * dx + cos * dy;
  rx = Math.abs(rx), ry = Math.abs(ry);
  const lambda = (xp * xp) / (rx * rx) + (yp * yp) / (ry * ry);
  if (lambda > 1) rx *= Math.sqrt(lambda), ry *= Math.sqrt(lambda);
  const num = rx * rx * ry * ry - rx * rx * yp * yp - ry * ry * xp * xp;
  const den = rx * rx * yp * yp + ry * ry * xp * xp;
  let k = Math.sqrt(Math.max(0, num / den));
  if (largeArc === sweep) k = -k;
  const cxp = (k * rx * yp) / ry, cyp = (-k * ry * xp) / rx;
  const cx = cos * cxp - sin * cyp + (x1 + x2) / 2, cy = sin * cxp + cos * cyp + (y1 + y2) / 2;
  const angle = (ux, uy, vx, vy) => {
    const a = Math.atan2(ux * vy - uy * vx, ux * vx + uy * vy);
    return a;
  };
  const t1 = angle(1, 0, (xp - cxp) / rx, (yp - cyp) / ry);
  let dt = angle((xp - cxp) / rx, (yp - cyp) / ry, (-xp - cxp) / rx, (-yp - cyp) / ry);
  if (!sweep && dt > 0) dt -= 2 * Math.PI;
  if (sweep && dt < 0) dt += 2 * Math.PI;
  const steps = Math.max(2, Math.ceil(Math.abs(dt) / (Math.PI / 12)));  // every 15 degrees
  const pts = [];
  for (let i = 1; i <= steps; ++i) {
    const t = t1 + (dt * i) / steps;
    pts.push([cx + rx * Math.cos(t) * cos - ry * Math.sin(t) * sin, cy + rx * Math.cos(t) * sin + ry * Math.sin(t) * cos]);
  }
  pts[pts.length - 1] = [x2, y2];
  return pts;
}

function bezier(p0, p1, p2, p3, steps = 8) {
  const pts = [];
  for (let i = 1; i <= steps; ++i) {
    const t = i / steps, u = 1 - t;
    pts.push([u * u * u * p0[0] + 3 * u * u * t * p1[0] + 3 * u * t * t * p2[0] + t * t * t * p3[0],
              u * u * u * p0[1] + 3 * u * u * t * p1[1] + 3 * u * t * t * p2[1] + t * t * t * p3[1]]);
  }
  return pts;
}

// An SVG path as polylines: M L H V Z A C Q S T, absolute and relative.
function pathPolylines(d) {
  const tokens = d.match(/[a-zA-Z]|-?(?:\d*\.\d+|\d+\.?)(?:e[-+]?\d+)?/g) || [];
  const lines = [];
  let cur = null, x = 0, y = 0, sx = 0, sy = 0, cmd = null, lastCtrl = null, i = 0;
  const num = () => parseFloat(tokens[i++]);
  const flag = () => {
    // Arc flags may be written without separators ("0 0 1" or "001").
    const t = tokens[i];
    if (t.length > 1 && /^[01]/.test(t)) {
      tokens[i] = t.slice(1);
      return t[0] === '1';
    }
    i++;
    return t === '1';
  };
  const start = () => {
    if (cur && cur.points.length > 1) lines.push(cur);
    cur = { points: [[x, y]], closed: false };
  };
  while (i < tokens.length) {
    if (/[a-zA-Z]/.test(tokens[i])) cmd = tokens[i++];
    const rel = cmd === cmd.toLowerCase();
    const ox = rel ? x : 0, oy = rel ? y : 0;
    switch (cmd.toLowerCase()) {
      case 'm':
        x = ox + num(), y = oy + num();
        sx = x, sy = y;
        start();
        cmd = rel ? 'l' : 'L';  // further pairs are lines
        lastCtrl = null;
        break;
      case 'l': x = ox + num(), y = oy + num(); cur.points.push([x, y]); lastCtrl = null; break;
      case 'h': x = ox + num(); cur.points.push([x, y]); lastCtrl = null; break;
      case 'v': y = oy + num(); cur.points.push([x, y]); lastCtrl = null; break;
      case 'z':
        cur.closed = true;
        x = sx, y = sy;
        lines.push(cur);
        cur = { points: [[x, y]], closed: false };
        lastCtrl = null;
        break;
      case 'a': {
        const rx = num(), ry = num(), rot = num(), large = flag(), sweep = flag();
        const nx = ox + num(), ny = oy + num();
        cur.points.push(...arcPoints(x, y, rx, ry, rot, large, sweep, nx, ny));
        x = nx, y = ny;
        lastCtrl = null;
        break;
      }
      case 'c': {
        const c1 = [ox + num(), oy + num()], c2 = [ox + num(), oy + num()], p = [ox + num(), oy + num()];
        cur.points.push(...bezier([x, y], c1, c2, p));
        x = p[0], y = p[1];
        lastCtrl = c2;
        break;
      }
      case 's': {
        const c1 = lastCtrl ? [2 * x - lastCtrl[0], 2 * y - lastCtrl[1]] : [x, y];
        const c2 = [ox + num(), oy + num()], p = [ox + num(), oy + num()];
        cur.points.push(...bezier([x, y], c1, c2, p));
        x = p[0], y = p[1];
        lastCtrl = c2;
        break;
      }
      case 'q': {
        const c = [ox + num(), oy + num()], p = [ox + num(), oy + num()];
        cur.points.push(...bezier([x, y], [x + (2 / 3) * (c[0] - x), y + (2 / 3) * (c[1] - y)], [p[0] + (2 / 3) * (c[0] - p[0]), p[1] + (2 / 3) * (c[1] - p[1])], p));
        x = p[0], y = p[1];
        lastCtrl = null;
        break;
      }
      default:
        throw new Error('unsupported path command ' + cmd + ' in ' + d);
    }
  }
  if (cur && cur.points.length > 1 && !lines.includes(cur)) lines.push(cur);
  return lines;
}

function roundedRect(x, y, w, h, r) {
  if (!r) return [[x, y], [x + w, y], [x + w, y + h], [x, y + h]];
  const pts = [];
  const corner = (cx, cy, a0) => {
    for (let i = 0; i <= 4; ++i) {
      const a = a0 + (Math.PI / 2) * (i / 4);
      pts.push([cx + r * Math.cos(a), cy + r * Math.sin(a)]);
    }
  };
  corner(x + w - r, y + r, -Math.PI / 2);
  corner(x + w - r, y + h - r, 0);
  corner(x + r, y + h - r, Math.PI / 2);
  corner(x + r, y + r, Math.PI);
  return pts;
}

function nodePolylines([tag, a]) {
  const f = (k, d = 0) => (a[k] === undefined ? d : parseFloat(a[k]));
  switch (tag) {
    case 'path': return pathPolylines(a.d);
    case 'line': return [{ points: [[f('x1'), f('y1')], [f('x2'), f('y2')]], closed: false }];
    case 'polyline':
    case 'polygon': {
      const v = a.points.trim().split(/[\s,]+/).map(parseFloat);
      const pts = [];
      for (let k = 0; k + 1 < v.length; k += 2) pts.push([v[k], v[k + 1]]);
      return [{ points: pts, closed: tag === 'polygon' }];
    }
    case 'rect': return [{ points: roundedRect(f('x'), f('y'), f('width'), f('height'), f('rx', f('ry'))), closed: true }];
    case 'circle':
    case 'ellipse': {
      const cx = f('cx'), cy = f('cy'), rx = tag === 'circle' ? f('r') : f('rx'), ry = tag === 'circle' ? f('r') : f('ry');
      const pts = [];
      for (let k = 0; k < 32; ++k) pts.push([cx + rx * Math.cos((k / 32) * 2 * Math.PI), cy + ry * Math.sin((k / 32) * 2 * Math.PI)]);
      return [{ points: pts, closed: true }];
    }
    default: throw new Error('unsupported element ' + tag);
  }
}

const icons = {};
for (const name of names) {
  if (!nodes[name]) throw new Error('no icon ' + name + ' in ' + pkg.name + ' ' + pkg.version);
  icons[name] = nodes[name].flatMap(nodePolylines).map((p) => {
    // A closed polygon that repeats its first point (Lucide's "6 3 ... 6 3") does not need it twice.
    let pts = p.points;
    if (p.closed && pts.length > 2) {
      const [a, b] = [pts[0], pts[pts.length - 1]];
      if (Math.abs(a[0] - b[0]) < 1e-6 && Math.abs(a[1] - b[1]) < 1e-6) pts = pts.slice(0, -1);
    }
    return { closed: p.closed, points: pts.flat().map(round) };
  });
}

const result = {
  source: pkg.name + ' (https://lucide.dev), licence ' + pkg.license + ', see assets/ui/icons/LICENSE-lucide.txt',
  version: pkg.version,
  tarball_sha512: tarball ? 'sha512-' + crypto.createHash('sha512').update(fs.readFileSync(tarball)).digest('base64') : '',
  generated_by: 'tools/ui_design/lucide_to_json.js',
  grid: 24,
  stroke: 2,
  icons,
};
fs.mkdirSync(path.dirname(out), { recursive: true });
fs.writeFileSync(out, JSON.stringify(result, null, 1) + '\n');
console.log('wrote ' + out + ': ' + names.length + ' icons from ' + pkg.name + ' ' + pkg.version);
