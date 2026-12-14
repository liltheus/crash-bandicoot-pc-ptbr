# Crash Bandicoot — Port Nativo PC (PT-BR / PAL)

*Created by Mlos*

Port nativo em **C** para Windows (sem emulador!) baseado no projeto open-source [`wurlyfox/c1`](https://github.com/wurlyfox/c1), adaptado para a edição **PAL (`SCES-00344`)**, traduzido em tempo real para **Português do Brasil**, com legendas sincronizadas, sistema de save portátil e suporte universal a controles.

Código aberto para quem quiser estudar, traduzir para outros idiomas, criar mods ou fazer sua própria versão (fork)!

---

## Principais novidades deste port

- **Tradução PT-BR em tempo real (`src/ptbr.c`):** menus, avisos de Memory Card, senhas, contadores dinâmicos e todas as **32 fases + chefes + fase secreta *Stormy Ascent* ("SUBIDA DA TEMPESTADE")** traduzidos em tempo de execução sem alterar a ISO.
- **Legendas PT-BR sincronizadas (`src/subtitles.c`):** hook direto no mixer de áudio (`src/audio.c`) detectando os EIDs das falas ADPCM (abertura, Game Over e batalha final contra o Dr. Neo Cortex) e exibindo legendas via overlay ImGui.
- **Sistema de Save nativo e portátil (`src/save.c`):** formato próprio (`CBS1` v1 com checksum) salvo em `save/`:
  - **Auto-Save** (`autosave.sav`) ao concluir fase ou coletar gema/chave
  - **Quick Save / Quick Load** (`F5` / `F8` -> `quicksave.sav`)
  - **3 Slots manuais** (`slot1.sav` .. `slot3.sav`) no menu `Esc` -> aba `SALVAR` (com opção de manter vidas)
  - **Memory Card virtual** (`memcard_00.sav`) integrado ao `CardControl` original
- **Suporte universal a gamepads (`src/pc/pad.c`):** backends SDL2 (`HIDAPI`, `XInput`, `DirectInput`, `RawInput`), banco `gamecontrollerdb.txt` (+2.300 controles mapeados), fallback automático via `SDL_Joystick` para genéricos/adaptadores e suporte **hot-plug** (até 16 dispositivos).
- **Teclado moderno por scancode:** Setas ou `WASD` para mover, `Z`/`Espaço` (pular), `X`/`Shift` (girar), `C` (agachar), `V` (HUD), `Enter` (Start), `Backspace` (Select), `Q`/`E` (L1/R1).
- **Vídeo e extras de PC (`Esc` / `F11`):** **60 FPS** por padrão (selecionável entre 30 / 60 / 120 / Sem Limite), **16:9 Widescreen**, tela cheia em `F11`, Perspectiva Nativa (`--hwpersp`), `--level 0x22` para abrir fases direto e menu estilizado com a fonte original do jogo (`Fon0T`).

---

## Como preparar os assets (`streams/`)

Por motivos de direitos autorais, **os arquivos originais do jogo (`.nsd` / `.nsf`) não acompanham este repositório**. Você precisa extrair de uma cópia sua de *Crash Bandicoot* (PS1 PAL `SCES-00344`):

1. Copie os arquivos `.NSD` e `.NSF` das pastas `/S0`, `/S1`, `/S2` e `/S3` do disco para a pasta `streams/` na raiz do projeto, **todos em letras minúsculas** (`s00000xx.nsd` / `s00000xx.nsf`).
2. Opcionalmente, use o script auxiliar `scripts/extract_iso.js` em Node.js passando o caminho do seu arquivo `.bin`:
   ```bash
   node scripts/extract_iso.js "caminho/para/Crash Bandicoot (Europe, Australia).bin"
   ```
   Ele extrai automaticamente todos os arquivos `.nsd`/`.nsf` em minúsculo para `streams/` e valida os headers `LDAT`.

---

## Como compilar (Windows 32-bit)

> A engine original (`GOOL`) depende de layout e aritmética de ponteiros **32-bit (x86 / Win32)**. Compile sempre mirando 32-bit.

### Requisitos
- **CMake 3.20+**
- Compilador **C11 / C++17 32-bit** (GCC via MinGW / `w64devkit` ou LLVM `clang-cl`; MSVC padrão `cl.exe` não é suportado)
- **OpenGL 2.0+**, **SDL2**, **FluidSynth** e **cimgui** (gerenciados pelo `CMakeLists.txt`)

### Build rápido com CMake + MinGW
```bash
cmake -S . -B build -G "MinGW Makefiles"
cmake --build build -j
```

Depois de compilar, garanta as DLLs do SDL2 / FluidSynth, o `gamecontrollerdb.txt` e a pasta `streams/` ao lado do executável para rodar. A documentação técnica original da engine também foi preservada em [`doc/README_UPSTREAM_C1.md`](doc/README_UPSTREAM_C1.md).

---

## Contribuindo e criando sua versão

Curtiu o projeto? Fique à vontade para dar um **fork**, abrir **Issues** ou mandar **Pull Requests**:
- Quer traduzir pra outro idioma? Dá uma olhada em `src/ptbr.c` e `src/subtitles.c`.
- Quer melhorar controles, saves ou vídeo? Confira `src/pc/pad.c`, `src/save.c` e `src/ext/gui.c`.
- Quer mapear novas strings do jogo? Veja o script `scripts/dump_strings.js`.

---

## Créditos e Licença

- Base original da decompilação/engine: [`wurlyfox/c1`](https://github.com/wurlyfox/c1)
- Adaptação PAL, tradução PT-BR, legendas, saves, controles universais e empacotamento PC: **Mlos**

*Created by Mlos*
