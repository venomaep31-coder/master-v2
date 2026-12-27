#include "CurveShaper.h"
#include <algorithm>
#include <cmath>

namespace cc {
void CurveModel::sanitise() {
    for (auto& n : nodes) n = { juce::jlimit (-1.0f, 1.0f, n.x), juce::jlimit (-1.0f, 1.0f, n.y) };
    std::sort (nodes.begin(), nodes.end(), [] (Node a, Node b) { return a.x < b.x; });
    nodes.erase (std::unique (nodes.begin(), nodes.end(), [] (Node a, Node b) { return b.x - a.x < 0.002f; }), nodes.end());
    if (nodes.size() < 2) nodes = { { -1, -1 }, { 1, 1 } };
}

float CurveModel::evaluate (float x, float tension, float skew) const {
    x = juce::jlimit (-1.0f, 1.0f, x + 0.5f * skew * (1.0f - x * x));
    std::vector<Node> p;
    float sign = 1.0f;
    if (symmetric) {
        if (x < 0) { x = -x; sign = -1.0f; }
        std::vector<Node> half { { 0, 0 } };
        for (auto n : nodes) if (n.x > 0.001f) half.push_back (n);
        for (size_t i = half.size(); i-- > 1;) p.push_back ({ -half[i].x, -half[i].y });
        p.insert (p.end(), half.begin(), half.end());
    } else p = nodes;

    const int n = (int) p.size();
    if (n < 2) return sign * x;
    if (x <= p.front().x) return sign * p.front().y;
    if (x >= p.back().x)  return sign * p.back().y;
    int i = 0;
    while (i < n - 2 && x > p[(size_t) i + 1].x) ++i;
    auto slope = [&] (int k) {   // Catmull-Rom tangent for non-uniform spacing
        const auto a = p[(size_t) juce::jmax (0, k - 1)], b = p[(size_t) juce::jmin (n - 1, k + 1)];
        return (1.0f - tension) * (b.y - a.y) / (b.x - a.x);
    };
    const auto a = p[(size_t) i], b = p[(size_t) i + 1];
    const float h = b.x - a.x, t = (x - a.x) / h, t2 = t * t, t3 = t2 * t;
    const float y = (2 * t3 - 3 * t2 + 1) * a.y + (t3 - 2 * t2 + t) * h * slope (i)
                  + (-2 * t3 + 3 * t2) * b.y + (t3 - t2) * h * slope (i + 1);
    return sign * juce::jlimit (-1.0f, 1.0f, y);
}

juce::String CurveModel::toString() const {
    juce::String s (symmetric ? "S" : "A");
    for (auto n : nodes) s << ";" << juce::String (n.x, 5) << "," << juce::String (n.y, 5);
    return s;
}

CurveModel CurveModel::fromString (const juce::String& s) {
    auto parts = juce::StringArray::fromTokens (s, ";", "");
    if (parts.size() < 3) return {};
    CurveModel m;
    m.symmetric = parts[0] == "S";
    m.nodes.clear();
    for (int i = 1; i < juce::jmin (parts.size(), 130); ++i)
        m.nodes.push_back ({ parts[i].upToFirstOccurrenceOf (",", false, false).getFloatValue(),
                             parts[i].fromFirstOccurrenceOf (",", false, false).getFloatValue() });
    m.sanitise();
    return m;
}

juce::StringArray CurveModel::presetNames() {
    return { "Clean Hard Clip", "Fruity Soft", "Tape Tube", "Foldback", "Sine Crush", "Rectify Blend", "Sub Smash" };
}

CurveModel CurveModel::preset (int index) {
    CurveModel m;
    if (index <= 0) return m;
    m.nodes.clear();
    m.symmetric = index != 2 && index != 5 && index != 6;
    const float pi = juce::MathConstants<float>::pi;
    for (int i = -16; i <= 16; ++i) {
        const float x = (float) i / 16.0f, a = std::abs (x);
        float y = x;
        switch (index) {
            case 1: y = std::tanh (1.8f * x) / std::tanh (1.8f); break;
            case 2: y = x >= 0 ? std::tanh (2.2f * x) / std::tanh (2.2f) : std::tanh (1.3f * x) / std::tanh (1.3f) * 0.9f; break;
            case 3: y = a <= 0.625f ? x * 1.6f : std::copysign (1.0f - (a - 0.625f) * 1.6f, x); break;
            case 4: y = std::sin (1.5f * pi * x); break;
            case 5: y = x >= 0 ? x : 0.6f * a; break;
            default: y = std::tanh (3.5f * (x + 0.15f)) - std::tanh (0.525f); y *= 0.66f; break;
        }
        m.nodes.push_back ({ x, y });
    }
    m.sanitise();
    return m;
}

CurveShaper::CurveShaper() {
    for (auto& t : tables)
        for (int i = 0; i < size; ++i) t[(size_t) i] = -1.0f + 2.0f * (float) i / (size - 1);
}

void CurveShaper::publish (const CurveModel& m, float tension, float skew) {
    const juce::ScopedLock sl (writerLock);
    for (int i = 0; i < size; ++i)
        tables[(size_t) back][(size_t) i] = m.evaluate (-1.0f + 2.0f * (float) i / (size - 1), tension, skew);
    back = middle.exchange (back | dirty) & 3;
}

void CurveShaper::acquire() noexcept {
    if (middle.load() & dirty) front = middle.exchange (front) & 3;
}
}
