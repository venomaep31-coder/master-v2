#include "CurveEditor.h"

namespace cc {
Node CurveEditor::toCurve (juce::Point<float> p) const {
    float x = juce::jlimit (-1.0f, 1.0f, p.x / (float) getWidth() * 2 - 1), y = juce::jlimit (-1.0f, 1.0f, 1 - p.y / (float) getHeight() * 2);
    if (snap) { x = std::round (x * 8) / 8; y = std::round (y * 8) / 8; }
    return { x, y };
}

int CurveEditor::hit (const CurveModel& m, juce::Point<float> p) const {
    for (int i = 0; i < (int) m.nodes.size(); ++i)
        if (toScreen (m.nodes[(size_t) i].x, m.nodes[(size_t) i].y).getDistanceFrom (p) < 9) return i;
    return -1;
}

void CurveEditor::paint (juce::Graphics& g) {
    g.fillAll (colours::ink);
    for (int i = 0; i <= 8; ++i) {
        g.setColour (colours::silver.withAlpha (i == 4 ? 0.4f : 0.12f));
        g.drawVerticalLine (juce::jmin (getWidth() - 1, i * getWidth() / 8), 0, (float) getHeight());
        g.drawHorizontalLine (juce::jmin (getHeight() - 1, i * getHeight() / 8), 0, (float) getWidth());
    }
    const auto m = proc.curve();
    const float tension = *proc.apvts.getRawParameterValue ("tension"), skew = *proc.apvts.getRawParameterValue ("skew");
    juce::Path path;
    for (int i = 0; i <= 200; ++i) {
        const float x = -1 + i * 0.01f;
        const auto p = toScreen (x, m.evaluate (x, tension, skew));
        if (i == 0) path.startNewSubPath (p); else path.lineTo (p);
    }
    g.setColour (colours::blue);
    g.strokePath (path, juce::PathStrokeType (2.5f));
    for (auto n : m.nodes) {
        if (m.symmetric && n.x < 0) continue;
        g.setColour (colours::white);
        g.fillEllipse (juce::Rectangle<float> (7, 7).withCentre (toScreen (n.x, n.y)));
    }
    // live hit points: positive and negative block peaks, for symmetry checking
    for (float level : { proc.tracePos.load(), proc.traceNeg.load() }) {
        const float x = juce::jlimit (-1.0f, 1.0f, level);
        g.setColour (juce::Colours::orange);
        g.fillEllipse (juce::Rectangle<float> (10, 10).withCentre (toScreen (x, m.evaluate (x, tension, skew))));
    }
}

void CurveEditor::mouseDown (const juce::MouseEvent& e) {
    auto m = proc.curve();
    proc.undo.beginNewTransaction();
    index = hit (m, e.position);
    if (e.mods.isPopupMenu() && index >= 0 && m.nodes.size() > 3) {
        m.nodes.erase (m.nodes.begin() + index);
        proc.setCurve (m);
        index = -1;
    }
}

void CurveEditor::mouseDrag (const juce::MouseEvent& e) {
    auto m = proc.curve();
    if (index < 0 || index >= (int) m.nodes.size()) return;
    auto n = toCurve (e.position);
    const float lo = index > 0 ? m.nodes[(size_t) index - 1].x + 0.01f : -1.0f;
    const float hi = index < (int) m.nodes.size() - 1 ? m.nodes[(size_t) index + 1].x - 0.01f : 1.0f;
    n.x = juce::jlimit (lo, juce::jmax (lo, hi), n.x);
    m.nodes[(size_t) index] = n;
    proc.setCurve (m);
}

void CurveEditor::mouseDoubleClick (const juce::MouseEvent& e) {
    auto m = proc.curve();
    if (hit (m, e.position) >= 0 || m.nodes.size() > 60) return;
    m.nodes.push_back (toCurve (e.position));
    m.sanitise();
    proc.setCurve (m);
}
}
