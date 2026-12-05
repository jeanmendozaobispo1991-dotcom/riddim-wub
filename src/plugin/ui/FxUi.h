#pragma once
// Rack de efectos: 10 tarjetas con ON, perillas y flechas para cambiar el orden de la cadena.
#include "FilterUi.h"
#include "ModUi.h"
#include "Viz.h"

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
           std::unique_ptr<juce::Component> graph, const juce::String& extraToggleId = {}, const juce::String& extraText = {})
        : Panel(std::move(title), c), on_(p.apvts, onId, "ON"), left_(juce::String::fromUTF8("◀")), right_(juce::String::fromUTF8("▶"))
    {
        graph_ = std::move(graph);
        if (graph_)
            addAndMakeVisible(*graph_);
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
            headerExtra_ = extraText == "MB";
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
        if (graph_)
        {
            graph_->setBounds(r.removeFromTop(knobs_.size() >= 7 ? 92 : 124));
            r.removeFromTop(6);
        }
        const int cols = knobs_.size() >= 7 ? 4 : 3, cw = r.getWidth() / cols, rowH = knobs_.size() >= 7 ? 62 : 70;
        int i = 0;
        for (auto* k : knobs_)
        {
            k->setBounds(r.getX() + (i % cols) * cw, r.getY() + (i / cols) * rowH, cw, rowH);
            ++i;
        }
        if (extra_ && headerExtra_)
            extra_->setBounds(getWidth() - 130, 8, 34, 22);
        else if (extra_)
            extra_->setBounds(r.getX() + (i % cols) * cw + 2, r.getY() + (i / cols) * rowH + 22, cw * 2 - 4, 26);
    }

private:
    ToggleBtn on_;
    juce::TextButton left_, right_;
    juce::OwnedArray<Knob> knobs_;
    std::unique_ptr<ToggleBtn> extra_;
    bool headerExtra_ = false;
    std::unique_ptr<juce::Component> graph_;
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

        auto& ap = p.apvts;
        add(p, U("DISTORSIÓN"), col::orange, "fx_dist_on", {{"Modo", "fx_dist_mode", names({"Fold", "Soft", "Hard"})}, {"Drive", "fx_dist_drive", pct}, {"Mezcla", "fx_dist_mix", pct}},
            std::make_unique<DistGraph>(ap, col::orange));
        const auto ms = [](double v) { return v < 10.0 ? juce::String(v, 1) + " ms" : juce::String(juce::roundToInt(v)) + " ms"; };
        add(p, "OTT", col::violet, "fx_ott_on",
            {{"Depth", "fx_ott_depth", pct}, {"Umbral", "fx_ott_thresh", pct}, {"Down", "fx_ott_down", pct},
             {"Up", "fx_ott_up", pct}, {"Ataque", "fx_ott_atk", ms}, {"Release", "fx_ott_rel", ms},
             {"Entrada", "fx_ott_in", db}, {"Gain", "fx_ott_out", db}},
            std::make_unique<OttGraph>(p, col::violet), "fx_ott_multi", "MB");
        add(p, "EQ", col::cyan, "fx_eq_on", {{"Graves", "fx_eq_low", db}, {"Medios", "fx_eq_mid", db}, {"Freq", "fx_eq_midfreq", hz}, {"Agudos", "fx_eq_high", db}},
            std::make_unique<EqGraph>(ap, col::cyan));
        add(p, "FILTRO", col::teal, "fx_flt_on", {{"Tipo", "fx_flt_type", names({"FORM", "LP", "HP", "BP", "COMB"})}, {"Corte", "fx_flt_cutoff", hz}, {"Res", "fx_flt_res", pct}, {"Mezcla", "fx_flt_mix", pct}},
            std::make_unique<FilterView>(ap, "fx_flt_type", "fx_flt_cutoff", "fx_flt_res", juce::String(), "fx_flt_mix", col::teal));
        add(p, "SHIFT", col::pink, "fx_shift_on", {{"Shift", "fx_shift_hz", fmtHz}, {"Mezcla", "fx_shift_mix", pct}},
            std::make_unique<ShiftGraph>(ap, col::pink));
        add(p, "CHORUS", col::cyan, "fx_chorus_on", {{"Rate", "fx_chorus_rate", pct}, {"Depth", "fx_chorus_depth", pct}, {"Mezcla", "fx_chorus_mix", pct}},
            std::make_unique<ModFxGraph>(ap, col::cyan, ModFxGraph::Chorus, "fx_chorus"));
        add(p, "FLANGER", col::yellow, "fx_flanger_on", {{"Rate", "fx_flanger_rate", pct}, {"Depth", "fx_flanger_depth", pct}, {"Feedback", "fx_flanger_fb", pct}, {"Mezcla", "fx_flanger_mix", pct}},
            std::make_unique<ModFxGraph>(ap, col::yellow, ModFxGraph::Flanger, "fx_flanger"));
        add(p, "PHASER", col::violet, "fx_phaser_on", {{"Rate", "fx_phaser_rate", pct}, {"Depth", "fx_phaser_depth", pct}, {"Feedback", "fx_phaser_fb", pct}, {"Mezcla", "fx_phaser_mix", pct}},
            std::make_unique<ModFxGraph>(ap, col::violet, ModFxGraph::Phaser, "fx_phaser"));
        add(p, "DELAY", col::grey, "fx_delay_on", {{"Tiempo", "fx_delay_div", names({"1/16", "1/8", "1/8.", "1/4", "1/4.", "1/2", "1/1"})}, {"Feedback", "fx_delay_fb", pct}, {"Mezcla", "fx_delay_mix", pct}},
            std::make_unique<DelayGraph>(ap, col::grey), "fx_delay_ping", "PING-PONG");
        add(p, "REVERB", col::teal, "fx_reverb_on", {{U("TAMAÑO"), "fx_reverb_size", pct}, {"Decay", "fx_reverb_decay", [](double v) { return juce::String(0.25 * std::pow(48.0, v), 1) + " s"; }},
             {"PRE", "fx_reverb_pre", [](double v) { return juce::String(juce::roundToInt(v * 200.0)) + " ms"; }},
             {"Damp", "fx_reverb_damp", pct}, {U("DIFUSIÓN"), "fx_reverb_diff", pct}, {"Mod", "fx_reverb_mod", pct}, {"Mezcla", "fx_reverb_mix", pct}},
            std::make_unique<ReverbGraph>(ap, col::teal));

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
             std::unique_ptr<juce::Component> graph, const juce::String& extraId = {}, const juce::String& extraText = {})
    {
        auto card = std::make_unique<FxCard>(p, std::move(title), c, onId, specs, std::move(graph), extraId, extraText);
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
