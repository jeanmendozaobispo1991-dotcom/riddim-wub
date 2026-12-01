#pragma once
#include "dsp/Engine.h"

#include <juce_audio_processors/juce_audio_processors.h>

class RiddimWubProcessor : public juce::AudioProcessor
{
public:
    RiddimWubProcessor();
    ~RiddimWubProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 2.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    rdw::Params readParams() const noexcept;

    // Punteros a los parámetros: se leen como atómicos en el hilo de audio, sin búsquedas por texto
    std::atomic<float>* master_ = nullptr;
    std::atomic<float>* glide_ = nullptr;
    std::atomic<float>* legato_ = nullptr;
    std::atomic<float>* pos_ = nullptr;
    std::atomic<float>* level_ = nullptr;
    std::atomic<float>* voices_ = nullptr;
    std::atomic<float>* detune_ = nullptr;
    std::atomic<float>* blend_ = nullptr;
    std::atomic<float>* sub_ = nullptr;
    std::atomic<float>* attack_ = nullptr;
    std::atomic<float>* decay_ = nullptr;
    std::atomic<float>* sustain_ = nullptr;
    std::atomic<float>* release_ = nullptr;

    rdw::MonoSynth engine_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(RiddimWubProcessor)
};
