#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace cc;
static const char* bandFields[] { "on", "type", "freq", "gain", "q", "slope", "dyn", "thr", "range", "att", "rel" };

juce::AudioProcessorValueTreeState::ParameterLayout CurveClipProcessor::layout() {
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout p;
    auto f = [&] (const String& id, const String& name, float lo, float hi, float def, float centre = 0, const String& unit = {}) {
        NormalisableRange<float> range (lo, hi);
        if (centre > 0) range.setSkewForCentre (centre);
        p.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, range, def,
               AudioParameterFloatAttributes().withLabel (unit)
                   .withStringFromValueFunction ([] (float v, int) { return String (v, std::abs (v) >= 100 ? 0 : 2); })));
    };
    auto b = [&] (const String& id, const String& name, bool def) {
        p.add (std::make_unique<AudioParameterBool> (ParameterID { id, 1 }, name, def));
    };
    auto c = [&] (const String& id, const String& name, const StringArray& items, int def) {
        p.add (std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name, items, def));
    };

    f ("input", "Input", -24, 24, 0, 0, "dB");
    f ("drive", "Drive", 0, 36, 0, 0, "dB");
    f ("thresh", "Threshold", -24, 0, 0, 0, "dB");
    f ("ceil", "Ceiling", -24, 0, 0, 0, "dB");
    f ("soft", "Softness", 0, 100, 35, 0, "%");
    c ("knee", "Knee shape", { "Tanh", "Algebraic", "Cubic" }, 0);
    c ("blendMode", "Core routing", { "Curve > Clip", "Clip > Curve", "Parallel" }, 0);
    f ("blend", "Clip Blend", 0, 100, 100, 0, "%");
    f ("curveMix", "Curve Mix", 0, 100, 100, 0, "%");
    f ("tension", "Curve Tension", -1, 1, 0);
    f ("skew", "Curve Skew", -1, 1, 0);
    f ("preSmooth", "Pre Smooth", 0, 100, 0, 0, "%");
    f ("postSmooth", "Post Smooth", 0, 100, 0, 0, "%");
    f ("mix", "Dry/Wet", 0, 100, 100, 0, "%");
    f ("output", "Output", -24, 24, 0, 0, "dB");
    b ("autoGain", "Auto Gain", false);
    b ("limiter", "Safety Limiter", true);
    f ("limCeil", "Limiter Ceiling", -12, 0, -0.1f, 0, "dBTP");
    c ("os", "Oversampling", { "1x", "2x", "4x", "8x", "16x" }, 1);
    c ("osType", "OS Filter", { "IIR (low latency)", "FIR (linear phase)" }, 0);
    c ("routing", "Routing", { "Stereo", "Mid only", "Side only", "Dual Mono", "Mid/Side" }, 0);
    f ("tilt", "Post Tilt", -6, 6, 0, 0, "dB");
    f ("air", "Air", -6, 12, 0, 0, "dB");
    f ("deharsh", "De-Harsh", 0, 12, 0, 0, "dB");
    b ("delta", "Delta", false);
    b ("bypass", "Bypass", false);
    b ("invL", "Invert L", false);
    b ("invR", "Invert R", false);
    b ("mono", "Mono Check", false);

    const float freqs[] { 30, 80, 160, 300, 600, 1000, 2000, 3500, 5000, 8000, 12000, 16000 };
    for (int i = 0; i < EqEngine::maxBands; ++i) {
        const auto n = "Band " + String (i + 1) + " ";
        b (bandId (i, "on"), n + "On", false);
        c (bandId (i, "type"), n + "Type", { "Bell", "Low Shelf", "High Shelf", "Low Cut", "High Cut", "Notch", "Tilt", "Band Pass" }, 0);
        f (bandId (i, "freq"), n + "Freq", 20, 20000, freqs[i], 1000, "Hz");
        f (bandId (i, "gain"), n + "Gain", -24, 24, 0, 0, "dB");
        f (bandId (i, "q"), n + "Q", 0.1f, 18, 0.707f, 1, "");
        c (bandId (i, "slope"), n + "Slope", { "12 dB/oct", "24 dB/oct", "48 dB/oct" }, 0);
        b (bandId (i, "dyn"), n + "Dynamic", false);
        f (bandId (i, "thr"), n + "Threshold", -60, 0, -24, 0, "dB");
        f (bandId (i, "range"), n + "Range", -18, 18, -6, 0, "dB");
        f (bandId (i, "att"), n + "Attack", 0.1f, 200, 10, 20, "ms");
        f (bandId (i, "rel"), n + "Release", 10, 1000, 120, 150, "ms");
    }
    return p;
}

CurveClipProcessor::CurveClipProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, &undo, "CurveClip", layout()) {
    for (int i = 0; i < EqEngine::maxBands; ++i)
        for (int k = 0; k < 11; ++k) raw[(size_t) i].v[k] = apvts.getRawParameterValue (bandId (i, bandFields[k]));
    apvts.state.setProperty ("curve", CurveModel().toString(), nullptr);
    apvts.state.addListener (this);
    publishCurve();
    for (auto& s : slots) s = apvts.copyState();
    startTimerHz (30);
}

CurveClipProcessor::~CurveClipProcessor() { stopTimer(); apvts.state.removeListener (this); }

CurveModel CurveClipProcessor::curve() const { return CurveModel::fromString (apvts.state["curve"].toString()); }
void CurveClipProcessor::setCurve (const CurveModel& m) { apvts.state.setProperty ("curve", m.toString(), &undo); }
void CurveClipProcessor::publishCurve() {
    curveDirty = false;
    shaper.publish (curve(), value ("tension"), value ("skew"));
}
void CurveClipProcessor::valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier& id) {
    if (id == juce::Identifier ("curve")) publishCurve();
}
void CurveClipProcessor::timerCallback() {
    static const juce::Identifier unused ("x");
    // tension/skew are parameters: rebuild the table here, off the audio thread
    const auto key = juce::String (value ("tension"), 4) + "/" + juce::String (value ("skew"), 4);
    if (curveDirty || key != apvts.state.getProperty ("shape").toString()) {
        apvts.state.setProperty ("shape", key, nullptr);
        publishCurve();
    }
    if (latencyNow != getLatencySamples()) setLatencySamples (latencyNow);
}

BandParams CurveClipProcessor::band (int i) const {
    const auto& r = raw[(size_t) i].v;
    BandParams b;
    b.on = *r[0] > 0.5f; b.type = (BandType) (int) r[1]->load(); b.freq = *r[2]; b.gainDb = *r[3]; b.q = *r[4];
    b.slope = (int) r[5]->load(); b.dynamic = *r[6] > 0.5f; b.thresholdDb = *r[7]; b.rangeDb = *r[8];
    b.attackMs = *r[9]; b.releaseMs = *r[10];
    return b;
}

bool CurveClipProcessor::isBusesLayoutSupported (const BusesLayout& l) const {
    const auto out = l.getMainOutputChannelSet();
    return out == l.getMainInputChannelSet()
        && (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo());
}

void CurveClipProcessor::prepareToPlay (double rate, int block) {
    sr = rate;
    maxChunk = juce::jmax (32, block);
    eq.prepare (sr); postEq.prepare (sr); limiter.prepare (sr); autoGain.prepare (sr);
    oversampler.prepare (maxChunk);
    oversampler.select ((int) value ("os"), value ("osType") > 0.5f);
    ramps.setSize (numSmooth, maxChunk); dry.setSize (2, maxChunk); encoded.setSize (2, maxChunk); work.setSize (2, maxChunk);
    for (auto* d : { &dryDelay, &encodedDelay, &totalDelay }) { d->prepare ({ sr, (juce::uint32) maxChunk, 2 }); d->reset(); }
    for (auto& s : smooth) s.reset (sr, 0.02);
    const char* ids[] { "input", "drive", "thresh", "ceil", "soft", "blend", "curveMix", "mix", "output" };
    for (int i = 0; i < numSmooth; ++i) {
        float v = value (ids[i]);
        if (i == sIn || i == sDrive || i == sThresh || i == sCeil || i == sOut) v = juce::Decibels::decibelsToGain (v);
        else v *= 0.01f;
        smooth[(size_t) i].setCurrentAndTargetValue (v);
    }
    dcR = (float) std::exp (-juce::MathConstants<double>::twoPi * 7.0 / sr);
    std::memset (dcState, 0, sizeof (dcState)); std::memset (smoothState, 0, sizeof (smoothState));
    for (auto& a : kState) for (auto& s : a) s = {};
    for (auto& s : soloState) s = {};
    kShelf = SvfCoeffs::make (BandType::highShelf, sr, 1500.0f, 0.707f, 4.0f);
    kHigh = SvfCoeffs::make (BandType::lowCut, sr, 38.0f, 0.5f, 0.0f);
    lufsPower = 0;
    latencyNow = oversampler.latency() + limiter.latency();
    setLatencySamples (latencyNow);
    publishCurve();
}

void CurveClipProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    juce::ScopedNoDenormals noDenormals;
    const int total = buffer.getNumSamples(), channels = buffer.getNumChannels();
    if (channels == 0) return;
    for (int start = 0; start < total; start += maxChunk) {
        const int n = juce::jmin (maxChunk, total - start);
        work.copyFrom (0, 0, buffer, 0, start, n);
        work.copyFrom (1, 0, buffer, channels > 1 ? 1 : 0, start, n);
        processChunk (work.getWritePointer (0), work.getWritePointer (1), n);
        for (int ch = 0; ch < juce::jmin (channels, 2); ++ch) buffer.copyFrom (ch, start, work, ch, 0, n);
    }
}

void CurveClipProcessor::processChunk (float* l, float* r, int n) {
    float* io[2] { l, r };
    shaper.acquire();
    oversampler.select ((int) value ("os"), value ("osType") > 0.5f);
    const int osLat = oversampler.latency(), totalLat = osLat + limiter.latency();
    latencyNow = totalLat;
    dryDelay.setDelay ((float) osLat); encodedDelay.setDelay ((float) osLat); totalDelay.setDelay ((float) totalLat);

    auto gain = [&] (const char* id) { return juce::Decibels::decibelsToGain (value (id)); };
    const float targets[numSmooth] { gain ("input"), gain ("drive"), gain ("thresh"), gain ("ceil"), value ("soft") * 0.01f,
        value ("blend") * 0.01f, value ("curveMix") * 0.01f, value ("mix") * 0.01f, gain ("output") };
    for (int k = 0; k < numSmooth; ++k) {
        smooth[(size_t) k].setTargetValue (targets[k]);
        auto* d = ramps.getWritePointer (k);
        for (int i = 0; i < n; ++i) d[i] = smooth[(size_t) k].getNextValue();
    }
    auto ramp = [&] (int k) { return ramps.getReadPointer (k); };

    const int routing = (int) value ("routing");
    const bool ms = routing == 1 || routing == 2 || routing == 4;
    float peakIn = 0;
    preFifo.push (l, r, n);

    // input gain, total-latency dry copy, optional M/S encode, DC blocker
    float* dryW[2] { dry.getWritePointer (0), dry.getWritePointer (1) };
    float* enc[2] { encoded.getWritePointer (0), encoded.getWritePointer (1) };
    auto dcBlock = [this] (float x, int stage, int ch) {
        auto* s = dcState[stage][ch];
        const float y = x - s[0] + dcR * s[1];
        s[0] = x; s[1] = y;
        return y;
    };
    for (int i = 0; i < n; ++i) {
        for (int ch = 0; ch < 2; ++ch) { io[ch][i] *= ramp (sIn)[i]; dryW[ch][i] = io[ch][i]; peakIn = juce::jmax (peakIn, std::abs (io[ch][i])); }
        if (ms) { const float m = 0.5f * (l[i] + r[i]), s = 0.5f * (l[i] - r[i]); l[i] = m; r[i] = s; }
        for (int ch = 0; ch < 2; ++ch) {
            encodedDelay.pushSample (ch, io[ch][i]); enc[ch][i] = encodedDelay.popSample (ch);
            io[ch][i] = dcBlock (io[ch][i], 0, ch);
        }
    }

    for (int b = 0; b < EqEngine::maxBands; ++b) eq.setBand (b, band (b));
    eq.process (l, r, n, routing != 3 && routing != 4);

    // oversampled non-linear core
    juce::dsp::AudioBlock<float> block (io, 2, (size_t) n);
    auto up = oversampler.up (block);
    const int factor = oversampler.factor();
    const auto knee = (Knee) (int) value ("knee");
    const int mode = (int) value ("blendMode");
    auto smoothCoeff = [&] (const char* id) {
        const float amount = value (id) * 0.01f;
        if (amount <= 0) return 1.0f;
        const float fc = 20000.0f * std::pow (0.05f, amount);
        return (float) (1.0 - std::exp (-juce::MathConstants<double>::twoPi * fc / (sr * factor)));
    };
    const float preA = smoothCoeff ("preSmooth"), postA = smoothCoeff ("postSmooth");
    float pos = 0, neg = 0, worst = 1;
    for (int ch = 0; ch < 2; ++ch) {
        auto* d = up.getChannelPointer ((size_t) ch);
        for (int j = 0; j < (int) up.getNumSamples(); ++j) {
            const int i = j / factor;
            const float t = ramp (sThresh)[i], c = ramp (sCeil)[i], k = ramp (sSoft)[i],
                        blend = ramp (sBlend)[i], cm = ramp (sCurveMix)[i];
            smoothState[0][ch] += preA * (d[j] * ramp (sDrive)[i] - smoothState[0][ch]);
            const float x = smoothState[0][ch];
            pos = juce::jmax (pos, x); neg = juce::jmin (neg, x);
            auto curved = [&] (float v) { return v + cm * (shaper.process (v) - v); };
            auto clipped = [&] (float v) { return SoftClipper::process (v, t, c, k, knee); };
            float y;
            if (mode == 0)      { const float s = curved (x);  y = s + blend * (clipped (s) - s); }
            else if (mode == 1) { const float s = x + blend * (clipped (x) - x); y = curved (s); }
            else                { const float s = curved (x);  y = s + blend * (clipped (x) - s); }
            if (std::abs (x) > 0.05f) worst = juce::jmin (worst, std::abs (y) / std::abs (x));
            smoothState[1][ch] += postA * (y - smoothState[1][ch]);
            d[j] = smoothState[1][ch];
        }
    }
    oversampler.down (block);
    tracePos = pos; traceNeg = neg;
    clipGrDb = juce::Decibels::gainToDecibels (worst);

    const bool autoOn = value ("autoGain") > 0.5f;
    for (int i = 0; i < n; ++i) {
        for (int ch = 0; ch < 2; ++ch) io[ch][i] = dcBlock (io[ch][i], 1, ch);
        const float g = autoGain.next (enc[0][i] * enc[0][i] + enc[1][i] * enc[1][i], l[i] * l[i] + r[i] * r[i], autoOn);
        l[i] *= g; r[i] *= g;
        if (routing == 1) r[i] = enc[1][i];
        if (routing == 2) l[i] = enc[0][i];
        if (ms) { const float m = l[i], s = r[i]; l[i] = m + s; r[i] = m - s; }
    }

    BandParams tilt { true, false, BandType::tilt, 1000, value ("tilt"), 0.5f };
    BandParams air { true, false, BandType::highShelf, 10000, value ("air"), 0.707f };
    BandParams harsh { true, true, BandType::bell, 4500, 0, 1.2f, 0, -30, -value ("deharsh"), 3, 80 };
    postEq.setBand (0, tilt); postEq.setBand (1, air); postEq.setBand (2, harsh);
    postEq.process (l, r, n, true);

    const int solo = soloBand.load();
    if (solo >= 0) {
        const auto b = band (solo);
        soloCoeffs = SvfCoeffs::make (BandType::bandPass, sr, b.freq, juce::jmax (1.0f, b.q), 0);
    }
    const bool bypass = value ("bypass") > 0.5f, delta = value ("delta") > 0.5f, limit = value ("limiter") > 0.5f;
    const bool inv[2] { value ("invL") > 0.5f, value ("invR") > 0.5f }, mono = value ("mono") > 0.5f;
    const float limC = gain ("limCeil");
    float peakOut = 0, minLim = 1;
    const float lufsCoeff = (float) (1.0 - std::exp (-1.0 / (0.4 * sr)));

    for (int i = 0; i < n; ++i) {
        float aligned[2];
        for (int ch = 0; ch < 2; ++ch) {
            dryDelay.pushSample (ch, dryW[ch][i]);
            const float d = dryDelay.popSample (ch);
            io[ch][i] = (d + ramp (sMix)[i] * (io[ch][i] - d)) * ramp (sOut)[i];
            totalDelay.pushSample (ch, dryW[ch][i]);
            aligned[ch] = totalDelay.popSample (ch);
        }
        minLim = juce::jmin (minLim, limiter.process (l[i], r[i], limC, limit));
        for (int ch = 0; ch < 2; ++ch) {
            float& x = io[ch][i];
            if (delta) x -= aligned[ch];
            if (solo >= 0) x = soloState[ch].process (aligned[ch], soloCoeffs);
            if (bypass) x = aligned[ch];
            else if (inv[ch]) x = -x;
        }
        if (mono) l[i] = r[i] = 0.5f * (l[i] + r[i]);
        float power = 0;
        for (int ch = 0; ch < 2; ++ch) {
            const float k = kState[ch][1].process (kState[ch][0].process (io[ch][i], kShelf), kHigh);
            power += k * k;
            peakOut = juce::jmax (peakOut, std::abs (io[ch][i]));
        }
        lufsPower += lufsCoeff * (power - lufsPower);
    }
    postFifo.push (l, r, n);
    inPeak = juce::jmax (peakIn, inPeak.load()); outPeak = juce::jmax (peakOut, outPeak.load());
    limitGrDb = juce::Decibels::gainToDecibels (minLim);
    lufs = -0.691f + 10.0f * std::log10 (lufsPower + 1.0e-10f);
}

void CurveClipProcessor::switchSlot (int next) {
    if (next == slot) return;
    slots[(size_t) slot] = apvts.copyState();
    slot = next;
    apvts.replaceState (slots[(size_t) slot].createCopy());
    undo.clearUndoHistory();
}

void CurveClipProcessor::getStateInformation (juce::MemoryBlock& data) {
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, data);
}

void CurveClipProcessor::setStateInformation (const void* data, int size) {
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType())) apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* CurveClipProcessor::createEditor() { return new CurveClipEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new CurveClipProcessor(); }
