'use strict';
// Phase 1.9: the rows of a JSON Lines file, read in pieces. readFileSync(...).split could not read a file longer than
// the longest string V8 allows (about 512 MB): the telemetry of a campaign from 1444 to 1821 can be. Same rows, same order.
const fs = require('fs');
const { StringDecoder } = require('string_decoder');

function lines(file) {
  if (!fs.existsSync(file)) return [];
  const out = [];
  const fd = fs.openSync(file, 'r');
  const buffer = Buffer.alloc(1 << 24);
  const decoder = new StringDecoder('utf8');  // a character cut between two pieces is kept for the next one
  let rest = '';
  try {
    for (let n = fs.readSync(fd, buffer, 0, buffer.length, null); n > 0; n = fs.readSync(fd, buffer, 0, buffer.length, null)) {
      const parts = (rest + decoder.write(buffer.subarray(0, n))).split('\n');
      rest = parts.pop();
      for (const l of parts) if (l) out.push(JSON.parse(l));
    }
    rest += decoder.end();
    if (rest) out.push(JSON.parse(rest));
  } finally {
    fs.closeSync(fd);
  }
  return out;
}

module.exports = { lines };
