'use strict';

const test = require('node:test');
const assert = require('node:assert/strict');
const { createForgeMinigameService, loadDefaultForgeConfig } = require('../src/index.cjs');

function makeFixture({ rank = 'novice', ironCount = 10, consumeMaterialsOnFail = false, nowFn = null } = {}) {
  const config = loadDefaultForgeConfig();
  config.minigame.consumeMaterialsOnFail = consumeMaterialsOnFail;

  const commits = [];
  const settlements = [];
  const failedConsumptions = [];
  let iron = ironCount;

  const recipes = new Map([
    ['blacksmith.iron.sword', {
      id: 'blacksmith.iron.sword',
      profession: 'blacksmith',
      enabled: true,
      requiredRank: 'novice',
      outputKey: 'Skyrim.esm|012EB7',
      outputName: 'Espada de Ferro',
      outputCount: 1,
      uiCategory: 'weapons',
      craftingProfile: 'small',
      materialFamily: 'iron',
      inputs: [
        { key: 'Skyrim.esm|05ACE4', name: 'Lingote de Ferro', count: 2 }
      ]
    }],
    ['blacksmith.steel.plate', {
      id: 'blacksmith.steel.plate',
      profession: 'blacksmith',
      enabled: true,
      requiredRank: 'expert',
      outputKey: 'Skyrim.esm|01395C',
      outputName: 'Armadura de Placas de Aço',
      outputCount: 1,
      uiCategory: 'armor',
      craftingProfile: 'large',
      materialFamily: 'steel',
      inputs: [
        { key: 'Skyrim.esm|05ACE5', name: 'Lingote de Aço', count: 5 }
      ]
    }]
  ]);

  const service = createForgeMinigameService({
    config,
    now: nowFn || (() => 100_000),
    professionPort: {
      async getCareer() {
        return { professionId: 'blacksmith', rank, revision: 1 };
      },
      async authorizeActivity(_ctx, req) {
        return { allowed: true, operationId: req.operationId };
      },
      async settleActivity(_ctx, req) {
        settlements.push(req);
      }
    },
    recipeCatalogPort: {
      async getRecipe(id) {
        return recipes.get(id) || null;
      }
    },
    inventoryPort: {
      async hasMaterials(_ctx, recipe) {
        const req = recipe.inputs[0]?.count || 0;
        return iron >= req;
      },
      async commitForgeCraft(_ctx, op) {
        commits.push(op);
        iron -= op.recipe.inputs[0].count;
        return { resultRef: `forge3d:${op.operationId}`, outputCount: 1 };
      },
      async consumeFailedMaterials(_ctx, op) {
        failedConsumptions.push(op);
        iron -= op.recipe.inputs[0].count;
      }
    }
  });

  const ctx = { sessionId: 'sess-1', characterId: 'char-ferreiro' };
  return { service, ctx, commits, settlements, failedConsumptions, getIron: () => iron };
}

test('Fluxo completo Success: entrega item, marca fornalha aquecida, sem bonus Master e bloqueia replay', async () => {
  let clock = 50_000;
  const { service, ctx, commits, settlements, getIron } = makeFixture({ nowFn: () => clock });

  const start1 = await service.startMinigame(ctx, {
    recipeId: 'blacksmith.iron.sword',
    stationKey: 'CraftingSmithingForge'
  });
  assert.equal(start1.minigameStarted, true);
  assert.equal(start1.minigame.forgeAlreadyHeated, false);
  assert.equal(start1.minigame.outputPlugin, 'Skyrim.esm');
  assert.equal(start1.minigame.outputLocalFormId, 0x012EB7);

  clock += 12_000;
  const done1 = await service.completeMinigame(ctx, {
    sessionId: start1.sessionId,
    token: start1.minigame.token,
    completed: true,
    cancelled: false,
    outcome: 'Success',
    success: true,
    forgeHeated: true
  });
  assert.equal(done1.ok, true);
  assert.equal(done1.outcome, 'Success');
  assert.equal(done1.success, true);
  assert.equal(done1.forgeHeated, true);
  assert.equal(commits.length, 1);
  assert.equal(commits[0].masterBonus, false);
  assert.equal(settlements.length, 1);
  assert.equal(settlements[0].terminal, 'committed');
  assert.equal(getIron(), 8);

  // Replay bloqueado
  await assert.rejects(
    () => service.completeMinigame(ctx, {
      sessionId: start1.sessionId,
      token: start1.minigame.token,
      completed: true,
      outcome: 'Success',
      success: true
    }),
    err => err.code === 'INVALID_MINIGAME_SESSION'
  );

  // Segunda receita sempre inicia fria em 20% (forgeAlreadyHeated = false, exige carvao + fole)
  const start2 = await service.startMinigame(ctx, {
    recipeId: 'blacksmith.iron.sword',
    stationKey: 'CraftingSmithingForge'
  });
  assert.equal(start2.minigame.forgeAlreadyHeated, false);
});

test('Failed (padrao): nao entrega item e nao consome materiais', async () => {
  let clock = 50_000;
  const { service, ctx, commits, getIron } = makeFixture({ consumeMaterialsOnFail: false, nowFn: () => clock });

  const started = await service.startMinigame(ctx, { recipeId: 'blacksmith.iron.sword' });
  clock += 10_000;
  const res = await service.completeMinigame(ctx, {
    sessionId: started.sessionId,
    token: started.minigame.token,
    completed: true,
    cancelled: false,
    outcome: 'Failed',
    success: false,
    forgeHeated: true,
    reason: 'Metal queimado nas brasas'
  });
  assert.equal(res.ok, true);
  assert.equal(res.outcome, 'Failed');
  assert.equal(res.success, false);
  assert.equal(res.materialsConsumed, false);
  assert.equal(res.forgeHeated, true);
  assert.equal(commits.length, 0);
  assert.equal(getIron(), 10);
});

test('Cancelled: nao consome materiais nem entrega item', async () => {
  let clock = 50_000;
  const { service, ctx, commits, getIron } = makeFixture({ nowFn: () => clock });

  const started = await service.startMinigame(ctx, { recipeId: 'blacksmith.iron.sword' });
  clock += 2_000;
  const res = await service.completeMinigame(ctx, {
    sessionId: started.sessionId,
    token: started.minigame.token,
    completed: false,
    cancelled: true,
    outcome: 'Cancelled'
  });
  assert.equal(res.ok, true);
  assert.equal(res.cancelled, true);
  assert.equal(res.outcome, 'Cancelled');
  assert.equal(commits.length, 0);
  assert.equal(getIron(), 10);
});

test('Anti-cheat: rejeita conclusao rapida demais e grau insuficiente', async () => {
  let clock = 50_000;
  const { service, ctx } = makeFixture({ rank: 'novice', nowFn: () => clock });

  await assert.rejects(
    () => service.startMinigame(ctx, { recipeId: 'blacksmith.steel.plate' }),
    err => err.code === 'RANK_TOO_LOW'
  );

  const started = await service.startMinigame(ctx, { recipeId: 'blacksmith.iron.sword' });
  clock += 1_000; // muito abaixo de minElapsedColdMs (6000)
  await assert.rejects(
    () => service.completeMinigame(ctx, {
      sessionId: started.sessionId,
      token: started.minigame.token,
      completed: true,
      outcome: 'Success',
      success: true
    }),
    err => err.code === 'MINIGAME_TOO_FAST'
  );
});
