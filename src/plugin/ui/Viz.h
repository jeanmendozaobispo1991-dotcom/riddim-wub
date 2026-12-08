#pragma once
// Gráficos didácticos: cada efecto dibuja lo que hace (curva de distorsión, respuesta del EQ, bandas del OTT...)
// y el monitor de salida (osciloscopio + analizador de espectro).
#include "../../dsp/Fft.h"
#include "../../dsp/Fx.h"
#include "Look.h"

#include "../PluginProcessor.h"

#include <cmath>
#include <complex>

namespace rdw::ui
{

// Base: lee parámetros por id, y se repinta a 20 Hz solo si algo cambió (o siempre, si es animado)
class LiveGraph : public juce::Component, private juce::Timer
{
public:
    LiveGraph(juce::AudioProcessorValueTreeState& apvts, juce::Colour c, bool animated = false)
        : apvts_(apvts), colour_(c), animated_(animated)
    {
        startTimerHz(20);
    }

protected:
    float P(const juce::String& id) const
    {
        if (auto* a = apvts_.getRawParameterValue(id))
            return a->load();
        return 0.0f;
    }
    // Todo lo que el gráfico necesita: si cambia, se repinta
    virtual float stateHash() const { return 0.0f; }

    void paintFrame(juce::Graphics& g) const
    {
        const auto b = getLocalBounds().toFloat();
        g.setColour(col::bg0);
        g.fillRoundedRectangle(b, 10.0f);
        g.setColour(col::line2);
        g.drawRoundedRectangle(b.reduced(0.5f), 10.0f, 1.0f);
    }

    void caption(juce::Graphics& g, const juce::String& t) const
    {
        g.setColour(col::dim);
        g.setFont(boldFont(9.0f, 0.04f));
        g.drawText(t, getLocalBounds().reduced(8, 4), juce::Justification::topLeft);
    }

    juce::AudioProcessorValueTreeState& apvts_;
    juce::Colour colour_;

private:
    void timerCallback() override
    {
        if (!isShowing())
            return;
        const float h = stateHash();
        if (animated_ || h != last_)
        {
            last_ = h;
            repaint();
        }
    }
    bool animated_;
    float last_ = -1.0f;
};

// ------------------------------------------------------------------ Distorsión: curva entrada -> salida
class DistGraph : public LiveGraph
{
public:
    DistGraph(juce::AudioProcessorValueTreeState& a, juce::Colour c) : LiveGraph(a, c) {}

    void paint(juce::Graphics& g) override
    {
        paintFrame(g);
        const auto b = getLocalBounds().toFloat().reduced(10.0f, 14.0f);
        g.setColour(col::line);
        g.drawHorizontalLine(juce::roundToInt(b.getCentreY()), b.getX(), b.getRight());
        g.drawVerticalLine(juce::roundToInt(b.getCentreX()), b.getY(), b.getBottom());
        // Línea recta: lo que pasaría sin distorsión
        g.setColour(col::dim.withAlpha(0.4f));
        g.drawLine(b.getX(), b.getBottom(), b.getRight(), b.getY(), 1.0f);

        const int mode = juce::roundToInt(P("fx_dist_mode"));
        const double drive = 1.0 + double(P("fx_dist_drive")) * 29.0;
        const float mix = P("fx_dist_mix");
        juce::Path p;
        constexpr int n = 160;
        for (int i = 0; i < n; ++i)
        {
            const double x = -1.0 + 2.0 * double(i) / double(n - 1), z = x * drive;
            const double f = mode == 0 ? fxdetail::foldG(z) : (mode == 2 ? fxdetail::clipG(z) : std::tanh(z));
            const double y = x * (1.0 - double(mix)) + f * double(mix);
            const float px = b.getX() + b.getWidth() * float(i) / float(n - 1);
            const float py = b.getCentreY() - float(juce::jlimit(-1.2, 1.2, y)) * b.getHeight() * 0.5f;
            i == 0 ? p.startNewSubPath(px, py) : p.lineTo(px, py);
        }
        g.setColour(colour_);
        g.strokePath(p, juce::PathStrokeType(2.2f));
        caption(g, U("ENTRADA → SALIDA ×") + juce::String(drive, 1));
    }

protected:
    float stateHash() const override { return P("fx_dist_mode") * 7.0f + P("fx_dist_drive") * 13.0f + P("fx_dist_mix") * 17.0f; }
};

// ------------------------------------------------------------------ Multibanda: tres bandas con su drive
class MbGraph : public LiveGraph
{
public:
    MbGraph(juce::AudioProcessorValueTreeState& a, juce::Colour c) : LiveGraph(a, c) {}

    void paint(juce::Graphics& g) override
    {
        paintFrame(g);
        const auto b = getLocalBounds().toFloat().reduced(10.0f, 14.0f);
        const auto fx = [&](float hz) { return b.getX() + b.getWidth() * std::log(hz / 20.0f) / std::log(20000.0f / 20.0f); };
        const float xl = fx(P("fx_mb_xlow")), xh = fx(P("fx_mb_xhigh"));
        const float xs[4] = {b.getX(), xl, xh, b.getRight()};
        const float ds[3] = {P("fx_mb_low"), P("fx_mb_mid"), P("fx_mb_high")};
        for (int i = 0; i < 3; ++i)
        {
            const float h = 0.12f + 0.88f * ds[i];
            const auto bar = juce::Rectangle<float>(xs[i] + 2.0f, b.getBottom() - b.getHeight() * h, xs[i + 1] - xs[i] - 4.0f, b.getHeight() * h);
            g.setColour(colour_.withAlpha(0.25f + 0.5f * ds[i]));
            g.fillRoundedRectangle(bar, 3.0f);
        }
        g.setColour(col::dim);
        g.drawVerticalLine(juce::roundToInt(xl), b.getY(), b.getBottom());
        g.drawVerticalLine(juce::roundToInt(xh), b.getY(), b.getBottom());
        caption(g, U("DRIVE POR BANDA"));
    }

protected:
    float stateHash() const override
    {
        return P("fx_mb_low") * 7.0f + P("fx_mb_mid") * 11.0f + P("fx_mb_high") * 13.0f + P("fx_mb_xlow") * 0.01f + P("fx_mb_xhigh") * 0.001f;
    }
};

// ------------------------------------------------------------------ Bitcrusher: seno convertido en escalera
class CrushGraph : public LiveGraph
{
public:
    CrushGraph(juce::AudioProcessorValueTreeState& a, juce::Colour c) : LiveGraph(a, c) {}

    void paint(juce::Graphics& g) override
    {
        paintFrame(g);
        const auto b = getLocalBounds().toFloat().reduced(10.0f, 14.0f);
        const double levels = std::pow(2.0, std::clamp(double(P("fx_crush_bits")), 1.0, 16.0) - 1.0);
        const float r = std::clamp(P("fx_crush_rate"), 0.0f, 1.0f);
        const int hold = juce::jmax(1, juce::roundToInt(1.0f + r * r * 47.0f));
        constexpr int n = 200;
        juce::Path orig, cr;
        float held = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            const float x = float(i) / float(n - 1), v = float(std::sin(2.0 * 3.14159265 * 2.0 * double(x)));
            if (i % juce::jmax(1, hold / 2 + 1) == 0)
                held = float(std::floor(double(v) * levels + 0.5) / levels);
            const float px = b.getX() + b.getWidth() * x;
            const auto y = [&](float val) { return b.getCentreY() - val * b.getHeight() * 0.45f; };
            i == 0 ? orig.startNewSubPath(px, y(v)) : orig.lineTo(px, y(v));
            i == 0 ? cr.startNewSubPath(px, y(held)) : cr.lineTo(px, y(held));
        }
        g.setColour(col::dim.withAlpha(0.5f));
        g.strokePath(orig, juce::PathStrokeType(1.0f));
        g.setColour(colour_);
        g.strokePath(cr, juce::PathStrokeType(2.0f));
        caption(g, juce::String(P("fx_crush_bits"), 1) + " BIT");
    }

protected:
    float stateHash() const override { return P("fx_crush_bits") * 5.0f + P("fx_crush_rate") * 11.0f; }
};

// ------------------------------------------------------------------ Clipper: curva de transferencia con techo
class ClipGraph : public LiveGraph
{
public:
    ClipGraph(juce::AudioProcessorValueTreeState& a, juce::Colour c) : LiveGraph(a, c) {}

    void paint(juce::Graphics& g) override
    {
        paintFrame(g);
        const auto b = getLocalBounds().toFloat().reduced(10.0f, 14.0f);
        g.setColour(col::line);
        g.drawHorizontalLine(juce::roundToInt(b.getCentreY()), b.getX(), b.getRight());
        g.drawVerticalLine(juce::roundToInt(b.getCentreX()), b.getY(), b.getBottom());
        g.setColour(col::dim.withAlpha(0.4f));
        g.drawLine(b.getX(), b.getBottom(), b.getRight(), b.getY(), 1.0f);
        const double drive = std::pow(10.0, double(P("fx_clip_drive")) * 24.0 / 20.0);
        const double ceil = std::pow(10.0, double(std::clamp(P("fx_clip_ceil"), -12.0f, 0.0f)) / 20.0);
        const int type = juce::roundToInt(P("fx_clip_type"));
        const float mix = P("fx_clip_mix");
        juce::Path p;
        constexpr int n = 160;
        for (int i = 0; i < n; ++i)
        {
            const double x = -1.0 + 2.0 * double(i) / double(n - 1), z = x * drive;
            const double f = (type == 1 ? std::tanh(z) : fxdetail::clipG(z)) * ceil;
            const double y = x * (1.0 - double(mix)) + f * double(mix);
            const float px = b.getX() + b.getWidth() * float(i) / float(n - 1);
            const float py = b.getCentreY() - float(juce::jlimit(-1.2, 1.2, y)) * b.getHeight() * 0.5f;
            i == 0 ? p.startNewSubPath(px, py) : p.lineTo(px, py);
        }
        g.setColour(colour_);
        g.strokePath(p, juce::PathStrokeType(2.2f));
        caption(g, U("TECHO ") + juce::String(P("fx_clip_ceil"), 1) + " dB");
    }

protected:
    float stateHash() const override { return P("fx_clip_drive") * 7.0f + P("fx_clip_ceil") * 3.0f + P("fx_clip_type") * 13.0f + P("fx_clip_mix") * 17.0f; }
};

// ------------------------------------------------------------------ OTT: nivel y ganancia por banda, en vivo
class OttGraph : public LiveGraph
{
public:
    OttGraph(RiddimWubProcessor& p, juce::Colour c) : LiveGraph(p.apvts, c, true), proc_(p)
    {
        const auto bind = [&](const char* id, float& target, std::unique_ptr<juce::ParameterAttachment>& att) {
            att = std::make_unique<juce::ParameterAttachment>(*p.apvts.getParameter(id), [&target](float v) { target = v; });
            att->sendInitialUpdate();
        };
        bind("fx_ott_xlow", xLow_, aLow_);
        bind("fx_ott_xhigh", xHigh_, aHigh_);
    }

    // Las dos líneas verticales (cruces) se arrastran con el ratón; los colores de cada banda muestran su nivel y su ganancia en vivo
    void paint(juce::Graphics& g) override
    {
        paintFrame(g);
        const auto area = plot();
        const float xs[4] = {area.getX(), xOf(xLow_), xOf(xHigh_), area.getRight()};
        static const char* names[3] = {"GRAVES", "MEDIOS", "AGUDOS"};
        const juce::Colour cols[3] = {col::orange, col::violet, col::cyan};
        const bool multi = P("fx_ott_multi") > 0.5f;
        const float bottom = area.getBottom();
        for (int b = 0; b < 3; ++b)
        {
            const float x0 = multi ? xs[b] : xs[0], x1 = multi ? xs[b + 1] : xs[3];
            if (!multi && b > 0)
                break;
            const int bi = multi ? b : 1;
            const bool live = proc_.noteActive();
            const float lev = live ? juce::jlimit(-60.0f, 0.0f, proc_.ottLevelDb(multi ? b : 0)) : -60.0f;
            const float gain = live ? juce::jlimit(-30.0f, 30.0f, proc_.ottGainDb(multi ? b : 0)) : 0.0f;
            const auto yOf = [&](float db) { return area.getY() + area.getHeight() * (0.0f - juce::jlimit(-60.0f, 0.0f, db)) / 60.0f; };
            const auto c = multi ? cols[b] : colour_;
            g.setColour(c.withAlpha(0.10f));
            g.fillRect(juce::Rectangle<float>(x0, area.getY(), x1 - x0, area.getHeight()));
            // Nivel de entrada de la banda (relleno) y nivel después de la ganancia (línea)
            g.setColour(c.withAlpha(0.55f));
            g.fillRect(juce::Rectangle<float>(x0 + 1.0f, yOf(lev), x1 - x0 - 2.0f, bottom - yOf(lev)));
            const float yo = yOf(lev + gain);
            g.setColour(col::text);
            g.fillRect(juce::Rectangle<float>(x0 + 1.0f, yo - 1.0f, x1 - x0 - 2.0f, 2.0f));
            g.setColour(gain >= 0.0f ? col::teal : col::orange);
            g.setFont(boldFont(9.0f));
            const juce::String label = multi ? juce::String(names[b]) : juce::String("TODA LA BANDA");
            g.drawText(label, juce::Rectangle<float>(x0, area.getY() + 1.0f, x1 - x0, 11.0f).toNearestInt(), juce::Justification::centred);
            g.drawText((gain >= 0 ? "+" : "") + juce::String(gain, 1) + " dB", juce::Rectangle<float>(x0, area.getY() + 11.0f, x1 - x0, 11.0f).toNearestInt(), juce::Justification::centred);
            (void)bi;
        }
        if (multi)
        {
            for (int i = 1; i <= 2; ++i)
            {
                const bool hot = drag_ == i || hover_ == i;
                g.setColour(hot ? col::text : col::text.withAlpha(0.55f));
                g.fillRect(juce::Rectangle<float>(xs[i] - 1.0f, area.getY(), 2.0f, area.getHeight()));
                g.fillRoundedRectangle(xs[i] - 4.0f, area.getCentreY() - 9.0f, 8.0f, 18.0f, 3.0f);
                const float f = i == 1 ? xLow_ : xHigh_;
                g.setFont(boldFont(9.0f));
                g.drawText(f >= 1000.0f ? juce::String(f / 1000.0f, 1) + "k" : juce::String(juce::roundToInt(f)),
                           juce::Rectangle<float>(xs[i] - 22.0f, bottom - 12.0f, 44.0f, 11.0f).toNearestInt(), juce::Justification::centred);
            }
        }
        caption(g, multi ? U("BANDAS · arrastra las líneas") : U("UNA BANDA (MB apagado)"));
    }

    void mouseMove(const juce::MouseEvent& e) override
    {
        const int h = hit(e.position.x);
        if (h != hover_)
        {
            hover_ = h;
            repaint();
        }
    }
    void mouseExit(const juce::MouseEvent&) override
    {
        hover_ = 0;
        repaint();
    }
    void mouseDown(const juce::MouseEvent& e) override
    {
        drag_ = hit(e.position.x);
        if (drag_ == 1)
            aLow_->beginGesture();
        else if (drag_ == 2)
            aHigh_->beginGesture();
    }
    void mouseDrag(const juce::MouseEvent& e) override
    {
        if (drag_ == 0)
            return;
        const auto area = plot();
        const float t = juce::jlimit(0.0f, 1.0f, (e.position.x - area.getX()) / area.getWidth());
        const float f = 20.0f * std::pow(1000.0f, t);
        if (drag_ == 1)
            aLow_->setValueAsPartOfGesture(juce::jlimit(40.0f, std::min(400.0f, xHigh_ * 0.5f), f));
        else
            aHigh_->setValueAsPartOfGesture(juce::jlimit(std::max(800.0f, xLow_ * 2.0f), 9000.0f, f));
        repaint();
    }
    void mouseUp(const juce::MouseEvent&) override
    {
        if (drag_ == 1)
            aLow_->endGesture();
        else if (drag_ == 2)
            aHigh_->endGesture();
        drag_ = 0;
    }
    void mouseDoubleClick(const juce::MouseEvent& e) override
    {
        const int h = hit(e.position.x);
        if (h == 1)
            aLow_->setValueAsCompleteGesture(88.3f);
        else if (h == 2)
            aHigh_->setValueAsCompleteGesture(2500.0f);
    }

private:
    juce::Rectangle<float> plot() const { return getLocalBounds().toFloat().reduced(6.0f, 4.0f).withTrimmedTop(10.0f); }
    float xOf(float hz) const
    {
        const auto a = plot();
        return a.getX() + a.getWidth() * std::log(hz / 20.0f) / std::log(1000.0f);
    }
    int hit(float x) const
    {
        if (P("fx_ott_multi") < 0.5f)
            return 0;
        const float d1 = std::abs(x - xOf(xLow_)), d2 = std::abs(x - xOf(xHigh_));
        if (std::min(d1, d2) > 9.0f)
            return 0;
        return d1 <= d2 ? 1 : 2;
    }

    RiddimWubProcessor& proc_;
    float xLow_ = 88.3f, xHigh_ = 2500.0f;
    int drag_ = 0, hover_ = 0;
    std::unique_ptr<juce::ParameterAttachment> aLow_, aHigh_;
};

// ------------------------------------------------------------------ EQ: curva de respuesta
class EqGraph : public LiveGraph
{
public:
    EqGraph(juce::AudioProcessorValueTreeState& a, juce::Colour c) : LiveGraph(a, c) {}

    void paint(juce::Graphics& g) override
    {
        paintFrame(g);
        const auto b = getLocalBounds().toFloat().reduced(8.0f, 16.0f);
        g.setColour(col::line);
        for (float d : {-12.0f, 0.0f, 12.0f})
            g.drawHorizontalLine(juce::roundToInt(yOf(b, d)), b.getX(), b.getRight());
        for (float f : {100.0f, 1000.0f, 10000.0f})
            g.drawVerticalLine(juce::roundToInt(xOf(b, f)), b.getY(), b.getBottom());

        fxdetail::Biquad lo, mid, hi;
        const double sr = 48000.0;
        lo.lowShelf(sr, 120.0, double(P("fx_eq_low")));
        mid.peaking(sr, std::clamp(double(P("fx_eq_midfreq")), 100.0, 0.45 * sr), 0.9, double(P("fx_eq_mid")));
        hi.highShelf(sr, 6000.0, double(P("fx_eq_high")));
        juce::Path p;
        constexpr int n = 140;
        for (int i = 0; i < n; ++i)
        {
            const double f = 20.0 * std::pow(1000.0, double(i) / double(n - 1));
            const double db = magDb(lo, f, sr) + magDb(mid, f, sr) + magDb(hi, f, sr);
            const float x = b.getX() + b.getWidth() * float(i) / float(n - 1), y = yOf(b, float(db));
            i == 0 ? p.startNewSubPath(x, y) : p.lineTo(x, y);
        }
        juce::Path fill(p);
        fill.lineTo(b.getRight(), yOf(b, 0.0f));
        fill.lineTo(b.getX(), yOf(b, 0.0f));
        fill.closeSubPath();
        g.setColour(colour_.withAlpha(0.18f));
        g.fillPath(fill);
        g.setColour(colour_);
        g.strokePath(p, juce::PathStrokeType(2.2f));
        caption(g, U("RESPUESTA EN FRECUENCIA"));
    }

protected:
    float stateHash() const override { return P("fx_eq_low") + 3.0f * P("fx_eq_mid") + 0.001f * P("fx_eq_midfreq") + 5.0f * P("fx_eq_high"); }

private:
    static float xOf(const juce::Rectangle<float>& b, float hz) { return b.getX() + b.getWidth() * std::log(hz / 20.0f) / std::log(1000.0f); }
    static float yOf(const juce::Rectangle<float>& b, float db) { return b.getBottom() - b.getHeight() * (juce::jlimit(-16.0f, 16.0f, db) + 16.0f) / 32.0f; }
    static double magDb(const fxdetail::Biquad& q, double f, double sr)
    {
        const double w = 2.0 * rdw::kPi * f / sr;
        const std::complex<double> z1 = std::polar(1.0, -w), z2 = std::polar(1.0, -2.0 * w);
        const auto h = (q.b0 + q.b1 * z1 + q.b2 * z2) / (1.0 + q.a1 * z1 + q.a2 * z2);
        return 20.0 * std::log10(std::max(std::abs(h), 1.0e-5));
    }
};

// ------------------------------------------------------------------ Shift: el espectro se desplaza
class ShiftGraph : public LiveGraph
{
public:
    ShiftGraph(juce::AudioProcessorValueTreeState& a, juce::Colour c) : LiveGraph(a, c) {}

    void paint(juce::Graphics& g) override
    {
        paintFrame(g);
        const auto b = getLocalBounds().toFloat().reduced(10.0f, 18.0f);
        const float shiftHz = P("fx_shift_hz"), mix = P("fx_shift_mix");
        const float axis = 2500.0f; // el eje va de 0 a 2.5 kHz (lineal, como se oye el desplazamiento)
        g.setColour(col::line);
        g.drawHorizontalLine(juce::roundToInt(b.getBottom()), b.getX(), b.getRight());
        for (int k = 1; k <= 8; ++k)
        {
            const float f = 220.0f * float(k), h = 1.0f / std::sqrt(float(k));
            const float x = b.getX() + b.getWidth() * f / axis;
            if (x < b.getRight())
            {
                g.setColour(col::dim.withAlpha(0.55f));
                g.fillRoundedRectangle(x - 2.0f, b.getBottom() - b.getHeight() * h * 0.9f, 4.0f, b.getHeight() * h * 0.9f, 2.0f);
            }
            const float f2 = f + shiftHz, x2 = b.getX() + b.getWidth() * f2 / axis;
            if (f2 > 0.0f && x2 < b.getRight() && x2 > b.getX())
            {
                g.setColour(colour_.withAlpha(0.35f + 0.65f * mix));
                g.fillRoundedRectangle(x2 - 2.0f, b.getBottom() - b.getHeight() * h * 0.9f, 4.0f, b.getHeight() * h * 0.9f, 2.0f);
            }
        }
        caption(g, U("ARMÓNICOS DESPLAZADOS ") + (shiftHz >= 0 ? "+" : "") + juce::String(juce::roundToInt(shiftHz)) + " Hz");
    }

protected:
    float stateHash() const override { return P("fx_shift_hz") + 3.0f * P("fx_shift_mix"); }
};

// ------------------------------------------------------------------ Chorus / Flanger / Phaser: ilustración animada
class ModFxGraph : public LiveGraph
{
public:
    enum Kind { Chorus, Flanger, Phaser };
    ModFxGraph(juce::AudioProcessorValueTreeState& a, juce::Colour c, Kind k, const juce::String& prefix)
        : LiveGraph(a, c, true), kind_(k), pre_(prefix)
    {
    }

    void paint(juce::Graphics& g) override
    {
        paintFrame(g);
        const auto b = getLocalBounds().toFloat().reduced(10.0f, 18.0f);
        const float rate = P(pre_ + "_rate"), depth = P(pre_ + "_depth"), mix = P(pre_ + "_mix");
        const float fb = kind_ == Chorus ? 0.0f : P(pre_ + "_fb");
        const double t = juce::Time::getMillisecondCounterHiRes() * 0.001;
        const double hz = 0.15 + double(rate) * 4.0;
        const float lfo = float(std::sin(2.0 * rdw::kPi * hz * t)); // -1..1 (ilustrativo: no sigue la fase real)

        if (kind_ == Chorus)
        {
            // Voz original y copia con el retardo oscilando
            juce::Path a, c;
            for (int i = 0; i < 140; ++i)
            {
                const float u = float(i) / 139.0f, x = b.getX() + b.getWidth() * u;
                const float ph = u * 6.0f * float(rdw::kPi);
                const float y0 = b.getCentreY() - std::sin(ph) * b.getHeight() * 0.38f;
                const float y1 = b.getCentreY() - std::sin(ph - lfo * depth * 1.6f) * b.getHeight() * 0.38f;
                i == 0 ? a.startNewSubPath(x, y0) : a.lineTo(x, y0);
                i == 0 ? c.startNewSubPath(x, y1) : c.lineTo(x, y1);
            }
            g.setColour(col::dim.withAlpha(0.6f));
            g.strokePath(a, juce::PathStrokeType(1.6f));
            g.setColour(colour_.withAlpha(0.35f + 0.65f * mix));
            g.strokePath(c, juce::PathStrokeType(2.2f));
            caption(g, U("ORIGINAL + COPIA MÓVIL"));
        }
        else
        {
            // Respuesta en frecuencia: peine (flanger) o muescas (phaser) que se desplazan
            g.setColour(col::line);
            g.drawHorizontalLine(juce::roundToInt(b.getCentreY()), b.getX(), b.getRight());
            juce::Path p;
            constexpr int n = 160;
            for (int i = 0; i < n; ++i)
            {
                const float u = float(i) / float(n - 1), x = b.getX() + b.getWidth() * u;
                float m;
                if (kind_ == Flanger)
                {
                    const float d = 2.0f + (1.0f + lfo * depth) * 6.0f; // retardo en "dientes"
                    const float c = std::cos(u * d * float(rdw::kPi) * 2.0f);
                    m = (1.0f - 0.45f * mix * (1.0f - c) * (0.5f + fb)) * 0.9f;
                }
                else
                {
                    float acc = 1.0f;
                    for (int k = 0; k < 3; ++k)
                    {
                        const float centre = 0.15f + 0.22f * float(k) + (0.07f + 0.05f * float(k)) * lfo * depth;
                        const float w = 0.025f * (1.2f - 0.7f * fb);
                        const float d = (u - centre) / w;
                        acc *= 1.0f - mix * 0.8f / (1.0f + d * d);
                    }
                    m = acc * 0.9f;
                }
                const float y = b.getBottom() - m * b.getHeight();
                i == 0 ? p.startNewSubPath(x, y) : p.lineTo(x, y);
            }
            juce::Path fill(p);
            fill.lineTo(b.getRight(), b.getBottom());
            fill.lineTo(b.getX(), b.getBottom());
            fill.closeSubPath();
            g.setColour(colour_.withAlpha(0.16f));
            g.fillPath(fill);
            g.setColour(colour_);
            g.strokePath(p, juce::PathStrokeType(2.0f));
            caption(g, kind_ == Flanger ? U("PEINE QUE SE DESPLAZA") : U("MUESCAS QUE BARREN"));
        }
    }

private:
    Kind kind_;
    juce::String pre_;
};

// ------------------------------------------------------------------ Delay: repeticiones (taps)
class DelayGraph : public LiveGraph
{
public:
    DelayGraph(juce::AudioProcessorValueTreeState& a, juce::Colour c) : LiveGraph(a, c) {}

    void paint(juce::Graphics& g) override
    {
        paintFrame(g);
        const auto b = getLocalBounds().toFloat().reduced(10.0f, 18.0f);
        static const float beats[7] = {0.25f, 0.5f, 0.75f, 1.0f, 1.5f, 2.0f, 4.0f};
        const float step = beats[juce::jlimit(0, 6, juce::roundToInt(P("fx_delay_div")))];
        const float fb = P("fx_delay_fb"), mix = P("fx_delay_mix");
        const bool ping = P("fx_delay_ping") > 0.5f;
        const float span = 8.0f; // el eje muestra 8 tiempos (2 compases de 4/4 a ritmo de negra)
        g.setColour(col::line);
        g.drawHorizontalLine(juce::roundToInt(b.getBottom()), b.getX(), b.getRight());
        for (int beat = 0; beat <= int(span); ++beat)
            g.drawVerticalLine(juce::roundToInt(b.getX() + b.getWidth() * float(beat) / span), b.getBottom() - 4.0f, b.getBottom());

        // Sonido original en el tiempo 0
        g.setColour(col::text);
        g.fillRoundedRectangle(b.getX() - 2.0f, b.getY() + 2.0f, 5.0f, b.getHeight() - 2.0f, 2.0f);
        float amp = mix;
        for (int k = 1; k < 40; ++k)
        {
            const float t = step * float(k);
            if (t > span)
                break;
            const float x = b.getX() + b.getWidth() * t / span, h = b.getHeight() * std::max(0.03f, amp);
            g.setColour((ping && (k % 2 == 1) ? col::pink : colour_).withAlpha(0.9f));
            g.fillRoundedRectangle(x - 2.0f, b.getBottom() - h, 5.0f, h, 2.0f);
            amp *= fb;
            if (amp < 0.01f)
                break;
        }
        caption(g, ping ? U("REPETICIONES · PING-PONG") : U("REPETICIONES (8 negras)"));
    }

protected:
    float stateHash() const override { return P("fx_delay_div") * 3.0f + P("fx_delay_fb") * 5.0f + P("fx_delay_mix") * 7.0f + P("fx_delay_ping") * 11.0f; }
};

// ------------------------------------------------------------------ Reverb: reflexiones y caída
class ReverbGraph : public LiveGraph
{
public:
    ReverbGraph(juce::AudioProcessorValueTreeState& a, juce::Colour c) : LiveGraph(a, c) {}

    void paint(juce::Graphics& g) override
    {
        paintFrame(g);
        const auto b = getLocalBounds().toFloat().reduced(10.0f, 18.0f);
        const float size = P("fx_reverb_size"), damp = P("fx_reverb_damp"), mix = P("fx_reverb_mix");
        const float decay = float(0.25 * std::pow(48.0, double(P("fx_reverb_decay")))) * (0.7f + 0.6f * size); // segundos (aprox.)
        g.setColour(col::line);
        g.drawHorizontalLine(juce::roundToInt(b.getBottom()), b.getX(), b.getRight());

        juce::Random rnd(7);
        const int n = 90;
        for (int i = 0; i < n; ++i)
        {
            const float u = float(i) / float(n - 1), t = u * 6.0f;
            const float env = std::exp(-t * 6.9f / decay) * (1.0f - 0.55f * damp * u);
            const float jitter = 0.55f + 0.45f * rnd.nextFloat();
            const float h = b.getHeight() * mix * 1.1f * env * jitter;
            const float x = b.getX() + b.getWidth() * (0.04f + 0.96f * u);
            g.setColour(colour_.withAlpha(0.35f + 0.5f * env));
            g.fillRect(x - 1.0f, b.getBottom() - std::max(1.0f, h), 2.0f, std::max(1.0f, h));
        }
        g.setColour(col::text);
        g.fillRoundedRectangle(b.getX() - 2.0f, b.getY() + 2.0f, 5.0f, b.getHeight() - 2.0f, 2.0f);
        caption(g, U("CAÍDA ≈ ") + juce::String(decay, 1) + " s");
    }

protected:
    float stateHash() const override { return P("fx_reverb_size") * 3.0f + P("fx_reverb_damp") * 5.0f + P("fx_reverb_mix") * 7.0f + P("fx_reverb_decay") * 11.0f; }
};

// ------------------------------------------------------------------ Monitor de salida: osciloscopio + espectro
class MonitorView : public juce::Component, private juce::Timer
{
public:
    explicit MonitorView(RiddimWubProcessor& p) : proc_(p)
    {
        startTimerHz(30);
        spec_.fill(-90.0f);
    }

    void paint(juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        g.setColour(col::bg0);
        g.fillRoundedRectangle(b, 10.0f);
        g.setColour(col::line2);
        g.drawRoundedRectangle(b.reduced(0.5f), 10.0f, 1.0f);
        auto scope = b.reduced(10.0f).removeFromLeft((b.getWidth() - 30.0f) * 0.4f);
        auto spec = b.reduced(10.0f);
        spec.removeFromLeft(scope.getWidth() + 10.0f);

        // Osciloscopio
        g.setColour(col::line);
        g.drawHorizontalLine(juce::roundToInt(scope.getCentreY()), scope.getX(), scope.getRight());
        juce::Path p;
        for (int i = 0; i < kScopeN; ++i)
        {
            const float x = scope.getX() + scope.getWidth() * float(i) / float(kScopeN - 1);
            const float y = scope.getCentreY() - juce::jlimit(-1.0f, 1.0f, wave_[size_t(i)] * 2.2f) * scope.getHeight() * 0.48f;
            i == 0 ? p.startNewSubPath(x, y) : p.lineTo(x, y);
        }
        g.setColour(col::teal);
        g.strokePath(p, juce::PathStrokeType(1.8f));
        g.setColour(col::dim);
        g.setFont(boldFont(9.0f, 0.04f));
        g.drawText("OSCILOSCOPIO", scope.toNearestInt(), juce::Justification::topLeft);

        // Espectro (eje logarítmico 20 Hz – 20 kHz, -90 a 0 dB)
        g.setColour(col::line);
        for (float f : {100.0f, 1000.0f, 10000.0f})
        {
            const float x = spec.getX() + spec.getWidth() * std::log(f / 20.0f) / std::log(1000.0f);
            g.drawVerticalLine(juce::roundToInt(x), spec.getY(), spec.getBottom());
            g.setColour(col::dim);
            g.drawText(f >= 1000.0f ? juce::String(int(f / 1000.0f)) + "k" : juce::String(int(f)), juce::Rectangle<int>(int(x) + 2, int(spec.getBottom()) - 12, 30, 12), juce::Justification::centredLeft);
            g.setColour(col::line);
        }
        juce::Path sp;
        const double sr = proc_.sampleRate();
        for (int i = 0; i < 160; ++i)
        {
            const double f = 20.0 * std::pow(1000.0, double(i) / 159.0);
            const double bin = f / sr * double(kFft);
            const int k = juce::jlimit(1, kFft / 2 - 2, int(bin));
            const float db = spec_[size_t(k)] * float(1.0 - (bin - k)) + spec_[size_t(k + 1)] * float(bin - k);
            const float x = spec.getX() + spec.getWidth() * float(i) / 159.0f;
            const float y = spec.getBottom() - spec.getHeight() * juce::jlimit(0.0f, 1.0f, (db + 90.0f) / 90.0f);
            i == 0 ? sp.startNewSubPath(x, y) : sp.lineTo(x, y);
        }
        juce::Path fill(sp);
        fill.lineTo(spec.getRight(), spec.getBottom());
        fill.lineTo(spec.getX(), spec.getBottom());
        fill.closeSubPath();
        g.setColour(col::pink.withAlpha(0.18f));
        g.fillPath(fill);
        g.setColour(col::pink);
        g.strokePath(sp, juce::PathStrokeType(1.8f));
        g.setColour(col::dim);
        g.drawText("ESPECTRO", spec.toNearestInt(), juce::Justification::topLeft);
    }

private:
    static constexpr int kFft = 2048, kScopeN = 512;

    void timerCallback() override
    {
        if (!isShowing())
            return;
        std::array<float, kFft> buf{};
        proc_.copyTap(buf.data(), kFft);

        // Osciloscopio: se alinea en un cruce por cero ascendente para que la onda no baile
        int start = 0;
        for (int i = 1; i < kFft - kScopeN * 2; ++i)
            if (buf[size_t(i - 1)] <= 0.0f && buf[size_t(i)] > 0.0f)
            {
                start = i;
                break;
            }
        for (int i = 0; i < kScopeN; ++i)
            wave_[size_t(i)] = buf[size_t(start + i * 2)];

        // Espectro con ventana de Hann
        std::vector<std::complex<double>> c(kFft);
        for (int i = 0; i < kFft; ++i)
        {
            const double w = 0.5 - 0.5 * std::cos(2.0 * rdw::kPi * double(i) / double(kFft - 1));
            c[size_t(i)] = double(buf[size_t(i)]) * w;
        }
        rdw::fft(c, false);
        for (int k = 0; k < kFft / 2; ++k)
        {
            const double mag = std::abs(c[size_t(k)]) / (double(kFft) * 0.25);
            const float db = float(20.0 * std::log10(mag + 1.0e-6));
            float& s = spec_[size_t(k)];
            s = db > s ? db : s + (db - s) * 0.25f; // sube rápido, cae despacio
        }
        repaint();
    }

    RiddimWubProcessor& proc_;
    std::array<float, kScopeN> wave_{};
    std::array<float, kFft / 2> spec_{};
};

} // namespace rdw::ui
