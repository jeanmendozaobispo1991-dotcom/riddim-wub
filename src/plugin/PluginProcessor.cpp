#include "PluginProcessor.h"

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

    layout.add(makeFloat("sub_level", "Sub Nivel", {0.0f, 1.0f}, d.subLevel));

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
    master_ = apvts.getRawParameterValue("master");
    glide_ = apvts.getRawParameterValue("glide_ms");
    legato_ = apvts.getRawParameterValue("legato");
    pos_ = apvts.getRawParameterValue("oscA_pos");
    level_ = apvts.getRawParameterValue("oscA_level");
    voices_ = apvts.getRawParameterValue("oscA_voices");
    detune_ = apvts.getRawParameterValue("oscA_detune");
    blend_ = apvts.getRawParameterValue("oscA_blend");
    sub_ = apvts.getRawParameterValue("sub_level");
    attack_ = apvts.getRawParameterValue("amp_attack_ms");
    decay_ = apvts.getRawParameterValue("amp_decay_ms");
    sustain_ = apvts.getRawParameterValue("amp_sustain");
    release_ = apvts.getRawParameterValue("amp_release_ms");
}

rdw::Params RiddimWubProcessor::readParams() const noexcept
{
    rdw::Params p;
    p.master = master_->load();
    p.glideMs = glide_->load();
    p.legato = legato_->load() > 0.5f;
    p.oscPos = pos_->load();
    p.oscLevel = level_->load();
    p.voices = int(voices_->load() + 0.5f);
    p.detune = detune_->load();
    p.blend = blend_->load();
    p.subLevel = sub_->load();
    p.attackMs = attack_->load();
    p.decayMs = decay_->load();
    p.sustain = sustain_->load();
    p.releaseMs = release_->load();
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
    int pos = 0;

    // Los eventos MIDI se aplican en su muestra exacta: el bloque se parte en tramos
    for (const auto meta : midi)
    {
        const auto msg = meta.getMessage();
        const int t = juce::jlimit(pos, numSamples, meta.samplePosition);
        if (t > pos)
        {
            engine_.render(left + pos, t - pos);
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
        engine_.render(left + pos, numSamples - pos);

    for (int ch = 1; ch < buffer.getNumChannels(); ++ch)
        juce::FloatVectorOperations::copy(buffer.getWritePointer(ch), left, numSamples);
}

juce::AudioProcessorEditor* RiddimWubProcessor::createEditor()
{
    // Fase 1: editor genérico con todos los parámetros. La interfaz final llega en la fase 4.
    return new juce::GenericAudioProcessorEditor(*this);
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
