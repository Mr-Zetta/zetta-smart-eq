#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace zetta;

float ZettaSmartEQAudioProcessor::learnSecondsNeeded = 8.0f;
static constexpr double kLearnTimeoutMs = 45000.0;
static constexpr int kHop = ZettaSmartEQAudioProcessor::fftSize / 8;

static juce::String bandId (int i, const char* what) { return "b" + juce::String (i + 1) + what; }

juce::AudioProcessorValueTreeState::ParameterLayout ZettaSmartEQAudioProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    StringArray types;
    for (auto& p : getProfiles()) types.add (p.name);
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "type", 1 }, "Source Type", types, 0));

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "amount", 1 }, "Amount",
                                                       NormalisableRange<float> (0.0f, 100.0f, 0.1f), 70.0f,
                                                       AudioParameterFloatAttributes().withLabel ("%")));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "smartOn", 1 }, "Smart Filter On", true));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "output", 1 }, "Output",
                                                       NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f,
                                                       AudioParameterFloatAttributes().withLabel ("dB")));

    NormalisableRange<float> hpfRange (20.0f, 1000.0f, 0.1f); hpfRange.setSkewForCentre (120.0f);
    NormalisableRange<float> lpfRange (1000.0f, 20000.0f, 1.0f); lpfRange.setSkewForCentre (6000.0f);
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "hpfOn", 1 }, "HPF On", false));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "hpfFreq", 1 }, "HPF Freq", hpfRange, 30.0f,
                                                       AudioParameterFloatAttributes().withLabel ("Hz")));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "lpfOn", 1 }, "LPF On", false));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "lpfFreq", 1 }, "LPF Freq", lpfRange, 20000.0f,
                                                       AudioParameterFloatAttributes().withLabel ("Hz")));

    NormalisableRange<float> fRange (20.0f, 20000.0f, 0.1f); fRange.setSkewForCentre (1000.0f);
    NormalisableRange<float> gRange (-18.0f, 18.0f, 0.01f);
    NormalisableRange<float> qRange (0.3f, 8.0f, 0.01f); qRange.setSkewForCentre (1.0f);
    const float defaultFreqs[kNumBands] = { 80, 250, 700, 2000, 5000, 11000 };

    for (int i = 0; i < kNumBands; ++i)
    {
        const String n = "Band " + String (i + 1) + " ";
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { bandId (i, "On"), 1 }, n + "On", false));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { bandId (i, "Freq"), 1 }, n + "Freq", fRange, defaultFreqs[i],
                                                           AudioParameterFloatAttributes().withLabel ("Hz")));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { bandId (i, "Gain"), 1 }, n + "Gain", gRange, 0.0f,
                                                           AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { bandId (i, "Q"), 1 }, n + "Q", qRange, 1.0f));
    }
    return layout;
}

ZettaSmartEQAudioProcessor::ZettaSmartEQAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "ZettaSmartEQ", createLayout())
{
    fifoInBuf.resize ((size_t) fifoCapacity);
    fifoOutBuf.resize ((size_t) fifoCapacity);
    window.resize ((size_t) fftSize);
    for (int i = 0; i < fftSize; ++i)
        window[(size_t) i] = 0.5f - 0.5f * std::cos (2.0f * juce::MathConstants<float>::pi * (float) i / (float) fftSize);
    histIn.assign ((size_t) fftSize, 0.0f);
    histOut.assign ((size_t) fftSize, 0.0f);
    fftWork.assign ((size_t) fftSize * 2, 0.0f);
    displayIn.assign (displayFreqs().size(), -120.0f);
    displayOut.assign (displayFreqs().size(), -120.0f);
    startTimerHz (60);
}

ZettaSmartEQAudioProcessor::~ZettaSmartEQAudioProcessor() { stopTimer(); }

bool ZettaSmartEQAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    return layouts.getMainInputChannelSet() == out;
}

void ZettaSmartEQAudioProcessor::prepareToPlay (double sampleRate, int)
{
    currentSampleRate = sampleRate;
    for (int c = 0; c < 2; ++c)
    {
        hpf[c].reset(); lpf[c].reset();
        for (auto& b : bands[c]) b.reset();
        for (auto& b : smartFilters[c]) b.reset();
    }
    forceUpdate = true;
    outGain.reset (sampleRate, 0.05);
    outGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("output")->load()));
}

ZettaSmartEQAudioProcessor::ParamSnapshot ZettaSmartEQAudioProcessor::readParams() const
{
    ParamSnapshot s;
    auto v = [this] (const juce::String& id) { return apvts.getRawParameterValue (id)->load(); };
    s.amount = v ("amount") * 0.01f;
    s.hpfOn = v ("hpfOn"); s.hpfFreq = v ("hpfFreq");
    s.lpfOn = v ("lpfOn"); s.lpfFreq = v ("lpfFreq");
    s.smartOn = v ("smartOn");
    for (int k = 0; k < kSmartBands; ++k) s.smart[k] = smartGain[(size_t) k].load();
    for (int i = 0; i < kNumBands; ++i)
    {
        s.on[i] = v (bandId (i, "On"));
        s.freq[i] = v (bandId (i, "Freq"));
        s.gain[i] = v (bandId (i, "Gain"));
        s.q[i] = v (bandId (i, "Q"));
    }
    return s;
}

void ZettaSmartEQAudioProcessor::updateFilters (double sr)
{
    const auto& s = lastSnapshot;
    hpfActive = s.hpfOn > 0.5f;
    lpfActive = s.lpfOn > 0.5f;
    const auto hc = BiquadCoeffs::highPass (sr, s.hpfFreq);
    const auto lc = BiquadCoeffs::lowPass (sr, s.lpfFreq);
    for (int c = 0; c < 2; ++c) { hpf[c].c = hc; lpf[c].c = lc; }

    for (int i = 0; i < kNumBands; ++i)
    {
        const float g = s.gain[i] * s.amount;
        bandActive[i] = s.on[i] > 0.5f && std::abs (g) > 0.01f;
        const auto bc = BiquadCoeffs::peak (sr, s.freq[i], s.q[i], g);
        for (int c = 0; c < 2; ++c) bands[c][i].c = bc;
    }
    for (int k = 0; k < kSmartBands; ++k)
    {
        const float g = s.smartOn > 0.5f ? s.smart[k] * s.amount : 0.0f;
        smartActive[k] = std::abs (g) > 0.01f;
        const auto sc = BiquadCoeffs::peak (sr, smartBandFreq (k), kSmartQ, g);
        for (int c = 0; c < 2; ++c) smartFilters[c][k].c = sc;
    }
}

void ZettaSmartEQAudioProcessor::pushMono (juce::AbstractFifo& fifo, std::vector<float>& buf,
                                           const juce::AudioBuffer<float>& b, int numCh, int n)
{
    if (numCh <= 0) return;
    n = std::min (n, fifo.getFreeSpace());
    int s1, n1, s2, n2;
    fifo.prepareToWrite (n, s1, n1, s2, n2);
    const float* l = b.getReadPointer (0);
    const float* r = b.getReadPointer (numCh > 1 ? 1 : 0);
    for (int i = 0; i < n1; ++i) buf[(size_t) (s1 + i)] = 0.5f * (l[i] + r[i]);
    for (int i = 0; i < n2; ++i) buf[(size_t) (s2 + i)] = 0.5f * (l[n1 + i] + r[n1 + i]);
    fifo.finishedWrite (n1 + n2);
}

void ZettaSmartEQAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int numCh = std::min (getTotalNumOutputChannels(), 2);
    const int n = buffer.getNumSamples();
    for (int c = getTotalNumInputChannels(); c < getTotalNumOutputChannels(); ++c)
        buffer.clear (c, 0, n);

    pushMono (fifoIn, fifoInBuf, buffer, numCh, n);

    const auto snap = readParams();
    if (forceUpdate || ! (snap == lastSnapshot))
    {
        lastSnapshot = snap;
        updateFilters (currentSampleRate.load());
        forceUpdate = false;
    }

    for (int c = 0; c < numCh; ++c)
    {
        float* d = buffer.getWritePointer (c);
        if (hpfActive) for (int i = 0; i < n; ++i) d[i] = hpf[c].process (d[i]);
        for (int k = 0; k < kSmartBands; ++k)
            if (smartActive[k]) for (int i = 0; i < n; ++i) d[i] = smartFilters[c][k].process (d[i]);
        for (int b = 0; b < kNumBands; ++b)
            if (bandActive[b]) for (int i = 0; i < n; ++i) d[i] = bands[c][b].process (d[i]);
        if (lpfActive) for (int i = 0; i < n; ++i) d[i] = lpf[c].process (d[i]);
    }

    outGain.setTargetValue (juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("output")->load()));
    for (int i = 0; i < n; ++i)
    {
        const float g = outGain.getNextValue();
        for (int c = 0; c < numCh; ++c) buffer.getWritePointer (c)[i] *= g;
    }

    pushMono (fifoOut, fifoOutBuf, buffer, numCh, n);
}

// ------------------------------------------------------------------ analysis (message thread)

bool ZettaSmartEQAudioProcessor::analyzeFrame (const std::vector<float>& hist, std::vector<double>& power, float& rmsDb)
{
    double sq = 0;
    for (int i = 0; i < fftSize; ++i)
    {
        sq += (double) hist[(size_t) i] * hist[(size_t) i];
        fftWork[(size_t) i] = hist[(size_t) i] * window[(size_t) i];
    }
    std::fill (fftWork.begin() + fftSize, fftWork.end(), 0.0f);
    rmsDb = (float) (10.0 * std::log10 (sq / fftSize + 1.0e-20));

    fft.performFrequencyOnlyForwardTransform (fftWork.data(), true);
    power.resize ((size_t) fftSize / 2 + 1);
    const double norm = 4.0 / fftSize; // Hann: sine of amplitude A -> magnitude A*N/4
    for (size_t b = 0; b < power.size(); ++b)
    {
        const double m = fftWork[b] * norm;
        power[b] = m * m;
    }
    return true;
}

void ZettaSmartEQAudioProcessor::consumeFifo (juce::AbstractFifo& fifo, std::vector<float>& buf,
                                              std::vector<float>& hist, std::vector<float>& pending, bool isInput)
{
    const int avail = fifo.getNumReady();
    if (avail > 0)
    {
        int s1, n1, s2, n2;
        fifo.prepareToRead (avail, s1, n1, s2, n2);
        pending.insert (pending.end(), buf.begin() + s1, buf.begin() + s1 + n1);
        pending.insert (pending.end(), buf.begin() + s2, buf.begin() + s2 + n2);
        fifo.finishedRead (n1 + n2);
    }

    // If the UI fell far behind, skip old audio (but never while learning).
    if (! (isInput && learning) && pending.size() > (size_t) (kHop * 8))
        pending.erase (pending.begin(), pending.end() - kHop * 4);

    std::vector<double> power;
    auto& display = isInput ? displayIn : displayOut;
    const double sr = currentSampleRate.load();

    while (pending.size() >= (size_t) kHop)
    {
        std::memmove (hist.data(), hist.data() + kHop, sizeof (float) * (size_t) (fftSize - kHop));
        std::copy (pending.begin(), pending.begin() + kHop, hist.begin() + (fftSize - kHop));
        pending.erase (pending.begin(), pending.begin() + kHop);

        float rmsDb = -200.0f;
        analyzeFrame (hist, power, rmsDb);

        powerToDisplayDb (power, sr, fftSize, displayTmp);
        for (size_t i = 0; i < displayTmp.size(); ++i)
        {
            const float v = std::max (displayTmp[i], -140.0f);
            float& d = display[i];
            d += (v > d ? 0.35f : 0.06f) * (v - d); // fast rise, slow smooth fall
        }

        if (isInput && learning && rmsDb > -60.0f && learnFrames.size() < 4000)
        {
            learnFrames.emplace_back (power.begin(), power.end());
            learnFrameDb.push_back (rmsDb);
        }
    }
}

void ZettaSmartEQAudioProcessor::timerCallback()
{
    consumeFifo (fifoIn, fifoInBuf, histIn, pendingIn, true);
    consumeFifo (fifoOut, fifoOutBuf, histOut, pendingOut, false);

    if (learning)
    {
        const float secs = (float) (learnFrames.size() * (size_t) kHop / currentSampleRate.load());
        learnProgress = juce::jlimit (0.0f, 1.0f, secs / learnSecondsNeeded);

        if (learnProgress >= 1.0f)
            finishLearning();
        else if (juce::Time::getMillisecondCounterHiRes() - learnStartMs > kLearnTimeoutMs)
        {
            if (secs >= 1.0f) finishLearning();
            else
            {
                learning = false;
                explanation = "No signal detected. Press LEARN, then press Play in Cubase so audio reaches the plugin.";
            }
        }
    }
}

void ZettaSmartEQAudioProcessor::toggleLearning()
{
    if (learning)
    {
        // Stop early = take the result from what was heard so far (if there is enough).
        const float secs = (float) (learnFrames.size() * (size_t) kHop / currentSampleRate.load());
        if (secs >= 2.0f) { finishLearning(); return; }
        learning = false;
        learnProgress = 0.0f;
        explanation = "Learning cancelled (less than 2 seconds of sound was heard).";
        return;
    }
    const int typeIdx = (int) apvts.getRawParameterValue ("type")->load();
    if (getProfiles()[(size_t) typeIdx].isReference && referenceGrid.empty())
    {
        explanation = "Load a reference track first: open the SOURCE menu -> Load Reference...";
        return;
    }
    learnFrames.clear();
    learnFrameDb.clear();
    pendingIn.clear();
    learnProfile = (int) apvts.getRawParameterValue ("type")->load();
    learnStartMs = juce::Time::getMillisecondCounterHiRes();
    learnProgress = 0.0f;
    learning = true;
    explanation = "Listening as \"" + juce::String (getProfiles()[(size_t) learnProfile].name)
                + "\"... play the loudest/most typical part (8 seconds of sound needed).";
}

void ZettaSmartEQAudioProcessor::setParam (const juce::String& id, float value)
{
    if (auto* p = apvts.getParameter (id))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (value));
        p->endChangeGesture();
    }
}

void ZettaSmartEQAudioProcessor::finishLearning()
{
    learning = false;
    learnProgress = 1.0f;

    // Only average the frames where the source is really playing (within 25 dB of its loudest).
    const float loudest = learnFrameDb.empty() ? -200.0f : *std::max_element (learnFrameDb.begin(), learnFrameDb.end());
    std::vector<double> avg ((size_t) fftSize / 2 + 1, 0.0);
    int used = 0;
    for (size_t f = 0; f < learnFrames.size(); ++f)
    {
        if (learnFrameDb[f] < loudest - 25.0f) continue;
        for (size_t b = 0; b < avg.size(); ++b) avg[b] += learnFrames[f][b];
        ++used;
    }
    const float secs = (float) (learnFrames.size() * (size_t) kHop / currentSampleRate.load());
    learnFrames.clear();
    learnFrameDb.clear();

    if (used == 0) { explanation = "No signal detected."; return; }
    for (auto& v : avg) v /= used;

    const double sr = currentSampleRate.load();
    zetta::Profile prof = getProfiles()[(size_t) learnProfile];
    if (prof.isReference)
    {
        if (referenceGrid.empty()) { explanation = "Load a reference track first."; return; }
        prof.target.clear();
        const auto& gf = gridFreqs();
        // smooth the reference exactly like the measured spectrum (~1 octave) so only tonal balance is matched
        for (size_t i = 0; i < gf.size(); ++i)
        {
            double sum = 0; int cnt = 0;
            for (int k = (int) i - 6; k <= (int) i + 6; ++k)
                if (k >= 0 && k < (int) gf.size()) { sum += referenceGrid[(size_t) k]; ++cnt; }
            prof.target.emplace_back (gf[i], (float) (sum / cnt));
        }
        prof.name = "Reference: " + referenceName.toStdString();
    }
    const auto res = fitEq (prof, powerSpectrumToGridDb (avg, sr, fftSize), sr, secs);
    if (! res.ok) { explanation = res.explanation; return; }

    setParam ("hpfOn", res.hpfOn ? 1.0f : 0.0f);
    setParam ("hpfFreq", res.hpfHz);
    setParam ("lpfOn", res.lpfOn ? 1.0f : 0.0f);
    setParam ("lpfFreq", res.lpfHz);
    for (int i = 0; i < kNumBands; ++i)
    {
        const auto& b = res.bands[(size_t) i];
        setParam (bandId (i, "On"), b.on ? 1.0f : 0.0f);
        setParam (bandId (i, "Freq"), b.freq);
        setParam (bandId (i, "Gain"), b.gainDb);
        setParam (bandId (i, "Q"), b.q);
    }

    for (int k = 0; k < kSmartBands; ++k) smartGain[(size_t) k] = res.smartGainsDb[(size_t) k];
    setParam ("smartOn", 1.0f);
    targetCurve = res.targetGridDb;
    learnedProfile = learnProfile;
    explanation = res.explanation;
}

bool ZettaSmartEQAudioProcessor::loadReference (const juce::File& file, juce::String& error)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (file));
    if (reader == nullptr) { error = "Cannot read this file (use WAV, AIFF, FLAC, OGG or MP3)."; return false; }

    const double sr = reader->sampleRate;
    const auto total = (juce::int64) std::min<double> ((double) reader->lengthInSamples, sr * 300.0); // max 5 minutes
    const int hop = fftSize / 2;
    juce::AudioBuffer<float> block ((int) juce::jmax (1u, reader->numChannels), hop);
    std::vector<float> hist ((size_t) fftSize, 0.0f);
    std::vector<double> power, avg ((size_t) fftSize / 2 + 1, 0.0);
    std::vector<std::vector<float>> frames; std::vector<float> frameDb;

    for (juce::int64 pos = 0; pos + hop <= total; pos += hop)
    {
        reader->read (&block, 0, hop, pos, true, true);
        std::memmove (hist.data(), hist.data() + hop, sizeof (float) * (size_t) (fftSize - hop));
        for (int i = 0; i < hop; ++i)
        {
            float m = 0;
            for (int c = 0; c < block.getNumChannels(); ++c) m += block.getSample (c, i);
            hist[(size_t) (fftSize - hop + i)] = m / (float) block.getNumChannels();
        }
        float rmsDb = -200.0f;
        analyzeFrame (hist, power, rmsDb);
        if (rmsDb > -60.0f) { frames.emplace_back (power.begin(), power.end()); frameDb.push_back (rmsDb); }
    }
    if (frames.size() < 8) { error = "The file is too short or silent."; return false; }

    const float loudest = *std::max_element (frameDb.begin(), frameDb.end());
    int used = 0;
    for (size_t f = 0; f < frames.size(); ++f)
    {
        if (frameDb[f] < loudest - 25.0f) continue;
        for (size_t b = 0; b < avg.size(); ++b) avg[b] += frames[f][b];
        ++used;
    }
    for (auto& v : avg) v /= juce::jmax (1, used);

    referenceGrid = powerSpectrumToGridDb (avg, sr, fftSize);
    referenceName = file.getFileNameWithoutExtension();
    explanation = "Reference loaded: \"" + referenceName + "\" (" + juce::String (juce::roundToInt (frames.size() * (size_t) hop / sr))
                + " s analysed). Select \"Reference Track\", press LEARN and play your track.";
    return true;
}

float ZettaSmartEQAudioProcessor::getResponseDb (float hz) const
{
    const auto s = readParams();
    const double sr = currentSampleRate.load();
    double db = 0;
    if (s.hpfOn > 0.5f) db += BiquadCoeffs::highPass (sr, s.hpfFreq).magnitudeDb (hz, sr);
    if (s.lpfOn > 0.5f) db += BiquadCoeffs::lowPass (sr, s.lpfFreq).magnitudeDb (hz, sr);
    for (int i = 0; i < kNumBands; ++i)
        if (s.on[i] > 0.5f)
            db += BiquadCoeffs::peak (sr, s.freq[i], s.q[i], s.gain[i] * s.amount).magnitudeDb (hz, sr);
    if (s.smartOn > 0.5f)
        for (int k = 0; k < kSmartBands; ++k)
            if (std::abs (s.smart[k] * s.amount) > 0.01f)
                db += BiquadCoeffs::peak (sr, smartBandFreq (k), kSmartQ, s.smart[k] * s.amount).magnitudeDb (hz, sr);
    return (float) db;
}

// ------------------------------------------------------------------ state

void ZettaSmartEQAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("explanation", explanation, nullptr);
    state.setProperty ("learnedProfile", learnedProfile, nullptr);
    juce::StringArray t;
    for (auto v : targetCurve) t.add (juce::String (v, 2));
    state.setProperty ("targetCurve", t.joinIntoString (","), nullptr);
    juce::StringArray rg;
    for (auto v : referenceGrid) rg.add (juce::String (v, 2));
    state.setProperty ("referenceGrid", rg.joinIntoString (","), nullptr);
    state.setProperty ("referenceName", referenceName, nullptr);
    juce::StringArray sg;
    for (auto& v : smartGain) sg.add (juce::String (v.load(), 3));
    state.setProperty ("smartGains", sg.joinIntoString (","), nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, destData);
}

void ZettaSmartEQAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        auto state = juce::ValueTree::fromXml (*xml);
        if (! state.isValid()) return;
        explanation = state.getProperty ("explanation", explanation).toString();
        learnedProfile = (int) state.getProperty ("learnedProfile", -1);
        targetCurve.clear();
        juce::StringArray t;
        t.addTokens (state.getProperty ("targetCurve", "").toString(), ",", "");
        t.removeEmptyStrings();
        for (auto& s : t) targetCurve.push_back (s.getFloatValue());
        if (targetCurve.size() != gridFreqs().size()) targetCurve.clear();
        referenceGrid.clear();
        juce::StringArray rg;
        rg.addTokens (state.getProperty ("referenceGrid", "").toString(), ",", "");
        rg.removeEmptyStrings();
        for (auto& v : rg) referenceGrid.push_back (v.getFloatValue());
        if (referenceGrid.size() != gridFreqs().size()) referenceGrid.clear();
        referenceName = state.getProperty ("referenceName", "").toString();
        juce::StringArray sg;
        sg.addTokens (state.getProperty ("smartGains", "").toString(), ",", "");
        sg.removeEmptyStrings();
        for (int k = 0; k < kSmartBands; ++k)
            smartGain[(size_t) k] = (sg.size() == kSmartBands) ? sg[k].getFloatValue() : 0.0f;
        apvts.replaceState (state);
        forceUpdate = true;
    }
}

juce::AudioProcessorEditor* ZettaSmartEQAudioProcessor::createEditor()
{
    return new ZettaSmartEQAudioProcessorEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ZettaSmartEQAudioProcessor();
}
