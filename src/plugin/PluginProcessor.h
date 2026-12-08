#pragma once
#include "ParamTable.h"
#include "dsp/Engine.h"
#include "dsp/Fx.h"
#include "dsp/Lfo.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <bitset>
#include <vector>

// Índices de los parámetros (el mismo orden que ParamTable.h)
namespace pid
{
enum : int
{
#define X(id, ...) id,
    RDW_PARAMS(X)
#undef X
        COUNT
};
} // namespace pid

struct ModEntry
{
    int dest = -1;
    int slot = 0;
    int src = -1;
    float amount = 0.0f; // -1..1 (fracción del recorrido del parámetro)
};

class RiddimWubProcessor : public juce::AudioProcessor, public juce::ChangeBroadcaster
{
public:
    static constexpr int kSlots = 2; // máximo de fuentes por perilla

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
    double getTailLengthSeconds() const override { return 8.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;

    // ---- Parámetros por índice
    static const char* paramId(int index);
    static int indexOf(const juce::String& id); // -1 si no existe
    static bool isModulatable(int dest);

    // ---- Modulación (hilo de la interfaz)
    static const char* sourceName(int src);
    bool canAssign(int dest, int src) const;
    int assignMod(int dest, int src); // devuelve el hueco usado, o -1 si no se puede
    void setModAmount(int dest, int slot, float amount);
    void removeMod(int dest, int slot);
    ModEntry getMod(int dest, int slot) const;
    std::vector<ModEntry> allMods() const;

    // Valores en vivo para dibujar (LFO, ENV...). Se leen desde la interfaz
    float liveSource(int src) const noexcept { return live_[size_t(src)].load(std::memory_order_relaxed); }
    // Últimas n muestras de la salida (mono) para el osciloscopio y el analizador
    static constexpr int kTap = 4096;
    void copyTap(float* dst, int n) const noexcept
    {
        int pos = tapPos_.load(std::memory_order_acquire);
        for (int i = 0; i < n; ++i)
            dst[i] = tap_[size_t((pos - n + i + 4 * kTap) % kTap)].load(std::memory_order_relaxed);
    }
    double sampleRate() const noexcept { return sampleRate_; }
    float cpuLoad() const noexcept { return cpu_.load(std::memory_order_relaxed); }
    // Nota de prueba desde la interfaz (para oír el sonido sin teclado MIDI)
    void previewNote(bool on) noexcept { previewReq_.store(on ? 1 : 2); }

    // Medidores del OTT: nivel de entrada y ganancia aplicada (dB) de cada banda
    float ottLevelDb(int b) const noexcept { return ottMeter_[size_t(b)].load(std::memory_order_relaxed); }
    float ottGainDb(int b) const noexcept { return ottMeter_[size_t(3 + b)].load(std::memory_order_relaxed); }
    double hostBpm() const noexcept { return hostBpm_.load(std::memory_order_relaxed); }
    // ¿Alguna perilla usa esta fuente de modulación? Las fuentes sin uso no se animan en la interfaz
    bool sourceUsed(int src) const
    {
        for (const auto& m : allMods())
            if (m.src == src)
                return true;
        return false;
    }
    // ¿El DAW está dando su posición musical? (el LFO anclado la necesita)
    bool hostSynced() const noexcept { return hostSynced_.load(std::memory_order_relaxed); }
    bool hostPlaying() const noexcept { return hostPlaying_.load(std::memory_order_relaxed); }
    bool noteActive() const noexcept { return noteActive_.load(std::memory_order_relaxed); }
    float liveLfoPhase(int lfo) const noexcept { return livePhase_[size_t(lfo)].load(std::memory_order_relaxed); }

    // ---- Formas de los LFO
    static constexpr int kShapePoints = rdw::Lfo::kTable;
    float getShape(int lfo, int i) const noexcept { return shapes_[size_t(lfo)][size_t(i)].load(std::memory_order_relaxed); }
    void setShape(int lfo, int i, float v) noexcept
    {
        shapes_[size_t(lfo)][size_t(i)].store(juce::jlimit(-1.0f, 1.0f, v));
        nodesValid_[size_t(lfo)] = false; // se dibujó a mano: los puntos se vuelven a deducir
    }

    // Forma por puntos (estilo Serum/Vital): cada punto tiene x e y (-1..1) y la curva hacia el siguiente un exponente k
    // (1 = recta; k<1 sube rápido, k>1 sube lento). Se convierte a la tabla de 64 valores que lee el LFO.
    struct ShapeNode
    {
        float x = 0.0f, y = 0.0f, k = 1.0f;
    };
    void beginShapeEdit() {}
    std::vector<ShapeNode> getNodes(int lfo);
    void setNodes(int lfo, std::vector<ShapeNode> nodes);
    static float evalNodes(const std::vector<ShapeNode>& n, float x) noexcept;
    static std::vector<ShapeNode> nodesFromTable(const float* table);
    void commitShapes(); // guarda las formas en el estado del proyecto
    void fillShapePreset(int lfo, int kind);
    static float presetShapeValue(int kind, int i);
    juce::String shapeToString(int lfo) const;
    bool shapeFromString(int lfo, const juce::String& text);

    // ---- Orden de los efectos
    static constexpr int kFxCount = rdw::FxParams::kCount;
    std::array<int, kFxCount> getFxOrder() const;
    void moveFx(int slot, int direction); // intercambia con el vecino (-1 izquierda, +1 derecha)
    void swapFxSlots(int a, int b);
    // Efectos "fijados" en la pantalla (bit i = efecto i): se ven aunque estén apagados. Los encendidos se ven siempre
    int getFxPinned() const noexcept { return fxPinned_.load(); }
    void setFxPinned(int mask);

    // ---- Presets
    juce::StringArray factoryPresetNames() const;
    juce::Array<juce::File> userPresetFiles() const;
    juce::File userPresetDir() const;
    void loadFactoryPreset(int index);
    bool loadUserPreset(const juce::File& file);
    bool saveUserPreset(const juce::String& name);
    juce::String currentPresetName() const;
    void resetToDefaults();

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    void readBase(float* v) const noexcept;
    float modOne(int dest, const float* base, const float* src) const noexcept;
    void applyMods(const float* base, float* out, const float* src) const noexcept;
    rdw::Params toParams(const float* v) const noexcept;
    rdw::FxParams toFx(const float* v) const noexcept;
    std::array<rdw::LfoParams, 3> toLfo(const float* v, const float* src) const noexcept;
    void step(const float* base, double bpm, int n, float* left, float* right) noexcept;

    void syncExtraToState();
    void loadExtraFromState();
    void setP(const char* id, float plain);
    void setMod(const char* destId, int src, float amount);

    std::array<std::atomic<float>*, pid::COUNT> ptr_{};
    std::array<juce::NormalisableRange<float>, pid::COUNT> range_;

    struct Slot
    {
        std::atomic<int> src{-1};
        std::atomic<float> amount{0.0f};
    };
    std::array<std::array<Slot, kSlots>, pid::COUNT> mod_;

    std::array<std::array<std::atomic<float>, kShapePoints>, 3> shapes_;
    std::array<std::vector<ShapeNode>, 3> nodes_;
    std::array<bool, 3> nodesValid_{{false, false, false}};
    std::array<std::atomic<int>, kFxCount> order_;
    std::atomic<int> fxPinned_{0};
    std::array<std::atomic<float>, rdw::kNumModSources> live_;
    std::array<std::atomic<float>, 3> livePhase_;
    std::atomic<bool> noteActive_{false};

    std::array<std::atomic<float>, 6> ottMeter_;
    std::array<std::atomic<float>, kTap> tap_;
    std::atomic<int> tapPos_{0};
    std::atomic<int> previewReq_{0};
    std::atomic<float> cpu_{0.0f};
    std::atomic<double> hostBpm_{140.0};
    std::atomic<bool> hostSynced_{false}, hostPlaying_{false};

    rdw::MonoSynth engine_;
    rdw::FxRack fx_;
    rdw::ModSources ms_;
    std::bitset<128> down_;
    double sampleRate_ = 48000.0;
    double ppq_ = -1.0; // posición del DAW en negras (negativa si no reproduce)

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(RiddimWubProcessor)
};
