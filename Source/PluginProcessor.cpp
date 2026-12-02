#include "PluginProcessor.h"
#include "PluginEditor.h"

// Ordning: pickup, guitarTone, fuzz, drive, ampBlend, comp1, comp2, bass, mid, treble, sag, slap, room, output
static const Preset kPresets[] = {
    // pickup, gTone, fuzz, drive, amp, comp1, comp2, bass, mid, treble, sag, slap, room, out
    { "Eyesight to the Blind - Lead (matchad)", { 3, 8.0f, 8.0f, 3.0f, 0.0f, 6.0f, 5.0f, 3.5f, 7.0f, 5.5f, 4.0f, 1.5f, 3.0f, 0.0f } },
    { "Eyesight - mer fuzz",                    { 3, 8.0f, 9.5f, 3.0f, 0.0f, 6.0f, 5.0f, 3.5f, 7.0f, 5.5f, 4.0f, 1.5f, 3.0f, -1.0f } },
    { "Eyesight - mer kompression",             { 3, 8.0f, 7.0f, 3.0f, 0.0f, 9.0f, 8.0f, 3.5f, 7.0f, 5.5f, 4.0f, 1.5f, 3.0f, -1.0f } },
    { "Eyesight - varmare (hals)",              { 1, 6.5f, 8.0f, 3.0f, 0.0f, 6.0f, 5.0f, 4.5f, 6.5f, 5.0f, 4.0f, 1.5f, 3.0f, 0.0f } },
    { "Eyesight - stall, mer sting",            { 4, 8.5f, 8.0f, 3.0f, 0.0f, 6.0f, 5.0f, 3.0f, 7.0f, 6.0f, 4.0f, 1.5f, 3.0f, -1.0f } },
};
static constexpr int kNumPresets = (int) (sizeof(kPresets) / sizeof(kPresets[0]));

const juce::StringArray& EyesightAudioProcessor::paramIDs() {
    static const juce::StringArray ids { "pickup", "guitarTone", "fuzz", "drive", "ampBlend", "comp1", "comp2",
                                         "bass", "mid", "treble", "sag", "slap", "room", "output" };
    return ids;
}

juce::AudioProcessorValueTreeState::ParameterLayout EyesightAudioProcessor::createLayout() {
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    const auto& d = kPresets[0].v;
    auto knob = [&](const char* id, const char* name, int idx) {
        l.add(std::make_unique<AudioParameterFloat>(ParameterID { id, 1 }, name,
              NormalisableRange<float>(0.0f, 10.0f, 0.01f), d[idx]));
    };
    l.add(std::make_unique<AudioParameterChoice>(ParameterID { "pickup", 1 }, "Pickup",
          StringArray { "Hals", "Hals+Mitt", "Mitt", "Mitt+Stall", "Stall" }, (int) d[0]));
    knob("guitarTone", "Gitarr-ton", 1);
    knob("fuzz",       "Fuzz",       2);
    knob("drive",      "Amp-drive",  3);
    knob("ampBlend",   "DI/Amp",     4);
    knob("comp1",      "Komp 1 FET", 5);
    knob("comp2",      "Komp 2 Opto",6);
    knob("bass",       "Bas",        7);
    knob("mid",        "Mellan",     8);
    knob("treble",     "Diskant",    9);
    knob("sag",        "Sag",        10);
    knob("slap",       "Slapback",   11);
    knob("room",       "Plattreverb",12);
    l.add(std::make_unique<AudioParameterFloat>(ParameterID { "output", 1 }, "Utniva",
          NormalisableRange<float>(-24.0f, 12.0f, 0.1f), d[13]));
    return l;
}

EyesightAudioProcessor::EyesightAudioProcessor()
    : AudioProcessor(BusesProperties()
                        .withInput("Input", juce::AudioChannelSet::stereo(), true)
                        .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "PARAMS", createLayout()) {}

bool EyesightAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    const auto out = layouts.getMainOutputChannelSet();
    const auto in  = layouts.getMainInputChannelSet();
    if (out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono()) return false;
    return in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo();
}

void EyesightAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock) {
    engine.prepare(sampleRate, samplesPerBlock);
    mono.assign((size_t) juce::jmax(1, samplesPerBlock), 0.0f);
}

void EyesightAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int inCh = getTotalNumInputChannels(), outCh = getTotalNumOutputChannels();
    if (n == 0) return;
    if ((int) mono.size() < n) mono.resize((size_t) n);

    auto get = [&](const char* id) { return apvts.getRawParameterValue(id)->load(); };
    ctone::Params p;
    p.pickup = (int) get("pickup"); p.guitarTone = get("guitarTone"); p.fuzz = get("fuzz"); p.drive = get("drive");
    p.ampBlend = get("ampBlend"); p.comp1 = get("comp1"); p.comp2 = get("comp2");
    p.bass = get("bass"); p.mid = get("mid"); p.treble = get("treble"); p.sag = get("sag");
    p.slap = get("slap"); p.room = get("room"); p.output = get("output");
    engine.setParams(p);

    // Gitarr in = mono. Om ingången är stereo tar vi den kanal som har signal (summa, inte medel,
    // så att en gitarr på bara vänster kanal inte tappar 6 dB).
    std::fill(mono.begin(), mono.begin() + n, 0.0f);
    for (int c = 0; c < juce::jmin(inCh, 2); ++c) {
        const float* src = buffer.getReadPointer(c);
        for (int i = 0; i < n; ++i) mono[(size_t) i] += src[i];
    }
    if (inCh >= 2) {
        // om båda kanalerna är (nästan) identiska -> medelvärde
        const float* a = buffer.getReadPointer(0); const float* b = buffer.getReadPointer(1);
        float diff = 0, sum = 0;
        for (int i = 0; i < n; ++i) { diff += std::abs(a[i] - b[i]); sum += std::abs(a[i]) + std::abs(b[i]); }
        if (sum > 0 && diff < 0.01f * sum) for (int i = 0; i < n; ++i) mono[(size_t) i] *= 0.5f;
    }

    float* L = buffer.getWritePointer(0);
    float* R = outCh > 1 ? buffer.getWritePointer(1) : L;
    engine.process(mono.data(), L, R, n);   // mono ut: L == R, skrivs bara över två gånger
    for (int c = 2; c < outCh; ++c) buffer.clear(c, 0, n);
}

int EyesightAudioProcessor::getNumPrograms() { return kNumPresets; }

const juce::String EyesightAudioProcessor::getProgramName(int index) {
    return juce::isPositiveAndBelow(index, kNumPresets) ? juce::String::fromUTF8(kPresets[index].name) : juce::String();
}

void EyesightAudioProcessor::setCurrentProgram(int index) {
    if (! juce::isPositiveAndBelow(index, kNumPresets)) return;
    currentProgram = index;
    const auto& ids = paramIDs();
    for (int i = 0; i < ids.size(); ++i)
        if (auto* prm = apvts.getParameter(ids[i]))
            prm->setValueNotifyingHost(prm->convertTo0to1(kPresets[index].v[i]));
}

void EyesightAudioProcessor::getStateInformation(juce::MemoryBlock& destData) {
    auto state = apvts.copyState();
    state.setProperty("program", currentProgram, nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary(*xml, destData);
}

void EyesightAudioProcessor::setStateInformation(const void* data, int sizeInBytes) {
    if (auto xml = getXmlFromBinary(data, sizeInBytes))
        if (xml->hasTagName(apvts.state.getType())) {
            auto vt = juce::ValueTree::fromXml(*xml);
            currentProgram = vt.getProperty("program", 0);
            apvts.replaceState(vt);
        }
}

juce::AudioProcessorEditor* EyesightAudioProcessor::createEditor() { return new EyesightAudioProcessorEditor(*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new EyesightAudioProcessor(); }
