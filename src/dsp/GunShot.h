#pragma once
// Capa de "disparo" para gun bass: seno que cae de tono muy rápido (de varias octavas hasta la nota) con un golpe de ruido
// al principio. Se mezcla antes de los efectos, así que la distorsión y el clipper la procesan junto con el resto.
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace rdw {

class GunShot
{
public:
    void prepare(double sampleRate) noexcept
    {
        sr_ = sampleRate;
        hpCoef_ = float(1.0 - std::exp(-2.0 * 3.14159265358979 * 1500.0 / sampleRate));
        stop();
    }

    void stop() noexcept
    {
        active_ = false;
        t_ = 0.0;
        phase_ = 0.0;
    }

    bool active() const noexcept { return active_; }

    void trigger(double baseHz, float velocity) noexcept
    {
        baseHz_ = std::clamp(baseHz, 8.0, 2000.0);
        vel_ = 0.5f + 0.5f * std::clamp(velocity, 0.0f, 1.0f);
        t_ = 0.0;
        phase_ = 0.0;
        hp_ = 0.0f;
        active_ = true;
    }

    // dropOct: octavas por encima de la nota al inicio; timeMs: constante de tiempo de la caída de tono;
    // bodyMs: caída del volumen; click 0..1: golpe de ruido; hard 0..1: de seno a casi cuadrada
    float process(float dropOct, float timeMs, float bodyMs, float click, float hard, float clickMs) noexcept
    {
        if (!active_)
            return 0.0f;
        const double tSec = t_ / sr_;
        const double tau = std::max(0.001, double(timeMs) * 0.001), body = std::max(0.005, double(bodyMs) * 0.001);
        const double f = std::min(baseHz_ * std::exp2(double(dropOct) * std::exp(-tSec / tau)), 0.2 * sr_);
        phase_ += f / sr_;
        phase_ -= std::floor(phase_);
        const double k = 1.0 + double(hard) * 9.0;
        const float tone = float(std::tanh(k * std::sin(6.283185307179586 * phase_)) / std::tanh(k));
        const float amp = float(std::exp(-tSec / body));
        // ráfaga de ruido brillante (paso alto ~1.5 kHz) que decae en clickMs: es el "clac" del disparo
        seed_ = seed_ * 1664525u + 1013904223u;
        const float noise = float(int32_t(seed_)) * (1.0f / 2147483648.0f);
        hp_ += hpCoef_ * (noise - hp_);
        const float bright = noise - hp_;
        const float clk = click * bright * float(std::exp(-tSec / std::max(0.0005, double(clickMs) * 0.001)));
        // subida de 0.3 ms para que el seno no empiece con un salto
        const float rise = float(std::min(1.0, tSec / 0.0003));
        t_ += 1.0;
        if (tSec > 8.0 * body || amp < 0.0005f)
            active_ = false;
        return (tone * amp * rise + clk) * vel_;
    }

private:
    double sr_ = 48000.0, t_ = 0.0, phase_ = 0.0, baseHz_ = 55.0;
    float vel_ = 1.0f, hp_ = 0.0f, hpCoef_ = 0.2f;
    uint32_t seed_ = 12345u;
    bool active_ = false;
};

} // namespace rdw
