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
#include <cstdint>

namespace rdw {

class WavetableBank
{
public:
    static constexpr int kSize = 4096;   // muestras por ciclo
    static constexpr int kFrames = 16;   // cuadros (de saw limpia a growl)
    static constexpr int kMips = 10;     // armónicos: 512, 256, ... 1
    static constexpr int kMaxHarm = 512; // armónicos en el mipmap 0
    static constexpr int kTables = 28;   // tablas distintas que se pueden elegir (0-15 por armónicos, 16-27 por forma de onda)
    static constexpr int kFirstWaveTable = 16;

    WavetableBank() { build(); }

    static const char* tableName(int t)
    {
        static const char* n[kTables] = {"Saw \xe2\x86\x92 Growl", "Saw \xe2\x86\x92 Square", "Vocal A-E-I-O-U", "Metal", "Pulso PWM", "Screech", "Fold", "Sine \xe2\x86\x92 Saw",
                                       "Basico Sin-Tri-Saw-Sqr", "Peine (comb)", "FM 1:1", "Filtro resonante", "Clarinete (impar-par)", "Growl doble formante", "Aleatoria", "Organo",
                                       "Sync duro (saw)", "Sync cuadrada", "Fold triangulo", "Saw saturada", "Saw torcida (warp)", "Escalera (bitcrush)",
                                       "Doble pulso", "Ring mod", "FM 1:2", "Triangulo asimetrico", "Seno torcido", "Saw FM (growl)"};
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
        if (double(n) > k + 14.0 + 3.0 * std::cbrt(k)) // mas alla del indice, J_n(k) es practicamente cero
            return 0.0;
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

    // Tablas 16-27: se definen como forma de onda real (x de 0 a 1) y se pasan a armónicos con una FFT
    static double wave(int tab, double m, double x)
    {
        const double pi = 3.14159265358979323846;
        const auto fr = [](double v) { return v - std::floor(v); };
        const auto saw = [&](double v) { return 2.0 * fr(v) - 1.0; };
        const auto tri = [&](double v) { return 4.0 * std::abs(fr(v - 0.25) - 0.5) - 1.0; };
        switch (tab)
        {
        case 16: return saw(x * (1.0 + 8.0 * m));                                   // sync duro: el esclavo sube de 1x a 9x
        case 17: return fr(x * (1.0 + 6.0 * m)) < 0.5 ? 1.0 : -1.0;                 // sync sobre cuadrada
        case 18: return std::sin(0.5 * pi * (1.0 + 8.0 * m) * tri(x));              // triangulo plegado
        case 19:
        {
            const double g = 1.0 + 30.0 * m * m;                                    // saw cada vez mas saturada
            return std::tanh(g * saw(x)) / std::tanh(g);
        }
        case 20: return saw(x + 0.35 * m * std::sin(2.0 * pi * x));                 // saw con deformacion de fase senoidal
        case 21:
        {
            const double n = 2.0 + std::round(62.0 * (1.0 - m) * (1.0 - m));        // escalones: de 64 a 2
            const double u = std::floor((0.5 * saw(x) + 0.5) * n) / std::max(n - 1.0, 1.0);
            return 2.0 * std::min(u, 1.0) - 1.0;
        }
        case 22:
        {
            const double d = 0.1 + 0.4 * m;                                         // dos pulsos estrechos, el segundo se aleja
            return (fr(x) < 0.1 ? 1.0 : 0.0) - (fr(x - d) < 0.1 ? 1.0 : 0.0);
        }
        case 23:
        {
            const double r = 1.0 + 7.0 * m, k = std::floor(r), t = r - k;           // ring mod con razon entera (mezcla entre enteros)
            return std::sin(2.0 * pi * x) * ((1.0 - t) * std::sin(2.0 * pi * k * x) + t * std::sin(2.0 * pi * (k + 1.0) * x));
        }
        case 24: return std::sin(2.0 * pi * x + 8.0 * m * std::sin(4.0 * pi * x));  // FM con razon 1:2
        case 25:
        {
            const double sk = 0.02 + 0.96 * m;                                      // triangulo que va de saw bajada a saw subida
            return 2.0 * (x < sk ? x / sk : (1.0 - x) / (1.0 - sk)) - 1.0;
        }
        case 26: return std::sin(2.0 * pi * std::pow(x, 1.0 + 3.0 * m));            // seno con la fase comprimida
        default: return saw(x + 0.5 * m * std::sin(4.0 * pi * x));                  // 27: saw con FM 1:2
        }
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
        case 8: // basico: seno -> triangulo -> sierra -> cuadrada
        {
            const double sTri = (h % 2 == 1) ? ((((h - 1) / 2) % 2 == 0) ? 1.0 : -1.0) / (dh * dh) : 0.0;
            const double sSaw = 1.0 / dh, sSqr = (h % 2 == 1) ? 1.0 / dh : 0.0, sSin = (h == 1) ? 1.0 : 0.0;
            const double x = m * 3.0;
            const int a = std::min(int(x), 2);
            const double t = x - double(a);
            const double v[4] = {sSin, sTri * 1.2337, sSaw, sSqr};
            return v[a] + (v[a + 1] - v[a]) * t;
        }
        case 9: // peine: la saw con muescas que barren
            return (1.0 / dh) * (0.08 + 0.92 * std::abs(std::cos(pi * dh * (0.01 + 0.09 * m))));
        case 10: // FM 1:1: indice creciente (bandas laterales de Bessel)
        {
            const double k = 0.1 + 9.0 * m;
            const double up = besselJ(h + 1, k);
            return besselJ(h - 1, k) + ((h % 2 == 1) ? up : -up);
        }
        case 11: // filtro paso bajo resonante barriendo sobre una saw
        {
            const double c = 2.0 + 70.0 * m * m, q = 6.0;
            const double r = dh / c;
            const double mag = 1.0 / std::sqrt((1.0 - r * r) * (1.0 - r * r) + (r / q) * (r / q));
            return (1.0 / dh) * mag;
        }
        case 12: // clarinete: solo impares, los pares entran poco a poco
            return (1.0 / dh) * ((h % 2 == 1) ? 1.0 : 1.3 * m * m);
        case 13: // growl: dos formantes que se cruzan
        {
            const double c1 = 3.0 + 22.0 * m, c2 = 34.0 - 26.0 * m;
            const double d1 = (dh - c1) / 1.8, d2 = (dh - c2) / 2.6;
            return std::pow(dh, -0.9) * (0.2 + 4.0 * std::exp(-d1 * d1) + 3.0 * std::exp(-d2 * d2));
        }
        case 14: // aleatoria: mezcla entre juegos de armonicos al azar (siempre los mismos)
        {
            const auto rnd = [](int set, int hh) {
                uint32_t x = uint32_t(set) * 2654435761u + uint32_t(hh) * 40503u + 977u;
                x ^= x >> 15;
                x *= 2246822519u;
                x ^= x >> 13;
                return double(x & 0xffff) / 65535.0;
            };
            const double x = m * 3.0;
            const int a = std::min(int(x), 2);
            const double t = x - double(a);
            const double u = rnd(a, h) * (1.0 - t) + rnd(a + 1, h) * t;
            return (1.0 / std::pow(dh, 0.85)) * (0.1 + 1.6 * u * u);
        }
        case 15: // organo: barras de armonicos 1 2 3 4 6 8 10 12 16
        {
            static const int bars[9] = {1, 2, 3, 4, 6, 8, 10, 12, 16};
            for (int i = 0; i < 9; ++i)
                if (bars[i] == h)
                {
                    const double w = 0.5 + 0.5 * std::sin(2.0 * pi * (m * 1.5 + double(i) * 0.17));
                    return (i == 0 ? 1.0 : 0.15 + 0.85 * w) * (i < 3 ? 1.0 : 0.7);
                }
            return 0.0;
        }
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
        constexpr int kN = 16384; // la forma de onda se muestrea con 4x de margen antes de pasarla a armónicos
        std::vector<std::complex<double>> big(kN);
        std::vector<std::complex<double>> coef(size_t(kMaxHarm) + 1);

        for (int tab = 0; tab < kTables; ++tab)
            for (int f = 0; f < kFrames; ++f)
            {
                const double morph = double(f) / double(kFrames - 1);
                double scale = 1.0;

                // Coeficientes de cada armónico (en la escala que usa la FFT inversa de kSize)
                if (tab < kFirstWaveTable)
                {
                    for (int h = 1; h <= kMaxHarm; ++h)
                    {
                        const double a = amplitude(tab, h, morph) * double(kSize) * 0.5;
                        coef[size_t(h)] = std::complex<double>(0.0, -a) * std::polar(1.0, phaseOf(tab, h, morph));
                    }
                }
                else
                {
                    for (int i = 0; i < kN; ++i)
                        big[size_t(i)] = std::complex<double>(wave(tab, morph, double(i) / double(kN)), 0.0);
                    fft(big, false);
                    for (int h = 1; h <= kMaxHarm; ++h)
                        coef[size_t(h)] = big[size_t(h)] * (double(kSize) / double(kN));
                }

                for (int m = 0; m < kMips; ++m)
                {
                    std::fill(spec.begin(), spec.end(), std::complex<double>(0.0, 0.0));
                    const int hmax = kMaxHarm >> m;
                    for (int h = 1; h <= hmax; ++h)
                    {
                        spec[size_t(h)] = coef[size_t(h)];
                        spec[size_t(kSize - h)] = std::conj(coef[size_t(h)]);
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
