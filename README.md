# GameNativePC NX2

Roda jogos de PC (Windows, 64 bits) no Nintendo Switch 2 com homebrew, sem o cliente da Steam.
Autor do projeto: MEGASLAVMAN.

**Estado:** experimental. Testado com um jogo (Dale & Dawson), sem lobby (depende da Steam).

## O que este projeto acrescenta

- Tela de escolha de jogo com capa (`horizon/src/nro_menu.h`).
- Controle do Switch como teclado e mouse (`SG_KBM=1`).
- Contador de FPS, GPU e memoria (`SG_HUD=1`).

## Lista de jogos

No cartao, `/SteamNX2/wine/games.txt`, uma linha por jogo:

    Nome|/caminho/jogo.exe|/caminho/capa.raw|/caminho/env-extra.txt

A capa e RGBA cru de 300x450. Jogos, capas, DXVK e arquivos da Steam nao acompanham o projeto.

## Base, creditos e licenca

- [Steamgrator-Wine](https://github.com/marcussacana/Steamgrator-Wine), de Marcus Andre (commit 2519414).
- Wine (ramo Proton 11.0 da Valve). Veja `AUTHORS` e `README.wine.md`.
- Licenca LGPL 2.1 ou posterior (`LICENSE`). Modificado em dezembro de 2026.
- Como compilar: `horizon/README.md`. Um icone proprio pode ficar em `horizon/icon.jpg`.

Projeto nao oficial, sem ligacao com GameNative, Valve/Steam ou Nintendo.