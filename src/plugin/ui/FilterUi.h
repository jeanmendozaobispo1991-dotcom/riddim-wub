#pragma once
// Pantalla de filtros: curva de respuesta con un punto arrastrable (corte y resonancia) y controles.
#include "ModUi.h"

#include <complex>

namespace rdw::ui
{

class FilterView : public juce::Component
{
public:
    FilterView(APVTS& apvts, const juce::String& prefix, juce::Colour colour)
        : FilterView(apvts, prefix + "_type", prefix + "_cutoff", prefix + "_res", prefix + "_vowel", prefix + "_mix", colour, prefix + "_on")
    {
    }

    // Con ids explícitos: también sirve para el filtro de la cadena de efectos (sin vocal)
    FilterView(APVTS& apvts, const juce::String& typeId, const juce::String& cutId, const juce::String& resId,
               const juce::String& vowelId, const juce::String& mixId, juce::Colour colour, const juce::String& onId = {})
        : colour_(colour)
    {
        if (onId.isNotEmpty())
        {
            aOn_ = std::make_unique<juce::ParameterAttachment>(*apvts.getParameter(onId), [this](float v) {
                on_ = v > 0.5f;
                repaint();
            });
            aOn_->sendInitialUpdate();
        }
        const auto bind = [&](const juce::String& id, float& target, std::unique_ptr<juce::ParameterAttachment>& att) {
            if (id.isEmpty())
                return;
            att = std::make_unique<juce::ParameterAttachment>(*apvts.getParameter(id), [this, &target](float v) {
                target = v;
                repaint();
            });
            att->sendInitialUpdate();
        };
        bind(typeId, type_, aType_);
        bind(cutId, cutoff_, aCut_);
        bind(resId, res_, aRes_);
        bind(vowelId, vowel_, aVowel_);
        bind(mixId, mix_, aMix_);
    }

    void paint(juce::Graphics& g) override
    {
        const auto b = getLocalBounds().toFloat();
        g.setColour(col::bg0);
        g.fillRoundedRectangle(b, 10.0f);
        g.setColour(col::line);
        for (float f : {100.0f, 1000.0f, 10000.0f})
            g.drawVerticalLine(juce::roundToInt(xOf(f)), 4.0f, b.getHeight() - 4.0f);
        g.setColour(col::dim);
        g.setFont(boldFont(9.0f));
        for (float f : {100.0f, 1000.0f, 10000.0f})
            g.drawText(f >= 1000.0f ? juce::String(int(f / 1000.0f)) + " kHz" : juce::String(int(f)) + " Hz",
                       juce::Rectangle<int>(juce::roundToInt(xOf(f)) + 3, getHeight() - 14, 44, 12), juce::Justification::centredLeft);
        g.setColour(col::line);
        for (float d : {-24.0f, -12.0f, 0.0f, 12.0f})
            g.drawHorizontalLine(juce::roundToInt(yOf(d)), 4.0f, b.getWidth() - 4.0f);

        juce::Path p;
        constexpr int n = 160;
        for (int i = 0; i < n; ++i)
        {
            const double f = 20.0 * std::pow(1000.0, double(i) / double(n - 1));
            const float x = b.getWidth() * float(i) / float(n - 1), y = yOf(float(magDb(f)));
            i == 0 ? p.startNewSubPath(x, y) : p.lineTo(x, y);
        }
        juce::Path fill(p);
        fill.lineTo(b.getWidth(), b.getHeight());
        fill.lineTo(0.0f, b.getHeight());
        fill.closeSubPath();
        const auto lineCol = on_ ? colour_ : col::dim.withAlpha(0.6f);
        g.setColour(lineCol.withAlpha(on_ ? 0.16f : 0.08f));
        g.fillPath(fill);
        g.setColour(lineCol);
        g.strokePath(p, juce::PathStrokeType(2.0f));
        if (!on_)
        {
            g.setColour(col::dim);
            g.setFont(boldFont(10.0f, 0.06f));
            g.drawText(U("FILTRO APAGADO · pulsa ON"), getLocalBounds().withTrimmedBottom(getHeight() / 2).reduced(10, 6), juce::Justification::centredTop);
        }

        // Punto de corte y resonancia
        const auto h = handle();
        g.setColour(col::text);
        g.fillEllipse(h.x - 6.0f, h.y - 6.0f, 12.0f, 12.0f);
        g.setColour(colour_);
        g.drawEllipse(h.x - 6.0f, h.y - 6.0f, 12.0f, 12.0f, 2.0f);
        g.setColour(col::line2);
        g.drawRoundedRectangle(b.reduced(0.5f), 10.0f, 1.0f);
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        aCut_->beginGesture();
        aRes_->beginGesture();
        drag(e.position);
    }
    void mouseDrag(const juce::MouseEvent& e) override { drag(e.position); }
    void mouseUp(const juce::MouseEvent&) override
    {
        aCut_->endGesture();
        aRes_->endGesture();
    }

private:
    float xOf(float hz) const { return float(getWidth()) * std::log(hz / 20.0f) / std::log(1000.0f); }
    float yOf(float db) const { return float(getHeight()) * (1.0f - (db + 36.0f) / 66.0f); }
    juce::Point<float> handle() const
    {
        return {xOf(cutoff_), float(getHeight()) * (0.85f - 0.7f * res_)};
    }

    void drag(juce::Point<float> p)
    {
        const float f = 20.0f * std::pow(1000.0f, juce::jlimit(0.0f, 1.0f, p.x / float(getWidth())));
        aCut_->setValueAsPartOfGesture(juce::jlimit(20.0f, 20000.0f, f));
        aRes_->setValueAsPartOfGesture(juce::jlimit(0.0f, 1.0f, (0.85f - p.y / float(getHeight())) / 0.7f));
    }

    // Respuesta en frecuencia (analógica equivalente) en dB
    double magDb(double f) const
    {
        using C = std::complex<double>;
        const double fc = std::max(20.0, double(cutoff_));
        const auto bp = [&](double fr, double k) {
            const double w = f / fr;
            return C(0.0, k * w) / C(1.0 - w * w, k * w);
        };
        C h;
        const int t = juce::roundToInt(type_);
        if (t == rdw::kFormant)
        {
            float f1, f2;
            rdw::vowelFormants(vowel_, f1, f2);
            const double s = rdw::formantScale(float(fc));
            h = 1.1 * (0.9 * bp(f1 * s, 1.0 / (4.0 + res_ * 10.0)) + 0.7 * bp(f2 * s, 1.0 / (6.0 + res_ * 14.0)));
        }
        else if (t == rdw::kComb)
        {
            const double fb = 0.2 + 0.78 * double(res_), w = 2.0 * rdw::kPi * f / 48000.0, d = 48000.0 / std::clamp(fc, 40.0, 19000.0);
            h = (1.0 - 0.5 * fb) / (1.0 - fb * std::polar(1.0, -w * d));
        }
        else
        {
            const double w = f / fc, k = 1.0 / double(rdw::qFromRes(res_));
            const C den(1.0 - w * w, k * w);
            h = t == rdw::kLowpass ? C(1.0) / den : (t == rdw::kHighpass ? C(-w * w) / den : C(0.0, k * w) / den);
        }
        h = (1.0 - double(mix_)) + double(mix_) * h;
        return 20.0 * std::log10(std::max(std::abs(h), 1.0e-4));
    }

    juce::Colour colour_;
    bool on_ = true;
    std::unique_ptr<juce::ParameterAttachment> aOn_;
    float type_ = 1, cutoff_ = 20000, res_ = 0.2f, vowel_ = 0, mix_ = 1;
    std::unique_ptr<juce::ParameterAttachment> aType_, aCut_, aRes_, aVowel_, aMix_;
};

class FilterPanel : public Panel
{
public:
    FilterPanel(RiddimWubProcessor& p, const juce::String& prefix, const juce::String& title, juce::Colour c)
        : Panel(title, c), on_(p.apvts, prefix + "_on", "ON"),
          types_(p.apvts, prefix + "_type", {"FORM", "LP", "HP", "BP", "COMB"}, c), view_(p.apvts, prefix, c),
          kCut_("Corte", c), kRes_("Resonancia", c), kDrive_("Drive", c), kMix_("Mezcla", c), kVowel_("Vocal", c)
    {
        addAndMakeVisible(on_);
        addAndMakeVisible(types_);
        addAndMakeVisible(view_);
        kCut_.attach(p.apvts, prefix + "_cutoff", [](double v) {
            return v >= 1000.0 ? juce::String(v / 1000.0, 1) + " kHz" : juce::String(juce::roundToInt(v)) + " Hz";
        });
        kRes_.attach(p.apvts, prefix + "_res", pct);
        kDrive_.attach(p.apvts, prefix + "_drive", pct);
        kMix_.attach(p.apvts, prefix + "_mix", pct);
        kVowel_.attach(p.apvts, prefix + "_vowel", [](double v) {
            static const char* n[5] = {"A", "E", "I", "O", "U"};
            const double x = v * 4.0;
            const int i = juce::jlimit(0, 4, juce::roundToInt(x));
            return juce::String(n[i]) + (std::abs(x - i) > 0.15 ? "~" : "");
        });
        for (auto* k : {&kCut_, &kRes_, &kDrive_, &kMix_, &kVowel_})
            addAndMakeVisible(*k);
        typeAtt_ = std::make_unique<juce::ParameterAttachment>(*p.apvts.getParameter(prefix + "_type"), [this](float v) {
            kVowel_.setEnabled(juce::roundToInt(v) == rdw::kFormant);
            kVowel_.setAlpha(juce::roundToInt(v) == rdw::kFormant ? 1.0f : 0.4f);
        });
        typeAtt_->sendInitialUpdate();
    }

    void resized() override
    {
        on_.setBounds(getWidth() - 62, 8, 48, 22);
        auto r = inner();
        types_.setBounds(r.removeFromTop(24));
        r.removeFromTop(6);
        view_.setBounds(r.removeFromTop(std::max(60, r.getHeight() - 84)));
        r.removeFromTop(6);
        spreadRow({&kCut_, &kRes_, &kDrive_, &kMix_, &kVowel_}, r.removeFromTop(78));
    }

private:
    ToggleBtn on_;
    ChoiceRow types_;
    FilterView view_;
    Knob kCut_, kRes_, kDrive_, kMix_, kVowel_;
    std::unique_ptr<juce::ParameterAttachment> typeAtt_;
};

} // namespace rdw::ui
