#!/usr/bin/env node
/**
 * generate-fixtures.mjs — labeled ground truth for Wave Grid Native.
 *
 * Runs the Studio's OWN shipped TypeScript modules (frozen-in-flames-studio
 * v1.3.0, src/audio/wavegrid.ts and src/audio/ambisonics.ts) under Node's
 * type stripping and writes reference fixtures the C++ port must match:
 *
 *   fixtures/reference-main.json / .bin    impulse fixture, courant 0.5
 *   fixtures/reference-clamp.json / .bin   same, courant request 0.99 (clamps)
 *   fixtures/reference-ambi.json           encode/stereo/binaural gain table
 *
 * The .bin files are float32 little-endian, probe-major (all of probe 0's
 * samples, then probe 1's, ...). The .json files carry the specification,
 * the applied Courant number and clamp flag, and per-probe onset (the TS
 * module's own measureOnset at its default 0.05 ratio) and peak.
 *
 * Usage: node tools/generate-fixtures.mjs [studioDir]
 */
import { writeFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';

const here = dirname(fileURLToPath(import.meta.url));
const studioDir = process.argv[2] ?? join(here, '..', '..', 'frozen-in-flames-studio');
const outDir = join(here, '..', 'fixtures');

const wg = await import(pathToFileURL(join(studioDir, 'src/audio/wavegrid.ts')).href);
const amb = await import(pathToFileURL(join(studioDir, 'src/audio/ambisonics.ts')).href);

function gridFixture(name, courantRequest, seconds) {
  const spec = {
    size: 96,
    courant: courantRequest,
    damping: 0.002,
    boundary: 'reflective',
    sampleRate: 48000,
    seconds,
    excitation: { kind: 'impulse', x: 30, y: 48, amplitude: 1, radius: 2 },
    probes: [
      { x: 48, y: 48 },
      { x: 70, y: 30 },
    ],
  };
  const result = wg.renderWaveField(spec);
  const steps = result.probeSignals[0].length;
  const bin = new Float32Array(steps * spec.probes.length);
  const probes = spec.probes.map((p, i) => {
    bin.set(result.probeSignals[i], i * steps);
    return {
      x: p.x,
      y: p.y,
      onset: wg.measureOnset(result.probeSignals[i]),
      peak: wg.signalPeak(result.probeSignals[i]),
    };
  });
  const meta = {
    fixture: name,
    generatedBy: 'frozen-in-flames-studio v1.3.0 src/audio/wavegrid.ts (TypeScript, unmodified)',
    spec,
    appliedCourant: result.grid.courant,
    courantClamped: result.grid.courantClamped,
    steps,
    probes,
  };
  writeFileSync(join(outDir, `${name}.json`), JSON.stringify(meta, null, 2) + '\n');
  writeFileSync(join(outDir, `${name}.bin`), Buffer.from(bin.buffer, bin.byteOffset, bin.byteLength));
  console.log(`${name}: steps=${steps} appliedCourant=${meta.appliedCourant} clamped=${meta.courantClamped} onsets=${probes.map((p) => p.onset).join(',')} peaks=${probes.map((p) => p.peak.toFixed(6)).join(',')}`);
}

gridFixture('reference-main', 0.5, 0.25);
gridFixture('reference-clamp', 0.99, 0.1);

const directions = [
  [0, 0], [90, 0], [-90, 0], [180, 0], [30, 0], [45, 20], [-120, -30], [0, 90], [200, 120],
];
const ambi = {
  generatedBy: 'frozen-in-flames-studio v1.3.0 src/audio/ambisonics.ts (TypeScript, unmodified)',
  rows: directions.map(([azimuth, elevation]) => ({
    azimuth,
    elevation,
    encode: amb.encodeGains(azimuth, elevation),
    stereo: amb.decodeStereoGains(azimuth, elevation),
    binaural: amb.binauralDecode(azimuth, elevation),
  })),
};
writeFileSync(join(outDir, 'reference-ambi.json'), JSON.stringify(ambi, null, 2) + '\n');
console.log(`reference-ambi: ${ambi.rows.length} directions`);
