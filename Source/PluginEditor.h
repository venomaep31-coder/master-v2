#pragma once
#include "PluginProcessor.h"
#include "ui/EqGraph.h"
#include "ui/CurveEditor.h"

using Apvts = juce::AudioProcessorValueTreeState;

struct Look : juce::LookAndFeel_V4 {
    Look();
    void drawRotarySlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override;
};

struct Knob : juce::Component {
    Knob();
    void attach (Apvts&, const juce::String& id, const juce::String& name);
    void resized() override;
    juce::Label label;
    juce::Slider slider;
    std::unique_ptr<Apvts::SliderAttachment> attachment;
};

struct Choice : juce::ComboBox {
    void attach (Apvts&, const juce::String& id);
    std::unique_ptr<Apvts::ComboBoxAttachment> attachment;
};

struct Toggle : juce::TextButton {
    void attach (Apvts&, const juce::String& id, const juce::String& name);
    std::unique_ptr<Apvts::ButtonAttachment> attachment;
};

struct Meters : juce::Component {
    explicit Meters (CurveClipProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
    void tick();
    CurveClipProcessor& proc;
    float in = 0, out = 0;
};

// Everything is laid out at 1200 x 760, then scaled by the editor.
class MainView : public juce::Component, private juce::Timer {
public:
    explicit MainView (CurveClipProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    std::function<void (float)> onScale;
private:
    void timerCallback() override;
    void select (int band);
    void savePreset (bool load);
    CurveClipProcessor& proc;
    cc::EqGraph graph;
    cc::CurveEditor curve;
    Meters meters;
    juce::TextButton save { "Save" }, load { "Load" }, undo { "Undo" }, redo { "Redo" }, slots[4];
    Toggle delta, bypass, limiter, autoGain, invL, invR, mono, bandOn, bandDyn;
    Choice os, osType, routing, knee, blendMode, bandType, bandSlope;
    juce::ComboBox scale, curvePreset;
    juce::ToggleButton symmetric { "Bipolar lock" }, snap { "Snap" };
    Knob main[9], post[4], shape[4], bandKnobs[7];
    juce::Label bandTitle;
    std::unique_ptr<juce::FileChooser> chooser;
};

class CurveClipEditor : public juce::AudioProcessorEditor {
public:
    explicit CurveClipEditor (CurveClipProcessor&);
    ~CurveClipEditor() override;
    void resized() override;
private:
    Look look;
    MainView view;
};
