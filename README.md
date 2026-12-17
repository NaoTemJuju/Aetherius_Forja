# AETHERIUS — FORJA

Minigame 3D interativo de ferraria **100% mouse-first** para o servidor de RP **Aetherius** (Skyrim SE / AE + SkyMP + `AetheriusUI_Northstar`), construído sobre plugin SKSE em **C++23** (DirectX 11 + ImGui + XAudio2 + CommonLibSSE-NG) e serviço autoritativo em **Node.js**.

> **Totalmente isolado do `Hearthbrew.dll`:** menu próprio (`AetheriusForjaMenu`), log próprio (`AetheriusForja.log`), eventos próprios (`AetheriusForge.*`) e pastas de assets próprias (`Data/meshes/AetheriusForja/`, `Data/textures/AetheriusForja/`, `Data/SKSE/Plugins/AetheriusForja/`).

---

## Estado Atual das Mecânicas

### 1. Dois fluxos completos de produção (`CraftMode`)
- **Forja de Armas (`WeaponForge`):**
  1. **Aquecer Fornalha (`HeatForge`):** fornalha inicia em `0%`; cada carvão soma `+15%` com arremesso parabólico + fole até a faixa verde (sem teto artificial — passar da faixa ideal gera risco real de superaquecimento/oxidação).
  2. **Aquecer Metal (`HeatMetal`):** puxar os lingotes reais da receita no baú (bloqueado até aquecer a fornalha) e aquecer nas brasas.
  3. **Moldar na Bigorna (`ShapeMetal`):** golpes carregados com deformação contínua, troca manual de ferramentas (sem troca automática — é obrigatório guardar uma ferramenta antes de pegar outra ou um molde), ciclos naturais de reaquecimento (~3–4 golpes por aquecimento) e cancelamento seguro ao soltar o martelo fora da peça.
  4. **Têmpera (`Quench`):** mergulhar na tina de água na janela ideal (soltar na zona verde).
  5. **Acabamento na Morsa / Rebolo (`FinishVise`):** etapas táteis adaptadas ao tipo de arma.
- **Fundição (`SmeltArmor`, `SmeltShield`, `SmeltKit`):**
  1. **Fundir Lingotes (`Smelter`):** fundição inicia em `0%` (silenciosa até ser ativada/alimentada); tanto a fornalha esquerda (carvão + fole) quanto a fundição podem ser aquecidas em qualquer etapa.
  2. **Pegar Molde na Estante (`MoldShelf`):** estante traseira rústica com moldes esculpidos (Armadura em argila refratária adaptada automaticamente para **Peitoral, Capacete, Botas ou Manoplas**, além de Escudo e Kit em pedra) — clique para trazer/devolver à base de fundição na bancada.
  3. **Despejar e Solidificar (`CastMold`):** cadinho com despejo animado no contorno real da peça e devolução por clique esquerdo ou direito.
  4. **Reaquecer e Moldar na Bigorna (`ShapeMetal`):** 6 estágios progressivos limpos para as **4 peças de Armadura** (*Peitoral, Capacete, Botas e Manoplas* em casca metálica fina e anatômica, sem ângulos de 90°) e para **Escudo**.
  5. **Têmpera (`Quench`)** e **Acabamento na Bancada (`FinishVise`):** Armaduras e Escudos saem da morsa e são trabalhados no centro da bancada sobre uma manta de couro (`ForgeWorkMat.nif`):
  - **Armadura (4 modelos próprios):** *Polir peça (shader progressivo) → Rebitar lado esquerdo → Rebitar lado direito → Prender fitas de couro e fivelas*:
    - **Peitoral:** 12 rebites (6+6) + 6 fitas de couro (9 etapas);
    - **Capacete (3D redondo universal):** 8 rebites (4+4 inclinados na cúpula) + 2 fitas jugulares (5 etapas);
    - **Botas:** 8 rebites (4+4) + 4 fitas de couro (7 etapas);
    - **Manoplas:** 6 rebites (3+3) + 4 fitas de couro (7 etapas).
     - **Escudo:** *Rebitar umbo → Cravar aro 360° → Fixar alça de couro*.
     - **Kit:** *Alinhar pino central → Fixar encaixes → Calibrar corte com pedra*.

### 2. Montagem real de empunhadura para Lâminas (Novato → Mestre)
Para todas as **Adagas, Espadas 1H e Espadas Grandes (2H)** de todos os ranks (**Novato, Aprendiz, Adepto, Especialista e Mestre**), ao concluir o último golpe na bigorna a peça já assume o **modelo `.nif` real da arma do Skyrim/mods** (sem bainha) com recorte geométrico automático na base da guarda (`Scene::MeasureWeaponHandle`) e espiga metálica tingida no material real da arma:

1. **Polir o metal** (remove a carepa/fuligem da têmpera sobre a lâmina + espiga, sem brilho plástico).
2. **Posicionar cabo real na espiga** (o próprio cabo recortado do `.nif` da arma, preservando textura e normal map originais).
3. **Martelar cabo até a guarda** (4 batidas horizontais ritmadas no pomo com o martelo posicionado à direita).
4. **Cravar 2 rebites no topo do cabo** (escala proporcional à largura real do cabo e assentados rentes à superfície).
5. **Afiar lâmina no rebolo giratório** (pedalar com `[ESPAÇO]` e deslizar somente a lâmina na roda, sem encostar guarda/cabo).

- **Armas orgânicas / sem empunhadura metálica tradicional** permanecem no fluxo simples (sem espiga/rebites): *Espada de Madeira, Navalha, Faca de mesa, Espada de Renegado (Forsworn) e Espada Falmer / Falmer Afiada*.
- **Armas de haste** (*Machado de Guerra, Machado de Batalha, Maça e Martelo de Guerra*) e **Bestas** usam seus fluxos dedicados atuais na morsa.

### 3. Cobertura de Materiais (Tiers 1–6) e Áudio
- **Materiais detectados automaticamente** (por keywords oficiais do Skyrim/CC/mods + fallback PT-BR/EN): *Ferro, Pele, Couro, Aço, Prata, Renegado, Forja Celeste, Guarda da Aurora, Aço Akaviri/Blades, Placas de Aço, Élfico/Bosmer, Dwemer/Enânico, Órquico, Nórdico Antigo/Draugr, Nórdico/Herói Nórdico, Quitina/Falmer, Vidro/Malaquita, Ébano/Nightingale, Stalhrim, Âmbar, Daédrico e Dragão*.
- **Pacote sonoro remasterizado (83 WAVs 48kHz):** loops contínuos com crossfade circular *equal-power* (`jmp = 0.0000`), filtro passa-baixa suave em `Audio.cpp` (`kMaster = 0.85f`), sem cortes secos, e sons dedicados para moldes, lingotes e polimento.
- **Resultado binário (`Success` / `Failed` / `Cancelled`):** sem regra/bônus de `Master`; conclusão na tela final exclusivamente pelo botão **Concluir** (sem fechamento acidental por `[ESPAÇO]` ou `[ESC]`).

---

## Estrutura do Repositório

```text
Aetherius_Forja/
├── Data/                                   # Mod pronto para instalar/ativar no MO2 (independente de load order)
│   ├── SKSE/Plugins/
│   │   ├── AetheriusForja.dll              # Plugin SKSE Release x64 (SE + AE via Address Library)
│   │   ├── AetheriusForja.ini              # Configuração (modo multiplayer Aetherius ativo)
│   │   └── AetheriusForja/
│   │       ├── Fonts/                      # Sovngarde-Bold.ttf + fontes de suporte
│   │       ├── Sounds/                     # 83 arquivos WAV 48kHz remasterizados
│   │       ├── Translations/               # AetheriusForja_PORTUGUESE.txt
│   │       └── UI/                         # Pergaminhos RGBA
│   ├── meshes/AetheriusForja/              # 113 malhas .nif (bancada, estante, moldes de 4 peças de armadura, estágios, ferramentas)
│   └── textures/                           # 28 texturas .dds PBR + normal maps
├── forge-src/                              # Código-fonte C++23 + testes nativos + geradores Python
│   ├── CMakeLists.txt
│   ├── src/sim/                            # ForgeSim.h / ForgeSim.cpp (simulação pura sem Skyrim)
│   ├── src/plugin/                         # Render3D, Scene, Overlay, Audio, Forge, AetheriusForgeBridge
│   ├── tests/                              # aetherius_forge_test.cpp (12 suítes unitárias)
│   └── tools/                              # make_forge_meshes.py, make_forge_sounds.py, remaster_forge_sounds.py, nif.py
├── server/                                 # Serviço autoritativo Node.js + configuração + testes
│   ├── config/forge-defaults.json
│   ├── src/forge-minigame-service.cjs
│   ├── src/index.cjs
│   └── tests/forge-minigame.test.cjs       # 4 suítes de teste autoritativo / anti-cheat
├── integrations/aetherius-ui-northstar/
│   ├── INTEGRACAO-FORJA-3D.md              # Guia completo de integração Cliente + Servidor + Produção
│   └── ATUALIZACAO-E-MIGRACAO-DEV.md       # Changelog detalhado desde 93e74c9 e guia de update seguro para o dev oficial
└── build-forja.bat                         # Pipeline de testes Node + C++ + build Release da DLL
```

---

## Como Compilar e Testar

```powershell
# 1. Testes do servidor autoritativo (Node.js — 4/4)
node --test server/tests/forge-minigame.test.cjs

# 2. Testes nativos da simulação pura C++ (ForgeSim — 12/12)
forge-src\build_tests\run_tests.bat

# 3. Build completo (testes + compilação Release x64 + cópia para Data\SKSE\Plugins\AetheriusForja.dll)
build-forja.bat
```

> **Nota sobre o build:** `build-forja.bat` usa as variáveis de ambiente `AETHERIUS_EXTERN_DIR` (pasta com `CommonLibSSE-NG` / `imgui`) e `AETHERIUS_PREFIX_DIR` (prefixo `vcpkg` `x64-windows`). Para apenas instalar o mod no cliente, basta usar diretamente a pasta `Data/` já compilada.

---

## Integração com o Servidor Oficial (`AetheriusUI_Northstar`)

Consulte os guias técnicos em `integrations/aetherius-ui-northstar/`:
- **Integração completa (primeira instalação):** [`INTEGRACAO-FORJA-3D.md`](integrations/aetherius-ui-northstar/INTEGRACAO-FORJA-3D.md) — contrato JSON, pontos de ligação cliente/servidor e resolução segura de `.esl` sem load order fixa.
- **Atualização incremental no servidor oficial (a partir do commit `93e74c9`):** [`ATUALIZACAO-E-MIGRACAO-DEV.md`](integrations/aetherius-ui-northstar/ATUALIZACAO-E-MIGRACAO-DEV.md) — lista exata dos 26 arquivos cliente alterados, SHA-256 da DLL, changelog técnico completo e instruções para atualizar sem sobrescrever/reverter o servidor oficial.
