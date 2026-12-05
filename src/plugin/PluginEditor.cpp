#include "PluginEditor.h"

using namespace rdw::ui;

void RiddimWubEditor::Content::paint(juce::Graphics& g)
{
    g.fillAll(col::bg0);

    // Logo: RIDDIM en gris azulado y WUB en turquesa, como la maqueta
    const auto f = boldFont(25.0f, 0.04f);
    g.setFont(f);
    const float w1 = f.getStringWidthFloat("RIDDIM");
    g.setColour(juce::Colour(0xff7f849c));
    g.drawText("RIDDIM", juce::Rectangle<float>(16.0f, 16.0f, w1 + 4.0f, 44.0f), juce::Justification::centredLeft);
    g.setColour(col::teal);
    g.drawText("WUB", juce::Rectangle<float>(16.0f + w1, 16.0f, 70.0f, 44.0f), juce::Justification::centredLeft);
    // Fecha de compilación: sirve para saber qué versión está cargada en el DAW
    g.setColour(col::dim.withAlpha(0.7f));
    g.setFont(juce::Font(juce::FontOptions(9.5f)));
    g.drawText(juce::String("compilado ") + __DATE__ + " " + __TIME__, juce::Rectangle<float>(16.0f, 56.0f, 220.0f, 12.0f), juce::Justification::centredLeft);
}

RiddimWubEditor::RiddimWubEditor(RiddimWubProcessor& p)
    : AudioProcessorEditor(&p), proc(p), oscPage(p), mixPage(p), fxPage(p), modPage(p), globalPage(p), dock(p)
{
    setLookAndFeel(&laf);
    addAndMakeVisible(content);

    prevPreset.setButtonText(U("◀"));
    nextPreset.setButtonText(U("▶"));
    prevPreset.onClick = [this] { stepPreset(-1); };
    nextPreset.onClick = [this] { stepPreset(1); };
    preset.onClick = [this] { showPresetMenu(); };
    content.addAndMakeVisible(prevPreset);
    content.addAndMakeVisible(preset);
    content.addAndMakeVisible(nextPreset);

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
    content.addAndMakeVisible(master);

    testNote.setButtonText(U("▶ NOTA"));
    testNote.setTooltip(U("Mantén pulsado para tocar un Do grave (C2) sin teclado MIDI"));
    testNote.onStateChange = [this] {
        const bool down = testNote.isDown();
        if (down != testNoteHeld)
        {
            testNoteHeld = down;
            proc.previewNote(down);
        }
    };
    content.addAndMakeVisible(testNote);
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
    updatePresetText();
    proc.addChangeListener(this);

    setResizable(true, true);
    setResizeLimits(560, 470, 2240, 1880);
    getConstrainer()->setFixedAspectRatio(double(kW) / double(kH));
    setSize(896, 752);
}

RiddimWubEditor::~RiddimWubEditor()
{
    proc.removeChangeListener(this);
    setLookAndFeel(nullptr);
}

void RiddimWubEditor::changeListenerCallback(juce::ChangeBroadcaster*)
{
    updatePresetText();
}

void RiddimWubEditor::updatePresetText()
{
    preset.setButtonText(proc.currentPresetName() + U("   ▾"));
}

void RiddimWubEditor::showTab(int index)
{
    current = index;
    for (int i = 0; i < 5; ++i)
        pages[i]->setVisible(i == index);
    dock.setVisible(index != 3); // la pestaña MOD ya muestra LFO y envolvente en grande
}

// ---------------------------------------------------------------- presets
void RiddimWubEditor::showPresetMenu()
{
    juce::PopupMenu menu;
    const auto factory = proc.factoryPresetNames();
    const auto cur = proc.currentPresetName();
    for (int i = 0; i < factory.size(); ++i)
        menu.addItem(100 + i, factory[i], true, factory[i] == cur);

    const auto user = proc.userPresetFiles();
    if (!user.isEmpty())
    {
        menu.addSeparator();
        for (int i = 0; i < user.size(); ++i)
            menu.addItem(1000 + i, user[i].getFileNameWithoutExtension(), true, user[i].getFileNameWithoutExtension() == cur);
    }
    menu.addSeparator();
    menu.addItem(1, U("Guardar como..."));
    menu.addItem(2, "Restablecer (Init)");

    juce::Component::SafePointer<RiddimWubEditor> self(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&preset), [self, user](int r) {
        if (self == nullptr || r == 0)
            return;
        if (r == 1)
            self->askSavePreset();
        else if (r == 2)
            self->proc.resetToDefaults();
        else if (r >= 1000)
            self->proc.loadUserPreset(user[r - 1000]);
        else
            self->proc.loadFactoryPreset(r - 100);
    });
}

void RiddimWubEditor::stepPreset(int direction)
{
    const auto factory = proc.factoryPresetNames();
    const auto user = proc.userPresetFiles();
    juce::StringArray all = factory;
    for (const auto& f : user)
        all.add(f.getFileNameWithoutExtension());
    int i = all.indexOf(proc.currentPresetName());
    i = (i < 0 ? 0 : i + direction + all.size()) % all.size();
    if (i < factory.size())
        proc.loadFactoryPreset(i);
    else
        proc.loadUserPreset(user[i - factory.size()]);
}

void RiddimWubEditor::askSavePreset()
{
    auto* w = new juce::AlertWindow(U("Guardar preset"), U("Nombre del preset:"), juce::MessageBoxIconType::NoIcon, this);
    w->addTextEditor("name", proc.currentPresetName());
    w->addButton("Guardar", 1, juce::KeyPress(juce::KeyPress::returnKey));
    w->addButton("Cancelar", 0, juce::KeyPress(juce::KeyPress::escapeKey));
    juce::Component::SafePointer<RiddimWubEditor> self(this);
    w->enterModalState(true, juce::ModalCallbackFunction::create([self, w](int result) {
                           if (result == 1 && self != nullptr)
                               self->proc.saveUserPreset(w->getTextEditorContents("name"));
                       }),
                       true);
}

void RiddimWubEditor::paint(juce::Graphics& g)
{
    g.fillAll(col::bg0);
}

void RiddimWubEditor::resized()
{
    content.setTransform(juce::AffineTransform::scale(float(getWidth()) / float(kW)));
    content.setBounds(0, 0, kW, kH);

    prevPreset.setBounds(170, 16, 26, 44);
    preset.setBounds(198, 16, 202, 44);
    nextPreset.setBounds(402, 16, 26, 44);
    int x = 444;
    for (auto* t : tabs)
    {
        t->setBounds(x, 16, 80, 44);
        x += 86;
    }
    masterLabel.setBounds(876, 16, 56, 44);
    master.setBounds(936, 16, 96, 44);
    testNote.setBounds(1040, 16, 64, 44);

    for (auto* pg : pages)
        pg->setBounds(16, 72, kW - 32, pg == &modPage ? 852 : 650); // MOD ocupa también el sitio del panel inferior
    dock.setBounds(16, 734, kW - 32, 190);
}
