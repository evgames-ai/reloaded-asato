# Compilar e validar no macOS

[English](distribution.md) · [README](../README.pt-BR.md)

Execute `bash scripts/build-macos.sh` no checkout com CMake, Ninja, Python 3.9 ou posterior e o SDK do macOS 27.2. O script obtém a dependência de compilação na revisão fixada e confere a cópia antes de usá-la.

O workflow usa o [runner Xcode 27 para Apple Silicon](https://github.com/actions/runner-images/blob/main/images/macos/xcode-27-arm64-Readme.md) e seleciona o Xcode 27.2. Oito testes cobrem a regravação de parâmetros e presets, a saída para a interface, as rotas de áudio, a interface visual, a renderização offline de WAV, MIDI e IR próprio. O teste visual usa o Default do pacote e o teste offline gera seus próprios WAVs. O manifesto registra os 219 presets, 52 XMLs de modelos e interface e 10 XMLs da barra superior, gabinete e microfones.

O script local grava em `build/asato-macos-arm64/dist/` o ZIP com o app assinado ad hoc e o checksum SHA-256. O GitHub Actions mantém juntos o ZIP, o relatório JUnit e o checksum. Os ensaios físicos de áudio e MIDI e a primeira abertura em outro Mac ficam fora desta validação.

Para preparar o instalador público com a abertura padrão pelo Finder, use assinatura Developer ID e notarização Apple. [Documentação de notarização da Apple](https://developer.apple.com/documentation/security/notarizing-macos-software-before-distribution)
