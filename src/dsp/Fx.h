#pragma once
// Rack de 10 efectos en cadena (orden configurable). Cada efecto apagado se salta por completo.
// Las colas (delay, reverb) dejan de procesarse cuando llevan 8 s sin señal de entrada.
// Todo se reserva en prepare(); process() no reserva memoria ni usa bloqueos.
#include "Filter.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace rdw {

struct FxParams
{
    struct Dist { bool on = false; int mode = 1; float drive = 0.3f, mix = 1.0f; } dist;           // 0 Fold 1 Soft 2 Hard
    struct Ott { bool on = false; float depth = 0.5f, time = 0.5f, mix = 1.0f; } ott;
    struct Eq { bool on = false; float low = 0.0f, mid = 0.0f, midFreq = 1000.0f, high = 0.0f; } eq; // dB
    struct Flt { bool on = false; int type = kLowpass; float cutoff = 8000.0f, res = 0.2f, mix = 1.0f; } flt;
    struct Shift { bool on = false; float hz = 0.0f, mix = 1.0f; } shift;
    struct Chorus { bool on = false; float rate = 0.6f, depth = 0.5f, mix = 0.5f; } chorus;
    struct Flanger { bool on = false; float rate = 0.3f, depth = 0.6f, fb = 0.5f, mix = 0.5f; } flanger;
    struct Phaser { bool on = false; float rate = 0.4f, depth = 0.7f, fb = 0.4f, mix = 0.5f; } phaser;
    struct Delay { bool on = false; int div = 3; float fb = 0.4f, mix = 0.3f; bool ping = false; } delay;
    struct Reverb { bool on = false; float size = 0.5f, damp = 0.5f, mix = 0.25f; } reverb;
    std::array<int, 10> order{{0, 1, 2, 3, 4, 5, 6, 7, 8, 9}};
};

namespace fxdetail {

// Valor que se acerca linealmente a su destino durante un bloque (sin escalones)
struct Slew
{
    float cur = 0.0f, tgt = 0.0f, d = 0.0f;
    void set(float t) noexcept { tgt = t; }
    void snap(float t) noexcept { cur = tgt = t; }
    void begin(int n) noexcept { d = (tgt - cur) / float(std::max(n, 1)); }
    float next() noexcept
    {
        cur += d;
        return cur;
    }
    void end() noexcept { cur = tgt; }
};

inline double foldG(double x) noexcept
{
    const double k = std::floor((x + 1.0) * 0.5), t = x - 2.0 * k;
    return (static_cast<long long>(k) & 1) ? -t : t;
}
inline double foldF(double x) noexcept
{
    const double k = std::floor((x + 1.0) * 0.5), t = x - 2.0 * k;
    const bool odd = (static_cast<long long>(k) & 1) != 0;
    return (odd ? -0.5 : 0.5) * t * t + (odd ? 1.0 : 0.0);
}
inline double clipG(double x) noexcept { return std::clamp(x, -1.0, 1.0); }
inline double clipF(double x) noexcept { return std::abs(x) <= 1.0 ? 0.5 * x * x : std::abs(x) - 0.5; }

struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    float tick(float x) noexcept
    {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return float(y);
    }
    void reset() noexcept { z1 = z2 = 0.0; }
    void set(double B0, double B1, double B2, double A0, double A1, double A2) noexcept
    {
        b0 = B0 / A0;
        b1 = B1 / A0;
        b2 = B2 / A0;
        a1 = A1 / A0;
        a2 = A2 / A0;
    }
    void peaking(double sr, double f, double q, double db) noexcept
    {
        const double A = std::pow(10.0, db / 40.0), w = 2.0 * kPi * f / sr, al = std::sin(w) / (2.0 * q), c = std::cos(w);
        set(1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
    }
    void lowShelf(double sr, double f, double db) noexcept
    {
        const double A = std::pow(10.0, db / 40.0), w = 2.0 * kPi * f / sr, c = std::cos(w), s = std::sin(w);
        const double al = s / 2.0 * std::sqrt(2.0), sq = 2.0 * std::sqrt(A) * al;
        set(A * ((A + 1) - (A - 1) * c + sq), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - sq),
            (A + 1) + (A - 1) * c + sq, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - sq);
    }
    void highShelf(double sr, double f, double db) noexcept
    {
        const double A = std::pow(10.0, db / 40.0), w = 2.0 * kPi * f / sr, c = std::cos(w), s = std::sin(w);
        const double al = s / 2.0 * std::sqrt(2.0), sq = 2.0 * std::sqrt(A) * al;
        set(A * ((A + 1) + (A - 1) * c + sq), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - sq),
            (A + 1) - (A - 1) * c + sq, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - sq);
    }
};

// Pasa-bajos de variable de estado (para los cruces del OTT)
struct LpSvf
{
    float ic1 = 0, ic2 = 0, a1 = 0, a2 = 0, a3 = 0, k = 1.4142f;
    void set(double fc, double sr) noexcept
    {
        const double g = std::tan(kPi * std::min(fc, 0.45 * sr) / sr), kk = 1.4142135623730951;
        k = float(kk);
        const double A1 = 1.0 / (1.0 + g * (g + kk));
        a1 = float(A1);
        a2 = float(g * A1);
        a3 = float(g * g * A1);
    }
    float lp(float x) noexcept
    {
        const float v3 = x - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2 * v1 - ic1;
        ic2 = 2 * v2 - ic2;
        return v2;
    }
    void reset() noexcept { ic1 = ic2 = 0; }
};

struct DelayLine
{
    std::vector<float> buf;
    size_t w = 0;
    void prepare(size_t n) { buf.assign(n + 4, 0.0f); w = 0; }
    void clear() noexcept { std::fill(buf.begin(), buf.end(), 0.0f); w = 0; }
    void push(float x) noexcept
    {
        buf[w] = std::isfinite(x) ? x : 0.0f;
        if (++w >= buf.size())
            w = 0;
    }
    // d muestras atrás (d >= 1), interpolación lineal
    float read(float d) const noexcept
    {
        const size_t sz = buf.size();
        d = std::clamp(d, 1.0f, float(sz - 3));
        const int di = int(d);
        const float f = d - float(di);
        const size_t i0 = (w + sz - size_t(di)) % sz, i1 = (i0 + sz - 1) % sz;
        return buf[i0] + (buf[i1] - buf[i0]) * f;
    }
};

} // namespace fxdetail

// ------------------------------------------------------------------ 1 Distorsión
class Distortion
{
public:
    void set(const FxParams::Dist& p) noexcept
    {
        p_ = p;
        drive_.set(1.0f + p.drive * 29.0f);
        mix_.set(p.mix);
    }
    void reset() noexcept { st_ = {}; }
    void process(float* l, float* r, int n) noexcept
    {
        float* io[2] = {l, r};
        drive_.begin(n);
        mix_.begin(n);
        for (int i = 0; i < n; ++i)
        {
            const float g = drive_.next(), m = mix_.next();
            for (int ch = 0; ch < 2; ++ch)
            {
                const float in = io[ch][i];
                const double x = double(in) * double(g);
                double y;
                auto& s = st_[size_t(ch)];
                const double d = x - s.x1;
                switch (p_.mode)
                {
                case 0:
                {
                    const double F = fxdetail::foldF(x);
                    y = std::abs(d) < 1.0e-5 ? fxdetail::foldG(0.5 * (x + s.x1)) : (F - s.f1) / d;
                    s.f1 = F;
                    break;
                }
                case 2:
                {
                    const double F = fxdetail::clipF(x);
                    y = std::abs(d) < 1.0e-5 ? fxdetail::clipG(0.5 * (x + s.x1)) : (F - s.f1) / d;
                    s.f1 = F;
                    break;
                }
                default:
                {
                    const double F = lnCosh(x);
                    y = std::abs(d) < 1.0e-5 ? std::tanh(0.5 * (x + s.x1)) : (F - s.f1) / d;
                    s.f1 = F;
                    break;
                }
                }
                s.x1 = x;
                io[ch][i] = in * (1.0f - m) + float(y) * m;
            }
        }
        drive_.end();
        mix_.end();
    }

private:
    struct S { double x1 = 0.0, f1 = 0.0; };
    FxParams::Dist p_;
    fxdetail::Slew drive_, mix_;
    std::array<S, 2> st_{};
};

// ------------------------------------------------------------------ 2 OTT (compresión multibanda arriba y abajo)
class Ott
{
public:
    void prepare(double sr) noexcept
    {
        sr_ = sr;
        for (auto& c : xo_)
        {
            c[0].set(120.0, sr);
            c[1].set(2500.0, sr);
        }
        reset();
    }
    void set(const FxParams::Ott& p) noexcept
    {
        p_ = p;
        const double t = std::clamp(p.time, 0.0f, 1.0f);
        att_ = float(1.0 - std::exp(-1.0 / ((2.0 + 18.0 * t) * 0.001 * sr_)));
        rel_ = float(1.0 - std::exp(-1.0 / ((40.0 + 300.0 * t) * 0.001 * sr_)));
        mix_.set(p.mix);
    }
    void reset() noexcept
    {
        for (auto& c : xo_)
            for (auto& s : c)
                s.reset();
        env_.fill(0.0f);
        gain_.fill(1.0f);
    }
    void process(float* l, float* r, int n) noexcept
    {
        float* io[2] = {l, r};
        mix_.begin(n);
        const float depth = std::clamp(p_.depth, 0.0f, 1.0f);
        for (int i = 0; i < n; ++i)
        {
            float band[2][3];
            for (int ch = 0; ch < 2; ++ch)
            {
                const float x = io[ch][i];
                const float lo = xo_[size_t(ch)][0].lp(x), lm = xo_[size_t(ch)][1].lp(x);
                band[ch][0] = lo;
                band[ch][1] = lm - lo;
                band[ch][2] = x - lm;
            }
            if ((counter_++ & 3) == 0)
                for (int b = 0; b < 3; ++b)
                {
                    const float db = 20.0f * std::log10(env_[size_t(b)] + 1.0e-5f);
                    float g = 0.0f;
                    if (db > -14.0f)
                        g = -(db + 14.0f) * 0.75f;
                    else if (db < -38.0f)
                        g = std::min((-38.0f - db) * 0.6f, 24.0f);
                    gain_[size_t(b)] = std::pow(10.0f, (g * depth + 4.0f * depth) * 0.05f);
                }
            const float m = mix_.next();
            for (int b = 0; b < 3; ++b)
            {
                const float a = std::max(std::abs(band[0][b]), std::abs(band[1][b]));
                float& e = env_[size_t(b)];
                e += (a > e ? att_ : rel_) * (a - e);
            }
            for (int ch = 0; ch < 2; ++ch)
            {
                float y = 0.0f;
                for (int b = 0; b < 3; ++b)
                    y += band[ch][b] * gain_[size_t(b)];
                io[ch][i] = io[ch][i] * (1.0f - m) + y * m;
            }
        }
        mix_.end();
    }

private:
    double sr_ = 48000.0;
    FxParams::Ott p_;
    float att_ = 0.01f, rel_ = 0.001f;
    int counter_ = 0;
    fxdetail::Slew mix_;
    std::array<std::array<fxdetail::LpSvf, 2>, 2> xo_{};
    std::array<float, 3> env_{}, gain_{{1.0f, 1.0f, 1.0f}};
};

// ------------------------------------------------------------------ 3 EQ
class Eq
{
public:
    void prepare(double sr) noexcept { sr_ = sr; }
    void set(const FxParams::Eq& p) noexcept
    {
        if (p.low != p_.low || p.mid != p_.mid || p.midFreq != p_.midFreq || p.high != p_.high || !init_)
        {
            for (int ch = 0; ch < 2; ++ch)
            {
                bq_[size_t(ch)][0].lowShelf(sr_, 120.0, double(p.low));
                bq_[size_t(ch)][1].peaking(sr_, std::clamp(double(p.midFreq), 100.0, 0.45 * sr_), 0.9, double(p.mid));
                bq_[size_t(ch)][2].highShelf(sr_, std::min(6000.0, 0.45 * sr_), double(p.high));
            }
            init_ = true;
        }
        p_ = p;
    }
    void reset() noexcept
    {
        for (auto& c : bq_)
            for (auto& b : c)
                b.reset();
    }
    void process(float* l, float* r, int n) noexcept
    {
        float* io[2] = {l, r};
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < n; ++i)
            {
                float x = io[ch][i];
                for (auto& b : bq_[size_t(ch)])
                    x = b.tick(x);
                io[ch][i] = x;
            }
    }

private:
    double sr_ = 48000.0;
    bool init_ = false;
    FxParams::Eq p_{};
    std::array<std::array<fxdetail::Biquad, 3>, 2> bq_{};
};

// ------------------------------------------------------------------ 5 Shift (desplazador de frecuencia, Bode)
class Shifter
{
public:
    void prepare(double sr) noexcept
    {
        sr_ = sr;
        static constexpr double a1[4] = {0.6923878, 0.9360654322959, 0.9882295226860, 0.9987488452737};
        static constexpr double a2[4] = {0.4021921162426, 0.8561710882420, 0.9722909545651, 0.9952884791278};
        for (auto& c : ch_)
            for (int i = 0; i < 4; ++i)
            {
                c.p1[i].a2 = a1[i] * a1[i];
                c.p2[i].a2 = a2[i] * a2[i];
            }
        reset();
    }
    void set(const FxParams::Shift& p) noexcept
    {
        p_ = p;
        mix_.set(p.mix);
    }
    void reset() noexcept
    {
        for (auto& c : ch_)
        {
            for (auto& s : c.p1)
                s.clear();
            for (auto& s : c.p2)
                s.clear();
            c.d1 = 0.0;
        }
    }
    void process(float* l, float* r, int n) noexcept
    {
        float* io[2] = {l, r};
        const double w = 2.0 * kPi * double(p_.hz) / sr_;
        mix_.begin(n);
        for (int i = 0; i < n; ++i)
        {
            const double c = std::cos(phase_), s = std::sin(phase_);
            phase_ += w;
            if (phase_ > kPi)
                phase_ -= 2.0 * kPi;
            else if (phase_ < -kPi)
                phase_ += 2.0 * kPi;
            const float m = mix_.next();
            for (int k = 0; k < 2; ++k)
            {
                double I, Q;
                ch_[size_t(k)].tick(double(io[k][i]), I, Q);
                const float y = float(I * c + Q * s);
                io[k][i] = io[k][i] * (1.0f - m) + y * m;
            }
        }
        mix_.end();
    }

private:
    struct Ap
    {
        double a2 = 0, x1 = 0, x2 = 0, y1 = 0, y2 = 0;
        void clear() noexcept { x1 = x2 = y1 = y2 = 0.0; }
        double tick(double x) noexcept
        {
            const double y = a2 * (x + y2) - x2;
            x2 = x1;
            x1 = x;
            y2 = y1;
            y1 = y;
            return y;
        }
    };
    struct Chan
    {
        std::array<Ap, 4> p1, p2;
        double d1 = 0.0;
        void tick(double x, double& I, double& Q) noexcept
        {
            // La rama 1 lleva un retardo de una muestra (medido: 49 dB de rechazo de la banda opuesta)
            double a = d1;
            d1 = x;
            for (auto& s : p1)
                a = s.tick(a);
            double b = x;
            for (auto& s : p2)
                b = s.tick(b);
            I = a;
            Q = b;
        }
    };
    double sr_ = 48000.0, phase_ = 0.0;
    FxParams::Shift p_;
    fxdetail::Slew mix_;
    std::array<Chan, 2> ch_{};
};

// ------------------------------------------------------------------ 6 Chorus
class Chorus
{
public:
    void prepare(double sr)
    {
        sr_ = sr;
        for (auto& d : dl_)
            d.prepare(size_t(0.06 * sr) + 8);
        reset();
    }
    void set(const FxParams::Chorus& p) noexcept
    {
        p_ = p;
        mix_.set(p.mix);
    }
    void reset() noexcept
    {
        for (auto& d : dl_)
            d.clear();
    }
    void process(float* l, float* r, int n) noexcept
    {
        float* io[2] = {l, r};
        const double inc = double(0.05f + p_.rate * 4.0f) / sr_;
        mix_.begin(n);
        for (int i = 0; i < n; ++i)
        {
            phase_ += inc;
            phase_ -= std::floor(phase_);
            const float m = mix_.next();
            for (int ch = 0; ch < 2; ++ch)
            {
                const double ph = phase_ + 0.25 * ch;
                const float a = float(std::sin(2.0 * kPi * ph)), b = float(std::sin(2.0 * kPi * (ph + 0.5)));
                const float d1 = float((0.012 + 0.005 * double(p_.depth) * a) * sr_);
                const float d2 = float((0.017 + 0.005 * double(p_.depth) * b) * sr_);
                const float wet = 0.5f * (dl_[size_t(ch)].read(d1) + dl_[size_t(ch)].read(d2));
                dl_[size_t(ch)].push(io[ch][i]);
                io[ch][i] = io[ch][i] * (1.0f - m) + wet * m;
            }
        }
        mix_.end();
    }

private:
    double sr_ = 48000.0, phase_ = 0.0;
    FxParams::Chorus p_;
    fxdetail::Slew mix_;
    std::array<fxdetail::DelayLine, 2> dl_;
};

// ------------------------------------------------------------------ 7 Flanger
class Flanger
{
public:
    void prepare(double sr)
    {
        sr_ = sr;
        for (auto& d : dl_)
            d.prepare(size_t(0.02 * sr) + 8);
        reset();
    }
    void set(const FxParams::Flanger& p) noexcept
    {
        p_ = p;
        mix_.set(p.mix);
    }
    void reset() noexcept
    {
        for (auto& d : dl_)
            d.clear();
        fbs_ = {};
    }
    void process(float* l, float* r, int n) noexcept
    {
        float* io[2] = {l, r};
        const double inc = double(0.02f + p_.rate * 3.0f) / sr_;
        const float fb = std::clamp(p_.fb, 0.0f, 0.95f);
        mix_.begin(n);
        for (int i = 0; i < n; ++i)
        {
            phase_ += inc;
            phase_ -= std::floor(phase_);
            const float m = mix_.next();
            for (int ch = 0; ch < 2; ++ch)
            {
                const double lfo = 0.5 + 0.5 * std::sin(2.0 * kPi * (phase_ + 0.25 * ch));
                const float d = float((0.0005 + 0.0035 * double(p_.depth) * lfo) * sr_);
                const float wet = dl_[size_t(ch)].read(d);
                dl_[size_t(ch)].push(io[ch][i] + fb * fbs_[size_t(ch)]);
                fbs_[size_t(ch)] = wet;
                io[ch][i] = io[ch][i] * (1.0f - m) + wet * m;
            }
        }
        mix_.end();
    }

private:
    double sr_ = 48000.0, phase_ = 0.0;
    FxParams::Flanger p_;
    fxdetail::Slew mix_;
    std::array<fxdetail::DelayLine, 2> dl_;
    std::array<float, 2> fbs_{};
};

// ------------------------------------------------------------------ 8 Phaser
class Phaser
{
public:
    void prepare(double sr) noexcept
    {
        sr_ = sr;
        reset();
    }
    void set(const FxParams::Phaser& p) noexcept
    {
        p_ = p;
        mix_.set(p.mix);
    }
    void reset() noexcept
    {
        z_ = {};
        fbs_ = {};
    }
    void process(float* l, float* r, int n) noexcept
    {
        float* io[2] = {l, r};
        const double inc = double(0.02f + p_.rate * 4.0f) / sr_;
        const float fb = std::clamp(p_.fb, 0.0f, 0.95f);
        mix_.begin(n);
        for (int i = 0; i < n; ++i)
        {
            if ((i & 7) == 0)
            {
                phase_ += inc * 8.0;
                phase_ -= std::floor(phase_);
                for (int ch = 0; ch < 2; ++ch)
                {
                    const double lfo = std::sin(2.0 * kPi * (phase_ + 0.125 * ch)); // -1..1
                    const double f = std::exp(std::log(800.0) + double(p_.depth) * 1.6 * lfo);
                    const double t = std::tan(kPi * std::min(f, 0.45 * sr_) / sr_);
                    coef_[size_t(ch)] = float((t - 1.0) / (t + 1.0));
                }
            }
            const float m = mix_.next();
            for (int ch = 0; ch < 2; ++ch)
            {
                float x = io[ch][i] + fb * fbs_[size_t(ch)];
                for (int s = 0; s < 6; ++s)
                {
                    const float y = coef_[size_t(ch)] * x + z_[size_t(ch)][size_t(s)];
                    z_[size_t(ch)][size_t(s)] = x - coef_[size_t(ch)] * y;
                    x = y;
                }
                if (!std::isfinite(x))
                    x = 0.0f;
                fbs_[size_t(ch)] = x;
                io[ch][i] = io[ch][i] * (1.0f - m) + x * m;
            }
        }
        mix_.end();
    }

private:
    double sr_ = 48000.0, phase_ = 0.0;
    FxParams::Phaser p_;
    fxdetail::Slew mix_;
    std::array<float, 2> coef_{{0.0f, 0.0f}}, fbs_{};
    std::array<std::array<float, 6>, 2> z_{};
};

// ------------------------------------------------------------------ 9 Delay sincronizado
class Delay
{
public:
    void prepare(double sr)
    {
        sr_ = sr;
        for (auto& d : dl_)
            d.prepare(size_t(6.6 * sr));
        reset();
    }
    void set(const FxParams::Delay& p, double bpm) noexcept
    {
        p_ = p;
        static constexpr double beats[7] = {0.25, 0.5, 0.75, 1.0, 1.5, 2.0, 4.0};
        const double secs = beats[std::clamp(p.div, 0, 6)] * 60.0 / std::max(bpm, 20.0);
        target_ = float(std::min(secs * sr_, 6.5 * sr_));
        mix_.set(p.mix);
    }
    void reset() noexcept
    {
        for (auto& d : dl_)
            d.clear();
        lp_ = {};
        cur_ = target_;
    }
    void process(float* l, float* r, int n) noexcept
    {
        float* io[2] = {l, r};
        const float fb = std::clamp(p_.fb, 0.0f, 0.95f);
        const float lpc = float(1.0 - std::exp(-2.0 * kPi * 5000.0 / sr_));
        mix_.begin(n);
        for (int i = 0; i < n; ++i)
        {
            cur_ += (target_ - cur_) * 0.0005f;
            const float m = mix_.next();
            const float wl = dl_[0].read(cur_), wr = dl_[1].read(cur_);
            const float in0 = io[0][i], in1 = io[1][i];
            float fl = p_.ping ? wr : wl, fr = p_.ping ? wl : wr;
            lp_[0] += lpc * (fl - lp_[0]);
            lp_[1] += lpc * (fr - lp_[1]);
            const float src0 = p_.ping ? 0.5f * (in0 + in1) : in0, src1 = p_.ping ? 0.0f : in1;
            dl_[0].push(src0 + fb * lp_[0]);
            dl_[1].push(src1 + fb * lp_[1]);
            io[0][i] = in0 + wl * m;
            io[1][i] = in1 + wr * m;
        }
        mix_.end();
    }

private:
    double sr_ = 48000.0;
    FxParams::Delay p_;
    float target_ = 24000.0f, cur_ = 24000.0f;
    fxdetail::Slew mix_;
    std::array<fxdetail::DelayLine, 2> dl_;
    std::array<float, 2> lp_{};
};

// ------------------------------------------------------------------ 10 Reverb (estilo Freeverb)
class Reverb
{
public:
    void prepare(double sr)
    {
        static constexpr int combT[8] = {1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617};
        static constexpr int apT[4] = {556, 441, 341, 225};
        const double s = sr / 44100.0;
        for (int ch = 0; ch < 2; ++ch)
        {
            const int spread = ch * int(23 * s);
            for (int i = 0; i < 8; ++i)
                comb_[size_t(ch)][size_t(i)].buf.assign(size_t(combT[i] * s) + size_t(spread) + 1, 0.0f);
            for (int i = 0; i < 4; ++i)
                ap_[size_t(ch)][size_t(i)].buf.assign(size_t(apT[i] * s) + size_t(spread) + 1, 0.0f);
        }
        reset();
    }
    void set(const FxParams::Reverb& p) noexcept
    {
        p_ = p;
        mix_.set(p.mix);
    }
    void reset() noexcept
    {
        for (auto& c : comb_)
            for (auto& x : c)
            {
                std::fill(x.buf.begin(), x.buf.end(), 0.0f);
                x.idx = 0;
                x.store = 0.0f;
            }
        for (auto& c : ap_)
            for (auto& x : c)
            {
                std::fill(x.buf.begin(), x.buf.end(), 0.0f);
                x.idx = 0;
            }
    }
    void process(float* l, float* r, int n) noexcept
    {
        float* io[2] = {l, r};
        const float fb = 0.7f + 0.28f * std::clamp(p_.size, 0.0f, 1.0f);
        const float damp = 0.6f * std::clamp(p_.damp, 0.0f, 1.0f);
        mix_.begin(n);
        for (int i = 0; i < n; ++i)
        {
            const float in = (io[0][i] + io[1][i]) * 0.015f;
            const float m = mix_.next();
            for (int ch = 0; ch < 2; ++ch)
            {
                float out = 0.0f;
                for (auto& c : comb_[size_t(ch)])
                {
                    const float y = c.buf[c.idx];
                    c.store = y * (1.0f - damp) + c.store * damp;
                    c.buf[c.idx] = in + c.store * fb;
                    if (++c.idx >= c.buf.size())
                        c.idx = 0;
                    out += y;
                }
                for (auto& a : ap_[size_t(ch)])
                {
                    const float b = a.buf[a.idx];
                    a.buf[a.idx] = out + b * 0.5f;
                    out = b - out;
                    if (++a.idx >= a.buf.size())
                        a.idx = 0;
                }
                if (!std::isfinite(out))
                    out = 0.0f;
                io[ch][i] = io[ch][i] * (1.0f - m) + out * 3.0f * m;
            }
        }
        mix_.end();
    }

private:
    struct Comb { std::vector<float> buf; size_t idx = 0; float store = 0.0f; };
    struct Ap { std::vector<float> buf; size_t idx = 0; };
    FxParams::Reverb p_;
    fxdetail::Slew mix_;
    std::array<std::array<Comb, 8>, 2> comb_;
    std::array<std::array<Ap, 4>, 2> ap_;
};

// ------------------------------------------------------------------ Rack
class FxRack
{
public:
    static constexpr float kRef = 0.3f; // nivel nominal del motor: los efectos trabajan a nivel 1.0

    void prepare(double sr)
    {
        sr_ = std::max(8000.0, sr);
        ott_.prepare(sr_);
        eq_.prepare(sr_);
        flt_.prepare(sr_);
        shift_.prepare(sr_);
        chorus_.prepare(sr_);
        flanger_.prepare(sr_);
        phaser_.prepare(sr_);
        delay_.prepare(sr_);
        reverb_.prepare(sr_);
        eq_.set(FxParams::Eq{});
        setParams(FxParams{});
        resetAll();
    }

    void setTempo(double bpm) noexcept { bpm_ = bpm > 20.0 ? bpm : 140.0; }

    void setParams(const FxParams& p) noexcept
    {
        // Al encender un efecto se limpian sus colas, para que no suene lo que quedó de antes
        const bool now[10] = {p.dist.on, p.ott.on, p.eq.on, p.flt.on, p.shift.on,
                              p.chorus.on, p.flanger.on, p.phaser.on, p.delay.on, p.reverb.on};
        for (int i = 0; i < 10; ++i)
        {
            if (now[i] && !on_[size_t(i)])
                resetOne(i);
            on_[size_t(i)] = now[i];
        }
        p_ = p;
        dist_.set(p.dist);
        ott_.set(p.ott);
        eq_.set(p.eq);
        FilterParams fp;
        fp.on = true;
        fp.type = p.flt.type;
        fp.cutoff = p.flt.cutoff;
        fp.res = p.flt.res;
        fp.mix = p.flt.mix;
        flt_.setParams(fp);
        shift_.set(p.shift);
        chorus_.set(p.chorus);
        flanger_.set(p.flanger);
        phaser_.set(p.phaser);
        delay_.set(p.delay, bpm_);
        reverb_.set(p.reverb);
    }

    bool anyOn() const noexcept
    {
        for (bool b : on_)
            if (b)
                return true;
        return false;
    }

    // true: no hay nada que procesar (todo apagado o sin señal desde hace 8 s)
    bool idle() const noexcept { return !anyOn() || quiet_ > 8.0 * sr_; }

    void process(float* l, float* r, int n) noexcept
    {
        if (!anyOn())
            return;
        float peak = 0.0f;
        for (int i = 0; i < n; ++i)
            peak = std::max(peak, std::max(std::abs(l[i]), std::abs(r[i])));
        if (peak < 1.0e-7f)
        {
            quiet_ += n;
            if (quiet_ > 8.0 * sr_)
            {
                if (!cleared_)
                {
                    resetAll();
                    cleared_ = true;
                }
                return;
            }
        }
        else
        {
            quiet_ = 0.0;
            cleared_ = false;
        }

        constexpr float up = 1.0f / kRef;
        for (int i = 0; i < n; ++i)
        {
            l[i] *= up;
            r[i] *= up;
        }
        for (int slot = 0; slot < 10; ++slot)
        {
            const int fx = std::clamp(p_.order[size_t(slot)], 0, 9);
            if (!on_[size_t(fx)])
                continue;
            switch (fx)
            {
            case 0: dist_.process(l, r, n); break;
            case 1: ott_.process(l, r, n); break;
            case 2: eq_.process(l, r, n); break;
            case 3: flt_.process(l, r, n); break;
            case 4: shift_.process(l, r, n); break;
            case 5: chorus_.process(l, r, n); break;
            case 6: flanger_.process(l, r, n); break;
            case 7: phaser_.process(l, r, n); break;
            case 8: delay_.set(p_.delay, bpm_); delay_.process(l, r, n); break;
            default: reverb_.process(l, r, n); break;
            }
        }
        for (int i = 0; i < n; ++i)
        {
            l[i] *= kRef;
            r[i] *= kRef;
        }
    }

    void resetAll() noexcept
    {
        for (int i = 0; i < 10; ++i)
            resetOne(i);
        quiet_ = 0.0;
    }

private:
    void resetOne(int i) noexcept
    {
        switch (i)
        {
        case 0: dist_.reset(); break;
        case 1: ott_.reset(); break;
        case 2: eq_.reset(); break;
        case 3: flt_.reset(); break;
        case 4: shift_.reset(); break;
        case 5: chorus_.reset(); break;
        case 6: flanger_.reset(); break;
        case 7: phaser_.reset(); break;
        case 8: delay_.reset(); break;
        default: reverb_.reset(); break;
        }
    }

    double sr_ = 48000.0, bpm_ = 140.0, quiet_ = 0.0;
    bool cleared_ = false;
    std::array<bool, 10> on_{};
    FxParams p_;
    Distortion dist_;
    Ott ott_;
    Eq eq_;
    StereoFilter flt_;
    Shifter shift_;
    Chorus chorus_;
    Flanger flanger_;
    Phaser phaser_;
    Delay delay_;
    Reverb reverb_;
};

} // namespace rdw
