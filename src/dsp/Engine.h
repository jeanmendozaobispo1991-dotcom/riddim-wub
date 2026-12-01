#pragma once
// Motor monofónico de la fase 1: Osc A (wavetable con unison) + Sub + ADSR + glide.
// C++ puro, sin JUCE. En el hilo de audio no reserva memoria ni usa bloqueos.
#include "Envelope.h"
#include "WavetableBank.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace rdw {

struct Params
{
    float master = 0.75f;
    float glideMs = 35.0f;
    bool legato = false;

    float oscPos = 0.45f;   // 0..1 posición en la wavetable
    float oscLevel = 0.8f;  // 0..1
    int voices = 3;         // 1..7
    float detune = 0.22f;   // 0..1 (hasta 60 cents)
    float blend = 0.7f;     // 0..1 volumen de las voces laterales
    float subLevel = 0.7f;  // 0..1

    float attackMs = 0.0f;
    float decayMs = 120.0f;
    float sustain = 0.7f;
    float releaseMs = 40.0f;
};

// Suavizado de un parámetro para evitar clics al moverlo (~5 ms)
class Smoother
{
public:
    void prepare(double sampleRate) noexcept { coef_ = float(1.0 - std::exp(-1.0 / (0.005 * sampleRate))); }
    void snap(float v) noexcept { value_ = target_ = v; }
    void setTarget(float v) noexcept { target_ = v; }
    float next() noexcept
    {
        value_ += (target_ - value_) * coef_;
        return value_;
    }

private:
    float value_ = 0.0f, target_ = 0.0f, coef_ = 0.01f;
};

inline float cubic(float y0, float y1, float y2, float y3, float t) noexcept
{
    const float c1 = 0.5f * (y2 - y0);
    const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
    const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
    return ((c3 * t + c2) * t + c1) * t + y1;
}

// Lectura de la wavetable: elige el mipmap según la frecuencia y mezcla dos cuadros
inline float readWavetable(const WavetableBank& bank, double phase, double inc, float pos) noexcept
{
    int mip = 0;
    double r = 1024.0 * inc; // mip = ceil(log2(1024 * inc)): 512>>mip armónicos <= Nyquist
    while (r > 1.0 && mip < WavetableBank::kMips - 1)
    {
        r *= 0.5;
        ++mip;
    }

    const float fp = std::clamp(pos, 0.0f, 1.0f) * float(WavetableBank::kFrames - 1);
    int f0 = int(fp);
    if (f0 > WavetableBank::kFrames - 2)
        f0 = WavetableBank::kFrames - 2;
    const float t = fp - float(f0);

    const double x = phase * double(WavetableBank::kSize);
    const int i0 = int(x);
    const float fr = float(x - double(i0));

    // Interpolación cúbica (Catmull-Rom) con índices que dan la vuelta al ciclo
    constexpr int mask = WavetableBank::kSize - 1;
    const int im1 = (i0 - 1) & mask, ip1 = (i0 + 1) & mask, ip2 = (i0 + 2) & mask;
    const float* a = bank.table(f0, mip);
    const float* c = bank.table(f0 + 1, mip);
    const float sa = cubic(a[im1], a[i0], a[ip1], a[ip2], fr);
    const float sc = cubic(c[im1], c[i0], c[ip1], c[ip2], fr);
    return sa + (sc - sa) * t;
}

class UnisonOsc
{
public:
    static constexpr int kMaxVoices = 7;

    void setConfig(int voices, float detune01, float blend01) noexcept
    {
        const int n = std::clamp(voices, 1, kMaxVoices);
        const double maxCents = 60.0 * double(std::clamp(detune01, 0.0f, 1.0f));
        const float blend = std::clamp(blend01, 0.0f, 1.0f);
        float sum2 = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            const double o = (n == 1) ? 0.0 : (2.0 * double(i) / double(n - 1) - 1.0);
            ratio_[size_t(i)] = std::exp2(o * maxCents / 1200.0);
            const float g = (std::abs(o) < 1.0e-9) ? 1.0f : blend;
            gain_[size_t(i)] = g;
            sum2 += g * g;
        }
        const float norm = 1.0f / std::sqrt(std::max(sum2, 1.0e-6f));
        for (int i = 0; i < n; ++i)
            gain_[size_t(i)] *= norm;
        voices_ = n;
    }

    // Fases repartidas con la proporción áurea: reparto parejo y siempre igual en cada nota
    void reset(double startPhase) noexcept
    {
        for (int i = 0; i < kMaxVoices; ++i)
        {
            double p = startPhase + double(i) * 0.6180339887498949;
            phase_[size_t(i)] = p - std::floor(p);
        }
    }

    float process(const WavetableBank& bank, double baseInc, float pos) noexcept
    {
        float sum = 0.0f;
        for (int i = 0; i < voices_; ++i)
        {
            const double inc = std::min(baseInc * ratio_[size_t(i)], 0.49);
            double& ph = phase_[size_t(i)];
            sum += gain_[size_t(i)] * readWavetable(bank, ph, inc, pos);
            ph += inc;
            if (ph >= 1.0)
                ph -= 1.0;
        }
        return sum;
    }

private:
    std::array<double, kMaxVoices> phase_{}, ratio_{};
    std::array<float, kMaxVoices> gain_{};
    int voices_ = 1;
};

class MonoSynth
{
public:
    void prepare(double sampleRate, const Params& initial = Params{}) noexcept
    {
        p_ = initial; // los suavizados arrancan en estos valores: sin fundido al cargar
        sr_ = std::max(8000.0, sampleRate);
        invSr_ = 1.0 / sr_;
        env_.prepare(sr_);
        master_.prepare(sr_);
        oscLevel_.prepare(sr_);
        subLevel_.prepare(sr_);
        pos_.prepare(sr_);
        setParams(p_);
        master_.snap(p_.master);
        oscLevel_.snap(p_.oscLevel);
        subLevel_.snap(p_.subLevel);
        pos_.snap(p_.oscPos);
        unison_.reset(0.0);
        allNotesOff();
        env_.reset();
        dcX_ = dcY_ = 0.0f;
    }

    void setParams(const Params& p) noexcept
    {
        p_ = p;
        master_.setTarget(p.master);
        oscLevel_.setTarget(p.oscLevel);
        subLevel_.setTarget(p.subLevel);
        pos_.setTarget(p.oscPos);
        unison_.setConfig(p.voices, p.detune, p.blend);
        env_.setParams(p.attackMs, p.decayMs, p.sustain, p.releaseMs);
        glideCoef_ = (p.glideMs <= 0.01f)
                         ? 1.0
                         : 1.0 - std::exp(-4.6 / (double(p.glideMs) * 0.001 * sr_));
    }

    void noteOn(int note, float velocity) noexcept
    {
        const bool wasHeld = count_ > 0;
        removeNote(note);
        if (count_ == int(notes_.size()))
        {
            for (int i = 1; i < count_; ++i)
                notes_[size_t(i - 1)] = notes_[size_t(i)];
            --count_;
        }
        notes_[size_t(count_++)] = uint8_t(std::clamp(note, 0, 127));
        targetSemi_ = double(note);
        velGain_ = 0.6f + 0.4f * std::clamp(velocity, 0.0f, 1.0f);

        if (!wasHeld || !p_.legato)
        {
            if (!wasHeld && !env_.isActive())
                curSemi_ = targetSemi_; // sin deslizar desde una nota vieja
            unison_.reset(0.0);
            subPhase_ = 0.0;
            env_.gateOn();
        }
    }

    void noteOff(int note) noexcept
    {
        removeNote(note);
        if (count_ == 0)
            env_.gateOff();
        else
            targetSemi_ = double(notes_[size_t(count_ - 1)]);
    }

    void allNotesOff() noexcept
    {
        count_ = 0;
        env_.gateOff();
    }

    bool isActive() const noexcept { return env_.isActive(); }
    double currentSemitone() const noexcept { return curSemi_; }

    // Genera n muestras mono
    void render(float* out, int n) noexcept
    {
        constexpr float kMixScale = 0.3f; // margen para que el unison no sature
        for (int i = 0; i < n; ++i)
        {
            if (!env_.isActive()) // sin voz: no se procesa nada
            {
                out[i] = 0.0f;
                continue;
            }

            curSemi_ += (targetSemi_ - curSemi_) * glideCoef_;
            const double freq = 440.0 * std::exp2((curSemi_ - 69.0) / 12.0);
            const double inc = std::min(freq * invSr_, 0.49);

            const float env = env_.process();
            const float osc = unison_.process(bank_, inc, pos_.next());

            const float sub = float(std::sin(2.0 * kPi * subPhase_));
            subPhase_ += inc * 0.5;
            if (subPhase_ >= 1.0)
                subPhase_ -= 1.0;

            float y = (oscLevel_.next() * osc + subLevel_.next() * sub) * env * velGain_ * master_.next() * kMixScale;

            // Filtro de continua y protección final
            const float dc = y - dcX_ + 0.995f * dcY_;
            dcX_ = y;
            dcY_ = dc;
            y = std::isfinite(dc) ? std::clamp(dc, -1.0f, 1.0f) : 0.0f;
            if (!std::isfinite(dc))
                dcX_ = dcY_ = 0.0f;
            out[i] = y;
        }
    }

private:
    void removeNote(int note) noexcept
    {
        int w = 0;
        for (int i = 0; i < count_; ++i)
            if (notes_[size_t(i)] != uint8_t(note))
                notes_[size_t(w++)] = notes_[size_t(i)];
        count_ = w;
    }

    WavetableBank bank_;
    UnisonOsc unison_;
    Adsr env_;
    Smoother master_, oscLevel_, subLevel_, pos_;
    Params p_;

    double sr_ = 44100.0, invSr_ = 1.0 / 44100.0;
    double curSemi_ = 60.0, targetSemi_ = 60.0, glideCoef_ = 1.0;
    double subPhase_ = 0.0;
    float velGain_ = 1.0f;
    float dcX_ = 0.0f, dcY_ = 0.0f;

    std::array<uint8_t, 16> notes_{};
    int count_ = 0;
};

} // namespace rdw
