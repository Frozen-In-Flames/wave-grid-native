#!/usr/bin/env node
/**
 * compare-wav.mjs — compare the app binary's --render-fixture WAV
 * against a TypeScript reference fixture, with the same pre-set bars
 * as the C++ test harness (onset <= 2 samples, RMS relative error
 * <= 1e-4, peak relative difference <= 1e-3).
 *
 * Usage: node tools/compare-wav.mjs <render.wav> <fixtures/reference-main>
 * (the fixture argument is the path prefix; .json and .bin are read.)
 */
import { readFileSync } from 'node:fs';

const [wavPath, fixturePrefix] = process.argv.slice(2);
if (!wavPath || !fixturePrefix) {
  console.error('usage: node tools/compare-wav.mjs <render.wav> <fixture-prefix>');
  process.exit(2);
}

const wav = readFileSync(wavPath);
if (wav.toString('ascii', 0, 4) !== 'RIFF' || wav.toString('ascii', 8, 12) !== 'WAVE') {
  console.error('not a WAV file');
  process.exit(2);
}
// Walk chunks to find fmt and data.
let fmt = null;
let dataOff = -1;
let dataLen = 0;
for (let off = 12; off + 8 <= wav.length;) {
  const id = wav.toString('ascii', off, off + 4);
  const size = wav.readUInt32LE(off + 4);
  if (id === 'fmt ') {
    fmt = { format: wav.readUInt16LE(off + 8), channels: wav.readUInt16LE(off + 10), bits: wav.readUInt16LE(off + 22) };
  }
  if (id === 'data') { dataOff = off + 8; dataLen = size; break; }
  off += 8 + size + (size % 2);
}
if (!fmt || fmt.format !== 3 || fmt.bits !== 32 || dataOff < 0) {
  console.error(`unexpected WAV format: ${JSON.stringify(fmt)}`);
  process.exit(2);
}
const frames = Math.floor(dataLen / 4 / fmt.channels);
const rendered = [];
for (let ch = 0; ch < fmt.channels; ch++) rendered.push(new Float32Array(frames));
for (let i = 0; i < frames; i++) {
  for (let ch = 0; ch < fmt.channels; ch++) {
    rendered[ch][i] = wav.readFloatLE(dataOff + (i * fmt.channels + ch) * 4);
  }
}

const meta = JSON.parse(readFileSync(`${fixturePrefix}.json`, 'utf8'));
const binBuf = readFileSync(`${fixturePrefix}.bin`);
const steps = meta.steps;
const refAll = new Float32Array(binBuf.buffer, binBuf.byteOffset, binBuf.byteLength / 4);

function measureOnset(signal, ratio = 0.05) {
  let peak = 0;
  for (const v of signal) peak = Math.max(peak, Math.abs(v));
  if (peak === 0) return -1;
  const t = ratio * peak;
  for (let i = 0; i < signal.length; i++) if (Math.abs(signal[i]) >= t) return i;
  return -1;
}
function peakOf(signal) {
  let p = 0;
  for (const v of signal) p = Math.max(p, Math.abs(v));
  return p;
}

let failed = false;
for (let p = 0; p < meta.probes.length; p++) {
  const ref = refAll.subarray(p * steps, (p + 1) * steps);
  const got = rendered[p];
  const onsetDiff = Math.abs(measureOnset(got) - measureOnset(ref));
  let num = 0, den = 0;
  for (let i = 0; i < steps; i++) { const d = got[i] - ref[i]; num += d * d; den += ref[i] * ref[i]; }
  const rmsRel = den > 0 ? Math.sqrt(num) / Math.sqrt(den) : 0;
  const peakRel = Math.abs(peakOf(got) - peakOf(ref)) / peakOf(ref);
  const pass = onsetDiff <= 2 && rmsRel <= 1e-4 && peakRel <= 1e-3;
  if (!pass) failed = true;
  console.log(`[${pass ? 'PASS' : 'FAIL'}] probe ${p}: onset diff ${onsetDiff}, RMS rel err ${rmsRel.toExponential(3)}, peak rel diff ${peakRel.toExponential(3)}`);
}
process.exit(failed ? 1 : 0);
