#include "PluginEditor.h"

namespace {
const juce::Colour kBg   (0xff2b2118);  // mörkt tweed/valnöt
const juce::Colour kPanel(0xff3a2c20);
const juce::Colour kCream(0xffefe3c8);
const juce::Colour kAmber(0xffe0a040);
}

void KnobLook::drawRotarySlider(juce::Graphics& g, int x, int y, int w, int h, float pos,
                                float start, float end, juce::Slider&) {
    auto r = juce::Rectangle<float>((float) x, (float) y, (float) w, (float) h).reduced(6.0f);
    const float size = juce::jmin(r.getWidth(), r.getHeight());
    auto c = r.withSizeKeepingCentre(size, size);
    const float ang = start + pos * (end - start);

    juce::Path arcBg, arcV;
    arcBg.addCentredArc(c.getCentreX(), c.getCentreY(), size * 0.5f, size * 0.5f, 0, start, end, true);
    arcV.addCentredArc(c.getCentreX(), c.getCentreY(), size * 0.5f, size * 0.5f, 0, start, ang, true);
    g.setColour(juce::Colours::black.withAlpha(0.4f)); g.strokePath(arcBg, juce::PathStrokeType(3.0f));
    g.setColour(kAmber); g.strokePath(arcV, juce::PathStrokeType(3.0f));

    auto body = c.reduced(size * 0.14f);
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff1c1c1c), body.getCentreX(), body.getY(),
                                           juce::Colour(0xff050505), body.getCentreX(), body.getBottom(), false));
    g.fillEllipse(body);
    g.setColour(kCream.withAlpha(0.25f)); g.drawEllipse(body, 1.0f);

    juce::Path ptr; const float pr = body.getWidth() * 0.5f;
    ptr.addRoundedRectangle(-1.5f, -pr + 3.0f, 3.0f, pr * 0.5f, 1.5f);
    g.setColour(kCream);
    g.fillPath(ptr, juce::AffineTransform::rotation(ang).translated(body.getCentreX(), body.getCentreY()));
}

EyesightAudioProcessorEditor::EyesightAudioProcessorEditor(EyesightAudioProcessor& p)
    : AudioProcessorEditor(&p), proc(p) {
    setLookAndFeel(&look);

    struct Def { const char* id; const char* name; };
    const Def defs[] = { { "guitarTone", "GITARR-TON" }, { "comp1", "KOMP 1 FET" }, { "fuzz", "FUZZ" },
                         { "comp2", "KOMP 2 OPTO" },   { "drive", "AMP-DRIVE" },  { "ampBlend", "DI / AMP" }, { "sag", "SAG" },
                         { "bass", "BAS" },            { "mid", "MELLAN" },        { "treble", "DISKANT" },
                         { "slap", "SLAPBACK" },       { "room", "PLATTA" },       { "output", "UT (dB)" } };
    for (auto& d : defs) {
        auto k = std::make_unique<Knob>();
        k->slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        k->slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 64, 18);
        k->slider.setColour(juce::Slider::textBoxTextColourId, kCream);
        k->slider.setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        k->label.setText(d.name, juce::dontSendNotification);
        k->label.setJustificationType(juce::Justification::centred);
        k->label.setColour(juce::Label::textColourId, kCream);
        k->label.setFont(juce::FontOptions(12.0f, juce::Font::bold));
        addAndMakeVisible(k->slider); addAndMakeVisible(k->label);
        k->att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(proc.apvts, d.id, k->slider);
        knobs.push_back(std::move(k));
    }

    pickupBox.addItemList({ "Hals", "Hals+Mitt", "Mitt", "Mitt+Stall", "Stall" }, 1);
    pickupAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(proc.apvts, "pickup", pickupBox);
    pickupLabel.setText("PICKUP", juce::dontSendNotification);
    presetLabel.setText("PRESET", juce::dontSendNotification);
    for (auto* l : { &pickupLabel, &presetLabel }) {
        l->setColour(juce::Label::textColourId, kCream);
        l->setFont(juce::FontOptions(12.0f, juce::Font::bold));
        addAndMakeVisible(*l);
    }
    for (int i = 0; i < proc.getNumPrograms(); ++i) presetBox.addItem(proc.getProgramName(i), i + 1);
    presetBox.setSelectedId(proc.getCurrentProgram() + 1, juce::dontSendNotification);
    presetBox.onChange = [this] { proc.setCurrentProgram(presetBox.getSelectedId() - 1); };
    addAndMakeVisible(pickupBox); addAndMakeVisible(presetBox);

    setSize(720, 430);
}

EyesightAudioProcessorEditor::~EyesightAudioProcessorEditor() { setLookAndFeel(nullptr); }

void EyesightAudioProcessorEditor::paint(juce::Graphics& g) {
    g.fillAll(kBg);
    auto b = getLocalBounds().reduced(10);
    g.setColour(kPanel); g.fillRoundedRectangle(b.toFloat(), 8.0f);
    g.setColour(kAmber.withAlpha(0.5f)); g.drawRoundedRectangle(b.toFloat(), 8.0f, 1.5f);

    g.setColour(kCream);
    g.setFont(juce::FontOptions(24.0f, juce::Font::bold));
    g.drawText("EYESIGHT LEAD  '75", 26, 18, 400, 30, juce::Justification::centredLeft);
    g.setColour(kCream.withAlpha(0.6f));
    g.setFont(juce::FontOptions(12.0f));
    g.drawText("Strat  >  FET-komp  >  fuzz/DI  >  Opto-komp  >  bords-EQ  >  slap  >  platta",
               26, 46, 520, 18, juce::Justification::centredLeft);
}

void EyesightAudioProcessorEditor::resized() {
    presetLabel.setBounds(26, 74, 60, 22);
    presetBox.setBounds(86, 74, 300, 24);
    pickupLabel.setBounds(410, 74, 60, 22);
    pickupBox.setBounds(470, 74, 140, 24);

    const int cols = 7, top = 112, cellW = 96, cellH = 150, left = 24;
    for (size_t i = 0; i < knobs.size(); ++i) {
        const int c = (int) i % cols, r = (int) i / cols;
        auto cell = juce::Rectangle<int>(left + c * cellW, top + r * cellH, cellW, cellH);
        knobs[i]->label.setBounds(cell.removeFromTop(18));
        knobs[i]->slider.setBounds(cell.reduced(6, 2));
    }
}
