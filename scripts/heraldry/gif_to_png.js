#!/usr/bin/env node
// Heraldry, phase 2.11 (docs/heraldry.md): a still GIF from Commons as a PNG the game can read (stb_image is built for
// PNG and JPEG only). Pure Node (zlib for the PNG's deflate): no converter installed, nothing at run time.
// - every pixel kept: the palette colours as they are, the transparent index as alpha 0 (other pixels alpha 255);
// - an animated GIF (more than one image) is refused: choosing a frame would be a choice about the symbol;
// - interlaced images are put back in row order.
//   node scripts/heraldry/gif_to_png.js in.gif out.png     (or require: gifToPng(buffer) -> {png, width, height, ...})
'use strict';
const fs = require('fs');
const zlib = require('zlib');

function decodeGif(buf) {
  if (!/^GIF8[79]a$/.test(buf.toString('latin1', 0, 6))) throw new Error('not a GIF');
  const width = buf.readUInt16LE(6), height = buf.readUInt16LE(8), flags = buf[10];
  let pos = 13;
  let global = null;
  if (flags & 0x80) { const n = 1 << ((flags & 7) + 1); global = buf.subarray(pos, pos + 3 * n); pos += 3 * n; }
  let transparent = -1, image = null, images = 0;
  const subBlocks = () => { const parts = []; while (buf[pos] !== 0) { parts.push(buf.subarray(pos + 1, pos + 1 + buf[pos])); pos += buf[pos] + 1; } pos++; return Buffer.concat(parts); };
  while (pos < buf.length) {
    const b = buf[pos++];
    if (b === 0x3B) break;
    if (b === 0x21) {
      const label = buf[pos++];
      const data = subBlocks();
      if (label === 0xF9 && images === 0 && (data[0] & 1)) transparent = data[3];
      continue;
    }
    if (b !== 0x2C) throw new Error(`unknown GIF block 0x${b.toString(16)}`);
    images++;
    const left = buf.readUInt16LE(pos), top = buf.readUInt16LE(pos + 2), w = buf.readUInt16LE(pos + 4), h = buf.readUInt16LE(pos + 6), lf = buf[pos + 8];
    pos += 9;
    let palette = global;
    if (lf & 0x80) { const n = 1 << ((lf & 7) + 1); palette = buf.subarray(pos, pos + 3 * n); pos += 3 * n; }
    const minCode = buf[pos++];
    const indices = lzw(subBlocks(), minCode, w * h);
    if (images === 1) image = { left, top, w, h, interlaced: (lf & 0x40) !== 0, palette, indices };
  }
  if (images !== 1) throw new Error(`${images} images: an animated GIF is not converted`);
  if (!image.palette) throw new Error('no colour table');
  return { width, height, transparent, image };
}

// GIF's variable-width LZW.
function lzw(data, minCode, count) {
  const clear = 1 << minCode, end = clear + 1;
  const out = new Uint8Array(count);
  let size = minCode + 1, next = end + 1, prev = -1, n = 0, bits = 0, acc = 0, p = 0;
  let prefix = new Int32Array(4096), suffix = new Uint8Array(4096), first = new Uint8Array(4096), len = new Uint16Array(4096);
  for (let i = 0; i < clear; i++) { prefix[i] = -1; suffix[i] = i; first[i] = i; len[i] = 1; }
  const emit = code => {
    const l = len[code];
    for (let i = l - 1, c = code; i >= 0; i--, c = prefix[c]) if (n + i < count) out[n + i] = suffix[c];
    n += l;
  };
  while (n < count) {
    while (bits < size) { if (p >= data.length) return finish(); acc |= data[p++] << bits; bits += 8; }
    const code = acc & ((1 << size) - 1);
    acc >>>= size; bits -= size;
    if (code === clear) { size = minCode + 1; next = end + 1; prev = -1; continue; }
    if (code === end) break;
    if (prev < 0) { emit(code); prev = code; continue; }
    if (code < next) {
      emit(code);
      if (next < 4096) { prefix[next] = prev; suffix[next] = first[code]; first[next] = first[prev]; len[next] = len[prev] + 1; next++; }
    } else if (code === next && next < 4096) {
      prefix[next] = prev; suffix[next] = first[prev]; first[next] = first[prev]; len[next] = len[prev] + 1; next++;
      emit(code);
    } else throw new Error('corrupt LZW data');
    if (next === (1 << size) && size < 12) size++;
    prev = code;
  }
  return finish();
  function finish() { if (n < count) throw new Error(`LZW data ended after ${n} of ${count} pixels`); return out; }
}

const crcTable = (() => { const t = new Uint32Array(256); for (let n = 0; n < 256; n++) { let c = n; for (let k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320 ^ (c >>> 1) : c >>> 1; t[n] = c >>> 0; } return t; })();
const crc32 = b => { let c = 0xFFFFFFFF; for (const x of b) c = crcTable[(c ^ x) & 0xFF] ^ (c >>> 8); return (c ^ 0xFFFFFFFF) >>> 0; };
function chunk(type, data) {
  const len = Buffer.alloc(4); len.writeUInt32BE(data.length);
  const td = Buffer.concat([Buffer.from(type, 'latin1'), data]);
  const crc = Buffer.alloc(4); crc.writeUInt32BE(crc32(td));
  return Buffer.concat([len, td, crc]);
}

// RGBA rows (filter 0) of the whole logical screen; pixels outside the image and the transparent index are clear.
function gifToPng(buf) {
  const g = decodeGif(buf), im = g.image;
  const rows = [];
  // Interlaced images list rows in four passes.
  const order = [];
  if (im.interlaced) for (const [start, step] of [[0, 8], [4, 8], [2, 4], [1, 2]]) for (let y = start; y < im.h; y += step) order.push(y);
  else for (let y = 0; y < im.h; y++) order.push(y);
  const rowOf = new Int32Array(im.h);
  order.forEach((y, i) => { rowOf[y] = i; });
  let opaque = 0, clear = 0;
  for (let y = 0; y < g.height; y++) {
    const row = Buffer.alloc(1 + 4 * g.width);  // filter byte 0, then RGBA
    for (let x = 0; x < g.width; x++) {
      const ix = x - im.left, iy = y - im.top;
      if (ix < 0 || iy < 0 || ix >= im.w || iy >= im.h) { clear++; continue; }
      const idx = im.indices[rowOf[iy] * im.w + ix];
      if (idx === g.transparent) { clear++; continue; }
      const o = 1 + 4 * x;
      row[o] = im.palette[3 * idx]; row[o + 1] = im.palette[3 * idx + 1]; row[o + 2] = im.palette[3 * idx + 2]; row[o + 3] = 255;
      opaque++;
    }
    rows.push(row);
  }
  const ihdr = Buffer.alloc(13);
  ihdr.writeUInt32BE(g.width, 0); ihdr.writeUInt32BE(g.height, 4);
  ihdr[8] = 8; ihdr[9] = 6; ihdr[10] = 0; ihdr[11] = 0; ihdr[12] = 0;  // 8 bits, RGBA, deflate, filter 0, no interlace
  const png = Buffer.concat([Buffer.from([0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A]), chunk('IHDR', ihdr),
    chunk('IDAT', zlib.deflateSync(Buffer.concat(rows), { level: 9 })), chunk('IEND', Buffer.alloc(0))]);
  return { png, width: g.width, height: g.height, frames: 1, colours: im.palette.length / 3, transparent_index: g.transparent, opaque, clear };
}

module.exports = { gifToPng, decodeGif };

if (require.main === module) {
  const r = gifToPng(fs.readFileSync(process.argv[2]));
  fs.writeFileSync(process.argv[3], r.png);
  console.log(JSON.stringify({ ...r, png: r.png.length }));
}
