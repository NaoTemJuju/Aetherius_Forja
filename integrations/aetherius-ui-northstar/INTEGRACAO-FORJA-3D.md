# Integração `AETHERIUS - FORJA` ↔ `AetheriusUI_Northstar`

Este guia documenta tudo o que o dev responsável precisa para integrar o minigame 3D **`AETHERIUS - FORJA`** ao ambiente oficial do **Aetherius** (cliente SkyMP + servidor autoritativo Node.js + catálogo oficial de profissões).

---

## 1. Divisão de Responsabilidades (Cliente vs. Servidor)

### Lado Cliente (pronto em `Data/`)
O mod `AETHERIUS - FORJA` (`Data/`) é **100% independente da posição na load order**:
- Empacote o conteúdo de `Data/` (`SKSE/`, `meshes/`, `textures/`) como um mod no MO2 / modpack oficial dos jogadores.
- Pode coexistir com `AETHERIUS - ALQUIMIA` (`Hearthbrew.dll`) sem nenhum conflito (menu, log, eventos e assets totalmente isolados).
- Confirme em `Data/SKSE/Plugins/AetheriusForja.ini` que `[Aetherius] Enabled = 1` está ativo.
- O plugin resolve dinamicamente qualquer arma/armadura do Skyrim ou de mods usando `TESDataHandler::LookupForm(outputLocalFormId, outputPlugin)` e lê a malha `.nif` diretamente do registro carregado no jogo.

### Lado Servidor (integração no `aetherius-server-main`)
- Instanciar `server/src/forge-minigame-service.cjs` (via `server/src/index.cjs`) ligado ao **catálogo oficial de receitas do Ferreiro** (`blacksmith.*`).
- **Importante sobre plugins `.esl` e load order:** veja a [Seção 5](#5-atenção-em-produção-plugins-esl-e-chaves-estáveis) abaixo.

---

## 2. Contrato de Eventos SKSE ↔ SkyMP Client

| Direção | Evento `ModCallbackEvent` | Formato / Payload |
| --- | --- | --- |
| Cliente SkyMP → DLL | `AetheriusForge.StartMinigame` | JSON com os dados da sessão (schema abaixo) |
| Cliente SkyMP → DLL | `AetheriusForge.CancelMinigame` | string simples com o motivo (ex.: `"station_closed"`, `"disconnected"`) |
| DLL → Cliente SkyMP | `AetheriusForge.MinigameResult` | JSON com resultado assinado pelo token da sessão (schema abaixo) |

### Payload de entrada (`AetheriusForge.StartMinigame`)

```json
{
  "sessionId": "89aeace7-2e40-4e24-b42f-5c5a5cf5216a",
  "token": "hmac-ou-token-unico-da-sessao",
  "recipeId": "blacksmith.steel.1-inf-grossmesser",
  "outputName": "Grossmesser",
  "outputPlugin": "1FS.esl",
  "outputLocalFormId": 2058,
  "rank": "adept",
  "rankTier": 3,
  "category": "weapons",
  "craftingProfile": "small",
  "materialFamily": "steel",
  "forgeAlreadyHeated": false,
  "seed": 123456,
  "inputs": [
    { "plugin": "Skyrim.esm", "localFormId": 372693, "name": "Lingote de Aço", "count": 1 },
    { "plugin": "Skyrim.esm", "localFormId": 524510, "name": "Tiras de Couro", "count": 1 }
  ]
}
```

#### Campos importantes para a detecção automática na DLL
- `outputPlugin` + `outputLocalFormId` *(decimal inteiro — ex.: `0x00080A` = `2058`)*:
  - **Prioridade 1** na DLL (`Forge.cpp`): faz `LookupForm(outputLocalFormId, outputPlugin)` para obter o tipo real (`TESObjectWEAP` / `TESObjectARMO` / Escudo), as keywords oficiais de material e o caminho do `.nif` real sem bainha.
- `rank` (`"novice"` | `"apprentice"` | `"adept"` | `"expert"` | `"master"`) e `rankTier` (`1..5`):
  - Escalam dificuldade térmica, inércia e número de golpes.
- `category`: `"weapons"`, `"armor"`, `"shield"` ou `"tools"`/`"kit"` (usado como fallback caso o `LookupForm` falhe).
- `materialFamily`: usado como fallback visual caso o registro não possua keyword de material (`iron`, `steel`, `silver`, `skyforge`, `elven`, `dwemer`, `orcish`, `nordic`, `draugr`, `chitin`, `forsworn`, `ebony`, `glass`, `stalhrim`, `amber`, `daedric`, `dragon`).
- `inputs[]`: usado para contar quantos lingotes reais aparecem no baú (1–5 lingotes).

### Payload de retorno (`AetheriusForge.MinigameResult`)

```json
{
  "sessionId": "89aeace7-2e40-4e24-b42f-5c5a5cf5216a",
  "token": "hmac-ou-token-unico-da-sessao",
  "recipeId": "blacksmith.steel.1-inf-grossmesser",
  "completed": true,
  "cancelled": false,
  "outcome": "Success",
  "success": true,
  "forgeHeated": true,
  "elapsedMs": 42180,
  "lines": [
    { "label": "Fornalha", "verdict": "Estabilizada", "score": 1.0 },
    { "label": "Bigorna", "verdict": "Moldagem limpa", "score": 0.94 }
  ]
}
```

- `outcome` é sempre binário: `"Success"`, `"Failed"` ou `"Cancelled"` (não existe grau `Master`).
- Em caso de falha/cancelamento, inclui `"reason"` opcional.

---

## 3. Pontos de Ligação no Cliente (`aetherius-client-main`)

### 3.1. `src/services/services/professionNativeService.ts` (ou `craftService.ts`)
Quando o jogador selecionar uma receita de ferraria na bancada de forja (com a flag de forja 3D ativa):
- Em vez de abrir a rota CEF intermediária, enviar a requisição ao servidor com o `recipeId` oficial do catálogo:
  ```ts
  this.sendUiRequest("forge3d.start", {
    recipeId,
    stationKey: this.lastStationKey
  });
  ```

### 3.2. `src/services/services/aetheriusUiService.ts`
Mesmo padrão já usado pelo Hearthbrew (`AetheriusAlchemy.*`):

1. **Ao receber do servidor `customPacketType === "aetheriusForgeStartMinigame"`:**
   - Marca `this.forge3dActive = true`, libera o foco da UI (`releaseFocus`), enfileira o JSON e envia no `update` via:
     ```ts
     player.sendModEvent("AetheriusForge.StartMinigame", payload, 0);
     ```
2. **Ao receber `ModCallbackEvent` `"AetheriusForge.MinigameResult"`:**
   - Marca `this.forge3dActive = false` e encaminha o JSON para a rota do servidor `forge3d.complete`.
3. **Em caso de desconexão, morte ou fechamento forçado:**
   - Envia `player.sendModEvent("AetheriusForge.CancelMinigame", reason, 0)`.

---

## 4. Pontos de Ligação no Servidor (`aetherius-server-main`)

No boot das profissões (`server/gamemode/professions/world.cjs` ou `server/ts/systems/aetheriusForgeUi.ts`), instancie `server/src/forge-minigame-service.cjs` conectando as 3 portas ao runtime oficial:

```js
const { createForgeMinigameService } = require('.../server/src/index.cjs');

const forge3d = createForgeMinigameService({
  professionPort: {
    getCareer: (ctx) => readCareer(ctx),
    authorizeActivity: (ctx, req) => professionsApi.authorizeActivity(ctx, req),
    settleActivity: (ctx, req) => professionsApi.settleActivity(ctx, req)
  },
  recipeCatalogPort: {
    getRecipe: (recipeId) => catalog.recipes.get(recipeId)
  },
  inventoryPort: {
    hasMaterials: (ctx, recipe) => checkRecipeMaterials(ctx, recipe),
    commitForgeCraft: (ctx, op) => commitBlacksmithCraftWithJournal(ctx, op)
  }
});
```

Rotas recomendadas:
- **`forge3d.start`** → chama `forge3d.startMinigame(ctx, payload)` e envia `customPacketType: "aetheriusForgeStartMinigame"` ao cliente.
- **`forge3d.complete`** → chama `forge3d.completeMinigame(ctx, payload)` e notifica o jogador.
- **Disconnect / saída da estação** → chama `forge3d.clearBenchHeat(characterId)`.

### Regras autoritativas garantidas por `forge-minigame-service.cjs`
- **Resultado binário:** apenas `Success`, `Failed` ou `Cancelled` (sem bônus de `Master`).
- **Anti-replay & Anti-cheat:** cada `sessionId` só conclui uma vez, valida `token` e exige tempo mínimo plausível no relógio do servidor (`6s` com fornalha fria, `4s` se `forgeAlreadyHeated === true`).
- **Commit atômico:** materiais só são consumidos no `commitForgeCraft` após validação de `Success` (`consumeMaterialsOnFail: false` por padrão em `server/config/forge-defaults.json`).

---

## 5. Atenção em Produção: Plugins `.esl` e Chaves Estáveis

Durante os testes locais (usando uma rota provisória `startFromNative` que recebia apenas o `resultObjectId` numérico bruto do menu vanilla), foi identificado um ponto importante para produção:

- **O problema de FormID numérico cru em `.esl`:** plugins light (`.esl`, faixa `0xFE000000–0xFEFFF000`, como `1FS.esl|00080A` da *Grossmesser*, `ccvsvsse003-necroarts.esl`, `ccBGSSSE037-Curios.esl`, etc.) mudam o prefixo `0xFExxx` sempre que a ordem dos `.esl` diverge entre cliente e servidor. Se o servidor fizer `lookupEspmRecordById(0xFE01080A)` com uma load order diferente da do cliente, pode resolver para outro registro não-arma (fazendo a Forja abrir em modo *Fundição de Kit*).
- **Como evitar definitivamente em produção:**
  1. **Usar sempre o catálogo oficial de receitas** (onde cada receita já define a chave estável `Plugin.esl|LocalFormID`, `requiredRank`, `materialFamily`, `uiCategory` e `inputs`) ao montar o payload de `AetheriusForge.StartMinigame`.
  2. **Manter o `loadOrder` do servidor sincronizado com o modpack oficial** (requisito padrão do SkyMP para inventário e crafting).

---

## 6. Checklist Rápido de Deploy Oficial

- [ ] Adicionar o conteúdo de `Data/` ao modpack oficial do cliente (`AETHERIUS - FORJA`) com `AetheriusForja.ini` (`Enabled = 1`).
- [ ] Garantir que `server/src/forge-minigame-service.cjs` esteja ligado ao **catálogo oficial do Ferreiro** (`novice` até `master`), passando `outputPlugin` + `outputLocalFormId` estáveis e `rank` real.
- [ ] Rodar os testes de regressão:
  - `node --test server/tests/forge-minigame.test.cjs` (`4/4`)
  - `forge-src\build_tests\run_tests.bat` (`11/11`)
- [ ] Validar in-game uma receita de cada fluxo:
  - **Lâmina com empunhadura real** (ex.: Adaga/Espada/Espada Grande de Aço, Prata, Élfica, Dwemer ou Stalhrim)
  - **Lâmina orgânica excluída** (ex.: Espada Falmer ou Renegado)
  - **Fundição de Armadura** (estante de moldes → fundição → bigorna 6 estágios → polir/rebitar/fivelas na bancada)
  - **Fundição de Escudo** e **Arma de haste** (Machado/Maça/Martelo)
