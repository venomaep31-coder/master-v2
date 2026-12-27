#pragma once
#include "../PluginProcessor.h"

namespace cc {
namespace colours {
const juce::Colour white { 0xfff7f9fc }, silver { 0xffc9ced6 }, slate { 0xff2b313b }, ink { 0xff1d222a }, blue { 0xff4aa8e8 };
}

class EqGraph : public juce::Component {
public:
    explicit EqGraph (CurveClipProcessor&);
    void tick();                       // called by the editor timer
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent& e) override { hover = e.position; }
    void mouseExit (const juce::MouseEvent&) override { hover = { -1, -1 }; }
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    std::function<void (int)> onSelect;
    int selected = 0, fftOrder = 12;
    bool frozen = false;
private:
    static constexpr int maxSize = 1 << 13;
    struct Spectrum { std::array<float, maxSize> ring {}; std::array<float, maxSize / 2> db {}; int at = 0; };
    void pull (SpectrumFifo&, Spectrum&);
    float xFor (float f) const { return (float) getWidth() * std::log (f / 20.0f) / std::log (1000.0f); }
    float freqFor (float x) const { return 20.0f * std::pow (1000.0f, juce::jlimit (0.0f, 1.0f, x / (float) getWidth())); }
    float yFor (float db) const { return (float) getHeight() * (0.5f - db / 60.0f); }
    float dbFor (float y) const { return (0.5f - y / (float) getHeight()) * 60.0f; }
    juce::Point<float> nodePos (int) const;
    int hit (juce::Point<float>) const;
    void set (int band, const char* field, float v);
    void gesture (int band, bool begin);

    CurveClipProcessor& proc;
    Spectrum pre, post;
    juce::dsp::FFT fft11 { 11 }, fft12 { 12 }, fft13 { 13 };
    juce::Point<float> hover { -1, -1 };
    int dragging = -1;
};
}
