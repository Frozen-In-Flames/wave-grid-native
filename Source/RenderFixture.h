#pragma once

#include <string>

/**
 * RenderFixture — the offline `--render-fixture` mode of the app binary.
 *
 * Runs the identical DSP the GUI drives, with no audio device and no
 * display: takes a fixture specification JSON (the same "spec" shape
 * the reference fixtures carry; a file containing a top-level "spec"
 * object is also accepted), renders it, and writes the probe signals
 * as a float32 WAV (one channel per probe) plus a JSON sidecar of
 * measured onsets and peaks, the applied Courant number, and the
 * clamp flag. This mode is the verification surface for the native
 * port and a real feature: the grid as an offline room-effect
 * renderer.
 *
 * Returns a process exit code. Uses only juce_core-level facilities;
 * it runs before any GUI initialisation in main().
 */
int runRenderFixture (const std::string& specPath,
                      const std::string& wavPath,
                      const std::string& sidecarPath);
