#pragma once
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <memory>

namespace cc {
// All ratios and filter types are built in prepare(), so switching never allocates.
class OversamplerWrapper {
public:
    void prepare (int maxBlockSize);
    void select (int stages, bool linearPhase) noexcept;   // stages 0..4 = 1x..16x
    juce::dsp::AudioBlock<float> up (juce::dsp::AudioBlock<float>&) noexcept;
    void down (juce::dsp::AudioBlock<float>&) noexcept;
    int latency() const noexcept;
    int factor() const noexcept { return 1 << stagesNow; }
private:
    std::array<std::array<std::unique_ptr<juce::dsp::Oversampling<float>>, 4>, 2> os;
    int stagesNow = 0, type = 0;
};
}
