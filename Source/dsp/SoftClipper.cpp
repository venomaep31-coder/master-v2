#include "SoftClipper.h"
#include <algorithm>
#include <cmath>

namespace cc {
float SoftClipper::process (float x, float threshold, float ceiling, float softness, Knee shape) noexcept {
    const float a = std::abs (x), start = threshold * (1.0f - softness), width = threshold - start;
    float y = a;
    if (a > start) {
        if (width < 1.0e-6f) y = threshold;
        else {
            const float u = (a - start) / width;
            float k = 0;
            switch (shape) {
                case Knee::tanh:      k = std::tanh (u); break;
                case Knee::algebraic: k = u / std::sqrt (1.0f + u * u); break;
                case Knee::cubic:     k = u < 1.5f ? u - (4.0f / 27.0f) * u * u * u : 1.0f; break;
            }
            y = start + width * k;
        }
    }
    return std::copysign (y * ceiling / threshold, x);
}

void AutoGain::prepare (double sr) { coeff = (float) (1.0 - std::exp (-1.0 / (0.3 * sr))); reset(); }

float AutoGain::next (float dry, float wet, bool enabled) noexcept {
    in  += coeff * (dry - in);
    out += coeff * (wet - out);
    float target = 1.0f;
    if (enabled && in > 1.0e-7f && out > 1.0e-7f)
        target = std::min (16.0f, std::max (0.0625f, std::sqrt (in / out)));
    gain += 0.002f * (target - gain);
    return gain;
}
}
