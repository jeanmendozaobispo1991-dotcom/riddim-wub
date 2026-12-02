#pragma once
// Piezas de interfaz y pantallas de RIDDIM·WUB.
// Cada fase del plugin activa los controles de su pantalla; los que aún no tienen función se ven
// atenuados y marcados "PRÓXIMAMENTE", para que la interfaz completa ya se pueda revisar.
#include "../../dsp/WavetableBank.h"
#include "Look.h"

#include <algorithm>
#include <array>
#include <functional>
#include <memory>

namespace rdw::ui
{
using APVTS = juce::AudioProcessorValueTreeState;

inline const rdw::WavetableBank& uiBank()
{
    static const rdw::WavetableBank bank; // se construye una vez, al abrir el editor por primera vez
    return bank;
}

inline juce::String pct(double v) { return juce::String(juce::roundToInt(v * 100.0)) + "%"; }

// ---------------------------------------------------------------- Panel
class Panel : public juce::Component
{
public:
    Panel(juce::String title, juce::Colour accent = col::teal, juce::String badge = {})
        : title_(std::move(title)), accent_(accent), badge_(std::move(badge))
    {
    }

    juce::Rectangle<int> inner() const { return getLocalBounds().reduced(14, 10).withTrimmedTop(24); }

    void paint(juce::Graphics& g) override
    {
        const auto b = getLocalBounds().toFloat().reduced(0.5f);
        g.setGradientFill(juce::ColourGradient(col::bg2, 0.0f, 0.0f, col::bg1, 0.0f, b.getHeight(), false));
        g.fillRoundedRectangle(b, 14.0f);
        g.setColour(col::line);
        g.drawRoundedRectangle(b, 14.0f, 1.0f);

        g.setColour(accent_);
        g.fillEllipse(14.0f, 17.0f, 7.0f, 7.0f);
        g.setColour(col::text);
        g.setFont(boldFont(12.0f, 0.1f));
        g.drawText(title_, 28, 10, getWidth() - 40, 20, juce::Justification::centredLeft);

        if (badge_.isNotEmpty())
        {
            g.setFont(boldFont(9.0f, 0.08f));
            const int w = juce::roundToInt(g.getCurrentFont().getStringWidthFloat(badge_)) + 16;
            const juce::Rectangle<float> r(float(getWidth() - w - 12), 11.0f, float(w), 18.0f);
            g.setColour(col::orange.withAlpha(0.14f));
            g.fillRoundedRectangle(r, 9.0f);
            g.setColour(col::orange);
            g.drawText(badge_, r.toNearestInt(), juce::Justification::centred);
        }
    }

private:
    juce::String title_;
    juce::Colour accent_;
    juce::String badge_;
};

// ---------------------------------------------------------------- Knob
class Knob : public juce::Component
{
public:
    Knob(juce::String name, juce::Colour colour = col::teal) : name_(std::move(name))
    {
        slider_.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        slider_.setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
        slider_.setRotaryParameters(juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
        slider_.setColour(juce::Slider::rotarySliderFillColourId, colour);
        slider_.setDoubleClickReturnValue(true, 0.0);
        addAndMakeVisible(slider_);

        for (auto* l : {&nameLabel_, &valueLabel_})
        {
            l->setJustificationType(juce::Justification::centred);
            l->setInterceptsMouseClicks(false, false);
            addAndMakeVisible(*l);
        }
        nameLabel_.setFont(boldFont(10.0f, 0.06f));
        nameLabel_.setColour(juce::Label::textColourId, col::dim);
        nameLabel_.setText(name_.toUpperCase(), juce::dontSendNotification);
        valueLabel_.setFont(boldFont(10.0f));
        valueLabel_.setColour(juce::Label::textColourId, col::text);
        slider_.onValueChange = [this] { refresh(); };
    }

    // Conecta la perilla a un parámetro. `fmt` convierte el valor a texto (por ejemplo 45%)
    void attach(APVTS& apvts, const juce::String& id, std::function<juce::String(double)> fmt)
    {
        slider_.textFromValueFunction = std::move(fmt);
        attachment_ = std::make_unique<APVTS::SliderAttachment>(apvts, id, slider_);
        refresh();
    }

    void makePlaceholder()
    {
        slider_.setRange(0.0, 1.0);
        slider_.setValue(0.5, juce::dontSendNotification);
        slider_.setEnabled(false);
        valueLabel_.setText("-", juce::dontSendNotification);
        nameLabel_.setColour(juce::Label::textColourId, col::dim.withAlpha(0.5f));
    }

    juce::Slider& slider() { return slider_; }

    void resized() override
    {
        auto r = getLocalBounds();
        slider_.setBounds(r.removeFromTop(46).withSizeKeepingCentre(46, 46));
        nameLabel_.setBounds(r.removeFromTop(14));
        valueLabel_.setBounds(r.removeFromTop(14));
    }

private:
    void refresh() { valueLabel_.setText(slider_.getTextFromValue(slider_.getValue()), juce::dontSendNotification); }

    juce::String name_;
    juce::Slider slider_;
    juce::Label nameLabel_, valueLabel_;
    std::unique_ptr<APVTS::SliderAttachment> attachment_;
};

// ---------------------------------------------------------------- Field (campo "NOMBRE valor")
class Field : public juce::Slider
{
public:
    explicit Field(const juce::String& name)
    {
        setName(name.toUpperCase());
        setSliderStyle(juce::Slider::LinearBar);
        setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
    }

    void attach(APVTS& apvts, const juce::String& id, std::function<juce::String(double)> fmt)
    {
        textFromValueFunction = std::move(fmt);
        attachment_ = std::make_unique<APVTS::SliderAttachment>(apvts, id, *this);
        repaint();
    }

    void makePlaceholder(const juce::String& text = "-")
    {
        setRange(0.0, 1.0);
        textFromValueFunction = [text](double) { return text; };
        setEnabled(false);
    }

private:
    std::unique_ptr<APVTS::SliderAttachment> attachment_;
};

// ---------------------------------------------------------------- Vista de la onda (pseudo-3D)
class WavetableView : public juce::Component, private juce::Timer
{
public:
    WavetableView(APVTS& apvts, const juce::String& posId, juce::Colour colour)
        : pos_(apvts.getRawParameterValue(posId)), colour_(colour)
    {
        const auto& bank = uiBank();
        constexpr int n = 160;
        for (int i = 0; i < kLines; ++i)
        {
            const int frame = juce::roundToInt(float(i) / float(kLines - 1) * float(rdw::WavetableBank::kFrames - 1));
            const float* t = bank.table(frame, 3); // mipmap suave (64 armónicos) para dibujar
            auto& line = lines_[size_t(i)];
            line.resize(n);
            for (int k = 0; k < n; ++k)
                line[size_t(k)] = t[k * rdw::WavetableBank::kSize / n];
        }
    }

    void visibilityChanged() override
    {
        if (isShowing())
            startTimerHz(30);
        else
            stopTimer();
    }

    void paint(juce::Graphics& g) override
    {
        const auto b = getLocalBounds().toFloat();
        g.setColour(col::bg0);
        g.fillRoundedRectangle(b, 10.0f);
        g.setColour(col::line2);
        g.drawRoundedRectangle(b.reduced(0.5f), 10.0f, 1.0f);

        const int active = juce::roundToInt(pos_->load() * float(kLines - 1));
        const float w = b.getWidth() * 0.62f, step = (b.getHeight() - 70.0f) / float(kLines - 1);
        const float shift = (b.getWidth() - w) * 0.5f / float(kLines - 1) * 1.6f;

        // De atrás hacia adelante: la línea activa queda al frente con relleno degradado
        for (int i = kLines - 1; i >= 0; --i)
        {
            const float x0 = 20.0f + shift * float(kLines - 1 - i), base = 52.0f + step * float(kLines - 1 - i) * 0.9f + 20.0f;
            juce::Path p;
            const auto& line = lines_[size_t(i)];
            for (size_t k = 0; k < line.size(); ++k)
            {
                const float x = x0 + w * float(k) / float(line.size() - 1);
                const float y = base - line[k] * 26.0f;
                k == 0 ? p.startNewSubPath(x, y) : p.lineTo(x, y);
            }
            if (i == active)
            {
                juce::Path fill(p);
                fill.lineTo(x0 + w, base + 14.0f);
                fill.lineTo(x0, base + 14.0f);
                fill.closeSubPath();
                g.setGradientFill(juce::ColourGradient(colour_.withAlpha(0.30f), 0.0f, base - 26.0f,
                                                       colour_.withAlpha(0.0f), 0.0f, base + 14.0f, false));
                g.fillPath(fill);
                g.setColour(colour_);
                g.strokePath(p, juce::PathStrokeType(2.2f));
            }
            else
            {
                g.setColour(col::dim.withAlpha(0.28f));
                g.strokePath(p, juce::PathStrokeType(1.0f));
            }
        }
    }

private:
    void timerCallback() override
    {
        const float p = pos_->load();
        if (p != last_)
        {
            last_ = p;
            repaint();
        }
    }

    static constexpr int kLines = 10;
    std::atomic<float>* pos_;
    float last_ = -1.0f;
    juce::Colour colour_;
    std::array<std::vector<float>, kLines> lines_;
};

// ---------------------------------------------------------------- Vistas pequeñas (sub, ruido)
class ShapeView : public juce::Component
{
public:
    enum Kind { SubSine, Noise };
    explicit ShapeView(Kind k, juce::Colour c) : kind_(k), colour_(c) {}

    void paint(juce::Graphics& g) override
    {
        const auto b = getLocalBounds().toFloat();
        g.setColour(col::bg0);
        g.fillRoundedRectangle(b, 8.0f);
        g.setColour(col::line2);
        g.drawRoundedRectangle(b.reduced(0.5f), 8.0f, 1.0f);
        g.setColour(colour_);
        const float cy = b.getCentreY(), a = b.getHeight() * 0.32f;
        if (kind_ == SubSine)
        {
            juce::Path p;
            for (int x = 8; x <= getWidth() - 8; ++x)
            {
                const float t = float(x - 8) / float(getWidth() - 16);
                const float y = cy - std::sin(t * juce::MathConstants<float>::twoPi * 1.5f) * a;
                x == 8 ? p.startNewSubPath(float(x), y) : p.lineTo(float(x), y);
            }
            g.strokePath(p, juce::PathStrokeType(2.0f));
        }
        else
        {
            juce::Random rnd(7);
            for (int x = 8; x < getWidth() - 8; x += 3)
            {
                const float h = (0.15f + rnd.nextFloat() * 0.85f) * a;
                g.fillRect(float(x), cy - h, 2.0f, h * 2.0f);
            }
        }
    }

private:
    Kind kind_;
    juce::Colour colour_;
};

// ---------------------------------------------------------------- Vista del ADSR
class EnvelopeView : public juce::Component, private juce::Timer
{
public:
    explicit EnvelopeView(APVTS& apvts)
        : a_(apvts.getRawParameterValue("amp_attack_ms")), d_(apvts.getRawParameterValue("amp_decay_ms")),
          s_(apvts.getRawParameterValue("amp_sustain")), r_(apvts.getRawParameterValue("amp_release_ms"))
    {
    }

    void visibilityChanged() override
    {
        if (isShowing())
            startTimerHz(30);
        else
            stopTimer();
    }

    void paint(juce::Graphics& g) override
    {
        const auto b = getLocalBounds().toFloat();
        g.setColour(col::bg0);
        g.fillRoundedRectangle(b, 8.0f);
        g.setColour(col::line2);
        g.drawRoundedRectangle(b.reduced(0.5f), 8.0f, 1.0f);

        // Cada tramo ocupa un ancho proporcional a su tiempo (con un mínimo para que siempre se vea)
        const float a = 0.05f + std::sqrt(a_->load() / 200.0f) * 0.25f;
        const float d = 0.08f + std::sqrt(d_->load() / 2000.0f) * 0.3f;
        const float r = 0.08f + std::sqrt(r_->load() / 2000.0f) * 0.3f;
        const float hold = 0.15f, total = a + d + hold + r;
        const auto in = b.reduced(10.0f, 10.0f);
        const float x1 = in.getX() + in.getWidth() * a / total;
        const float x2 = x1 + in.getWidth() * d / total;
        const float x3 = x2 + in.getWidth() * hold / total;
        const float x4 = in.getRight();
        const float top = in.getY(), bot = in.getBottom();
        const float ys = bot - (bot - top) * s_->load();

        juce::Path p;
        p.startNewSubPath(in.getX(), bot);
        p.lineTo(x1, top);
        p.lineTo(x2, ys);
        p.lineTo(x3, ys);
        p.lineTo(x4, bot);
        juce::Path fill(p);
        fill.closeSubPath();
        g.setGradientFill(juce::ColourGradient(col::teal.withAlpha(0.28f), 0.0f, top, col::teal.withAlpha(0.0f), 0.0f, bot, false));
        g.fillPath(fill);
        g.setColour(col::teal);
        g.strokePath(p, juce::PathStrokeType(2.0f, juce::PathStrokeType::curved));
    }

private:
    void timerCallback() override
    {
        const float h = a_->load() + d_->load() * 3.0f + s_->load() * 7.0f + r_->load() * 11.0f;
        if (h != last_)
        {
            last_ = h;
            repaint();
        }
    }

    std::atomic<float>*a_, *d_, *s_, *r_;
    float last_ = -1.0f;
};

// Reparte componentes en una fila, a partes iguales
inline void spreadRow(std::initializer_list<juce::Component*> items, juce::Rectangle<int> area, int height = 0)
{
    const int n = int(items.size());
    const int w = area.getWidth() / n;
    for (auto* c : items)
    {
        auto cell = area.removeFromLeft(w);
        c->setBounds(height > 0 ? cell.reduced(4, 0).withHeight(height) : cell);
    }
}

inline juce::String signedInt(double v)
{
    const int i = juce::roundToInt(v);
    return (i > 0 ? "+" : "") + juce::String(i);
}

// ---------------------------------------------------------------- Panel de un oscilador (A o B)
class OscPanel : public Panel
{
public:
    OscPanel(APVTS& apvts, const juce::String& prefix, const juce::String& title, juce::Colour colour)
        : Panel(title, colour), view(apvts, prefix + "_pos", colour), table(U("Tabla de ondas  ·  Saw → Growl   ▾")),
          kPos(U("Posición"), colour), kWarp1("Warp 1", colour), kWarp2("Warp 2", colour), kLevel("Nivel", colour),
          kVoices("Voces", colour), kDetune("Detune", colour), kBlend("Blend", colour), fOct("Oct"), fSemi("Semi"),
          fFine("Fino"), fPhase("Fase"), fRand("Rand"), fHp("HP"), bPhase0("Fase 0"), bPhase1("Fase 1"),
          bWarpA("Warp 1"), bWarpB("Warp 2")
    {
        addAndMakeVisible(view);
        addAndMakeVisible(table);
        table.setEnabled(false);

        kPos.attach(apvts, prefix + "_pos", pct);
        kLevel.attach(apvts, prefix + "_level", pct);
        kVoices.attach(apvts, prefix + "_voices", [](double v) { return juce::String(juce::roundToInt(v)); });
        kVoices.slider().setDoubleClickReturnValue(true, prefix == "oscA" ? 3.0 : 1.0);
        kDetune.attach(apvts, prefix + "_detune", pct);
        kBlend.attach(apvts, prefix + "_blend", pct);
        kWarp1.makePlaceholder();
        kWarp2.makePlaceholder();
        for (auto* k : {&kPos, &kWarp1, &kWarp2, &kLevel, &kVoices, &kDetune, &kBlend})
            addAndMakeVisible(*k);

        fOct.attach(apvts, prefix + "_oct", signedInt);
        fSemi.attach(apvts, prefix + "_semi", signedInt);
        fFine.attach(apvts, prefix + "_fine", [](double v) { return (v > 0 ? "+" : "") + juce::String(v, 0) + " ct"; });
        fPhase.attach(apvts, prefix + "_phase", pct);
        fRand.attach(apvts, prefix + "_rand", pct);
        fHp.makePlaceholder();
        for (auto* f : {&fOct, &fSemi, &fFine, &fPhase, &fRand, &fHp})
        {
            f->setDoubleClickReturnValue(true, 0.0);
            addAndMakeVisible(*f);
        }
        for (auto* b : {&bPhase0, &bPhase1, &bWarpA, &bWarpB})
        {
            b->setEnabled(false);
            addAndMakeVisible(*b);
        }
    }

    void resized() override
    {
        auto a = inner();
        table.setBounds(a.removeFromTop(26));
        a.removeFromTop(6);
        view.setBounds(a.removeFromTop(150));
        a.removeFromTop(6);
        auto chips = a.removeFromTop(22);
        const int cw = (chips.getWidth() - 3 * 6) / 4;
        for (auto* b : {&bPhase0, &bPhase1, &bWarpA, &bWarpB})
        {
            b->setBounds(chips.removeFromLeft(cw));
            chips.removeFromLeft(6);
        }
        a.removeFromTop(6);
        spreadRow({&kPos, &kWarp1, &kWarp2, &kLevel}, a.removeFromTop(78));
        spreadRow({&kVoices, &kDetune, &kBlend}, a.removeFromTop(78));
        spreadRow({&fOct, &fSemi, &fFine}, a.removeFromTop(26), 24);
        a.removeFromTop(4);
        spreadRow({&fPhase, &fRand, &fHp}, a.removeFromTop(26), 24);
    }

private:
    WavetableView view;
    juce::TextButton table;
    Knob kPos, kWarp1, kWarp2, kLevel, kVoices, kDetune, kBlend;
    Field fOct, fSemi, fFine, fPhase, fRand, fHp;
    juce::TextButton bPhase0, bPhase1, bWarpA, bWarpB;
};

// ---------------------------------------------------------------- Pantalla OSC
class OscPage : public juce::Component
{
public:
    explicit OscPage(APVTS& apvts)
        : oscA(apvts, "oscA", "OSC A", col::teal), oscB(apvts, "oscB", "OSC B", col::pink),
          sub("SUB + RUIDO", col::cyan), subView(ShapeView::SubSine, col::cyan),
          noiseView(ShapeView::Noise, col::grey), kSubLevel("Nivel", col::cyan), kSubOct("Octava", col::cyan),
          kNoiseLevel("Nivel", col::grey), kNoiseTone("Tono", col::grey)
    {
        addAndMakeVisible(oscA);
        addAndMakeVisible(oscB);
        addAndMakeVisible(sub);
        sub.addAndMakeVisible(subView);
        sub.addAndMakeVisible(noiseView);
        kSubLevel.attach(apvts, "sub_level", pct);
        kSubOct.attach(apvts, "sub_oct", [](double v) { return juce::String("-") + juce::String(juce::roundToInt(v)) + " oct"; });
        kSubOct.slider().setDoubleClickReturnValue(true, 1.0);
        kNoiseLevel.attach(apvts, "noise_level", pct);
        kNoiseTone.attach(apvts, "noise_tone", pct);
        for (auto* k : {&kSubLevel, &kSubOct, &kNoiseLevel, &kNoiseTone})
            sub.addAndMakeVisible(*k);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        oscA.setBounds(r.removeFromLeft(417));
        r.removeFromLeft(12);
        oscB.setBounds(r.removeFromLeft(417));
        r.removeFromLeft(12);
        sub.setBounds(r);

        auto s = sub.inner();
        subView.setBounds(s.removeFromTop(64));
        s.removeFromTop(6);
        spreadRow({&kSubLevel, &kSubOct}, s.removeFromTop(78));
        s.removeFromTop(10);
        noiseView.setBounds(s.removeFromTop(64));
        s.removeFromTop(6);
        spreadRow({&kNoiseLevel, &kNoiseTone}, s.removeFromTop(78));
    }

private:
    OscPanel oscA, oscB;
    Panel sub;
    ShapeView subView, noiseView;
    Knob kSubLevel, kSubOct, kNoiseLevel, kNoiseTone;
};

// ---------------------------------------------------------------- Pantalla MEZCLA
class MixStrip : public juce::Component
{
public:
    MixStrip(APVTS& apvts, const juce::String& name, juce::Colour colour, const juce::String& levelId,
             const juce::String& panId, const juce::String& muteId)
        : name_(name), colour_(colour), level("Nivel", colour), pan("Pan", colour), mute("MUTE")
    {
        level.attach(apvts, levelId, pct);
        pan.attach(apvts, panId, [](double v) {
            const int p = juce::roundToInt(v * 100.0);
            return p == 0 ? juce::String("C") : (p < 0 ? "L" + juce::String(-p) : "R" + juce::String(p));
        });
        pan.slider().setDoubleClickReturnValue(true, 0.0);
        mute.getProperties().set("mute", true);
        mute.setClickingTogglesState(true);
        muteAtt = std::make_unique<APVTS::ButtonAttachment>(apvts, muteId, mute);
        addAndMakeVisible(level);
        addAndMakeVisible(pan);
        addAndMakeVisible(mute);
    }

    void paint(juce::Graphics& g) override
    {
        const auto b = getLocalBounds().toFloat().reduced(0.5f);
        g.setColour(col::bg0);
        g.fillRoundedRectangle(b, 12.0f);
        g.setColour(col::line2);
        g.drawRoundedRectangle(b, 12.0f, 1.0f);
        g.setColour(colour_);
        g.fillRoundedRectangle(14.0f, 14.0f, 4.0f, 16.0f, 2.0f);
        g.setColour(col::text);
        g.setFont(boldFont(13.0f, 0.1f));
        g.drawText(name_, 26, 10, getWidth() - 40, 24, juce::Justification::centredLeft);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced(14).withTrimmedTop(36);
        level.setBounds(r.removeFromTop(86));
        r.removeFromTop(8);
        pan.setBounds(r.removeFromTop(86));
        r.removeFromTop(14);
        mute.setBounds(r.removeFromTop(30));
    }

private:
    juce::String name_;
    juce::Colour colour_;
    Knob level, pan;
    juce::TextButton mute;
    std::unique_ptr<APVTS::ButtonAttachment> muteAtt;
};

class MixPage : public juce::Component
{
public:
    explicit MixPage(APVTS& apvts)
        : panel("MEZCLA", col::teal),
          a(apvts, "OSC A", col::teal, "oscA_level", "mix_pan_a", "mix_mute_a"),
          b(apvts, "OSC B", col::pink, "oscB_level", "mix_pan_b", "mix_mute_b"),
          s(apvts, "SUB", col::cyan, "sub_level", "mix_pan_sub", "mix_mute_sub"),
          n(apvts, "RUIDO", col::grey, "noise_level", "mix_pan_noise", "mix_mute_noise")
    {
        addAndMakeVisible(panel);
        for (auto* c : {&a, &b, &s, &n})
            panel.addAndMakeVisible(*c);
        panel.addAndMakeVisible(hint);
        hint.setText(U("Los niveles son los mismos que en la pestaña OSC. El pan solo existe aquí."),
                     juce::dontSendNotification);
        hint.setFont(boldFont(10.0f));
        hint.setColour(juce::Label::textColourId, col::dim);
    }

    void resized() override
    {
        panel.setBounds(getLocalBounds());
        auto r = panel.inner();
        hint.setBounds(r.removeFromBottom(18));
        r.removeFromBottom(6);
        const int w = (r.getWidth() - 3 * 12) / 4;
        for (auto* c : {&a, &b, &s, &n})
        {
            c->setBounds(r.removeFromLeft(w).withHeight(std::min(r.getHeight(), 300)));
            r.removeFromLeft(12);
        }
    }

private:
    Panel panel;
    MixStrip a, b, s, n;
    juce::Label hint;
};

// ---------------------------------------------------------------- Pantallas aún sin función
class PlaceholderPage : public juce::Component
{
public:
    PlaceholderPage(juce::String title, juce::String text, juce::String phase)
        : panel(std::move(title), col::violet, std::move(phase))
    {
        addAndMakeVisible(panel);
        panel.addAndMakeVisible(label);
        label.setText(std::move(text), juce::dontSendNotification);
        label.setJustificationType(juce::Justification::centred);
        label.setFont(boldFont(13.0f));
        label.setColour(juce::Label::textColourId, col::dim);
    }
    void resized() override
    {
        panel.setBounds(getLocalBounds());
        label.setBounds(panel.inner());
    }

private:
    Panel panel;
    juce::Label label;
};

// ---------------------------------------------------------------- Pantalla GLOBAL
class GlobalPage : public juce::Component
{
public:
    explicit GlobalPage(APVTS& apvts)
        : voice(U("VOZ"), col::teal), tuning("AFINACIÓN Y CALIDAD", col::violet, U("PRÓXIMAMENTE · FASE 2")),
          legato("Legato"), glide(U("Glide"), col::teal)
    {
        voice.addAndMakeVisible(legato);
        voice.addAndMakeVisible(glide);
        voice.addAndMakeVisible(hint);
        legato.setClickingTogglesState(true);
        legatoAtt = std::make_unique<APVTS::ButtonAttachment>(apvts, "legato", legato);
        glide.attach(apvts, "glide_ms", [](double v) { return juce::String(v, 0) + " ms"; });
        glide.slider().setDoubleClickReturnValue(true, 35.0);
        hint.setText(U("Voz monofónica. Con Legato las notas ligadas no reinician la envolvente."),
                     juce::dontSendNotification);
        hint.setFont(boldFont(10.0f));
        hint.setColour(juce::Label::textColourId, col::dim);
        hint.setJustificationType(juce::Justification::topLeft);

        tuning.addAndMakeVisible(tuningInfo);
        tuningInfo.setText(U("Oversampling 1×/2×/4×/8×, bend, afinación maestra y modo de calidad."),
                           juce::dontSendNotification);
        tuningInfo.setFont(boldFont(11.0f));
        tuningInfo.setColour(juce::Label::textColourId, col::dim);
        tuningInfo.setJustificationType(juce::Justification::centred);
        addAndMakeVisible(voice);
        addAndMakeVisible(tuning);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        voice.setBounds(r.removeFromLeft(417));
        r.removeFromLeft(12);
        tuning.setBounds(r.removeFromLeft(417));
        auto v = voice.inner();
        legato.setBounds(v.removeFromTop(30).removeFromLeft(140));
        v.removeFromTop(14);
        glide.setBounds(v.removeFromTop(80).removeFromLeft(100));
        hint.setBounds(v.removeFromTop(50));
        tuningInfo.setBounds(tuning.inner());
    }

private:
    Panel voice, tuning;
    juce::TextButton legato;
    Knob glide;
    juce::Label hint, tuningInfo;
    std::unique_ptr<APVTS::ButtonAttachment> legatoAtt;
};

// ---------------------------------------------------------------- Panel inferior
class Dock : public juce::Component
{
public:
    explicit Dock(APVTS& apvts)
        : lfo(U("LFO"), col::pink, U("PRÓXIMAMENTE · FASE 3")), env("AMP ENV", col::orange),
          control("CONTROL", col::violet, U("PRÓXIMAMENTE · FASE 4")), envView(apvts), fAtk("Ataque"), fDec("Decay"),
          fSus("Sustain"), fRel("Release"), m1("Macro 1", col::violet), m2("Macro 2", col::violet)
    {
        addAndMakeVisible(lfo);
        addAndMakeVisible(env);
        addAndMakeVisible(control);

        lfo.addAndMakeVisible(lfoInfo);
        lfoInfo.setText(U("3 LFO con rejilla, Rate, modos y arrastrar a cualquier perilla."), juce::dontSendNotification);
        lfoInfo.setFont(boldFont(11.0f));
        lfoInfo.setColour(juce::Label::textColourId, col::dim);
        lfoInfo.setJustificationType(juce::Justification::centred);

        env.addAndMakeVisible(envView);
        fAtk.attach(apvts, "amp_attack_ms", [](double v) { return juce::String(v, 1) + " ms"; });
        fDec.attach(apvts, "amp_decay_ms", [](double v) { return juce::String(juce::roundToInt(v)) + " ms"; });
        fSus.attach(apvts, "amp_sustain", pct);
        fRel.attach(apvts, "amp_release_ms", [](double v) { return juce::String(juce::roundToInt(v)) + " ms"; });
        for (auto* f : {&fAtk, &fDec, &fSus, &fRel})
            env.addAndMakeVisible(*f);

        m1.makePlaceholder();
        m2.makePlaceholder();
        control.addAndMakeVisible(m1);
        control.addAndMakeVisible(m2);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        lfo.setBounds(r.removeFromLeft(372));
        r.removeFromLeft(12);
        env.setBounds(r.removeFromLeft(480));
        r.removeFromLeft(12);
        control.setBounds(r);

        lfoInfo.setBounds(lfo.inner());

        auto e = env.inner();
        envView.setBounds(e.removeFromLeft(250));
        e.removeFromLeft(12);
        const int h = (e.getHeight() - 3 * 6) / 4;
        for (auto* f : {&fAtk, &fDec, &fSus, &fRel})
        {
            f->setBounds(e.removeFromTop(h));
            e.removeFromTop(6);
        }

        auto c = control.inner();
        m1.setBounds(c.removeFromLeft(c.getWidth() / 2));
        m2.setBounds(c);
    }

private:
    Panel lfo, env, control;
    EnvelopeView envView;
    juce::Label lfoInfo;
    Field fAtk, fDec, fSus, fRel;
    Knob m1, m2;
};

} // namespace rdw::ui
