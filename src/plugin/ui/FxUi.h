#pragma once
// Rack de efectos por casillas: solo se ven los efectos que añades (menú + EFECTO) o que están encendidos.
// Cada tarjeta tiene ON, perillas, flechas para el orden y una X para quitarla.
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
        : Panel(std::move(title), c), on_(p.apvts, onId, "ON"), left_(juce::String::fromUTF8("◀")), right_(juce::String::fromUTF8("▶")),
          close_(juce::String::fromUTF8("✕"))
    {
        addAndMakeVisible(close_);
        close_.setTooltip(U("Quitar este efecto de la pantalla (se apaga)"));
        close_.onClick = [this] {
            if (onRemove)
                onRemove();
        };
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
    std::function<void()> onRemove;

    void resized() override
    {
        close_.setBounds(getWidth() - 28, 8, 18, 22);
        right_.setBounds(getWidth() - 48, 8, 18, 22);
        left_.setBounds(getWidth() - 68, 8, 18, 22);
        on_.setBounds(getWidth() - 106, 8, 36, 22);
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
            extra_->setBounds(getWidth() - 150, 8, 34, 22);
        else if (extra_)
            extra_->setBounds(r.getX() + (i % cols) * cw + 2, r.getY() + (i / cols) * rowH + 22, cw * 2 - 4, 26);
    }

private:
    ToggleBtn on_;
    juce::TextButton left_, right_, close_;
    juce::OwnedArray<Knob> knobs_;
    std::unique_ptr<ToggleBtn> extra_;
    bool headerExtra_ = false;
    std::unique_ptr<juce::Component> graph_;
};

class FxPage : public juce::Component, private juce::ChangeListener, private juce::Timer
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

        add(p, U("MULTIBANDA"), col::orange, "fx_mb_on",
            {{"Modo", "fx_mb_mode", names({"Fold", "Soft", "Hard"})}, {"Graves", "fx_mb_low", pct}, {"Medios", "fx_mb_mid", pct}, {"Agudos", "fx_mb_high", pct},
             {"Cruce 1", "fx_mb_xlow", hz}, {"Cruce 2", "fx_mb_xhigh", hz}, {"Mezcla", "fx_mb_mix", pct}},
            std::make_unique<MbGraph>(ap, col::orange));
        add(p, "BITCRUSH", col::pink, "fx_crush_on",
            {{"Bits", "fx_crush_bits", [](double v) { return juce::String(v, 1) + " bit"; }},
             {"Rate", "fx_crush_rate", [](double v) { return juce::String(juce::roundToInt(1.0 + v * v * 47.0)) + juce::String::fromUTF8(" muestras"); }}, {"Mezcla", "fx_crush_mix", pct}},
            std::make_unique<CrushGraph>(ap, col::pink));
        add(p, "CLIPPER", col::yellow, "fx_clip_on",
            {{"Tipo", "fx_clip_type", names({"Duro", "Suave"})}, {"Drive", "fx_clip_drive", [](double v) { return "+" + juce::String(v * 24.0, 1) + " dB"; }},
             {"Techo", "fx_clip_ceil", db}, {"Mezcla", "fx_clip_mix", pct}},
            std::make_unique<ClipGraph>(ap, col::yellow));

        for (int i = 0; i < kFxN; ++i)
        {
            cards_[size_t(i)]->onMove = [this, i](int dir) { moveVisible(i, dir); };
            cards_[size_t(i)]->onRemove = [this, i] { removeFx(i); };
        }

        addBtn_.setButtonText(U("+ EFECTO"));
        addBtn_.setTooltip(U("Añade un efecto a la pantalla. Solo se ven los efectos que añades o que están encendidos"));
        addBtn_.onClick = [this] { showAddMenu(); };
        addAndMakeVisible(addBtn_);
        emptyLabel_.setText(U("Sin efectos. Pulsa + EFECTO para añadir uno"), juce::dontSendNotification);
        emptyLabel_.setJustificationType(juce::Justification::centred);
        emptyLabel_.setColour(juce::Label::textColourId, col::dim);
        addChildComponent(emptyLabel_);
        proc_.addChangeListener(this);
        startTimerHz(6);
    }
    ~FxPage() override
    {
        stopTimer();
        proc_.removeChangeListener(this);
    }

    void resized() override { layoutCards(); }

private:
    static constexpr int kFxN = RiddimWubProcessor::kFxCount;
    static constexpr int kMaxVisible = 10;

    void add(RiddimWubProcessor& p, juce::String title, juce::Colour c, const juce::String& onId, std::vector<KnobSpec> specs,
             std::unique_ptr<juce::Component> graph, const juce::String& extraId = {}, const juce::String& extraText = {})
    {
        names_.push_back(title);
        onIds_.push_back(onId);
        auto card = std::make_unique<FxCard>(p, std::move(title), c, onId, specs, std::move(graph), extraId, extraText);
        addChildComponent(*card);
        cards_.push_back(std::move(card));
    }

    void changeListenerCallback(juce::ChangeBroadcaster*) override { layoutCards(); }
    void timerCallback() override
    {
        const int m = visibleMask();
        if (m != lastMask_)
            layoutCards();
    }

    bool isOn(int fx) const { return proc_.apvts.getRawParameterValue(onIds_[size_t(fx)])->load() > 0.5f; }

    int visibleMask() const
    {
        int m = proc_.getFxPinned();
        for (int i = 0; i < kFxN; ++i)
            if (isOn(i))
                m |= 1 << i;
        return m;
    }

    void setOn(int fx, bool on)
    {
        if (auto* q = proc_.apvts.getParameter(onIds_[size_t(fx)]))
        {
            q->beginChangeGesture();
            q->setValueNotifyingHost(on ? 1.0f : 0.0f);
            q->endChangeGesture();
        }
    }

    void removeFx(int fx)
    {
        setOn(fx, false);
        proc_.setFxPinned(proc_.getFxPinned() & ~(1 << fx));
        layoutCards();
    }

    void addFx(int fx)
    {
        setOn(fx, true);
        proc_.setFxPinned(proc_.getFxPinned() | (1 << fx));
        layoutCards();
    }

    void showAddMenu()
    {
        juce::PopupMenu m;
        const int vis = visibleMask();
        int count = 0;
        for (int i = 0; i < kFxN; ++i)
            count += (vis >> i) & 1;
        const bool full = count >= kMaxVisible;
        int hidden = 0;
        for (int i = 0; i < kFxN; ++i)
            if (!((vis >> i) & 1))
            {
                m.addItem(i + 1, names_[size_t(i)], !full);
                ++hidden;
            }
        if (hidden == 0)
            m.addItem(1000, U("(todos los efectos están en pantalla)"), false);
        else if (full)
            m.addItem(1001, U("(máximo 10 a la vez: quita uno con la X)"), false);
        m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&addBtn_), [this](int r) {
            if (r >= 1 && r <= kFxN)
                addFx(r - 1);
        });
    }

    // Intercambia con el vecino visible más próximo en la dirección pedida
    void moveVisible(int fx, int dir)
    {
        const auto o = proc_.getFxOrder();
        const int vis = visibleMask();
        int slot = -1;
        for (int s = 0; s < kFxN; ++s)
            if (o[size_t(s)] == fx)
                slot = s;
        for (int t = slot + dir; t >= 0 && t < kFxN; t += dir)
            if ((vis >> o[size_t(t)]) & 1)
            {
                proc_.swapFxSlots(slot, t);
                return;
            }
    }

    void layoutCards()
    {
        lastMask_ = visibleMask();
        auto r = getLocalBounds();
        addBtn_.setBounds(r.removeFromTop(26).removeFromLeft(110));
        r.removeFromTop(8);
        const auto o = proc_.getFxOrder();
        std::vector<int> shown;
        for (int s = 0; s < kFxN; ++s)
            if ((lastMask_ >> o[size_t(s)]) & 1)
                shown.push_back(o[size_t(s)]);
        for (int i = 0; i < kFxN; ++i)
            cards_[size_t(i)]->setVisible(false);
        emptyLabel_.setVisible(shown.empty());
        emptyLabel_.setBounds(r);
        const int gap = 12, w = (r.getWidth() - 4 * gap) / 5;
        const int rows = std::max(2, (int(shown.size()) + 4) / 5), h = (r.getHeight() - gap * (rows - 1)) / rows;
        for (size_t k = 0; k < shown.size(); ++k)
        {
            auto& c = *cards_[size_t(shown[k])];
            c.setBounds(r.getX() + int(k % 5) * (w + gap), r.getY() + int(k / 5) * (h + gap), w, h);
            c.setVisible(true);
        }
    }

    RiddimWubProcessor& proc_;
    std::vector<std::unique_ptr<FxCard>> cards_;
    std::vector<juce::String> names_, onIds_;
    juce::TextButton addBtn_;
    juce::Label emptyLabel_;
    int lastMask_ = -1;
};

} // namespace rdw::ui
