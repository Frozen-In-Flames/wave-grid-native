#include "Ambisonics.h"

#include <algorithm>
#include <cmath>

#include "TestHooks.h"

namespace ambisonics
{

namespace
{
    constexpr double DEG = 3.14159265358979311600 / 180.0; // JS Math.PI / 180
    constexpr double SQRT1_2 = 0.70710678118654752440;
    constexpr double SQRT2 = 1.41421356237309504880;

    /** Decode a first-order field through one virtual cardioid at `micAzimuthDeg` (horizontal). */
    double cardioidDecode (const AmbiGains& g, double micAzimuthDeg)
    {
        const double m = micAzimuthDeg * DEG;
        // Cardioid = omni + dipole toward the mic direction, equal weights.
        // The omni term uses sqrt(2)*W so a front source reads 1 before the
        // dipole term is added; the 0.5 is the cardioid's own scaling.
        return 0.5 * (SQRT2 * g.w + g.x * std::cos (m) + g.y * std::sin (m));
    }
}

const double STEREO_MIC_HALF_ANGLE = 30.0;
const double HEADPHONE_MIC_HALF_ANGLE = 65.0;
const double MAX_ITD_SEC = 0.0007;
const double MAX_SHELF_DB = 6.0;
const double SHELF_FREQ_HZ = 4000.0;

double wrapAzimuth (double azimuthDeg)
{
    double a = std::fmod (azimuthDeg, 360.0);
    if (a > 180.0)
        a -= 360.0;
    if (a < -180.0)
        a += 360.0;
    return a;
}

double clampElevation (double elevationDeg)
{
    return std::max (-90.0, std::min (90.0, elevationDeg));
}

AmbiGains encodeGains (double azimuthDeg, double elevationDeg)
{
    const double az = wrapAzimuth (azimuthDeg) * DEG;
    const double el = clampElevation (elevationDeg) * DEG;
    const double cosEl = std::cos (el);
    return {
        SQRT1_2,
        cosEl * std::cos (az),
        cosEl * std::sin (az),
        std::sin (el),
    };
}

StereoGains decodeStereoGains (double azimuthDeg, double elevationDeg)
{
    const AmbiGains g = encodeGains (azimuthDeg, elevationDeg);
    StereoGains out {
        cardioidDecode (g, STEREO_MIC_HALF_ANGLE),
        cardioidDecode (g, -STEREO_MIC_HALF_ANGLE),
    };
    // TEST-ONLY sabotage (negative control): mode 2 swaps the ears.
    if (wgtest::sabotage() == 2)
        std::swap (out.left, out.right);
    return out;
}

BinauralDecode binauralDecode (double azimuthDeg, double elevationDeg)
{
    const AmbiGains g = encodeGains (azimuthDeg, elevationDeg);
    const double lateral = std::sin (wrapAzimuth (azimuthDeg) * DEG); // +1 = hard left
    const double itd = MAX_ITD_SEC * std::abs (lateral);
    BinauralDecode out {
        cardioidDecode (g, HEADPHONE_MIC_HALF_ANGLE),
        cardioidDecode (g, -HEADPHONE_MIC_HALF_ANGLE),
        lateral < 0 ? itd : 0.0,
        lateral > 0 ? itd : 0.0,
        MAX_SHELF_DB * lateral,
        -MAX_SHELF_DB * lateral,
    };
    // TEST-ONLY sabotage (negative control): mode 2 swaps the ears.
    if (wgtest::sabotage() == 2)
    {
        std::swap (out.leftGain, out.rightGain);
        std::swap (out.leftDelaySec, out.rightDelaySec);
        std::swap (out.leftShelfDb, out.rightShelfDb);
    }
    return out;
}

} // namespace ambisonics
