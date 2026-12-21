# Compilar e validar no macOS

[English](distribution.md) · [README](../README.pt-BR.md)

Execute `bash scripts/build-macos.sh` no checkout com CMake, Ninja, Python 3.9 ou posterior e o SDK do macOS 27.2. O script obtém a dependência de compilação na revisão fixada e confere a cópia antes de usá-la.

O workflow usa o [runner Xcode 27 para Apple Silicon](https://github.com/actions/runner-images/blob/main/images/macos/xcode-27-arm64-Readme.md) e seleciona o Xcode 27.2. Ele testa a leitura e regravação de presets, o áudio nativo, as rotas de áudio, a interface, MIDI e IR próprio. O manifesto registra os 219 presets, 52 XMLs de modelos e interface e 10 XMLs da barra superior, gabinete e microfones.

O script local grava o ZIP de teste com assinatura ad hoc e o SHA-256 em `build/asato-macos-arm64/dist/`. O GitHub Actions fornece o resultado dos testes e o checksum do pacote gerado. Os ensaios físicos de áudio e MIDI e a primeira abertura em outro Mac ficam fora desta validação.

Para preparar o instalador público com a abertura padrão pelo Finder, use assinatura Developer ID e notarização Apple. [Documentação de notarização da Apple](https://developer.apple.com/documentation/security/notarizing-macos-software-before-distribution)
