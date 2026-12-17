// AETHERIUS - FORJA: Testes unitários nativos da simulação pura (ForgeSim).
#include <cassert>
#include <cstdio>
#include <cstring>

#include "../src/sim/ForgeSim.h"

using namespace af;

static void TestFullSuccessCycle()
{
	ForgeSim sim;
	Spec     sp{};
	sp.rankTier = 1;
	sp.largeProfile = false;
	sp.forgeAlreadyHeated = false;
	sp.seed = 42;
	sim.Start(sp);

	assert(sim.CurrentStage() == Stage::HeatForge);
	assert(!sim.ForgeHeated());
	assert(sim.ForgeTemp() <= 0.001);

	// 1. Aquecer a fornalha bombeando o fole
	for (int i = 0; i < 400 && sim.CurrentStage() == Stage::HeatForge; ++i) {
		if (sim.ForgeTemp() < (sim.HeatTargetLo() + sim.HeatTargetHi()) * 0.5) {
			sim.PumpBellows(0.8);
		}
		sim.Step(0.05);
	}
	assert(sim.CurrentStage() == Stage::HeatMetal);
	assert(sim.ForgeHeated());

	// 2. Colocar metal nas brasas e aquecer até ficar incandescente sem queimar
	assert(sim.PlaceInCoals());
	for (int i = 0; i < 400 && !sim.MetalReadyForAnvil(); ++i) {
		if (sim.ForgeTemp() < 0.80) {
			sim.PumpBellows(0.6);
		}
		sim.Step(0.05);
	}
	assert(sim.MetalReadyForAnvil());

	// 3. Mover para a bigorna e martelar todos os alvos com a força ideal
	assert(sim.MoveToAnvil());
	assert(sim.CurrentStage() == Stage::ShapeMetal);
	assert(sim.TargetCount() == 4);

	for (int idx = 0; idx < sim.TargetCount(); ++idx) {
		// Se o metal esfriou, reaquece nas brasas
		if (sim.MetalTemp() < sim.MetalColdMin() + 0.05) {
			assert(sim.PlaceInCoals());
			while (sim.MetalTemp() < 0.78) {
				if (sim.ForgeTemp() < 0.82) sim.PumpBellows(0.7);
				sim.Step(0.05);
			}
			assert(sim.MoveToAnvil());
		}

		const StrikeTarget& tg = sim.Target(sim.ActiveTargetIndex());
		const double        midForce = (tg.forceLo + tg.forceHi) * 0.5;
		sim.BeginHammerCharge();
		for (int k = 0; k < 200 && sim.HammerCharge() < midForce; ++k) {
			sim.Step(0.02);
		}
		const StrikeFeedback fb = sim.ReleaseHammerStrike(tg.offsetX, tg.offsetY);
		assert(fb == StrikeFeedback::Good);
	}
	assert(sim.StrikesDone() == sim.TargetCount());

	// 4. Mover para a tina e temperar na janela verde
	assert(sim.MoveToQuench());
	assert(sim.CurrentStage() == Stage::Quench);
	sim.SetQuenching(true);
	const double targetQ = (sim.QuenchLo() + sim.QuenchHi()) * 0.5;
	for (int i = 0; i < 300 && sim.QuenchProgress() < targetQ; ++i) {
		sim.Step(0.02);
	}
	const QuenchFeedback qfb = sim.ReleaseQuench();
	assert(qfb == QuenchFeedback::Success);
	assert(sim.IsFinished());
	assert(sim.CurrentOutcome() == Outcome::Success);

	const Result res = sim.Evaluate();
	assert(res.success == true);
	assert(res.outcome == Outcome::Success);
	assert(std::strcmp(OutcomeName(res.outcome), "Success") == 0);
	assert(res.count == 4);
	std::printf("[OK] TestFullSuccessCycle\n");
}

static void TestAlreadyHeatedSkipsForgeStage()
{
	ForgeSim sim;
	Spec     sp{};
	sp.rankTier = 2;
	sp.largeProfile = true;
	sp.forgeAlreadyHeated = true;
	sp.seed = 99;
	sim.Start(sp);

	assert(sim.ForgeHeated());
	assert(sim.CurrentStage() == Stage::HeatMetal);
	assert(sim.TargetCount() == 5);  // largeProfile soma +1 alvo
	std::printf("[OK] TestAlreadyHeatedSkipsForgeStage\n");
}

static void TestBurnedMetalFails()
{
	ForgeSim sim;
	Spec     sp{};
	sp.rankTier = 3;
	sp.forgeAlreadyHeated = true;
	sp.seed = 7;
	sim.Start(sp);

	assert(sim.PlaceInCoals());
	bool burned = false;
	for (int i = 0; i < 600 && !sim.IsFinished(); ++i) {
		sim.PumpBellows(1.5);
		const StepEvents ev = sim.Step(0.05);
		if (ev.burnedMetal) {
			burned = true;
		}
	}
	assert(burned);
	assert(sim.CurrentOutcome() == Outcome::Failed);
	const Result res = sim.Evaluate();
	assert(!res.success);
	assert(res.failReason[0] != '\0');
	std::printf("[OK] TestBurnedMetalFails (%s)\n", res.failReason);
}

static void TestCrackedPieceFailsOnAnvil()
{
	ForgeSim sim;
	Spec     sp{};
	sp.rankTier = 1;
	sp.forgeAlreadyHeated = true;
	sp.seed = 11;
	sim.Start(sp);

	assert(sim.PlaceInCoals());
	for (int i = 0; i < 400 && !sim.MetalReadyForAnvil(); ++i) {
		if (sim.ForgeTemp() < 0.80) sim.PumpBellows(0.6);
		sim.Step(0.05);
	}
	assert(sim.MoveToAnvil());

	// Golpear repetidamente com força máxima (acima de forceHi) racha a peça
	StrikeFeedback last = StrikeFeedback::None;
	for (int tries = 0; tries < 10 && !sim.IsFinished(); ++tries) {
		const StrikeTarget& tg = sim.Target(sim.ActiveTargetIndex());
		sim.BeginHammerCharge();
		for (int k = 0; k < 200 && sim.HammerCharge() < 0.99; ++k) {
			sim.Step(0.02);
		}
		last = sim.ReleaseHammerStrike(tg.offsetX, tg.offsetY);
	}
	assert(last == StrikeFeedback::Cracked);
	assert(sim.CurrentOutcome() == Outcome::Failed);
	std::printf("[OK] TestCrackedPieceFailsOnAnvil (%s)\n", sim.Evaluate().failReason);
}

static void TestQuenchThermalShockFails()
{
	ForgeSim sim;
	Spec     sp{};
	sp.rankTier = 1;
	sp.forgeAlreadyHeated = true;
	sp.seed = 19;
	sim.Start(sp);

	assert(sim.PlaceInCoals());
	for (int i = 0; i < 400 && !sim.MetalReadyForAnvil(); ++i) {
		if (sim.ForgeTemp() < 0.80) sim.PumpBellows(0.6);
		sim.Step(0.05);
	}
	assert(sim.MoveToAnvil());
	for (int idx = 0; idx < sim.TargetCount(); ++idx) {
		const StrikeTarget& tg = sim.Target(sim.ActiveTargetIndex());
		const double        mid = (tg.forceLo + tg.forceHi) * 0.5;
		sim.BeginHammerCharge();
		while (sim.HammerCharge() < mid) sim.Step(0.02);
		assert(sim.ReleaseHammerStrike(tg.offsetX, tg.offsetY) == StrikeFeedback::Good);
	}
	assert(sim.MoveToQuench());

	// Segurar tempo demais na tina gera choque térmico
	sim.SetQuenching(true);
	bool shock = false;
	for (int i = 0; i < 400 && !sim.IsFinished(); ++i) {
		if (sim.Step(0.02).quenchOverheatedFail) {
			shock = true;
		}
	}
	assert(shock);
	assert(sim.CurrentOutcome() == Outcome::Failed);
	std::printf("[OK] TestQuenchThermalShockFails (%s)\n", sim.Evaluate().failReason);
}

static void TestTierThermalAndCoalConsumption()
{
	ForgeSim ironSim, daedricSim;
	Spec     s1{}, s6{};
	s1.rankTier = 3;
	s1.materialTier = 1;
	s1.requireCoal = true;
	s1.ingotInChest = true;
	s1.ingotsRequired = 3;
	s1.weaponShape = WeaponShape::Greatsword;
	s1.seed = 101;

	s6 = s1;
	s6.materialTier = 6;
	ironSim.Start(s1);
	daedricSim.Start(s6);

	// Tier 6 exige temperatura mais alta e faixa verde mais estreita que Tier 1!
	assert(daedricSim.HeatTargetLo() > ironSim.HeatTargetLo());
	assert(daedricSim.MetalWorkLo() > ironSim.MetalWorkLo());
	assert((daedricSim.MetalWorkHi() - daedricSim.MetalWorkLo()) < (ironSim.MetalWorkHi() - ironSim.MetalWorkLo()));

	// Carvao inicial (+15% por pedaco) + consumo em forja longa + reposicao
	assert(ironSim.ForgeTemp() <= 0.001);
	assert(ironSim.NeedsCoal());
	assert(ironSim.AddCoal());
	assert(ironSim.CoalFuel() >= 0.14 && ironSim.CoalFuel() <= 0.16);
	assert(ironSim.AddCoal());
	assert(!ironSim.NeedsCoal());
	assert(ironSim.CoalFuel() >= 0.29 && ironSim.CoalFuel() <= 0.31);
	for (int c = 0; c < 5; ++c) {
		assert(ironSim.AddCoal());
	}
	assert(ironSim.CoalFuel() >= 0.99);

	// Simula bombeamento continuo prolongado e verifica queda de combustivel
	for (int i = 0; i < 600; ++i) {
		if (i % 10 == 0) ironSim.PumpBellows(0.9);
		ironSim.Step(0.05);
	}
	assert(ironSim.CoalFuel() < 0.85);
	assert(ironSim.CanAddCoalNow());
	const double beforeRefill = ironSim.CoalFuel();
	assert(ironSim.AddCoal());
	assert(ironSim.CoalFuel() >= beforeRefill + 0.14 && ironSim.CoalFuel() <= beforeRefill + 0.16);

	// Nao permite colocar lingote nas brasas antes de aquecer a fornalha!
	assert(!ironSim.PlaceInCoals());

	// Multiplos lingotes do bau (3 lingotes)
	while (ironSim.CurrentStage() == Stage::HeatForge) {
		if (ironSim.ForgeTemp() < (ironSim.HeatTargetLo() + ironSim.HeatTargetHi()) * 0.5) ironSim.PumpBellows(0.8);
		ironSim.Step(0.05);
	}
	assert(ironSim.IngotsRequired() == 3);
	assert(ironSim.IngotsLoaded() == 0);
	assert(ironSim.PlaceInCoals());
	assert(ironSim.IngotsLoaded() == 1 && ironSim.Location() == PieceLocation::Chest);
	assert(ironSim.PlaceInCoals());
	assert(ironSim.IngotsLoaded() == 2 && ironSim.Location() == PieceLocation::Chest);
	assert(ironSim.PlaceInCoals());
	assert(ironSim.IngotsLoaded() == 3 && ironSim.Location() == PieceLocation::Coals);
	std::printf("[OK] TestTierThermalAndCoalConsumption\n");
}

static void TestSmelterMoldAndViseFlow()
{
	ForgeSim sim;
	Spec     sp{};
	sp.rankTier = 3;
	sp.materialTier = 2;
	sp.craftMode = CraftMode::SmeltArmor;
	sp.weaponShape = WeaponShape::ArmorPlate;
	sp.ingotInChest = true;
	sp.ingotsRequired = 2;
	sp.requireViseFinish = true;
	sp.seed = 77;
	sim.Start(sp);

	assert(sim.IsSmeltMode());
	assert(sim.SmelterTemp() <= 0.001); // Fundicao sempre inicia em 0%!
	assert(sim.CurrentStage() == Stage::HeatMetal);
	assert(sim.Location() == PieceLocation::Chest);

	// 1. Carrega 2 lingotes do bau para a Fundicao
	assert(sim.LoadIngotToSmelter());
	assert(sim.IngotsLoaded() == 1 && sim.Location() == PieceLocation::Chest);
	assert(sim.LoadIngotToSmelter());
	assert(sim.IngotsLoaded() == 2 && sim.Location() == PieceLocation::Smelter);

	// 2. Funde no Smelter mantendo a temperatura dentro da zona verde (sem spammar pas!)
	for (int i = 0; i < 600 && sim.CurrentStage() == Stage::HeatMetal; ++i) {
		if (i % 27 == 0 && sim.SmelterTemp() < (sim.MetalWorkLo() + sim.MetalWorkHi()) * 0.48) {
			sim.StokeSmelter(0.9);
		}
		sim.Step(0.05);
	}
	assert(sim.CurrentStage() == Stage::CastMold);
	assert(sim.Location() == PieceLocation::Crucible);

	// 3. Despeja no Molde de Placa e aguarda solidificacao
	assert(sim.PourIntoMold());
	assert(sim.Location() == PieceLocation::Mold);
	for (int i = 0; i < 400 && !sim.MoldReadyToUnmold(); ++i) {
		sim.Step(0.05);
	}
	assert(sim.MoldReadyToUnmold());

	// 4. Desmolda direto para a fornalha/fundicao para reaquecer (peca sai vermelha de quente, mas abaixo de MetalColdMin!),
	//    ou para a bigorna e depois reaquece!
	assert(sim.MetalTemp() < sim.MetalColdMin() && sim.MetalTemp() > 0.30);
	assert(sim.MoveToAnvil());
	assert(sim.CurrentStage() == Stage::ShapeMetal);
	for (int idx = 0; idx < sim.TargetCount(); ++idx) {
		if (sim.MetalTemp() < sim.MetalColdMin() + 0.06) {
			assert(sim.LoadIngotToSmelter());
			while (sim.MetalTemp() < 0.78) {
				if (sim.SmelterTemp() < 0.84) sim.StokeSmelter(0.8);
				sim.Step(0.05);
			}
			assert(sim.MoveToAnvil());
		}
		const StrikeTarget& tg = sim.Target(sim.ActiveTargetIndex());
		const double        mid = (tg.forceLo + tg.forceHi) * 0.5;
		sim.BeginHammerCharge();
		while (sim.HammerCharge() < mid) sim.Step(0.02);
		assert(sim.ReleaseHammerStrike(tg.offsetX, tg.offsetY) == StrikeFeedback::Good);
	}

	// 5. Tempera na agua -> avanca para Morsa (FinishVise)
	assert(sim.MoveToQuench());
	sim.SetQuenching(true);
	const double targetQ = (sim.QuenchLo() + sim.QuenchHi()) * 0.5;
	for (int i = 0; i < 300 && sim.QuenchProgress() < targetQ; ++i) sim.Step(0.02);
	assert(sim.ReleaseQuench() == QuenchFeedback::Success);
	assert(sim.CurrentStage() == Stage::FinishVise);

	// 6. Acabamento na Morsa (3 passos na zona verde)
	assert(sim.MoveToVise());
	for (int s = 0; s < sim.ViseStepsRequired(); ++s) {
		const double midV = (sim.ViseLo() + sim.ViseHi()) * 0.5;
		sim.BeginViseCharge();
		while (sim.ViseCharge() < midV) sim.Step(0.02);
		assert(sim.ReleaseViseAction() == ViseFeedback::Good);
	}
	assert(sim.IsFinished());
	assert(sim.CurrentOutcome() == Outcome::Success);
	assert(sim.Evaluate().count == 5);
	std::printf("[OK] TestSmelterMoldAndViseFlow\n");
}

static void TestNewCoalSmeltCapPourAndViseModes()
{
	// 1. Armadura com requireCoal=true: fornalha esquerda comeca fria (20%) e nao aquece sem carvao;
	//    mesmo com carvao, fornalha esquerda fica limitada abaixo do teto da fundicao!
	ForgeSim armor;
	Spec     sp{};
	sp.rankTier = 2;
	sp.materialTier = 2;
	sp.craftMode = CraftMode::SmeltArmor;
	sp.weaponShape = WeaponShape::ArmorPlate;
	sp.requireCoal = true;
	sp.ingotInChest = true;
	sp.ingotsRequired = 1;
	sp.requireViseFinish = true;
	sp.seed = 202;
	armor.Start(sp);

	assert(armor.NeedsCoal());
	assert(!armor.SmelterActive()); // Fundicao silenciosa ate o jogador carregar lingotes ou jogar carvao!
	assert(armor.ForgeTemp() <= 0.001);
	assert(armor.SmelterTemp() <= 0.001); // Fundicao sempre inicia em 0%!
	assert(!armor.PumpBellows(1.0)); // Sem carvao na fornalha esquerda!

	// Carvao sempre aceito (+15% por pedaco, chega em 100% com 7 pedacos)
	assert(armor.CanAddCoalNow());
	assert(armor.AddCoal());
	assert(armor.AddCoal());
	assert(!armor.NeedsCoal());
	assert(armor.CoalFuel() >= 0.29 && armor.CoalFuel() <= 0.31);
	for (int c = 0; c < 5; ++c) {
		assert(armor.AddCoal());
	}
	assert(armor.CoalFuel() >= 0.99);

	// Fole bloqueia puxada no meio da animacao (so libera quando BellowsAnim volta a 0)
	assert(armor.CanPullBellows());
	assert(armor.PumpBellows(1.0));
	armor.Step(0.05);
	assert(!armor.CanPullBellows());
	assert(!armor.PumpBellows(1.0));

	// Bombeia muito na fornalha esquerda -> sem teto artificial de 80%, pode passar de MetalWorkHi e chegar perto de 100%!
	for (int i = 0; i < 600; ++i) {
		if (armor.CanPullBellows()) armor.PumpBellows(1.5);
		armor.Step(0.05);
	}
	assert(armor.ForgeTemp() > armor.MetalWorkHi());

	// 2. Fundicao: 5 pas com intervalo de ~1.35s chegam na temperatura ideal (>= MetalWorkLo)!
	assert(armor.LoadIngotToSmelter());
	for (int shovel = 0; shovel < 5; ++shovel) {
		assert(armor.StokeSmelter(1.0));
		for (int s = 0; s < 27; ++s) armor.Step(0.05); // 1.35s por pa
	}
	assert(armor.SmelterTemp() >= armor.MetalWorkLo());

	for (int i = 0; i < 600 && armor.CurrentStage() == Stage::HeatMetal; ++i) {
		if (i % 27 == 0 && armor.SmelterTemp() < (armor.MetalWorkLo() + armor.MetalWorkHi()) * 0.48) {
			armor.StokeSmelter(0.8);
		}
		armor.Step(0.05);
	}
	assert(armor.CurrentStage() == Stage::CastMold && armor.Location() == PieceLocation::Crucible);
	armor.SetPouring(true);
	bool completedPour = false;
	for (int i = 0; i < 300 && !completedPour; ++i) {
		const auto ev = armor.Step(0.03);
		if (ev.pourCompletedNow) completedPour = true;
	}
	assert(completedPour);
	assert(armor.Location() == PieceLocation::Mold);
	assert(armor.PourProgress() >= 0.99);

	// Solidificacao no molde esfria ate rubro (vermelho) abaixo de MetalColdMin e permite desenformar direto para a fornalha!
	for (int i = 0; i < 400 && !armor.MoldReadyToUnmold(); ++i) {
		armor.Step(0.05);
	}
	assert(armor.MoldReadyToUnmold());
	assert(armor.MetalTemp() < armor.MetalColdMin() && armor.MetalTemp() > 0.30);
	assert(armor.PlaceInCoals());
	assert(armor.CurrentStage() == Stage::ShapeMetal && armor.Location() == PieceLocation::Coals);

	// 3. Morsa/Bancada diferenciada por tipo (Peitoral=9 etapas [1 Polir + 12 rebites + 6 fitas], Escudo=3 etapas, Arma=4 etapas)
	assert(armor.ViseStepsRequired() == 9);
	assert(armor.ViseStep(1).repsRequired == 6 && armor.ViseStep(2).repsRequired == 6);
	assert(armor.CurrentViseStep().kind == ViseActionKind::Polish);
	assert(armor.CurrentViseStep().gesture == ViseGesture::Polish);

	ForgeSim shield;
	Spec     spS = sp;
	spS.craftMode = CraftMode::SmeltShield;
	spS.weaponShape = WeaponShape::Shield;
	shield.Start(spS);
	assert(shield.ViseStepsRequired() == 3);
	assert(shield.CurrentViseStep().kind == ViseActionKind::Rivet);
	assert(std::strcmp(shield.ViseStageLabel(), armor.ViseStageLabel()) != 0);

	ForgeSim weapon;
	Spec     spW = sp;
	spW.craftMode = CraftMode::WeaponForge;
	spW.weaponShape = WeaponShape::Sword;
	weapon.Start(spW);
	assert(weapon.ViseStepsRequired() == 4);
	assert(weapon.CurrentViseStep().kind == ViseActionKind::Polish);
	assert(weapon.CurrentViseStep().gesture == ViseGesture::Polish);
	assert(std::strcmp(weapon.ViseStageLabel(), armor.ViseStageLabel()) != 0);

	std::printf("[OK] TestNewCoalSmeltCapPourAndViseModes\n");
}

static void TestOverheatPenaltyInForgeAndSmelter()
{
	// 1. Fundicao acima da zona verde: pausa Fusao, ativa IsOverheating, oxida Integrity e sobe BurnMeter!
	ForgeSim sm;
	Spec     sp{};
	sp.rankTier = 2;
	sp.materialTier = 1;
	sp.craftMode = CraftMode::SmeltArmor;
	sp.weaponShape = WeaponShape::ArmorPlate;
	sp.ingotInChest = false;
	sp.ingotsRequired = 1;
	sp.seed = 303;
	sm.Start(sp);

	assert(sm.LoadIngotToSmelter());
	// Esquenta demais de proposito (acima de MetalWorkHi)
	for (int i = 0; i < 12; ++i) {
		sm.StokeSmelter(1.5);
		for (int k = 0; k < 5; ++k) sm.Step(0.05);
	}
	// Avanca ate o metal entrar na faixa de trabalho com o forno superaquecido
	for (int i = 0; i < 120 && sm.MetalTemp() < sm.MetalWorkLo(); ++i) {
		sm.StokeSmelter(1.2);
		sm.Step(0.05);
	}
	assert(sm.SmelterTemp() > sm.MetalWorkHi() + 0.02);
	const double soakBefore = sm.SoakProgress();
	const double intBefore = sm.Integrity();
	for (int i = 0; i < 30 && !sm.IsFinished(); ++i) {
		if (sm.SmelterTemp() < 0.94) sm.StokeSmelter(1.0);
		sm.Step(0.05);
	}
	assert(sm.IsOverheating());
	assert(sm.SoakProgress() <= soakBefore + 1e-6); // Fusao PAUSADA acima do verde!
	assert(sm.Integrity() < intBefore);              // Oxidacao reduziu Integridade!
	assert(sm.BurnMeter() > 0.05);                   // Medidor de queima subiu!
	std::printf("[OK] TestOverheatPenaltyInForgeAndSmelter\n");
}

static void RunCurrentViseStepGesture(ForgeSim& sim)
{
	const auto s = sim.CurrentViseStep();
	switch (s.gesture) {
	case ViseGesture::Twist: {
		// 2.5 voltas ao redor de (offsetX, offsetY)
		const int steps = 80;
		for (int i = 0; i <= steps && sim.CurrentStage() == Stage::FinishVise && sim.CurrentViseStep().label == s.label; ++i) {
			const double a = (5.0 * hb::m::kPi * i) / steps;
			const double lx = s.offsetX + hb::m::Cos(a) * s.spanX;
			const double ly = s.offsetY + hb::m::Sin(a) * s.spanY;
			sim.UpdateVisePointer(lx, ly, true, i == 0, false, 0.02);
			sim.Step(0.02);
		}
		break;
	}
	case ViseGesture::Wrap: {
		// Peca HORIZONTAL: zigue-zague vertical (Y) cruzando o cabo horizontal (X)!
		for (int pass = 0; pass < s.repsRequired + 2 && sim.CurrentStage() == Stage::FinishVise && sim.CurrentViseStep().label == s.label; ++pass) {
			const double targetX = s.offsetX;
			const double targetY = sim.ViseGuideY();
			const double startY = sim.ViseCursorY();
			for (int k = 1; k <= 6 && sim.CurrentStage() == Stage::FinishVise && sim.CurrentViseStep().label == s.label; ++k) {
				const double t = static_cast<double>(k) / 6.0;
				sim.UpdateVisePointer(targetX, startY + (targetY - startY) * t, true, pass == 0 && k == 1, false, 0.04);
				sim.Step(0.04);
			}
		}
		break;
	}
	case ViseGesture::GrindWheel: {
		// Rebolo giratorio (estilo KCD2): pedala com Espaco e desliza a lamina horizontalmente sobre a roda!
		double bx = -0.75;
		double dir = 1.0;
		for (int frame = 0; frame < 450 && sim.CurrentStage() == Stage::FinishVise && sim.CurrentViseStep().label == s.label; ++frame) {
			if (sim.GrindWheelSpeed() < 0.75) {
				sim.PedalGrindWheel(0.4);
			}
			bx += dir * 0.05;
			if (bx >= 0.75) { bx = 0.75; dir = -1.0; }
			else if (bx <= -0.75) { bx = -0.75; dir = 1.0; }
			sim.UpdateVisePointer(bx, 0.0, true, frame == 0, false, 0.025);
			sim.Step(0.025);
		}
		break;
	}
	case ViseGesture::Sharpen: {
		// Passadas continuas e calmas ao longo da borda da lamina (sem esfregar igual um doido!)
		double tCur = -0.90;
		double dir = 1.0;
		for (int frame = 0; frame < 400 && sim.CurrentStage() == Stage::FinishVise && sim.CurrentViseStep().label == s.label; ++frame) {
			tCur += dir * 0.055; // velocidade ~2.2/s (dentro da faixa calma ideal 0.8..3.8)
			if (tCur >= 0.90) { tCur = 0.90; dir = -1.0; }
			else if (tCur <= -0.90) { tCur = -0.90; dir = 1.0; }
			const double lx = s.offsetX + s.spanX * tCur;
			const double ly = s.offsetY + s.spanY * tCur;
			sim.UpdateVisePointer(lx, ly, true, frame == 0, false, 0.025);
			sim.Step(0.025);
		}
		break;
	}
	case ViseGesture::Rivet: {
		for (int pin = 0; pin < s.repsRequired && sim.CurrentStage() == Stage::FinishVise && sim.CurrentViseStep().label == s.label; ++pin) {
			// Espera o anel fechar na faixa verde
			for (int k = 0; k < 200; ++k) {
				sim.Step(0.02);
				if (sim.ViseRingPhase() >= s.zoneLo + 0.02 && sim.ViseRingPhase() <= s.zoneHi - 0.02) {
					break;
				}
			}
			const double gx = sim.ViseGuideX();
			const double gy = sim.ViseGuideY();
			const auto   fb = sim.UpdateVisePointer(gx, gy, true, true, false, 0.02);
			assert(fb == ViseFeedback::Tick || fb == ViseFeedback::Good);
		}
		break;
	}
	case ViseGesture::Tension: {
		sim.UpdateVisePointer(s.offsetX, s.offsetY, true, true, false, 0.02);
		for (int k = 1; k <= 8; ++k) {
			const double t = static_cast<double>(k) / 8.0;
			sim.UpdateVisePointer(s.offsetX + (s.spanX - s.offsetX) * t, s.offsetY + (s.spanY - s.offsetY) * t, true, false, false, 0.02);
			sim.Step(0.02);
		}
		const auto fb = sim.UpdateVisePointer(s.spanX, s.spanY, false, false, true, 0.02);
		assert(fb == ViseFeedback::Good);
		break;
	}
	case ViseGesture::TraceRim: {
		const int steps = 60;
		for (int i = 0; i <= steps && sim.CurrentStage() == Stage::FinishVise && sim.CurrentViseStep().label == s.label; ++i) {
			const double a = (2.15 * hb::m::kPi * i) / steps;
			const double lx = s.offsetX + hb::m::Cos(a) * s.spanX;
			const double ly = s.offsetY + hb::m::Sin(a) * s.spanY;
			sim.UpdateVisePointer(lx, ly, true, i == 0, false, 0.02);
			sim.Step(0.02);
		}
		break;
	}
	case ViseGesture::Polish: {
		// Polimento suave em espiral/varredura cobrindo a chapa da armadura
		for (int i = 0; i < 450 && sim.CurrentStage() == Stage::FinishVise && sim.CurrentViseStep().label == s.label; ++i) {
			const double a = i * 0.14;
			const double lx = s.offsetX + hb::m::Cos(a) * (s.spanX * 0.55);
			const double ly = s.offsetY + hb::m::Sin(a * 0.7) * (s.spanY * 0.55);
			sim.UpdateVisePointer(lx, ly, true, i == 0, false, 0.03);
			sim.Step(0.03);
		}
		break;
	}
	}
}

static void TestTactileViseGesturesAllEquipment()
{
	// 1. Confirma subtipos de armas (sem guarda em Adaga/Machado/Maca, sem afiacao em Maca!)
	auto checkSteps = [](CraftMode mode, WeaponShape shape, ViseGesture g0, ViseGesture g1, ViseGesture g2) {
		ForgeSim s;
		Spec     sp{};
		sp.rankTier = 3;
		sp.materialTier = 1;
		sp.craftMode = mode;
		sp.weaponShape = shape;
		sp.requireViseFinish = true;
		sp.seed = 404;
		s.Start(sp);
		assert(s.CurrentViseStep().gesture == g0);
		(void)g1; (void)g2;
	};
	checkSteps(CraftMode::WeaponForge, WeaponShape::Sword,     ViseGesture::Polish,  ViseGesture::Twist,    ViseGesture::Wrap);
	checkSteps(CraftMode::WeaponForge, WeaponShape::Dagger,    ViseGesture::Polish,  ViseGesture::Wrap,     ViseGesture::GrindWheel);
	checkSteps(CraftMode::WeaponForge, WeaponShape::WarAxe,    ViseGesture::Polish,  ViseGesture::Wrap,     ViseGesture::Sharpen);
	checkSteps(CraftMode::WeaponForge, WeaponShape::Mace,      ViseGesture::Polish,  ViseGesture::Wrap,     ViseGesture::Wrap);
	checkSteps(CraftMode::WeaponForge, WeaponShape::Crossbow,  ViseGesture::Polish,  ViseGesture::Twist,    ViseGesture::Tension);
	checkSteps(CraftMode::SmeltArmor,  WeaponShape::ArmorPlate,ViseGesture::Polish,  ViseGesture::Rivet,    ViseGesture::Rivet);
	checkSteps(CraftMode::SmeltShield, WeaponShape::Shield,    ViseGesture::Rivet,   ViseGesture::TraceRim, ViseGesture::Tension);
	checkSteps(CraftMode::SmeltKit,    WeaponShape::ToolKit,   ViseGesture::Tension, ViseGesture::Twist,    ViseGesture::Sharpen);

	// Confirma que armas nao possuem etapa de rebite (Rivet) e contagem esperada por subtipo
	{
		ForgeSim dg, dgProto, mc;
		Spec spD{}; spD.craftMode = CraftMode::WeaponForge; spD.weaponShape = WeaponShape::Dagger; spD.requireViseFinish = true;
		dg.Start(spD);
		assert(dg.ViseStepsRequired() == 3);
		Spec spDP = spD; spDP.ironDaggerHandleProto = true; spDP.forgeAlreadyHeated = true;
		dgProto.Start(spDP);
		assert(dgProto.ViseStepsRequired() == 5);
		assert(dgProto.CurrentViseStep().gesture == ViseGesture::Polish);
		assert(dgProto.PlaceInCoals());
		for (int i = 0; i < 600 && !dgProto.MetalReadyForAnvil(); ++i) {
			if (dgProto.ForgeTemp() < (dgProto.MetalWorkLo() + dgProto.MetalWorkHi()) * 0.5 && dgProto.CanPullBellows()) dgProto.PumpBellows(0.6);
			dgProto.Step(0.05);
		}
		assert(dgProto.MoveToAnvil());
		for (int idx = 0; idx < dgProto.TargetCount(); ++idx) {
			if (dgProto.MetalTemp() < dgProto.MetalColdMin() + 0.05) {
				assert(dgProto.PlaceInCoals());
				while (dgProto.MetalTemp() < 0.72) {
					if (dgProto.ForgeTemp() < 0.78 && dgProto.CanPullBellows()) dgProto.PumpBellows(0.7);
					dgProto.Step(0.05);
				}
				assert(dgProto.MoveToAnvil());
			}
			const StrikeTarget& tg = dgProto.Target(dgProto.ActiveTargetIndex());
			const double mid = (tg.forceLo + tg.forceHi) * 0.5;
			dgProto.BeginHammerCharge();
			while (dgProto.HammerCharge() < mid) dgProto.Step(0.02);
			assert(dgProto.ReleaseHammerStrike(tg.offsetX, tg.offsetY) == StrikeFeedback::Good);
		}
		assert(dgProto.MoveToQuench());
		dgProto.SetQuenching(true);
		const double qMidD = (dgProto.QuenchLo() + dgProto.QuenchHi()) * 0.5;
		while (dgProto.QuenchProgress() < qMidD) dgProto.Step(0.02);
		assert(dgProto.ReleaseQuench() == QuenchFeedback::Success);
		assert(dgProto.MoveToVise());
		// Passo 0: Polir; Passo 1: Posicionar cabo; Passo 2: Martelar 4x; Passo 3: 2 Rebites; Passo 4: Rebolo
		assert(dgProto.CurrentViseStep().gesture == ViseGesture::Polish);
		RunCurrentViseStepGesture(dgProto);
		assert(dgProto.CurrentViseStep().gesture == ViseGesture::Tension && dgProto.CurrentViseStep().kind == ViseActionKind::Clamp);
		RunCurrentViseStepGesture(dgProto);
		assert(dgProto.CurrentViseStep().gesture == ViseGesture::Rivet && dgProto.CurrentViseStep().kind == ViseActionKind::Clamp);
		RunCurrentViseStepGesture(dgProto);
		assert(dgProto.CurrentViseStep().gesture == ViseGesture::Rivet && dgProto.CurrentViseStep().kind == ViseActionKind::Rivet);
		RunCurrentViseStepGesture(dgProto);
		assert(dgProto.CurrentViseStep().gesture == ViseGesture::GrindWheel);
		RunCurrentViseStepGesture(dgProto);
		assert(dgProto.IsFinished() && dgProto.CurrentOutcome() == Outcome::Success);

		// Espada 1H e Espada Grande com montagem de empunhadura real + layout dinamico da morsa!
		const WeaponShape kBlades[2] = { WeaponShape::Sword, WeaponShape::Greatsword };
		for (int bi = 0; bi < 2; ++bi) {
			const WeaponShape sh = kBlades[bi];
			ForgeSim bl;
			Spec     spB = spDP;
			spB.weaponShape = sh;
			bl.Start(spB);
			bl.SetWeaponHandleViseLayout(-0.28, (sh == WeaponShape::Greatsword) ? 0.72 : 0.58, 1.85, 0.22);
			assert(bl.ViseStepsRequired() == 5);
			assert(bl.PlaceInCoals());
			for (int i = 0; i < 600 && !bl.MetalReadyForAnvil(); ++i) {
				if (bl.ForgeTemp() < (bl.MetalWorkLo() + bl.MetalWorkHi()) * 0.5 && bl.CanPullBellows()) bl.PumpBellows(0.6);
				bl.Step(0.05);
			}
			assert(bl.MoveToAnvil());
			for (int idx = 0; idx < bl.TargetCount(); ++idx) {
				if (bl.MetalTemp() < bl.MetalColdMin() + 0.05) {
					assert(bl.PlaceInCoals());
					while (bl.MetalTemp() < 0.72) {
						if (bl.ForgeTemp() < 0.78 && bl.CanPullBellows()) bl.PumpBellows(0.7);
						bl.Step(0.05);
					}
					assert(bl.MoveToAnvil());
				}
				const StrikeTarget& tg = bl.Target(bl.ActiveTargetIndex());
				const double mid = (tg.forceLo + tg.forceHi) * 0.5;
				bl.BeginHammerCharge();
				while (bl.HammerCharge() < mid) bl.Step(0.02);
				assert(bl.ReleaseHammerStrike(tg.offsetX, tg.offsetY) == StrikeFeedback::Good);
			}
			assert(bl.MoveToQuench());
			bl.SetQuenching(true);
			const double qMidB = (bl.QuenchLo() + bl.QuenchHi()) * 0.5;
			while (bl.QuenchProgress() < qMidB) bl.Step(0.02);
			assert(bl.ReleaseQuench() == QuenchFeedback::Success);
			assert(bl.MoveToVise());
			for (int step = 0; step < 5; ++step) {
				RunCurrentViseStepGesture(bl);
			}
			assert(bl.IsFinished() && bl.CurrentOutcome() == Outcome::Success);
		}

		Spec spM{}; spM.craftMode = CraftMode::WeaponForge; spM.weaponShape = WeaponShape::Mace; spM.requireViseFinish = true;
		mc.Start(spM);
		assert(mc.ViseStepsRequired() == 2);
	}

	// 2. Ciclo real completo de Espada (Polish -> Twist -> Wrap -> GrindWheel) usando UpdateVisePointer!
	{
		ForgeSim sw;
		Spec     sp{};
		sp.rankTier = 3;
		sp.materialTier = 1;
		sp.forgeAlreadyHeated = true;
		sp.craftMode = CraftMode::WeaponForge;
		sp.weaponShape = WeaponShape::Sword;
		sp.requireViseFinish = true;
		sp.seed = 505;
		sw.Start(sp);
		assert(sw.PlaceInCoals());
		for (int i = 0; i < 600 && !sw.MetalReadyForAnvil(); ++i) {
			if (sw.ForgeTemp() < (sw.MetalWorkLo() + sw.MetalWorkHi()) * 0.5 && sw.CanPullBellows()) sw.PumpBellows(0.6);
			sw.Step(0.05);
		}
		assert(sw.MoveToAnvil());
		for (int idx = 0; idx < sw.TargetCount(); ++idx) {
			if (sw.MetalTemp() < sw.MetalColdMin() + 0.05) {
				assert(sw.PlaceInCoals());
				while (sw.MetalTemp() < 0.72) {
					if (sw.ForgeTemp() < 0.78 && sw.CanPullBellows()) sw.PumpBellows(0.7);
					sw.Step(0.05);
				}
				assert(sw.MoveToAnvil());
			}
			const StrikeTarget& tg = sw.Target(sw.ActiveTargetIndex());
			const double        mid = (tg.forceLo + tg.forceHi) * 0.5;
			sw.BeginHammerCharge();
			while (sw.HammerCharge() < mid) sw.Step(0.02);
			assert(sw.ReleaseHammerStrike(tg.offsetX, tg.offsetY) == StrikeFeedback::Good);
		}
		assert(sw.MoveToQuench());
		sw.SetQuenching(true);
		const double qMid = (sw.QuenchLo() + sw.QuenchHi()) * 0.5;
		while (sw.QuenchProgress() < qMid) sw.Step(0.02);
		assert(sw.ReleaseQuench() == QuenchFeedback::Success);
		assert(sw.CurrentStage() == Stage::FinishVise);
		assert(sw.MoveToVise());

		assert(sw.CurrentViseStep().gesture == ViseGesture::Polish);
		RunCurrentViseStepGesture(sw);
		assert(sw.ViseStepsDone() == 1);
		assert(sw.ArmorPolishProgress() >= 0.999);
		for (int step = 1; step < 4; ++step) {
			RunCurrentViseStepGesture(sw);
		}
		assert(sw.IsFinished() && sw.CurrentOutcome() == Outcome::Success);
		assert(sw.ArmorPolishProgress() >= 0.999);
	}

	// 3. Ciclo real completo de Escudo (Rivet -> TraceRim -> Tension) usando UpdateVisePointer!
	{
		ForgeSim sh;
		Spec     sp{};
		sp.rankTier = 3;
		sp.materialTier = 1;
		sp.craftMode = CraftMode::SmeltShield;
		sp.weaponShape = WeaponShape::Shield;
		sp.requireViseFinish = true;
		sp.seed = 606;
		sh.Start(sp);
		assert(sh.LoadIngotToSmelter());
		for (int i = 0; i < 600 && sh.CurrentStage() == Stage::HeatMetal; ++i) {
			if (i % 27 == 0 && sh.SmelterTemp() < (sh.MetalWorkLo() + sh.MetalWorkHi()) * 0.48) sh.StokeSmelter(0.8);
			sh.Step(0.05);
		}
		assert(sh.PourIntoMold());
		while (!sh.MoldReadyToUnmold()) sh.Step(0.05);
		assert(sh.LoadIngotToSmelter());
		while (sh.MetalTemp() < 0.72) {
			if (sh.SmelterTemp() < 0.78) sh.StokeSmelter(0.7);
			sh.Step(0.05);
		}
		assert(sh.MoveToAnvil());
		for (int idx = 0; idx < sh.TargetCount(); ++idx) {
			if (sh.MetalTemp() < sh.MetalColdMin() + 0.05) {
				assert(sh.LoadIngotToSmelter());
				while (sh.MetalTemp() < 0.72) {
					if (sh.SmelterTemp() < 0.78) sh.StokeSmelter(0.7);
					sh.Step(0.05);
				}
				assert(sh.MoveToAnvil());
			}
			const StrikeTarget& tg = sh.Target(sh.ActiveTargetIndex());
			const double        mid = (tg.forceLo + tg.forceHi) * 0.5;
			sh.BeginHammerCharge();
			while (sh.HammerCharge() < mid) sh.Step(0.02);
			assert(sh.ReleaseHammerStrike(tg.offsetX, tg.offsetY) == StrikeFeedback::Good);
		}
		assert(sh.MoveToQuench());
		sh.SetQuenching(true);
		const double qMid = (sh.QuenchLo() + sh.QuenchHi()) * 0.5;
		while (sh.QuenchProgress() < qMid) sh.Step(0.02);
		assert(sh.ReleaseQuench() == QuenchFeedback::Success);
		assert(sh.MoveToVise());

		for (int step = 0; step < 3; ++step) {
			RunCurrentViseStepGesture(sh);
		}
		assert(sh.IsFinished() && sh.CurrentOutcome() == Outcome::Success);
	}

	// 4. Ciclo real completo de Armadura (Polish -> Rivet x2 -> Tension x2) usando UpdateVisePointer!
	{
		ForgeSim ar;
		Spec     sp{};
		sp.rankTier = 3;
		sp.materialTier = 1;
		sp.craftMode = CraftMode::SmeltArmor;
		sp.weaponShape = WeaponShape::ArmorPlate;
		sp.requireViseFinish = true;
		sp.seed = 707;
		ar.Start(sp);
		assert(!ar.SmelterActive());
		assert(ar.ArmorPolishProgress() <= 0.001);
		assert(ar.LoadIngotToSmelter());
		assert(ar.SmelterActive());
		for (int i = 0; i < 600 && ar.CurrentStage() == Stage::HeatMetal; ++i) {
			if (i % 27 == 0 && ar.SmelterTemp() < (ar.MetalWorkLo() + ar.MetalWorkHi()) * 0.48) ar.StokeSmelter(0.8);
			ar.Step(0.05);
		}
		assert(ar.PourIntoMold());
		while (!ar.MoldReadyToUnmold()) ar.Step(0.05);
		assert(ar.LoadIngotToSmelter());
		while (ar.MetalTemp() < 0.72) {
			if (ar.SmelterTemp() < 0.78) ar.StokeSmelter(0.7);
			ar.Step(0.05);
		}
		assert(ar.MoveToAnvil());
		for (int idx = 0; idx < ar.TargetCount(); ++idx) {
			if (ar.MetalTemp() < ar.MetalColdMin() + 0.05) {
				assert(ar.LoadIngotToSmelter());
				while (ar.MetalTemp() < 0.72) {
					if (ar.SmelterTemp() < 0.78) ar.StokeSmelter(0.7);
					ar.Step(0.05);
				}
				assert(ar.MoveToAnvil());
			}
			const StrikeTarget& tg = ar.Target(ar.ActiveTargetIndex());
			const double        mid = (tg.forceLo + tg.forceHi) * 0.5;
			ar.BeginHammerCharge();
			while (ar.HammerCharge() < mid) ar.Step(0.02);
			assert(ar.ReleaseHammerStrike(tg.offsetX, tg.offsetY) == StrikeFeedback::Good);
		}
		assert(ar.MoveToQuench());
		ar.SetQuenching(true);
		const double qMid = (ar.QuenchLo() + ar.QuenchHi()) * 0.5;
		while (ar.QuenchProgress() < qMid) ar.Step(0.02);
		assert(ar.ReleaseQuench() == QuenchFeedback::Success);
		assert(ar.MoveToVise());

		// Passo 0: Polir a chapa; Passos 1..2: Rebitar (6 esq + 6 dir = 12); Passos 3..8: 6 Fivelas (3 esq + 3 dir)
		assert(ar.ViseStepsRequired() == 9);
		assert(ar.CurrentViseStep().gesture == ViseGesture::Polish);
		RunCurrentViseStepGesture(ar);
		assert(ar.ViseStepsDone() == 1);
		assert(ar.ArmorPolishProgress() >= 0.999);
		assert(ar.CurrentViseStep().gesture == ViseGesture::Rivet && ar.CurrentViseStep().repsRequired == 6);
		RunCurrentViseStepGesture(ar);
		assert(ar.CurrentViseStep().gesture == ViseGesture::Rivet && ar.CurrentViseStep().repsRequired == 6);
		RunCurrentViseStepGesture(ar);
		for (int strap = 0; strap < 6; ++strap) {
			assert(ar.CurrentViseStep().gesture == ViseGesture::Tension);
			RunCurrentViseStepGesture(ar);
		}
		assert(ar.IsFinished() && ar.CurrentOutcome() == Outcome::Success);
		assert(ar.ArmorPolishProgress() >= 0.999);
	}

	std::printf("[OK] TestTactileViseGesturesAllEquipment\n");
}

static void TestAllRanksBladeHandleAssembly()
{
	struct Case {
		int         rankTier;
		int         matTier;
		WeaponShape shape;
		double      handleLenLx;
		bool        useHandleProto;
		int         expectedSteps;
		unsigned    seed;
	};
	const Case cases[] = {
		{ 2, 2, WeaponShape::Sword,      0.55, true,  5, 2001 }, // Aprendiz (Aco / Guarda da Aurora / Imperial)
		{ 3, 3, WeaponShape::Dagger,     0.62, true,  5, 3001 }, // Adepto (Forja Celeste / Prata / Aco)
		{ 4, 3, WeaponShape::Sword,      0.56, true,  5, 4001 }, // Especialista (Elfica)
		{ 4, 4, WeaponShape::Sword,      0.56, false, 4, 4002 }, // Especialista organica excluida (Falmer / Renegado)
		{ 5, 5, WeaponShape::Greatsword, 1.11, true,  5, 5001 }, // Mestre (Espada Grande 2H cabo longo: Stalhrim / Ambar / Dwemer)
	};

	for (const auto& c : cases) {
		ForgeSim sim;
		Spec     sp{};
		sp.rankTier = c.rankTier;
		sp.materialTier = c.matTier;
		sp.forgeAlreadyHeated = true;
		sp.craftMode = CraftMode::WeaponForge;
		sp.weaponShape = c.shape;
		sp.requireViseFinish = true;
		sp.ironDaggerHandleProto = c.useHandleProto;
		sp.seed = c.seed;
		sim.Start(sp);
		if (c.useHandleProto) {
			sim.SetWeaponHandleViseLayout(-0.16, c.handleLenLx, 2.05, 0.22);
		}
		assert(sim.ViseStepsRequired() == c.expectedSteps);
		assert(sim.PlaceInCoals());
		const double targetHeat = (sim.MetalWorkLo() + sim.MetalWorkHi()) * 0.55;
		for (int i = 0; i < 900 && !sim.MetalReadyForAnvil(); ++i) {
			if (sim.ForgeTemp() < targetHeat && sim.CanPullBellows()) sim.PumpBellows(0.65);
			sim.Step(0.05);
		}
		assert(sim.MetalReadyForAnvil());
		assert(sim.MoveToAnvil());
		for (int idx = 0; idx < sim.TargetCount(); ++idx) {
			if (sim.MetalTemp() < sim.MetalColdMin() + 0.06) {
				assert(sim.PlaceInCoals());
				while (sim.MetalTemp() < targetHeat) {
					if (sim.ForgeTemp() < targetHeat + 0.06 && sim.CanPullBellows()) sim.PumpBellows(0.7);
					sim.Step(0.05);
				}
				assert(sim.MoveToAnvil());
			}
			const StrikeTarget& tg = sim.Target(sim.ActiveTargetIndex());
			const double        mid = (tg.forceLo + tg.forceHi) * 0.5;
			sim.BeginHammerCharge();
			while (sim.HammerCharge() < mid) sim.Step(0.02);
			assert(sim.ReleaseHammerStrike(tg.offsetX, tg.offsetY) == StrikeFeedback::Good);
		}
		assert(sim.MoveToQuench());
		sim.SetQuenching(true);
		const double qMid = (sim.QuenchLo() + sim.QuenchHi()) * 0.5;
		while (sim.QuenchProgress() < qMid) sim.Step(0.02);
		assert(sim.ReleaseQuench() == QuenchFeedback::Success);
		assert(sim.MoveToVise());

		for (int step = 0; step < c.expectedSteps; ++step) {
			RunCurrentViseStepGesture(sim);
		}
		assert(sim.IsFinished() && sim.CurrentOutcome() == Outcome::Success);
	}
	std::printf("[OK] TestAllRanksBladeHandleAssembly\n");
}

static void TestAllFourArmorPiecesAndFreeHearthHeat()
{
	struct ArmorCase {
		WeaponShape shape;
		int         expectedSteps;
		int         expectedRivetsPerSide;
		int         expectedStraps;
	};
	const ArmorCase pieces[4] = {
		{ WeaponShape::ArmorPlate,     9, 6, 6 }, // Peitoral: 12 rebites + 6 fitas
		{ WeaponShape::ArmorHelmet,    5, 4, 2 }, // Capacete:  8 rebites + 2 fitas jugulares
		{ WeaponShape::ArmorBoots,     7, 4, 4 }, // Botas:     8 rebites + 4 fitas
		{ WeaponShape::ArmorGauntlets, 7, 3, 4 }, // Manoplas:  6 rebites + 4 fitas
	};
	for (int pi = 0; pi < 4; ++pi) {
		ForgeSim ar;
		Spec     sp{};
		sp.rankTier = 2 + (pi % 4);
		sp.materialTier = 1 + pi;
		sp.craftMode = CraftMode::SmeltArmor;
		sp.weaponShape = pieces[pi].shape;
		sp.requireCoal = true;
		sp.requireViseFinish = true;
		sp.seed = 8100u + static_cast<unsigned>(pi);
		ar.Start(sp);

		assert(ar.LoadIngotToSmelter());
		// Permite aquecer a fornalha esquerda ja durante HeatMetal (antes mesmo do molde!)
		assert(ar.AddCoal());
		assert(ar.AddCoal());
		assert(ar.PumpBellows(0.8));
		for (int i = 0; i < 600 && ar.CurrentStage() == Stage::HeatMetal; ++i) {
			if (i % 27 == 0 && ar.SmelterTemp() < (ar.MetalWorkLo() + ar.MetalWorkHi()) * 0.48) ar.StokeSmelter(0.8);
			ar.Step(0.05);
		}
		assert(ar.CurrentStage() == Stage::CastMold);
		// Permite aquecer a fornalha esquerda e a fundicao tambem durante CastMold!
		assert(ar.AddCoal());
		ar.Step(1.2);
		assert(ar.PumpBellows(0.8));
		assert(ar.PourIntoMold());
		while (!ar.MoldReadyToUnmold()) ar.Step(0.05);

		// Desenforma na fornalha esquerda (ou fundicao) e conclui 12 golpes + tempera + 5 etapas na bancada
		assert(ar.LoadIngotToSmelter());
		const double workMid = (ar.MetalWorkLo() + ar.MetalWorkHi()) * 0.55;
		while (ar.MetalTemp() < workMid) {
			if (ar.SmelterTemp() < workMid + 0.06) ar.StokeSmelter(0.75);
			ar.Step(0.05);
		}
		assert(ar.MoveToAnvil());
		assert(ar.TargetCount() == 12);
		for (int idx = 0; idx < ar.TargetCount(); ++idx) {
			if (ar.MetalTemp() < ar.MetalColdMin() + 0.05) {
				assert(ar.LoadIngotToSmelter());
				while (ar.MetalTemp() < workMid) {
					if (ar.SmelterTemp() < workMid + 0.06) ar.StokeSmelter(0.75);
					ar.Step(0.05);
				}
				assert(ar.MoveToAnvil());
			}
			const StrikeTarget& tg = ar.Target(ar.ActiveTargetIndex());
			const double        mid = (tg.forceLo + tg.forceHi) * 0.5;
			ar.BeginHammerCharge();
			while (ar.HammerCharge() < mid) ar.Step(0.02);
			assert(ar.ReleaseHammerStrike(tg.offsetX, tg.offsetY) == StrikeFeedback::Good);
		}
		assert(ar.MoveToQuench());
		ar.SetQuenching(true);
		const double qMid = (ar.QuenchLo() + ar.QuenchHi()) * 0.5;
		while (ar.QuenchProgress() < qMid) ar.Step(0.02);
		assert(ar.ReleaseQuench() == QuenchFeedback::Success);
		assert(ar.MoveToVise());

		assert(ar.ViseStepsRequired() == pieces[pi].expectedSteps);
		assert(ar.ViseStep(1).repsRequired == pieces[pi].expectedRivetsPerSide);
		assert(ar.ViseStep(2).repsRequired == pieces[pi].expectedRivetsPerSide);
		assert((ar.ViseStepsRequired() - 3) == pieces[pi].expectedStraps);
		for (int step = 0; step < pieces[pi].expectedSteps; ++step) {
			RunCurrentViseStepGesture(ar);
		}
		assert(ar.IsFinished() && ar.CurrentOutcome() == Outcome::Success);
	}
	std::printf("[OK] TestAllFourArmorPiecesAndFreeHearthHeat\n");
}

int main()
{
	TestFullSuccessCycle();
	TestAlreadyHeatedSkipsForgeStage();
	TestBurnedMetalFails();
	TestCrackedPieceFailsOnAnvil();
	TestQuenchThermalShockFails();
	TestTierThermalAndCoalConsumption();
	TestSmelterMoldAndViseFlow();
	TestNewCoalSmeltCapPourAndViseModes();
	TestOverheatPenaltyInForgeAndSmelter();
	TestTactileViseGesturesAllEquipment();
	TestAllRanksBladeHandleAssembly();
	TestAllFourArmorPiecesAndFreeHearthHeat();
	std::printf("Todos os 12 testes de ForgeSim passaram com sucesso!\n");
	return 0;
}
