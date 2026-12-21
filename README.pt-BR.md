# Reloaded Asato

[English](README.md) · **Português (Brasil)**

Aplicativo standalone de guitarra para Macs com Apple Silicon. O Reloaded reúne três amplificadores, gabinetes, pedais, EQ, delay, reverb e utilidades de palco em uma janela. A interface abre em inglês. Use **EN / PT** para trocar de idioma e salvar sua preferência.

![Amplificador Reloaded com seletor de presets e botão Tocar](docs/screenshots/amp.png)

![Gabinete Reloaded com controles independentes de microfone](docs/screenshots/cabinet.png)

## Tocar

1. Conecte a guitarra à interface de áudio e prepare a saída de monitoramento.
2. Abra o **Reloaded Standalone** e clique em **Tocar**. Se precisar escolher um dispositivo, abra **Áudio e MIDI**.
3. Escolha um timbre pelo menu de presets. Use **Silenciar** para interromper a escuta.

Os três ícones selecionam Clean, Crunch e Lead. O gabinete pode acompanhar o amp escolhido ou manter sua própria seleção. O app salva o timbre, os ajustes de entrada e saída e os mapeamentos MIDI entre sessões.

## Compilar para macOS

Use Apple Silicon com macOS 27.2 ou posterior, SDK do macOS 27.2, CMake, Ninja e Python 3.9 ou posterior.

```sh
bash scripts/build-macos.sh
```

O script compila em Release, executa seis testes automáticos e grava o ZIP de teste assinado e o SHA-256 em `build/asato-macos-arm64/dist/`. Ele confere todos os **281 XMLs**, incluindo **219 presets**, nas fontes, no app e no ZIP. O GitHub Actions executa a mesma build com Xcode 27.2 e guarda o relatório e o checksum.

[Compilação e validação](docs/distribution.pt-BR.md) · [Notas da v0.1.0](docs/releases/v0.1.0.pt-BR.md)
