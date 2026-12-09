#include <cstdlib>
// Runs the real plugin processor offline: feeds coloured noise, presses Learn,
// prints the resulting EQ and saves a screenshot of the editor.
#include "PluginProcessor.h"
#include "Biquad.h"
#include <random>

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const int typeIndex = argc > 1 ? juce::String (argv[1]).getIntValue() : 9; // Pad
    const float bumpHz = argc > 2 ? juce::String (argv[2]).getFloatValue() : 300.0f;
    const float bumpDb = argc > 3 ? juce::String (argv[3]).getFloatValue() : 8.0f;

    if (auto* ls = std::getenv ("ZETTA_LEARN_SECONDS")) ZettaSmartEQAudioProcessor::learnSecondsNeeded = (float) std::atof (ls);
    ZettaSmartEQAudioProcessor proc;
    const double sr = 48000; const int bs = 512;
    proc.setPlayConfigDetails (2, 2, sr, bs);
    proc.prepareToPlay (sr, bs);
    if (auto* p = proc.apvts.getParameter ("type")) p->setValueNotifyingHost (p->convertTo0to1 ((float) typeIndex));

    std::mt19937 rng (1); std::normal_distribution<float> nd (0.0f, 0.1f);
    float b0 = 0, b1 = 0, b2 = 0; // Paul Kellet pink-noise approximation (economy)
    zetta::Biquad bump; bump.c = zetta::BiquadCoeffs::peak (sr, bumpHz, 1.4, bumpDb);
    zetta::Biquad hp;   hp.c = zetta::BiquadCoeffs::highPass (sr, 40.0);

    juce::AudioBuffer<float> buf (2, bs); juce::MidiBuffer midi;

    // Optional: real audio file as source (argv[2] = path to .wav)
    juce::AudioBuffer<float> file; int filePos = 0;
    if (argc > 2 && juce::String (argv[2]).endsWithIgnoreCase (".wav"))
    {
        juce::AudioFormatManager fm; fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (juce::File (juce::String (argv[2]))));
        if (r == nullptr) { std::cout << "Cannot read file\n"; return 1; }
        file.setSize (2, (int) r->lengthInSamples);
        r->read (&file, 0, (int) r->lengthInSamples, 0, true, true);
    }
    auto render = [&] (int blocks)
    {
        for (int k = 0; k < blocks; ++k)
        {
            if (file.getNumSamples() > 0)
            {
                for (int i = 0; i < bs; ++i)
                {
                    buf.setSample (0, i, file.getSample (0, filePos));
                    buf.setSample (1, i, file.getSample (file.getNumChannels() > 1 ? 1 : 0, filePos));
                    filePos = (filePos + 1) % file.getNumSamples();
                }
            }
            else for (int i = 0; i < bs; ++i)
            {
                const float w = nd (rng);
                b0 = 0.99765f * b0 + w * 0.0990460f; b1 = 0.96300f * b1 + w * 0.2965164f; b2 = 0.57000f * b2 + w * 1.0526913f;
                float s = (b0 + b1 + b2 + w * 0.1848f) * 0.25f;
                s = bump.process (hp.process (s));
                buf.setSample (0, i, s); buf.setSample (1, i, s);
            }
            proc.processBlock (buf, midi);
            if (k % 3 == 0) proc.pumpAnalysis();
        }
    };

    if (argc > 3 && juce::String (argv[3]).endsWithIgnoreCase (".wav"))
    {
        juce::String err;
        if (! proc.loadReference (juce::File (juce::String (argv[3])), err)) { std::cout << err << "\n"; return 1; }
        std::cout << proc.getExplanation() << "\n";
        if (auto* p = proc.apvts.getParameter ("type")) p->setValueNotifyingHost (p->convertTo0to1 ((float) zetta::getReferenceProfileIndex()));
    }
    proc.toggleLearning();
    int guard = 0;
    while (proc.isLearning() && guard++ < 2000) render (3);
    render (60);

    if (std::getenv ("ZETTA_RESP") != nullptr)
    {
        if (auto* a = proc.apvts.getParameter ("amount")) a->setValueNotifyingHost (1.0f); // full strength for comparison   // machine-readable EQ response on the 1/12-octave grid
        for (auto f : zetta::gridFreqs()) std::cout << "RESP " << f << " " << proc.getResponseDb (f) << "\n";
        return 0;
    }
    std::cout << proc.getExplanation() << "\n\nParams:\n";
    for (auto* p : proc.getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
            std::cout << "  " << rp->getName (40) << " = " << rp->getCurrentValueAsText() << "\n";

    // state round-trip
    juce::MemoryBlock mb; proc.getStateInformation (mb);
    ZettaSmartEQAudioProcessor proc2; proc2.setStateInformation (mb.getData(), (int) mb.getSize());
    std::cout << "State round-trip explanation equal: " << (proc2.getExplanation() == proc.getExplanation()) << "\n";

    std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
    ed->setSize (940, 620);
    render (20);
    auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
    juce::File out (juce::File::getCurrentWorkingDirectory().getChildFile ("editor.png"));
    out.deleteFile();
    juce::FileOutputStream os (out);
    juce::PNGImageFormat().writeImageToStream (img, os);
    std::cout << "Saved " << out.getFullPathName() << "\n";
    return 0;
}
