#pragma once

#include <cstddef>
#include <vector>

/**
 * WaveGrid.h — Finite-Difference Wave Grid (native port).
 *
 * Mechanism-for-mechanism C++ port of the Frozen In Flames Studio's
 * shipped TypeScript module src/audio/wavegrid.ts (Studio v1.3.0).
 * Same update equation, same Courant clamp, same boundary sponge,
 * same excitation and probe behaviour, so this port's output is
 * numerically comparable against the TypeScript module's own output.
 *
 * A 2D grid of pressure cells advanced by the finite-difference form
 * of the acoustic wave equation (the standard FDTD leapfrog update):
 *
 *   next[i] = 2*cur[i] - prev[i] + c^2 * (left + right + up + down - 4*cur[i])
 *
 * where c is the Courant number, c = waveSpeed * dt / dx. In 2D the
 * update is stable only for c^2 <= 1/2, so the Courant number is
 * CLAMPED by this module: requesting a larger step does not speed
 * the wave up, it clamps, and the clamp is reported on the grid
 * (courantClamped) and in the return of setCourant. There is no
 * code path that steps the grid with an unclamped Courant number.
 * The applied clamp sits a hair under the limit (a 0.999 factor):
 * exactly at c^2 = 1/2 the checkerboard mode has a double root at
 * lambda = -1 and grows linearly, so the limit itself is marginally
 * unstable; just under it the field stays bounded indefinitely.
 *
 * A global damping coefficient scales each step's result by
 * (1 - damping); damping 0 is the lossless update. Boundaries are
 * either reflective (zero-gradient: a missing neighbour reads as the
 * cell itself, so waves reflect) or absorbing (a three-ring damping
 * sponge at the edges, a first-order approximation of an open
 * boundary; it is a sponge, not a Mur/PML boundary, and is named so).
 *
 * Numeric-fidelity note: the TypeScript module stores its fields in
 * Float32Array and computes in float64, rounding once per store.
 * This port does the same: float storage, double arithmetic.
 */

namespace wavegrid
{

/** The 2D stability limit for the Courant number: c <= sqrt(1/2). */
extern const double MAX_COURANT_2D;

/**
 * Safety factor on the applied clamp: the applied Courant number
 * never exceeds MAX_COURANT_2D * COURANT_SAFETY (see the header note
 * on the checkerboard mode's marginal instability at the limit).
 */
extern const double COURANT_SAFETY;

enum class BoundaryMode { reflective, absorbing };

struct WaveGridOptions
{
    /** Grid width and height in cells. Default 96. */
    int size = 96;
    /** Requested Courant number. Default 0.5. Clamped to MAX_COURANT_2D. */
    double courant = 0.5;
    bool courantSet = true;
    /** Per-step damping, 0 (lossless) to 0.2. Default 0.002. */
    double damping = 0.002;
    /** Boundary behaviour. Default reflective. */
    BoundaryMode boundary = BoundaryMode::reflective;
};

struct CourantResult
{
    /** The Courant number actually in force after clamping. */
    double applied;
    /** True when the request exceeded the 2D stability limit. */
    bool clamped;
};

class WaveGrid
{
public:
    explicit WaveGrid (const WaveGridOptions& opts = WaveGridOptions());

    int getSize() const { return size; }

    /** The Courant number actually in force (never above MAX_COURANT_2D). */
    double getCourant() const { return courant_; }

    /** True when the last Courant request had to be clamped to the stability limit. */
    bool courantClamped = false;

    double damping;
    BoundaryMode boundary;

    /** Current pressure field, row-major, size*size. */
    std::vector<float> cur;

    /**
     * Request a new Courant number. Requests above the 2D stability
     * limit are clamped, never honoured; the result says which happened.
     */
    CourantResult setCourant (double requested);

    /** Zero the field. */
    void reset();

    /**
     * Inject a raised-cosine pressure bump centred at (cx, cy) in cell
     * coordinates, with the given radius in cells. This sets an initial
     * DISPLACEMENT with zero initial velocity: the bump is written to
     * both time levels (current and previous). Writing it to the
     * current level only would hand the field a spurious initial
     * velocity, and in a closed grid the mean pressure would then
     * drift linearly forever (the constant mode integrates velocity);
     * with both levels equal the strike is a pluck, and a lossless
     * grid's energy stays bounded.
     */
    void strike (double cx, double cy, double amplitude = 1.0, double radius = 2.0);

    /** Add a single-sample value at the nearest cell to (x, y). */
    void inject (double x, double y, double value);

    /** Pressure at (x, y) in cell coordinates, bilinearly interpolated. */
    double read (double x, double y) const;

    /** Advance the simulation one step (one sample at the simulation rate). */
    void step();

    /** Sum of squared pressure over the grid (a field-energy proxy). */
    double pressureEnergy() const;

    /** Largest absolute pressure anywhere in the current field. */
    double maxAbs() const;

private:
    int size;
    double courant_;
    std::vector<float> prev;
    std::vector<float> next;
};

/** A probe (pickup) position in cell coordinates. */
struct ProbePoint
{
    double x, y;
};

struct Excitation
{
    enum class Kind { impulse, tone, signal } kind = Kind::impulse;
    double x = 0, y = 0;
    double amplitude = 1.0;
    bool amplitudeSet = false;
    // impulse
    double radius = 2.0;
    bool radiusSet = false;
    // tone
    double frequency = 0.0;   // Hz, against the render's simulation rate
    double durationSec = 0.0; // burst length in seconds
    // signal
    std::vector<float> signal; // one sample injected per simulation step
    double gain = 1.0;
    bool gainSet = false;
};

struct RenderWaveOptions : WaveGridOptions
{
    /** Simulation rate in steps per second (one FDTD step per step). */
    double sampleRate = 48000.0;
    /** Render length in seconds. */
    double seconds = 0.0;
    Excitation excitation;
    std::vector<ProbePoint> probes;
    /** Capture a copy of the field every this many steps (for display). 0 = never. */
    int snapshotEvery = 0;
};

struct RenderWaveResult
{
    /** One signal per probe, at the simulation rate. */
    std::vector<std::vector<float>> probeSignals;
    /** Field snapshots (copies of the grid), when snapshotEvery was set. */
    std::vector<std::vector<float>> snapshots;
    /** The grid after the render, for inspection. */
    WaveGrid grid;
};

/**
 * Run a field offline: apply the excitation, step the grid for the
 * requested duration, and record every probe once per step.
 * Deterministic: the same options always produce the same signals.
 */
RenderWaveResult renderWaveField (const RenderWaveOptions& opts);

/**
 * First index where |signal| reaches `ratio` of the signal's own peak,
 * or -1 for a silent signal. Used to measure when a wavefront arrives
 * at a probe.
 */
int measureOnset (const std::vector<float>& signal, double ratio = 0.05);

/** Peak absolute value of a signal (0 for an empty or silent signal). */
double signalPeak (const std::vector<float>& signal);

/**
 * Linear-interpolation resampling to a new length. Used to bring
 * probe signals recorded at the simulation rate up to the audio
 * device's sample rate for playback.
 */
std::vector<float> resampleLinear (const std::vector<float>& signal, int outLength);

} // namespace wavegrid
