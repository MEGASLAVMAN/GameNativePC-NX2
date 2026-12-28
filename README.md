# GameNativePC NX2

[English](#english) | [Português](#português)

## English

Runs PC games (Windows, 64-bit) on Nintendo Switch 2 homebrew, without the Steam client. Author: MEGASLAVMAN.

**Status:** experimental. Tested with one game (Dale & Dawson), with no online lobby (it depends on Steam).

### What this project adds

- Game library screen with cover art (`horizon/src/nro_menu.h`).
- Per-game settings: general, graphics, emulation, controller and advanced.
- Add games from the SD card with a file browser.
- English and Portuguese menu.
- Switch controller as keyboard and mouse (`SG_KBM=1`).
- FPS, GPU and memory counter (`SG_HUD=1`).

### Menu controls

A: play. Y: settings. X: add game. Minus: switch language. Plus: exit.

### Game list

On the SD card, `/SteamNX2/wine/games.txt`, one game per line:

    Name|/path/game.exe|/path/cover.raw|/path/extra-env.txt

The cover is raw 300x450 RGBA. Games, covers, DXVK and Steam files are not included.

### Base, credits and license

- [Steamgrator-Wine](https://github.com/marcussacana/Steamgrator-Wine) by Marcus André (commit 2519414).
- Wine (Valve's Proton 11.0 branch). See `AUTHORS` and `README.wine.md`.
- License: LGPL 2.1 or later (`LICENSE`). Modified in December 2026.
- Build instructions: `horizon/README.md`. You may add your own icon as `horizon/icon.jpg`.

Unofficial project, not affiliated with GameNative, Valve/Steam or Nintendo.

## Português

Roda jogos de PC (Windows, 64 bits) no Nintendo Switch 2 com homebrew, sem o cliente da Steam. Autor: MEGASLAVMAN.

**Estado:** experimental. Testado com um jogo (Dale & Dawson), sem lobby online (depende da Steam).

### O que este projeto acrescenta

- Biblioteca de jogos com capa (`horizon/src/nro_menu.h`).
- Configurações por jogo: geral, gráficos, emulação, controle e avançado.
- Adicionar jogos do cartão por um navegador de arquivos.
- Menu em português e inglês.
- Controle do Switch como teclado e mouse (`SG_KBM=1`).
- Contador de FPS, GPU e memória (`SG_HUD=1`).

### Controles do menu

A: jogar. Y: configurações. X: adicionar jogo. Menos: trocar idioma. Mais: sair.

### Lista de jogos

No cartão, `/SteamNX2/wine/games.txt`, um jogo por linha:

    Nome|/caminho/jogo.exe|/caminho/capa.raw|/caminho/env-extra.txt

A capa é RGBA cru de 300x450. Jogos, capas, DXVK e arquivos da Steam não acompanham o projeto.

### Base, créditos e licença

- [Steamgrator-Wine](https://github.com/marcussacana/Steamgrator-Wine), de Marcus André (commit 2519414).
- Wine (ramo Proton 11.0 da Valve). Veja `AUTHORS` e `README.wine.md`.
- Licença LGPL 2.1 ou posterior (`LICENSE`). Modificado em dezembro de 2026.
- Como compilar: `horizon/README.md`. Um ícone próprio pode ficar em `horizon/icon.jpg`.

Projeto não oficial, sem ligação com GameNative, Valve/Steam ou Nintendo.
