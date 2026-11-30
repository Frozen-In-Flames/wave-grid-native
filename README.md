# Wave Grid Native

A native standalone application carrying the Frozen In Flames Studio's
Wave Grid suite (Studio v1.3.0) out of the browser: a finite-difference
wave grid you can strike and listen to through movable probes, with a
first-order ambisonic panner on the output. The DSP is a
mechanism-for-mechanism C++ port of the Studio's shipped TypeScript
modules (`src/audio/wavegrid.ts`, `src/audio/ambisonics.ts`), carried
by a JUCE standalone application with native JUCE components for the
interface. JUCE is the framework used; it is not the product name, and
no part of this application is the Studio's web page in a web view.

**Status: v1.0.0, Linux.** Built and verified in a headless Linux
sandbox: the fixture comparison and smoke run recorded in
`VERIFICATION.md` are the proof standard for this release, and that
file also states plainly what could not be verified there (physical
audio hardware, real MIDI input, other platforms).

## What it is

- **Finite-Difference Wave Grid** (`Source/WaveGrid.cpp`): a 2D FDTD
  leapfrog pressure grid (64 / 96 / 128 cells, 96 default), Courant
  number clamped to the 2D stability limit with the same 0.999 safety
  factor the web suite applies, reflective or absorbing (three-ring
  sponge) boundaries, global damping, raised-cosine strikes, tone and
  signal excitation, and movable bilinear-read probes.
- **First-Order Ambisonic Panner** (`Source/Ambisonics.cpp`): SN3D
  encode (W, X, Y, Z) under the web suite's stated convention
  (0 degrees = front, positive azimuth = left), a stereo decode
  through a virtual cardioid pair at +/-30 degrees, and a generic
  headphone decode (+/-65 degree pair, fixed ITD up to 0.7 ms, fixed
  shelf). First order only: no higher-order ambisonics, no SOFA, no
  HRTF, and none is claimed.
- **The application** (`Source/MainComponent.cpp`): JUCE's audio
  device layer drives the same DSP code in real time, one FDTD step
  per output sample; excitation comes from clicking the field view,
  the Strike button, MIDI note-on input, or a loaded audio stem
  injected one sample per step. The field view draws the actual grid
  pressure state; the probes are draggable.
- **Offline render mode**: `WaveGridNative --render-fixture
  <spec.json> <out.wav> <sidecar.json>` runs the identical DSP with
  no audio device and no display, writes the probe signals as a
  float32 WAV plus a JSON sidecar of measured onsets, peaks, the
  applied Courant number, and the clamp flag.

## What it is not

Not implemented, and not claimed anywhere:

- Plugin formats (VST3, AU, AAX). This is a standalone application
  only; no plugin host exists in the build environment, so no plugin
  build could be verified, and an unverified format is not shipped.
- WebView hosting of the Studio web app (on Linux that would also
  still be the browser's audio engine, not native audio).
- Any DSP the web suite does not have: no differentiability, no
  multi-resolution STFT loss, no 7th-order / 64-channel ambisonics,
  no SOFA HRTF, no wave field synthesis, no 3D grid, and no neural
  component of any kind. Nothing here trains or runs a network.
- Native ports of the other Studio suites.
- Verified macOS or Windows builds. The CMake project is portable in
  principle; only Linux has been built and verified.
- Verified real-time playback on audio hardware. The build sandbox
  has no audio device; the real-time path runs the same DSP code as
  the verified offline path, but device playback is unproven there
  and is proven only by running the app on a real machine.

## Verification

The port is checked against the web suite's own output, not against
its own claims:

- `tools/generate-fixtures.mjs` runs the Studio's unmodified
  TypeScript modules (Node) and writes reference fixtures into
  `fixtures/`: two grid renders (a 96 x 96 impulse fixture at Courant
  0.5, and the same fixture with a 0.99 Courant request that clamps)
  plus a nine-direction ambisonics gain table.
- `WaveGridNativeTests` (a console target) renders the same
  specifications with the C++ port and compares. The pass bars are
  written in the test source and were set before any run: probe
  onsets within 2 samples at 48 kHz, waveform RMS relative error
  within 1e-4, ambisonic gains within 1e-6. Negative controls are
  part of the suite: a render compared against the wrong probe's
  reference must fail, a render with the Courant clamp sabotaged off
  must fail, ear-swapped decodes must fail, and the silence check
  must reject a struck render. Measured results for this release are
  recorded in `VERIFICATION.md`.
- The application binary's own `--render-fixture` output is compared
  against the same reference with `tools/compare-wav.mjs`.
- The GUI is smoke-run under Xvfb (virtual framebuffer): it opens,
  strikes and steps the field, snapshots its window, and exits
  cleanly. That is a smoke check, not a user test.

## Building

Requires CMake 3.22+, a C++17 compiler, and the JUCE Linux
dependencies (ALSA, FreeType, X11 development files). JUCE is fetched
by CMake FetchContent, pinned to the tagged release **8.0.15**.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j2
./build/WaveGridNativeTests fixtures
./build/WaveGridNative_artefacts/Release/Wave\ Grid\ Native \
    --render-fixture fixtures/reference-main.json /tmp/render.wav /tmp/render.json
node tools/compare-wav.mjs /tmp/render.wav fixtures/reference-main
```

## Licence

AGPLv3 (see `LICENSE`). The Studio this suite comes from is
Apache-2.0, but the JUCE framework is dual-licensed under AGPLv3 and
the commercial JUCE licence, so a combined native application built
on JUCE cannot simply inherit the Studio's licence. This project
takes JUCE's AGPLv3 option and licenses its own code AGPLv3 to
match: the project stays fully open, and the Studio repository keeps
its Apache-2.0 licence untouched. The JUCE framework itself remains
under its own licence terms either way.
