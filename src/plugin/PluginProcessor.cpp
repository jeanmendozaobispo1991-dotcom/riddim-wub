#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
using juce::NormalisableRange;
using juce::ParameterID;

// Los IDs nunca se renombran: romperían los proyectos guardados. El número es la versión.
constexpr int kVer = 1;

std::unique_ptr<juce::AudioParameterFloat> makeFloat(const char* id, const char* name, NormalisableRange<float> r, float def,
                                                     const char* suffix = "")
{
    // Los textos están en UTF-8. Un const char* se leería como Latin-1 y "ó" saldría como "Ã³".
    return std::make_unique<juce::AudioParameterFloat>(
        ParameterID{id, kVer}, juce::String::fromUTF8(name), r, def,
        juce::AudioParameterFloatAttributes().withLabel(juce::String::fromUTF8(suffix)));
}
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout RiddimWubProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    const rdw::Params d; // valores por defecto del motor

    layout.add(makeFloat("master", "Master", {0.0f, 1.0f}, d.master));
    layout.add(makeFloat("glide_ms", "Glide", {0.0f, 500.0f, 0.01f, 0.4f}, d.glideMs, " ms"));
    layout.add(std::make_unique<juce::AudioParameterBool>(ParameterID{"legato", kVer}, "Legato", d.legato));

    layout.add(makeFloat("oscA_pos", "Osc A Posición", {0.0f, 1.0f}, d.oscPos));
    layout.add(makeFloat("oscA_level", "Osc A Nivel", {0.0f, 1.0f}, d.oscLevel));
    layout.add(std::make_unique<juce::AudioParameterInt>(ParameterID{"oscA_voices", kVer}, "Osc A Voces", 1,
                                                         rdw::UnisonOsc::kMaxVoices, d.voices));
    layout.add(makeFloat("oscA_detune", "Osc A Detune", {0.0f, 1.0f}, d.detune));
    layout.add(makeFloat("oscA_blend", "Osc A Blend", {0.0f, 1.0f}, d.blend));

    const auto addTune = [&](const char* pre, const char* label, const rdw::OscTune& t) {
        const juce::String id(pre), nm(label);
        layout.add(std::make_unique<juce::AudioParameterInt>(ParameterID{id + "_oct", kVer},
                                                             juce::String::fromUTF8((nm + " Octava").toRawUTF8()), -4, 4, t.oct));
        layout.add(std::make_unique<juce::AudioParameterInt>(ParameterID{id + "_semi", kVer},
                                                             juce::String::fromUTF8((nm + " Semitonos").toRawUTF8()), -12, 12, t.semi));
        layout.add(makeFloat((id + "_fine").toRawUTF8(), (nm + " Fino").toRawUTF8(), {-100.0f, 100.0f, 0.01f}, t.fine, " ct"));
        layout.add(makeFloat((id + "_phase").toRawUTF8(), (nm + " Fase").toRawUTF8(), {0.0f, 1.0f}, t.phase));
        layout.add(makeFloat((id + "_rand").toRawUTF8(), (nm + " Rand").toRawUTF8(), {0.0f, 1.0f}, t.rand));
    };
    addTune("oscA", "Osc A", d.tuneA);

    layout.add(makeFloat("oscB_pos", "Osc B Posición", {0.0f, 1.0f}, d.bPos));
    layout.add(makeFloat("oscB_level", "Osc B Nivel", {0.0f, 1.0f}, d.bLevel));
    layout.add(std::make_unique<juce::AudioParameterInt>(ParameterID{"oscB_voices", kVer}, "Osc B Voces", 1,
                                                         rdw::UnisonOsc::kMaxVoices, d.bVoices));
    layout.add(makeFloat("oscB_detune", "Osc B Detune", {0.0f, 1.0f}, d.bDetune));
    layout.add(makeFloat("oscB_blend", "Osc B Blend", {0.0f, 1.0f}, d.bBlend));
    addTune("oscB", "Osc B", d.tuneB);

    layout.add(makeFloat("sub_level", "Sub Nivel", {0.0f, 1.0f}, d.subLevel));
    layout.add(std::make_unique<juce::AudioParameterInt>(ParameterID{"sub_oct", kVer}, "Sub Octava", 1, 2, d.subOct));
    layout.add(makeFloat("noise_level", "Ruido Nivel", {0.0f, 1.0f}, d.noiseLevel));
    layout.add(makeFloat("noise_tone", "Ruido Tono", {0.0f, 1.0f}, d.noiseTone));

    const char* src[4] = {"a", "b", "sub", "noise"};
    const char* srcName[4] = {"Osc A", "Osc B", "Sub", "Ruido"};
    for (int i = 0; i < 4; ++i)
    {
        layout.add(makeFloat((juce::String("mix_pan_") + src[i]).toRawUTF8(), (juce::String(srcName[i]) + " Pan").toRawUTF8(),
                             {-1.0f, 1.0f}, d.pan[size_t(i)]));
        layout.add(std::make_unique<juce::AudioParameterBool>(ParameterID{juce::String("mix_mute_") + src[i], kVer},
                                                              juce::String::fromUTF8((juce::String(srcName[i]) + " Mute").toRawUTF8()),
                                                              d.mute[size_t(i)]));
    }

    layout.add(makeFloat("amp_attack_ms", "Ataque", {0.0f, 200.0f, 0.01f, 0.4f}, d.attackMs, " ms"));
    layout.add(makeFloat("amp_decay_ms", "Decay", {5.0f, 2000.0f, 0.01f, 0.4f}, d.decayMs, " ms"));
    layout.add(makeFloat("amp_sustain", "Sustain", {0.0f, 1.0f}, d.sustain));
    layout.add(makeFloat("amp_release_ms", "Release", {5.0f, 2000.0f, 0.01f, 0.4f}, d.releaseMs, " ms"));
    return layout;
}

RiddimWubProcessor::RiddimWubProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "RIDDIMWUB", createLayout())
{
    const auto get = [this](const juce::String& id) { return apvts.getRawParameterValue(id); };
    auto& q = ptr_;
    q.master = get("master");
    q.glide = get("glide_ms");
    q.legato = get("legato");
    q.aPos = get("oscA_pos");
    q.aLevel = get("oscA_level");
    q.aVoices = get("oscA_voices");
    q.aDetune = get("oscA_detune");
    q.aBlend = get("oscA_blend");
    q.aOct = get("oscA_oct");
    q.aSemi = get("oscA_semi");
    q.aFine = get("oscA_fine");
    q.aPhase = get("oscA_phase");
    q.aRand = get("oscA_rand");
    q.bPos = get("oscB_pos");
    q.bLevel = get("oscB_level");
    q.bVoices = get("oscB_voices");
    q.bDetune = get("oscB_detune");
    q.bBlend = get("oscB_blend");
    q.bOct = get("oscB_oct");
    q.bSemi = get("oscB_semi");
    q.bFine = get("oscB_fine");
    q.bPhase = get("oscB_phase");
    q.bRand = get("oscB_rand");
    q.sub = get("sub_level");
    q.subOct = get("sub_oct");
    q.noiseLevel = get("noise_level");
    q.noiseTone = get("noise_tone");
    const char* src[4] = {"a", "b", "sub", "noise"};
    for (int i = 0; i < 4; ++i)
    {
        q.pan[i] = get(juce::String("mix_pan_") + src[i]);
        q.mute[i] = get(juce::String("mix_mute_") + src[i]);
    }
    q.attack = get("amp_attack_ms");
    q.decay = get("amp_decay_ms");
    q.sustain = get("amp_sustain");
    q.release = get("amp_release_ms");
}

rdw::Params RiddimWubProcessor::readParams() const noexcept
{
    const auto& q = ptr_;
    const auto i = [](const std::atomic<float>* a) { return int(std::lround(a->load())); };
    rdw::Params p;
    p.master = q.master->load();
    p.glideMs = q.glide->load();
    p.legato = q.legato->load() > 0.5f;
    p.oscPos = q.aPos->load();
    p.oscLevel = q.aLevel->load();
    p.voices = i(q.aVoices);
    p.detune = q.aDetune->load();
    p.blend = q.aBlend->load();
    p.tuneA = {i(q.aOct), i(q.aSemi), q.aFine->load(), q.aPhase->load(), q.aRand->load()};
    p.bPos = q.bPos->load();
    p.bLevel = q.bLevel->load();
    p.bVoices = i(q.bVoices);
    p.bDetune = q.bDetune->load();
    p.bBlend = q.bBlend->load();
    p.tuneB = {i(q.bOct), i(q.bSemi), q.bFine->load(), q.bPhase->load(), q.bRand->load()};
    p.subLevel = q.sub->load();
    p.subOct = i(q.subOct);
    p.noiseLevel = q.noiseLevel->load();
    p.noiseTone = q.noiseTone->load();
    for (size_t k = 0; k < 4; ++k)
    {
        p.pan[k] = q.pan[k]->load();
        p.mute[k] = q.mute[k]->load() > 0.5f;
    }
    p.attackMs = q.attack->load();
    p.decayMs = q.decay->load();
    p.sustain = q.sustain->load();
    p.releaseMs = q.release->load();
    return p;
}

void RiddimWubProcessor::prepareToPlay(double sampleRate, int /*samplesPerBlock*/)
{
    engine_.prepare(sampleRate, readParams());
}

bool RiddimWubProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void RiddimWubProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    buffer.clear();
    engine_.setParams(readParams());

    float* left = buffer.getWritePointer(0);
    float* right = buffer.getNumChannels() > 1 ? buffer.getWritePointer(1) : nullptr;
    int pos = 0;

    // Los eventos MIDI se aplican en su muestra exacta: el bloque se parte en tramos
    for (const auto meta : midi)
    {
        const auto msg = meta.getMessage();
        const int t = juce::jlimit(pos, numSamples, meta.samplePosition);
        if (t > pos)
        {
            engine_.renderStereo(left + pos, right ? right + pos : nullptr, t - pos);
            pos = t;
        }

        if (msg.isNoteOn())
            engine_.noteOn(msg.getNoteNumber(), msg.getFloatVelocity());
        else if (msg.isNoteOff())
            engine_.noteOff(msg.getNoteNumber());
        else if (msg.isAllNotesOff() || msg.isAllSoundOff())
            engine_.allNotesOff();
    }
    if (pos < numSamples)
        engine_.renderStereo(left + pos, right ? right + pos : nullptr, numSamples - pos);

    for (int ch = 2; ch < buffer.getNumChannels(); ++ch)
        juce::FloatVectorOperations::copy(buffer.getWritePointer(ch), left, numSamples);
}

juce::AudioProcessorEditor* RiddimWubProcessor::createEditor()
{
    return new RiddimWubEditor(*this);
}

void RiddimWubProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary(*xml, destData);
}

void RiddimWubProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary(data, sizeInBytes))
        if (xml->hasTagName(apvts.state.getType()))
            apvts.replaceState(juce::ValueTree::fromXml(*xml));
}

// Punto de entrada del plugin
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new RiddimWubProcessor();
}
