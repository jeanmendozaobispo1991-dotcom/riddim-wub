#pragma once
#include "PluginProcessor.h"
#include "ui/Look.h"
#include "ui/Pages.h"
#include "ui/Screens.h"

// Interfaz de RIDDIM·WUB: lienzo fijo de 1120×860 que se escala al tamaño de la ventana.
class RiddimWubEditor : public juce::AudioProcessorEditor,
                        public juce::DragAndDropContainer,
                        private juce::ChangeListener
{
public:
    explicit RiddimWubEditor(RiddimWubProcessor&);
    ~RiddimWubEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;
    void selectTab(int index) // también lo usa la prueba automática de capturas
    {
        tabs[index]->setToggleState(true, juce::dontSendNotification);
        showTab(index);
    }

private:
    class Content : public juce::Component
    {
    public:
        void paint(juce::Graphics&) override;
    };

    void changeListenerCallback(juce::ChangeBroadcaster*) override;
    void showTab(int index);
    void showPresetMenu();
    void stepPreset(int direction);
    void askSavePreset();
    void updatePresetText();

    static constexpr int kW = 1120, kH = 940;

    rdw::ui::RdwLookAndFeel laf; // primero: debe existir antes y destruirse después que los componentes
    RiddimWubProcessor& proc;
    Content content;

    juce::TextButton preset, prevPreset, nextPreset;
    juce::OwnedArray<juce::TextButton> tabs;
    juce::Label masterLabel;
    juce::Slider master;
    juce::TextButton testNote;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> masterAtt;

    rdw::ui::OscPage oscPage;
    rdw::ui::MixPage mixPage;
    rdw::ui::FxPage fxPage;
    rdw::ui::ModPage modPage;
    rdw::ui::GlobalPage globalPage;
    rdw::ui::Dock dock;
    juce::Component* pages[5] = {};
    int current = 0;
    bool testNoteHeld = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(RiddimWubEditor)
};
