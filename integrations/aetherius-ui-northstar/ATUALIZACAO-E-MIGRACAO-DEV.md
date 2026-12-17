# Guia de Atualização e Integração Incremental — AETHERIUS FORJA

> **Público-alvo:** Desenvolvedor responsável pela integração no servidor oficial (`AetheriusUI_Northstar` / SkyMP + modpack oficial).  
> **Base de comparação:** todas as mudanças acumuladas desde o commit **`93e74c9`** (versão base inicial integrada anteriormente no servidor oficial), englobando:
> - **Update 1 (`00ff9e8`):** 4 peças de armadura (*Peitoral, Capacete, Botas, Manoplas*), redução de ~20% na prévia final de armaduras e aquecimento livre da fornalha/fundição em qualquer etapa.
> - **Update 2 (HEAD atual):** Novo Capacete 3D redondo universal + molde, novos números/distribuição/profundidade de rebites e fitas de couro nas 4 peças de armadura, e bloqueio de pousar lingote na bancada.

---

## 1. Resumo Executivo: O que muda no Cliente vs. Servidor Oficial

| Camada | Precisa atualizar? | Risco de sobrescrever / voltar updates do servidor oficial? |
|---|---|---|
| **Backend / Servidor (`server/` e `AetheriusUI_Northstar`)** | **Não exige alteração de código.** Zero *breaking changes* no contrato JSON (`AetheriusForge.StartMinigame`, `CancelMinigame`, `MinigameResult`). | **Nenhum**, desde que você **não sobrescreva** arquivos do servidor — mantenha a integração que já está rodando no servidor oficial intacta. |
| **Modpack Cliente — DLL (`Data/SKSE/Plugins/AetheriusForja.dll`)** | **Sim (obrigatório).** Substituir 1 arquivo. | **Nenhum.** A DLL mantém compatibilidade 100% retroativa com o contrato atual. |
| **Modpack Cliente — Malhas (`Data/meshes/AetheriusForja/*.nif`)** | **Sim (obrigatório).** 1 arquivo modificado + 24 novos arquivos `.nif`. | **Nenhum.** Só adiciona/atualiza malhas dentro de `meshes/AetheriusForja/`. |
| **Modpack Cliente — INI, Áudio, Texturas, Fontes, Traduções, UI** | **Não mudou nada** desde `93e74c9`. | **Preserve** seu `AetheriusForja.ini` oficial se já tiver configurações customizadas. |

> **Resumo direto:** para atualizar a Forja no servidor oficial **sem reverter nada** do que você já implementou no backend, basta aplicar o **delta de 26 arquivos em `Data/`** no modpack do cliente e rodar as 2 verificações opcionais da [Seção 5](#5-verificações-no-servidor-oficial-sem-reescrever-código).

---

## 2. Lista Exata dos Arquivos Alterados desde `93e74c9`

### 2.1. Pacote Cliente (`Data/`) — **26 arquivos no total**

#### Arquivo binário modificado (1)
| Status | Caminho relativo | SHA-256 (Release x64 SE/AE) |
|---|---|---|
| **Modificado** | `Data/SKSE/Plugins/AetheriusForja.dll` | `3781868EEF1696D753096440F0CAA10E278FCF6D442575F7B6C5A5F1F8DF5644` |

#### Malhas `.nif` modificadas ou novas (25)
| Status | Grupo | Arquivos em `Data/meshes/AetheriusForja/` |
|---|---|---|
| **Modificado** (1) | Molde de Peitoral | `ForgeMoldArmor.nif` |
| **Novos** (3) | Moldes das 3 novas peças | `ForgeMoldHelmet.nif`, `ForgeMoldBoots.nif`, `ForgeMoldGauntlets.nif` |
| **Novos** (3) | Metal fundido nos moldes | `ForgeMoltenFill_Helmet.nif`, `ForgeMoltenFill_Boots.nif`, `ForgeMoltenFill_Gauntlets.nif` |
| **Novos** (6) | Estágios de Capacete 3D (bigorna → bancada) | `Shape_Helmet_1.nif`, `Shape_Helmet_2.nif`, `Shape_Helmet_3.nif`, `Shape_Helmet_4.nif`, `Shape_Helmet_5.nif`, `Shape_Helmet_6.nif` |
| **Novos** (6) | Estágios de Botas (bigorna → bancada) | `Shape_Boots_1.nif`, `Shape_Boots_2.nif`, `Shape_Boots_3.nif`, `Shape_Boots_4.nif`, `Shape_Boots_5.nif`, `Shape_Boots_6.nif` |
| **Novos** (6) | Estágios de Manoplas (bigorna → bancada) | `Shape_Gauntlets_1.nif`, `Shape_Gauntlets_2.nif`, `Shape_Gauntlets_3.nif`, `Shape_Gauntlets_4.nif`, `Shape_Gauntlets_5.nif`, `Shape_Gauntlets_6.nif` |

> **Total de arquivos em `Data/meshes/AetheriusForja/` após o update:** sobe de `89` para **`113` arquivos `.nif`**.  
> **O que NÃO precisa ser copiado/sobrescrito:** `Data/SKSE/Plugins/AetheriusForja.ini`, `Data/SKSE/Plugins/AetheriusForja/Sounds/*`, `Fonts/*`, `Translations/*`, `UI/*`, `Data/textures/*`, `server/*`.

### 2.2. Código-Fonte (`forge-src/`) — **5 arquivos alterados** (para referência ou build próprio)

| Arquivo | Resumo do que mudou desde `93e74c9` |
|---|---|
| `forge-src/src/sim/ForgeSim.h` | Novos valores `ArmorHelmet`, `ArmorBoots`, `ArmorGauntlets` em `WeaponShape`; helper `IsArmorShape()`; `kMaxViseSteps` expandido de `6` para `10`; `customPinCount` + `customPinX/Y[6]` em `ViseStepSpec`; declaração `ViseStepRivetPinPos(stepIdx, pinIdx, outX, outY)`. |
| `forge-src/src/sim/ForgeSim.cpp` | Aquecimento livre da fornalha (`AddCoal` / `PumpBellows`) e fundição (`StokeSmelter`) em qualquer etapa de Armadura/Escudo (`m_stage != Stage::Finished`); alvos de bigorna próprios para Capacete (padrão circular na cúpula), Botas e Manoplas; etapas e coordenadas exatas de rebites e fitas para cada uma das 4 peças de armadura (`ArmorPlate` = 9 etapas, `ArmorHelmet` = 5, `ArmorBoots` = 7, `ArmorGauntlets` = 7); implementação de `ViseStepRivetPinPos`. |
| `forge-src/src/plugin/Forge.cpp` | Detecção automática das 4 peças via biped slots de `RE::TESObjectARMO` + fallback PT-BR/EN; seleção dinâmica de molde/preenchimento/estágios `1..6` para cada peça; redução da prévia final (`g_pOutput`) de Armadura de `72.0` para `56.0` (`Z = 35.5`); HUD exibindo **Fornalha** e **Carvão (Fornalha)** também em Armadura/Escudo ao olhar para a esquerda (`g_camPanX < -75`) ou segurar carvão/fole; arrays expandidos `g_pRivetPins[12]`, `g_pStrapSegs[6]`, `g_pStrapAnchors[6]`, `g_pBuckles[6]`; `ViseSurfaceZ` calibrada diretamente sobre os vértices reais dos 4 `.nif` (elimina rebites levantados nas laterais do Peitoral e na joelheira das Botas); `ScreenToViseLocal` com 3 iterações de ponto fixo no Capacete 3D (elimina paralaxe); profundidade real de rebites (`pinScale = 1.05f`, `driven = -1.72 * pinScale`) com alinhamento pela normal 3D da cúpula no Capacete; `strapBridgeLift` + escala proporcional de fivelas/âncoras em Capacete, Botas e Manoplas (elimina clipping sobre cristas convexas e mantém 100% das âncoras dentro da peça); renderização persistente de todas as fitas já concluídas; bloqueio em `HandlePieceDrop` para nunca pousar lingote na bancada (`PieceLocation::Rack`). |
| `forge-src/tools/make_forge_meshes.py` | Geração das 24 novas malhas de Capacete, Botas e Manoplas e atualização de `ForgeMoldArmor.nif`; remodelagem completa do Capacete (`Shape_Helmet_1..6.nif`, `ForgeMoldHelmet.nif`, `ForgeMoltenFill_Helmet.nif`) para formato universal 3D hemisférico oco de parede dupla com faixa inferior reforçada e crista sagital. |
| `forge-src/tests/aetherius_forge_test.cpp` | Nova suíte `TestAllFourArmorPiecesAndFreeHearthHeat` + atualização de `TestNewCoalSmeltCapPourAndViseModes` e `TestTactileViseGesturesAllEquipment` validando todas as 4 peças, contagens exatas de rebites/fitas e aquecimento livre (**12/12 testes passando**). |

---

## 3. Detalhamento Técnico de Todas as Mudanças

### 3.1. Quatro Modelos Completos de Armadura (Update 1)
Antes do commit `00ff9e8`, qualquer item de armadura usava o mesmo molde e a mesma malha de Peitoral (`ArmorPlate`). Agora o cliente reconhece e renderiza **4 silhuetas distintas** durante todo o ciclo (estante de moldes → despejo do metal líquido → 6 estágios de batida na bigorna → têmpera → acabamento na bancada sobre a manta de couro), mantendo **100% da coloração/material dinâmicos** (Tiers 1–6) e o shader progressivo de polimento:

1. **Peitoral (`WeaponShape::ArmorPlate`)** — `ForgeMoldArmor.nif` + `ForgeMoltenFill_Armor.nif` + `Shape_Armor_1..6.nif`
2. **Capacete (`WeaponShape::ArmorHelmet`)** — `ForgeMoldHelmet.nif` + `ForgeMoltenFill_Helmet.nif` + `Shape_Helmet_1..6.nif`
3. **Botas (`WeaponShape::ArmorBoots`)** — `ForgeMoldBoots.nif` + `ForgeMoltenFill_Boots.nif` + `Shape_Boots_1..6.nif`
4. **Manoplas (`WeaponShape::ArmorGauntlets`)** — `ForgeMoldGauntlets.nif` + `ForgeMoltenFill_Gauntlets.nif` + `Shape_Gauntlets_1..6.nif`

**Como o plugin identifica qual das 4 peças está sendo forjada (`DetectCraftModeAndShape` em `Forge.cpp`):**
1. **Prioridade 1 (mais precisa — via `TESObjectARMO`):** se o servidor enviar `outputPlugin` + `outputLocalFormId`, a DLL resolve o `RE::TESForm` nativo do jogo, faz `As<RE::TESObjectARMO>()` e lê os **biped slots reais** do item:
   - `kHead` / `kHair` / `kLongHair` / `kCirclet` / `kEars` → `ArmorHelmet`
   - `kFeet` / `kCalves` → `ArmorBoots`
   - `kHands` / `kForearms` → `ArmorGauntlets`
   - `kShield` → `CraftMode::SmeltShield` (`WeaponShape::Shield`)
   - `kBody` (ou fallback de armadura) → `ArmorPlate`
2. **Prioridade 2 (fallback por nome PT-BR/EN):** caso o form não seja encontrado ou não tenha biped slot, analisa `outputName` (ex.: `elmo`, `capacete`, `capuz`, `helm`, `hood`; `bota`, `greva`, `boot`, `sabaton`; `manopla`, `luva`, `braçadeira`, `gauntlet`, `bracer`, `glove`).

### 3.2. Novo Formato Universal de Capacete 3D (Update 2)
O primeiro protótipo de capacete do Update 1 tinha aspecto de placa plana dobrada em "U". No Update 2 ele foi substituído por uma **cúpula hemisférica 3D universal**:
- **Malha polar de parede dupla oca (`Shape_Helmet_1..6.nif`, 3170 vértices cada):** evolui suavemente de um disco/domo baixo fundido (`stage 1`) até um capacete medieval redondo universal completo (`stage 6`), com faixa inferior reforçada (*browband*), leve crista sagital e recorte frontal sutil.
- **Molde e preenchimento fundido (`ForgeMoldHelmet.nif` + `ForgeMoltenFill_Helmet.nif`):** cavidade circular em cúpula alinhada à nova silhueta do capacete.
- **Escala dedicada e zero paralaxe:**
  - Na bigorna: `WeaponDisplayLength` reduzido para `24.0 + 3.0 * progress` e alvos de martelada distribuídos em anel ao redor da cúpula + coroa central.
  - Na bancada (`FinishVise`): `displaySize = 27.0` (contra `39.0` nas outras 3 peças), cabendo com conforto sobre a manta de couro.
  - `ScreenToViseLocal` executa **3 iterações de ponto fixo** usando `ViseSurfaceZ(lx, ly)` para projetar o cursor do mouse diretamente sobre a curvatura real da cúpula 3D, eliminando desvios de paralaxe ao clicar nos rebites laterais ou arrastar as fitas jugulares.

### 3.3. Nova Distribuição, Profundidade Real e Quantidades de Rebites e Fitas de Couro (Update 2)

| Peça de Armadura | Etapas Totais na Bancada | Polimento | Rebites (Esq + Dir = Total) | Fitas de Couro / Fivelas |
|---|---:|---:|---:|---:|
| **Peitoral (`ArmorPlate`)** | **9** | 1 | 6 + 6 = **12 rebites** (3 ombro + 3 lateral em cada lado) | **6 fitas** (3 esq + 3 dir: superior, central, inferior) |
| **Capacete (`ArmorHelmet`)** | **5** | 1 | 4 + 4 = **8 rebites** (arco lateral acompanhando a cúpula) | **2 fitas jugulares** (1 esq + 1 dir) |
| **Botas (`ArmorBoots`)** | **7** | 1 | 4 + 4 = **8 rebites** (4 na bota esq + 4 na bota dir: joelheira, greva, tornozelo) | **4 fitas** (2 bota esq + 2 bota dir: cano e tornozelo) |
| **Manoplas (`ArmorGauntlets`)** | **7** | 1 | 3 + 3 = **6 rebites** (3 na manopla esq + 3 na manopla dir: dorso, punho, canhão) | **4 fitas** (2 manopla esq + 2 manopla dir: punho e antebraço) |

**Ajustes técnicos na renderização 3D da bancada:**
- **Profundidade exata dos rebites:** `ForgeRivetPin.nif` possui haste em `z = 0.0..1.55` e cabeça esférica em `z = 1.23..2.07`. Com `pinScale = 1.05f` para armaduras:
  - Pendente: `surfOffset = -0.70 * pinScale` (saliente para o jogador enxergar e cravar).
  - Cravado (`driven`): `surfOffset = -1.72 * pinScale` (100% da haste afundada dentro do metal, restando apenas a calota redonda da cabeça totalmente rente à superfície, inclusive nas laterais do Peitoral e na joelheira das Botas).
- **Inclinação pela normal da cúpula (Capacete 3D):** em `placeRivetPin`, o plugin calcula a normal 3D local por diferenças finitas em `ViseLocalToWorld`, orienta o pino com `RotZ(yaw) * RotY(tilt)` e aplica `surfPos + nrm * surfOffset`, garantindo que os 8 rebites entrem perpendicularmente na curvatura redonda do elmo.
- **Superfície calibrada diretamente nos vértices reais dos 4 `.nif` (`ViseSurfaceZ`):**
  - `ArmorBoots`: perfil real da crista até a joelheira (`ly = +0.72`) e bordas laterais, centrado no eixo real de cada bota (`|lx| = 0.565`).
  - `ArmorGauntlets`: perfil real do dorso, punho e antebraço, centrado no eixo real de cada manopla (`|lx| = 0.570`).
  - `ArmorHelmet`: cúpula hemisférica (`lx / 0.628`, `ly / 0.818`).
  - `ArmorPlate`: queda anatômica real do centro do peito até os ombros e bordas laterais (`|lx| / 0.88`, `|ly - 0.04| / 1.15`).
- **Fitas 100% contidas na silhueta + ponte automática contra clipping (`strapBridgeLift`):**
  - Todas as âncoras e fivelas foram reposicionadas **dentro** da borda real de cada malha (incluindo as fitas inferiores do Peitoral trazidas mais para o centro da cintura e intercaladas com os rebites laterais para zero colisão, e jugulares do Capacete ancoradas dentro da borda inferior-lateral).
  - Em peças convexas (Capacete, Botas e Manoplas), `strapBridgeLift` amostra 4 pontos intermediários de `ViseSurfaceZ` entre a âncora e a fivela para impedir que a crista do metal atravesse o meio da tira de couro, usando escala proporcional mais compacta (`anchorScale = 0.82f`, `buckleScale = 0.84f`, `strapWidthScale = 0.86f`) para encaixe limpo na largura de cada peça.
  - Todas as fitas/presilhas/fivelas já presas permanecem visíveis simultaneamente em 3D (`g_pStrapSegs[6]`, `g_pStrapAnchors[6]`, `g_pBuckles[6]`, `g_pRivetPins[12]`) até o fim do acabamento.

### 3.4. Prévia 3D Final de Armaduras ~20% Menor (Update 1)
- Em `Forge.cpp`, na tela de conclusão (`g_pOutput`), o tamanho da prévia 3D rotativa para `CraftMode::SmeltArmor` foi reduzido de `72.0` para **`56.0`** (cerca de -22%) e centralizado em `Z = 35.5`, evitando que botas, peitorais ou capacetes grandes ultrapassem a caixa de conclusão. Armas e Escudos mantêm `72.0`.

### 3.5. Aquecimento Livre da Fornalha e Fundição em Armaduras/Escudos (Update 1)
- Em `ForgeSim.cpp` (`AddCoal`, `PumpBellows`, `StokeSmelter`) e `Forge.cpp`: durante a produção de Armadura ou Escudo (`IsSmeltMode()`), o jogador agora pode **jogar carvão e puxar o fole na fornalha esquerda** (ou usar a pá na fundição direita) **em qualquer momento** antes de `Stage::Finished` (exceto no close-up da bancada).
- Quando o jogador olha para a esquerda (`g_camPanX < -75.0f`) ou segura carvão/fole em modo Armadura/Escudo, o HUD lateral exibe automaticamente as barras **Fornalha** (com faixa ideal de trabalho) e **Carvão (Fornalha)**, permitindo pré-aquecer as brasas enquanto o metal derrete na fundição ou esfria no molde.

### 3.6. Bloqueio de Largar Lingote em Cima da Bancada (Update 2)
- Em `Forge.cpp` (`HandlePieceDrop`): removido o fallback `else if (loc == af::PieceLocation::Chest) g_sim.TakeIngotFromChest()` no modo Arma.
- Agora, ao puxar um lingote da caixa de lingotes:
  - **Soltar sobre as brasas** (modo Arma) ou **sobre a porta da Fundição** (modo Fundição) → deposita o lingote normalmente.
  - **Soltar em qualquer outro lugar (incluindo sobre a bancada)** → devolve o lingote diretamente para a caixa de lingotes (`PieceLocation::Chest`) com feedback sonoro suave (`ingot_drop`). O lingote nunca mais fica pousado na bancada.

---

## 4. Passo a Passo para Integrar no Servidor Oficial (Sem Voltar Updates)

### Opção A — Atualização direta dos arquivos do cliente (mais rápida e segura)
Use esta opção se você já tem o servidor oficial integrado e **não quer mexer no código do servidor**:

1. **No modpack do cliente (`AETHERIUS - FORJA/`):**
   - Substitua **apenas** `SKSE/Plugins/AetheriusForja.dll` pela versão nova (`Data/SKSE/Plugins/AetheriusForja.dll`, SHA-256 `3781868EEF1696D753096440F0CAA10E278FCF6D442575F7B6C5A5F1F8DF5644`).
   - Copie os **25 arquivos `.nif`** listados na [Seção 2.1](#21-pacote-cliente-data--26-arquivos-no-total) para `meshes/AetheriusForja/` (sobrescrevendo apenas `ForgeMoldArmor.nif` e adicionando os 24 novos arquivos de Helmet, Boots e Gauntlets).
   - **NÃO sobrescreva** `SKSE/Plugins/AetheriusForja.ini` se o servidor oficial já tiver parâmetros próprios nele.
2. **No servidor oficial (`AetheriusUI_Northstar` / Node.js):**
   - **Não copie nem sobrescreva nenhum arquivo da pasta `server/`** do repositório — o protocolo não mudou.
   - Apenas faça as 2 checagens rápidas da [Seção 5](#5-verificações-no-servidor-oficial-sem-reescrever-código).

### Opção B — Se você mantém um fork Git da Forja
Se você clonou este repositório a partir de `93e74c9` e tem commits próprios no servidor/config:

```bash
# 1. Buscar atualizações sem alterar sua branch atual
git fetch origin

# 2. Conferir exatamente o diff desde o seu commit base (93e74c9)
git diff --name-status 93e74c9..origin/main

# 3. Trazer APENAS a DLL e as malhas atualizadas do cliente, sem tocar em server/ ou .ini:
git checkout origin/main -- \
  Data/SKSE/Plugins/AetheriusForja.dll \
  Data/meshes/AetheriusForja/ForgeMoldArmor.nif \
  Data/meshes/AetheriusForja/ForgeMoldHelmet.nif \
  Data/meshes/AetheriusForja/ForgeMoldBoots.nif \
  Data/meshes/AetheriusForja/ForgeMoldGauntlets.nif \
  Data/meshes/AetheriusForja/ForgeMoltenFill_Helmet.nif \
  Data/meshes/AetheriusForja/ForgeMoltenFill_Boots.nif \
  Data/meshes/AetheriusForja/ForgeMoltenFill_Gauntlets.nif \
  Data/meshes/AetheriusForja/Shape_Helmet_1.nif \
  Data/meshes/AetheriusForja/Shape_Helmet_2.nif \
  Data/meshes/AetheriusForja/Shape_Helmet_3.nif \
  Data/meshes/AetheriusForja/Shape_Helmet_4.nif \
  Data/meshes/AetheriusForja/Shape_Helmet_5.nif \
  Data/meshes/AetheriusForja/Shape_Helmet_6.nif \
  Data/meshes/AetheriusForja/Shape_Boots_1.nif \
  Data/meshes/AetheriusForja/Shape_Boots_2.nif \
  Data/meshes/AetheriusForja/Shape_Boots_3.nif \
  Data/meshes/AetheriusForja/Shape_Boots_4.nif \
  Data/meshes/AetheriusForja/Shape_Boots_5.nif \
  Data/meshes/AetheriusForja/Shape_Boots_6.nif \
  Data/meshes/AetheriusForja/Shape_Gauntlets_1.nif \
  Data/meshes/AetheriusForja/Shape_Gauntlets_2.nif \
  Data/meshes/AetheriusForja/Shape_Gauntlets_3.nif \
  Data/meshes/AetheriusForja/Shape_Gauntlets_4.nif \
  Data/meshes/AetheriusForja/Shape_Gauntlets_5.nif \
  Data/meshes/AetheriusForja/Shape_Gauntlets_6.nif
```

*(Se você compila a DLL no seu próprio CI/build, faça merge/cherry-pick apenas dos 5 arquivos listados na [Seção 2.2](#22-código-fonte-forge-src--5-arquivos-alterados) e rode `build-forja.bat`.)*

---

## 5. Verificações no Servidor Oficial (Sem Reescrever Código)

Embora **nenhuma alteração obrigatória** no backend seja necessária, vale conferir 2 pontos no payload `AetheriusForge.StartMinigame` que o servidor oficial envia ao cliente:

1. **Envio correto de `outputPlugin` + `outputLocalFormId` (crítico para `.esl` e detecção automática das 4 peças de armadura):**
   - Sempre envie o par estável **`outputPlugin`** (ex.: `"Skyrim.esm"`, `"1FS.esl"`, `"NordwarUA_Armor.esp"`) + **`outputLocalFormId`** (FormID local sem o índice da load order — em `.esl` são apenas os 12 bits `0x000..0xFFF`, ex.: `0x80A`, nunca o FormID completo com `0xFExxx`).
   - A DLL usa `RE::TESDataHandler::LookupForm(outputLocalFormId, outputPlugin)` para resolver o item independente da load order do jogador.
   - Se `outputPlugin` vier vazio ou o FormID tiver índice de load order diferente entre cliente e servidor, a DLL pode resolver o form errado (por exemplo, cair em um item não-arma e abrir modo Fundição/Kit em vez de Arma).
2. **Temporizador / anti-cheat de duração máxima ou mínima (se o servidor tiver um próprio):**
   - Com o aumento de etapas na bancada (especialmente Peitoral com 12 rebites + 6 fitas = 9 etapas), o tempo médio de uma peça de armadura aumentou em ~15–25s.
   - Se o servidor oficial tiver um **timeout de sessão muito curto** (ex.: expiração automática de sessão ativa em 2–3 minutos), recomenda-se manter o `sessionTtlMs` em pelo menos **10–15 minutos** (`forge-defaults.json` usa `900000` ms = 15 min).

---

## 6. Checklist de Validação Pós-Integração (In-Game)

- [ ] **Forja de Arma (lingote):** puxar lingote da caixa e soltar sobre a bancada → lingote volta imediatamente para a caixa (não pousa na mesa); soltar nas brasas funciona normalmente.
- [ ] **Peitoral de Ferro (ou qualquer material):**
  - Pré-aquecer a fornalha esquerda (carvão + fole) já durante a fundição → barras **Fornalha** e **Carvão (Fornalha)** aparecem ao olhar à esquerda.
  - Bancada exibe **9 etapas**: 1 Polir → 6 rebites esq → 6 rebites dir (todos afundados com só a cabeça visível) → 6 fitas de couro (3 esq + 3 dir, todas permanecem visíveis).
  - Tela de conclusão exibe o peitoral ~20% menor, cabendo limpo acima do card.
- [ ] **Capacete / Elmo:**
  - Molde redondo na estante; na última batida da bigorna o capacete assume formato **3D redondo universal** (cúpula hemisférica oca).
  - Bancada exibe **5 etapas**: 1 Polir → 4 rebites esq + 4 rebites dir (inclinados na curvatura do capacete) → 2 fitas jugulares.
- [ ] **Botas:**
  - Molde e 6 estágios de par de botas; bancada exibe **7 etapas** (1 Polir + 4+4 = 8 rebites + 4 fitas).
- [ ] **Manoplas:**
  - Molde e 6 estágios de par de manoplas; bancada exibe **7 etapas** (1 Polir + 3+3 = 6 rebites + 4 fitas).
- [ ] **Testes automatizados (validados antes do release):**
  - `node --test server/tests/forge-minigame.test.cjs` → **4/4 passando**
  - `forge-src\build_tests\run_tests.bat` → **12/12 passando**
