# Plano de build do Reloaded Asato para Windows x64

[English](windows-build-plan.md) · [README](../README.pt-BR.md)

O primeiro alvo é um app standalone portátil para **Windows 11 x64**, com o visual Reloaded, inglês como idioma padrão e preferência **EN / PT** salva. Com uma interface utilizável conectada, o fluxo é abrir o app, escolher um preset e clicar em **Tocar**. **Áudio e MIDI** permite selecionar os dispositivos quando precisar. O ensaio físico com guitarra, interface e MIDI continua como débito de validação.

## Portar e empacotar

1. Adicionar um script de build para Windows e um job próprio no GitHub Actions com o runner x64 `windows-2025`. Usar a JUCE 9.0.5 na revisão já fixada e registrar compilador, SDK do Windows, versão do CMake e configuração de build. Começar com MSVC e escolher as opções de ponto flutuante a partir das regressões do DSP. [Referência de runners do GitHub](https://docs.github.com/en/actions/reference/runners/github-hosted-runners) · [Opções de ponto flutuante do MSVC](https://learn.microsoft.com/en-us/cpp/build/reference/fp-specify-floating-point-behavior)
2. Qualificar o perfil de DSP do Windows e a configuração de dispositivos no fluxo normal do app. Revisar as escolhas por plataforma para amps, EQ, modulação e reamostragem, e passar um sinal sintético pelo mesmo callback de áudio usado na monitoração. [Seleção de perfis](../src/app/NativeParameterBinding.h) · [Cadeia de sinal](../src/dsp/NativeSignalPath.cpp)
3. Organizar o executável, materiais da interface, dependências de execução necessárias, avisos das fontes e `Resources/reconstruction` em uma estrutura que o app encontre a partir do executável. Reutilizar o manifesto XML para conferir as fontes, a pasta montada e o ZIP Windows. Verificar que os testes de PCM e interface rodam a partir de um checkout limpo do Git. [Localização dos recursos](../src/app/Main.cpp) · [Manifesto XML](../src/resources/manifest.json)

## Critérios de aceite

- **Build limpa.** O job Windows gera `Reloaded-Asato-Windows-x64.zip`, o arquivo SHA-256, o resultado da conferência dos **281 XMLs** e um relatório JUnit ligados ao commit. A build e os testes do macOS também passam no mesmo commit.
- **Oito testes passam.** Exigir `recovered-product-view`, `native-product-surface`, `recovered-offline-render`, `recovered-state-roundtrip`, `standalone-adapter`, `native-midi-controller`, `native-host-stream` e `native-custom-ir-files`. A varredura cobre **219 presets e 436 trocas monitoradas**, com amostras finitas e pico máximo de amostra de **1,0 em ganho unitário**.
- **Sessão limpa do Windows.** Extrair o ZIP fora do checkout, em um caminho com espaços. Abrir o executável, carregar Default e conferir Tocar, Silenciar, seleção de dispositivos, uma rota de áudio virtual ou sintética, troca de idioma e restauração da sessão. Conferir seleção de presets e navegação com escala de tela de 100% e 150%. Verificar importação de IR e mapeamento MIDI nos testes automatizados. Registrar a versão do Windows, o hash do pacote e os resultados.
- **Evidência de PCM.** Repetir os cenários offline com as mesmas entradas e verificar PCM determinístico por build Windows. Uma declaração de paridade bit a bit com um produto de referência exige capturas Windows correspondentes e verificadas. Registrar a taxa, a rota, o tamanho de bloco e as divergências por caso. A comparação macOS ARM64 vale para a referência arquivada daquela plataforma. [Comparação e validação no Mac](releases/v0.1.0.pt-BR.md)

O ZIP Windows fica pronto para validação do usuário quando a build limpa, os testes e a checagem em sessão limpa passarem com evidências vinculadas ao mesmo pacote.
