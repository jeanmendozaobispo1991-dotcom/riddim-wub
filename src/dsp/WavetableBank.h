#pragma once
// Banco de tablas de ondas generado por código (no usa tablas de ningún otro synth).
// Cada cuadro tiene una versión por rango de notas (mipmap). La versión más aguda tiene
// menos armónicos, así que ninguna nota genera contenido por encima de Nyquist.
// Se construye una sola vez al cargar el plugin, nunca en el hilo de audio.
#include "Fft.h"

#include <cmath>
#include <complex>
#include <vector>
#include <algorithm>

namespace rdw {

class WavetableBank
{
public:
    static constexpr int kSize = 4096;   // muestras por ciclo
    static constexpr int kFrames = 16;   // cuadros (de saw limpia a growl)
    static constexpr int kMips = 10;     // armónicos: 512, 256, ... 1
    static constexpr int kMaxHarm = 512; // armónicos en el mipmap 0
    static constexpr int kTables = 8;    // tablas distintas que se pueden elegir

    WavetableBank() { build(); }

    static const char* tableName(int t)
    {
        static const char* n[kTables] = {"Saw \xe2\x86\x92 Growl", "Saw \xe2\x86\x92 Square", "Vocal A-E-I-O-U", "Metal", "Pulso PWM", "Screech", "Fold", "Sine \xe2\x86\x92 Saw"};
        return n[std::clamp(t, 0, kTables - 1)];
    }

    // Devuelve kSize + 1 muestras (la última repite la primera para interpolar sin condicionales)
    const float* table(int tab, int frame, int mip) const noexcept
    {
        return &data_[((size_t(tab) * kFrames + size_t(frame)) * kMips + size_t(mip)) * (kSize + 1)];
    }
    const float* table(int frame, int mip) const noexcept { return table(0, frame, mip); }

private:
    // Bessel J_n(k) por integración numérica (solo se usa al construir las tablas)
    static double besselJ(int n, double k)
    {
        const int steps = 512;
        double sum = 0.0;
        for (int i = 0; i < steps; ++i)
        {
            const double tau = (double(i) + 0.5) * 3.14159265358979323846 / double(steps);
            sum += std::cos(double(n) * tau - k * std::sin(tau));
        }
        return sum / double(steps);
    }

    // Fase del armónico h (radianes, sobre un seno). Solo el pulso la usa: así queda un pulso de verdad
    static double phaseOf(int tab, int h, double m)
    {
        if (tab == 4)
            return 1.5707963267948966 - 3.14159265358979323846 * double(h) * (0.5 - 0.47 * m);
        return 0.0;
    }

    // Amplitud del armónico h (con signo) para la tabla `tab` en la posición `m` (0..1)
    static double amplitude(int tab, int h, double m)
    {
        const double dh = double(h);
        const double pi = 3.14159265358979323846;
        switch (tab)
        {
        case 1: // saw -> cuadrada: los armónicos pares se apagan
            return (1.0 / dh) * ((h % 2 == 0) ? (1.0 - m) : 1.0);
        case 2: // vocales: A E I O U (dos formantes por vocal, en unidades de armónico)
        {
            static const double f1[5] = {6.0, 4.0, 2.5, 4.5, 2.5};
            static const double f2[5] = {11.0, 18.0, 28.0, 8.0, 7.0};
            const double x = m * 4.0;
            const int a = std::min(int(x), 3);
            const double t = x - double(a);
            const double c1 = f1[a] + (f1[a + 1] - f1[a]) * t, c2 = f2[a] + (f2[a + 1] - f2[a]) * t;
            const double d1 = (dh - c1) / 1.4, d2 = (dh - c2) / (0.25 * c2 + 1.0);
            return (1.0 / dh) * (0.15 + 3.0 * std::exp(-d1 * d1) + 2.0 * std::exp(-d2 * d2));
        }
        case 3: // metal: se refuerzan los múltiplos de k (k sube con la posición)
        {
            const int k = 2 + int(m * 7.0 + 0.5);
            return (1.0 / std::sqrt(dh)) * ((h % k == 0) ? 2.2 : 0.35);
        }
        case 4: // pulso: el ancho va de 50 % a 3 %
        {
            const double d = 0.5 - 0.47 * m;
            return std::sin(pi * dh * d) / dh;
        }
        case 5: // screech: cresta aguda y estrecha que sube
        {
            const double c = 4.0 + 60.0 * m, d = (dh - c) / 2.5;
            return std::pow(dh, -0.8) * (0.3 + 6.0 * std::exp(-d * d));
        }
        case 6: // fold: seno plegado con intensidad creciente
        {
            if (h % 2 == 0)
                return 0.0;
            return besselJ(h, 0.05 + 7.0 * m);
        }
        case 7: // seno -> saw: los armónicos aparecen poco a poco
            return (1.0 / dh) * std::exp(-(dh - 1.0) * (1.0 - m) * 3.0);
        default: // 0: saw con una cresta de formante que sube y se mueve
        {
            const double centre = 2.0 + 14.0 * m, width = 1.5 + 2.0 * m;
            const double d = (dh - centre) / width;
            return (1.0 / dh) * (1.0 + 5.0 * m * std::exp(-d * d));
        }
        }
    }

    void build()
    {
        data_.assign(size_t(kTables) * kFrames * kMips * (kSize + 1), 0.0f);
        std::vector<std::complex<double>> spec(kSize);

        for (int tab = 0; tab < kTables; ++tab)
            for (int f = 0; f < kFrames; ++f)
            {
                const double morph = double(f) / double(kFrames - 1);
                double scale = 1.0;
                std::vector<double> amp(size_t(kMaxHarm) + 1, 0.0);
                for (int h = 1; h <= kMaxHarm; ++h)
                    amp[size_t(h)] = amplitude(tab, h, morph);

                for (int m = 0; m < kMips; ++m)
                {
                    std::fill(spec.begin(), spec.end(), std::complex<double>(0.0, 0.0));
                    const int hmax = kMaxHarm >> m;
                    for (int h = 1; h <= hmax; ++h)
                    {
                        const double a = amp[size_t(h)] * double(kSize) * 0.5;
                        const std::complex<double> c = std::complex<double>(0.0, -a) * std::polar(1.0, phaseOf(tab, h, morph));
                        spec[size_t(h)] = c;
                        spec[size_t(kSize - h)] = std::conj(c);
                    }
                    fft(spec, true);

                    if (m == 0)
                    {
                        double peak = 1e-12;
                        for (int i = 0; i < kSize; ++i)
                            peak = std::max(peak, std::abs(spec[size_t(i)].real()));
                        scale = 1.0 / peak; // mismo factor para todos los mipmaps del cuadro
                    }

                    float* t = const_cast<float*>(table(tab, f, m));
                    for (int i = 0; i < kSize; ++i)
                        t[i] = float(spec[size_t(i)].real() * scale);
                    t[kSize] = t[0];
                }
            }
    }

    std::vector<float> data_;
};

} // namespace rdw
