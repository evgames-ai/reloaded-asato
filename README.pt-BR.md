# Reloaded Asato

[English](README.md) · **Português (Brasil)**

Aplicativo standalone de guitarra para Windows 11 x64 e Macs com Apple Silicon. O Reloaded reúne três amplificadores, gabinetes, pedais, EQ, delay, reverb e utilidades de palco em uma janela. A interface abre em inglês. Use **EN / PT** para trocar de idioma e salvar sua preferência.

## De onde veio o Reloaded Asato

O Reloaded Asato nasceu na EV Games AI como um estudo da resposta ao toque nos timbres de Mateus Asato. O ponto de partida foi o Archetype: Mateus Asato. Trabalhamos primeiro na cadeia de áudio, dos amplificadores ao delay e ao reverb, e depois reunimos tudo num app de guitarra para Mac com visual próprio, presets, MIDI e sessões que guardam o timbre. Os cenários de comparação com o áudio original estão documentados nas notas da versão.

## O setup por trás da referência

Mateus descreveu seu ponto de partida como um amp com folga para tocar limpo, dois overdrives, delay e reverb. Em 2023, citou o Matchless DC30 e o Suhr Badger 35 entre seus amps de palco e o Bogner Shiva 20th Anniversary para gravação. Também contou que prefere captadores single-coil. Essa combinação ajuda a entender a passagem dos limpos articulados e acordes com ambiência para o crunch leve e os leads com sustain.

## O que dá para tocar no Reloaded

O **D30** cobre o limpo de resposta rápida e o começo da saturação. O **Star** vai do limpo mais encorpado ao crunch, e o **Vishnu** é a opção para solos com mais ganho e sustain. Compressor, dois drives e modulação ficam antes dos amps. Echo e reverb entram depois. Você pode posicionar os microfones do gabinete, carregar seu próprio IR e escolher entre 219 presets.

![Amplificador Reloaded com seletor de presets e botão Tocar](docs/screenshots/amp.png)

![Gabinete Reloaded com controles independentes de microfone](docs/screenshots/cabinet.png)

## Tocar

Baixe o ZIP da sua plataforma. No Windows, extraia o arquivo inteiro e abra **Reloaded Standalone.exe** ao lado da pasta `Resources`. Em Apple Silicon com macOS 27.2 ou posterior, extraia e abra **Reloaded Standalone.app**. [Downloads](https://github.com/evgames-ai/reloaded-asato/releases)

1. Conecte a guitarra à interface de áudio e prepare a saída de monitoramento.
2. Abra o **Reloaded Standalone** e clique em **Tocar**. Se precisar escolher um dispositivo, abra **Áudio e MIDI**.
3. Escolha um timbre pelo menu de presets. Use **Silenciar** para interromper a escuta.

Os três ícones selecionam Clean, Crunch e Lead. O gabinete pode acompanhar o amp escolhido ou manter sua própria seleção. O app salva o timbre, os ajustes de entrada e saída e os mapeamentos MIDI entre sessões.

## Compilar a partir do código-fonte

- **Windows x64** · Execute `python scripts/build-windows.py` com as ferramentas Visual C++ x64 do Visual Studio e um SDK do Windows. O ZIP e o checksum ficam em `build/asato-windows-x64/dist/`.
- **macOS ARM64** · Execute `bash scripts/build-macos.sh` em Apple Silicon com o SDK do macOS 27.2. O ZIP e o checksum ficam em `build/asato-macos-arm64/dist/`.

Instale CMake 3.25 ou posterior, Ninja e Python 3.9 ou posterior para qualquer uma das builds.

Os dois workflows do GitHub Actions compilam em Release, rodam dez CTests e conferem os **281 XMLs**, incluindo **219 presets**, no checkout e no pacote. Os testes cobrem a edição e o aprendizado de mapeamentos MIDI com eventos sintéticos. O workflow Windows também abre o app extraído e verifica Tocar, Silenciar e restauração da sessão com áudio sintético. [Compilação e validação](docs/distribution.pt-BR.md) · [Notas da v0.1.3](docs/releases/v0.1.3.pt-BR.md)

## Propriedade intelectual e declaração de clean-room

Este projeto é uma **implementação independente em clean-room**, construída inteiramente do zero com pesquisa acadêmica disponível publicamente, matemática padrão de DSP e bibliotecas de código aberto sob licenças permissivas, como MIT, Apache-2.0 e BSD.

 - **Sem engenharia reversa:** Nenhum binário, plugin, firmware ou executável proprietário de terceiros foi descompilado, desmontado ou inspecionado durante o desenvolvimento deste software.
 - **Somente recursos originais:** Todos os pesos de redes neurais, respostas ao impulso (IRs), algoritmos de DSP e recursos de interface incluídos neste repositório foram criados originalmente, treinados em hardware de propriedade do usuário ou obtidos de conjuntos de dados abertos com permissão expressa.
 - **Marcas registradas:** Todos os nomes de produtos, marcas e nomes de empresas mencionados para comparação funcional ou compatibilidade pertencem aos respectivos titulares. A menção não implica afiliação, endosso ou patrocínio.
