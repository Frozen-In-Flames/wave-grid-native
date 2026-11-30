#pragma once

/**
 * TestHooks — test-only sabotage switches for the negative controls.
 *
 * These exist so the test harness can prove its comparisons actually
 * fail when the port is wrong: mode 1 disables the Courant clamp in
 * WaveGrid, mode 2 swaps the left/right outputs of the ambisonic
 * decoders. The application binary never sets a mode; the default is
 * 0 (no sabotage) and production code paths are unchanged at mode 0.
 */
namespace wgtest
{
    void setSabotage (int mode);
    int  sabotage();
}
