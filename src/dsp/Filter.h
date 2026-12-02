#pragma once
// Filtros del synth: LP, HP, BP, formante (vocales A-E-I-O-U) y peine, en estéreo.
// Base: filtro de variable de estado TPT (estable al modular). El drive usa tanh con ADAA
// (antiderivada), que reduce el aliasing sin necesidad de sobremuestrear.
#include "Fft.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace rdw {

enum FilterType { kFormant = 0, kLowpass = 1, kHighpass = 2, kBandpass = 3, kComb = 4 };

struct FilterParams
{
    bool on = false;
    int type = kLowpass;
    float cutoff = 20000.0f; // Hz (en formante mueve las dos formantes; en peine es el tono)
    float res = 0.2f;        // 0..1
    float drive = 0.0f;      // 0..1
    float mix = 1.0f;        // 0..1
    float vowel = 0.0f;      // 0..1 recorre A-E-I-O-U (solo formante)
};

// ln(cosh(x)) sin desbordar
inline double lnCosh(double x)
{
    x = std::abs(x);
    return x + std::log1p(std::exp(-2.0 * x)) - 0.6931471805599453;
}

// tanh con ADAA de primer orden
struct AdaaTanh
{
    double x1 = 0.0, f1 = 0.0;
    void reset() noexcept { x1 = f1 = 0.0; }
    float process(float x) noexcept
    {
        const double xd = double(x), f = lnCosh(xd), d = xd - x1;
        const double y = (std::abs(d) < 1.0e-5) ? std::tanh(0.5 * (xd + x1)) : (f - f1) / d;
        x1 = xd;
        f1 = f;
        return float(y);
    }
};

// Formantes de las vocales (Hz): A E I O U
inline void vowelFormants(float v, float& f1, float& f2) noexcept
{
    static constexpr float F1[5] = {800.0f, 400.0f, 350.0f, 450.0f, 325.0f};
    static constexpr float F2[5] = {1150.0f, 1700.0f, 2300.0f, 800.0f, 700.0f};
    const float x = std::clamp(v, 0.0f, 1.0f) * 4.0f;
    const int i = std::min(int(x), 3);
    const float t = x - float(i);
    f1 = F1[i] + (F1[i + 1] - F1[i]) * t;
    f2 = F2[i] + (F2[i + 1] - F2[i]) * t;
}

// Escala de las formantes según el corte (1 kHz = formantes naturales)
inline float formantScale(float cutoff) noexcept
{
    return std::clamp(std::pow(std::max(cutoff, 20.0f) / 1000.0f, 0.4f), 0.5f, 2.0f);
}

inline float qFromRes(float res) noexcept { return 0.707f * std::pow(35.0f, std::clamp(res, 0.0f, 1.0f)); }

class StereoFilter
{
public:
    void prepare(double sampleRate)
    {
        sr_ = std::max(8000.0, sampleRate);
        const size_t maxD = size_t(sr_ / 20.0) + 8;
        for (auto& b : comb_)
            b.assign(maxD, 0.0f);
        cutLog_ = std::log2(20000.0f);
        cutTarget_ = cutLog_;
        combW_ = 0;
        reset();
    }

    void setParams(const FilterParams& p) noexcept
    {
        p_ = p;
        cutTarget_ = std::log2(std::clamp(p.cutoff, 20.0f, 20000.0f));
    }

    void snapCutoff() noexcept { cutLog_ = cutTarget_; }

    void reset() noexcept
    {
        for (auto& c : svf_)
            for (auto& s : c)
                s = {};
        for (auto& s : sat_)
            s.reset();
        for (auto& b : comb_)
            std::fill(b.begin(), b.end(), 0.0f);
        combW_ = 0;
    }

    bool isOn() const noexcept { return p_.on; }

    void process(float* l, float* r, int n) noexcept
    {
        if (!p_.on)
            return;
        float* io[2] = {l, r};
        const float dry = 1.0f - std::clamp(p_.mix, 0.0f, 1.0f), wet = 1.0f - dry;
        const float gain = 1.0f + std::clamp(p_.drive, 0.0f, 1.0f) * 12.0f;
        const bool drive = p_.drive > 0.001f;
        constexpr float kRef = 0.3f; // nivel nominal de la señal: el drive se mide respecto a él

        for (int pos = 0; pos < n; pos += kChunk)
        {
            const int m = std::min(kChunk, n - pos);
            for (int j = 0; j < m; ++j)
                cutLog_ += (cutTarget_ - cutLog_) * 0.002f; // ~11 ms a 48 kHz
            updateCoefs(std::exp2(cutLog_));

            for (int j = 0; j < m; ++j)
            {
                for (int ch = 0; ch < 2; ++ch)
                {
                    float& s = io[ch][pos + j];
                    float x = s;
                    if (drive)
                        x = kRef * sat_[ch].process(x * gain / kRef);
                    float y;
                    switch (p_.type)
                    {
                    case kFormant:
                    {
                        float lp, bp, hp;
                        tick(svf_[ch][0], x, a_[0], k_[0], lp, bp, hp);
                        const float y1 = k_[0] * bp;
                        tick(svf_[ch][1], x, a_[1], k_[1], lp, bp, hp);
                        y = 1.1f * (0.9f * y1 + 0.7f * k_[1] * bp);
                        break;
                    }
                    case kComb:
                        y = combTick(ch, x);
                        break;
                    default:
                    {
                        float lp, bp, hp;
                        tick(svf_[ch][0], x, a_[0], k_[0], lp, bp, hp);
                        y = (p_.type == kLowpass) ? lp : (p_.type == kHighpass ? hp : k_[0] * bp);
                        break;
                    }
                    }
                    s = s * dry + y * wet;
                }
                if (p_.type == kComb)
                    combW_ = (combW_ + 1) % comb_[0].size();
            }
        }
    }

private:
    static constexpr int kChunk = 16;

    struct SvfState
    {
        float ic1 = 0.0f, ic2 = 0.0f;
    };
    struct Coef
    {
        float a1 = 0.0f, a2 = 0.0f, a3 = 0.0f;
    };

    static Coef makeCoef(double g, double k) noexcept
    {
        Coef c;
        const double a1 = 1.0 / (1.0 + g * (g + k));
        c.a1 = float(a1);
        c.a2 = float(g * a1);
        c.a3 = float(g * g * a1);
        return c;
    }

    static void tick(SvfState& s, float x, const Coef& c, float k, float& lp, float& bp, float& hp) noexcept
    {
        const float v3 = x - s.ic2;
        const float v1 = c.a1 * s.ic1 + c.a2 * v3;
        const float v2 = s.ic2 + c.a2 * s.ic1 + c.a3 * v3;
        s.ic1 = 2.0f * v1 - s.ic1;
        s.ic2 = 2.0f * v2 - s.ic2;
        lp = v2;
        bp = v1;
        hp = x - k * v1 - v2;
    }

    void updateCoefs(float fc) noexcept
    {
        const double nyq = 0.45 * sr_;
        const double f = std::clamp(double(fc), 20.0, nyq);
        const float q = qFromRes(p_.res);
        if (p_.type == kFormant)
        {
            float f1, f2;
            vowelFormants(p_.vowel, f1, f2);
            const float s = formantScale(fc);
            const double q1 = 4.0 + double(p_.res) * 10.0, q2 = 6.0 + double(p_.res) * 14.0;
            k_[0] = float(1.0 / q1);
            k_[1] = float(1.0 / q2);
            a_[0] = makeCoef(std::tan(kPi * std::min(double(f1 * s), nyq) / sr_), 1.0 / q1);
            a_[1] = makeCoef(std::tan(kPi * std::min(double(f2 * s), nyq) / sr_), 1.0 / q2);
        }
        else if (p_.type == kComb)
        {
            const double fr = std::clamp(f, 40.0, 0.4 * sr_);
            combD_ = float(std::min(sr_ / fr, double(comb_[0].size() - 2)));
            combFb_ = 0.2f + 0.78f * std::clamp(p_.res, 0.0f, 1.0f);
        }
        else
        {
            k_[0] = 1.0f / q;
            a_[0] = makeCoef(std::tan(kPi * f / sr_), 1.0 / double(q));
        }
    }

    float combTick(int ch, float x) noexcept
    {
        auto& b = comb_[size_t(ch)];
        const size_t sz = b.size();
        const float d = combD_;
        const int di = int(d);
        const float fr = d - float(di);
        const size_t i0 = (combW_ + sz - size_t(di)) % sz, i1 = (i0 + sz - 1) % sz;
        const float delayed = b[i0] + (b[i1] - b[i0]) * fr;
        const float y = x + combFb_ * delayed;
        b[combW_] = std::isfinite(y) ? y : 0.0f;
        return y * (1.0f - 0.5f * combFb_);
    }

    double sr_ = 48000.0;
    FilterParams p_;
    float cutLog_ = 14.0f, cutTarget_ = 14.0f;
    std::array<std::array<SvfState, 2>, 2> svf_{};
    std::array<Coef, 2> a_{};
    std::array<float, 2> k_{{1.0f, 1.0f}};
    std::array<AdaaTanh, 2> sat_;
    std::array<std::vector<float>, 2> comb_;
    size_t combW_ = 0;
    float combD_ = 100.0f, combFb_ = 0.5f;
};

} // namespace rdw
