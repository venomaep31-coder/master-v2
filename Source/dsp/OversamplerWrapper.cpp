#include "OversamplerWrapper.h"

namespace cc {
void OversamplerWrapper::prepare (int maxBlockSize) {
    using OS = juce::dsp::Oversampling<float>;
    for (int t = 0; t < 2; ++t)
        for (int s = 0; s < 4; ++s) {
            os[(size_t) t][(size_t) s] = std::make_unique<OS> (2, (size_t) s + 1,
                t == 0 ? OS::filterHalfBandPolyphaseIIR : OS::filterHalfBandFIREquiripple, true, true);
            os[(size_t) t][(size_t) s]->initProcessing ((size_t) maxBlockSize);
        }
    stagesNow = 0; type = 0;
}

void OversamplerWrapper::select (int stages, bool linearPhase) noexcept {
    const int t = linearPhase ? 1 : 0;
    if (stages == stagesNow && t == type) return;
    stagesNow = stages; type = t;
    if (stages > 0) os[(size_t) t][(size_t) stages - 1]->reset();
}

juce::dsp::AudioBlock<float> OversamplerWrapper::up (juce::dsp::AudioBlock<float>& b) noexcept {
    return stagesNow == 0 ? b : os[(size_t) type][(size_t) stagesNow - 1]->processSamplesUp (b);
}

void OversamplerWrapper::down (juce::dsp::AudioBlock<float>& b) noexcept {
    if (stagesNow > 0) os[(size_t) type][(size_t) stagesNow - 1]->processSamplesDown (b);
}

int OversamplerWrapper::latency() const noexcept {
    return stagesNow == 0 ? 0 : juce::roundToInt (os[(size_t) type][(size_t) stagesNow - 1]->getLatencyInSamples());
}
}
