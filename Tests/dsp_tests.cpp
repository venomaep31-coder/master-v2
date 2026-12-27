#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include <cstdio>
#include <map>

static constexpr double sr = 48000.0;
static constexpr int order = 15, N = 1 << order;
static int failures = 0;

static void check (const char* name, bool ok, double value) {
    std::printf ("%s  %-44s %9.2f\n", ok ? "PASS" : "FAIL", name, value);
    if (! ok) ++failures;
}

// Renders a sine; returns the latency-compensated steady-state left channel.
static std::vector<float> render (const std::map<juce::String, float>& params, double freq, float amp, int* latency = nullptr) {
    CurveClipProcessor p;
    for (auto& [id, v] : params) {
        auto* q = p.apvts.getParameter (id);
        q->setValueNotifyingHost (q->convertTo0to1 (v));
    }
    p.prepareToPlay (sr, 512);
    const int lat = p.getLatencySamples(), skip = 24000, total = skip + N + lat;
    if (latency) *latency = lat;
    std::vector<float> out;
    juce::AudioBuffer<float> b (2, 512);
    juce::MidiBuffer midi;
    for (int pos = 0; pos < total; pos += 512) {
        for (int i = 0; i < 512; ++i) {
            const float x = amp * (float) std::sin (juce::MathConstants<double>::twoPi * freq * (pos + i) / sr);
            b.setSample (0, i, x); b.setSample (1, i, x);
        }
        p.processBlock (b, midi);
        for (int i = 0; i < 512; ++i) out.push_back (b.getSample (0, i));
    }
    return { out.begin() + skip + lat, out.begin() + skip + lat + N };
}

// Energy outside the harmonics of the given bin, relative to the fundamental (dB).
static double residual (const std::vector<float>& x, int bin, bool keepHarmonics, double topHz = sr / 2) {
    juce::dsp::FFT fft (order);
    std::vector<float> d (2 * N, 0.0f);
    std::copy (x.begin(), x.end(), d.begin());   // coherent sampling: no window needed
    fft.performFrequencyOnlyForwardTransform (d.data());
    double other = 1e-20;
    for (int i = 1; i < (int) (topHz * N / sr); ++i)
        if (i != bin && ! (keepHarmonics && i % bin == 0)) other += (double) d[(size_t) i] * d[(size_t) i];
    return 10.0 * std::log10 (other / ((double) d[(size_t) bin] * d[(size_t) bin]));
}

int main (int argc, char** argv) {
    juce::ScopedJuceInitialiser_GUI init;
    const int bin = 3413;                               // about 5 kHz, coherent
    const double f = bin * sr / N;

    for (float os : { 0.f, 2.f }) {                     // null test: 0% mix
        int lat = 0;
        const auto y = render ({ { "mix", 0.f }, { "drive", 24.f }, { "os", os } }, f, 0.25f, &lat);
        double err = 0;
        for (int i = 0; i < N; ++i)
            err = std::max (err, std::abs ((double) y[(size_t) i] - 0.25 * std::sin (juce::MathConstants<double>::twoPi * f * (24000 + i) / sr)));
        check (os == 0 ? "null at 0% mix, 1x (peak error dB)" : "null at 0% mix, 4x (peak error dB)", err < 1e-5, 20 * std::log10 (err + 1e-12));
    }
    {
        const auto y = render ({ { "os", 0.f }, { "soft", 0.f } }, f, 0.25f);
        const double r = residual (y, bin, false);
        check ("THD+N at unity, no clipping (dB)", r < -90, r);
    }
    const std::map<juce::String, float> hard { { "drive", 18.f }, { "soft", 0.f }, { "limiter", 0.f } };
    double alias[3] {};
    const float factors[] { 0.f, 2.f, 4.f };
    const char* names[] { "aliasing 1x (dB)", "aliasing 4x IIR (dB)", "aliasing 16x IIR (dB)" };
    for (int i = 0; i < 3; ++i) {
        auto p = hard; p["os"] = factors[i];
        alias[i] = residual (render (p, f, 0.5f), bin, true);
        check (names[i], i == 0 || alias[i] < alias[0] - 10, alias[i]);
    }
    for (float type : { 0.f, 1.f }) {
        auto p = hard; p["os"] = 4.f; p["osType"] = type;
        const double r = residual (render (p, f, 0.5f), bin, true, 20000.0);
        check (type == 0 ? "aliasing below 20 kHz, 16x IIR (dB)" : "aliasing below 20 kHz, 16x FIR (dB)", r < -40, r);
    }
    {
        const auto y = render ({ { "drive", 24.f }, { "limCeil", -1.f }, { "os", 2.f } }, 997.0, 0.9f);
        float peak = 0;
        for (float v : y) peak = std::max (peak, std::abs (v));
        const double db = juce::Decibels::gainToDecibels (peak);
        check ("limiter sample peak, ceiling -1 (dBFS)", db <= -0.99, db);
    }
    for (int i = 0; i < 7; ++i) {
        CurveClipProcessor p;
        p.setCurve (cc::CurveModel::preset (i));
        juce::MemoryBlock state;
        p.getStateInformation (state);
        CurveClipProcessor q;
        q.setStateInformation (state.getData(), (int) state.getSize());
        if (p.curve().toString() != q.curve().toString()) check ("state round trip", false, i);
    }
    check ("state round trip, all curve presets", true, 7);

    if (argc > 1) {                                     // optional UI screenshot
        CurveClipProcessor p;
        auto set = [&] (const char* id, float v) { auto* q = p.apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); };
        set ("b1on", 1); set ("b1gain", 5); set ("b5on", 1); set ("b5gain", -7); set ("b5q", 2); set ("b9on", 1); set ("b9gain", 3); set ("b9type", 2);
        p.setCurve (cc::CurveModel::preset (2));
        p.prepareToPlay (sr, 512);
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
        auto image = ed->createComponentSnapshot (ed->getLocalBounds());
        juce::File out (juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]));
        out.deleteFile();
        juce::FileOutputStream stream (out);
        juce::PNGImageFormat().writeImageToStream (image, stream);
    }
    return failures;
}
