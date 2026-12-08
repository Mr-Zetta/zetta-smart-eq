#include "PluginEditor.h"

using namespace zetta;
using namespace ZettaColours;

static juce::String bandParam (int i, const char* what) { return "b" + juce::String (i + 1) + what; }

static juce::String fmtHz (float f)
{
    return f >= 1000.0f ? juce::String (f / 1000.0f, 2) + " kHz" : juce::String (juce::roundToInt (f)) + " Hz";
}

// ======================================================================= SpectrumView

static constexpr float kEqRange = 18.0f;
static constexpr float kSpecMin = -96.0f;

float SpectrumView::xForFreq (float f) const  { return (float) getWidth() * std::log (f / 20.0f) / std::log (1000.0f); }
float SpectrumView::freqForX (float x) const  { return 20.0f * std::pow (1000.0f, juce::jlimit (0.0f, 1.0f, x / (float) getWidth())); }
float SpectrumView::yForEqDb (float db) const { const float h = (float) getHeight(); return h * 0.5f - db / kEqRange * (h * 0.5f - 12.0f); }
float SpectrumView::eqDbForY (float y) const  { const float h = (float) getHeight(); return (h * 0.5f - y) / (h * 0.5f - 12.0f) * kEqRange; }
float SpectrumView::yForSpecDb (float db) const
{
    return juce::jmap (juce::jlimit (kSpecMin, 0.0f, db), kSpecMin, 0.0f, (float) getHeight(), 0.0f);
}

float SpectrumView::param (const juce::String& id) const { return proc.apvts.getRawParameterValue (id)->load(); }

void SpectrumView::setParam (const juce::String& id, float v)
{
    if (auto* p = proc.apvts.getParameter (id))
        p->setValueNotifyingHost (p->convertTo0to1 (v));
}

void SpectrumView::gesture (int node, bool begin)
{
    juce::StringArray ids;
    if (node < kNumBands) ids = { bandParam (node, "Freq"), bandParam (node, "Gain"), bandParam (node, "On") };
    else if (node == kHpfNode) ids = { "hpfFreq" };
    else ids = { "lpfFreq" };
    for (auto& id : ids)
        if (auto* p = proc.apvts.getParameter (id))
            begin ? p->beginChangeGesture() : p->endChangeGesture();
}

bool SpectrumView::nodeOn (int node) const
{
    if (node < kNumBands) return param (bandParam (node, "On")) > 0.5f;
    return param (node == kHpfNode ? "hpfOn" : "lpfOn") > 0.5f;
}

juce::Point<float> SpectrumView::nodePos (int node) const
{
    if (node < kNumBands)
    {
        const float amount = param ("amount") * 0.01f;
        const float g = nodeOn (node) ? param (bandParam (node, "Gain")) * amount : 0.0f;
        return { xForFreq (param (bandParam (node, "Freq"))), yForEqDb (g) };
    }
    const float f = param (node == kHpfNode ? "hpfFreq" : "lpfFreq");
    return { xForFreq (f), yForEqDb (0.0f) };
}

int SpectrumView::hitTestNode (juce::Point<float> p) const
{
    int best = -1; float bestD = 12.0f;
    for (int n = 0; n < kNumBands + 2; ++n)
    {
        const float d = nodePos (n).getDistanceFrom (p);
        if (d < bestD) { bestD = d; best = n; }
    }
    return best;
}

juce::String SpectrumView::nodeLabel (int n) const
{
    if (n == kHpfNode) return "High-pass " + fmtHz (param ("hpfFreq")) + (nodeOn (n) ? "" : "  (off - double-click to enable)");
    if (n == kLpfNode) return "Low-pass " + fmtHz (param ("lpfFreq")) + (nodeOn (n) ? "" : "  (off - double-click to enable)");
    juce::String s = "Band " + juce::String (n + 1) + ": " + fmtHz (param (bandParam (n, "Freq")))
                   + "  " + juce::String (param (bandParam (n, "Gain")), 1) + " dB  Q " + juce::String (param (bandParam (n, "Q")), 2);
    if (! nodeOn (n)) s << "  (off)";
    return s;
}

void SpectrumView::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    g.setColour (panel);
    g.fillRoundedRectangle (b, 8.0f);

    // grid
    g.setFont (11.0f);
    for (float f : { 30.f, 50.f, 100.f, 200.f, 500.f, 1000.f, 2000.f, 5000.f, 10000.f, 20000.f })
    {
        const float x = xForFreq (f);
        g.setColour (grid);
        g.drawVerticalLine ((int) x, 0.0f, b.getHeight());
        g.setColour (dim);
        g.drawText (f >= 1000 ? juce::String ((int) (f / 1000)) + "k" : juce::String ((int) f), (int) x + 3, getHeight() - 16, 40, 14, juce::Justification::left);
    }
    for (float db : { -12.f, -6.f, 0.f, 6.f, 12.f })
    {
        const float y = yForEqDb (db);
        g.setColour (juce::exactlyEqual (db, 0.0f) ? grid.brighter (0.4f) : grid);
        g.drawHorizontalLine ((int) y, 0.0f, b.getWidth());
        g.setColour (dim);
        g.drawText ((db > 0 ? "+" : "") + juce::String ((int) db), getWidth() - 34, (int) y - 14, 30, 12, juce::Justification::right);
    }

    const auto& freqs = gridFreqs();
    auto specPath = [&] (const std::vector<float>& d, bool closed)
    {
        juce::Path p;
        for (size_t i = 0; i < freqs.size() && i < d.size(); ++i)
        {
            const float x = xForFreq (freqs[i]), y = yForSpecDb (d[i]);
            if (i == 0) { if (closed) { p.startNewSubPath (x, b.getHeight()); p.lineTo (x, y); } else p.startNewSubPath (x, y); }
            else p.lineTo (x, y);
        }
        if (closed) { p.lineTo (b.getWidth(), b.getHeight()); p.closeSubPath(); }
        return p;
    };

    // input spectrum (filled), output spectrum (line)
    g.setColour (dim.withAlpha (0.25f));
    g.fillPath (specPath (proc.getDisplayIn(), true));
    g.setColour (cyan.withAlpha (0.7f));
    g.strokePath (specPath (proc.getDisplayOut(), false), juce::PathStrokeType (1.3f));

    // target curve from the last Learn (only when the same type is selected)
    const auto& target = proc.getTargetCurve();
    const int type = (int) param ("type");
    if (! target.empty() && proc.getLearnedProfile() == type)
    {
        juce::Path t = specPath (target, false);
        juce::Path dashed;
        const float dashes[] = { 5.0f, 4.0f };
        juce::PathStrokeType (1.2f).createDashedStroke (dashed, t, dashes, 2);
        g.setColour (gold.withAlpha (0.8f));
        g.fillPath (dashed);
    }

    // EQ curve
    juce::Path eq;
    const int w = getWidth();
    for (int x = 0; x <= w; x += 2)
    {
        const float y = yForEqDb (juce::jlimit (-kEqRange - 6, kEqRange + 6, proc.getResponseDb (freqForX ((float) x))));
        if (x == 0) eq.startNewSubPath ((float) x, y); else eq.lineTo ((float) x, y);
    }
    juce::Path fill (eq);
    fill.lineTo ((float) w, yForEqDb (0)); fill.lineTo (0, yForEqDb (0)); fill.closeSubPath();
    g.setColour (magenta.withAlpha (0.15f));
    g.fillPath (fill);
    g.setColour (magenta);
    g.strokePath (eq, juce::PathStrokeType (2.2f));

    // nodes
    for (int n = 0; n < kNumBands + 2; ++n)
    {
        const auto p = nodePos (n);
        const bool on = nodeOn (n);
        const float r = (n == hover || n == dragging) ? 9.0f : 7.0f;
        const juce::Colour c = n < kNumBands ? magenta : cyan;
        if (on) { g.setColour (c); g.fillEllipse (p.x - r, p.y - r, 2 * r, 2 * r); g.setColour (bg); }
        else    { g.setColour (c.withAlpha (0.5f)); g.drawEllipse (p.x - r, p.y - r, 2 * r, 2 * r, 1.5f); }
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        g.drawText (n < kNumBands ? juce::String (n + 1) : (n == kHpfNode ? "H" : "L"),
                    juce::Rectangle<float> (p.x - r, p.y - r, 2 * r, 2 * r), juce::Justification::centred);
    }

    // hover info
    const int info = dragging >= 0 ? dragging : hover;
    if (info >= 0)
    {
        g.setColour (text);
        g.setFont (13.0f);
        g.drawText (nodeLabel (info), 10, 8, getWidth() - 20, 18, juce::Justification::left);
    }

    // learning overlay
    if (proc.isLearning())
    {
        g.setColour (gold);
        g.setFont (juce::FontOptions (15.0f, juce::Font::bold));
        g.drawText ("LISTENING... " + juce::String (juce::roundToInt (proc.getLearnProgress() * 100)) + "%",
                    getLocalBounds().removeFromTop (60), juce::Justification::centred);
        g.fillRect (0.0f, b.getHeight() - 3.0f, b.getWidth() * proc.getLearnProgress(), 3.0f);
    }
}

void SpectrumView::mouseMove (const juce::MouseEvent& e) { hover = hitTestNode (e.position); }
void SpectrumView::mouseExit (const juce::MouseEvent&) { hover = -1; }

void SpectrumView::mouseDown (const juce::MouseEvent& e)
{
    dragging = hitTestNode (e.position);
    if (dragging >= 0) gesture (dragging, true);
}

void SpectrumView::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging < 0) return;
    const float f = juce::jlimit (20.0f, 20000.0f, freqForX (e.position.x));

    if (dragging == kHpfNode) { setParam ("hpfFreq", juce::jlimit (20.0f, 1000.0f, f)); return; }
    if (dragging == kLpfNode) { setParam ("lpfFreq", juce::jlimit (1000.0f, 20000.0f, f)); return; }

    float amount = param ("amount") * 0.01f;
    if (amount < 0.05f) { if (auto* p = proc.apvts.getParameter ("amount")) p->setValueNotifyingHost (1.0f); amount = 1.0f; }
    const float g = juce::jlimit (-kEqRange, kEqRange, eqDbForY (e.position.y) / amount);
    setParam (bandParam (dragging, "Freq"), f);
    setParam (bandParam (dragging, "Gain"), g);
    if (! nodeOn (dragging)) setParam (bandParam (dragging, "On"), 1.0f);
}

void SpectrumView::mouseUp (const juce::MouseEvent&)
{
    if (dragging >= 0) gesture (dragging, false);
    dragging = -1;
}

void SpectrumView::mouseDoubleClick (const juce::MouseEvent& e)
{
    const int n = hitTestNode (e.position);
    if (n >= 0)
    {
        const juce::String id = n < kNumBands ? bandParam (n, "On") : (n == kHpfNode ? "hpfOn" : "lpfOn");
        if (auto* p = proc.apvts.getParameter (id))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (nodeOn (n) ? 0.0f : 1.0f);
            p->endChangeGesture();
        }
        return;
    }
    // double-click on empty space: switch on the first free band right there
    for (int i = 0; i < kNumBands; ++i)
        if (! nodeOn (i))
        {
            gesture (i, true);
            setParam (bandParam (i, "On"), 1.0f);
            setParam (bandParam (i, "Freq"), freqForX (e.position.x));
            const float amount = juce::jmax (0.05f, param ("amount") * 0.01f);
            setParam (bandParam (i, "Gain"), juce::jlimit (-kEqRange, kEqRange, eqDbForY (e.position.y) / amount));
            gesture (i, false);
            return;
        }
}

void SpectrumView::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const int n = hitTestNode (e.position);
    if (n < 0 || n >= kNumBands) return;
    const juce::String id = bandParam (n, "Q");
    if (auto* p = proc.apvts.getParameter (id))
    {
        const float q = juce::jlimit (0.3f, 8.0f, param (id) * std::pow (1.25f, w.deltaY * 4.0f));
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (q));
        p->endChangeGesture();
    }
}

// ======================================================================= Editor

ZettaSmartEQAudioProcessorEditor::ZettaSmartEQAudioProcessorEditor (ZettaSmartEQAudioProcessor& p)
    : AudioProcessorEditor (&p), proc (p), spectrum (p)
{
    lnf.setColour (juce::ComboBox::backgroundColourId, panel);
    lnf.setColour (juce::ComboBox::outlineColourId, grid);
    lnf.setColour (juce::ComboBox::textColourId, text);
    lnf.setColour (juce::ComboBox::arrowColourId, magenta);
    lnf.setColour (juce::PopupMenu::backgroundColourId, panel);
    lnf.setColour (juce::PopupMenu::textColourId, text);
    lnf.setColour (juce::PopupMenu::highlightedBackgroundColourId, magenta.withAlpha (0.6f));
    lnf.setColour (juce::PopupMenu::headerTextColourId, gold);
    lnf.setColour (juce::Slider::rotarySliderFillColourId, magenta);
    lnf.setColour (juce::Slider::rotarySliderOutlineColourId, grid);
    lnf.setColour (juce::Slider::thumbColourId, text);
    lnf.setColour (juce::Slider::textBoxTextColourId, text);
    lnf.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    lnf.setColour (juce::TextEditor::backgroundColourId, panel);
    lnf.setColour (juce::TextEditor::textColourId, text);
    lnf.setColour (juce::TextEditor::outlineColourId, grid);
    lnf.setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    lnf.setColour (juce::Label::textColourId, dim);
    setLookAndFeel (&lnf);

    // Source type menu: instruments and groups in two sections.
    const auto& profiles = getProfiles();
    typeBox.addSectionHeading ("INSTRUMENTS");
    for (size_t i = 0; i < profiles.size(); ++i)
    {
        if (profiles[i].isGroup && (i == 0 || ! profiles[i - 1].isGroup))
            typeBox.addSectionHeading ("GROUPS / BUSES");
        typeBox.addItem (profiles[i].name, (int) i + 1);
    }
    addAndMakeVisible (typeBox);
    typeAttach = std::make_unique<ComboAttachment> (proc.apvts, "type", typeBox);

    learnButton.setColour (juce::TextButton::buttonColourId, magenta);
    learnButton.setColour (juce::TextButton::textColourOffId, juce::Colours::white);
    learnButton.onClick = [this] { proc.toggleLearning(); };
    learnButton.setTooltip ("Press, then play your part in Cubase. The plugin listens for 8 seconds and builds the EQ.");
    addAndMakeVisible (learnButton);

    for (auto* s : { &amountSlider, &outputSlider })
    {
        s->setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        s->setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 18);
        addAndMakeVisible (*s);
    }
    amountAttach = std::make_unique<SliderAttachment> (proc.apvts, "amount", amountSlider);
    outputAttach = std::make_unique<SliderAttachment> (proc.apvts, "output", outputSlider);

    typeLabel.setText ("SOURCE", juce::dontSendNotification);
    amountLabel.setText ("AMOUNT", juce::dontSendNotification);
    outputLabel.setText ("OUTPUT", juce::dontSendNotification);
    for (auto* l : { &typeLabel, &amountLabel, &outputLabel })
    {
        l->setFont (juce::FontOptions (11.0f, juce::Font::bold));
        l->setJustificationType (juce::Justification::centred);
        addAndMakeVisible (*l);
    }

    explanationBox.setMultiLine (true);
    explanationBox.setReadOnly (true);
    explanationBox.setCaretVisible (false);
    explanationBox.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 13.0f, juce::Font::plain));
    addAndMakeVisible (explanationBox);
    lastExplanation = proc.getExplanation();
    explanationBox.setText (lastExplanation, false);

    addAndMakeVisible (spectrum);

    setResizable (true, true);
    setResizeLimits (760, 500, 1600, 1000);
    setSize (940, 620);
    startTimerHz (30);
}

ZettaSmartEQAudioProcessorEditor::~ZettaSmartEQAudioProcessorEditor()
{
    setLookAndFeel (nullptr);
}

void ZettaSmartEQAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (bg);
    auto top = getLocalBounds().removeFromTop (104).reduced (16, 0);
    g.setFont (juce::FontOptions (26.0f, juce::Font::bold));
    g.setColour (magenta);
    g.drawText ("ZETTA", top.removeFromLeft (92), juce::Justification::centredLeft);
    g.setColour (text);
    g.drawText ("SMART EQ", top.removeFromLeft (140), juce::Justification::centredLeft);

    g.setColour (dim);
    g.setFont (12.0f);
    g.drawText ("Drag points: freq/gain   Wheel: Q   Double-click: on/off or add band   "
                "Grey = input  Cyan = output  Gold dashed = target",
                getLocalBounds().removeFromBottom (24).reduced (16, 0), juce::Justification::centredLeft);
}

void ZettaSmartEQAudioProcessorEditor::resized()
{
    auto area = getLocalBounds();
    auto top = area.removeFromTop (104).reduced (16, 8);
    top.removeFromLeft (240);

    auto outCol = top.removeFromRight (80);
    outputLabel.setBounds (outCol.removeFromTop (14));
    outputSlider.setBounds (outCol);
    top.removeFromRight (8);
    auto amtCol = top.removeFromRight (80);
    amountLabel.setBounds (amtCol.removeFromTop (14));
    amountSlider.setBounds (amtCol);
    top.removeFromRight (16);

    auto typeCol = top.removeFromLeft (230);
    typeLabel.setBounds (typeCol.removeFromTop (14));
    typeBox.setBounds (typeCol.withSizeKeepingCentre (230, 34));
    top.removeFromLeft (12);
    learnButton.setBounds (top.removeFromLeft (150).withTrimmedTop (14).withSizeKeepingCentre (150, 40));

    area.removeFromBottom (24);
    auto bottom = area.removeFromBottom (150).reduced (16, 6);
    explanationBox.setBounds (bottom);
    spectrum.setBounds (area.reduced (16, 4));
}

void ZettaSmartEQAudioProcessorEditor::timerCallback()
{
    spectrum.repaint();

    if (proc.isLearning())
    {
        learnButton.setButtonText ("STOP (" + juce::String (juce::roundToInt (proc.getLearnProgress() * 100)) + "%)");
        learnButton.setColour (juce::TextButton::buttonColourId, gold.darker (0.3f));
    }
    else
    {
        learnButton.setButtonText ("LEARN");
        learnButton.setColour (juce::TextButton::buttonColourId, magenta);
    }

    if (proc.getExplanation() != lastExplanation)
    {
        lastExplanation = proc.getExplanation();
        explanationBox.setText (lastExplanation, false);
    }
}
