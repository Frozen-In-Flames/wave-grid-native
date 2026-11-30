#include "RenderFixture.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>

#include <juce_core/juce_core.h>

#include "WaveGrid.h"

namespace
{
    // Minimal float32 (IEEE float, WAVE format 3) WAV writer: one
    // interleaved channel per probe. Written by hand so the file's
    // sample values are exactly the rendered float32 probe samples.
    bool writeFloatWav (const std::string& path,
                        const std::vector<std::vector<float>>& channels,
                        double sampleRate)
    {
        const std::uint32_t numChannels = (std::uint32_t) channels.size();
        const std::uint32_t numFrames = numChannels > 0 ? (std::uint32_t) channels[0].size() : 0;
        const std::uint32_t dataBytes = numFrames * numChannels * 4;
        std::ofstream f (path, std::ios::binary);
        if (! f)
            return false;
        auto u32 = [&f] (std::uint32_t v) { f.write (reinterpret_cast<const char*> (&v), 4); };
        auto u16 = [&f] (std::uint16_t v) { f.write (reinterpret_cast<const char*> (&v), 2); };
        auto tag = [&f] (const char* t) { f.write (t, 4); };
        tag ("RIFF"); u32 (36 + dataBytes); tag ("WAVE");
        tag ("fmt "); u32 (16); u16 (3); u16 ((std::uint16_t) numChannels);
        u32 ((std::uint32_t) sampleRate); u32 ((std::uint32_t) sampleRate * numChannels * 4);
        u16 ((std::uint16_t) (numChannels * 4)); u16 (32);
        tag ("data"); u32 (dataBytes);
        for (std::uint32_t i = 0; i < numFrames; ++i)
            for (std::uint32_t ch = 0; ch < numChannels; ++ch)
            {
                const float v = channels[ch][i];
                f.write (reinterpret_cast<const char*> (&v), 4);
            }
        return f.good();
    }

    double jsonNum (const juce::var& obj, const char* key, double fallback)
    {
        const auto v = obj.getProperty (juce::Identifier (key), juce::var());
        return v.isDouble() || v.isInt() || v.isInt64() ? (double) v : fallback;
    }
    bool jsonHas (const juce::var& obj, const char* key)
    {
        return obj.getDynamicObject() != nullptr
               && obj.getDynamicObject()->hasProperty (juce::Identifier (key));
    }
}

int runRenderFixture (const std::string& specPath,
                      const std::string& wavPath,
                      const std::string& sidecarPath)
{
    const juce::File specFile (specPath);
    const juce::var parsed = juce::JSON::parse (specFile.loadFileAsString());
    if (parsed.isVoid())
    {
        std::fprintf (stderr, "render-fixture: cannot parse spec JSON: %s\n", specPath.c_str());
        return 2;
    }
    const juce::var spec = jsonHas (parsed, "spec") ? parsed.getProperty ("spec", juce::var()) : parsed;

    wavegrid::RenderWaveOptions opts;
    opts.size = (int) jsonNum (spec, "size", 96);
    opts.courant = jsonNum (spec, "courant", 0.5);
    opts.damping = jsonNum (spec, "damping", 0.002);
    opts.boundary = spec.getProperty ("boundary", "reflective").toString() == "absorbing"
                        ? wavegrid::BoundaryMode::absorbing
                        : wavegrid::BoundaryMode::reflective;
    opts.sampleRate = jsonNum (spec, "sampleRate", 48000);
    opts.seconds = jsonNum (spec, "seconds", 0.25);

    const juce::var ex = spec.getProperty ("excitation", juce::var());
    const juce::String kind = ex.getProperty ("kind", "impulse").toString();
    opts.excitation.x = jsonNum (ex, "x", 0);
    opts.excitation.y = jsonNum (ex, "y", 0);
    if (kind == "tone")
    {
        opts.excitation.kind = wavegrid::Excitation::Kind::tone;
        opts.excitation.frequency = jsonNum (ex, "frequency", 0);
        opts.excitation.durationSec = jsonNum (ex, "durationSec", 0);
    }
    else if (kind == "signal")
    {
        opts.excitation.kind = wavegrid::Excitation::Kind::signal;
        const juce::var sig = ex.getProperty ("signal", juce::var());
        if (const auto* arr = sig.getArray())
            for (const auto& v : *arr)
                opts.excitation.signal.push_back ((float) (double) v);
    }
    else
    {
        opts.excitation.kind = wavegrid::Excitation::Kind::impulse;
    }
    if (jsonHas (ex, "amplitude")) { opts.excitation.amplitude = jsonNum (ex, "amplitude", 1); opts.excitation.amplitudeSet = true; }
    if (jsonHas (ex, "radius")) { opts.excitation.radius = jsonNum (ex, "radius", 2); opts.excitation.radiusSet = true; }
    if (jsonHas (ex, "gain")) { opts.excitation.gain = jsonNum (ex, "gain", 1); opts.excitation.gainSet = true; }

    const juce::var probes = spec.getProperty ("probes", juce::var());
    if (const auto* arr = probes.getArray())
        for (const auto& p : *arr)
            opts.probes.push_back ({ jsonNum (p, "x", 0), jsonNum (p, "y", 0) });
    if (opts.probes.empty())
    {
        std::fprintf (stderr, "render-fixture: spec has no probes\n");
        return 2;
    }

    const auto result = wavegrid::renderWaveField (opts);
    if (! writeFloatWav (wavPath, result.probeSignals, opts.sampleRate))
    {
        std::fprintf (stderr, "render-fixture: cannot write WAV: %s\n", wavPath.c_str());
        return 2;
    }

    auto* sidecar = new juce::DynamicObject();
    sidecar->setProperty ("renderedBy", "Wave Grid Native --render-fixture (C++ port of the Studio Wave Grid suite)");
    sidecar->setProperty ("appliedCourant", result.grid.getCourant());
    sidecar->setProperty ("courantClamped", result.grid.courantClamped);
    sidecar->setProperty ("sampleRate", opts.sampleRate);
    sidecar->setProperty ("steps", (int) result.probeSignals[0].size());
    juce::Array<juce::var> probeVars;
    for (std::size_t p = 0; p < opts.probes.size(); ++p)
    {
        auto* pv = new juce::DynamicObject();
        pv->setProperty ("x", opts.probes[p].x);
        pv->setProperty ("y", opts.probes[p].y);
        pv->setProperty ("onset", wavegrid::measureOnset (result.probeSignals[p]));
        pv->setProperty ("peak", wavegrid::signalPeak (result.probeSignals[p]));
        probeVars.add (juce::var (pv));
    }
    sidecar->setProperty ("probes", probeVars);
    const juce::File sidecarFile (sidecarPath);
    if (! sidecarFile.replaceWithText (juce::JSON::toString (juce::var (sidecar), true)))
    {
        std::fprintf (stderr, "render-fixture: cannot write sidecar: %s\n", sidecarPath.c_str());
        return 2;
    }
    std::printf ("render-fixture: %zu probes x %d steps at %.0f Hz, applied Courant %.15f (clamped: %s)\n",
                 opts.probes.size(), (int) result.probeSignals[0].size(), opts.sampleRate,
                 result.grid.getCourant(), result.grid.courantClamped ? "yes" : "no");
    return 0;
}
