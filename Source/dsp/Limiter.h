#pragma once
#include <array>
#include <cmath>
#include <vector>
#include <algorithm>

namespace cc {
// Lookahead safety limiter with 4x inter-sample peak estimation. Latency is constant.
class Limiter {
    static constexpr int taps = 16, half = taps / 2;
public:
    void prepare (double sr) {
        look = std::max (16, (int) (sr * 0.0015));
        release = (float) (1.0 - std::exp (-1.0 / (0.08 * sr)));
        for (int p = 0; p < 3; ++p)
            for (int i = 0; i < taps; ++i) {
                const double t = i - (half - 1) - (p + 1) * 0.25, x = 3.14159265358979 * t;
                fir[(size_t) p][(size_t) i] = (float) (std::sin (x) / x * (0.5 + 0.5 * std::cos (x / half)));
            }
        req.assign ((size_t) look, 1.0f); held.assign ((size_t) look, 1.0f);
        for (auto& d : delay) d.assign ((size_t) latency() + 1, 0.0f);
        reset();
    }
    void reset() noexcept {
        std::fill (req.begin(), req.end(), 1.0f); std::fill (held.begin(), held.end(), 1.0f);
        for (auto& d : delay) std::fill (d.begin(), d.end(), 0.0f);
        history = {}; sum = (double) look; env = 1; r = w = 0;
    }
    int latency() const noexcept { return look - 1 + half; }

    // returns the gain applied
    float process (float& l, float& rr, float ceiling, bool enabled) noexcept {
        float in[2] { l, rr }, peak = 0;
        for (int ch = 0; ch < 2; ++ch) {
            auto& h = history[(size_t) ch];
            std::copy (h.begin() + 1, h.end(), h.begin());
            h[taps - 1] = in[ch];
            peak = std::max (peak, std::abs (h[half - 1]));
            for (auto& f : fir) {
                float v = 0;
                for (int i = 0; i < taps; ++i) v += f[(size_t) i] * h[(size_t) i];
                peak = std::max (peak, std::abs (v));
            }
        }
        req[(size_t) r] = (enabled && peak > ceiling) ? ceiling / peak : 1.0f;
        const float lowest = *std::min_element (req.begin(), req.end());
        env = std::min (lowest, env + release * (1.0f - env));
        sum += env - held[(size_t) r];
        held[(size_t) r] = env;
        r = (r + 1) % look;
        const float gain = std::min (1.0f, (float) (sum / look));

        const int len = (int) delay[0].size(), read = (w + 1) % len;
        delay[0][(size_t) w] = l; delay[1][(size_t) w] = rr;
        w = read;
        const int at = (w + len - 1 - latency() + len) % len;
        l = delay[0][(size_t) at] * gain; rr = delay[1][(size_t) at] * gain;
        if (enabled) { l = std::clamp (l, -ceiling, ceiling); rr = std::clamp (rr, -ceiling, ceiling); }
        return gain;
    }
private:
    std::array<std::array<float, taps>, 3> fir {};
    std::array<std::array<float, taps>, 2> history {};
    std::vector<float> req, held, delay[2];
    double sum = 0;
    float env = 1, release = 0;
    int look = 64, r = 0, w = 0;
};
}
