#include "EqGraph.h"

namespace cc {
EqGraph::EqGraph (CurveClipProcessor& p) : proc (p) { pre.db.fill (-100); post.db.fill (-100); }

void EqGraph::pull (SpectrumFifo& source, Spectrum& s) {
    const auto scope = source.fifo.read (source.fifo.getNumReady());
    scope.forEach ([&] (int i) { s.ring[(size_t) s.at] = source.data[(size_t) i]; s.at = (s.at + 1) % maxSize; });
    if (frozen) return;
    const int size = 1 << fftOrder;
    static std::array<float, maxSize * 2> buf;   // GUI thread only
    buf.fill (0);
    for (int i = 0; i < size; ++i) {
        const float w = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) size);
        buf[(size_t) i] = w * s.ring[(size_t) ((s.at + maxSize - size + i) % maxSize)];
    }
    auto& fft = fftOrder == 11 ? fft11 : fftOrder == 13 ? fft13 : fft12;
    fft.performFrequencyOnlyForwardTransform (buf.data());
    for (int i = 0; i < size / 2; ++i) {
        const float db = juce::Decibels::gainToDecibels (buf[(size_t) i] * 4.0f / (float) size, -100.0f);
        s.db[(size_t) i] = juce::jmax (db, s.db[(size_t) i] - 2.0f);   // decay
    }
}

void EqGraph::tick() { pull (proc.preFifo, pre); pull (proc.postFifo, post); repaint(); }

juce::Point<float> EqGraph::nodePos (int i) const {
    const auto b = proc.band (i);
    const bool noGain = b.type == BandType::lowCut || b.type == BandType::highCut || b.type == BandType::notch || b.type == BandType::bandPass;
    return { xFor (b.freq), yFor (noGain ? 0.0f : b.gainDb) };
}

void EqGraph::paint (juce::Graphics& g) {
    g.fillAll (colours::slate);
    g.setFont (11.0f);
    for (float f : { 50.f, 100.f, 200.f, 500.f, 1000.f, 2000.f, 5000.f, 10000.f }) {
        g.setColour (colours::silver.withAlpha (0.15f));
        g.drawVerticalLine ((int) xFor (f), 0, (float) getHeight());
        g.setColour (colours::silver.withAlpha (0.7f));
        g.drawText (f >= 1000 ? juce::String (f / 1000) + "k" : juce::String ((int) f), (int) xFor (f) + 3, getHeight() - 15, 40, 14, juce::Justification::left);
    }
    for (int db = -24; db <= 24; db += 6) {
        g.setColour (colours::silver.withAlpha (db == 0 ? 0.4f : 0.12f));
        g.drawHorizontalLine ((int) yFor ((float) db), 0, (float) getWidth());
        g.setColour (colours::silver.withAlpha (0.7f));
        g.drawText (juce::String (db), getWidth() - 30, (int) yFor ((float) db) - 7, 26, 14, juce::Justification::right);
    }

    const double sr = proc.getSampleRate() > 0 ? proc.getSampleRate() : 48000.0;
    const int size = 1 << fftOrder;
    auto spectrum = [&] (const Spectrum& s, juce::Colour colour, bool fill) {
        juce::Path p;
        for (int x = 0; x <= getWidth(); x += 2) {
            const float f = freqFor ((float) x);
            const int bin = juce::jlimit (1, size / 2 - 1, (int) (f * size / sr));
            float db = s.db[(size_t) bin];
            if (db > -99.0f) db += 4.5f * std::log2 (f / 1000.0f);   // display tilt
            const float y = juce::jlimit (0.0f, (float) getHeight(), juce::jmap (db, -90.0f, 0.0f, (float) getHeight(), 0.0f));
            if (x == 0) p.startNewSubPath (0, y); else p.lineTo ((float) x, y);
        }
        g.setColour (colour);
        if (! fill) { g.strokePath (p, juce::PathStrokeType (1.0f)); return; }
        p.lineTo ((float) getWidth(), (float) getHeight()); p.lineTo (0, (float) getHeight()); p.closeSubPath();
        g.fillPath (p);
    };
    spectrum (pre, colours::silver.withAlpha (0.18f), true);
    spectrum (post, colours::blue.withAlpha (0.8f), false);

    std::array<BandParams, EqEngine::maxBands> bands;
    std::array<std::array<SvfCoeffs, 4>, EqEngine::maxBands> coeffs;
    for (int i = 0; i < EqEngine::maxBands; ++i) {
        bands[(size_t) i] = proc.band (i);
        const auto& b = bands[(size_t) i];
        for (int s = 0; s < EqEngine::stagesFor (b); ++s)
            coeffs[(size_t) i][(size_t) s] = SvfCoeffs::make (b.type, sr, b.freq, EqEngine::stageQ (b, s), b.gainDb + proc.eq.dynamicGainDb (i));
    }
    juce::Path curve;
    for (int x = 0; x <= getWidth(); x += 2) {
        float mag = 1;
        for (int i = 0; i < EqEngine::maxBands; ++i)
            if (bands[(size_t) i].on)
                for (int s = 0; s < EqEngine::stagesFor (bands[(size_t) i]); ++s)
                    mag *= coeffs[(size_t) i][(size_t) s].magnitude (freqFor ((float) x), sr);
        const float y = juce::jlimit (-10.0f, (float) getHeight() + 10, yFor (juce::Decibels::gainToDecibels (mag)));
        if (x == 0) curve.startNewSubPath (0, y); else curve.lineTo ((float) x, y);
    }
    g.setColour (colours::white);
    g.strokePath (curve, juce::PathStrokeType (2.2f));

    for (int i = 0; i < EqEngine::maxBands; ++i) {
        if (! bands[(size_t) i].on) continue;
        const auto c = nodePos (i);
        const float gr = std::abs (proc.eq.dynamicGainDb (i));
        if (bands[(size_t) i].dynamic) { g.setColour (juce::Colours::orange); g.drawEllipse (juce::Rectangle<float> (22 + gr, 22 + gr).withCentre (c), 1.0f + gr / 6); }
        g.setColour (i == selected ? colours::blue : colours::silver);
        g.fillEllipse (juce::Rectangle<float> (18, 18).withCentre (c));
        g.setColour (colours::ink);
        g.drawText (juce::String (i + 1), juce::Rectangle<float> (18, 18).withCentre (c), juce::Justification::centred);
    }
    if (hover.x >= 0) {
        g.setColour (colours::white);
        g.drawText (juce::String (freqFor (hover.x), 0) + " Hz   " + juce::String (dbFor (hover.y), 1) + " dB", 8, 6, 200, 16, juce::Justification::left);
    }
    g.setColour (colours::silver);
    g.drawText ("Double-click to add a band, scroll for Q, right-click for options", getWidth() - 410, 6, 370, 16, juce::Justification::right);
}

int EqGraph::hit (juce::Point<float> p) const {
    for (int i = 0; i < EqEngine::maxBands; ++i)
        if (proc.band (i).on && nodePos (i).getDistanceFrom (p) < 12) return i;
    return -1;
}

void EqGraph::set (int b, const char* field, float v) {
    auto* p = proc.apvts.getParameter (bandId (b, field));
    p->setValueNotifyingHost (p->convertTo0to1 (v));
}

void EqGraph::gesture (int b, bool begin) {
    for (auto* f : { "freq", "gain" }) {
        auto* p = proc.apvts.getParameter (bandId (b, f));
        if (begin) p->beginChangeGesture(); else p->endChangeGesture();
    }
}

void EqGraph::mouseDown (const juce::MouseEvent& e) {
    const int i = hit (e.position);
    if (e.mods.isPopupMenu()) {
        juce::PopupMenu m;
        if (i < 0) {
            m.addItem (100, "Freeze analyser", true, frozen);
            for (int o = 11; o <= 13; ++o) m.addItem (o, "FFT " + juce::String (1 << o), true, fftOrder == o);
        } else {
            const auto b = proc.band (i);
            const juce::StringArray types { "Bell", "Low Shelf", "High Shelf", "Low Cut", "High Cut", "Notch", "Tilt", "Band Pass" };
            for (int t = 0; t < types.size(); ++t) m.addItem (200 + t, types[t], true, (int) b.type == t);
            m.addSeparator();
            m.addItem (300, "Dynamic", true, b.dynamic);
            m.addItem (301, "Solo", true, proc.soloBand == i);
            m.addItem (302, "Delete band");
        }
        m.showMenuAsync (juce::PopupMenu::Options(), [safe = juce::Component::SafePointer<EqGraph> (this), i] (int r) {
            if (safe == nullptr || r == 0) return;
            if (r == 100) safe->frozen = ! safe->frozen;
            else if (r < 100) safe->fftOrder = r;
            else if (r < 300) safe->set (i, "type", (float) (r - 200));
            else if (r == 300) safe->set (i, "dyn", safe->proc.band (i).dynamic ? 0.0f : 1.0f);
            else if (r == 301) safe->proc.soloBand = safe->proc.soloBand == i ? -1 : i;
            else { safe->set (i, "on", 0); if (safe->proc.soloBand == i) safe->proc.soloBand = -1; }
        });
        return;
    }
    if (i >= 0) {
        selected = i; dragging = i;
        proc.undo.beginNewTransaction();
        gesture (i, true);
        if (onSelect) onSelect (i);
    }
}

void EqGraph::mouseDrag (const juce::MouseEvent& e) {
    hover = e.position;
    if (dragging < 0) return;
    set (dragging, "freq", freqFor (e.position.x));
    set (dragging, "gain", juce::jlimit (-24.0f, 24.0f, dbFor (e.position.y)));
}

void EqGraph::mouseUp (const juce::MouseEvent&) { if (dragging >= 0) gesture (dragging, false); dragging = -1; }

void EqGraph::mouseDoubleClick (const juce::MouseEvent& e) {
    if (hit (e.position) >= 0) return;
    for (int i = 0; i < EqEngine::maxBands; ++i)
        if (! proc.band (i).on) {
            proc.undo.beginNewTransaction();
            set (i, "type", 0); set (i, "freq", freqFor (e.position.x)); set (i, "gain", dbFor (e.position.y)); set (i, "on", 1);
            selected = i;
            if (onSelect) onSelect (i);
            return;
        }
}

void EqGraph::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) {
    const int i = hit (e.position);
    if (i >= 0) set (i, "q", juce::jlimit (0.1f, 18.0f, proc.band (i).q * std::pow (2.0f, w.deltaY)));
}
}
