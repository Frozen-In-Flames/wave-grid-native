#include "WaveGrid.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include "TestHooks.h"

namespace wavegrid
{

const double MAX_COURANT_2D = 0.70710678118654752440; // sqrt(1/2), as JS Math.SQRT1_2
const double COURANT_SAFETY = 0.999;

namespace
{
    constexpr double pi = 3.14159265358979311600; // JS Math.PI

    CourantResult clampCourant (double requested)
    {
        if (! std::isfinite (requested) || requested <= 0)
            throw std::range_error ("Courant number must be positive and finite");

        // TEST-ONLY sabotage (negative control): mode 1 disables the clamp.
        if (wgtest::sabotage() == 1)
            return { requested, false };

        const double cap = MAX_COURANT_2D * COURANT_SAFETY;
        if (requested > cap)
            return { cap, true };
        return { requested, false };
    }

    // JavaScript Math.round: half rounds toward +infinity.
    double jsRound (double v) { return std::floor (v + 0.5); }
}

WaveGrid::WaveGrid (const WaveGridOptions& opts)
    : damping (opts.damping), boundary (opts.boundary)
{
    const int sz = opts.size;
    if (sz < 16 || sz > 256)
        throw std::range_error ("grid size must be an integer in [16, 256]");
    size = sz;

    const auto c = clampCourant (opts.courant);
    courant_ = c.applied;
    courantClamped = c.clamped;

    if (! std::isfinite (opts.damping) || opts.damping < 0 || opts.damping > 0.2)
        throw std::range_error ("damping must be in [0, 0.2]");

    cur.assign ((std::size_t) size * (std::size_t) size, 0.0f);
    prev.assign ((std::size_t) size * (std::size_t) size, 0.0f);
    next.assign ((std::size_t) size * (std::size_t) size, 0.0f);
}

CourantResult WaveGrid::setCourant (double requested)
{
    const auto c = clampCourant (requested);
    courant_ = c.applied;
    courantClamped = c.clamped;
    return c;
}

void WaveGrid::reset()
{
    std::fill (cur.begin(), cur.end(), 0.0f);
    std::fill (prev.begin(), prev.end(), 0.0f);
    std::fill (next.begin(), next.end(), 0.0f);
}

void WaveGrid::strike (double cx, double cy, double amplitude, double radius)
{
    const int n = size;
    const double r = std::max (0.5, radius);
    const int x0 = std::max (0, (int) std::floor (cx - r));
    const int x1 = std::min (n - 1, (int) std::ceil (cx + r));
    const int y0 = std::max (0, (int) std::floor (cy - r));
    const int y1 = std::min (n - 1, (int) std::ceil (cy + r));
    for (int y = y0; y <= y1; ++y)
    {
        for (int x = x0; x <= x1; ++x)
        {
            const double d = std::hypot ((double) x - cx, (double) y - cy);
            if (d <= r)
            {
                const double v = amplitude * 0.5 * (1.0 + std::cos ((pi * d) / r));
                const std::size_t i = (std::size_t) y * (std::size_t) n + (std::size_t) x;
                cur[i]  = (float) ((double) cur[i] + v);
                prev[i] = (float) ((double) prev[i] + v);
            }
        }
    }
}

void WaveGrid::inject (double x, double y, double value)
{
    const int n = size;
    const int xi = std::max (0, std::min (n - 1, (int) jsRound (x)));
    const int yi = std::max (0, std::min (n - 1, (int) jsRound (y)));
    const std::size_t i = (std::size_t) yi * (std::size_t) n + (std::size_t) xi;
    cur[i] = (float) ((double) cur[i] + value);
}

double WaveGrid::read (double x, double y) const
{
    const int n = size;
    const double xc = std::max (0.0, std::min ((double) n - 1.001, x));
    const double yc = std::max (0.0, std::min ((double) n - 1.001, y));
    const int x0 = (int) std::floor (xc);
    const int y0 = (int) std::floor (yc);
    const double fx = xc - x0;
    const double fy = yc - y0;
    const std::size_t i = (std::size_t) y0 * (std::size_t) n + (std::size_t) x0;
    const double top = (double) cur[i] * (1.0 - fx) + (double) cur[i + 1] * fx;
    const double bot = (double) cur[i + (std::size_t) n] * (1.0 - fx)
                     + (double) cur[i + (std::size_t) n + 1] * fx;
    return top * (1.0 - fy) + bot * fy;
}

void WaveGrid::step()
{
    const int n = size;
    const double c2 = courant_ * courant_;
    const double damp = 1.0 - damping;
    for (int y = 0; y < n; ++y)
    {
        const int row = y * n;
        const int up = y > 0 ? row - n : row;
        const int down = y < n - 1 ? row + n : row;
        for (int x = 0; x < n; ++x)
        {
            const int i = row + x;
            const double left  = x > 0     ? (double) cur[(std::size_t) i - 1] : (double) cur[(std::size_t) i];
            const double right = x < n - 1 ? (double) cur[(std::size_t) i + 1] : (double) cur[(std::size_t) i];
            const double centre = (double) cur[(std::size_t) i];
            next[(std::size_t) i] = (float) (
                (2.0 * centre - (double) prev[(std::size_t) i]
                 + c2 * (left + right + (double) cur[(std::size_t) (up + x)]
                         + (double) cur[(std::size_t) (down + x)] - 4.0 * centre))
                * damp);
        }
    }
    if (boundary == BoundaryMode::absorbing)
    {
        // Three-ring damping sponge: an approximate open boundary.
        const double rings[3][2] = { { 0.0, 0.4 }, { 1.0, 0.75 }, { 2.0, 0.92 } };
        for (const auto& ringPair : rings)
        {
            const int lo = (int) ringPair[0];
            const double scale = ringPair[1];
            const int hi = n - 1 - lo;
            if (lo > hi)
                break;
            for (int x = lo; x <= hi; ++x)
            {
                next[(std::size_t) lo * (std::size_t) n + (std::size_t) x] =
                    (float) ((double) next[(std::size_t) lo * (std::size_t) n + (std::size_t) x] * scale);
                next[(std::size_t) hi * (std::size_t) n + (std::size_t) x] =
                    (float) ((double) next[(std::size_t) hi * (std::size_t) n + (std::size_t) x] * scale);
            }
            for (int y = lo + 1; y < hi; ++y)
            {
                next[(std::size_t) y * (std::size_t) n + (std::size_t) lo] =
                    (float) ((double) next[(std::size_t) y * (std::size_t) n + (std::size_t) lo] * scale);
                next[(std::size_t) y * (std::size_t) n + (std::size_t) hi] =
                    (float) ((double) next[(std::size_t) y * (std::size_t) n + (std::size_t) hi] * scale);
            }
        }
    }
    // Rotate buffers: next becomes current, current becomes previous,
    // the old previous buffer is reused as the next scratch buffer.
    std::swap (prev, next);
    std::swap (prev, cur);
}

double WaveGrid::pressureEnergy() const
{
    double e = 0.0;
    for (float v : cur)
        e += (double) v * (double) v;
    return e;
}

double WaveGrid::maxAbs() const
{
    double m = 0.0;
    for (float v : cur)
    {
        const double a = std::abs ((double) v);
        if (a > m)
            m = a;
    }
    return m;
}

RenderWaveResult renderWaveField (const RenderWaveOptions& opts)
{
    RenderWaveResult result;
    result.grid = WaveGrid (opts);
    WaveGrid& grid = result.grid;
    const int steps = std::max (1, (int) std::floor (opts.sampleRate * opts.seconds));
    result.probeSignals.assign (opts.probes.size(), std::vector<float> ((std::size_t) steps, 0.0f));
    const Excitation& ex = opts.excitation;

    if (ex.kind == Excitation::Kind::impulse)
        grid.strike (ex.x, ex.y, ex.amplitudeSet ? ex.amplitude : 1.0,
                     ex.radiusSet ? ex.radius : 2.0);

    const int burstSteps = ex.kind == Excitation::Kind::tone
        ? std::min (steps, (int) std::floor (ex.durationSec * opts.sampleRate))
        : 0;

    for (int s = 0; s < steps; ++s)
    {
        if (ex.kind == Excitation::Kind::tone && s < burstSteps)
        {
            const double env = 0.5 * (1.0 - std::cos ((2.0 * pi * (double) s)
                                                      / (double) std::max (1, burstSteps)));
            const double v = std::sin ((2.0 * pi * ex.frequency * (double) s) / opts.sampleRate) * env;
            grid.inject (ex.x, ex.y, (ex.amplitudeSet ? ex.amplitude : 1.0) * v);
        }
        else if (ex.kind == Excitation::Kind::signal && s < (int) ex.signal.size())
        {
            grid.inject (ex.x, ex.y, (ex.gainSet ? ex.gain : 1.0) * (double) ex.signal[(std::size_t) s]);
        }
        grid.step();
        for (std::size_t p = 0; p < opts.probes.size(); ++p)
            result.probeSignals[p][(std::size_t) s] = (float) grid.read (opts.probes[p].x, opts.probes[p].y);
        if (opts.snapshotEvery > 0 && s % opts.snapshotEvery == 0)
            result.snapshots.push_back (grid.cur);
    }
    return result;
}

int measureOnset (const std::vector<float>& signal, double ratio)
{
    double peak = 0.0;
    for (float v : signal)
    {
        const double a = std::abs ((double) v);
        if (a > peak)
            peak = a;
    }
    if (peak == 0.0)
        return -1;
    const double threshold = ratio * peak;
    for (std::size_t i = 0; i < signal.size(); ++i)
        if (std::abs ((double) signal[i]) >= threshold)
            return (int) i;
    return -1;
}

double signalPeak (const std::vector<float>& signal)
{
    double peak = 0.0;
    for (float v : signal)
    {
        const double a = std::abs ((double) v);
        if (a > peak)
            peak = a;
    }
    return peak;
}

std::vector<float> resampleLinear (const std::vector<float>& signal, int outLength)
{
    std::vector<float> out ((std::size_t) std::max (0, outLength), 0.0f);
    if (signal.empty() || out.empty())
        return out;
    if (signal.size() == 1)
    {
        std::fill (out.begin(), out.end(), signal[0]);
        return out;
    }
    const double scale = ((double) signal.size() - 1.0) / (double) std::max (1, (int) out.size() - 1);
    for (std::size_t i = 0; i < out.size(); ++i)
    {
        const double pos = (double) i * scale;
        const std::size_t i0 = (std::size_t) std::floor (pos);
        const double frac = pos - (double) i0;
        const double a = (double) signal[i0];
        const double b = (double) signal[std::min (signal.size() - 1, i0 + 1)];
        out[i] = (float) (a + (b - a) * frac);
    }
    return out;
}

} // namespace wavegrid
