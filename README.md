# GameNativePC NX2

[English](#english) | [Português](#português)

## English

Runs PC games (Windows, 64-bit) on Nintendo Switch 2 homebrew, without the Steam client. Author: MEGASLAVMAN.

**Status:** experimental. See the list of tested games below. No online lobby (it depends on Steam).

### Example

![Dale & Dawson - Switch 2](docs/dale-fps.jpg)

Dale & Dawson running on Switch 2, with the FPS, GPU and memory counter at the top (main menu of the game). The game belongs to its developer and is not included.

### Tested games

Updated on 2026-12-29.

| Game | Type | Status |
|---|---|---|
| Dale & Dawson | 64-bit | Runs. 60 FPS in the main menu, with drops in some screen transitions. Controls still being improved. No online lobby. |
| Venba (GOG) | 32-bit | Reaches the main menu at 60 FPS, **without sound** for now. Gameplay still being tested. |
| Dragon Ball FighterZ | Easy Anti-Cheat | Did not start (tried before 32-bit support). The project does not bypass anti-cheat. |

Notes for Venba: it needs the 32-bit Wine files (not in the published release yet), `UnityCrashHandler32.exe` renamed so it does not start, and audio turned off for this game.

### What this project adds

- Game library screen with cover art (`horizon/src/nro_menu.h`).
- Automatic cover from a JPG or PNG in the game folder.
- Per-game settings: general, graphics, emulation, controller and advanced.
- Add games from the SD card with a file browser.
- Error notice in the menu when the last session ended badly.
- Back to the menu when the game is closed.
- English and Portuguese menu.
- Switch controller as keyboard and mouse (`SG_KBM=1`).
- FPS, GPU and memory counter (`SG_HUD=1`).

### Menu controls

A: play. Y: settings. X: add game. Minus: switch language. Plus: exit.

### Games folder

Put your games in `/GameNativePC-NX2/games/` on the SD card. The file browser (X) opens there.

### Covers

Put `capa.jpg`, `capa.png`, `cover.jpg`, `cover.png` or `library_600x900.jpg` in the game folder. A raw 300x450 RGBA file (`.raw`) also works.

### Game list

On the SD card, `/GameNativePC-NX2/wine/games.txt`, one game per line:

    Name|/path/game.exe|/path/cover.jpg|/path/extra-env.txt

Games, covers, DXVK and Steam files are not included.

### Base, credits and license

- [Steamgrator-Wine](https://github.com/marcussacana/Steamgrator-Wine) by Marcus André (commit 2519414).
- Wine (Valve's Proton 11.0 branch). See `AUTHORS` and `README.wine.md`.
- [stb_image](https://github.com/nothings/stb) by Sean Barrett and contributors (public domain or MIT).
- License: LGPL 2.1 or later (`LICENSE`). Modified in December 2026.
- Build instructions: `horizon/README.md`. You may add your own icon as `horizon/icon.jpg`.

Unofficial project, not affiliated with GameNative, Valve/Steam or Nintendo.

## Português

Roda jogos de PC (Windows, 64 bits) no Nintendo Switch 2 com homebrew, sem o cliente da Steam. Autor: MEGASLAVMAN.

**Estado:** experimental. Veja abaixo a lista de jogos testados. Sem lobby online (depende da Steam).

### Exemplo

![Dale & Dawson - Switch 2](docs/dale-fps.jpg)

Dale & Dawson rodando no Switch 2, com o contador de FPS, GPU e memória no topo (menu principal do jogo). O jogo pertence ao seu desenvolvedor e não acompanha o projeto.

### Jogos testados

Atualizado em 29/12/2026.

| Jogo | Tipo | Como está |
|---|---|---|
| Dale & Dawson | 64 bits | Roda. 60 FPS no menu principal, com quedas em algumas trocas de tela. Controles ainda em ajuste. Sem lobby online. |
| Venba (GOG) | 32 bits | Chega ao menu principal a 60 FPS, **sem som** por enquanto. A partida ainda está em teste. |
| Dragon Ball FighterZ | Easy Anti-Cheat | Não abriu (testado antes do suporte a 32 bits). O projeto não contorna anticheat. |

Notas do Venba: precisa dos arquivos de 32 bits do Wine (ainda não estão no release publicado), do `UnityCrashHandler32.exe` renomeado para não abrir e do som desligado nesse jogo.

### O que este projeto acrescenta

- Biblioteca de jogos com capa (`horizon/src/nro_menu.h`).
- Capa automática a partir de um JPG ou PNG na pasta do jogo.
- Configurações por jogo: geral, gráficos, emulação, controle e avançado.
- Adicionar jogos do cartão por um navegador de arquivos.
- Aviso de erro no menu quando a última partida terminou mal.
- Volta para o menu quando o jogo é fechado.
- Menu em português e inglês.
- Controle do Switch como teclado e mouse (`SG_KBM=1`).
- Contador de FPS, GPU e memória (`SG_HUD=1`).

### Controles do menu

A: jogar. Y: configurações. X: adicionar jogo. Menos: trocar idioma. Mais: sair.

### Pasta dos jogos

Coloque os jogos em `/GameNativePC-NX2/games/` no cartão. O navegador de arquivos (X) já abre nela.

### Capas

Coloque `capa.jpg`, `capa.png`, `cover.jpg`, `cover.png` ou `library_600x900.jpg` na pasta do jogo. Um arquivo RGBA cru de 300x450 (`.raw`) também funciona.

### Lista de jogos

No cartão, `/GameNativePC-NX2/wine/games.txt`, um jogo por linha:

    Nome|/caminho/jogo.exe|/caminho/capa.jpg|/caminho/env-extra.txt

Jogos, capas, DXVK e arquivos da Steam não acompanham o projeto.

### Base, créditos e licença

- [Steamgrator-Wine](https://github.com/marcussacana/Steamgrator-Wine), de Marcus André (commit 2519414).
- Wine (ramo Proton 11.0 da Valve). Veja `AUTHORS` e `README.wine.md`.
- [stb_image](https://github.com/nothings/stb), de Sean Barrett e colaboradores (domínio público ou MIT).
- Licença LGPL 2.1 ou posterior (`LICENSE`). Modificado em dezembro de 2026.
- Como compilar: `horizon/README.md`. Um ícone próprio pode ficar em `horizon/icon.jpg`.

Projeto não oficial, sem ligação com GameNative, Valve/Steam ou Nintendo.
