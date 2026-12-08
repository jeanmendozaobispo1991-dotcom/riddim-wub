#pragma once
// Fuente de ruido con varios tipos (como el oscilador de ruido de Serum, pero generados por fórmula, sin muestras)
#include <algorithm>
#include <array>
#include <cmath>

namespace rdw {

class NoiseSource
{
public:
    static constexpr int kTypes = 8;
    static const char* typeName(int t)
    {
        static const char* n[kTypes] = {"Blanco", "Rosa", "Marron", "Azul", "Crujido (vinilo)", "Digital (bits)", "Metalico", "Viento"};
        return n[std::clamp(t, 0, kTypes - 1)];
    }

    void prepare(double sampleRate) noexcept
    {
        sr_ = sampleRate;
        hold_ = std::max(1, int(std::lround(sampleRate / 8000.0)));
        reset();
    }

    void reset() noexcept
    {
        b0_ = b1_ = b2_ = brown_ = prev_ = crack_ = held_ = 0.0f;
        holdCount_ = 0;
        comb_.fill(0.0f);
        combPos_ = 0;
        low_ = band_ = 0.0f;
        phase_ = 0.0;
    }

    // w: ruido blanco uniforme en -0.5..0.5. Devuelve el tipo pedido con un nivel parecido en todos
    float process(int type, float w) noexcept
    {
        switch (std::clamp(type, 0, kTypes - 1))
        {
        case 1: // rosa (-3 dB/octava): suma de filtros de un polo
            b0_ = 0.99765f * b0_ + w * 0.0990460f;
            b1_ = 0.96300f * b1_ + w * 0.2965164f;
            b2_ = 0.57000f * b2_ + w * 1.0526913f;
            return (b0_ + b1_ + b2_ + w * 0.1848f) * 0.334f;
        case 2: // marrón (-6 dB/octava): integrador con fuga
            brown_ = 0.997f * brown_ + w * 0.12f;
            return brown_ * 0.641f;
        case 3: // azul (+3 dB/octava): diferencia de ruido blanco
        {
            const float d = w - prev_;
            prev_ = w;
            return d * 0.707f;
        }
        case 4: // crujido: chasquidos sueltos con caída corta sobre un siseo muy bajo
        {
            const float r = w + 0.5f;
            if (r < float(0.0015 * 48000.0 / sr_))
                crack_ += (w < 0.0f ? -1.0f : 1.0f) * (1.2f + 4.0f * r * 100.0f);
            crack_ *= 0.88f;
            return std::clamp(crack_ * 2.0f, -1.0f, 1.0f) * 0.9f + w * 0.12f;
        }
        case 5: // digital: muestra y mantiene a ~8 kHz con solo 4 bits
        {
            if (holdCount_ <= 0)
            {
                held_ = std::floor(w * 2.0f * 8.0f + 0.5f) / 8.0f * 0.5f;
                holdCount_ = hold_;
            }
            --holdCount_;
            return held_ * 1.0f;
        }
        case 6: // metálico: ruido por un peine corto con realimentación (suena a campana de hielo)
        {
            const size_t d = size_t(std::clamp(sr_ / 1300.0, 8.0, double(comb_.size() - 1)));
            const float y = w + 0.88f * comb_[(combPos_ + comb_.size() - d) % comb_.size()];
            comb_[combPos_] = y;
            combPos_ = (combPos_ + 1) % comb_.size();
            return y * 0.45f;
        }
        case 7: // viento: paso de banda estrecho que sube y baja despacio
        {
            phase_ += 0.35 / sr_;
            if (phase_ >= 1.0)
                phase_ -= 1.0;
            const float sweep = 0.5f - 0.5f * float(std::cos(6.283185307179586 * phase_));
            const float f = float(2.0 * std::sin(3.14159265358979 * (350.0 * std::pow(8.0, double(sweep))) / sr_));
            low_ += f * band_;
            const float high = w * 2.0f - low_ - 0.25f * band_; // Q ~ 4
            band_ += f * high;
            return band_ * 0.84f;
        }
        default:
            return w;
        }
    }

private:
    double sr_ = 48000.0;
    int hold_ = 6, holdCount_ = 0;
    float b0_ = 0, b1_ = 0, b2_ = 0, brown_ = 0, prev_ = 0, crack_ = 0, held_ = 0, low_ = 0, band_ = 0;
    std::array<float, 256> comb_{};
    size_t combPos_ = 0;
    double phase_ = 0.0;
};

} // namespace rdw
