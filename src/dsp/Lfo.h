#pragma once
// LFO con forma dibujable (tabla de 64 puntos), sincronía al tempo, Rise, Delay y Smooth,
// y el conjunto de fuentes de modulación (3 LFO, ENV, Velocity, Mod wheel, Macro 1 y 2).
// Todo se calcula a ritmo de control (bloques pequeños), no muestra a muestra.
#include "Envelope.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>

namespace rdw {

enum LfoMode { kLfoTrig = 0, kLfoEnv = 1, kLfoOff = 2 };

struct LfoParams
{
    float rateHz = 2.0f;
    bool sync = true;   // true: BPM, false: Hz
    int div = 2;        // 0..5 = 1/1 1/2 1/4 1/8 1/16 1/32
    bool dot = false;
    bool trip = false;
    int mode = kLfoTrig;
    float riseMs = 0.0f;
    float delayMs = 0.0f;
    float smooth = 0.0f; // 0..1
    float phase0 = 0.0f; // fase inicial 0..1 (desplaza la forma respecto al tiempo)
    bool anchor = true;  // con BPM: la fase sigue la posición del DAW (no se reinicia con cada nota)
};

// Duración de un ciclo en negras (solo con BPM)
inline double lfoCycleBeats(const LfoParams& p) noexcept
{
    static constexpr double den[6] = {1, 2, 4, 8, 16, 32};
    double beats = 4.0 / den[std::clamp(p.div, 0, 5)];
    if (p.dot)
        beats *= 1.5;
    else if (p.trip)
        beats *= 2.0 / 3.0;
    return beats;
}

inline double lfoHz(const LfoParams& p, double bpm) noexcept
{
    if (!p.sync)
        return std::clamp(double(p.rateHz), 0.01, 100.0);
    return std::max(bpm, 20.0) / 60.0 / lfoCycleBeats(p);
}

class Lfo
{
public:
    static constexpr int kTable = 64;

    void prepare(double sr) noexcept
    {
        sr_ = sr;
        phase_ = 0.0;
        out_ = 0.0f;
        smoothed_ = 0.0f;
        done_ = false;
        elapsed_ = 0.0;
    }

    // La forma vive fuera (la edita la interfaz); aquí solo se lee
    void setTable(const std::atomic<float>* t) noexcept { table_ = t; }

    // anchored: la fase la manda la posición del DAW, así que la nota no la reinicia (solo Rise y Delay)
    void noteOn(const LfoParams& p, bool anchored = false) noexcept
    {
        if (p.mode == kLfoOff)
            return;
        if (!anchored || p.mode == kLfoEnv)
            phase_ = double(p.phase0);
        elapsed_ = 0.0;
        done_ = false;
        retrig_ = true; // la salida puede saltar: se suaviza el escalón
    }

    // ppqStart: posición del DAW en negras al inicio del bloque (negativa si el DAW no está reproduciendo)
    void advance(int n, double bpm, const LfoParams& p, double ppqStart = -1.0) noexcept
    {
        const double dt = double(n) / sr_;
        elapsed_ += dt;
        float raw = 0.0f;
        const double delay = double(p.delayMs) * 0.001;
        if (elapsed_ >= delay || p.mode == kLfoOff)
        {
            if (!done_ && ppqStart >= 0.0 && p.sync && p.anchor && p.mode != kLfoEnv)
            {
                // Anclado a la línea de tiempo: la fase es la posición musical dentro del ciclo
                const double ppq = ppqStart + dt * std::max(bpm, 20.0) / 60.0;
                const double cyc = ppq / lfoCycleBeats(p) + double(p.phase0);
                phase_ = cyc - std::floor(cyc);
            }
            else if (!done_)
            {
                phase_ += lfoHz(p, bpm) * dt;
                if (phase_ >= 1.0)
                {
                    if (p.mode == kLfoEnv)
                    {
                        phase_ = 0.9999;
                        done_ = true;
                    }
                    else
                        phase_ -= std::floor(phase_);
                }
            }
            raw = done_ ? tableEnd() : read(phase_);
            const double rise = double(p.riseMs) * 0.001;
            if (rise > 0.0 && p.mode != kLfoOff)
                raw *= float(std::clamp((elapsed_ - delay) / rise, 0.0, 1.0));
        }
        // Smooth: filtro de un polo, hasta ~200 ms
        const double tau = double(std::clamp(p.smooth, 0.0f, 1.0f)) * 0.2;
        const float c = tau <= 1.0e-6 ? 1.0f : float(1.0 - std::exp(-dt / tau));
        smoothed_ += (raw - smoothed_) * c;
        // Al reiniciar el LFO con una nota (o al volver a empezar Delay/Rise) la salida saltaría de golpe y el filtro
        // daría un clic: se guarda el salto y se deja morir en ~6 ms
        if (retrig_)
        {
            jump_ = out_ - smoothed_;
            retrig_ = false;
        }
        out_ = smoothed_ + jump_;
        jump_ *= float(std::exp(-dt / 0.006));
        if (std::abs(jump_) < 1.0e-5f)
            jump_ = 0.0f;
    }

    float value() const noexcept { return out_; } // -1..1
    float phase() const noexcept { return float(phase_); }

private:
    float read(double ph) const noexcept
    {
        if (!table_)
            return 0.0f;
        const double x = ph * kTable;
        const int i0 = int(x) & (kTable - 1);
        const int i1 = (i0 + 1) & (kTable - 1);
        const float f = float(x - std::floor(x));
        const float a = table_[i0].load(std::memory_order_relaxed);
        const float b = table_[i1].load(std::memory_order_relaxed);
        return std::clamp(a + (b - a) * f, -1.0f, 1.0f);
    }

    float tableEnd() const noexcept { return table_ ? std::clamp(table_[kTable - 1].load(std::memory_order_relaxed), -1.0f, 1.0f) : 0.0f; }

    const std::atomic<float>* table_ = nullptr;
    double sr_ = 48000.0, phase_ = 0.0, elapsed_ = 0.0;
    float out_ = 0.0f, smoothed_ = 0.0f, jump_ = 0.0f;
    bool done_ = false, retrig_ = false;
};

// Fuentes de modulación. Índices: 0-2 LFO, 3 ENV, 4 Velocity, 5 Mod wheel, 6-7 Macros
constexpr int kNumModSources = 8;

struct ModSources
{
    std::array<Lfo, 3> lfo;
    Adsr env;
    float velocity = 0.0f, wheel = 0.0f;
    std::array<float, 2> macro{{0.0f, 0.0f}};
    std::array<float, kNumModSources> values{};

    void prepare(double sr) noexcept
    {
        for (auto& l : lfo)
            l.prepare(sr);
        env.prepare(sr);
        values.fill(0.0f);
    }

    // Avanza n muestras y deja los valores listos en `values`
    void advance(int n, double bpm, const std::array<LfoParams, 3>& lp, double ppqStart = -1.0) noexcept
    {
        float e = 0.0f;
        for (int i = 0; i < n; ++i)
            e = env.process();
        for (size_t i = 0; i < 3; ++i)
        {
            lfo[i].advance(n, bpm, lp[i], ppqStart);
            values[i] = lfo[i].value();
        }
        values[3] = e;
        values[4] = velocity;
        values[5] = wheel;
        values[6] = macro[0];
        values[7] = macro[1];
    }
};

} // namespace rdw
