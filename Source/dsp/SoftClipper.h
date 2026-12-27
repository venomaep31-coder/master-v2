#pragma once
namespace cc {
enum class Knee { tanh = 0, algebraic, cubic };

struct SoftClipper {
    // Linear below threshold*(1-softness), then a unity-slope knee that saturates at threshold.
    // softness 0 = exact digital hard clip. The result is rescaled so that threshold maps to ceiling.
    static float process (float x, float threshold, float ceiling, float softness, Knee) noexcept;
};

// Slow RMS matcher: output loudness follows the dry reference.
class AutoGain {
public:
    void prepare (double sampleRate);
    void reset() noexcept { in = out = 0; gain = 1; }
    float next (float dryPower, float wetPower, bool enabled) noexcept;
private:
    float in = 0, out = 0, gain = 1, coeff = 0;
};
}
