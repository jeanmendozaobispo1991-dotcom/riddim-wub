#pragma once
// Piezas de modulación: filas de opciones, fuentes arrastrables, editor de forma del LFO,
// panel de LFO y lista de asignaciones.
#include "Pages.h"

namespace rdw::ui
{

// ---------------------------------------------------------------- Fila de opciones (parámetro entero)
class ChoiceRow : public juce::Component
{
public:
    ChoiceRow(APVTS& apvts, const juce::String& id, const juce::StringArray& labels, juce::Colour colour = col::teal)
        : colour_(colour)
    {
        for (int i = 0; i < labels.size(); ++i)
        {
            auto* b = buttons_.add(new juce::TextButton(labels[i]));
            b->onClick = [this, i] {
                if (attach_)
                    attach_->setValueAsCompleteGesture(float(i));
            };
            addAndMakeVisible(b);
        }
        attach_ = std::make_unique<juce::ParameterAttachment>(*apvts.getParameter(id), [this](float v) { update(v); });
        attach_->sendInitialUpdate();
    }

    void setTooltips(const juce::StringArray& t)
    {
        for (int i = 0; i < buttons_.size() && i < t.size(); ++i)
            buttons_[i]->setTooltip(t[i]);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        const int n = buttons_.size(), w = r.getWidth() / std::max(n, 1);
        for (auto* b : buttons_)
            b->setBounds(r.removeFromLeft(w).reduced(1, 0));
    }

private:
    void update(float v)
    {
        for (int i = 0; i < buttons_.size(); ++i)
            buttons_[i]->setToggleState(i == juce::roundToInt(v), juce::dontSendNotification);
    }
    juce::Colour colour_;
    juce::OwnedArray<juce::TextButton> buttons_;
    std::unique_ptr<juce::ParameterAttachment> attach_;
};

// Botón interruptor enlazado a un parámetro booleano
class ToggleBtn : public juce::TextButton
{
public:
    ToggleBtn(APVTS& apvts, const juce::String& id, const juce::String& text) : juce::TextButton(text)
    {
        setClickingTogglesState(true);
        att_ = std::make_unique<APVTS::ButtonAttachment>(apvts, id, *this);
    }

private:
    std::unique_ptr<APVTS::ButtonAttachment> att_;
};

// ---------------------------------------------------------------- Fuente de modulación arrastrable
class ModChip : public juce::Component, private juce::Timer
{
public:
    ModChip(RiddimWubProcessor& p, int src, juce::String text) : proc_(p), src_(src), text_(std::move(text)) {}

    std::function<void()> onClick;
    void setSelected(bool s)
    {
        selected_ = s;
        repaint();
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
        const auto c = srcColour(src_);
        const auto b = getLocalBounds().toFloat().reduced(0.5f);
        g.setColour(c.withAlpha(selected_ ? 0.32f : 0.14f));
        g.fillRoundedRectangle(b, 8.0f);
        g.setColour(c);
        g.drawRoundedRectangle(b, 8.0f, selected_ ? 1.6f : 1.0f);
        g.setFont(boldFont(10.0f, 0.06f));
        g.drawText(text_, getLocalBounds().withTrimmedBottom(4), juce::Justification::centred);

        // Valor en vivo: barra fina abajo (los LFO van de -1 a 1)
        const float v = proc_.sourceUsed(src_) ? proc_.liveSource(src_) : 0.0f; // sin destinos: quieto
        const float u = src_ <= 2 ? 0.5f + 0.5f * v : v;
        g.fillRoundedRectangle(b.getX() + 6.0f, b.getBottom() - 5.0f, std::max(2.0f, (b.getWidth() - 12.0f) * juce::jlimit(0.0f, 1.0f, u)), 2.0f, 1.0f);
    }

    void mouseUp(const juce::MouseEvent& e) override
    {
        if (!dragged_ && onClick && e.mods.isLeftButtonDown() == false)
            onClick();
        dragged_ = false;
    }

    void mouseDrag(const juce::MouseEvent& e) override
    {
        if (!dragged_ && e.getDistanceFromDragStart() > 5)
            if (auto* c = juce::DragAndDropContainer::findParentDragContainerFor(this))
            {
                dragged_ = true;
                c->startDragging("modsrc:" + juce::String(src_), this);
            }
    }

private:
    void timerCallback() override { repaint(); }
    RiddimWubProcessor& proc_;
    int src_;
    juce::String text_;
    bool selected_ = false, dragged_ = false;
};

// ---------------------------------------------------------------- Editor de la forma del LFO
class ShapeEditor : public juce::Component, private juce::Timer
{
public:
    ShapeEditor(RiddimWubProcessor& p, int lfo, juce::Colour c) : proc_(p), lfo_(lfo), colour_(c)
    {
        startTimerHz(30); // siempre activo: visibilityChanged no avisa cuando se muestra el padre
    }

    void setGrid(int x, int y, bool snap)
    {
        gx_ = x;
        gy_ = y;
        snap_ = snap;
        repaint();
    }

    // Con scope = true se reserva abajo una franja que muestra la historia de lo que sale del LFO
    void setScope(bool on) { scope_ = on; }

    void paint(juce::Graphics& g) override
    {
        const auto full = getLocalBounds().toFloat();
        auto b = full;
        juce::Rectangle<float> scopeArea;
        if (scope_)
        {
            scopeArea = b.removeFromBottom(46.0f);
            b.removeFromBottom(6.0f);
        }
        const float W = b.getWidth(), H = b.getHeight();

        g.setColour(col::bg0);
        g.fillRoundedRectangle(b, 10.0f);
        g.setColour(col::line);
        for (int i = 1; i < gx_; ++i)
            g.drawVerticalLine(juce::roundToInt(W * float(i) / float(gx_)), 4.0f, H - 4.0f);
        for (int j = 1; j < gy_; ++j)
            g.drawHorizontalLine(juce::roundToInt(H * float(j) / float(gy_)), 4.0f, W - 4.0f);
        g.setColour(col::line2);
        g.drawHorizontalLine(juce::roundToInt(H * 0.5f), 4.0f, W - 4.0f);

        const int n = RiddimWubProcessor::kShapePoints;
        const auto nodes = proc_.getNodes(lfo_);
        const auto yOf = [&](float v) { return H * (0.5f - 0.46f * v); };
        juce::Path p;
        constexpr int steps = 220;
        for (int i = 0; i <= steps; ++i)
        {
            const float x = float(i) / float(steps);
            const float xx = W * x, yy = yOf(RiddimWubProcessor::evalNodes(nodes, x));
            i == 0 ? p.startNewSubPath(xx, yy) : p.lineTo(xx, yy);
        }
        juce::Path fill(p);
        fill.lineTo(W, H * 0.5f);
        fill.lineTo(0.0f, H * 0.5f);
        fill.closeSubPath();
        g.setColour(colour_.withAlpha(0.22f));
        g.fillPath(fill);
        g.setColour(colour_);
        g.strokePath(p, juce::PathStrokeType(2.0f));

        // Estado de la sincronización con el DAW (para saber si el LFO está anclado a la línea de tiempo)
        {
            const auto* sy = proc_.apvts.getRawParameterValue("lfo" + juce::String(lfo_ + 1) + "_sync");
            const auto* an = proc_.apvts.getRawParameterValue("lfo" + juce::String(lfo_ + 1) + "_anchor");
            if (sy && an && sy->load() > 0.5f && an->load() > 0.5f && !compactStatusHidden())
            {
                const bool ok = proc_.hostSynced();
                g.setFont(boldFont(8.5f, 0.04f));
                g.setColour(ok ? col::teal : col::dim);
                g.drawText(ok ? U("● ANCLADO AL DAW") : (proc_.hostPlaying() ? U("○ DAW SIN POSICIÓN") : U("○ LIBRE (DAW parado)")),
                           juce::Rectangle<int>(int(W) - 170, 4, 164, 12), juce::Justification::centredRight);
            }
        }

        // Puntos y asas de curvatura (como en Vital/Serum)
        if (!pen_)
        {
            for (size_t j = 0; j + 1 < nodes.size(); ++j)
            {
                const auto h = handlePos(nodes, j, W, H);
                if (h.x < 0.0f)
                    continue;
                const bool hot = int(j) == hoverHandle_ || int(j) == dragHandle_;
                g.setColour(col::bg0);
                g.fillEllipse(h.x - 4.0f, h.y - 4.0f, 8.0f, 8.0f);
                g.setColour(hot ? col::text : colour_.withAlpha(0.8f));
                g.drawEllipse(h.x - 4.0f, h.y - 4.0f, 8.0f, 8.0f, 1.4f);
            }
            for (size_t j = 0; j < nodes.size(); ++j)
            {
                const float x = W * nodes[j].x, y = yOf(nodes[j].y);
                const bool hot = int(j) == hoverNode_ || int(j) == dragNode_;
                const float r = hot ? 6.5f : 5.0f;
                g.setColour(colour_);
                g.fillEllipse(x - r, y - r, 2.0f * r, 2.0f * r);
                g.setColour(hot ? col::text : col::bg0);
                g.drawEllipse(x - r, y - r, 2.0f * r, 2.0f * r, 1.6f);
            }
        }
        else
        {
            g.setColour(col::yellow.withAlpha(0.9f));
            g.setFont(boldFont(9.0f, 0.05f));
            g.drawText(U("LÁPIZ · arrastra para dibujar"), juce::Rectangle<int>(8, int(H) - 18, int(W) - 40, 14), juce::Justification::centredLeft);
        }

        // Posición actual: línea, punto sobre la curva y nivel de salida real (tras Rise, Delay y Smooth)
        const float ph = dispPhase_, live = active_ ? dispValue_ : 0.0f;
        if (active_)
        {
            const float px = W * ph;
            const float curve = proc_.getShape(lfo_, juce::jlimit(0, n - 1, int(ph * float(n))));
            g.setColour(col::text.withAlpha(0.35f));
            g.drawVerticalLine(juce::roundToInt(px), 2.0f, H - 2.0f);
            const float oy = H * (0.5f - 0.46f * live);
            g.setColour(col::text.withAlpha(0.5f));
            g.drawHorizontalLine(juce::roundToInt(oy), px, W - 22.0f);
            g.setColour(col::text);
            g.fillEllipse(px - 4.0f, H * (0.5f - 0.46f * curve) - 4.0f, 8.0f, 8.0f);
            g.setColour(colour_);
            g.fillEllipse(px - 6.0f, oy - 6.0f, 12.0f, 12.0f);
            g.setColour(col::bg0);
            g.drawEllipse(px - 6.0f, oy - 6.0f, 12.0f, 12.0f, 2.0f);


        }
        // Medidor vertical con el valor y su porcentaje
        const float mx = W - 16.0f;
        g.setColour(col::line);
        g.fillRoundedRectangle(mx, 8.0f, 6.0f, H - 16.0f, 3.0f);
        g.setColour(colour_);
        const float y0 = H * 0.5f, y1 = H * (0.5f - 0.46f * live);
        g.fillRoundedRectangle(mx, std::min(y0, y1), 6.0f, std::max(2.0f, std::abs(y1 - y0)), 3.0f);
        g.setColour(col::text);
        g.setFont(boldFont(10.0f));
        if (active_)
            g.drawText((live >= 0 ? "+" : "") + juce::String(juce::roundToInt(live * 100.0f)) + "%", juce::Rectangle<int>(int(W) - 70, 6, 50, 14),
                   juce::Justification::centredRight);

        // A qué perillas está conectado, o un aviso si no lo está
        g.setFont(boldFont(10.0f));
        const auto dest = destinations();
        if (dest.isEmpty())
        {
            g.setColour(col::dim.withAlpha(0.8f));
            g.drawText(W > 330.0f ? U("Sin destino: arrastra el chip del LFO sobre una perilla") : U("Sin destino"), juce::Rectangle<int>(8, 6, int(W) - 80, 14), juce::Justification::centredLeft);
        }
        else
        {
            g.setColour(colour_);
            g.drawText(U("→ ") + dest, juce::Rectangle<int>(8, 6, int(W) - 80, 14), juce::Justification::centredLeft);
        }

        g.setColour(col::line2);
        g.drawRoundedRectangle(b.reduced(0.5f), 10.0f, 1.0f);

        if (scope_)
        {
            g.setColour(col::bg0);
            g.fillRoundedRectangle(scopeArea, 8.0f);
            g.setColour(col::line);
            g.drawHorizontalLine(juce::roundToInt(scopeArea.getCentreY()), scopeArea.getX() + 4.0f, scopeArea.getRight() - 4.0f);
            juce::Path tr;
            for (int i = 0; i < kHist; ++i)
            {
                const float v = hist_[size_t((head_ + i) % kHist)];
                const float x = scopeArea.getX() + 6.0f + (scopeArea.getWidth() - 12.0f) * float(i) / float(kHist - 1);
                const float y = scopeArea.getCentreY() - v * (scopeArea.getHeight() * 0.42f);
                i == 0 ? tr.startNewSubPath(x, y) : tr.lineTo(x, y);
            }
            g.setColour(colour_);
            g.strokePath(tr, juce::PathStrokeType(1.6f));
            g.setColour(col::dim);
            g.setFont(boldFont(9.0f));
            g.drawText(U("SALIDA REAL (últimos 4 s)"), scopeArea.toNearestInt().reduced(8, 2), juce::Justification::topLeft);
            g.setColour(col::line2);
            g.drawRoundedRectangle(scopeArea.reduced(0.5f), 8.0f, 1.0f);
        }
    }

    void setPen(bool on)
    {
        pen_ = on;
        repaint();
    }

    void mouseMove(const juce::MouseEvent& e) override
    {
        if (pen_)
            return;
        const auto nodes = proc_.getNodes(lfo_);
        const int hn = hitNode(nodes, e.position), hh = hn >= 0 ? -1 : hitHandle(nodes, e.position);
        if (hn != hoverNode_ || hh != hoverHandle_)
        {
            hoverNode_ = hn;
            hoverHandle_ = hh;
            repaint();
        }
    }
    void mouseExit(const juce::MouseEvent&) override
    {
        hoverNode_ = hoverHandle_ = -1;
        repaint();
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        last_ = -1;
        dragNode_ = dragHandle_ = -1;
        if (pen_)
        {
            if (!e.mods.isPopupMenu())
                paintAt(e.position);
            return;
        }
        auto nodes = proc_.getNodes(lfo_);
        const int hn = hitNode(nodes, e.position), hh = hn >= 0 ? -1 : hitHandle(nodes, e.position);
        if (e.mods.isPopupMenu())
        {
            showMenu(e.position, hn);
            return;
        }
        if (e.getNumberOfClicks() >= 2)
        {
            if (hn >= 0)
            {
                if (hn > 0 && hn + 1 < int(nodes.size()))
                {
                    nodes.erase(nodes.begin() + hn);
                    commit(nodes);
                }
            }
            else if (hh >= 0)
            {
                nodes[size_t(hh)].k = 1.0f;
                commit(nodes);
            }
            else
                addNodeAt(nodes, e.position);
            return;
        }
        dragNode_ = hn;
        dragHandle_ = hh;
        if (hn < 0 && hh < 0)
            return;
        proc_.beginShapeEdit();
    }
    void mouseDrag(const juce::MouseEvent& e) override
    {
        if (pen_)
        {
            paintAt(e.position);
            return;
        }
        if (dragNode_ < 0 && dragHandle_ < 0)
            return;
        auto nodes = proc_.getNodes(lfo_);
        const float W = float(getWidth()), H = shapeH();
        const bool snap = snap_ && !e.mods.isAltDown();
        if (dragNode_ >= 0 && size_t(dragNode_) < nodes.size())
        {
            auto& q = nodes[size_t(dragNode_)];
            float v = juce::jlimit(-1.0f, 1.0f, (0.5f - e.position.y / H) / 0.46f);
            float x = juce::jlimit(0.0f, 1.0f, e.position.x / W);
            if (snap)
            {
                v = std::round((v * 0.5f + 0.5f) * float(gy_)) / float(gy_) * 2.0f - 1.0f;
                x = std::round(x * float(gx_)) / float(gx_);
            }
            q.y = v;
            if (dragNode_ > 0 && size_t(dragNode_) + 1 < nodes.size())
                q.x = juce::jlimit(nodes[size_t(dragNode_) - 1].x + 0.004f, nodes[size_t(dragNode_) + 1].x - 0.004f, x);
        }
        else if (dragHandle_ >= 0 && size_t(dragHandle_) + 1 < nodes.size())
        {
            auto& a = nodes[size_t(dragHandle_)];
            const auto& b = nodes[size_t(dragHandle_) + 1];
            const float m = juce::jlimit(-1.0f, 1.0f, (0.5f - e.position.y / H) / 0.46f);
            if (std::abs(b.y - a.y) > 0.02f)
            {
                const float frac = juce::jlimit(0.03f, 0.97f, (m - a.y) / (b.y - a.y));
                a.k = juce::jlimit(0.15f, 8.0f, std::log(frac) / std::log(0.5f));
            }
        }
        proc_.setNodes(lfo_, nodes);
        repaint();
    }
    void mouseUp(const juce::MouseEvent&) override
    {
        last_ = -1;
        dragNode_ = dragHandle_ = -1;
        proc_.commitShapes();
        repaint();
    }

private:
    void timerCallback() override
    {
        if (!isShowing())
            return;
        // Solo se muestra el proceso del LFO mientras suena una nota; sin sonido todo queda quieto y vacío
        const float ph = proc_.liveLfoPhase(lfo_), live = proc_.liveSource(lfo_);
        idle_ = ph == lastPhase_ ? idle_ + 1 : 0;
        lastPhase_ = ph;
        const bool nowActive = idle_ < 6 && proc_.noteActive() && proc_.sourceUsed(lfo_); // un LFO sin destinos no se mueve
        if (nowActive)
        {
            active_ = true;
            dispPhase_ = ph;
            dispValue_ = live;
            hist_[size_t(head_)] = dispValue_;
            head_ = (head_ + 1) % kHist;
            repaint();
        }
        else if (active_)
        {
            active_ = false;
            hist_.fill(0.0f);
            repaint();
        }
    }

    float shapeH() const { return scope_ ? float(getHeight()) - 52.0f : float(getHeight()); }

    bool compactStatusHidden() const { return getWidth() < 300; }
    using Nodes = std::vector<RiddimWubProcessor::ShapeNode>;
    float yPix(float v) const { return shapeH() * (0.5f - 0.46f * v); }

    // Asa de curvatura de un tramo: en el punto medio de su curva. x < 0 si el tramo no tiene asa
    juce::Point<float> handlePos(const Nodes& n, size_t j, float W, float H) const
    {
        const auto& a = n[j];
        const auto& b = n[j + 1];
        if ((b.x - a.x) * W < 26.0f || std::abs(b.y - a.y) < 0.04f)
            return {-1.0f, -1.0f};
        const float v = a.y + (b.y - a.y) * std::pow(0.5f, a.k);
        return {W * (a.x + b.x) * 0.5f, H * (0.5f - 0.46f * v)};
    }
    int hitNode(const Nodes& n, juce::Point<float> p) const
    {
        const float W = float(getWidth());
        for (size_t j = 0; j < n.size(); ++j)
            if (p.getDistanceFrom({W * n[j].x, yPix(n[j].y)}) < 10.0f)
                return int(j);
        return -1;
    }
    int hitHandle(const Nodes& n, juce::Point<float> p) const
    {
        for (size_t j = 0; j + 1 < n.size(); ++j)
        {
            const auto h = handlePos(n, j, float(getWidth()), shapeH());
            if (h.x >= 0.0f && p.getDistanceFrom(h) < 9.0f)
                return int(j);
        }
        return -1;
    }
    void commit(const Nodes& n)
    {
        proc_.setNodes(lfo_, n);
        proc_.commitShapes();
        repaint();
    }
    void addNodeAt(Nodes n, juce::Point<float> p)
    {
        float x = juce::jlimit(0.02f, 0.98f, p.x / float(getWidth()));
        if (snap_)
            x = juce::jlimit(0.02f, 0.98f, std::round(x * float(gx_)) / float(gx_));
        for (const auto& q : n)
            if (std::abs(q.x - x) < 0.01f)
                return;
        const float y = RiddimWubProcessor::evalNodes(n, x);
        size_t at = 1;
        while (at < n.size() && n[at].x < x)
            ++at;
        n.insert(n.begin() + long(at), {x, y, 1.0f});
        commit(n);
    }
    void showMenu(juce::Point<float> pos, int node)
    {
        juce::PopupMenu m;
        auto nodes = proc_.getNodes(lfo_);
        m.addItem(1, U("Añadir punto aquí"));
        m.addItem(2, U("Borrar punto"), node > 0 && node + 1 < int(nodes.size()));
        m.addSeparator();
        const juce::String names[6] = {"Seno", U("Triángulo"), "Rampa subida", "Sierra bajada", "Cuadrada", "Aleatoria"};
        for (int k = 0; k < 6; ++k)
            m.addItem(10 + k, "Forma: " + names[k]);
        m.addItem(20, U("Reiniciar curvas (rectas)"));
        m.showMenuAsync(juce::PopupMenu::Options(), [this, pos, node](int r) {
            auto n = proc_.getNodes(lfo_);
            if (r == 1)
                addNodeAt(n, pos);
            else if (r == 2 && node > 0 && node + 1 < int(n.size()))
            {
                n.erase(n.begin() + node);
                commit(n);
            }
            else if (r >= 10 && r < 16)
            {
                proc_.fillShapePreset(lfo_, r - 10);
                proc_.commitShapes();
                repaint();
            }
            else if (r == 20)
            {
                for (auto& q : n)
                    q.k = 1.0f;
                commit(n);
            }
        });
    }

    // Texto con los destinos de este LFO (hasta 3 y "+N")
    juce::String destinations() const
    {
        juce::StringArray names;
        for (const auto& m : proc_.allMods())
            if (m.src == lfo_)
                names.add(proc_.apvts.getParameter(RiddimWubProcessor::paramId(m.dest))->getName(18) + " " +
                          (m.amount >= 0 ? "+" : "") + juce::String(juce::roundToInt(m.amount * 100.0f)) + "%");
        if (names.size() > 3)
        {
            const int extra = names.size() - 3;
            names.removeRange(3, extra);
            names.add("+" + juce::String(extra));
        }
        return names.joinIntoString(", ");
    }

    void paintAt(juce::Point<float> pt)
    {
        const int n = RiddimWubProcessor::kShapePoints;
        const int i = juce::jlimit(0, n - 1, int(pt.x / float(getWidth()) * float(n)));
        float v = juce::jlimit(-1.0f, 1.0f, (0.5f - pt.y / shapeH()) / 0.46f);
        if (snap_)
            v = std::round((v * 0.5f + 0.5f) * float(gy_)) / float(gy_) * 2.0f - 1.0f;
        const int from = last_ < 0 ? i : last_;
        const int lo = std::min(from, i), hi = std::max(from, i);
        for (int k = lo; k <= hi; ++k)
        {
            int a = k, bb = k;
            if (snap_) // escalones: se rellena toda la celda horizontal
            {
                const int cell = k * gx_ / n;
                a = (cell * n + gx_ - 1) / gx_;
                bb = std::min(n - 1, ((cell + 1) * n + gx_ - 1) / gx_ - 1);
            }
            for (int q = a; q <= bb; ++q)
                proc_.setShape(lfo_, q, v);
        }
        last_ = i;
        repaint();
    }

    RiddimWubProcessor& proc_;
    int lfo_;
    juce::Colour colour_;
    static constexpr int kHist = 120;
    std::array<float, kHist> hist_{};
    int head_ = 0, idle_ = 0;
    float lastPhase_ = -1.0f, dispPhase_ = 0.0f, dispValue_ = 0.0f;
    bool active_ = false, pen_ = false;
    int hoverNode_ = -1, hoverHandle_ = -1, dragNode_ = -1, dragHandle_ = -1;
    int gx_ = 8, gy_ = 4, last_ = -1;
    bool snap_ = false, scope_ = false;
};

// ---------------------------------------------------------------- Cuerpo de un LFO
class LfoBody : public juce::Component
{
public:
    LfoBody(RiddimWubProcessor& p, int idx, bool compact)
        : proc_(p), idx_(idx), compact_(compact), shape_(p, idx, srcColour(idx)),
          mode_(p.apvts, key("mode"), {"TRIG", "ENV", "OFF"}, srcColour(idx)), sync_(p.apvts, key("sync"), "BPM"),
          dot_(p.apvts, key("dot"), "DOT"), trip_(p.apvts, key("trip"), "TRIP"), anch_(p.apvts, key("anchor"), "ANCH"), rate_("Rate", srcColour(idx)),
          div_("Tiempo", srcColour(idx)), rise_("Rise", srcColour(idx)), delay_("Delay", srcColour(idx)),
          smooth_("Smooth", srcColour(idx)), phase_("Fase", srcColour(idx)), fGx_("Grid X"), fGy_("Grid Y"), snap_("SNAP"), pen_(U("LÁPIZ")), save_("GUARDAR"), load_("CARGAR")
    {
        shape_.setScope(!compact);
        addAndMakeVisible(shape_);
        addAndMakeVisible(mode_);
        mode_.setTooltips({U("TRIG: el LFO gira sin parar y, con ANCH apagado, se reinicia al pulsar cada tecla"),
                           U("ENV: el LFO se dispara al pulsar una tecla, da UN solo ciclo y se queda en el final (como una envolvente, igual que el modo Env de Serum)"),
                           U("OFF: el LFO gira libre y no se reinicia nunca")});
        addAndMakeVisible(sync_);
        addAndMakeVisible(dot_);
        addAndMakeVisible(trip_);
        addAndMakeVisible(anch_);
        anch_.setTooltip(U("ANCH: con BPM, el LFO sigue la posición del DAW y no se reinicia con cada nota, así que siempre cae en el compás"));

        pen_.setClickingTogglesState(true);
        pen_.setTooltip(U("Lápiz: dibuja la forma a mano. Sin lápiz: puntos arrastrables (doble clic añade o borra, arrastra el círculo del medio para curvar)"));
        pen_.onClick = [this] { shape_.setPen(pen_.getToggleState()); };
        addAndMakeVisible(pen_);
        const char* kinds[6] = {"SIN", "TRI", "RMP", "SAW", "SQR", "RND"};
        for (int k = 0; k < 6; ++k)
        {
            auto* b = presets_.add(new juce::TextButton(kinds[k]));
            b->onClick = [this, k] {
                proc_.fillShapePreset(idx_, k);
                proc_.commitShapes();
                shape_.repaint();
            };
            addAndMakeVisible(b);
        }

        const juce::String pre = key("");
        rate_.attach(p.apvts, pre + "rate", [](double v) { return juce::String(v, v < 10.0 ? 2 : 1) + " Hz"; });
        rate_.slider().setDoubleClickReturnValue(true, 2.0);
        div_.attach(p.apvts, pre + "div", [](double v) {
            static const char* t[6] = {"1/1", "1/2", "1/4", "1/8", "1/16", "1/32"};
            return juce::String(t[juce::jlimit(0, 5, juce::roundToInt(v))]);
        });
        addAndMakeVisible(rate_);
        addAndMakeVisible(div_);
        rise_.attach(p.apvts, pre + "rise_ms", [](double v) { return juce::String(juce::roundToInt(v)) + " ms"; });
        delay_.attach(p.apvts, pre + "delay_ms", [](double v) { return juce::String(juce::roundToInt(v)) + " ms"; });
        smooth_.attach(p.apvts, pre + "smooth", pct);
        phase_.attach(p.apvts, pre + "phase", [](double v) { return juce::String(juce::roundToInt(v * 360.0)) + juce::String::fromUTF8("°"); });

        syncAtt_ = std::make_unique<juce::ParameterAttachment>(*p.apvts.getParameter(pre + "sync"), [this](float v) {
            rate_.setVisible(v < 0.5f);
            div_.setVisible(v >= 0.5f);
            dot_.setEnabled(v >= 0.5f);
            trip_.setEnabled(v >= 0.5f);
        });
        syncAtt_->sendInitialUpdate();

        if (!compact)
        {
            for (auto* k : {&rise_, &delay_, &smooth_, &phase_})
                addAndMakeVisible(*k);
            for (auto* f : {&fGx_, &fGy_})
            {
                f->setRange(2.0, 32.0, 1.0);
                f->setDoubleClickReturnValue(true, 8.0);
                addAndMakeVisible(*f);
            }
            fGx_.setValue(8.0, juce::dontSendNotification);
            fGy_.setValue(4.0, juce::dontSendNotification);
            fGx_.textFromValueFunction = [](double v) { return juce::String(juce::roundToInt(v)); };
            fGy_.textFromValueFunction = fGx_.textFromValueFunction;
            auto upd = [this] { shape_.setGrid(juce::roundToInt(fGx_.getValue()), juce::roundToInt(fGy_.getValue()), snap_.getToggleState()); };
            fGx_.onValueChange = upd;
            fGy_.onValueChange = upd;
            snap_.setClickingTogglesState(true);
            snap_.setToggleState(false, juce::dontSendNotification);
            snap_.onClick = upd;
            addAndMakeVisible(snap_);
            addAndMakeVisible(save_);
            addAndMakeVisible(load_);
            save_.onClick = [this] { saveShape(); };
            load_.onClick = [this] { loadShape(); };
            upd();
        }
    }

    void resized() override
    {
        auto r = getLocalBounds();
        if (compact_)
        {
            auto right = r.removeFromRight(112);
            r.removeFromRight(8);
            shape_.setBounds(r.removeFromTop(r.getHeight() - 26));
            r.removeFromTop(4);
            pen_.setVisible(false);
            const int w = r.getWidth() / 6;
            for (auto* b : presets_)
                b->setBounds(r.removeFromLeft(w).reduced(1, 0));
            mode_.setBounds(right.removeFromTop(24));
            right.removeFromTop(4);
            auto knob = right.removeFromTop(78);
            rate_.setBounds(knob);
            div_.setBounds(knob);
            right.removeFromTop(2);
            auto row = right.removeFromTop(24);
            sync_.setBounds(row.removeFromLeft(36));
            dot_.setBounds(row.removeFromLeft(36).reduced(1, 0));
            trip_.setBounds(row.reduced(1, 0));
            anch_.setVisible(false);
        }
        else
        {
            mode_.setBounds(r.removeFromTop(24));
            r.removeFromTop(6);
            shape_.setBounds(r.removeFromTop(std::max(100, r.getHeight() - 190)));
            r.removeFromTop(6);
            auto pr = r.removeFromTop(22);
            pen_.setBounds(pr.removeFromRight(56).reduced(1, 0));
            const int w = pr.getWidth() / 6;
            for (auto* b : presets_)
                b->setBounds(pr.removeFromLeft(w).reduced(1, 0));
            r.removeFromTop(6);
            auto k = r.removeFromTop(78);
            const int cw = k.getWidth() / 5;
            auto first = k.removeFromLeft(cw);
            rate_.setBounds(first);
            div_.setBounds(first);
            rise_.setBounds(k.removeFromLeft(cw));
            delay_.setBounds(k.removeFromLeft(cw));
            smooth_.setBounds(k.removeFromLeft(cw));
            phase_.setBounds(k);
            r.removeFromTop(2);
            auto row = r.removeFromTop(24);
            anch_.setVisible(true);
            sync_.setBounds(row.removeFromLeft(46));
            dot_.setBounds(row.removeFromLeft(44).reduced(1, 0));
            trip_.setBounds(row.removeFromLeft(46).reduced(1, 0));
            anch_.setBounds(row.removeFromLeft(52).reduced(1, 0));
            snap_.setBounds(row.removeFromLeft(52).reduced(1, 0));
            r.removeFromTop(4);
            row = r.removeFromTop(24);
            const int fw = row.getWidth() / 4;
            fGx_.setBounds(row.removeFromLeft(fw).reduced(2, 0));
            fGy_.setBounds(row.removeFromLeft(fw).reduced(2, 0));
            save_.setBounds(row.removeFromLeft(fw).reduced(2, 0));
            load_.setBounds(row.reduced(2, 0));
        }
    }

private:
    juce::String key(const char* s) const { return "lfo" + juce::String(idx_ + 1) + "_" + s; }

    void saveShape()
    {
        chooser_ = std::make_unique<juce::FileChooser>("Guardar forma", proc_.userPresetDir().getSiblingFile("Shapes").getChildFile("forma.rdwshape"), "*.rdwshape");
        chooser_->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles |
                                  juce::FileBrowserComponent::warnAboutOverwriting,
                              [this](const juce::FileChooser& c) {
                                  const auto f = c.getResult();
                                  if (f != juce::File())
                                  {
                                      f.getParentDirectory().createDirectory();
                                      f.withFileExtension("rdwshape").replaceWithText(proc_.shapeToString(idx_));
                                  }
                              });
    }
    void loadShape()
    {
        chooser_ = std::make_unique<juce::FileChooser>("Cargar forma", proc_.userPresetDir().getSiblingFile("Shapes"), "*.rdwshape");
        chooser_->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this](const juce::FileChooser& c) {
                                  const auto f = c.getResult();
                                  if (f.existsAsFile() && proc_.shapeFromString(idx_, f.loadFileAsString().trim()))
                                  {
                                      proc_.commitShapes();
                                      shape_.repaint();
                                  }
                              });
    }

    RiddimWubProcessor& proc_;
    int idx_;
    bool compact_;
    ShapeEditor shape_;
    ChoiceRow mode_;
    ToggleBtn sync_, dot_, trip_, anch_;
    Knob rate_, div_, rise_, delay_, smooth_, phase_;
    Field fGx_, fGy_;
    juce::TextButton snap_, pen_, save_, load_;
    juce::OwnedArray<juce::TextButton> presets_;
    std::unique_ptr<juce::ParameterAttachment> syncAtt_;
    std::unique_ptr<juce::FileChooser> chooser_;
};

// ---------------------------------------------------------------- Lista de asignaciones
class AssignList : public juce::Component, private juce::ChangeListener
{
public:
    explicit AssignList(RiddimWubProcessor& p) : proc_(p)
    {
        viewport_.setViewedComponent(&rows_, false);
        viewport_.setScrollBarsShown(true, false);
        addAndMakeVisible(viewport_);
        proc_.addChangeListener(this);
        rebuild();
    }
    ~AssignList() override { proc_.removeChangeListener(this); }

    void resized() override
    {
        viewport_.setBounds(getLocalBounds());
        layoutRows();
    }

private:
    struct Row : public juce::Component
    {
        Row(RiddimWubProcessor& p, const ModEntry& e) : proc(p), entry(e)
        {
            amount.setSliderStyle(juce::Slider::LinearBar);
            amount.setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
            amount.setRange(-100.0, 100.0, 1.0);
            amount.setName("CANTIDAD");
            amount.setValue(double(e.amount) * 100.0, juce::dontSendNotification);
            amount.setDoubleClickReturnValue(true, 50.0);
            amount.textFromValueFunction = [](double v) { return (v > 0 ? "+" : "") + juce::String(juce::roundToInt(v)) + "%"; };
            amount.onValueChange = [this] { proc.setModAmount(entry.dest, entry.slot, float(amount.getValue()) / 100.0f); };
            remove.setButtonText(juce::String::fromUTF8("✕"));
            remove.onClick = [this] { proc.removeMod(entry.dest, entry.slot); };
            addAndMakeVisible(amount);
            addAndMakeVisible(remove);
        }
        void paint(juce::Graphics& g) override
        {
            g.setColour(srcColour(entry.src));
            g.fillRoundedRectangle(4.0f, 8.0f, 4.0f, float(getHeight()) - 16.0f, 2.0f);
            g.setColour(col::text);
            g.setFont(boldFont(11.0f, 0.04f));
            const auto name = proc.apvts.getParameter(RiddimWubProcessor::paramId(entry.dest))->getName(64);
            g.drawFittedText(juce::String(RiddimWubProcessor::sourceName(entry.src)) + U("  →  ") + name, 16, 0, getWidth() - 160, getHeight(),
                             juce::Justification::centredLeft, 2);
        }
        void resized() override
        {
            auto r = getLocalBounds().reduced(4, 4);
            remove.setBounds(r.removeFromRight(28));
            r.removeFromRight(6);
            amount.setBounds(r.removeFromRight(100));
        }
        RiddimWubProcessor& proc;
        ModEntry entry;
        juce::Slider amount;
        juce::TextButton remove;
    };

    void changeListenerCallback(juce::ChangeBroadcaster*) override
    {
        // Solo se reconstruye si cambió qué está asignado (no mientras se arrastra una cantidad)
        const auto now = proc_.allMods();
        juce::String sig;
        for (const auto& e : now)
            sig << e.dest << ':' << e.slot << ':' << e.src << ';';
        if (sig != signature_)
            rebuild();
        else
            for (int i = 0; i < rowList_.size(); ++i)
            {
                auto& a = rowList_[i]->amount;
                const double v = double(now[size_t(i)].amount) * 100.0;
                if (!a.isMouseButtonDown() && std::abs(a.getValue() - v) > 0.5)
                    a.setValue(v, juce::dontSendNotification);
            }
    }

    void rebuild()
    {
        rowList_.clear();
        signature_.clear();
        for (const auto& e : proc_.allMods())
        {
            signature_ << e.dest << ':' << e.slot << ':' << e.src << ';';
            auto* r = rowList_.add(new Row(proc_, e));
            rows_.addAndMakeVisible(r);
        }
        layoutRows();
        repaint();
    }

    void layoutRows()
    {
        const int w = std::max(100, viewport_.getWidth() - 14);
        int y = 0;
        for (auto* r : rowList_)
        {
            r->setBounds(0, y, w, 32);
            y += 34;
        }
        rows_.setSize(w, std::max(y, 1));
    }

    void paint(juce::Graphics& g) override
    {
        if (rowList_.isEmpty())
        {
            g.setColour(col::dim);
            g.setFont(boldFont(11.0f));
            g.drawFittedText(U("Sin asignaciones.\nArrastra un LFO, ENV, Velocity, Mod wheel o Macro sobre cualquier perilla con anillo."),
                             getLocalBounds().reduced(20), juce::Justification::centred, 3);
        }
    }

    RiddimWubProcessor& proc_;
    juce::Viewport viewport_;
    juce::Component rows_;
    juce::OwnedArray<Row> rowList_;
    juce::String signature_;
};

} // namespace rdw::ui
