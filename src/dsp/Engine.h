#pragma once
// Motor monofónico (fases 1-2): Osc A y Osc B (wavetable con unison), Sub, Ruido, mezclador con pan, ADSR y glide.
// C++ puro, sin JUCE. En el hilo de audio no reserva memoria ni usa bloqueos.
#include "GunShot.h"
#include "NoiseSource.h"
#include "Envelope.h"
#include "Filter.h"
#include "Fx.h"
#include "SubWave.h"
#include "SubBass.h"
#include "WavetableBank.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace rdw {

struct OscTune
{
    int oct = 0;        // -4..4
    int semi = 0;       // -12..12
    float fine = 0.0f;  // cents, -100..100
    float phase = 0.0f; // 0..1 fase inicial en cada nota
    float rand = 0.0f;  // 0..1 cuánta fase aleatoria se suma
};

struct Params
{
    float master = 0.75f;
    float glideMs = 35.0f;
    bool legato = false;

    // Osc A
    int tableA = 0, tableB = 0; // tabla de ondas elegida (0..7)
    float oscPos = 0.45f;   // 0..1 posición en la wavetable
    float oscLevel = 0.8f;  // 0..1
    int voices = 3;         // 1..7
    float detune = 0.22f;   // 0..1 (hasta 60 cents)
    float blend = 0.7f;     // 0..1 volumen de las voces laterales
    float spreadA = 0.6f, spreadB = 0.6f; // 0..1 apertura estéreo de las voces del unison
    float warpA1 = 0.0f, warpA2 = 0.0f; // 0..1 Bend y Sync
    float pitchA = 0.0f, pitchB = 0.0f; // semitonos extra (modulables: caída de tono, sirenas)
    float fmA = 0.0f, fmB = 0.0f;       // 0..1 FM: B modula la fase de A (fmA) y A la de B (fmB)
    OscTune tuneA;

    // Osc B (nivel 0 por defecto: no cambia el sonido de la fase 1)
    float bPos = 0.3f;
    float bLevel = 0.0f;
    int bVoices = 1;
    float bDetune = 0.22f;
    float bBlend = 0.7f;
    float warpB1 = 0.0f, warpB2 = 0.0f;
    OscTune tuneB;

    // Sub y ruido
    float subLevel = 0.7f;  // 0..1
    int subOct = -1;        // desplazamiento en octavas respecto a la nota: -1 = una abajo, +1 = una arriba (-5..+3)
    int subShape = 0;       // 0..7, ver SubWave.h
    float noiseLevel = 0.0f;
    float noiseTone = 0.6f; // 0 oscuro .. 1 blanco
    int noiseType = 0;      // 0..7 (ver NoiseSource)
    float shotLevel = 0.0f, shotDrop = 3.0f, shotTime = 45.0f, shotBody = 140.0f, shotClick = 0.35f, shotHard = 0.5f, shotClickMs = 25.0f; // capa de disparo
    float pitchSub = 0.0f; // semitonos extra del Sub (modulable)
    int shotOct = 0;

    // Mezclador: orden A, B, Sub, Ruido
    std::array<float, 4> pan{{0.0f, 0.0f, 0.0f, 0.0f}}; // -1 izquierda .. 1 derecha
    std::array<bool, 4> mute{{false, false, false, false}};
    std::array<float, 4> vol{{1.0f, 1.0f, 1.0f, 1.0f}}; // volumen de salida de A, B, Sub y Ruido (lineal)

    // Filtros: en serie o en paralelo. El Sub puede saltarse los filtros
    FilterParams f1, f2;
    bool parallel = false;
    bool subDirect = false;
    SubBassParams subBass; // realce de graves del Sub (tipo RBass)
    bool subDry = false; // el Sub no pasa ni por los filtros ni por los efectos (sale limpio al final)

    float attackMs = 0.0f;
    float decayMs = 120.0f;
    float sustain = 0.7f;
    float releaseMs = 40.0f;
};

// Suavizado de un parámetro para evitar clics al moverlo (~5 ms)
class Smoother
{
public:
    void prepare(double sampleRate, double ms = 5.0) noexcept { coef_ = float(1.0 - std::exp(-1.0 / (0.001 * ms * sampleRate))); }
    void snap(float v) noexcept { value_ = target_ = v; }
    void setTarget(float v) noexcept { target_ = v; }
    float next() noexcept
    {
        value_ += (target_ - value_) * coef_;
        return value_;
    }
    // true si el valor ya llegó a cero y su destino es cero: se puede saltar el procesado
    bool silent() const noexcept { return target_ == 0.0f && value_ < 1.0e-4f; }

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
inline float readWavetable(const WavetableBank& bank, int tab, double phase, double inc, float pos) noexcept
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
    const float* a = bank.table(tab, f0, mip);
    const float* c = bank.table(tab, f0 + 1, mip);
    const float sa = cubic(a[im1], a[i0], a[ip1], a[ip2], fr);
    const float sc = cubic(c[im1], c[i0], c[ip1], c[ip2], fr);
    return sa + (sc - sa) * t;
}

// Generador de números pseudoaleatorios sin reservas (xorshift32)
struct Rng
{
    uint32_t s = 0x9E3779B9u;
    float next01() noexcept
    {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        return float(s >> 8) * (1.0f / 16777216.0f);
    }
    float nextBipolar() noexcept { return next01() * 2.0f - 1.0f; }
};

class UnisonOsc
{
public:
    static constexpr int kMaxVoices = 7;

    void setConfig(int voices, float detune01, float blend01, float spread01 = 0.0f) noexcept
    {
        const int n = std::clamp(voices, 1, kMaxVoices);
        const double maxCents = 60.0 * double(std::clamp(detune01, 0.0f, 1.0f));
        const float blend = std::clamp(blend01, 0.0f, 1.0f);
        float sum2 = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            const double o = (n == 1) ? 0.0 : (2.0 * double(i) / double(n - 1) - 1.0);
            ratio_[size_t(i)] = std::exp2(o * maxCents / 1200.0);
            // Reparto estéreo: las voces afinadas hacia abajo a la izquierda y hacia arriba a la derecha (como Serum/Vital)
            const float pn = std::clamp(float(o) * std::clamp(spread01, 0.0f, 1.0f), -1.0f, 1.0f);
            panL_[size_t(i)] = 1.0f - std::max(0.0f, pn);
            panR_[size_t(i)] = 1.0f - std::max(0.0f, -pn);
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
    void reset(double startPhase, float rand, Rng& rng) noexcept
    {
        for (int i = 0; i < kMaxVoices; ++i)
        {
            double p = startPhase + double(i) * 0.6180339887498949 + double(rand) * double(rng.next01());
            phase_[size_t(i)] = p - std::floor(p);
        }
    }

    // warp1 = Bend (curva la fase), warp2 = Sync (repite el ciclo dentro del ciclo). Ambos 0..1
    // fm = profundidad de la modulación de fase (ciclos por unidad de `mod`); mod = señal modulante (-1..1)
    float process(const WavetableBank& bank, int tab, double baseInc, float pos, float warp1 = 0.0f, float warp2 = 0.0f,
                  float fm = 0.0f, float mod = 0.0f) noexcept
    {
        const double fmOff = double(fm) * double(mod);
        float sum = 0.0f, sumR = 0.0f;
        const double sync = 1.0 + 7.0 * double(warp2), bend = 1.0 + 3.0 * double(warp1);
        const double slope = sync * bend; // cuánto se acelera la fase: decide el mipmap
        for (int i = 0; i < voices_; ++i)
        {
            const double inc = std::min(baseInc * ratio_[size_t(i)], 0.49);
            double& ph = phase_[size_t(i)];
            double wp = ph;
            if (fmOff != 0.0)
            {
                wp += fmOff; // FM (modulación de fase): la modulante desplaza dónde se lee la tabla
                wp -= std::floor(wp);
            }
            if (warp2 > 0.0f)
            {
                wp *= sync;
                wp -= std::floor(wp);
            }
            if (warp1 > 0.0f)
                wp = std::pow(wp, bend);
            const double mipInc = std::min(inc * slope * (fm > 0.0f ? 1.0 + 2.5 * double(fm) : 1.0), 0.49); // con FM sube el contenido agudo
            float v = readWavetable(bank, tab, wp, mipInc, pos);
            // Sync con ratio no entero: al reiniciar el ciclo la onda da un salto. Se suaviza con polyBLEP
            if (warp2 > 0.0f && (ph < inc || ph > 1.0 - inc))
            {
                double endPhase = sync - std::floor(sync); // fase de la onda justo antes del reinicio
                if (warp1 > 0.0f)
                    endPhase = std::pow(endPhase, bend);
                const float jump = readWavetable(bank, tab, 0.0, mipInc, pos) - readWavetable(bank, tab, endPhase, mipInc, pos);
                double t, blep;
                if (ph < inc)
                {
                    t = ph / inc;
                    blep = t + t - t * t - 1.0;
                }
                else
                {
                    t = (ph - 1.0) / inc;
                    blep = t * t + t + t + 1.0;
                }
                v += 0.5f * jump * float(blep);
            }
            const float gv = gain_[size_t(i)] * v;
            sum += gv * panL_[size_t(i)];
            sumR += gv * panR_[size_t(i)];
            ph += inc;
            if (ph >= 1.0)
                ph -= 1.0;
        }
        right_ = sumR;
        return sum;
    }

    // Canal derecho de la última llamada a process (process devuelve el izquierdo)
    float right() const noexcept { return right_; }

private:
    float right_ = 0.0f;
    std::array<float, kMaxVoices> panL_{{1, 1, 1, 1, 1, 1, 1}}, panR_{{1, 1, 1, 1, 1, 1, 1}};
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
        noiseSrc_.prepare(sr_);
        dcR_ = float(1.0 - 6.283185307179586 * 5.0 / sr_); // filtro de continua a ~5 Hz: no toca la fundamental del sub
        shot_.prepare(sr_);
        limRel_ = float(1.0 - std::exp(-1.0 / (0.09 * sr_)));
        tabStep_ = float(1.0 / (0.005 * sr_));
        tabA_ = p_.tableA;
        tabB_ = p_.tableB;
        gTabA_ = gTabB_ = 1.0f;
        env_.prepare(sr_);
        subBass_.prepare(sr_);
        for (auto* sm : {&master_, &posA_, &posB_, &lvA_, &lvB_, &lvS_, &lvN_, &wA1_, &wA2_, &wB1_, &wB2_, &fmA_, &fmB_, &lvShot_})
            sm->prepare(sr_);
        for (auto* sm : {&pitA_, &pitB_, &pitS_})
            sm->prepare(sr_, 1.0); // el pitch se mueve rápido: así los saltos de un LFO cuadrado no se redondean
        for (auto& sm : pan_)
            sm.prepare(sr_);
        for (auto& sm : vol_)
            sm.prepare(sr_);
        setParams(p_);
        master_.snap(p_.master);
        posA_.snap(p_.oscPos);
        posB_.snap(p_.bPos);
        wA1_.snap(p_.warpA1);
        wA2_.snap(p_.warpA2);
        wB1_.snap(p_.warpB1);
        wB2_.snap(p_.warpB2);
        pitA_.snap(p_.pitchA);
        lvShot_.snap(p_.shotLevel);
        pitB_.snap(p_.pitchB);
        pitS_.snap(p_.pitchSub);
        fmA_.snap(p_.fmA);
        fmB_.snap(p_.fmB);
        lvA_.snap(target(0, p_.oscLevel));
        lvB_.snap(target(1, p_.bLevel));
        lvS_.snap(target(2, p_.subLevel));
        lvN_.snap(target(3, p_.noiseLevel));
        for (size_t i = 0; i < 4; ++i)
            pan_[i].snap(p_.pan[i]);
        for (size_t i = 0; i < 4; ++i)
            vol_[i].snap(p_.vol[i]);
        filt1_.prepare(sr_);
        filt2_.prepare(sr_);
        filt1_.setParams(p_.f1);
        filt2_.setParams(p_.f2);
        filt1_.snapCutoff();
        filt2_.snapCutoff();
        rng_ = Rng{};
        noiseLp_ = 0.0f;
        noiseSrc_.reset();
        resetOscs();
        allNotesOff();
        shot_.stop();
        env_.reset();
        dcXl_ = dcYl_ = dcXr_ = dcYr_ = 0.0f;
    }

    void setParams(const Params& p) noexcept
    {
        p_ = p;
        master_.setTarget(p.master);
        posA_.setTarget(p.oscPos);
        posB_.setTarget(p.bPos);
        wA1_.setTarget(p.warpA1);
        wA2_.setTarget(p.warpA2);
        wB1_.setTarget(p.warpB1);
        wB2_.setTarget(p.warpB2);
        pitA_.setTarget(std::clamp(p.pitchA, -48.0f, 48.0f));
        lvShot_.setTarget(p.shotLevel);
        pitB_.setTarget(std::clamp(p.pitchB, -48.0f, 48.0f));
        pitS_.setTarget(std::clamp(p.pitchSub, -48.0f, 48.0f));
        fmA_.setTarget(p.fmA);
        fmB_.setTarget(p.fmB);
        lvA_.setTarget(target(0, p.oscLevel));
        lvB_.setTarget(target(1, p.bLevel));
        lvS_.setTarget(target(2, p.subLevel));
        lvN_.setTarget(target(3, p.noiseLevel));
        for (size_t i = 0; i < 4; ++i)
            pan_[i].setTarget(std::clamp(p.pan[i], -1.0f, 1.0f));
        for (size_t i = 0; i < 4; ++i)
            vol_[i].setTarget(std::clamp(p.vol[i], 0.0f, 2.0f));
        filt1_.setParams(p.f1);
        filt2_.setParams(p.f2);
        unisonA_.setConfig(p.voices, p.detune, p.blend, p.spreadA);
        unisonB_.setConfig(p.bVoices, p.bDetune, p.bBlend, p.spreadB);
        tuneA_ = tuneRatio(p.tuneA);
        tuneB_ = tuneRatio(p.tuneB);
        subMul_ = std::pow(2.0, double(std::clamp(p.subOct, -5, 3)));
        subBass_.setParams(p.subBass);
        // Tono del ruido: filtro de un polo, de 200 Hz (oscuro) a todo el espectro (blanco)
        const double fc = 200.0 * std::pow(100.0, double(std::clamp(p.noiseTone, 0.0f, 1.0f)));
        noiseCoef_ = (p.noiseTone >= 0.999f) ? 1.0f : float(1.0 - std::exp(-2.0 * kPi * fc * invSr_));
        noiseGain_ = 1.0f / std::sqrt(noiseCoef_ / (2.0f - noiseCoef_)); // mismo volumen con cualquier tono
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
            {
                curSemi_ = targetSemi_; // sin deslizar desde una nota vieja
                filt1_.reset();
                filt2_.reset();
            }
            resetOscs();
            subPhase_ = 0.0;
            subBass_.reset();
            prevRawA_ = 0.0f;
            env_.gateOn();
            if (p_.shotLevel > 0.0005f)
                shot_.trigger(440.0 * std::exp2((double(note) + 12.0 * double(std::clamp(p_.shotOct, -3, 2)) - 69.0) / 12.0), velocity);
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

    // Salida mono (canal izquierdo): la usan las pruebas y los buses mono
    void render(float* out, int n) noexcept { renderStereo(out, nullptr, n); }

    // Efectos después de los filtros (opcional)
    void setFx(FxRack* fx) noexcept { fx_ = fx; }

    // Genera n muestras estéreo. `right` puede ser nullptr
    void renderStereo(float* left, float* right, int n) noexcept
    {
        int pos = 0;
        while (pos < n)
        {
            const int m = std::min(kChunk, n - pos);
            renderChunk(left + pos, right ? right + pos : scratchR_.data(), m);
            pos += m;
        }
    }

private:
    static constexpr int kChunk = 64;

    void renderChunk(float* left, float* right, int n) noexcept
    {
        constexpr float kMixScale = 0.48f; // +4 dB sobre antes; el limitador de salida protege los picos
        const bool voice = env_.isActive() || shot_.active();
        const bool fxLive = fx_ && !fx_->idle();
        bool subHeld = false;

        if (!voice && !fxLive)
        {
            for (int i = 0; i < n; ++i)
                left[i] = right[i] = 0.0f;
            return;
        }

        if (voice)
        {
            const bool sep = p_.subDry || (p_.subDirect && (p_.f1.on || p_.f2.on));
            subHeld = p_.subDry;
            for (int i = 0; i < n; ++i)
            {
                curSemi_ += (targetSemi_ - curSemi_) * glideCoef_;
                const double freq = 440.0 * std::exp2((curSemi_ - 69.0) / 12.0);
                const double inc = std::min(freq * invSr_, 0.49);
                const float env = env_.process();

                const float la = lvA_.next(), lb = lvB_.next(), ls = lvS_.next(), ln = lvN_.next();
                const float pa = posA_.next(), pb = posB_.next();
                const float a1 = wA1_.next(), a2 = wA2_.next(), b1 = wB1_.next(), b2 = wB2_.next();

                // Cambio de tabla con la nota sonando: bajada rápida, cambio y subida (evita el clic)
                fadeTable(tabA_, gTabA_, p_.tableA);
                fadeTable(tabB_, gTabB_, p_.tableB);

                float sa = 0.0f, sb = 0.0f, ss = 0.0f, sn = 0.0f, saR = 0.0f, sbR = 0.0f;
                // FM: el índice crece con el cuadrado del mando (de suave a muy metálico). La modulante es la
                // salida de la otra oscilador antes de su nivel, así que puede estar a 0 y seguir modulando
                const float fa = fmA_.next(), fb = fmB_.next();
                const float ptA = pitA_.next(), ptB = pitB_.next(), ptS = pitS_.next();
                const double subInc = std::min(inc * subMul_ * (std::abs(ptS) > 1.0e-4f ? std::exp2(double(ptS) / 12.0) : 1.0), 0.45);
                const double mulA = tuneA_ * (std::abs(ptA) > 1.0e-4f ? std::exp2(double(ptA) / 12.0) : 1.0);
                const double mulB = tuneB_ * (std::abs(ptB) > 1.0e-4f ? std::exp2(double(ptB) / 12.0) : 1.0);
                const float fmDepthA = 5.0f * fa * fa, fmDepthB = 5.0f * fb * fb;
                float rawB = 0.0f;
                if (!lvB_.silent() || fa > 0.0005f)
                {
                    rawB = gTabB_ * unisonB_.process(bank_, tabB_, std::min(inc * mulB, 0.49), pb, b1, b2, fb > 0.0005f ? fmDepthB : 0.0f, prevRawA_);
                    sb = lb * rawB;
                    sbR = lb * gTabB_ * unisonB_.right();
                }
                if (!lvA_.silent() || fb > 0.0005f)
                {
                    const float rawA = gTabA_ * unisonA_.process(bank_, tabA_, std::min(inc * mulA, 0.49), pa, a1, a2, fa > 0.0005f ? fmDepthA : 0.0f, rawB);
                    sa = la * rawA;
                    saR = la * gTabA_ * unisonA_.right();
                    prevRawA_ = rawA;
                }
                if (!lvS_.silent())
                    ss = ls * subWave(p_.subShape, subPhase_, subInc);
                if (p_.subBass.on || !lvS_.silent())
                    ss = subBass_.process(ss);
                subPhase_ += subInc;
                if (subPhase_ >= 1.0)
                    subPhase_ -= 1.0;
                if (!lvN_.silent())
                {
                    noiseLp_ += noiseCoef_ * (noiseSrc_.process(p_.noiseType, 0.5f * rng_.nextBipolar()) - noiseLp_);
                    sn = ln * noiseLp_ * noiseGain_;
                }

                const float src[4] = {sa, sb, ss, sn}, srcR[4] = {saR, sbR, ss, sn};
                float l = 0.0f, r = 0.0f, sl = 0.0f, sr = 0.0f;
                for (size_t k = 0; k < 4; ++k)
                {
                    const float pn = pan_[k].next();
                    const float vk = vol_[k].next();
                    const float gl = src[k] * vk * (1.0f - std::max(0.0f, pn)); // pan de balance: el centro no cambia el nivel
                    const float gr = srcR[k] * vk * (1.0f - std::max(0.0f, -pn));
                    if (sep && k == 2)
                    {
                        sl += gl;
                        sr += gr;
                    }
                    else
                    {
                        l += gl;
                        r += gr;
                    }
                }
                const float g = env * velGain_ * kMixScale;
                mainL_[size_t(i)] = l * g;
                mainR_[size_t(i)] = r * g;
                subL_[size_t(i)] = sl * g;
                subR_[size_t(i)] = sr * g;
            }

            // Filtros (si ambos están apagados no cuestan nada)
            if (p_.f1.on || p_.f2.on)
            {
                if (p_.parallel && p_.f1.on && p_.f2.on)
                {
                    for (int i = 0; i < n; ++i)
                    {
                        tmpL_[size_t(i)] = mainL_[size_t(i)];
                        tmpR_[size_t(i)] = mainR_[size_t(i)];
                    }
                    filt1_.process(mainL_.data(), mainR_.data(), n);
                    filt2_.process(tmpL_.data(), tmpR_.data(), n);
                    for (int i = 0; i < n; ++i)
                    {
                        mainL_[size_t(i)] = 0.5f * (mainL_[size_t(i)] + tmpL_[size_t(i)]);
                        mainR_[size_t(i)] = 0.5f * (mainR_[size_t(i)] + tmpR_[size_t(i)]);
                    }
                }
                else
                {
                    filt1_.process(mainL_.data(), mainR_.data(), n);
                    filt2_.process(mainL_.data(), mainR_.data(), n);
                }
            }
            for (int i = 0; i < n; ++i)
            {
                const float sh = shot_.active() ? shot_.process(p_.shotDrop, p_.shotTime, p_.shotBody, p_.shotClick, p_.shotHard, p_.shotClickMs) * lvShot_.next() * kMixScale : 0.0f;
                left[i] = mainL_[size_t(i)] + (p_.subDry ? 0.0f : subL_[size_t(i)]) + sh;
                right[i] = mainR_[size_t(i)] + (p_.subDry ? 0.0f : subR_[size_t(i)]) + sh;
            }
        }
        else
        {
            for (int i = 0; i < n; ++i)
                left[i] = right[i] = 0.0f;
        }

        if (fx_)
            fx_->process(left, right, n);
        if (subHeld)
            for (int i = 0; i < n; ++i)
            {
                left[i] += subL_[size_t(i)];
                right[i] += subR_[size_t(i)];
            }

        // Master, filtro de continua y protección final
        for (int i = 0; i < n; ++i)
        {
            const float mg = master_.next();
            float yl = left[i] * mg, yr = right[i] * mg;
            // Limitador de salida (techo -0.45 dBFS): ataque inmediato enlazado en estéreo, release de ~90 ms.
            // Evita el recorte duro cuando el OTT o la distorsión suben el nivel
            const float pk = std::max(std::abs(yl), std::abs(yr));
            const float need = pk > 0.95f ? 0.95f / pk : 1.0f;
            limGain_ = need < limGain_ ? need : limGain_ + (1.0f - limGain_) * limRel_;
            yl *= limGain_;
            yr *= limGain_;
            left[i] = protect(yl, dcXl_, dcYl_, dcR_);
            right[i] = protect(yr, dcXr_, dcYr_, dcR_);
        }
    }

    float limGain_ = 1.0f, limRel_ = 0.0002f, dcR_ = 0.9993f;

    float target(size_t k, float level) const noexcept { return p_.mute[k] ? 0.0f : level; }

    static double tuneRatio(const OscTune& t) noexcept
    {
        const double semis = double(std::clamp(t.oct, -4, 4) * 12 + std::clamp(t.semi, -12, 12)) +
                             double(std::clamp(t.fine, -100.0f, 100.0f)) * 0.01;
        return std::exp2(semis / 12.0);
    }

    void resetOscs() noexcept
    {
        unisonA_.reset(double(p_.tuneA.phase), p_.tuneA.rand, rng_);
        unisonB_.reset(double(p_.tuneB.phase), p_.tuneB.rand, rng_);
    }

    // Filtro de continua y protección final
    static float protect(float y, float& x1, float& y1, float r) noexcept
    {
        const float dc = y - x1 + r * y1;
        x1 = y;
        y1 = dc;
        if (!std::isfinite(dc))
        {
            x1 = y1 = 0.0f;
            return 0.0f;
        }
        return std::clamp(dc, -1.0f, 1.0f);
    }

    void removeNote(int note) noexcept
    {
        int w = 0;
        for (int i = 0; i < count_; ++i)
            if (notes_[size_t(i)] != uint8_t(note))
                notes_[size_t(w++)] = notes_[size_t(i)];
        count_ = w;
    }

    void fadeTable(int& cur, float& g, int want) const noexcept
    {
        if (cur != want)
        {
            g -= tabStep_;
            if (g <= 0.0f)
            {
                g = 0.0f;
                cur = want;
            }
        }
        else if (g < 1.0f)
            g = std::min(1.0f, g + tabStep_);
    }

    WavetableBank bank_;
    int tabA_ = 0, tabB_ = 0;
    float gTabA_ = 1.0f, gTabB_ = 1.0f;
    float tabStep_ = 0.01f;
    StereoFilter filt1_, filt2_;
    FxRack* fx_ = nullptr;
    std::array<float, kChunk> mainL_{}, mainR_{}, subL_{}, subR_{}, tmpL_{}, tmpR_{}, scratchR_{};
    UnisonOsc unisonA_, unisonB_;
    Adsr env_;
    Smoother master_, posA_, posB_, lvA_, lvB_, lvS_, lvN_, wA1_, wA2_, wB1_, wB2_, fmA_, fmB_, pitA_, pitB_, pitS_, lvShot_;
    float prevRawA_ = 0.0f; // salida de A en la muestra anterior (modulante de B)
    std::array<Smoother, 4> pan_, vol_;
    Params p_;
    Rng rng_;

    double sr_ = 44100.0, invSr_ = 1.0 / 44100.0;
    double curSemi_ = 60.0, targetSemi_ = 60.0, glideCoef_ = 1.0;
    double tuneA_ = 1.0, tuneB_ = 1.0, subMul_ = 0.5;
    double subPhase_ = 0.0;
    SubBass subBass_;
    NoiseSource noiseSrc_;
    GunShot shot_;
    float noiseLp_ = 0.0f, noiseCoef_ = 1.0f, noiseGain_ = 1.0f;
    float velGain_ = 1.0f;
    float dcXl_ = 0.0f, dcYl_ = 0.0f, dcXr_ = 0.0f, dcYr_ = 0.0f;

    std::array<uint8_t, 16> notes_{};
    int count_ = 0;
};

} // namespace rdw
