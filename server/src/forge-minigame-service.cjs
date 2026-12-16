'use strict';

const { randomUUID } = require('node:crypto');
const fs = require('node:fs');
const path = require('node:path');

function fail(code, message) {
  const err = new Error(message || code);
  err.code = code;
  throw err;
}

function loadDefaultForgeConfig() {
  const p = path.join(__dirname, '..', 'config', 'forge-defaults.json');
  return JSON.parse(fs.readFileSync(p, 'utf8'));
}

function normalizeRankId(raw) {
  const s = String(raw || '').trim().toLowerCase();
  if (s === 'specialist') return 'expert';
  if (['novice', 'apprentice', 'adept', 'expert', 'master'].includes(s)) return s;
  return 'none';
}

function rankTierOf(rank) {
  switch (normalizeRankId(rank)) {
    case 'novice': return 1;
    case 'apprentice': return 2;
    case 'adept': return 3;
    case 'expert': return 4;
    case 'master': return 5;
    default: return 0;
  }
}

function parseStableKeyParts(rawKey) {
  const s = String(rawKey || '').trim();
  const idx = s.indexOf('|');
  if (idx <= 0) return { plugin: '', localFormId: 0 };
  const plugin = s.slice(0, idx).trim();
  const hex = s.slice(idx + 1).trim();
  const localFormId = parseInt(hex, 16);
  return { plugin, localFormId: Number.isFinite(localFormId) ? localFormId : 0 };
}

/**
 * Serviço autoritativo do minigame 3D AETHERIUS - FORJA.
 * Regras:
 *  - Entrada direta após seleção de receita no Crafting Menu nativo (sem tela intermediária CEF).
 *  - Resultado estritamente binário: Success ou Failed (ou Cancelled), sem grau/bônus de Master.
 *  - Inventário só é debitado/creditado no commit final após validação da sessão.
 */
function createForgeMinigameService({
  config = loadDefaultForgeConfig(),
  professionPort,
  inventoryPort,
  recipeCatalogPort,
  now = Date.now
} = {}) {
  if (!config) fail('INVALID_CONFIG', 'Configuração da forja obrigatória.');
  if (!professionPort || !inventoryPort || !recipeCatalogPort) {
    fail('MISSING_PORTS', 'Portas professionPort, inventoryPort e recipeCatalogPort são obrigatórias.');
  }

  const sessions = new Map();
  const benchHeatByChar = new Map();

  function purgeExpired() {
    const t = now();
    for (const [sid, entry] of sessions.entries()) {
      if (entry.expiresAt <= t) sessions.delete(sid);
    }
  }

  function isBenchHeated(characterId, stationKey) {
    const st = benchHeatByChar.get(characterId);
    if (!st) return false;
    if (st.stationKey !== stationKey || st.expiresAt <= now()) {
      benchHeatByChar.delete(characterId);
      return false;
    }
    return Boolean(st.heated);
  }

  function markBenchHeated(characterId, stationKey, heated) {
    if (!heated) return;
    const ttl = Number(config.minigame?.sessionTtlMs ?? 600_000);
    benchHeatByChar.set(characterId, {
      stationKey,
      heated: true,
      expiresAt: now() + ttl
    });
  }

  function clearBenchHeat(characterId) {
    benchHeatByChar.delete(characterId);
  }

  async function startMinigame(ctx, payload) {
    purgeExpired();
    if (!config.enabled) {
      fail('FORGE_3D_DISABLED', 'Minigame 3D da forja desativado na configuração.');
    }

    const recipeId = String(payload?.recipeId || '').trim();
    const stationKey = String(payload?.stationKey || 'CraftingSmithingForge').trim();
    if (!recipeId) fail('INVALID_RECIPE', 'Receita de forja não informada.');

    const allowedStations = Array.isArray(config.allowedStations) ? config.allowedStations : [];
    if (allowedStations.length > 0 && !allowedStations.includes(stationKey)) {
      fail('WRONG_WORKSTATION', 'Estação incompatível com a forja de Ferreiro.');
    }

    const career = await professionPort.getCareer(ctx);
    if (!career || career.professionId !== config.professionId) {
      fail('WRONG_PROFESSION', 'Apenas Ferreiros podem utilizar a bancada de forja.');
    }
    const playerRank = normalizeRankId(career.rank);
    const playerTier = rankTierOf(playerRank);
    if (playerTier < 1) {
      fail('RANK_TOO_LOW', 'Grau de Ferreiro insuficiente.');
    }

    const recipe = await recipeCatalogPort.getRecipe(recipeId);
    if (!recipe || recipe.profession !== config.professionId || recipe.enabled === false) {
      fail('RECIPE_NOT_FOUND', 'Receita de Ferreiro não encontrada ou desativada.');
    }
    const reqRank = normalizeRankId(recipe.requiredRank || 'novice');
    if (playerTier < rankTierOf(reqRank)) {
      fail('RANK_TOO_LOW', 'Seu grau de Ferreiro ainda não libera esta receita.');
    }

    // Validação prévia de materiais (sem consumir ainda)
    const hasMaterials = await inventoryPort.hasMaterials(ctx, recipe);
    if (!hasMaterials) {
      fail('INSUFFICIENT_MATERIALS', 'Materiais insuficientes para forjar este item.');
    }

    // Cancela sessão pendente anterior do mesmo personagem, se existir
    for (const [oldSid, entry] of sessions.entries()) {
      if (entry.characterId === ctx.characterId) {
        sessions.delete(oldSid);
      }
    }

    // Forja sempre inicia fria em 20% exigindo carvao + fole (regra do projeto)
    const forgeAlreadyHeated = false;
    const sessionId = randomUUID();
    const token = randomUUID();
    const ttlMs = Number(config.minigame?.sessionTtlMs ?? 600_000);
    const outForm = parseStableKeyParts(recipe.outputKey || '');
    const seed = (Math.floor(now()) ^ sessionId.charCodeAt(0) ^ (sessionId.charCodeAt(4) << 8)) >>> 0;

    const inputsPayload = (recipe.inputs || []).map(inp => {
      const parts = parseStableKeyParts(inp.key || '');
      return {
        key: inp.key || '',
        plugin: parts.plugin,
        localFormId: parts.localFormId,
        name: inp.name || inp.key || 'Material',
        count: Math.max(1, Number(inp.count || 1))
      };
    });

    const minigamePayload = {
      sessionId,
      token,
      recipeId: recipe.id,
      outputName: recipe.outputName || recipe.name || recipe.id,
      outputPlugin: outForm.plugin,
      outputLocalFormId: outForm.localFormId,
      rank: playerRank,
      rankTier: playerTier,
      category: recipe.uiCategory || 'weapons',
      craftingProfile: recipe.craftingProfile === 'large' ? 'large' : 'small',
      materialFamily: recipe.materialFamily || 'iron',
      forgeAlreadyHeated,
      seed,
      inputs: inputsPayload
    };

    sessions.set(sessionId, {
      sessionId,
      token,
      characterId: ctx.characterId,
      actorSessionId: ctx.sessionId,
      stationKey,
      recipe,
      playerRank,
      forgeAlreadyHeated,
      startedAt: now(),
      expiresAt: now() + ttlMs
    });

    return {
      ok: true,
      minigameStarted: true,
      sessionId,
      minigame: minigamePayload,
      message: 'Bancada 3D de forja iniciada.'
    };
  }

  async function completeMinigame(ctx, payload) {
    purgeExpired();
    const sid = String(payload?.sessionId || '').trim();
    const session = sessions.get(sid);
    if (!session || session.characterId !== ctx.characterId) {
      fail('INVALID_MINIGAME_SESSION', 'Sessão de forja inválida, expirada ou já finalizada.');
    }
    if (payload?.token && payload.token !== session.token) {
      fail('INVALID_MINIGAME_TOKEN', 'Token de sessão de forja inválido.');
    }

    // Consome a sessão imediatamente (anti-replay)
    sessions.delete(sid);

    if (payload?.cancelled === true || payload?.outcome === 'Cancelled') {
      return {
        ok: true,
        cancelled: true,
        outcome: 'Cancelled',
        success: false,
        forgeHeated: isBenchHeated(ctx.characterId, session.stationKey),
        message: 'Forja cancelada. Nenhum material foi consumido.'
      };
    }

    if (payload?.forgeHeated === true) {
      markBenchHeated(ctx.characterId, session.stationKey, true);
    }

    // Resultado estritamente binário (sem Master)
    const reportedSuccess = payload?.completed === true && (payload?.success === true || payload?.outcome === 'Success');
    if (!reportedSuccess) {
      const consumeOnFail = Boolean(config.minigame?.consumeMaterialsOnFail);
      if (consumeOnFail && typeof inventoryPort.consumeFailedMaterials === 'function') {
        await inventoryPort.consumeFailedMaterials(ctx, {
          operationId: randomUUID(),
          recipe: session.recipe
        });
      }
      return {
        ok: true,
        cancelled: false,
        outcome: 'Failed',
        success: false,
        materialsConsumed: consumeOnFail,
        forgeHeated: isBenchHeated(ctx.characterId, session.stationKey),
        reason: String(payload?.reason || 'A peça falhou durante a forja.'),
        message: consumeOnFail
          ? 'A forja falhou e os materiais foram perdidos.'
          : 'A forja falhou. Nenhum material foi consumido; tente novamente.'
      };
    }

    // Checagem anti-cheat de tempo mínimo decorrido no relógio do servidor
    const serverElapsedMs = Math.max(0, now() - session.startedAt);
    const minElapsedMs = session.forgeAlreadyHeated
      ? Number(config.minigame?.minElapsedHeatedMs ?? 4000)
      : Number(config.minigame?.minElapsedColdMs ?? 6000);
    if (serverElapsedMs < minElapsedMs) {
      fail('MINIGAME_TOO_FAST', 'Conclusão rápida demais para ser válida no servidor.');
    }

    // Revalida materiais antes do commit atômico
    const stillHasMaterials = await inventoryPort.hasMaterials(ctx, session.recipe);
    if (!stillHasMaterials) {
      fail('INSUFFICIENT_MATERIALS', 'Os materiais não estão mais disponíveis no inventário.');
    }

    const operationId = randomUUID();
    const vigorCost = Number(config.vigorCostPerCraft ?? 1);
    const expectedXp = Number(config.xpByRank?.[session.playerRank] ?? 15);

    const reservation = await professionPort.authorizeActivity(ctx, {
      operationId,
      professionId: config.professionId,
      sourceSystem: 'aetherius-forja-3d',
      requiredRank: session.recipe.requiredRank || 'novice',
      vigorCost,
      expectedXp
    });
    if (!reservation || reservation.allowed !== true) {
      fail(reservation?.reason || 'PROFESSION_DENIED', 'Autorização profissional recusada pelo servidor.');
    }

    let commitResult;
    try {
      commitResult = await inventoryPort.commitForgeCraft(ctx, {
        operationId,
        recipe: session.recipe,
        playerRank: session.playerRank,
        // Sem regra de Master: qualidade padrão da receita
        outcome: 'Success',
        masterBonus: false
      });
      await professionPort.settleActivity(ctx, {
        operationId,
        terminal: 'committed',
        resultRef: commitResult?.resultRef || `forge3d:${operationId}`
      });
    } catch (err) {
      await professionPort.settleActivity(ctx, {
        operationId,
        terminal: 'cancelled',
        resultRef: null
      }).catch(() => {});
      throw err;
    }

    markBenchHeated(ctx.characterId, session.stationKey, true);

    return {
      ok: true,
      cancelled: false,
      outcome: 'Success',
      success: true,
      forgeHeated: true,
      crafted: {
        operationId,
        recipeId: session.recipe.id,
        outputKey: session.recipe.outputKey,
        outputName: session.recipe.outputName || session.recipe.name,
        outputCount: Number(commitResult?.outputCount || session.recipe.outputCount || 1),
        preservedIngredient: commitResult?.preservedIngredient || null
      },
      message: `Forja concluída: ${session.recipe.outputName || session.recipe.name}.`
    };
  }

  return {
    startMinigame,
    completeMinigame,
    isBenchHeated,
    clearBenchHeat
  };
}

module.exports = {
  createForgeMinigameService,
  loadDefaultForgeConfig,
  normalizeRankId,
  rankTierOf
};
