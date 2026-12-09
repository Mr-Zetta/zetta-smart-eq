#pragma once
#include "PluginProcessor.h"

namespace ZettaColours
{
    const juce::Colour bg       { 0xff0d0b14 };
    const juce::Colour panel    { 0xff16131f };
    const juce::Colour grid     { 0xff2a2536 };
    const juce::Colour text     { 0xffe8e4f0 };
    const juce::Colour dim      { 0xff8a8399 };
    const juce::Colour magenta  { 0xffff2d95 };
    const juce::Colour cyan     { 0xff21e6ff };
    const juce::Colour gold     { 0xffffc940 };
}

class SpectrumView : public juce::Component
{
public:
    explicit SpectrumView (ZettaSmartEQAudioProcessor& p) : proc (p) {}

    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    ZettaSmartEQAudioProcessor& proc;
    int hover = -1, dragging = -1;

    // node index: 0..5 = bands, 6 = HPF, 7 = LPF
    static constexpr int kHpfNode = zetta::kNumBands, kLpfNode = zetta::kNumBands + 1;

    float xForFreq (float f) const;
    float freqForX (float x) const;
    float yForEqDb (float db) const;
    float eqDbForY (float y) const;
    float yForSpecDb (float db) const;

    float param (const juce::String& id) const;
    void setParam (const juce::String& id, float v);
    void gesture (int node, bool begin);
    juce::Point<float> nodePos (int node) const;
    bool nodeOn (int node) const;
    int hitTestNode (juce::Point<float> p) const;
    juce::String nodeLabel (int node) const;
};

class ZettaSmartEQAudioProcessorEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit ZettaSmartEQAudioProcessorEditor (ZettaSmartEQAudioProcessor&);
    ~ZettaSmartEQAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    ZettaSmartEQAudioProcessor& proc;
    juce::LookAndFeel_V4 lnf;

    juce::ComboBox typeBox;
    juce::TextButton learnButton { "LEARN" };
    juce::TextButton smartButton { "SMART" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> smartAttach;
    juce::Slider amountSlider, outputSlider;
    juce::Label amountLabel, outputLabel, typeLabel;
    juce::TextEditor explanationBox;
    SpectrumView spectrum;

    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ComboAttachment = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    std::unique_ptr<juce::ParameterAttachment> typeAttach;
    std::unique_ptr<juce::FileChooser> fileChooser;
    void buildTypeMenu();
    void chooseReference();
    static constexpr int kLoadReferenceId = 10000;
    std::unique_ptr<SliderAttachment> amountAttach, outputAttach;

    juce::String lastExplanation;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ZettaSmartEQAudioProcessorEditor)
};
