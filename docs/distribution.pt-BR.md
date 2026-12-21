# Compilar e validar o Reloaded Asato

[English](distribution.md) · [README](../README.pt-BR.md)

## Windows x64

O pacote portátil tem como alvo o Windows 11 x64. Extraia o ZIP inteiro e abra `Reloaded Standalone.exe` na pasta `Reloaded Asato`. Mantenha `Resources` ao lado do executável. Conecte a interface, abra **Áudio e MIDI** se precisar selecionar a entrada ou a saída e clique em **Tocar** para monitorar.

A compilação usa as ferramentas Visual C++ x64 do Visual Studio, um SDK do Windows, CMake 3.25 ou posterior, Ninja e Python 3.9 ou posterior. Execute na raiz do repositório.

```powershell
python scripts/build-windows.py
```

O ZIP `Reloaded-Asato-Windows-x64.zip` e o arquivo `.sha256` ficam em `build/asato-windows-x64/dist/`. Na pasta do download, compare o hash abaixo com o valor do checksum fornecido.

```powershell
Get-FileHash .\Reloaded-Asato-Windows-x64.zip -Algorithm SHA256
```

O GitHub Actions usa Windows Server 2025 x64 para compilar e abrir o app extraído do ZIP com configurações novas do aplicativo. O relatório do pacote vincula as imagens de amplificador e gabinete, os controles de monitoração e a restauração da sessão ao hash do ZIP. Ficam pendentes o aceite no desktop do Windows 11 e o ensaio com dispositivos físicos. [Workflow Windows](../.github/workflows/windows.yml)

## macOS ARM64

Use Apple Silicon, macOS 27.2 ou posterior, o SDK do macOS 27.2, CMake 3.25 ou posterior, Ninja e Python 3.9 ou posterior.

```sh
bash scripts/build-macos.sh
```

O GitHub Actions compila em Apple Silicon com Xcode 27.2. [Workflow macOS](../.github/workflows/macos.yml)

O script grava o ZIP com o app assinado ad hoc e seu checksum em `build/asato-macos-arm64/dist/`. Confira o download e extraia `Reloaded Standalone.app`.

```sh
shasum -a 256 -c Reloaded-Asato-macOS-arm64.zip.sha256
```

## Testes automatizados

As duas builds fixam a mesma revisão da JUCE 9.0.5 e conferem que a dependência está intacta. Os dez CTests cobrem a regravação de estado e presets, rotas e monitoração de áudio, interface do app, renderização offline de WAV, MIDI e IR próprio. Os casos de MIDI exercitam edições na fila, aplicação e reaprendizado da rota selecionada, cancelamento do aprendizado e restauração do mapa. O manifesto abrange 219 presets, 52 XMLs de modelos e interface e 10 XMLs da barra superior, gabinete e microfones. O Actions registra checksums dos ZIPs, relatórios JUnit e os resultados dos casos de MIDI nas duas plataformas. [Notas da versão e escopo das evidências](releases/v0.1.3.pt-BR.md)
