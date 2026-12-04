#pragma once
// Formas de onda del oscilador Sub (como las del Sub de Serum y Vital). Las formas con saltos usan polyBLEP
// para no generar alias. ph: fase 0..1, dt: incremento de fase por muestra (0 para dibujar).
#include <cmath>

namespace rdw {

constexpr int kSubShapes = 8;

inline const char* subShapeName(int s) noexcept
{
    static const char* n[kSubShapes] = {"Seno", "Triangulo", "Sierra", "Cuadrada", "Pulso 25%", "Medio seno", "Cuadrada suave", "Seno + octava"};
    return n[s < 0 ? 0 : (s >= kSubShapes ? kSubShapes - 1 : s)];
}

inline double subBlep(double t, double dt) noexcept
{
    if (dt <= 0.0)
        return 0.0;
    if (t < dt)
    {
        const double x = t / dt;
        return x + x - x * x - 1.0;
    }
    if (t > 1.0 - dt)
    {
        const double x = (t - 1.0) / dt;
        return x * x + x + x + 1.0;
    }
    return 0.0;
}

inline float subWave(int shape, double ph, double dt) noexcept
{
    constexpr double twoPi = 6.283185307179586;
    const auto fr = [](double x) { return x - std::floor(x); };
    switch (shape)
    {
    case 1: // triangulo (empieza en 0 y sube, como el seno)
        return float(ph < 0.25 ? 4.0 * ph : (ph < 0.75 ? 2.0 - 4.0 * ph : 4.0 * ph - 4.0));
    case 2: // sierra: sube de -1 a 1 y cae; cruza por cero en ph = 0
    {
        const double t = fr(ph + 0.5);
        return float(0.85 * (2.0 * t - 1.0 - subBlep(t, dt)));
    }
    case 3: // cuadrada
    {
        const double v = (ph < 0.5 ? 1.0 : -1.0) + subBlep(ph, dt) - subBlep(fr(ph + 0.5), dt);
        return float(0.75 * v);
    }
    case 4: // pulso al 25 %, sin componente continua
    {
        const double v = (ph < 0.25 ? 1.0 : -1.0) + subBlep(ph, dt) - subBlep(fr(ph + 0.75), dt);
        return float(0.7 * (v + 0.5));
    }
    case 5: // medio seno (rectificado, sin continua)
        return float((std::abs(std::sin(twoPi * ph)) - 0.6366197723675814) * 1.5707963267948966);
    case 6: // cuadrada suave: seno empujado hacia los extremos
        return float(std::tanh(3.0 * std::sin(twoPi * ph)) / std::tanh(3.0));
    case 7: // seno con su octava
        return float(0.72 * std::sin(twoPi * ph) + 0.36 * std::sin(2.0 * twoPi * ph));
    default:
        return float(std::sin(twoPi * ph));
    }
}

} // namespace rdw
