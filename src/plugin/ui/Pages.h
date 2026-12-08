#pragma once
// Piezas de interfaz y pantallas de RIDDIM·WUB.
// Cada fase del plugin activa los controles de su pantalla; los que aún no tienen función se ven
// atenuados y marcados "PRÓXIMAMENTE", para que la interfaz completa ya se pueda revisar.
#include "../../dsp/WavetableBank.h"
#include "../PluginProcessor.h"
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

        g.setColour(col::line2.withAlpha(0.5f)); // filo de luz arriba
        g.drawLine(16.0f, 1.0f, b.getWidth() - 16.0f, 1.0f, 1.0f);
        g.setColour(accent_.withAlpha(0.22f)); // punto con brillo
        g.fillEllipse(11.0f, 14.0f, 13.0f, 13.0f);
        g.setColour(accent_);
        g.fillEllipse(14.0f, 17.0f, 7.0f, 7.0f);
        g.setColour(col::text);
        g.setFont(boldFont(13.5f, 0.05f));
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
// Perilla con nombre y valor. Si el parámetro es modulable acepta fuentes arrastradas encima
// (LFO, ENV, Macros...), dibuja un anillo de color con la cantidad y un punto con el valor en vivo.
class Knob : public juce::Component,
             public juce::DragAndDropTarget,
             private juce::ChangeListener,
             private juce::Timer
{
public:
    Knob(juce::String name, juce::Colour colour = col::teal) : name_(std::move(name))
    {
        slider_.setSliderStyle(juce::Slider::RotaryVerticalDrag); // arriba sube, abajo baja (sin mezclar ejes)
        slider_.setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
        slider_.setRotaryParameters(juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
        slider_.setColour(juce::Slider::rotarySliderFillColourId, colour);
        slider_.setDoubleClickReturnValue(true, 0.0);
        slider_.addMouseListener(this, false);
        addAndMakeVisible(slider_);

        for (auto* l : {&nameLabel_, &valueLabel_})
        {
            l->setJustificationType(juce::Justification::centred);
            l->setInterceptsMouseClicks(false, false);
            addAndMakeVisible(*l);
        }
        nameLabel_.setFont(boldFont(10.5f, 0.06f));
        nameLabel_.setColour(juce::Label::textColourId, col::dim);
        nameLabel_.setText(name_.toUpperCase(), juce::dontSendNotification);
        valueLabel_.setFont(boldFont(11.0f));
        valueLabel_.setColour(juce::Label::textColourId, col::text);
        slider_.onValueChange = [this] { refresh(); repaint(); };
    }

    ~Knob() override
    {
        if (proc_ != nullptr)
            proc_->removeChangeListener(this);
    }

    // Conecta la perilla a un parámetro. `fmt` convierte el valor a texto (por ejemplo 45%)
    void attach(APVTS& apvts, const juce::String& id, std::function<juce::String(double)> fmt)
    {
        attachment_ = std::make_unique<APVTS::SliderAttachment>(apvts, id, slider_);
        slider_.textFromValueFunction = std::move(fmt); // después: el attachment pone su propio texto
        // Opciones discretas (Modo, Tipo, Tiempo...): flechas para cambiar de uno en uno y arrastre con pasos cortos
        {
            const double iv = slider_.getInterval(), n = slider_.getRange().getLength() / std::max(iv, 1.0e-9);
            discrete_ = iv >= 1.0 && n <= 24.0;
            if (discrete_)
                slider_.setMouseDragSensitivity(juce::jmax(60, int(26.0 * n)));
        }
        if (auto* p = dynamic_cast<RiddimWubProcessor*>(&apvts.processor))
        {
            const int d = RiddimWubProcessor::indexOf(id);
            if (RiddimWubProcessor::isModulatable(d))
            {
                proc_ = p;
                dest_ = d;
                proc_->addChangeListener(this);
                refreshMods();
            }
        }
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

    void paintOverChildren(juce::Graphics& g) override
    {
        if (discrete_ && slider_.isEnabled())
        {
            // Flechas ◀ ▶ a los lados del valor
            const auto vb = valueLabel_.getBounds().toFloat();
            const float cy = vb.getCentreY();
            const bool atMin = slider_.getValue() <= slider_.getMinimum() + 1.0e-6;
            const bool atMax = slider_.getValue() >= slider_.getMaximum() - 1.0e-6;
            juce::Path l, r;
            l.addTriangle(5.0f, cy, 11.0f, cy - 4.0f, 11.0f, cy + 4.0f);
            r.addTriangle(float(getWidth()) - 5.0f, cy, float(getWidth()) - 11.0f, cy - 4.0f, float(getWidth()) - 11.0f, cy + 4.0f);
            g.setColour(atMin ? col::dim.withAlpha(0.25f) : col::dim);
            g.fillPath(l);
            g.setColour(atMax ? col::dim.withAlpha(0.25f) : col::dim);
            g.fillPath(r);
        }
        if (hover_ || flash_ > 0)
        {
            g.setColour((flash_ > 0 ? col::red : col::teal).withAlpha(0.8f));
            g.drawRoundedRectangle(slider_.getBounds().toFloat().expanded(6.0f), 12.0f, 1.5f);
        }
        if (!hasMods_ || proc_ == nullptr)
            return;

        const auto c = slider_.getBounds().toFloat().getCentre();
        const float rr = float(slider_.getWidth()) * 0.5f + 3.0f;
        const float a0 = juce::MathConstants<float>::pi * 1.25f, a1 = juce::MathConstants<float>::pi * 2.75f;
        const float norm = float(slider_.valueToProportionOfLength(slider_.getValue()));
        float live = norm;
        for (int s = 0; s < RiddimWubProcessor::kSlots; ++s)
        {
            const auto m = proc_->getMod(dest_, s);
            if (m.src < 0)
                continue;
            const float lo = juce::jlimit(0.0f, 1.0f, std::min(norm, norm + m.amount));
            const float hi = juce::jlimit(0.0f, 1.0f, std::max(norm, norm + m.amount));
            if (hi > lo)
            {
                juce::Path arc;
                arc.addCentredArc(c.x, c.y, rr, rr, 0.0f, a0 + lo * (a1 - a0), a0 + hi * (a1 - a0), true);
                g.setColour(srcColour(m.src));
                g.strokePath(arc, juce::PathStrokeType(3.0f));
            }
            live += m.amount * proc_->liveSource(m.src);
        }
        live = juce::jlimit(0.0f, 1.0f, live);
        const float ang = a0 + live * (a1 - a0);
        g.setColour(col::text);
        g.fillEllipse(c.x + std::sin(ang) * rr - 2.5f, c.y - std::cos(ang) * rr - 2.5f, 5.0f, 5.0f);
    }

    // ---- Arrastrar y soltar
    bool isInterestedInDragSource(const SourceDetails& d) override
    {
        return proc_ != nullptr && sourceOf(d) >= 0 && proc_->canAssign(dest_, sourceOf(d));
    }
    void itemDragEnter(const SourceDetails&) override
    {
        hover_ = true;
        repaint();
    }
    void itemDragExit(const SourceDetails&) override
    {
        hover_ = false;
        repaint();
    }
    void itemDropped(const SourceDetails& d) override
    {
        hover_ = false;
        if (proc_ != nullptr && proc_->assignMod(dest_, sourceOf(d)) < 0)
        {
            flash_ = 12; // ya tiene 2 fuentes
            startTimerHz(30);
        }
        repaint();
    }

    // Clic derecho: cantidad de cada fuente o quitarla
    void mouseDown(const juce::MouseEvent& e) override
    {
        // Clic en las flechas junto al valor: cambia de opción de uno en uno
        if (discrete_ && !e.mods.isPopupMenu() && e.eventComponent == this && e.y >= valueLabel_.getY() - 3)
        {
            const double dir = e.x < getWidth() / 2 ? -1.0 : 1.0;
            slider_.setValue(juce::jlimit(slider_.getMinimum(), slider_.getMaximum(), slider_.getValue() + dir * slider_.getInterval()),
                             juce::sendNotificationSync);
            return;
        }
        if (!e.mods.isPopupMenu() || proc_ == nullptr)
            return;
        juce::PopupMenu menu;
        bool any = false;
        for (int s = 0; s < RiddimWubProcessor::kSlots; ++s)
        {
            const auto m = proc_->getMod(dest_, s);
            if (m.src < 0)
                continue;
            any = true;
            juce::PopupMenu sub;
            sub.addItem(1000 + s * 100, "Quitar");
            sub.addSeparator();
            for (int k = 0; k < 8; ++k)
            {
                const int pctv = (k < 4 ? 100 - 25 * k : -25 * (k - 3));
                sub.addItem(1000 + s * 100 + 1 + k, (pctv > 0 ? "+" : "") + juce::String(pctv) + "%");
            }
            menu.addSubMenu(juce::String(RiddimWubProcessor::sourceName(m.src)) + "   " +
                                juce::String(juce::roundToInt(m.amount * 100.0f)) + "%",
                            sub);
        }
        if (!any)
            menu.addItem(1, U("Arrastra una fuente (LFO, ENV, Macro...) sobre la perilla"), false);
        juce::Component::SafePointer<Knob> self(this);
        menu.showMenuAsync(juce::PopupMenu::Options(), [self](int r) {
            if (self == nullptr || r < 1000)
                return;
            const int s = (r - 1000) / 100, k = (r - 1000) % 100;
            if (k == 0)
                self->proc_->removeMod(self->dest_, s);
            else
            {
                const int pctv = ((k - 1) < 4 ? 100 - 25 * (k - 1) : -25 * ((k - 1) - 3));
                self->proc_->setModAmount(self->dest_, s, float(pctv) / 100.0f);
            }
        });
    }

    void visibilityChanged() override
    {
        if (!isShowing())
            stopTimer();
        else
            refreshMods();
    }

private:
    static int sourceOf(const SourceDetails& d)
    {
        const auto t = d.description.toString();
        return t.startsWith("modsrc:") ? t.fromFirstOccurrenceOf(":", false, false).getIntValue() : -1;
    }

    void refreshMods()
    {
        hasMods_ = false;
        if (proc_ != nullptr)
            for (int s = 0; s < RiddimWubProcessor::kSlots; ++s)
                hasMods_ = hasMods_ || proc_->getMod(dest_, s).src >= 0;
        if (hasMods_ && isShowing())
            startTimerHz(30);
        else if (flash_ <= 0)
            stopTimer();
        repaint();
    }

    void changeListenerCallback(juce::ChangeBroadcaster*) override { refreshMods(); }
    void timerCallback() override
    {
        if (flash_ > 0)
            --flash_;
        if (hasMods_ || flash_ >= 0)
            repaint();
        if (!hasMods_ && flash_ <= 0)
            stopTimer();
    }

    void refresh() { valueLabel_.setText(slider_.getTextFromValue(slider_.getValue()), juce::dontSendNotification); }

    juce::String name_;
    juce::Slider slider_;
    juce::Label nameLabel_, valueLabel_;
    std::unique_ptr<APVTS::SliderAttachment> attachment_;
    RiddimWubProcessor* proc_ = nullptr;
    int dest_ = -1;
    bool hasMods_ = false, hover_ = false, discrete_ = false;
    int flash_ = 0;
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
        setSliderSnapsToMousePosition(false); // el arrastre es relativo: un clic ya no salta de valor
    }

    // Campos con valores enteros (OCT, SEMI...): flechas ◀ ▶, rueda y arrastre de un paso cada ~12 px
    void mouseDown(const juce::MouseEvent& e) override
    {
        if (!stepper_ || e.mods.isPopupMenu() || !isEnabled())
            return Slider::mouseDown(e);
        const int w = getWidth();
        if (e.x < 18 || e.x > w - 18)
        {
            step(e.x < 18 ? -1 : 1);
            dragging_ = false;
            return;
        }
        dragging_ = true;
        dragStart_ = getValue();
    }
    void mouseDrag(const juce::MouseEvent& e) override
    {
        if (!stepper_)
            return Slider::mouseDrag(e);
        if (dragging_)
            setValue(juce::jlimit(getMinimum(), getMaximum(), dragStart_ + std::round(double(e.x - e.getMouseDownX()) / 12.0) * getInterval()),
                     juce::sendNotificationSync);
    }
    void mouseUp(const juce::MouseEvent& e) override
    {
        if (!stepper_)
            return Slider::mouseUp(e);
        dragging_ = false;
    }
    void mouseDoubleClick(const juce::MouseEvent& e) override
    {
        if (!stepper_ || (e.x >= 18 && e.x <= getWidth() - 18))
            Slider::mouseDoubleClick(e);
    }
    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wd) override
    {
        if (!stepper_)
            return Slider::mouseWheelMove(e, wd);
        if (wd.deltaY != 0.0f)
            step(wd.deltaY > 0.0f ? 1 : -1);
    }

    void attach(APVTS& apvts, const juce::String& id, std::function<juce::String(double)> fmt)
    {
        attachment_ = std::make_unique<APVTS::SliderAttachment>(apvts, id, *this);
        textFromValueFunction = std::move(fmt); // después: el attachment pone su propio texto
        stepper_ = getInterval() >= 1.0 && getRange().getLength() <= 40.0;
        getProperties().set("stepper", stepper_);
        repaint();
    }

    void makePlaceholder(const juce::String& text = "-")
    {
        setRange(0.0, 1.0);
        textFromValueFunction = [text](double) { return text; };
        setEnabled(false);
    }

private:
    void step(int dir)
    {
        setValue(juce::jlimit(getMinimum(), getMaximum(), getValue() + double(dir) * getInterval()), juce::sendNotificationSync);
    }

    std::unique_ptr<APVTS::SliderAttachment> attachment_;
    bool stepper_ = false, dragging_ = false;
    double dragStart_ = 0.0;
};

// ---------------------------------------------------------------- Vista de la onda (pseudo-3D)
class WavetableView : public juce::Component, private juce::Timer
{
public:
    WavetableView(APVTS& apvts, const juce::String& posId, const juce::String& tableId, juce::Colour colour)
        : pos_(apvts.getRawParameterValue(posId)), tab_(apvts.getRawParameterValue(tableId)), colour_(colour)
    {
        rebuild(juce::roundToInt(tab_->load()));
        startTimerHz(30); // visibilityChanged no avisa cuando se muestra el padre: el temporizador corre siempre
    }

    void rebuild(int tab)
    {
        shown_ = tab;
        const auto& bank = uiBank();
        constexpr int n = 160;
        for (int i = 0; i < kLines; ++i)
        {
            const int frame = juce::roundToInt(float(i) / float(kLines - 1) * float(rdw::WavetableBank::kFrames - 1));
            const float* t = bank.table(tab, frame, 3); // mipmap suave (64 armónicos) para dibujar
            auto& line = lines_[size_t(i)];
            line.resize(n);
            for (int k = 0; k < n; ++k)
                line[size_t(k)] = t[k * rdw::WavetableBank::kSize / n];
        }
    }

    void paint(juce::Graphics& g) override
    {
        const auto b = getLocalBounds().toFloat();
        g.setColour(col::bg0);
        g.fillRoundedRectangle(b, 10.0f);
        g.setColour(col::line2);
        g.drawRoundedRectangle(b.reduced(0.5f), 10.0f, 1.0f);

        const int active = juce::roundToInt(pos_->load() * float(kLines - 1));
        const float w = b.getWidth() * 0.62f, H = b.getHeight();
        const float amp = std::min(26.0f, H * 0.17f), top = amp + 8.0f, bottom = amp * 0.5f + 8.0f;
        const float shift = (b.getWidth() - w) * 0.5f / float(kLines - 1) * 1.6f;

        // De atrás hacia adelante: la línea activa queda al frente con relleno degradado
        for (int i = kLines - 1; i >= 0; --i)
        {
            const float x0 = 20.0f + shift * float(kLines - 1 - i), base = top + (H - top - bottom) * float(kLines - 1 - i) / float(kLines - 1);
            juce::Path p;
            const auto& line = lines_[size_t(i)];
            for (size_t k = 0; k < line.size(); ++k)
            {
                const float x = x0 + w * float(k) / float(line.size() - 1);
                const float y = base - line[k] * amp;
                k == 0 ? p.startNewSubPath(x, y) : p.lineTo(x, y);
            }
            if (i == active)
            {
                juce::Path fill(p);
                fill.lineTo(x0 + w, base + amp * 0.5f);
                fill.lineTo(x0, base + amp * 0.5f);
                fill.closeSubPath();
                g.setGradientFill(juce::ColourGradient(colour_.withAlpha(0.30f), 0.0f, base - amp,
                                                       colour_.withAlpha(0.0f), 0.0f, base + amp * 0.5f, false));
                g.fillPath(fill);
                g.setColour(colour_.withAlpha(0.18f)); // brillo
                g.strokePath(p, juce::PathStrokeType(7.0f));
                g.setColour(colour_.withAlpha(0.30f));
                g.strokePath(p, juce::PathStrokeType(4.0f));
                g.setColour(colour_);
                g.strokePath(p, juce::PathStrokeType(2.2f));
            }
            else
            {
                g.setColour(col::dim.withAlpha(0.22f + 0.16f * float(kLines - 1 - i) / float(kLines - 1)));
                g.strokePath(p, juce::PathStrokeType(1.1f));
            }
        }
    }

private:
    void timerCallback() override
    {
        if (!isShowing())
            return;
        const float p = pos_->load();
        const int t = juce::roundToInt(tab_->load());
        if (t != shown_)
        {
            rebuild(t);
            repaint();
        }
        if (p != last_)
        {
            last_ = p;
            repaint();
        }
    }

    static constexpr int kLines = 10;
    std::atomic<float>* pos_;
    std::atomic<float>* tab_;
    int shown_ = 0;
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

    // El Sub dibuja la forma elegida
    void bindShape(juce::AudioProcessorValueTreeState& apvts, const juce::String& id)
    {
        att_ = std::make_unique<juce::ParameterAttachment>(*apvts.getParameter(id), [this](float v) {
            shape_ = juce::roundToInt(v);
            repaint();
        });
        att_->sendInitialUpdate();
    }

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
                const float y = cy - rdw::subWave(shape_, std::fmod(double(t) * 1.5, 1.0), 0.0) * a;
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
    int shape_ = 0;
    std::unique_ptr<juce::ParameterAttachment> att_;
    Kind kind_;
    juce::Colour colour_;
};

// ---------------------------------------------------------------- Vista del ADSR
class EnvelopeView : public juce::Component, private juce::Timer
{
public:
    explicit EnvelopeView(APVTS& apvts, const juce::String& prefix = "amp", juce::Colour colour = col::teal)
        : a_(apvts.getRawParameterValue(prefix + "_attack_ms")), d_(apvts.getRawParameterValue(prefix + "_decay_ms")),
          s_(apvts.getRawParameterValue(prefix + "_sustain")), r_(apvts.getRawParameterValue(prefix + "_release_ms")),
          colour_(colour)
    {
        // El ADSR de amplitud llega hasta 200 ms de ataque; el de modulación hasta 2 s
        maxAttack_ = (prefix == "amp") ? 200.0f : 2000.0f;
        maxDecay_ = (prefix == "amp") ? 2000.0f : 4000.0f;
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
        const float a = 0.05f + std::sqrt(a_->load() / maxAttack_) * 0.25f;
        const float d = 0.08f + std::sqrt(d_->load() / maxDecay_) * 0.3f;
        const float r = 0.08f + std::sqrt(r_->load() / maxDecay_) * 0.3f;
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
        g.setGradientFill(juce::ColourGradient(colour_.withAlpha(0.28f), 0.0f, top, colour_.withAlpha(0.0f), 0.0f, bot, false));
        g.fillPath(fill);
        g.setColour(colour_);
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
    juce::Colour colour_;
    float maxAttack_ = 200.0f, maxDecay_ = 2000.0f;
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
class OscPanel : public Panel, private juce::Timer
{
public:
    OscPanel(APVTS& apvts, const juce::String& prefix, const juce::String& title, juce::Colour colour)
        : Panel(title, colour), view(apvts, prefix + "_pos", prefix + "_table", colour), apvts_(apvts), tableId_(prefix + "_table"), table(""),
          kPos(U("Pos."), colour), kWarp1("Bend", colour), kWarp2("Sync", colour), kLevel("Nivel", colour),
          kVoices("Voces", colour), kDetune("Detune", colour), kBlend("Blend", colour), kStereo(U("Ancho"), colour), kFm("FM", colour), kPitch("Pitch", colour), fOct("Oct"), fSemi("Semi"),
          fFine("Fino"), fPhase("Fase"), fRand("Rand")
    {
        addAndMakeVisible(view);
        addAndMakeVisible(table);
        table.onClick = [this] { showTableMenu(); };
        prevT.setButtonText(U("◀"));
        nextT.setButtonText(U("▶"));
        prevT.onClick = [this] { stepTable(-1); };
        nextT.onClick = [this] { stepTable(1); };
        addAndMakeVisible(prevT);
        addAndMakeVisible(nextT);
        updateTableText();
        startTimerHz(10);

        kPos.attach(apvts, prefix + "_pos", pct);
        kLevel.attach(apvts, prefix + "_level", pct);
        kVoices.attach(apvts, prefix + "_voices", [](double v) { return juce::String(juce::roundToInt(v)); });
        kVoices.slider().setDoubleClickReturnValue(true, prefix == "oscA" ? 3.0 : 1.0);
        kDetune.attach(apvts, prefix + "_detune", pct);
        kBlend.attach(apvts, prefix + "_blend", pct);
        kStereo.attach(apvts, prefix + "_stereo", pct);
        kFm.attach(apvts, prefix + "_fm", pct);
        kFm.slider().setTooltip(prefix == "oscA" ? U("FM: el Osc B modula la fase del Osc A (síntesis FM). La frecuencia de B (OCT/SEMI/FINO) fija la razón. B puede estar a 0 de nivel y seguir modulando")
                                        : U("FM: el Osc A modula la fase del Osc B. La frecuencia de A fija la razón"));
        kPitch.attach(apvts, prefix + "_pitch", [](double v) { return (v > 0 ? "+" : "") + juce::String(v, 1) + " st"; });
        kPitch.slider().setDoubleClickReturnValue(true, 0.0);
        kPitch.slider().setTooltip(U("Pitch: desplazamiento en semitonos pensado para modular (caída de tono con la envolvente, sirenas con un LFO). Arrastra una fuente de modulación a este mando"));
        kWarp1.attach(apvts, prefix + "_warp1", pct);
        kWarp2.attach(apvts, prefix + "_warp2", pct);
        for (auto* k : {&kPos, &kWarp1, &kWarp2, &kLevel, &kVoices, &kDetune, &kBlend, &kStereo, &kFm, &kPitch})
            addAndMakeVisible(*k);

        fOct.attach(apvts, prefix + "_oct", signedInt);
        fSemi.attach(apvts, prefix + "_semi", signedInt);
        fFine.attach(apvts, prefix + "_fine", [](double v) { return (v > 0 ? "+" : "") + juce::String(v, 0) + " ct"; });
        fPhase.attach(apvts, prefix + "_phase", pct);
        fRand.attach(apvts, prefix + "_rand", pct);
        for (auto* f : {&fOct, &fSemi, &fFine, &fPhase, &fRand})
        {
            f->setDoubleClickReturnValue(true, 0.0);
            addAndMakeVisible(*f);
        }
    }

    void resized() override
    {
        auto a = inner();
        auto row = a.removeFromTop(26);
        prevT.setBounds(row.removeFromLeft(28));
        nextT.setBounds(row.removeFromRight(28));
        table.setBounds(row.reduced(4, 0));
        a.removeFromTop(6);
        auto fields = a.removeFromBottom(24);
        a.removeFromBottom(4);
        auto knobs = a.removeFromBottom(78);
        a.removeFromBottom(4);
        view.setBounds(a);
        spreadRow({&kPos, &kWarp1, &kWarp2, &kLevel, &kVoices, &kDetune, &kBlend, &kStereo, &kFm, &kPitch}, knobs);
        spreadRow({&fOct, &fSemi, &fFine, &fPhase, &fRand}, fields, 24);
    }

private:
    void timerCallback() override { updateTableText(); }

    void updateTableText()
    {
        const int t = juce::roundToInt(apvts_.getRawParameterValue(tableId_)->load());
        const auto text = U("Tabla de ondas:  ") + U(rdw::WavetableBank::tableName(t)) + U("   ▾");
        if (table.getButtonText() != text)
            table.setButtonText(text);
    }

    void stepTable(int d)
    {
        const int n = rdw::WavetableBank::kTables;
        const int cur = juce::roundToInt(apvts_.getRawParameterValue(tableId_)->load());
        if (auto* p = apvts_.getParameter(tableId_))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost(p->convertTo0to1(float((cur + d + n) % n)));
            p->endChangeGesture();
        }
        updateTableText();
    }

    void showTableMenu()
    {
        juce::PopupMenu m;
        const int cur = juce::roundToInt(apvts_.getRawParameterValue(tableId_)->load());
        for (int i = 0; i < rdw::WavetableBank::kTables; ++i)
            m.addItem(i + 1, U(rdw::WavetableBank::tableName(i)), true, i == cur);
        juce::Component::SafePointer<OscPanel> self(this);
        m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&table), [self](int r) {
            if (self == nullptr || r == 0)
                return;
            if (auto* p = self->apvts_.getParameter(self->tableId_))
            {
                p->beginChangeGesture();
                p->setValueNotifyingHost(p->convertTo0to1(float(r - 1)));
                p->endChangeGesture();
            }
            self->updateTableText();
        });
    }

    WavetableView view;
    APVTS& apvts_;
    juce::String tableId_;
    juce::TextButton table, prevT, nextT;
    Knob kPos, kWarp1, kWarp2, kLevel, kVoices, kDetune, kBlend, kStereo, kFm, kPitch;
    Field fOct, fSemi, fFine, fPhase, fRand;
};

// ---------------------------------------------------------------- Pantalla OSC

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

} // namespace rdw::ui
