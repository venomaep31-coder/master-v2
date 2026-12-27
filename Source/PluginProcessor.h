#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "dsp/CurveShaper.h"
#include "dsp/SoftClipper.h"
#include "dsp/EqEngine.h"
#include "dsp/OversamplerWrapper.h"
#include "dsp/Limiter.h"

namespace cc {
// Single-producer single-consumer mono FIFO for the analyser.
struct SpectrumFifo {
    static constexpr int capacity = 1 << 15;
    juce::AbstractFifo fifo { capacity };
    std::array<float, capacity> data {};
    void push (const float* l, const float* r, int n) noexcept {
        const auto scope = fifo.write (juce::jmin (n, fifo.getFreeSpace()));
        int i = 0;
        scope.forEach ([&] (int at) { data[(size_t) at] = 0.5f * (l[i] + r[i]); ++i; });
    }
};
inline juce::String bandId (int i, const char* what) { return "b" + juce::String (i) + what; }
}

class CurveClipProcessor : public juce::AudioProcessor,
                           private juce::ValueTree::Listener,
                           private juce::Timer {
public:
    CurveClipProcessor();
    ~CurveClipProcessor() override;

    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "CurveClip EQ"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.1; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    juce::AudioProcessorParameter* getBypassParameter() const override { return apvts.getParameter ("bypass"); }
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    cc::CurveModel curve() const;
    void setCurve (const cc::CurveModel&);
    cc::BandParams band (int) const;
    void switchSlot (int);
    int currentSlot() const { return slot; }

    juce::UndoManager undo;
    juce::AudioProcessorValueTreeState apvts;
    cc::EqEngine eq;
    cc::SpectrumFifo preFifo, postFifo;
    std::atomic<int> soloBand { -1 };
    std::atomic<float> inPeak { 0 }, outPeak { 0 }, clipGrDb { 0 }, limitGrDb { 0 }, lufs { -100 },
                       tracePos { 0 }, traceNeg { 0 };

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout layout();
    float value (const juce::String& id) const { return apvts.getRawParameterValue (id)->load(); }
    void processChunk (float*, float*, int);
    void publishCurve();
    void timerCallback() override;
    void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override;
    void valueTreeRedirected (juce::ValueTree&) override { curveDirty = true; publishCurve(); }

    cc::CurveShaper shaper;
    cc::OversamplerWrapper oversampler;
    cc::EqEngine postEq;
    cc::Limiter limiter;
    cc::AutoGain autoGain;

    struct BandRaw { std::atomic<float>* v[11]; };
    std::array<BandRaw, cc::EqEngine::maxBands> raw {};

    enum { sIn, sDrive, sThresh, sCeil, sSoft, sBlend, sCurveMix, sMix, sOut, numSmooth };
    std::array<juce::SmoothedValue<float>, numSmooth> smooth;
    juce::AudioBuffer<float> ramps, dry, encoded, work;
    using Delay = juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::None>;
    Delay dryDelay { 4096 }, encodedDelay { 4096 }, totalDelay { 8192 };

    double sr = 44100;
    int maxChunk = 512;
    std::atomic<int> latencyNow { 0 };
    std::atomic<bool> curveDirty { true };
    float dcState[2][2][2] {}, dcR = 0.999f, smoothState[2][2] {}, lufsPower = 0;
    cc::SvfCoeffs kShelf, kHigh, soloCoeffs;
    cc::SvfState kState[2][2], soloState[2];

    std::array<juce::ValueTree, 4> slots;
    int slot = 0;
};
