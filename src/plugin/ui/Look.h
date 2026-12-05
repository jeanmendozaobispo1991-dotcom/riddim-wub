#pragma once
// Estilo visual de RIDDIM·WUB: colores, tipografía y dibujo de perillas, campos y botones.
// Colores tomados de la maqueta de diseño.
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

namespace rdw::ui
{

// Textos del código fuente en UTF-8 (tildes). Un const char* se leería como Latin-1.
inline juce::String U(const char* s) { return juce::String::fromUTF8(s); }

namespace col
{
inline const juce::Colour bg0{0xff0e0f14};
inline const juce::Colour bg1{0xff14151c};
inline const juce::Colour bg2{0xff181923};
inline const juce::Colour line{0xff2a2b38};
inline const juce::Colour line2{0xff2f3040};
inline const juce::Colour text{0xffe8e8f0};
inline const juce::Colour dim{0xff9a9db0};
inline const juce::Colour teal{0xff5eead4};
inline const juce::Colour pink{0xfff472b6};
inline const juce::Colour orange{0xfffb923c};
inline const juce::Colour cyan{0xff67e8f9};
inline const juce::Colour violet{0xffc4b5fd};
inline const juce::Colour yellow{0xfffbbf24};
inline const juce::Colour grey{0xff94a3b8};
inline const juce::Colour red{0xfffb7185};
} // namespace col

// Color de cada fuente de modulación (0-2 LFO, 3 ENV, 4 Velocity, 5 Mod wheel, 6-7 Macros)
inline juce::Colour srcColour(int src)
{
    const juce::Colour c[8] = {col::pink, col::cyan, col::yellow, col::orange, col::grey, col::red, col::violet, col::teal};
    return c[juce::jlimit(0, 7, src)];
}

inline juce::Font boldFont(float height, float kerning = 0.0f)
{
    juce::Font f(juce::FontOptions(height, juce::Font::bold));
    return kerning > 0.0f ? f.withExtraKerningFactor(kerning) : f;
}

class RdwLookAndFeel : public juce::LookAndFeel_V4
{
public:
    RdwLookAndFeel()
    {
        setColour(juce::Slider::rotarySliderFillColourId, col::teal);
        setColour(juce::Slider::trackColourId, col::text);
        setColour(juce::Label::textColourId, col::dim);
    }

    // Perilla: arco de fondo, arco con el valor, centro oscuro y aguja
    void drawRotarySlider(juce::Graphics& g, int x, int y, int w, int h, float pos, float startA, float endA,
                          juce::Slider& s) override
    {
        const auto b = juce::Rectangle<float>(float(x), float(y), float(w), float(h)).reduced(2.0f);
        const float r = juce::jmin(b.getWidth(), b.getHeight()) * 0.5f;
        const auto c = b.getCentre();
        const bool en = s.isEnabled();
        const auto fill = s.findColour(juce::Slider::rotarySliderFillColourId);
        const float a = startA + pos * (endA - startA);

        juce::Path track;
        track.addCentredArc(c.x, c.y, r - 3.0f, r - 3.0f, 0.0f, startA, endA, true);
        g.setColour(col::line.brighter(0.05f));
        g.strokePath(track, juce::PathStrokeType(5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        juce::Path val;
        val.addCentredArc(c.x, c.y, r - 3.0f, r - 3.0f, 0.0f, startA, a, true);
        if (en && pos > 0.001f)
        {
            g.setColour(fill.withAlpha(0.16f)); // brillo suave alrededor del arco
            g.strokePath(val, juce::PathStrokeType(9.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        g.setColour(en ? fill : fill.withAlpha(0.3f));
        g.strokePath(val, juce::PathStrokeType(5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // Centro con degradado y aro fino
        const float ri = r - 8.5f;
        g.setGradientFill(juce::ColourGradient(col::bg2.brighter(0.08f), c.x, c.y - ri, col::bg0, c.x, c.y + ri, false));
        g.fillEllipse(c.x - ri, c.y - ri, 2.0f * ri, 2.0f * ri);
        g.setColour(col::line2.withAlpha(0.8f));
        g.drawEllipse(c.x - ri, c.y - ri, 2.0f * ri, 2.0f * ri, 1.0f);

        juce::Path needle;
        needle.addRoundedRectangle(-1.0f, -(r - 9.5f), 2.0f, r * 0.45f, 1.0f);
        g.setColour(en ? col::text.withAlpha(0.92f) : col::dim.withAlpha(0.4f));
        g.fillPath(needle, juce::AffineTransform::rotation(a).translated(c.x, c.y));
    }

    // Campo de texto con valor (FASE 0%) y barra horizontal del Master
    void drawLinearSlider(juce::Graphics& g, int x, int y, int w, int h, float pos, float minPos, float maxPos,
                          juce::Slider::SliderStyle style, juce::Slider& s) override
    {
        const bool en = s.isEnabled();
        if (style == juce::Slider::LinearBar)
        {
            const auto b = juce::Rectangle<float>(float(x), float(y), float(w), float(h)).reduced(0.5f);
            g.setColour(col::bg0);
            g.fillRoundedRectangle(b, 8.0f);
            g.setColour(col::line2);
            g.drawRoundedRectangle(b, 8.0f, 1.0f);
            g.setColour(en ? col::dim : col::dim.withAlpha(0.5f));
            g.setFont(boldFont(10.0f));
            const auto label = s.getName() + " ";
            const auto value = s.getTextFromValue(s.getValue());
            const int lw = juce::roundToInt(g.getCurrentFont().getStringWidthFloat(label));
            auto area = b.toNearestInt();
            if (bool(s.getProperties().getWithDefault("stepper", false)))
                area.reduce(10, 0);
            g.drawText(label, area.removeFromLeft(area.getWidth() / 2 + lw / 2 - 2), juce::Justification::centredRight);
            g.setColour(en ? col::text : col::dim.withAlpha(0.5f));
            g.drawText(value, area, juce::Justification::centredLeft);
            if (en && bool(s.getProperties().getWithDefault("stepper", false)))
            {
                // Flechas ◀ ▶ para subir y bajar de uno en uno
                const float cy = b.getCentreY();
                const bool atMin = s.getValue() <= s.getMinimum() + 1.0e-6, atMax = s.getValue() >= s.getMaximum() - 1.0e-6;
                juce::Path l, r;
                l.addTriangle(b.getX() + 6.0f, cy, b.getX() + 12.0f, cy - 4.0f, b.getX() + 12.0f, cy + 4.0f);
                r.addTriangle(b.getRight() - 6.0f, cy, b.getRight() - 12.0f, cy - 4.0f, b.getRight() - 12.0f, cy + 4.0f);
                g.setColour(atMin ? col::dim.withAlpha(0.25f) : col::dim);
                g.fillPath(l);
                g.setColour(atMax ? col::dim.withAlpha(0.25f) : col::dim);
                g.fillPath(r);
            }
        }
        else if (style == juce::Slider::LinearHorizontal)
        {
            const float cy = float(y) + float(h) * 0.5f;
            const juce::Rectangle<float> tr(float(x), cy - 4.0f, float(w), 8.0f);
            g.setColour(col::bg0);
            g.fillRoundedRectangle(tr, 4.0f);
            g.setColour(col::line);
            g.drawRoundedRectangle(tr, 4.0f, 1.0f);
            g.setColour(s.findColour(juce::Slider::trackColourId).withAlpha(0.85f));
            g.fillRoundedRectangle(tr.withWidth(juce::jmax(0.0f, pos - float(x))), 4.0f);
            g.setColour(col::text);
            g.fillEllipse(pos - 7.0f, cy - 7.0f, 14.0f, 14.0f);
        }
        else
        {
            LookAndFeel_V4::drawLinearSlider(g, x, y, w, h, pos, minPos, maxPos, style, s);
        }
    }

    void drawButtonBackground(juce::Graphics& g, juce::Button& b, const juce::Colour&, bool highlighted, bool) override
    {
        const auto r = b.getLocalBounds().toFloat().reduced(0.5f);
        const bool on = b.getToggleState();
        const auto onColour = b.getProperties().contains("mute") ? col::red : col::teal;
        const auto fill = on ? onColour : (highlighted && b.isEnabled() ? col::bg2 : col::bg0);
        g.setColour(fill);
        g.fillRoundedRectangle(r, 9.0f);
        g.setColour(on ? onColour : col::line2);
        g.drawRoundedRectangle(r, 9.0f, 1.0f);
    }

    void drawButtonText(juce::Graphics& g, juce::TextButton& b, bool, bool) override
    {
        g.setFont(boldFont(11.0f, 0.06f));
        if (b.getToggleState())
            g.setColour(col::bg0);
        else
            g.setColour(b.isEnabled() ? col::text : col::dim.withAlpha(0.55f));
        g.drawText(b.getButtonText(), b.getLocalBounds(), juce::Justification::centred);
    }
};

} // namespace rdw::ui
