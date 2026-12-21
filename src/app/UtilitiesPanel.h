#pragma once
#include "../contracts/RecoveredState.h"
#include "../dsp/tuner/RecoveredTuner.hpp"
#include "Portuguese.h"
#include "UiTypography.h"
#include <array>
#include <functional>

namespace reloaded::app {
// Native Mac controls around the recovered utility processors. This tab is an
// application adapter, not a reconstruction of the original popup geometry.
class UtilitiesPanel final : public juce::Component {
public:
    explicit UtilitiesPanel(contracts::PresetDocument& source):document(source)
    {
        for(auto* component:std::initializer_list<juce::Component*>{&tunerTitle,&active,&mute,&referenceLabel,&reference,
            &reading,&tunerHint,&metroTitle,&play,&tempoLabel,&tempo,&tap,&sound,&signature,&division,
            &volumeLabel,&volume,&panLabel,&pan,&metroHint})addAndMakeVisible(component);
        setLabel(tempoLabel,"BPM");setLabel(volumeLabel,"Volume");setLabel(panLabel,"Pan");
        setLabel (reading, {}, tunerStatusFont.getHeight());
        play.setClickingTogglesState(true);
        tap.setButtonText("Tap");
        reference.setRange(420,460,.1);reference.setTextValueSuffix(" Hz");
        tempo.setRange(40,240,.1);tempo.setTextValueSuffix(" BPM");
        volume.setRange(-12,12,.1);volume.setTextValueSuffix(" dB");
        pan.setRange(-50,50,1);
        for(auto* slider:{&reference,&tempo,&volume,&pan}) {
            slider->setSliderStyle(juce::Slider::LinearHorizontal);
            slider->setTextBoxStyle(juce::Slider::TextBoxRight,false,86,26);
        }
        active.onClick=[this]{edit(tunerPath+"tunerActive",active.getToggleState());};
        mute.onClick=[this]{edit(tunerPath+"tunerMuteActive",mute.getToggleState());};
        reference.onValueChange=[this]{edit(tunerPath+"tunerReferenceFrequency",reference.getValue());};
        play.onClick=[this]{edit(metroPath+"metronomePlayActive",play.getToggleState());};
        tempo.onValueChange=[this]{edit("/parameters:tapTempoBpm",tempo.getValue());};
        volume.onValueChange=[this]{edit(metroPath+"metronomeVolume",volume.getValue());};
        pan.onValueChange=[this]{edit(metroPath+"metronomePan",juce::int64(juce::roundToInt(pan.getValue())));};
        tap.onClick=[this]{if(onTap)onTap();};
        signature.addItemList({"2/4","3/4","4/4","5/4","6/4","7/4","8/4","9/4","10/4","11/4","12/4","13/4",
            "3/8","6/8","9/8","12/8","5/8 (3+2)","5/8 (2+3)","7/8 (3+2+2)","7/8 (2+3+2)","7/8 (2+2+3)"},1);
        sound.onChange=[this]{edit(metroPath+"metronomeSoundSet",sound.getSelectedId()-1);};
        signature.onChange=[this]{edit(metroPath+"metronomeTimeSignature",signature.getSelectedId()-1);refreshSteps();};
        division.onChange=[this]{edit(metroPath+"metronomeNoteLength",division.getSelectedId()-1);};
        for(unsigned i=0;i<steps.size();++i) {
            addAndMakeVisible(steps[i]);
            steps[i].onClick=[this,i]{const auto path=metroPath+"metronomeStep"+juce::String(i+1)+"State";
                edit(path,(stepState(i)+1)%4);refreshSteps();};
        }
        setSize(800,410);
        refreshLanguage();
    }
    std::function<void(const juce::String&)> onParameterEdited,onStatus;
    std::function<void()> onTap;

    void refreshLanguage()
    {
        setLabel(tunerTitle,uiText("Tuner","Afinador"),21.f);
        setLabel(metroTitle,uiText("Metronome","Metrônomo"),21.f);
        setLabel(referenceLabel,uiText("Reference","Referência"));
        setLabel(tunerHint,uiText("Monitors input while output is muted. Stereo shows channel 1.",
            "Analisa a entrada mesmo com a saída muda. Estéreo: mostra o canal 1."),13.f);
        setLabel(metroHint,uiText("Select a listening mode to hear the click. Each beat cycles through normal, mute, accent and extra.",
            "Selecione uma prévia nativa para ouvir. Cada tempo alterna: normal, silêncio, forte e extra."),13.f);
        active.setButtonText(uiText("Active","Ativo"));
        mute.setButtonText(uiText("Mute instrument","Silenciar instrumento"));
        play.setButtonText(uiText("Play","Reproduzir"));
        tap.setTooltip(uiText("Tap in time to set the BPM","Toque no ritmo para ajustar o BPM"));
        reference.setName(uiText("Tuning reference","Referência do afinador"));
        tempo.setName(uiText("Metronome tempo","Andamento do metrônomo"));
        volume.setName(uiText("Metronome volume","Volume do metrônomo"));
        pan.setName(uiText("Metronome pan","Pan do metrônomo"));
        for(auto* slider:{&reference,&tempo,&volume,&pan}) slider->setTitle(slider->getName());

        sound.clear(juce::dontSendNotification);
        sound.addItemList({"Blip",uiText("Block and shaker","Bloco e chocalho"),"Cowbell","Digital",
            uiText("Drums","Bateria"),uiText("Soft drums","Bateria suave")},1);
        division.clear(juce::dontSendNotification);
        for (int i = 1; i <= 4; ++i)
            division.addItem(juce::String(i) + uiText(" per beat"," por tempo"),i);
        sound.setName(uiText("Metronome sound","Som do metrônomo"));
        signature.setName(uiText("Time signature","Compasso"));
        division.setName(uiText("Subdivision","Subdivisão"));
        for(auto* menu:{&sound,&signature,&division}) menu->setTitle(menu->getName());
        refreshFromDocument();
    }

    void refreshFromDocument()
    {
        const auto flag=[this](const juce::String& path,bool fallback){const auto v=document.getValue(path);if(v.isVoid())return fallback;
            const auto text=v.toString();if(text.equalsIgnoreCase("true"))return true;if(text.equalsIgnoreCase("false"))return false;return static_cast<bool>(v);};
        const auto number=[this](const juce::String& path,double fallback){const auto v=document.getValue(path);return v.isVoid()?fallback:static_cast<double>(v);};
        active.setToggleState(flag(tunerPath+"tunerActive",true),juce::dontSendNotification);
        mute.setToggleState(flag(tunerPath+"tunerMuteActive",false),juce::dontSendNotification);
        play.setToggleState(flag(metroPath+"metronomePlayActive",false),juce::dontSendNotification);
        reference.setValue(number(tunerPath+"tunerReferenceFrequency",440),juce::dontSendNotification);
        tempo.setValue(number("/parameters:tapTempoBpm",120),juce::dontSendNotification);
        volume.setValue(number(metroPath+"metronomeVolume",0),juce::dontSendNotification);
        pan.setValue(number(metroPath+"metronomePan",0),juce::dontSendNotification);
        sound.setSelectedId(1+static_cast<int>(number(metroPath+"metronomeSoundSet",0)),juce::dontSendNotification);
        signature.setSelectedId(1+static_cast<int>(number(metroPath+"metronomeTimeSignature",2)),juce::dontSendNotification);
        division.setSelectedId(1+static_cast<int>(number(metroPath+"metronomeNoteLength",0)),juce::dontSendNotification);
        refreshSteps();
    }

    void showTuner (const dsp::tuner::TunerSnapshot& value, bool hasDevice)
    {
        static const char* names[] { "C", "C♯", "D", "D♯", "E", "F", "F♯", "G", "G♯", "A", "A♯", "B" };
        static const char* solfege[] { "Dó", "Dó♯", "Ré", "Ré♯", "Mi", "Fá", "Fá♯", "Sol", "Sol♯", "Lá", "Lá♯", "Si" };
        const bool tunerOn = active.getToggleState();
        const bool hasNote = tunerOn && hasDevice && value.valid
            && juce::isPositiveAndBelow (value.noteIndex, static_cast<int> (std::size (names)));
        juce::String text;
        if (! tunerOn)
            text = uiText ("Tuner off", "Afinador desativado");
        else if (! hasDevice)
            text = uiText ("Select an input in Audio and MIDI.", "Selecione uma entrada em Áudio e MIDI.");
        else if (! hasNote)
            text = uiText ("No signal", "Sem sinal");
        else
            text = uiText (names[value.noteIndex], solfege[value.noteIndex])
                + "   " + juce::String (value.frequency, 1) + " Hz   "
                + (value.cents > 0 ? "+" : "") + juce::String (value.cents, 1) + " cents";
        reading.setFont (hasNote ? tunerReadoutFont : tunerStatusFont);
        reading.setText (text, juce::dontSendNotification);
    }

    void showMetronomeStep(int index)
    {
        if(index==currentStep)return;currentStep=index;refreshSteps();
    }

    void resized() override
    {
        auto area=getLocalBounds().reduced(18,10);
        tunerTitle.setBounds(area.removeFromTop(26));
        auto row=area.removeFromTop(32);
        active.setBounds(row.removeFromLeft(90));mute.setBounds(row.removeFromLeft(195));
        referenceLabel.setBounds(row.removeFromLeft(80));reference.setBounds(row);
        reading.setBounds(area.removeFromTop(38));tunerHint.setBounds(area.removeFromTop(20));
        area.removeFromTop(9);metroTitle.setBounds(area.removeFromTop(27));
        row=area.removeFromTop(34);play.setBounds(row.removeFromLeft(108));row.removeFromLeft(12);
        tempoLabel.setBounds(row.removeFromLeft(35));tempo.setBounds(row.removeFromLeft(255));row.removeFromLeft(10);
        tap.setBounds(row.removeFromLeft(58));row.removeFromLeft(12);sound.setBounds(row);
        area.removeFromTop(4);row=area.removeFromTop(32);
        signature.setBounds(row.removeFromLeft(140));row.removeFromLeft(10);
        division.setBounds(row.removeFromLeft(135));row.removeFromLeft(10);
        volumeLabel.setBounds(row.removeFromLeft(50));volume.setBounds(row.removeFromLeft(170));row.removeFromLeft(10);
        panLabel.setBounds(row.removeFromLeft(30));pan.setBounds(row);
        area.removeFromTop(7);row=area.removeFromTop(43);
        for(unsigned i=0;i<steps.size();++i){auto cell=row.removeFromLeft(row.getWidth()/static_cast<int>(steps.size()-i));steps[i].setBounds(cell.reduced(2,0));}
        area.removeFromTop(5);metroHint.setBounds(area.removeFromTop(25));
    }
private:
    contracts::PresetDocument& document;
    const juce::String tunerPath="/parameters/tunerParameters:",metroPath="/parameters/metronomeParameters:";
    const juce::Font tunerReadoutFont = readoutFont(24.f);
    const juce::Font tunerStatusFont = uiFont(16.f);
    juce::Label tunerTitle,referenceLabel,reading,tunerHint,metroTitle,tempoLabel,volumeLabel,panLabel,metroHint;
    juce::ToggleButton active,mute;
    juce::TextButton play,tap;
    juce::Slider reference,tempo,volume,pan;
    juce::ComboBox sound,signature,division;
    std::array<juce::TextButton,13> steps;
    int currentStep=-1;
    static void setLabel(juce::Label& label,juce::String text,float size=14.f)
    {label.setText(text,juce::dontSendNotification);label.setFont(uiFont(size,size>=20.f));label.setColour(juce::Label::textColourId,juce::Colour(0xffdfe5eb));}
    void edit(const juce::String& path,const juce::var& value)
    {
        const auto result=document.setValue(path,value);
        if(result.failed()){if(onStatus)onStatus(result.getErrorMessage());refreshFromDocument();return;}
        if(onParameterEdited)onParameterEdited(path);
    }
    int stepState(unsigned index) const
    {
        const auto value=document.getValue(metroPath+"metronomeStep"+juce::String(index+1)+"State");
        return juce::jlimit(0,3,value.isVoid()?(index==0?2:0):static_cast<int>(value));
    }
    void refreshSteps()
    {
        constexpr int counts[]{2,3,4,5,6,7,8,9,10,11,12,13,3,6,9,12,5,5,7,7,7};
        const auto selected=juce::jlimit(0,20,signature.getSelectedId()-1);
        const juce::String names[]{"Normal",uiText("Mute","Mudo"),uiText("Accent","Forte"),"Extra"};
        for(unsigned i=0;i<steps.size();++i) {
            const int state=stepState(i);
            steps[i].setButtonText(juce::String(i+1)+"\n"+names[state]);
            steps[i].setTitle(uiText("Beat ","Tempo ")+juce::String(i+1)+": "+names[state]);
            steps[i].setTooltip(steps[i].getTitle()+uiText(". Click to cycle.",". Clique para alternar."));
            steps[i].setEnabled(static_cast<int>(i)<counts[selected]);
            steps[i].setColour(juce::TextButton::buttonColourId,static_cast<int>(i)==currentStep?juce::Colour(0xff476676):juce::Colour(0xff293841));
        }
    }
};
}
