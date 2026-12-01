#pragma once
// Banco de tablas de ondas generado por código (no usa tablas de ningún otro synth).
// Cada cuadro tiene una versión por rango de notas (mipmap). La versión más aguda tiene
// menos armónicos, así que ninguna nota genera contenido por encima de Nyquist.
// Se construye una sola vez al cargar el plugin, nunca en el hilo de audio.
#include "Fft.h"

#include <cmath>
#include <complex>
#include <vector>

namespace rdw {

class WavetableBank
{
public:
    static constexpr int kSize = 4096;   // muestras por ciclo
    static constexpr int kFrames = 16;   // cuadros (de saw limpia a growl)
    static constexpr int kMips = 10;     // armónicos: 512, 256, ... 1
    static constexpr int kMaxHarm = 512; // armónicos en el mipmap 0

    WavetableBank() { build(); }

    // Devuelve kSize + 1 muestras (la última repite la primera para interpolar sin condicionales)
    const float* table(int frame, int mip) const noexcept
    {
        return &data_[(size_t(frame) * kMips + size_t(mip)) * (kSize + 1)];
    }

private:
    static double amplitude(int h, double morph)
    {
        // Saw (1/h) con una cresta de formante que sube y se mueve al avanzar el cuadro
        const double centre = 2.0 + 14.0 * morph;
        const double width = 1.5 + 2.0 * morph;
        const double d = (double(h) - centre) / width;
        return (1.0 / double(h)) * (1.0 + 5.0 * morph * std::exp(-d * d));
    }

    void build()
    {
        data_.assign(size_t(kFrames) * kMips * (kSize + 1), 0.0f);
        std::vector<std::complex<double>> spec(kSize);

        for (int f = 0; f < kFrames; ++f)
        {
            const double morph = double(f) / double(kFrames - 1);
            double scale = 1.0;

            for (int m = 0; m < kMips; ++m)
            {
                std::fill(spec.begin(), spec.end(), std::complex<double>(0.0, 0.0));
                const int hmax = kMaxHarm >> m;
                for (int h = 1; h <= hmax; ++h)
                {
                    const double a = amplitude(h, morph) * double(kSize) * 0.5;
                    spec[size_t(h)] = std::complex<double>(0.0, -a);
                    spec[size_t(kSize - h)] = std::complex<double>(0.0, a);
                }
                fft(spec, true);

                if (m == 0)
                {
                    double peak = 1e-12;
                    for (int i = 0; i < kSize; ++i)
                        peak = std::max(peak, std::abs(spec[size_t(i)].real()));
                    scale = 1.0 / peak; // mismo factor para todos los mipmaps del cuadro
                }

                float* t = &data_[(size_t(f) * kMips + size_t(m)) * (kSize + 1)];
                for (int i = 0; i < kSize; ++i)
                    t[i] = float(spec[size_t(i)].real() * scale);
                t[kSize] = t[0];
            }
        }
    }

    std::vector<float> data_;
};

} // namespace rdw
