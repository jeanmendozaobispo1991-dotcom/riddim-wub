#pragma once
#include "PluginProcessor.h"
#include "ui/Look.h"
#include "ui/Pages.h"

// Interfaz de RIDDIM·WUB: lienzo fijo de 1120×860 que se escala al tamaño de la ventana.
class RiddimWubEditor : public juce::AudioProcessorEditor
{
public:
    explicit RiddimWubEditor(RiddimWubProcessor&);
    ~RiddimWubEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    class Content : public juce::Component
    {
    public:
        void paint(juce::Graphics&) override;
    };

    void showTab(int index);

    static constexpr int kW = 1120, kH = 860;

    rdw::ui::RdwLookAndFeel laf; // primero: debe existir antes y destruirse después que los componentes
    RiddimWubProcessor& proc;
    Content content;

    juce::TextButton preset;
    juce::OwnedArray<juce::TextButton> tabs;
    juce::Label masterLabel;
    juce::Slider master;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> masterAtt;

    rdw::ui::OscPage oscPage;
    rdw::ui::MixPage mixPage;
    rdw::ui::PlaceholderPage fxPage, modPage;
    rdw::ui::GlobalPage globalPage;
    rdw::ui::Dock dock;
    juce::Component* pages[5] = {};
    int current = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(RiddimWubEditor)
};
