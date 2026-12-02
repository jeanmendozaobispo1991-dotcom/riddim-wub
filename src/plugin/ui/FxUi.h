#pragma once
// Rack de efectos: 10 tarjetas con ON, perillas y flechas para cambiar el orden de la cadena.
#include "ModUi.h"

namespace rdw::ui
{

struct KnobSpec
{
    juce::String label, id;
    std::function<juce::String(double)> fmt;
};

class FxCard : public Panel
{
public:
    FxCard(RiddimWubProcessor& p, juce::String title, juce::Colour c, const juce::String& onId, const std::vector<KnobSpec>& specs,
           const juce::String& extraToggleId = {}, const juce::String& extraText = {})
        : Panel(std::move(title), c), on_(p.apvts, onId, "ON"), left_(juce::String::fromUTF8("◀")), right_(juce::String::fromUTF8("▶"))
    {
        addAndMakeVisible(on_);
        addAndMakeVisible(left_);
        addAndMakeVisible(right_);
        left_.onClick = [this] {
            if (onMove)
                onMove(-1);
        };
        right_.onClick = [this] {
            if (onMove)
                onMove(1);
        };
        for (const auto& s : specs)
        {
            auto* k = knobs_.add(new Knob(s.label, c));
            k->attach(p.apvts, s.id, s.fmt);
            addAndMakeVisible(k);
        }
        if (extraToggleId.isNotEmpty())
        {
            extra_ = std::make_unique<ToggleBtn>(p.apvts, extraToggleId, extraText);
            addAndMakeVisible(*extra_);
        }
    }

    std::function<void(int)> onMove;

    void resized() override
    {
        right_.setBounds(getWidth() - 28, 8, 18, 22);
        left_.setBounds(getWidth() - 48, 8, 18, 22);
        on_.setBounds(getWidth() - 86, 8, 36, 22);
        auto r = inner();
        const int cw = r.getWidth() / 2;
        int i = 0;
        for (auto* k : knobs_)
        {
            k->setBounds(r.getX() + (i % 2) * cw, r.getY() + (i / 2) * 78, cw, 78);
            ++i;
        }
        if (extra_)
            extra_->setBounds(r.getX() + (i % 2) * cw + 6, r.getY() + (i / 2) * 78 + 22, cw - 12, 26);
    }

private:
    ToggleBtn on_;
    juce::TextButton left_, right_;
    juce::OwnedArray<Knob> knobs_;
    std::unique_ptr<ToggleBtn> extra_;
};

class FxPage : public juce::Component, private juce::ChangeListener
{
public:
    explicit FxPage(RiddimWubProcessor& p) : proc_(p)
    {
        const auto names = [](std::vector<juce::String> n) {
            return [n](double v) { return n[size_t(juce::jlimit(0, int(n.size()) - 1, juce::roundToInt(v)))]; };
        };
        const auto hz = [](double v) { return v >= 1000.0 ? juce::String(v / 1000.0, 1) + " kHz" : juce::String(juce::roundToInt(v)) + " Hz"; };
        const auto db = [](double v) { return (v > 0 ? "+" : "") + juce::String(v, 1) + " dB"; };
        const auto fmtHz = [](double v) { return (v > 0 ? "+" : "") + juce::String(juce::roundToInt(v)) + " Hz"; };

        add(p, U("DISTORSIÓN"), col::orange, "fx_dist_on", {{"Modo", "fx_dist_mode", names({"Fold", "Soft", "Hard"})}, {"Drive", "fx_dist_drive", pct}, {"Mezcla", "fx_dist_mix", pct}});
        add(p, "OTT", col::violet, "fx_ott_on", {{"Depth", "fx_ott_depth", pct}, {"Time", "fx_ott_time", pct}, {"Mezcla", "fx_ott_mix", pct}});
        add(p, "EQ", col::cyan, "fx_eq_on", {{"Graves", "fx_eq_low", db}, {"Medios", "fx_eq_mid", db}, {"Freq", "fx_eq_midfreq", hz}, {"Agudos", "fx_eq_high", db}});
        add(p, "FILTRO", col::teal, "fx_flt_on", {{"Tipo", "fx_flt_type", names({"FORM", "LP", "HP", "BP", "COMB"})}, {"Corte", "fx_flt_cutoff", hz}, {"Res", "fx_flt_res", pct}, {"Mezcla", "fx_flt_mix", pct}});
        add(p, "SHIFT", col::pink, "fx_shift_on", {{"Shift", "fx_shift_hz", fmtHz}, {"Mezcla", "fx_shift_mix", pct}});
        add(p, "CHORUS", col::cyan, "fx_chorus_on", {{"Rate", "fx_chorus_rate", pct}, {"Depth", "fx_chorus_depth", pct}, {"Mezcla", "fx_chorus_mix", pct}});
        add(p, "FLANGER", col::yellow, "fx_flanger_on", {{"Rate", "fx_flanger_rate", pct}, {"Depth", "fx_flanger_depth", pct}, {"Feedback", "fx_flanger_fb", pct}, {"Mezcla", "fx_flanger_mix", pct}});
        add(p, "PHASER", col::violet, "fx_phaser_on", {{"Rate", "fx_phaser_rate", pct}, {"Depth", "fx_phaser_depth", pct}, {"Feedback", "fx_phaser_fb", pct}, {"Mezcla", "fx_phaser_mix", pct}});
        add(p, "DELAY", col::grey, "fx_delay_on", {{"Tiempo", "fx_delay_div", names({"1/16", "1/8", "1/8.", "1/4", "1/4.", "1/2", "1/1"})}, {"Feedback", "fx_delay_fb", pct}, {"Mezcla", "fx_delay_mix", pct}}, "fx_delay_ping", "PING-PONG");
        add(p, "REVERB", col::teal, "fx_reverb_on", {{U("Tamaño"), "fx_reverb_size", pct}, {"Damp", "fx_reverb_damp", pct}, {"Mezcla", "fx_reverb_mix", pct}});

        for (int i = 0; i < 10; ++i)
        {
            cards_[size_t(i)]->onMove = [this, i](int dir) {
                const auto o = proc_.getFxOrder();
                for (int s = 0; s < 10; ++s)
                    if (o[size_t(s)] == i)
                    {
                        proc_.moveFx(s, dir);
                        break;
                    }
            };
        }
        proc_.addChangeListener(this);
    }
    ~FxPage() override { proc_.removeChangeListener(this); }

    void resized() override { layoutCards(); }

private:
    void add(RiddimWubProcessor& p, juce::String title, juce::Colour c, const juce::String& onId, std::vector<KnobSpec> specs,
             const juce::String& extraId = {}, const juce::String& extraText = {})
    {
        auto card = std::make_unique<FxCard>(p, std::move(title), c, onId, specs, extraId, extraText);
        addAndMakeVisible(*card);
        cards_.push_back(std::move(card));
    }

    void changeListenerCallback(juce::ChangeBroadcaster*) override { layoutCards(); }

    void layoutCards()
    {
        const auto o = proc_.getFxOrder();
        const int gap = 12, w = (getWidth() - 4 * gap) / 5, h = (getHeight() - gap) / 2;
        for (int s = 0; s < 10; ++s)
            cards_[size_t(o[size_t(s)])]->setBounds((s % 5) * (w + gap), (s / 5) * (h + gap), w, h);
    }

    RiddimWubProcessor& proc_;
    std::vector<std::unique_ptr<FxCard>> cards_;
};

} // namespace rdw::ui
