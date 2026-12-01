#pragma once
// ADSR de amplitud. Sin reservas de memoria. El ataque mínimo de 0.2 ms evita clics.
#include <algorithm>
#include <cmath>

namespace rdw {

class Adsr
{
public:
    void prepare(double sampleRate) noexcept
    {
        sr_ = sampleRate;
        reset();
    }

    void setParams(float attackMs, float decayMs, float sustain, float releaseMs) noexcept
    {
        const double attackSamples = std::max(0.2, double(attackMs)) * 0.001 * sr_;
        attackInc_ = float(1.0 / attackSamples);
        decayCoef_ = coefFor(std::max(1.0f, decayMs));
        releaseCoef_ = coefFor(std::max(1.0f, releaseMs));
        sustain_ = std::clamp(sustain, 0.0f, 1.0f);
    }

    void gateOn() noexcept { stage_ = Stage::Attack; }

    void gateOff() noexcept
    {
        if (stage_ != Stage::Idle)
            stage_ = Stage::Release;
    }

    void reset() noexcept
    {
        stage_ = Stage::Idle;
        value_ = 0.0f;
    }

    bool isActive() const noexcept { return stage_ != Stage::Idle; }

    float process() noexcept
    {
        switch (stage_)
        {
            case Stage::Idle:
                return 0.0f;
            case Stage::Attack:
                value_ += attackInc_;
                if (value_ >= 1.0f)
                {
                    value_ = 1.0f;
                    stage_ = Stage::Decay;
                }
                break;
            case Stage::Decay:
                value_ += (sustain_ - value_) * decayCoef_;
                if (std::abs(value_ - sustain_) < 1.0e-4f)
                {
                    value_ = sustain_;
                    stage_ = Stage::Sustain;
                }
                break;
            case Stage::Sustain:
                value_ = sustain_;
                break;
            case Stage::Release:
                value_ -= value_ * releaseCoef_;
                if (value_ < 1.0e-5f) // -100 dB: se considera silencio
                {
                    value_ = 0.0f;
                    stage_ = Stage::Idle;
                }
                break;
        }
        return value_;
    }

private:
    enum class Stage { Idle, Attack, Decay, Sustain, Release };

    // Tiempo en ms en el que el valor recorre casi todo el camino (-40 dB aprox.)
    float coefFor(float ms) const noexcept
    {
        const double samples = double(ms) * 0.001 * sr_;
        return float(1.0 - std::exp(-4.6 / samples));
    }

    double sr_ = 44100.0;
    Stage stage_ = Stage::Idle;
    float value_ = 0.0f;
    float attackInc_ = 0.1f;
    float decayCoef_ = 0.01f;
    float releaseCoef_ = 0.01f;
    float sustain_ = 0.7f;
};

} // namespace rdw
