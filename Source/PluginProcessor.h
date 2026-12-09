#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>
#include <cstring>
#include "Biquad.h"
#include "SmartAnalyzer.h"

class ZettaSmartEQAudioProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    ZettaSmartEQAudioProcessor();
    ~ZettaSmartEQAudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Zetta Smart EQ"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // ---- used by the editor (message thread) ----
    juce::AudioProcessorValueTreeState apvts;
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    void toggleLearning();
    bool isLearning() const { return learning; }
    float getLearnProgress() const { return learnProgress; }
    const juce::String& getExplanation() const { return explanation; }
    int getLearnedProfile() const { return learnedProfile; }

    // Reference track: its average spectrum becomes the target for the "Reference Track" profile.
    bool loadReference (const juce::File& file, juce::String& error);
    bool hasReference() const { return ! referenceGrid.empty(); }
    const juce::String& getReferenceName() const { return referenceName; }

    // Display data on the 1/48-octave display grid (dB); target curve on the 1/12-octave analysis grid, updated ~30x per second.
    const std::vector<float>& getDisplayIn() const { return displayIn; }
    const std::vector<float>& getDisplayOut() const { return displayOut; }
    const std::vector<float>& getTargetCurve() const { return targetCurve; }
    double getCurrentSampleRate() const { return currentSampleRate.load(); }

    // For offline tests: run one analysis tick without the timer.
    void pumpAnalysis() { timerCallback(); }

    // Total EQ response (dB) at a frequency, using current parameter values.
    float getResponseDb (float hz) const;

    static float learnSecondsNeeded; // seconds of sound LEARN listens to (tests may raise it)
    static constexpr int fftOrder = 13;
    static constexpr int fftSize = 1 << fftOrder;

private:
    void timerCallback() override;
    void updateFilters (double sr);
    void finishLearning();
    void setParam (const juce::String& id, float value);

    struct ParamSnapshot
    {
        float amount = 0, hpfOn = 0, hpfFreq = 0, lpfOn = 0, lpfFreq = 0, smartOn = 0;
        float smart[zetta::kSmartBands] {};
        float on[zetta::kNumBands] {}, freq[zetta::kNumBands] {}, gain[zetta::kNumBands] {}, q[zetta::kNumBands] {};
        bool operator== (const ParamSnapshot& o) const { return std::memcmp (this, &o, sizeof (*this)) == 0; }
    };
    ParamSnapshot readParams() const;

    // DSP (audio thread)
    zetta::Biquad hpf[2], lpf[2], bands[2][zetta::kNumBands];
    bool hpfActive = false, lpfActive = false, bandActive[zetta::kNumBands] {};
    zetta::Biquad smartFilters[2][zetta::kSmartBands];
    bool smartActive[zetta::kSmartBands] {};
    std::array<std::atomic<float>, zetta::kSmartBands> smartGain {}; // learned smart-filter curve (dB, before AMOUNT)
    ParamSnapshot lastSnapshot;
    std::atomic<bool> forceUpdate { true };
    juce::LinearSmoothedValue<float> outGain;
    std::atomic<double> currentSampleRate { 44100.0 };

    // Audio thread -> message thread sample transfer
    static constexpr int fifoCapacity = 1 << 17;
    juce::AbstractFifo fifoIn { fifoCapacity }, fifoOut { fifoCapacity };
    std::vector<float> fifoInBuf, fifoOutBuf;
    void pushMono (juce::AbstractFifo& fifo, std::vector<float>& buf, const juce::AudioBuffer<float>& b, int numCh, int n);

    // Analysis (message thread)
    juce::dsp::FFT fft { fftOrder };
    std::vector<float> window, histIn, histOut, pendingIn, pendingOut, fftWork, readTmp;
    std::vector<float> displayIn, displayOut, displayTmp, targetCurve;
    bool analyzeFrame (const std::vector<float>& hist, std::vector<double>& powerOut, float& rmsDb);
    void consumeFifo (juce::AbstractFifo& fifo, std::vector<float>& buf, std::vector<float>& hist, std::vector<float>& pending, bool isInput);

    // Learning
    bool learning = false;
    float learnProgress = 0.0f;
    int learnProfile = 0;
    int learnedProfile = -1;
    double learnStartMs = 0;
    std::vector<std::vector<float>> learnFrames; // power per bin
    std::vector<float> learnFrameDb;
    std::vector<float> referenceGrid; // dB on the 1/12-octave analysis grid
    juce::String referenceName;
    juce::String explanation { "Choose the source type, press LEARN and play your part." };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ZettaSmartEQAudioProcessor)
};
