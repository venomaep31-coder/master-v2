#pragma once
#include "EqGraph.h"

namespace cc {
class CurveEditor : public juce::Component {
public:
    explicit CurveEditor (CurveClipProcessor& p) : proc (p) {}
    bool snap = false;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override { index = -1; }
    void mouseDoubleClick (const juce::MouseEvent&) override;
private:
    juce::Point<float> toScreen (float x, float y) const { return { (x + 1) * 0.5f * (float) getWidth(), (1 - y) * 0.5f * (float) getHeight() }; }
    Node toCurve (juce::Point<float>) const;
    int hit (const CurveModel&, juce::Point<float>) const;
    CurveClipProcessor& proc;
    int index = -1;
};
}
