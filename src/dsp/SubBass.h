#pragma once
// Realce de graves psicoacústico para el Sub (idea del RBass / MaxxBass de Waves, código propio).
// El oído reconstruye un grave que no suena si oye sus armónicos ("fundamental perdida"), así que el
// Sub se divide en dos zonas con un cruce en Freq:
//   - Lo que queda por debajo de Freq es el grave que un altavoz pequeño no reproduce. De ahí se
//     generan armónicos con un proceso no lineal, normalizado por la envolvente para que el armónico
//     tenga la misma dinámica que el grave original.
//   - Los armónicos se filtran (solo por encima de Freq) y se suman con Intensity.
//   - Orig decide si el grave original (por debajo de Freq) se queda en la mezcla o se quita.
#include "Fft.h"

#include <algorithm>
#include <cmath>

namespace rdw {

struct SubBassParams
{
    bool on = false;
    float freqHz = 60.0f;    // 30..200: donde empieza la zona de armónicos
    float intensityDb = 0.0f; // nivel de los armónicos generados
    bool original = true;    // true: conserva el grave original
    float gainDb = 0.0f;     // salida
};

class SubBass
{
public:
    void prepare(double sr) noexcept
    {
        sr_ = sr;
        reset();
        setParams(SubBassParams{});
        wet_ = 0.0f;
    }

    void reset() noexcept
    {
        for (auto& b : bq_)
            b.z1 = b.z2 = 0.0f;
        env_ = 0.0f;
        dc_ = 0.0f;
    }

    void setParams(const SubBassParams& p) noexcept
    {
        on_ = p.on;
        orig_ = p.original;
        const float f = std::clamp(p.freqHz, 20.0f, 400.0f);
        if (std::abs(f - lastFreq_) > 1.0e-3f)
        {
            lastFreq_ = f;
            const double fc = double(f);
            // Dos Butterworth en serie (Linkwitz-Riley de 4º orden) para la zona baja
            setLp(bq_[0], fc);
            setLp(bq_[1], fc);
            // Los armónicos: pasa altos en Freq (quita la fundamental) y pasa bajos para que sigan siendo graves
            setHp(bq_[2], fc * 1.05);
            setHp(bq_[3], fc * 1.05);
            setLp(bq_[4], std::min(fc * 9.0, 1800.0));
            // La zona alta (todo lo que pasa por encima de Freq) con el HP gemelo del LP, para que LP + HP sumen plano
            setHp(bq_[5], fc);
            setHp(bq_[6], fc);
        }
        gI_ = std::pow(10.0f, std::clamp(p.intensityDb, -40.0f, 20.0f) / 20.0f);
        gO_ = std::pow(10.0f, std::clamp(p.gainDb, -24.0f, 24.0f) / 20.0f);
    }

    float process(float x) noexcept
    {
        // Para no hacer clic al encender o apagar: la parte procesada entra y sale con una rampa corta
        const float wetT = on_ ? 1.0f : 0.0f;
        wet_ += (wetT - wet_) * 0.002f;
        if (wet_ < 1.0e-4f && !on_)
            return x;

        const float low = tick(bq_[1], tick(bq_[0], x));
        const float high = tick(bq_[6], tick(bq_[5], x));

        // Envolvente de la zona baja (ataque rápido, caída lenta): da la dinámica a los armónicos
        const float a = std::abs(low);
        env_ = a > env_ ? env_ + (a - env_) * 0.05f : env_ + (a - env_) * 0.0008f;
        const float n = low / (env_ + 1.0e-4f);
        const float nc = std::clamp(n, -1.5f, 1.5f);

        // No linealidad: tanh da impares (3f, 5f...), el valor absoluto da pares (2f, 4f...)
        float nl = 0.7f * std::tanh(3.5f * nc) + 0.45f * (std::abs(nc) - 0.6366f);
        nl *= std::min(env_ * 6.0f, 1.0f) * env_; // se apaga con el silencio (sin ruido de la normalización)
        // Quita la continua que deja el valor absoluto y se queda con la zona de armónicos
        dc_ += (nl - dc_) * 0.0005f;
        float h = nl - dc_;
        h = tick(bq_[4], tick(bq_[3], tick(bq_[2], h)));

        const float lowKeep = orig_ ? low : 0.0f;
        float y = (high + lowKeep + h * gI_ * 1.6f) * gO_;
        // Salida sin recortes duros
        y = std::abs(y) < 0.9f ? y : std::copysign(0.9f + 0.1f * std::tanh((std::abs(y) - 0.9f) * 10.0f), y);
        return x + (y - x) * wet_;
    }

private:
    struct Bq
    {
        float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    };

    static float tick(Bq& q, float x) noexcept
    {
        const float y = q.b0 * x + q.z1;
        q.z1 = q.b1 * x - q.a1 * y + q.z2;
        q.z2 = q.b2 * x - q.a2 * y;
        return y;
    }

    void setLp(Bq& q, double fc) const noexcept { design(q, fc, false); }
    void setHp(Bq& q, double fc) const noexcept { design(q, fc, true); }

    void design(Bq& q, double fc, bool hp) const noexcept
    {
        const double w = 2.0 * kPi * std::min(fc, sr_ * 0.45) / sr_;
        const double cs = std::cos(w), al = std::sin(w) / (2.0 * 0.70710678);
        const double a0 = 1.0 + al;
        const double b0 = hp ? (1.0 + cs) * 0.5 : (1.0 - cs) * 0.5;
        const double b1 = hp ? -(1.0 + cs) : (1.0 - cs);
        q.b0 = float(b0 / a0);
        q.b1 = float(b1 / a0);
        q.b2 = float(b0 / a0);
        q.a1 = float(-2.0 * cs / a0);
        q.a2 = float((1.0 - al) / a0);
    }

    double sr_ = 44100.0;
    Bq bq_[7];
    float env_ = 0.0f, dc_ = 0.0f, wet_ = 0.0f, lastFreq_ = -1.0f;
    float gI_ = 1.0f, gO_ = 1.0f;
    bool on_ = false, orig_ = true;
};

} // namespace rdw
