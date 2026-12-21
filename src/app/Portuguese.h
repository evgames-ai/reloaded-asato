#pragma once
#include <juce_core/juce_core.h>
#include <atomic>
#include <utility>

namespace reloaded::app
{
enum class UiLanguage { english, portuguese };

inline std::atomic<UiLanguage> uiLanguage { UiLanguage::english };

inline bool isPortuguese() noexcept
{
    return uiLanguage.load (std::memory_order_relaxed) == UiLanguage::portuguese;
}

inline juce::String uiText (const char* english, const char* portuguese)
{
    return juce::String::fromUTF8 (isPortuguese() ? portuguese : english);
}

inline UiLanguage loadUiLanguage (const juce::File& file)
{
    if (file.existsAsFile() && ! file.isSymbolicLink() && file.getSize() <= 16384)
        if (auto xml = juce::XmlDocument::parse (file))
            if (xml->hasTagName ("reloadedLanguage") && xml->getIntAttribute ("version") == 1
                && xml->getStringAttribute ("language") == "pt-BR")
                return UiLanguage::portuguese;
    return UiLanguage::english;
}

inline juce::Result saveUiLanguage (const juce::File& file, UiLanguage language)
{
    const auto failure = [] {
        return juce::Result::fail (uiText ("Could not save the language preference.",
                                          "Não foi possível salvar a preferência de idioma."));
    };
    if (file.isSymbolicLink() || file.getParentDirectory().isSymbolicLink()
        || (file.exists() && ! file.existsAsFile()))
        return failure();
    if (file.getParentDirectory().createDirectory().failed()) return failure();
    juce::XmlElement xml ("reloadedLanguage");
    xml.setAttribute ("version", 1);
    xml.setAttribute ("language", language == UiLanguage::portuguese ? "pt-BR" : "en");
    juce::TemporaryFile temporary (file);
    return xml.writeTo (temporary.getFile()) && temporary.overwriteTargetFileWithTemporary()
        ? juce::Result::ok() : failure();
}

// UI boundary only: contract/console diagnostics retain their original text.
// Log the exact source message before returning the localized presentation.
inline juce::String localizedStateError (const juce::String& original, bool preserveUnrelatedDiagnostic = false)
{
    if (original.isEmpty()) return {};
    juce::Logger::writeToLog ("STATE UI error: " + original);
    if (! isPortuguese()) return original;
    const std::pair<const char*, const char*> messages[] {
        { "Could not open the previous session. The original file was kept.",
          "Não foi possível abrir a sessão anterior. O arquivo original foi preservado." },
        { "Could not migrate the previous session. The original file was kept.",
          "Não foi possível migrar a sessão anterior. O arquivo original foi preservado." },
        { "Cannot read preset (maximum 16 MiB)", "Não foi possível ler o preset (limite de 16 MiB)." },
        { "Invalid, truncated or unsupported binary ValueTree preset", "Arquivo de preset inválido, incompleto ou em formato não compatível." },
        { "Expected asato-X ValueTree with appModel child", "Este arquivo não é um preset compatível com o app." },
        { "No loaded preset", "Nenhum preset carregado." },
        { "Cannot write preset", "Não foi possível gravar o preset." },
        { "Invalid preset parameter path", "Parâmetro do preset inválido." },
        { "Multiple parametersMap resources", "Foram encontrados recursos duplicados no aplicativo." },
        { "Missing parametersMap XML resource", "Os recursos necessários do aplicativo não foram encontrados." },
        { "Empty parametersMap resource", "Os recursos necessários do aplicativo estão vazios." }
    };
    for (const auto& entry : messages)
        if (original == entry.first) return juce::String::fromUTF8 (entry.second);
    // A mixed UI sink (MIDI) also receives already-localized diagnostics from
    // other adapters. Translate known state failures without replacing those.
    if (preserveUnrelatedDiagnostic) return original;
    return juce::String::fromUTF8 ("Não foi possível concluir a operação. Verifique o arquivo ou o local escolhido.");
}

inline juce::String localizedParameterChoice (const juce::String& choice)
{
    if (! isPortuguese()) return choice;
    const std::pair<const char*, const char*> choices[] {
        { "Normal", "Normal" }, { "Thick", "Encorpado" }, { "Thicker", "Mais encorpado" },
        { "Free", "Livre" }, { "Host", "Transporte" }, { "Mono", "Mono" }, { "Stereo", "Estéreo" },
        { "On", "Ativado" }, { "Off", "Desativado" },
        { "Plate", "Placa" }, { "Hall", "Salão" }, { "Tremolo", "Trêmolo" },
        { "Dynamic 57", "Dinâmico 57" }, { "Dynamic 57 Off-Axis", "Dinâmico 57 fora do eixo" },
        { "Dynamic 409", "Dinâmico 409" }, { "Dynamic 421", "Dinâmico 421" },
        { "Condenser 184", "Condensador 184" }, { "Condenser 414", "Condensador 414" },
        { "Condenser 4006", "Condensador 4006" }, { "Condenser U47", "Condensador U47" },
        { "Ribbon 121", "Fita 121" }, { "Ribbon 160", "Fita 160" }, { "Custom IR", "IR próprio" }
    };
    for (const auto& entry : choices)
        if (choice.equalsIgnoreCase (entry.first)) return juce::String::fromUTF8 (entry.second);
    return choice;
}

inline juce::String localizedParameterName(juce::String name)
{
    if (! isPortuguese())
    {
        name = name.replace ("Amp 1", "D30").replace ("Amp 2", "Star").replace ("Amp 3", "Vishnu");
        if (name.startsWith ("metronomeStep") && name.endsWith ("State"))
            return "Metronome beat " + name.retainCharacters ("0123456789");
        const std::pair<const char*, const char*> utilities[] {
            { "tunerActive", "Tuner Active" }, { "tunerMuteActive", "Mute Instrument While Tuning" },
            { "tunerReferenceFrequency", "Tuning Reference" }, { "metronomeVolume", "Metronome Volume" },
            { "metronomePan", "Metronome Pan" }, { "metronomeTimeSignature", "Metronome Time Signature" },
            { "metronomeNoteLength", "Metronome Subdivision" }, { "metronomeSoundSet", "Metronome Sound" },
            { "leftCabStereo", "Left Mic Stereo" }, { "rightCabStereo", "Right Mic Stereo" },
            { "doublerBypassGainMute", "Mute Doubler Bypass" },
            { "summedStereoInputCompensationGain", "Summed Stereo Input Compensation" }
        };
        for (const auto& item : utilities)
            if (name == item.first) return item.second;
        return name;
    }
    const std::pair<const char*,const char*> exact[]{
        {"Input Gain","Ganho de entrada"},{"Output Gain","Ganho de saída"},
        {"Gate Active","Redutor de ruído ativo"},{"Gate Threshold","Limiar do redutor de ruído"},
        {"Transpose","Transposição"},{"Doubler Spread","Abertura do doubler"},
        {"doublerBypassGainMute","Silenciar desvio do doubler"},
        {"summedStereoInputCompensationGain","Compensação da entrada estéreo somada"},
        {"Tap Tempo BPM","Tempo do tap (BPM)"},{"tunerActive","Afinador ativo"},
        {"tunerMuteActive","Silenciar entrada ao afinar"},{"tunerReferenceFrequency","Frequência de referência do afinador"},
        {"metronomeVolume","Volume do metrônomo"},{"metronomePan","Panorama do metrônomo"},
        {"metronomeTimeSignature","Compasso do metrônomo"},{"metronomeNoteLength","Figura do metrônomo"},
        {"metronomeSoundSet","Som do metrônomo"},{"Metronome Play/Stop","Iniciar/parar metrônomo"},
        {"Active Pre FX Section","Ativar seção de pedais"},{"Active Amp Section","Ativar amplificadores"},
        {"Active EQ Section","Ativar equalizadores"},{"Active Cab Section","Ativar gabinetes"},
        {"Active Post FX Section","Ativar seção de efeitos"},{"Amp/Cab Linked","Gabinete independente do amp"},
        {"Amp Type","Tipo de amplificador"},{"Cab Type (Unlinked)","Tipo de gabinete (sem vínculo)"},
        {"leftCabStereo","Microfone esquerdo em estéreo"},{"rightCabStereo","Microfone direito em estéreo"},
        {"Preset Previous","Preset anterior"},{"Preset Next","Próximo preset"}
    };
    for(const auto& item:exact)if(name==item.first)return juce::String::fromUTF8(item.second);
    if(name.startsWith("metronomeStep")&&name.endsWith("State"))
        return juce::String::fromUTF8("Passo do metrônomo ")+name.retainCharacters("0123456789");
    const std::pair<const char*,const char*> phrases[]{
        {"Amp 1","D30"},{"Amp 2","Star"},{"Amp 3","Vishnu"},
        {"High Pass","Passa-altas"},{"Low Pass","Passa-baixas"},
        {"Low Cut","Corte de graves"},{"High Cut","Corte de agudos"},
        {"Pre-Delay","Pré-atraso"},{"Mid Boost","Realce de médios"},
        {"Mode Selector","Seletor de modo"},{"Sync Mode","Modo de sincronismo"},
        {"Sync Note","Figura de sincronismo"},{"Tape Mod","Modulação da fita"},
        {"Tape Drive","Saturação da fita"},{"Middle","Médios"},{"Compressor Comp","Compressor · Compressão"}
    };
    for(const auto& item:phrases)name=name.replace(item.first,juce::String::fromUTF8(item.second));
    auto words=juce::StringArray::fromTokens(name," ","");
    const std::pair<const char*,const char*> dictionary[]{
        {"Active","ativo"},{"Threshold","limiar"},{"Gain","ganho"},{"Output","saída"},
        {"Volume","volume"},{"Mix","mistura"},{"Tone","timbre"},{"Cut","corte"},
        {"Bass","graves"},{"Mid","médios"},{"Treble","agudos"},{"Presence","presença"},
        {"Bright","brilho"},{"Level","nível"},{"Mode","modo"},{"Speed","velocidade"},
        {"Master","volume geral"},{"Shift","deslocamento"},{"Power","liga/desliga"},
        {"Intensity","intensidade"},{"Cab","gabinete"},{"Mic","microfone"},{"Type","tipo"},
        {"Position","posição"},{"Distance","distância"},{"Phase","fase"},{"Pan","panorama"},
        {"Room","Ambiência"},{"Send","envio"},{"Echo","Eco"},{"Feedback","realimentação"},
        {"Time","tempo"},{"Width","largura"},{"Decay","decaimento"},{"Mod","Modulação"},
        {"L","esq."},{"R","dir."}
    };
    for(auto& word:words)for(const auto& item:dictionary)if(word==item.first){word=juce::String::fromUTF8(item.second);break;}
    return words.joinIntoString(" ");
}

inline juce::String localizedParameterGroup(const juce::String& name)
{
    if (! isPortuguese())
        return name == "Amp 1" ? "D30" : name == "Amp 2" ? "Star" : name == "Amp 3" ? "Vishnu" : name;
    const std::pair<const char*,const char*> groups[]{
        {"Utilities","Entrada e saída"},{"Tuner","Afinador"},{"Metronome","Metrônomo"},
        {"Pre FX","Pedais"},{"Drive 1","Drive 1 · Protein"},{"Drive 2","Drive 2 · 1981"},
        {"Mod","Modulação"},{"Amp Section","Amplificadores"},{"Amp 1","D30"},{"Amp 2","Star"},{"Amp 3","Vishnu"},
        {"EQ Section","Equalizadores"},{"EQ 1","Equalizador · D30"},{"EQ 2","Equalizador · Star"},{"EQ 3","Equalizador · Vishnu"},
        {"Cab Section","Seção de gabinetes"},{"Cabinets","Gabinetes"},{"Post FX Section","Efeitos após o amplificador"},{"Preset","Presets"}
    };
    for(const auto& item:groups)if(name==item.first)return juce::String::fromUTF8(item.second);
    return name;
}

inline void setUiLanguage (UiLanguage language)
{
    uiLanguage.store (language, std::memory_order_relaxed);
    if (language == UiLanguage::english)
    {
        juce::LocalisedStrings::setCurrentMappings (nullptr);
        return;
    }
    // JUCE's const-char constructor is ASCII; explicitly decode UTF-8 here and
    // at all visible non-ASCII literals in the application.
    auto text = juce::String::fromUTF8 (R"pt(language: Português brasileiro
countries: br

"Audio device type:" = "Tipo de dispositivo:"
"Output:" = "Saída:"
"Input:" = "Entrada:"
"Device:" = "Dispositivo:"
"Active input channels:" = "Canais de entrada ativos:"
"Active output channels:" = "Canais de saída ativos:"
"Active MIDI inputs:" = "Entradas MIDI ativas:"
"MIDI Output:" = "Saída MIDI:"
"No MIDI inputs available" = "Nenhuma entrada MIDI disponível"
"Sample rate:" = "Taxa de amostragem:"
"Audio buffer size:" = "Tamanho do buffer de áudio:"
"Test" = "Testar"
"Plays a test tone" = "Reproduz um tom de teste"
"none" = "nenhum"
"(no audio input channels found)" = "(nenhum canal de entrada encontrado)"
"(no audio output channels found)" = "(nenhum canal de saída encontrado)"
"Show advanced settings..." = "Mostrar configurações avançadas..."
"Control Panel" = "Painel de controle"
"Opens the device's own control panel" = "Abre o painel de controle do dispositivo"
"Reset Device" = "Reiniciar dispositivo"
"Resets the audio interface - sometimes needed after changing a device's properties in its custom control panel" = "Reinicia a interface de áudio após alterações em seu painel de controle"
"Error when trying to open audio device!" = "Não foi possível abrir o dispositivo de áudio."
"Bluetooth MIDI" = "MIDI por Bluetooth"
"Scan for bluetooth MIDI devices" = "Buscar dispositivos MIDI por Bluetooth"
"OK" = "OK"
"Cancel" = "Cancelar"
"Open" = "Abrir"
"Save" = "Salvar"
"Delete" = "Excluir"
"Select All" = "Selecionar tudo"
"Copy" = "Copiar"
"Paste" = "Colar"
"Cut" = "Recortar"
"Undo" = "Desfazer"
"Redo" = "Refazer"
"Services" = "Serviços"
"Hide" = "Ocultar"
"Hide Others" = "Ocultar outros"
"Show All" = "Mostrar todos"
"Quit" = "Encerrar"
)pt");
    juce::LocalisedStrings::setCurrentMappings (new juce::LocalisedStrings (text, false));
}

inline void useBrazilianPortuguese() { setUiLanguage (UiLanguage::portuguese); }
}
