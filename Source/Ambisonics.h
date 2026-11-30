#pragma once

/**
 * Ambisonics.h — First-Order Ambisonic Panner (native port).
 *
 * Mechanism-for-mechanism C++ port of the Frozen In Flames Studio's
 * shipped TypeScript module src/audio/ambisonics.ts (Studio v1.3.0):
 * the pure gain functions only (the Web Audio graph class has no
 * native counterpart here; the JUCE application applies these same
 * numbers to its output gains, delays and shelf, so the readout and
 * the audio cannot drift apart, exactly as in the web suite).
 *
 * First-order ambisonics, and only first order: a mono signal is
 * encoded to the four SN3D/ACN channels W, X, Y, Z from a direction,
 * using the standard first-order spherical-harmonic gains. Nothing
 * here is higher-order, and no channel count above four exists.
 *
 * Stated convention (used by every function and test):
 * azimuth 0 is front, positive azimuth turns LEFT (counterclockwise
 * seen from above), range -180..180 degrees. Elevation 0 is the
 * horizontal plane, +90 is directly above. With azimuth/elevation in
 * radians (az, el):
 *
 *   W = 1/sqrt(2)
 *   X = cos(el) * cos(az)     (front/back)
 *   Y = cos(el) * sin(az)     (left/right)
 *   Z = sin(el)               (up/down)
 *
 * Decodes:
 * - Stereo: a virtual cardioid microphone pair at +/-30 degrees.
 * - Headphone: a generic first-order binaural decode: virtual
 *   cardioid pair at +/-65 degrees, a fixed interaural time
 *   difference (up to 0.7 ms, proportional to sin(azimuth)), and a
 *   fixed high-shelf difference between the ears. It is built from
 *   these stated constants. It is NOT an HRTF render: no SOFA file
 *   is loaded, measured, or claimed anywhere in this port.
 */

namespace ambisonics
{

/** The four first-order channel gains for one direction (SN3D). */
struct AmbiGains
{
    double w, x, y, z;
};

/** Wrap an azimuth in degrees into [-180, 180]. */
double wrapAzimuth (double azimuthDeg);

/** Clamp an elevation in degrees into [-90, 90]. */
double clampElevation (double elevationDeg);

/**
 * First-order SN3D encode gains for a direction. The directional
 * components are the first-order spherical harmonics; W carries the
 * SN3D 1/sqrt(2) scaling.
 */
AmbiGains encodeGains (double azimuthDeg, double elevationDeg);

/** Half-angle of the virtual stereo microphone pair, in degrees. */
extern const double STEREO_MIC_HALF_ANGLE;

/**
 * Stereo decode gains for a source encoded at the given direction:
 * what the left and right channels receive. Front decodes equally;
 * anything off-centre decodes unequally.
 */
struct StereoGains { double left, right; };
StereoGains decodeStereoGains (double azimuthDeg, double elevationDeg);

/** Half-angle of the virtual headphone microphone pair, in degrees. */
extern const double HEADPHONE_MIC_HALF_ANGLE;
/** Largest interaural time difference the headphone decode applies, in seconds. */
extern const double MAX_ITD_SEC;
/** Largest high-shelf difference between ears, in dB (near ear +, far ear -). */
extern const double MAX_SHELF_DB;
/** Shelf frequency of the headphone decode's fixed shelf filters, in Hz. */
extern const double SHELF_FREQ_HZ;

struct BinauralDecode
{
    double leftGain, rightGain;
    /** Delay applied to the left ear, in seconds (the far ear is delayed). */
    double leftDelaySec;
    /** Delay applied to the right ear, in seconds. */
    double rightDelaySec;
    /** High-shelf gain for the left ear, in dB. */
    double leftShelfDb;
    /** High-shelf gain for the right ear, in dB. */
    double rightShelfDb;
};

/**
 * The generic headphone decode for a direction: cardioid pair at
 * +/-65 degrees, ITD proportional to sin(azimuth) applied to the far
 * ear, and a shelf difference proportional to sin(azimuth). At front
 * both ears are identical: equal gains, no delay, no shelf.
 */
BinauralDecode binauralDecode (double azimuthDeg, double elevationDeg);

} // namespace ambisonics
