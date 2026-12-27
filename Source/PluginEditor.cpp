#include "PluginEditor.h"

using namespace cc;

Look::Look() {
    setColour (juce::Label::textColourId, colours::ink);
    setColour (juce::Slider::textBoxTextColourId, colours::ink);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::TextButton::buttonColourId, colours::silver);
    setColour (juce::TextButton::buttonOnColourId, colours::blue);
    setColour (juce::TextButton::textColourOffId, colours::ink);
    setColour (juce::TextButton::textColourOnId, colours::ink);
    setColour (juce::ComboBox::backgroundColourId, colours::white);
    setColour (juce::ComboBox::textColourId, colours::ink);
    setColour (juce::ComboBox::outlineColourId, colours::silver);
    setColour (juce::ComboBox::arrowColourId, colours::slate);
    setColour (juce::ToggleButton::textColourId, colours::ink);
    setColour (juce::ToggleButton::tickColourId, colours::blue);
    setColour (juce::ToggleButton::tickDisabledColourId, colours::slate);
}

void Look::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider&) {
    const auto area = juce::Rectangle<int> (x, y, w, h).toFloat().reduced (5);
    const float radius = juce::jmin (area.getWidth(), area.getHeight()) * 0.5f, angle = a0 + pos * (a1 - a0);
    const auto c = area.getCentre();
    juce::Path back, value;
    back.addCentredArc (c.x, c.y, radius, radius, 0, a0, a1, true);
    value.addCentredArc (c.x, c.y, radius, radius, 0, a0, angle, true);
    g.setColour (colours::silver); g.strokePath (back, juce::PathStrokeType (3));
    g.setColour (colours::blue);   g.strokePath (value, juce::PathStrokeType (3));
    g.setGradientFill ({ colours::white, c.x, c.y - radius, colours::silver, c.x, c.y + radius, false });
    g.fillEllipse (juce::Rectangle<float> (radius * 1.5f, radius * 1.5f).withCentre (c));
    g.setColour (colours::slate);
    g.drawLine ({ c, c.getPointOnCircumference (radius * 0.7f, angle) }, 2.5f);
}

Knob::Knob() {
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 72, 16);
    label.setJustificationType (juce::Justification::centred);
    label.setFont (juce::FontOptions (12.0f));
    addAndMakeVisible (slider); addAndMakeVisible (label);
}
void Knob::attach (Apvts& s, const juce::String& id, const juce::String& name) {
    attachment.reset();
    label.setText (name, juce::dontSendNotification);
    attachment = std::make_unique<Apvts::SliderAttachment> (s, id, slider);
}
void Knob::resized() { auto r = getLocalBounds(); label.setBounds (r.removeFromTop (15)); slider.setBounds (r); }

void Choice::attach (Apvts& s, const juce::String& id) {
    attachment.reset();
    clear (juce::dontSendNotification);
    addItemList (static_cast<juce::AudioParameterChoice*> (s.getParameter (id))->choices, 1);
    attachment = std::make_unique<Apvts::ComboBoxAttachment> (s, id, *this);
}
void Toggle::attach (Apvts& s, const juce::String& id, const juce::String& name) {
    attachment.reset();
    setButtonText (name);
    setClickingTogglesState (true);
    attachment = std::make_unique<Apvts::ButtonAttachment> (s, id, *this);
}

void Meters::tick() {
    in = juce::jmax (proc.inPeak.exchange (0), in * 0.85f);
    out = juce::jmax (proc.outPeak.exchange (0), out * 0.85f);
    repaint();
}
void Meters::paint (juce::Graphics& g) {
    auto r = getLocalBounds();
    auto text = r.removeFromBottom (34);
    const float clip = proc.clipGrDb, lim = proc.limitGrDb;
    auto bar = [&] (juce::Rectangle<int> a, float amount, juce::Colour c, const juce::String& name, bool fromTop) {
        auto label = a.removeFromBottom (14);
        g.setColour (colours::slate); g.fillRect (a);
        const int h = (int) (juce::jlimit (0.0f, 1.0f, amount) * (float) a.getHeight());
        g.setColour (c); g.fillRect (fromTop ? a.removeFromTop (h) : a.removeFromBottom (h));
        g.setColour (colours::ink); g.setFont (11.0f); g.drawText (name, label, juce::Justification::centred);
    };
    const int w = r.getWidth() / 4;
    auto level = [] (float v) { return (juce::Decibels::gainToDecibels (v, -60.0f) + 60.0f) / 60.0f; };
    bar (r.removeFromLeft (w).reduced (4, 0), level (in), colours::blue, "In", false);
    bar (r.removeFromLeft (w).reduced (4, 0), -clip / 12.0f, juce::Colours::orange, "Clip", true);
    bar (r.removeFromLeft (w).reduced (4, 0), -lim / 12.0f, juce::Colours::orangered, "Limit", true);
    bar (r.reduced (4, 0), level (out), colours::blue, "Out", false);
    g.setColour (clip < -0.1f ? juce::Colours::red : colours::silver);
    g.fillEllipse ((float) text.getX() + 4, (float) text.getY() + 4, 9, 9);
    g.setColour (colours::ink); g.setFont (11.0f);
    g.drawText ("GR " + juce::String (clip, 1) + " dB", text.removeFromTop (17).withTrimmedLeft (18), juce::Justification::left);
    g.drawText (juce::String (juce::Decibels::gainToDecibels (out), 1) + " dBFS  " + juce::String (proc.lufs.load(), 1) + " LUFS", text, juce::Justification::centred);
}

MainView::MainView (CurveClipProcessor& p) : proc (p), graph (p), curve (p), meters (p) {
    auto& s = proc.apvts;
    auto add = [this] (auto&... c) { (addAndMakeVisible (c), ...); };
    add (graph, curve, meters, save, load, undo, redo, delta, bypass, limiter, autoGain, invL, invR, mono, bandOn, bandDyn,
         os, osType, routing, knee, blendMode, bandType, bandSlope, scale, curvePreset, symmetric, snap, bandTitle);
    for (int i = 0; i < 4; ++i) {
        slots[i].setButtonText (juce::String::charToString ((juce::juce_wchar) ('A' + i)));
        slots[i].setClickingTogglesState (true); slots[i].setRadioGroupId (7);
        slots[i].onClick = [this, i] { if (slots[i].getToggleState()) proc.switchSlot (i); };
        add (slots[i], post[i], shape[i]);
    }
    slots[proc.currentSlot()].setToggleState (true, juce::dontSendNotification);
    const char* mainIds[] { "input", "drive", "thresh", "soft", "curveMix", "blend", "ceil", "mix", "output" };
    const char* mainNames[] { "Input", "Drive", "Threshold", "Softness", "Curve Mix", "Clip Blend", "Ceiling", "Dry/Wet", "Output" };
    for (int i = 0; i < 9; ++i) { add (main[i]); main[i].attach (s, mainIds[i], mainNames[i]); }
    const char* postIds[] { "tilt", "air", "deharsh", "limCeil" };
    const char* postNames[] { "Tilt", "Air", "De-Harsh", "Limit dBTP" };
    const char* shapeIds[] { "tension", "skew", "preSmooth", "postSmooth" };
    const char* shapeNames[] { "Tension", "Skew", "Pre Smooth", "Post Smooth" };
    for (int i = 0; i < 4; ++i) { post[i].attach (s, postIds[i], postNames[i]); shape[i].attach (s, shapeIds[i], shapeNames[i]); }
    for (auto& k : bandKnobs) add (k);
    delta.attach (s, "delta", "Delta"); bypass.attach (s, "bypass", "Bypass"); limiter.attach (s, "limiter", "Limiter");
    autoGain.attach (s, "autoGain", "Auto Gain"); invL.attach (s, "invL", "Flip L"); invR.attach (s, "invR", "Flip R"); mono.attach (s, "mono", "Mono");
    os.attach (s, "os"); osType.attach (s, "osType"); routing.attach (s, "routing"); knee.attach (s, "knee"); blendMode.attach (s, "blendMode");

    scale.addItemList ({ "75%", "100%", "125%", "150%" }, 1);
    scale.setSelectedId (2, juce::dontSendNotification);
    scale.onChange = [this] { if (onScale) onScale (0.5f + 0.25f * (float) scale.getSelectedId()); };
    curvePreset.addItemList (CurveModel::presetNames(), 1);
    curvePreset.setTextWhenNothingSelected ("Curve presets");
    curvePreset.onChange = [this] {
        if (curvePreset.getSelectedId() > 0) { proc.undo.beginNewTransaction(); proc.setCurve (CurveModel::preset (curvePreset.getSelectedId() - 1)); }
    };
    symmetric.onClick = [this] { auto m = proc.curve(); m.symmetric = symmetric.getToggleState(); proc.undo.beginNewTransaction(); proc.setCurve (m); };
    snap.onClick = [this] { curve.snap = snap.getToggleState(); };
    undo.onClick = [this] { proc.undo.undo(); };
    redo.onClick = [this] { proc.undo.redo(); };
    save.onClick = [this] { savePreset (false); };
    load.onClick = [this] { savePreset (true); };
    graph.onSelect = [this] (int b) { select (b); };
    select (0);
    setSize (1200, 760);
    startTimerHz (30);
}

void MainView::select (int b) {
    auto& s = proc.apvts;
    bandTitle.setText ("Band " + juce::String (b + 1), juce::dontSendNotification);
    bandOn.attach (s, bandId (b, "on"), "On"); bandDyn.attach (s, bandId (b, "dyn"), "Dynamic");
    bandType.attach (s, bandId (b, "type")); bandSlope.attach (s, bandId (b, "slope"));
    const char* ids[] { "freq", "gain", "q", "thr", "range", "att", "rel" };
    const char* names[] { "Freq", "Gain", "Q", "Threshold", "Range", "Attack", "Release" };
    for (int i = 0; i < 7; ++i) bandKnobs[i].attach (s, bandId (b, ids[i]), names[i]);
}

void MainView::savePreset (bool isLoad) {
    chooser = std::make_unique<juce::FileChooser> (isLoad ? "Load preset" : "Save preset",
        juce::File::getSpecialLocation (juce::File::userDocumentsDirectory), "*.ccpreset");
    const int flags = isLoad ? juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles
                             : juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting;
    chooser->launchAsync (flags, [this, isLoad] (const juce::FileChooser& fc) {
        const auto file = fc.getResult();
        if (file == juce::File()) return;
        juce::MemoryBlock data;
        if (isLoad) { if (file.loadFileAsData (data)) proc.setStateInformation (data.getData(), (int) data.getSize()); }
        else { proc.getStateInformation (data); file.withFileExtension ("ccpreset").replaceWithData (data.getData(), data.getSize()); }
    });
}

void MainView::timerCallback() {
    graph.tick(); meters.tick(); curve.repaint();
    symmetric.setToggleState (proc.curve().symmetric, juce::dontSendNotification);
}

void MainView::paint (juce::Graphics& g) {
    g.fillAll (colours::white);
    g.setColour (colours::silver);
    g.fillRect (0, 0, getWidth(), 44);
    g.fillRect (0, 640, getWidth(), 1);
    g.setColour (colours::ink);
    g.setFont (juce::FontOptions (19.0f, juce::Font::bold));
    g.drawText ("CurveClip EQ", 14, 0, 160, 44, juce::Justification::centredLeft);
}

void MainView::resized() {
    auto r = getLocalBounds();
    auto top = r.removeFromTop (44).reduced (6, 9);
    top.removeFromLeft (160);
    auto place = [&] (juce::Component& c, int w) { c.setBounds (top.removeFromLeft (w)); top.removeFromLeft (5); };
    place (save, 48); place (load, 48);
    for (auto& s : slots) place (s, 28);
    place (undo, 48); place (redo, 48); place (os, 65); place (osType, 145); place (routing, 100);
    place (delta, 55); place (bypass, 60); place (scale, 72);

    auto bottom = r.removeFromBottom (120).reduced (8, 8);
    for (auto& k : main) k.setBounds (bottom.removeFromLeft (88));
    bottom.removeFromLeft (20);
    for (auto& k : post) k.setBounds (bottom.removeFromLeft (88));
    auto buttons = r.removeFromBottom (36).reduced (8, 5);
    for (auto* b : { &limiter, &autoGain, &invL, &invR, &mono }) { b->setBounds (buttons.removeFromLeft (80)); buttons.removeFromLeft (5); }

    auto side = r.removeFromRight (330).reduced (8);
    meters.setBounds (side.removeFromBottom (140));
    curve.setBounds (side.removeFromTop (230).withSizeKeepingCentre (314, 230));
    auto row = side.removeFromTop (30).reduced (0, 3);
    curvePreset.setBounds (row.removeFromLeft (150)); symmetric.setBounds (row.removeFromLeft (105)); snap.setBounds (row);
    row = side.removeFromTop (28).reduced (0, 2);
    blendMode.setBounds (row.removeFromLeft (155)); row.removeFromLeft (5); knee.setBounds (row);
    for (auto& k : shape) k.setBounds (side.removeFromLeft (78).removeFromTop (90));

    auto bandArea = r.removeFromBottom (100).reduced (8, 4);
    auto left = bandArea.removeFromLeft (220);
    auto a = left.removeFromTop (28);
    bandTitle.setBounds (a.removeFromLeft (70)); bandOn.setBounds (a.removeFromLeft (50).reduced (2)); bandDyn.setBounds (a.reduced (2));
    bandType.setBounds (left.removeFromTop (30).reduced (2)); bandSlope.setBounds (left.removeFromTop (30).reduced (2));
    for (auto& k : bandKnobs) k.setBounds (bandArea.removeFromLeft (90));
    graph.setBounds (r.reduced (8, 6));
}

CurveClipEditor::CurveClipEditor (CurveClipProcessor& p) : AudioProcessorEditor (p), view (p) {
    setLookAndFeel (&look);
    addAndMakeVisible (view);
    view.sendLookAndFeelChange();   // rebuild slider text boxes with our colours
    view.onScale = [this] (float s) {
        view.setTransform (juce::AffineTransform::scale (s));
        setSize (juce::roundToInt (1200 * s), juce::roundToInt (760 * s));
    };
    setSize (1200, 760);
}
CurveClipEditor::~CurveClipEditor() { setLookAndFeel (nullptr); }
void CurveClipEditor::resized() { view.setBounds (0, 0, 1200, 760); }
