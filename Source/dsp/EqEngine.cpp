#include "EqEngine.h"
#include <algorithm>
#include <complex>

namespace cc {
SvfCoeffs SvfCoeffs::make (BandType type, double sr, float freq, float q, float gainDb) noexcept {
    SvfCoeffs c;
    const float A = std::pow (10.0f, gainDb / 40.0f);
    float g = (float) std::tan (3.14159265358979 * std::min ((double) freq, 0.49 * sr) / sr);
    float k = 1.0f / std::max (0.05f, q);
    switch (type) {
        case BandType::bell:      k /= A; c.m0 = 1; c.m1 = k * (A * A - 1); c.m2 = 0; break;
        case BandType::lowShelf:  g /= std::sqrt (A); c.m0 = 1; c.m1 = k * (A - 1); c.m2 = A * A - 1; break;
        case BandType::highShelf: g *= std::sqrt (A); c.m0 = A * A; c.m1 = k * (1 - A) * A; c.m2 = 1 - A * A; break;
        case BandType::tilt:      g *= std::sqrt (A); c.m0 = A; c.m1 = k * (1 - A); c.m2 = (1 - A * A) / A; break;
        case BandType::lowCut:    c.m0 = 1; c.m1 = -k; c.m2 = -1; break;
        case BandType::highCut:   c.m0 = 0; c.m1 = 0; c.m2 = 1; break;
        case BandType::notch:     c.m0 = 1; c.m1 = -k; c.m2 = 0; break;
        case BandType::bandPass:  c.m0 = 0; c.m1 = k; c.m2 = 0; break;
    }
    c.g = g; c.k = k;
    c.a1 = 1.0f / (1.0f + g * (g + k)); c.a2 = g * c.a1; c.a3 = g * c.a2;
    return c;
}

float SvfCoeffs::magnitude (double f, double rate) const noexcept {
    const std::complex<double> s (0.0, std::tan (3.14159265358979 * std::min (f, 0.499 * rate) / rate) / g);
    const auto d = s * s + (double) k * s + 1.0;
    return (float) std::abs ((double) m0 + ((double) m1 * s + (double) m2) / d);
}

int EqEngine::stagesFor (const BandParams& p) noexcept {
    return (p.type == BandType::lowCut || p.type == BandType::highCut) ? 1 << p.slope : 1;
}

float EqEngine::stageQ (const BandParams& p, int stage) noexcept {
    const int n = stagesFor (p);
    if (n == 1) return p.q;
    const float butter = 0.5f / std::cos (3.14159265f * (2.0f * stage + 1.0f) / (4.0f * n));
    return stage == n - 1 ? butter * p.q / 0.707f : butter;
}

void EqEngine::prepare (double rate) { sr = rate; reset(); }

void EqEngine::reset() noexcept {
    for (auto& b : bands) b = Band {};
    for (auto& m : meter) m.store (0);
    counter = 0;
}

void EqEngine::update (int i) noexcept {
    auto& b = bands[(size_t) i];
    const auto& t = target[(size_t) i];
    if (! t.on) {
        if (b.active) { b.s = {}; b.detState = {}; b.env = {}; b.active = false; meter[(size_t) i].store (0); }
        return;
    }
    if (! b.active || b.p.type != t.type || b.p.slope != t.slope) { b.p = t; b.s = {}; b.active = true; }
    // glide towards the target to avoid zipper noise
    b.p.freq   *= std::pow (t.freq / b.p.freq, 0.25f);
    b.p.gainDb += 0.25f * (t.gainDb - b.p.gainDb);
    b.p.q      += 0.25f * (t.q - b.p.q);
    b.p.dynamic = t.dynamic; b.p.thresholdDb = t.thresholdDb; b.p.rangeDb = t.rangeDb;
    b.stages = stagesFor (b.p);
    for (int s = 0; s < b.stages; ++s)
        b.c[(size_t) s] = SvfCoeffs::make (b.p.type, sr, b.p.freq, stageQ (b.p, s), b.p.gainDb);

    const auto detType = b.p.type == BandType::lowShelf ? BandType::highCut
                       : b.p.type == BandType::highShelf ? BandType::lowCut : BandType::bandPass;
    b.det = SvfCoeffs::make (detType, sr, b.p.freq, std::max (0.7f, b.p.q), 0);
    b.attack  = (float) std::exp (-1.0 / (0.001 * t.attackMs * sr));
    b.release = (float) std::exp (-1.0 / (0.001 * t.releaseMs * sr));

    const bool gainType = b.p.type == BandType::bell || b.p.type == BandType::lowShelf
                       || b.p.type == BandType::highShelf || b.p.type == BandType::tilt;
    for (int ch = 0; ch < 2; ++ch) {
        const float level = 20.0f * std::log10 (b.env[(size_t) ch] + 1.0e-9f);
        const float amount = std::min (1.0f, std::max (0.0f, (level - b.p.thresholdDb) / 12.0f));
        b.dyn[(size_t) ch] = (b.p.dynamic && gainType) ? amount * b.p.rangeDb : 0.0f;
        b.dynCoeffs[(size_t) ch] = (b.p.dynamic && gainType)
            ? SvfCoeffs::make (b.p.type, sr, b.p.freq, b.p.q, b.p.gainDb + b.dyn[(size_t) ch]) : b.c[0];
    }
    meter[(size_t) i].store (b.dyn[0]);
}

void EqEngine::process (float* l, float* r, int n, bool linked) noexcept {
    isLinked = linked;
    float* io[2] { l, r };
    for (int pos = 0; pos < n; ++pos) {
        if (counter == 0) for (int i = 0; i < maxBands; ++i) update (i);
        counter = (counter + 1) % tick;
        for (auto& b : bands) {
            if (! b.active) continue;
            if (b.p.dynamic) {
                float level[2];
                for (int ch = 0; ch < 2; ++ch) level[ch] = std::abs (b.detState[(size_t) ch].process (io[ch][pos], b.det));
                if (isLinked) level[0] = level[1] = std::max (level[0], level[1]);
                for (int ch = 0; ch < 2; ++ch) {
                    auto& e = b.env[(size_t) ch];
                    e = level[ch] + (level[ch] > e ? b.attack : b.release) * (e - level[ch]);
                }
            }
            for (int ch = 0; ch < 2; ++ch) {
                float x = io[ch][pos];
                if (b.stages == 1) x = b.s[(size_t) ch][0].process (x, b.dynCoeffs[(size_t) ch]);
                else for (int s = 0; s < b.stages; ++s) x = b.s[(size_t) ch][(size_t) s].process (x, b.c[(size_t) s]);
                io[ch][pos] = x;
            }
        }
    }
}
}
