#pragma once
// Pantallas completas: OSC (con filtros), MEZCLA (mezclador y monitor), MOD, GLOBAL y el panel inferior.
#include "FilterUi.h"
#include "FxUi.h"

namespace rdw::ui
{

// ---------------------------------------------------------------- Pantalla MEZCLA
class MixStrip : public juce::Component
{
public:
    MixStrip(APVTS& apvts, const juce::String& name, juce::Colour colour, const juce::String& levelId,
             const juce::String& panId, const juce::String& muteId, const juce::String& volId)
        : name_(name), colour_(colour), level("Nivel", colour), pan("Pan", colour), vol("Volumen", colour), mute(apvts, muteId, "MUTE")
    {
        level.attach(apvts, levelId, pct);
        pan.attach(apvts, panId, [](double v) {
            const int p = juce::roundToInt(v * 100.0);
            return p == 0 ? juce::String("C") : (p < 0 ? "L" + juce::String(-p) : "R" + juce::String(p));
        });
        vol.attach(apvts, volId, [](double v) { return v <= -59.9 ? juce::String("-inf") : (v > 0 ? "+" : "") + juce::String(v, 1) + " dB"; });
        vol.slider().setDoubleClickReturnValue(true, 0.0);
        vol.slider().setTooltip(U("Volumen de salida de esta fuente. Es independiente de Nivel, que es el que puedes automatizar o modular"));
        mute.getProperties().set("mute", true);
        addAndMakeVisible(vol);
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
        g.fillRoundedRectangle(14.0f, 12.0f, 4.0f, 16.0f, 2.0f);
        g.setColour(col::text);
        g.setFont(boldFont(13.0f, 0.1f));
        g.drawText(name_, 26, 8, getWidth() - 40, 24, juce::Justification::centredLeft);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced(12, 8).withTrimmedTop(32);
        auto knobs = r.removeFromTop(80);
        const int kw = knobs.getWidth() / 3;
        level.setBounds(knobs.removeFromLeft(kw));
        pan.setBounds(knobs.removeFromLeft(kw));
        vol.setBounds(knobs);
        r.removeFromTop(10);
        mute.setBounds(r.removeFromTop(28));
    }

private:
    juce::String name_;
    juce::Colour colour_;
    Knob level, pan, vol;
    ToggleBtn mute;
};

class MixPage : public juce::Component
{
public:
    explicit MixPage(RiddimWubProcessor& p)
        : mixer(U("MEZCLA (antes de los filtros)"), col::teal), a(p.apvts, "OSC A", col::teal, "oscA_level", "mix_pan_a", "mix_mute_a", "mix_vol_a"),
          b(p.apvts, "OSC B", col::pink, "oscB_level", "mix_pan_b", "mix_mute_b", "mix_vol_b"),
          s(p.apvts, "SUB", col::cyan, "sub_level", "mix_pan_sub", "mix_mute_sub", "mix_vol_sub"),
          n(p.apvts, "RUIDO", col::grey, "noise_level", "mix_pan_noise", "mix_mute_noise", "mix_vol_noise"),
          gun(U("DISPARO (capa de golpe para gun bass)"), col::orange),
          kGunLevel("Nivel", col::orange), kGunDrop("Caída", col::orange), kGunTime("Tiempo", col::orange), kGunBody("Cuerpo", col::orange),
          kGunClick("Click", col::orange), kGunClickMs("Largo", col::orange), kGunHard("Dureza", col::orange), kGunOct("Octava", col::orange),
          monitor(U("MONITOR DE SALIDA"), col::pink), view(p)
    {
        const auto pct = [](double v) { return juce::String(juce::roundToInt(v * 100.0)) + "%"; };
        kGunLevel.attach(p.apvts, "shot_level", pct);
        kGunDrop.attach(p.apvts, "shot_drop", [](double v) { return juce::String(v, 1) + " oct"; });
        kGunTime.attach(p.apvts, "shot_time", [](double v) { return juce::String(v, 0) + " ms"; });
        kGunBody.attach(p.apvts, "shot_body", [](double v) { return juce::String(juce::roundToInt(v)) + " ms"; });
        kGunClick.attach(p.apvts, "shot_click", pct);
        kGunClickMs.attach(p.apvts, "shot_clicktime", [](double v) { return juce::String(v, 0) + " ms"; });
        kGunClickMs.slider().setTooltip(U("Duración de la ráfaga de ruido brillante del inicio: pocos ms es un chasquido, 100 ms o más es el rugido brillante que cae"));
        kGunHard.attach(p.apvts, "shot_hard", pct);
        kGunOct.attach(p.apvts, "shot_oct", [](double v) { return (v > 0 ? "+" : "") + juce::String(juce::roundToInt(v)); });
        kGunLevel.slider().setTooltip(U("Volumen de la capa de disparo: un seno que cae de tono muy rápido al empezar cada nota, con un golpe de ruido. Se mezcla antes de los efectos"));
        kGunDrop.slider().setTooltip(U("Cuántas octavas por encima de la nota empieza el disparo antes de caer hasta ella"));
        kGunTime.slider().setTooltip(U("Rapidez de la caída de tono: pocos ms suenan a golpe seco, más ms a láser"));
        kGunBody.slider().setTooltip(U("Cuánto dura el cuerpo del disparo"));
        kGunClick.slider().setTooltip(U("Golpe de ruido al inicio, el \"clac\" del disparo"));
        kGunHard.slider().setTooltip(U("De seno limpio a casi cuadrada: más dureza, más armónicos"));
        kGunOct.slider().setTooltip(U("Registro del disparo respecto a la nota: bajarlo da un golpe más grave"));
        addAndMakeVisible(gun);
        for (auto* k : {&kGunLevel, &kGunDrop, &kGunTime, &kGunBody, &kGunClick, &kGunClickMs, &kGunHard, &kGunOct})
            gun.addAndMakeVisible(*k);
        addAndMakeVisible(mixer);
        for (auto* c : {&a, &b, &s, &n})
            mixer.addAndMakeVisible(*c);
        addAndMakeVisible(monitor);
        monitor.addAndMakeVisible(view);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        mixer.setBounds(r.removeFromTop(250));
        r.removeFromTop(12);
        gun.setBounds(r.removeFromTop(124));
        r.removeFromTop(12);
        monitor.setBounds(r);
        {
            auto gi = gun.inner();
            const int kw = gi.getWidth() / 8;
            for (auto* k : {&kGunLevel, &kGunDrop, &kGunTime, &kGunBody, &kGunClick, &kGunClickMs, &kGunHard, &kGunOct})
                k->setBounds(gi.removeFromLeft(kw));
        }
        view.setBounds(monitor.inner());

        auto in = mixer.inner();
        const int cw = (in.getWidth() - 3 * 12) / 4;
        for (auto* c : {&a, &b, &s, &n})
        {
            c->setBounds(in.removeFromLeft(cw));
            in.removeFromLeft(12);
        }
    }

private:
    Panel mixer;
    MixStrip a, b, s, n;
    Panel gun;
    Knob kGunLevel, kGunDrop, kGunTime, kGunBody, kGunClick, kGunClickMs, kGunHard, kGunOct;
    Panel monitor;
    MonitorView view;
};

// Selector de la forma del Sub: botón con el nombre y menú desplegable (más ◀ ▶ para recorrerlas)
class SubShapePicker : public juce::Component
{
public:
    SubShapePicker(juce::AudioProcessorValueTreeState& apvts, juce::Colour c) : colour_(c)
    {
        att_ = std::make_unique<juce::ParameterAttachment>(*apvts.getParameter("sub_shape"), [this](float v) {
            cur_ = juce::roundToInt(v);
            repaint();
        });
        att_->sendInitialUpdate();
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
    }
    void paint(juce::Graphics& g) override
    {
        const auto b = getLocalBounds().toFloat();
        g.setColour(col::bg0);
        g.fillRoundedRectangle(b, 8.0f);
        g.setColour(colour_.withAlpha(0.7f));
        g.drawRoundedRectangle(b.reduced(0.5f), 8.0f, 1.2f);
        g.setColour(col::text);
        g.setFont(boldFont(10.0f, 0.04f));
        g.drawText(juce::String("Forma:  ") + rdw::subShapeName(cur_) + "  " + juce::String::fromUTF8("▾"), getLocalBounds(), juce::Justification::centred);
        g.setColour(col::dim);
        g.drawText(juce::String::fromUTF8("◀"), getLocalBounds().removeFromLeft(24), juce::Justification::centred);
        g.drawText(juce::String::fromUTF8("▶"), getLocalBounds().removeFromRight(24), juce::Justification::centred);
    }
    void mouseDown(const juce::MouseEvent& e) override
    {
        if (e.x < 24)
            set((cur_ + rdw::kSubShapes - 1) % rdw::kSubShapes);
        else if (e.x > getWidth() - 24)
            set((cur_ + 1) % rdw::kSubShapes);
        else
        {
            juce::PopupMenu m;
            for (int i = 0; i < rdw::kSubShapes; ++i)
                m.addItem(i + 1, rdw::subShapeName(i), true, i == cur_);
            m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this), [this](int r) {
                if (r > 0)
                    set(r - 1);
            });
        }
    }

private:
    void set(int i) { att_->setValueAsCompleteGesture(float(i)); }
    juce::Colour colour_;
    int cur_ = 0;
    std::unique_ptr<juce::ParameterAttachment> att_;
};

// ---------------------------------------------------------------- Pantalla OSC (osciladores + filtros)
class OscPage : public juce::Component, private juce::Timer
{
public:
    explicit OscPage(RiddimWubProcessor& p)
        : oscA(p.apvts, "oscA", "OSC A", col::teal), oscB(p.apvts, "oscB", "OSC B", col::pink),
          sub("SUB + RUIDO", col::cyan), subView(ShapeView::SubSine, col::cyan),
          noiseView(ShapeView::Noise, col::grey), subShape(p.apvts, col::cyan), kSubLevel("Sub", col::cyan), kSubOct("Octava", col::cyan), kSubPitch("Pitch", col::cyan),
          kNoiseLevel("Ruido", col::grey), kNoiseTone("Tono", col::grey),
          f1(p, "flt1", "FILTRO 1", col::teal), f2(p, "flt2", "FILTRO 2", col::pink),
          subDirect(p.apvts, "sub_direct", "SUB DIRECTO"), subDry(p.apvts, "sub_dry", "LIMPIO"), rbOn(p.apvts, "sub_rb_on", "RBASS"), rbOrig(p.apvts, "sub_rb_orig", "ORIG"),
          kRbFreq("Freq", col::cyan), kRbInt("Intens.", col::cyan), kRbGain("Salida", col::cyan), parallel(p.apvts, "flt_parallel", "PARALELO")
    {
        auto& apvts = p.apvts;
        addAndMakeVisible(oscA);
        addAndMakeVisible(oscB);
        addAndMakeVisible(sub);
        sub.addAndMakeVisible(subView);
        sub.addAndMakeVisible(subShape);
        sub.addAndMakeVisible(subDry);
        sub.addAndMakeVisible(rbOn);
        sub.addAndMakeVisible(rbOrig);
        rbOn.setTooltip(U("RBass: genera armónicos del grave del Sub (como el RBass de Waves) para que se oiga en altavoces pequeños. Por debajo de Freq el Sub se sustituye por sus armónicos"));
        rbOrig.setTooltip(U("Original: mantiene el grave original además de los armónicos. Apagado, solo quedan los armónicos (efecto fundamental perdida)"));
        kRbFreq.attach(apvts, "sub_rb_freq", [](double v) { return juce::String(juce::roundToInt(v)) + " Hz"; });
        kRbInt.attach(apvts, "sub_rb_int", [](double v) { return (v > 0 ? "+" : "") + juce::String(v, 1) + " dB"; });
        kRbGain.attach(apvts, "sub_rb_gain", [](double v) { return (v > 0 ? "+" : "") + juce::String(v, 1) + " dB"; });
        kRbFreq.slider().setDoubleClickReturnValue(true, 60.0);
        kRbInt.slider().setDoubleClickReturnValue(true, 0.0);
        kRbGain.slider().setDoubleClickReturnValue(true, 0.0);
        for (auto* k : {&kRbFreq, &kRbInt, &kRbGain})
            sub.addAndMakeVisible(*k);
        subDry.setTooltip(U("Sub limpio: el Sub no pasa por filtros, distorsión, OTT ni ningún efecto; sale tal cual se sintetiza"));
        subView.bindShape(apvts, "sub_shape");
        kSubLevel.attach(apvts, "sub_level", pct);
        kSubOct.attach(apvts, "sub_octave", [](double v) {
            const int o = juce::roundToInt(v);
            return o == 0 ? juce::String("0 oct") : (o > 0 ? juce::String("+") : juce::String()) + juce::String(o) + " oct";
        });
        kSubOct.slider().setDoubleClickReturnValue(true, -1.0);
        kSubPitch.attach(apvts, "sub_pitch", [](double v) { return (v > 0 ? "+" : "") + juce::String(v, 1) + " st"; });
        kSubPitch.slider().setDoubleClickReturnValue(true, 0.0);
        kSubPitch.slider().setTooltip(U("Pitch del Sub en semitonos, pensado para modular: un LFO cuadrado rápido da el efecto machine gun, una envolvente da caídas de tono"));
        kNoiseLevel.attach(apvts, "noise_level", pct);
        kNoiseTone.attach(apvts, "noise_tone", pct);
        for (auto* k : {&kSubLevel, &kSubOct, &kSubPitch, &kNoiseLevel, &kNoiseTone})
            sub.addAndMakeVisible(*k);
        noiseTypeId_ = "noise_type";
        noiseType.setTooltip(U("Tipo de ruido: blanco, rosa, marrón, azul, crujido de vinilo, digital, metálico o viento. Se mezcla con el mando Ruido"));
        noiseType.onClick = [this, &apvts] {
            juce::PopupMenu m;
            const int cur = juce::roundToInt(apvts.getRawParameterValue(noiseTypeId_)->load());
            for (int i = 0; i < rdw::NoiseSource::kTypes; ++i)
                m.addItem(i + 1, U(rdw::NoiseSource::typeName(i)), true, i == cur);
            m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&noiseType), [this, &apvts](int r) {
                if (r > 0)
                    if (auto* q = apvts.getParameter(noiseTypeId_))
                    {
                        q->beginChangeGesture();
                        q->setValueNotifyingHost(q->convertTo0to1(float(r - 1)));
                        q->endChangeGesture();
                        updateNoiseText();
                    }
            });
        };
        noiseApvts_ = &apvts;
        sub.addAndMakeVisible(noiseType);
        updateNoiseText();
        startTimerHz(8);
        addAndMakeVisible(f1);
        addAndMakeVisible(f2);
        f1.addAndMakeVisible(subDirect);
        f2.addAndMakeVisible(parallel);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        auto top = r.removeFromTop(340);
        oscA.setBounds(top.removeFromLeft(417));
        top.removeFromLeft(12);
        oscB.setBounds(top.removeFromLeft(417));
        top.removeFromLeft(12);
        sub.setBounds(top);

        auto s = sub.inner();
        subView.setBounds(s.removeFromTop(34));
        s.removeFromTop(3);
        {
            auto row = s.removeFromTop(22);
            subDry.setBounds(row.removeFromRight(64));
            row.removeFromRight(3);
            subShape.setBounds(row);
        }
        s.removeFromTop(1);
        noiseType.setBounds(s.removeFromTop(22).reduced(0, 0));
        s.removeFromTop(1);
        spreadRow({&kSubLevel, &kSubOct, &kSubPitch, &kNoiseLevel, &kNoiseTone}, s.removeFromTop(74));
        s.removeFromTop(4);
        {
            // RBass: encendido y Original, y debajo las perillas Freq / Intensidad / Salida
            auto row = s.removeFromTop(22);
            rbOn.setBounds(row.removeFromLeft(row.getWidth() / 2).reduced(1, 0));
            rbOrig.setBounds(row.reduced(1, 0));
            s.removeFromTop(2);
            spreadRow({&kRbFreq, &kRbInt, &kRbGain}, s.removeFromTop(76));
        }

        r.removeFromTop(12);
        const int w = (r.getWidth() - 12) / 2;
        f1.setBounds(r.removeFromLeft(w));
        r.removeFromLeft(12);
        f2.setBounds(r);
        subDirect.setBounds(f1.getWidth() - 180, 8, 118, 22);
        parallel.setBounds(f2.getWidth() - 180, 8, 118, 22);
    }

private:
    void timerCallback() override { updateNoiseText(); }
    void updateNoiseText()
    {
        if (noiseApvts_ == nullptr)
            return;
        const int t = juce::roundToInt(noiseApvts_->getRawParameterValue(noiseTypeId_)->load());
        const auto text = U("Ruido:  ") + U(rdw::NoiseSource::typeName(t)) + U("   ▾");
        if (noiseType.getButtonText() != text)
            noiseType.setButtonText(text);
    }

    juce::TextButton noiseType;
    juce::String noiseTypeId_;
    juce::AudioProcessorValueTreeState* noiseApvts_ = nullptr;
    OscPanel oscA, oscB;
    Panel sub;
    ShapeView subView, noiseView;
    SubShapePicker subShape;
    Knob kSubLevel, kSubOct, kSubPitch, kNoiseLevel, kNoiseTone;
    FilterPanel f1, f2;
    ToggleBtn subDirect, subDry, rbOn, rbOrig, parallel;
    Knob kRbFreq, kRbInt, kRbGain;
};

// ---------------------------------------------------------------- Pantalla MOD
class ModPage : public juce::Component
{
public:
    explicit ModPage(RiddimWubProcessor& p)
        : proc_(p), envPanel("ENV MOD", col::orange), srcPanel("FUENTES", col::violet), listPanel("ASIGNACIONES", col::teal),
          envView(p.apvts, "menv", col::orange), fA("Ataque"), fD("Decay"), fS("Sustain"), fR("Release"),
          chipEnv(p, 3, "ENV"), chipVel(p, 4, "VELOCITY"), chipWheel(p, 5, "MOD WHEEL"), chipM1(p, 6, "MACRO 1"),
          chipM2(p, 7, "MACRO 2"), m1("Macro 1", col::violet), m2("Macro 2", col::teal), list(p)
    {
        for (int i = 0; i < 3; ++i)
        {
            lfoPanels_.add(new Panel("LFO " + juce::String(i + 1), srcColour(i)));
            lfoBodies_.add(new LfoBody(p, i, false));
            lfoChips_.add(new ModChip(p, i, "LFO " + juce::String(i + 1)));
            lfoPanels_[i]->addAndMakeVisible(lfoBodies_[i]);
            lfoPanels_[i]->addAndMakeVisible(lfoChips_[i]);
            addAndMakeVisible(lfoPanels_[i]);
        }
        addAndMakeVisible(envPanel);
        addAndMakeVisible(srcPanel);
        addAndMakeVisible(listPanel);
        envPanel.addAndMakeVisible(envView);
        fA.attach(p.apvts, "menv_attack_ms", [](double v) { return juce::String(v, 1) + " ms"; });
        fD.attach(p.apvts, "menv_decay_ms", [](double v) { return juce::String(juce::roundToInt(v)) + " ms"; });
        fS.attach(p.apvts, "menv_sustain", pct);
        fR.attach(p.apvts, "menv_release_ms", [](double v) { return juce::String(juce::roundToInt(v)) + " ms"; });
        for (auto* f : {&fA, &fD, &fS, &fR})
            envPanel.addAndMakeVisible(*f);
        for (auto* c : {&chipEnv, &chipVel, &chipWheel, &chipM1, &chipM2})
            srcPanel.addAndMakeVisible(*c);
        m1.attach(p.apvts, "macro1", pct);
        m2.attach(p.apvts, "macro2", pct);
        srcPanel.addAndMakeVisible(m1);
        srcPanel.addAndMakeVisible(m2);
        listPanel.addAndMakeVisible(list);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        auto top = r.removeFromTop(r.getHeight() * 2 / 3);
        const int w = (r.getWidth() - 24) / 3;
        for (int i = 0; i < 3; ++i)
        {
            auto cell = top.removeFromLeft(w);
            top.removeFromLeft(12);
            lfoPanels_[i]->setBounds(cell);
            lfoChips_[i]->setBounds(cell.getWidth() - 76, 8, 64, 22);
            lfoBodies_[i]->setBounds(lfoPanels_[i]->inner());
        }
        r.removeFromTop(12);
        envPanel.setBounds(r.removeFromLeft(w));
        r.removeFromLeft(12);
        srcPanel.setBounds(r.removeFromLeft(w));
        r.removeFromLeft(12);
        listPanel.setBounds(r);

        auto e = envPanel.inner();
        envView.setBounds(e.removeFromLeft(150));
        e.removeFromLeft(8);
        const int h = (e.getHeight() - 3 * 4) / 4;
        for (auto* f : {&fA, &fD, &fS, &fR})
        {
            f->setBounds(e.removeFromTop(h));
            e.removeFromTop(4);
        }

        auto sp = srcPanel.inner();
        auto row = sp.removeFromTop(22);
        const int cw = row.getWidth() / 3;
        chipEnv.setBounds(row.removeFromLeft(cw).reduced(2, 0));
        chipVel.setBounds(row.removeFromLeft(cw).reduced(2, 0));
        chipWheel.setBounds(row.reduced(2, 0));
        sp.removeFromTop(8);
        auto left = sp.removeFromLeft(sp.getWidth() / 2);
        chipM1.setBounds(left.removeFromTop(22).reduced(6, 0));
        m1.setBounds(left.removeFromTop(80));
        chipM2.setBounds(sp.removeFromTop(22).reduced(6, 0));
        m2.setBounds(sp.removeFromTop(80));

        list.setBounds(listPanel.inner());
    }

private:
    RiddimWubProcessor& proc_;
    juce::OwnedArray<Panel> lfoPanels_;
    juce::OwnedArray<LfoBody> lfoBodies_;
    juce::OwnedArray<ModChip> lfoChips_;
    Panel envPanel, srcPanel, listPanel;
    EnvelopeView envView;
    Field fA, fD, fS, fR;
    ModChip chipEnv, chipVel, chipWheel, chipM1, chipM2;
    Knob m1, m2;
    AssignList list;
};

// ---------------------------------------------------------------- Pantalla GLOBAL
class GlobalPage : public juce::Component, private juce::Timer
{
public:
    explicit GlobalPage(RiddimWubProcessor& p)
        : proc_(p), voice("VOZ", col::teal), midi("MIDI Y TEMPO", col::violet), perf("RENDIMIENTO", col::orange),
          legato(p.apvts, "legato", "Legato"), glide("Glide", col::teal)
    {
        addAndMakeVisible(voice);
        addAndMakeVisible(midi);
        addAndMakeVisible(perf);
        voice.addAndMakeVisible(legato);
        voice.addAndMakeVisible(glide);
        voice.addAndMakeVisible(voiceHint);
        glide.attach(p.apvts, "glide_ms", [](double v) { return juce::String(v, 0) + " ms"; });
        setText(voiceHint, U("Voz monofónica. Con Legato las notas ligadas no reinician la envolvente ni los LFO. Glide desliza el tono entre notas."));
        midi.addAndMakeVisible(midiText);
        setText(midiText, "");
        perf.addAndMakeVisible(perfText);
        setText(perfText, "");
    }

    void visibilityChanged() override
    {
        if (isShowing())
            startTimerHz(4);
        else
            stopTimer();
    }

    void resized() override
    {
        auto r = getLocalBounds();
        const int w = (r.getWidth() - 24) / 3;
        voice.setBounds(r.removeFromLeft(w));
        r.removeFromLeft(12);
        midi.setBounds(r.removeFromLeft(w));
        r.removeFromLeft(12);
        perf.setBounds(r);
        auto v = voice.inner();
        legato.setBounds(v.removeFromTop(30).removeFromLeft(140));
        v.removeFromTop(14);
        glide.setBounds(v.removeFromTop(80).removeFromLeft(100));
        voiceHint.setBounds(v.removeFromTop(90));
        midiText.setBounds(midi.inner());
        perfText.setBounds(perf.inner());
        timerCallback();
    }

private:
    static void setText(juce::Label& l, const juce::String& t)
    {
        l.setText(t, juce::dontSendNotification);
        l.setFont(boldFont(11.0f));
        l.setColour(juce::Label::textColourId, col::dim);
        l.setJustificationType(juce::Justification::topLeft);
    }

    void timerCallback() override
    {
        setText(midiText, U("Tempo del DAW: ") + juce::String(proc_.hostBpm(), 1) + U(" BPM (si el DAW no lo envía se usa 140).\n\n"
                                                                                       "Mod wheel (CC1): ") +
                              juce::String(juce::roundToInt(proc_.liveSource(5) * 127.0f)) + U("\nVelocity: ") +
                              juce::String(juce::roundToInt(proc_.liveSource(4) * 127.0f)) +
                              U("\n\nLas dos son fuentes que se arrastran a cualquier perilla."));
        setText(perfText, "CPU: " + juce::String(proc_.cpuLoad() * 100.0f, 1) + U(" % de un núcleo (aprox.)\n\n"
                                                                                  "Distorsión y drive de filtro usan ADAA, así que no necesitan sobremuestreo.\n"
                                                                                  "Unison máximo: 7 voces.\n"
                                                                                  "Un efecto apagado se salta por completo.\n"
                                                                                  "Las colas de delay y reverb se detienen tras 8 s sin señal."));
    }

    RiddimWubProcessor& proc_;
    Panel voice, midi, perf;
    ToggleBtn legato;
    Knob glide;
    juce::Label voiceHint, midiText, perfText;
};

// ---------------------------------------------------------------- Panel inferior
class Dock : public juce::Component
{
public:
    explicit Dock(RiddimWubProcessor& p)
        : lfo("LFO", col::pink), env("AMP ENV", col::orange), control("CONTROL", col::violet), envView(p.apvts, "amp", col::orange),
          fAtk("Ataque"), fDec("Decay"), fSus("Sustain"), fRel("Release"), chipEnv(p, 3, "ENV"), chipVel(p, 4, "VEL"),
          chipWheel(p, 5, "WHEEL"), chipM1(p, 6, "M1"), chipM2(p, 7, "M2"), m1("Macro 1", col::violet), m2("Macro 2", col::teal)
    {
        addAndMakeVisible(lfo);
        addAndMakeVisible(env);
        addAndMakeVisible(control);

        for (int i = 0; i < 3; ++i)
        {
            bodies_.add(new LfoBody(p, i, true));
            chips_.add(new ModChip(p, i, juce::String(i + 1)));
            lfo.addAndMakeVisible(bodies_[i]);
            lfo.addAndMakeVisible(chips_[i]);
            chips_[i]->onClick = [this, i] { select(i); };
        }
        select(0);

        env.addAndMakeVisible(envView);
        fAtk.attach(p.apvts, "amp_attack_ms", [](double v) { return juce::String(v, 1) + " ms"; });
        fDec.attach(p.apvts, "amp_decay_ms", [](double v) { return juce::String(juce::roundToInt(v)) + " ms"; });
        fSus.attach(p.apvts, "amp_sustain", pct);
        fRel.attach(p.apvts, "amp_release_ms", [](double v) { return juce::String(juce::roundToInt(v)) + " ms"; });
        for (auto* f : {&fAtk, &fDec, &fSus, &fRel})
            env.addAndMakeVisible(*f);

        for (auto* c : {&chipEnv, &chipVel, &chipWheel, &chipM1, &chipM2})
            control.addAndMakeVisible(*c);
        m1.attach(p.apvts, "macro1", pct);
        m2.attach(p.apvts, "macro2", pct);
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

        for (int i = 0; i < 3; ++i)
        {
            chips_[i]->setBounds(76 + i * 44, 8, 40, 22);
            bodies_[i]->setBounds(lfo.inner());
        }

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
        auto row = c.removeFromTop(22);
        const int cw = row.getWidth() / 3;
        chipEnv.setBounds(row.removeFromLeft(cw).reduced(2, 0));
        chipVel.setBounds(row.removeFromLeft(cw).reduced(2, 0));
        chipWheel.setBounds(row.reduced(2, 0));
        c.removeFromTop(6);
        auto left = c.removeFromLeft(c.getWidth() / 2);
        chipM1.setBounds(left.removeFromTop(20).reduced(10, 0));
        m1.setBounds(left.removeFromTop(78));
        chipM2.setBounds(c.removeFromTop(20).reduced(10, 0));
        m2.setBounds(c.removeFromTop(78));
    }

private:
    void select(int i)
    {
        for (int k = 0; k < 3; ++k)
        {
            bodies_[k]->setVisible(k == i);
            chips_[k]->setSelected(k == i);
        }
    }

    Panel lfo, env, control;
    juce::OwnedArray<LfoBody> bodies_;
    juce::OwnedArray<ModChip> chips_;
    EnvelopeView envView;
    Field fAtk, fDec, fSus, fRel;
    ModChip chipEnv, chipVel, chipWheel, chipM1, chipM2;
    Knob m1, m2;
};

} // namespace rdw::ui
