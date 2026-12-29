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
| Dale & Dawson | 64-bit | Opens and shows its main menu at 60 FPS, but **cannot be played yet**: it needs Steam. |
| Venba (GOG) | 32-bit | Reaches the main menu at 60 FPS, **without sound** for now. Gameplay still being tested. |
| FATE: The Traitor Soul (GOG) | 32-bit | Playable. Loads fast, about 180 FPS in the main menu and 63-71 FPS in game (GPU 28-37%, 2.9 GB RAM). Needs manual adjustments, see below. |

Notes for Venba: it needs the 32-bit Wine files (not in the published release yet), `UnityCrashHandler32.exe` renamed so it does not start, and audio turned off for this game.

![FATE: The Traitor Soul - Switch 2](docs/fate-fps.jpg)

FATE running on Switch 2, with the FPS, GPU and memory counter at the top. The game belongs to its developer and is not included.

Notes for FATE: the manual adjustments are not part of the app yet (a relocation list for `Fate.exe`, the NX_COMPAT flag on some of the game files, and a per-game `.env`). Keep `SG_GRAVAR` off: the step recorder writes to the SD card on every system call and makes the game very slow.

#### 0.0.61 (source only, not tested on the console yet)

Optional per-game settings in the game `.env`, all off by default: `SG_MEDIR=1` (FPS, GPU, RAM, file and audio numbers in the log), `SG_CACHE=1` (cache of file lookups in the games folder), `SG_NX=1` (refuse executable data memory to old programs), `SG_PAUSA=1` (suspend point for threads waiting on an address), `SG_AUDIO_MS=170` (longer audio buffer).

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
| Dale & Dawson | 64 bits | Abre e mostra o menu principal a 60 FPS, mas **ainda não dá para jogar**: precisa da Steam. |
| Venba (GOG) | 32 bits | Chega ao menu principal a 60 FPS, **sem som** por enquanto. A partida ainda está em teste. |
| FATE: The Traitor Soul (GOG) | 32 bits | Jogável. Carrega rápido, cerca de 180 FPS no menu principal e 63 a 71 FPS dentro do jogo (GPU 28-37%, 2,9 GB de RAM). Precisa de ajustes manuais, veja abaixo. |

Notas do Venba: precisa dos arquivos de 32 bits do Wine (ainda não estão no release publicado), do `UnityCrashHandler32.exe` renomeado para não abrir e do som desligado nesse jogo.

![FATE: The Traitor Soul - Switch 2](docs/fate-fps.jpg)

FATE rodando no Switch 2, com o contador de FPS, GPU e memória no topo. O jogo pertence ao seu desenvolvedor e não acompanha o projeto.

Notas do FATE: os ajustes manuais ainda não fazem parte do app (uma lista de relocação para o `Fate.exe`, a marca NX_COMPAT em alguns arquivos do jogo e um `.env` próprio). Deixe o `SG_GRAVAR` desligado: o gravador de passos escreve no cartão a cada chamada de sistema e deixa o jogo muito lento.

#### 0.0.61 (só o código, ainda não testada no console)

Ajustes opcionais no `.env` de cada jogo, todos desligados de fábrica: `SG_MEDIR=1` (FPS, GPU, RAM, arquivos e áudio no log), `SG_CACHE=1` (cache de busca de arquivos na pasta dos jogos), `SG_NX=1` (recusa memória de dados executável a programas antigos), `SG_PAUSA=1` (ponto de pausa para threads esperando um endereço), `SG_AUDIO_MS=170` (buffer de som maior).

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
