#include "PluginEditor.h"

using namespace rdw::ui;

void RiddimWubEditor::Content::paint(juce::Graphics& g)
{
    g.fillAll(col::bg0);

    // Logo
    g.setColour(col::text);
    g.setFont(boldFont(18.0f, 0.12f));
    g.drawText("RIDDIM", 16, 16, 80, 44, juce::Justification::centredLeft);
    g.setColour(col::teal);
    g.drawText(U("·"), 82, 16, 12, 44, juce::Justification::centred);
    g.setColour(col::text);
    g.drawText("WUB", 94, 16, 60, 44, juce::Justification::centredLeft);
}

RiddimWubEditor::RiddimWubEditor(RiddimWubProcessor& p)
    : AudioProcessorEditor(&p), proc(p), preset(U("Preset: Init   ▾")), oscPage(p.apvts),
      mixPage(U("MEZCLA"), U("Mezclador de Osc A, Osc B, Sub y Ruido con volumen, pan y mute.\nLlega en la fase 2."),
              U("PRÓXIMAMENTE · FASE 2")),
      fxPage(U("EFECTOS"),
             U("Rack de 10 efectos: Distorsión, OTT, EQ, Filtro, Shift, Chorus, Flanger, Phaser, Delay y Reverb.\nLlega en la fase 5."),
             U("PRÓXIMAMENTE · FASE 5")),
      modPage(U("MOD"), U("Los 3 LFO en grande, la envolvente y la lista de modulaciones.\nLlega en las fases 3 y 4."),
              U("PRÓXIMAMENTE · FASE 3")),
      globalPage(p.apvts), dock(p.apvts)
{
    setLookAndFeel(&laf);
    addAndMakeVisible(content);

    preset.setEnabled(false);
    content.addAndMakeVisible(preset);

    const char* names[5] = {"OSC", "MEZCLA", "EFECTOS", "MOD", "GLOBAL"};
    for (int i = 0; i < 5; ++i)
    {
        auto* b = tabs.add(new juce::TextButton(names[i]));
        b->setRadioGroupId(1);
        b->setClickingTogglesState(true);
        b->onClick = [this, i] { showTab(i); };
        content.addAndMakeVisible(b);
    }

    masterLabel.setText("MASTER", juce::dontSendNotification);
    masterLabel.setFont(boldFont(10.0f, 0.1f));
    masterLabel.setColour(juce::Label::textColourId, col::dim);
    masterLabel.setJustificationType(juce::Justification::centredRight);
    content.addAndMakeVisible(masterLabel);

    master.setSliderStyle(juce::Slider::LinearHorizontal);
    master.setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
    master.setDoubleClickReturnValue(true, 0.75);
    content.addAndMakeVisible(master);
    masterAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(p.apvts, "master", master);

    pages[0] = &oscPage;
    pages[1] = &mixPage;
    pages[2] = &fxPage;
    pages[3] = &modPage;
    pages[4] = &globalPage;
    for (auto* pg : pages)
        content.addChildComponent(pg);
    content.addAndMakeVisible(dock);

    tabs[0]->setToggleState(true, juce::dontSendNotification);
    showTab(0);

    setResizable(true, true);
    setResizeLimits(560, 430, 2240, 1720);
    getConstrainer()->setFixedAspectRatio(double(kW) / double(kH));
    setSize(896, 688);
}

RiddimWubEditor::~RiddimWubEditor()
{
    setLookAndFeel(nullptr);
}

void RiddimWubEditor::showTab(int index)
{
    current = index;
    for (int i = 0; i < 5; ++i)
        pages[i]->setVisible(i == index);
    dock.setVisible(index != 3); // la pestaña MOD ya muestra LFO y envolvente en grande
}

void RiddimWubEditor::paint(juce::Graphics& g)
{
    g.fillAll(col::bg0);
}

void RiddimWubEditor::resized()
{
    content.setTransform(juce::AffineTransform::scale(float(getWidth()) / float(kW)));
    content.setBounds(0, 0, kW, kH);

    preset.setBounds(190, 16, 230, 44);
    int x = 450;
    for (auto* t : tabs)
    {
        t->setBounds(x, 16, 86, 44);
        x += 92;
    }
    masterLabel.setBounds(850, 16, 60, 44);
    master.setBounds(914, 16, 190, 44);

    for (auto* pg : pages)
        pg->setBounds(16, 72, kW - 32, 570);
    dock.setBounds(16, 654, kW - 32, 190);
}
