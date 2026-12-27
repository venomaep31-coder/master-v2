#pragma once
#include <array>
#include <atomic>
#include <cmath>

namespace cc {
enum class BandType { bell = 0, lowShelf, highShelf, lowCut, highCut, notch, tilt, bandPass };

struct BandParams {
    bool on = false, dynamic = false;
    BandType type = BandType::bell;
    float freq = 1000, gainDb = 0, q = 0.707f;
    int slope = 0;                       // cuts: 0 = 12, 1 = 24, 2 = 48 dB/oct
    float thresholdDb = -24, rangeDb = -6, attackMs = 10, releaseMs = 120;
};

// Trapezoidal (TPT) state variable filter, Simper form.
struct SvfCoeffs {
    float a1 = 1, a2 = 0, a3 = 0, m0 = 1, m1 = 0, m2 = 0, g = 0.1f, k = 1;
    static SvfCoeffs make (BandType, double sr, float freq, float q, float gainDb) noexcept;
    float magnitude (double freq, double sr) const noexcept;
};

struct SvfState {
    float ic1 = 0, ic2 = 0;
    float process (float x, const SvfCoeffs& c) noexcept {
        const float v3 = x - ic2, v1 = c.a1 * ic1 + c.a2 * v3, v2 = ic2 + c.a2 * ic1 + c.a3 * v3;
        ic1 = 2 * v1 - ic1; ic2 = 2 * v2 - ic2;
        return c.m0 * x + c.m1 * v1 + c.m2 * v2;
    }
};

class EqEngine {
public:
    static constexpr int maxBands = 12, maxStages = 4, tick = 32;
    void prepare (double sampleRate);
    void reset() noexcept;
    void setBand (int i, const BandParams& p) noexcept { target[(size_t) i] = p; }
    void process (float* left, float* right, int numSamples, bool linked) noexcept;
    float dynamicGainDb (int i) const noexcept { return meter[(size_t) i].load(); }
    static int stagesFor (const BandParams&) noexcept;
    static float stageQ (const BandParams&, int stage) noexcept;
private:
    void update (int i) noexcept;
    struct Band {
        BandParams p;
        std::array<SvfCoeffs, maxStages> c;
        std::array<std::array<SvfState, maxStages>, 2> s;
        SvfCoeffs det;
        std::array<SvfState, 2> detState;
        std::array<float, 2> env {}, dyn {};
        std::array<SvfCoeffs, 2> dynCoeffs;   // per channel when unlinked
        float attack = 0, release = 0;
        int stages = 1;
        bool active = false;
    };
    std::array<BandParams, maxBands> target;
    std::array<Band, maxBands> bands;
    std::array<std::atomic<float>, maxBands> meter {};
    double sr = 44100;
    int counter = 0;
    bool isLinked = true;
};
}
