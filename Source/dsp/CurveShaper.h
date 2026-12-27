#pragma once
#include <juce_core/juce_core.h>
#include <array>
#include <atomic>
#include <vector>

namespace cc {
struct Node { float x, y; };

struct CurveModel {
    std::vector<Node> nodes { { -1, -1 }, { 0, 0 }, { 1, 1 } };
    bool symmetric = true;   // symmetric: only x >= 0 is used and mirrored (odd function)

    juce::String toString() const;
    static CurveModel fromString (const juce::String&);
    static CurveModel preset (int index);
    static juce::StringArray presetNames();
    void sanitise();
    float evaluate (float x, float tension, float skew) const;   // GUI / LUT builder only
};

// Lock-free single-writer / single-reader LUT (triple buffer).
class CurveShaper {
public:
    static constexpr int size = 4097;
    CurveShaper();
    void publish (const CurveModel&, float tension, float skew);  // non-audio threads
    void acquire() noexcept;                                      // audio thread, once per block
    float process (float x) const noexcept {
        const float pos = (juce::jlimit (-1.0f, 1.0f, x) + 1.0f) * 0.5f * (size - 1);
        const int i = juce::jmin ((int) pos, size - 2);
        const auto& t = tables[(size_t) front];
        return t[(size_t) i] + (pos - (float) i) * (t[(size_t) i + 1] - t[(size_t) i]);
    }
private:
    static constexpr int dirty = 4;
    std::array<std::array<float, size>, 3> tables {};
    std::atomic<int> middle { 1 };
    int front = 0, back = 2;
    juce::CriticalSection writerLock;   // writers only, never taken by the audio thread
};
}
