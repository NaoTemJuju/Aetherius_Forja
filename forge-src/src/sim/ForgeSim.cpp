#include "ForgeSim.h"

namespace af
{
	const char* OutcomeName(Outcome a_outcome)
	{
		switch (a_outcome) {
		case Outcome::Success:
			return "Success";
		case Outcome::Failed:
			return "Failed";
		default:
			return "Pending";
		}
	}

	const char* StageName(Stage a_stage)
	{
		switch (a_stage) {
		case Stage::HeatForge:
			return "HEAT_FORGE";
		case Stage::HeatMetal:
			return "HEAT_METAL";
		case Stage::CastMold:
			return "CAST_MOLD";
		case Stage::ShapeMetal:
			return "SHAPE_METAL";
		case Stage::Quench:
			return "COOL";
		case Stage::FinishVise:
			return "FINISH_VISE";
		case Stage::Finished:
			return "FINISHED";
		default:
			return "UNKNOWN";
		}
	}

	const char* CraftModeName(CraftMode a_mode)
	{
		switch (a_mode) {
		case CraftMode::SmeltArmor:
			return "Fundição de Armadura";
		case CraftMode::SmeltShield:
			return "Fundição de Escudo";
		case CraftMode::SmeltKit:
			return "Fundição de Kit";
		default:
			return "Forja de Arma";
		}
	}

	const char* WeaponShapeName(WeaponShape a_shape)
	{
		switch (a_shape) {
		case WeaponShape::Dagger:
			return "Adaga";
		case WeaponShape::WarAxe:
			return "Machado";
		case WeaponShape::Mace:
			return "Maça";
		case WeaponShape::Sword:
			return "Espada";
		case WeaponShape::Battleaxe:
			return "Machado de Batalha";
		case WeaponShape::Greatsword:
			return "Espada Grande";
		case WeaponShape::Warhammer:
			return "Martelo de Guerra";
		case WeaponShape::Crossbow:
			return "Besta";
		case WeaponShape::ArmorPlate:
			return "Peitoral";
		case WeaponShape::ArmorHelmet:
			return "Capacete";
		case WeaponShape::ArmorBoots:
			return "Botas";
		case WeaponShape::ArmorGauntlets:
			return "Manoplas";
		case WeaponShape::Shield:
			return "Escudo";
		case WeaponShape::ToolKit:
			return "Kit de Ferramentas";
		default:
			return "Peça";
		}
	}

	int ForgeSim::ShapeStage() const
	{
		// No modo Fundicao (Armadura/Escudo/Kit), a peca ja sai do molde no Estagio 1!
		if (IsSmeltMode()) {
			if (m_stage == Stage::HeatMetal || (m_stage == Stage::CastMold && m_loc != PieceLocation::Mold)) {
				return 0;
			}
			const double p = ShapeProgress();
			if (p >= 0.88 || m_strikesDone >= m_targetCount) {
				return 4;
			}
			if (p >= 0.56) {
				return 3;
			}
			if (p >= 0.25) {
				return 2;
			}
			return 1;
		}
		// Armas na bigorna: nas primeiras marteladas (<22%) o lingote estica naturalmente antes dos 4 estagios!
		if (m_strikesDone <= 0) {
			return 0;
		}
		const double p = ShapeProgress();
		if (p >= 0.90 || m_strikesDone >= m_targetCount) {
			return 4;
		}
		if (p >= 0.68) {
			return 3;
		}
		if (p >= 0.45) {
			return 2;
		}
		if (p >= 0.22) {
			return 1;
		}
		return 0;
	}

	int ForgeSim::ShapeStage6() const
	{
		if (IsSmeltMode()) {
			if (m_stage == Stage::HeatMetal || (m_stage == Stage::CastMold && m_loc != PieceLocation::Mold)) {
				return 0;
			}
			const double p = ShapeProgress();
			if (p >= 0.90 || m_strikesDone >= m_targetCount) return 6;
			if (p >= 0.72) return 5;
			if (p >= 0.54) return 4;
			if (p >= 0.36) return 3;
			if (p >= 0.16) return 2;
			return 1;
		}
		if (m_strikesDone <= 0) {
			return 0;
		}
		const double p = ShapeProgress();
		if (p >= 0.90 || m_strikesDone >= m_targetCount) return 6;
		if (p >= 0.74) return 5;
		if (p >= 0.58) return 4;
		if (p >= 0.42) return 3;
		if (p >= 0.26) return 2;
		if (p >= 0.12) return 1;
		return 0;
	}

	void ForgeSim::Start(const Spec& a_spec)
	{
		m_spec = a_spec;
		m_spec.rankTier = static_cast<int>(hb::m::Clamp(static_cast<double>(a_spec.rankTier), 1.0, 5.0));
		m_spec.materialTier = static_cast<int>(hb::m::Clamp(static_cast<double>(a_spec.materialTier), 1.0, 6.0));
		m_spec.ingotsRequired = static_cast<int>(hb::m::Clamp(static_cast<double>(a_spec.ingotsRequired), 1.0, 5.0));
		m_rng = hb::Rng(a_spec.seed ? a_spec.seed : 1337u);

		m_outcome = Outcome::Pending;
		m_failReason = "";
		m_elapsed = 0.0;
		m_air = 0.0;
		m_bellowsAnim = 0.0;
		m_bellowsPulling = false;
		m_bellowsAutoStroke = false;
		m_smelterAir = 0.0;
		m_smelterStoked = false;
		m_heatHold = 0.0;
		m_heatProgress = 0.0;
		m_soakTime = 0.0;
		m_soakProgress = 0.0;
		m_burnTime = 0.0;
		m_overheating = false;
		m_pouring = false;
		m_pourProgress = 0.0;
		m_moldSolidTime = 0.0;
		m_moldSolidProgress = 0.0;
		m_integrity = 1.0;
		m_chargingHammer = false;
		m_hammerCharge = 0.0;
		m_hammerChargeDir = 1;
		m_activeTarget = 0;
		m_strikesDone = 0;
		m_goodStrikes = 0;
		m_totalStrikes = 0;
		m_reheatCount = 0;
		m_submerged = false;
		m_quenchProgress = 0.0;
		m_quenchDips = 0;
		m_chargingVise = false;
		m_viseCharge = 0.0;
		m_viseChargeDir = 1;
		m_viseStepsDone = 0;
		ResetViseSubState();

		const int r = m_spec.rankTier - 1;     // 0..4 (Novato..Mestre)
		const int m = m_spec.materialTier - 1; // 0..5 (Tier 1..Tier 6)

		// === Comportamento térmico diferenciado por Tier de Material (1..6) ===
		// Materiais nobres (Dwemer, Ebano, Daedrico/Dragao) exigem temperaturas mais altas,
		// aquecem com maior inercia termica e resfriam mais rapido na bigorna!
		const double heatWidth = hb::m::Clamp(0.20 + 0.042 * r - 0.046 * m, 0.09, 0.38);
		const double heatCenter = 0.68 + 0.028 * m; // Tier 1: 0.68 -> Tier 6: 0.82
		m_heatLo = hb::m::Clamp(heatCenter - heatWidth * 0.5, 0.48, 0.84);
		m_heatHi = hb::m::Clamp(heatCenter + heatWidth * 0.5, m_heatLo + 0.08, 0.94);
		m_heatHoldTarget = 5.2 + 0.45 * m;

		const double metalWidth = hb::m::Clamp(0.19 + 0.038 * r - 0.042 * m, 0.09, 0.35);
		const double metalCenter = 0.72 + 0.028 * m; // Tier 1: 0.72 -> Tier 6: 0.86
		m_metalWorkLo = hb::m::Clamp(metalCenter - metalWidth * 0.5, 0.52, 0.86);
		m_metalWorkHi = hb::m::Clamp(metalCenter + metalWidth * 0.5, m_metalWorkLo + 0.08, 0.95);
		m_metalColdMin = 0.38 + 0.020 * m; // Tier 1: 0.38 -> Tier 6: 0.48
		m_metalHeatRate = 0.195 - 0.012 * m; // Tier mais alto tem maior massa/inercia termica
		m_soakTarget = 7.4 + 0.65 * m;
		m_burnTemp = 0.960 - 0.004 * m;
		m_burnLimit = 3.2 - 0.18 * m;
		// Resfriamento ritmado na bigorna para criar 2..4 ciclos naturais de reaquecimento por peca
		m_anvilCoolRate = (m_spec.weaponShape != WeaponShape::Generic) ? (0.028 + 0.005 * m) : (0.018 + 0.004 * m);
		m_strikeCoolDrop = 0.105 + 0.008 * m; // Tier 1: ~3-4 golpes quentes por ciclo de calor -> reaquecimento agil!

		m_moldSolidTarget = 9.5 + 0.75 * m;
		m_hammerChargeSpeed = 0.74 + 0.06 * m;

		const double quenchWidth = hb::m::Clamp(0.17 + 0.035 * r - 0.039 * m, 0.08, 0.32);
		const double quenchCenter = 0.82;
		m_quenchLo = hb::m::Clamp(quenchCenter - quenchWidth * 0.5, 0.62, 0.88);
		m_quenchHi = hb::m::Clamp(quenchCenter + quenchWidth * 0.5, m_quenchLo + 0.08, 0.96);
		m_quenchFillRate = 0.30 + 0.025 * m;
		m_maxQuenchDips = 3;

		// Morsa (acabamento final): faixa verde tambem escalada por Rank x Material Tier
		const double viseWidth = hb::m::Clamp(0.22 + 0.036 * r - 0.038 * m, 0.10, 0.36);
		const double viseCenter = 0.68;
		m_viseLo = hb::m::Clamp(viseCenter - viseWidth * 0.5, 0.42, 0.80);
		m_viseHi = hb::m::Clamp(viseCenter + viseWidth * 0.5, m_viseLo + 0.09, 0.94);
		m_viseChargeSpeed = 0.70 + 0.05 * m;
		m_viseStepsRequired = 3;

		switch (m_spec.weaponShape) {
		case WeaponShape::Dagger:
			m_targetCount = 9;
			break;
		case WeaponShape::WarAxe:
		case WeaponShape::Mace:
			m_targetCount = 10;
			break;
		case WeaponShape::Sword:
			m_targetCount = 12;
			break;
		case WeaponShape::Battleaxe:
			m_targetCount = 14;
			break;
		case WeaponShape::Greatsword:
		case WeaponShape::Warhammer:
			m_targetCount = 16;
			break;
		case WeaponShape::Crossbow:
			m_targetCount = 18;
			break;
		case WeaponShape::ToolKit:
			m_targetCount = 8;  // Fundido no molde -> 8 ajustes na bigorna (~2 ciclos de calor)
			break;
		case WeaponShape::Shield:
			m_targetCount = 10; // Fundido no molde -> 10 golpes de reforco/borda/umbo (~2-3 ciclos de calor)
			break;
		case WeaponShape::ArmorPlate:
		case WeaponShape::ArmorHelmet:
		case WeaponShape::ArmorBoots:
		case WeaponShape::ArmorGauntlets:
			m_targetCount = 12; // Fundido no molde -> 12 golpes de curvatura/ajuste (~3 ciclos de calor)
			break;
		default:
			m_targetCount = 4 + (m / 2) + (m_spec.largeProfile ? 1 : 0);
			break;
		}
		if (m_targetCount > kMaxTargets) {
			m_targetCount = kMaxTargets;
		}
		GenerateTargets();
		GenerateViseSteps();

		m_coalRequired = 2;
		m_coalAdded = 0;
		m_coalFuel = m_spec.requireCoal ? 0.0 : 1.0;
		m_coalWarned = false;

		m_ingotsRequired = m_spec.ingotsRequired;
		m_ingotsLoaded = 0;

		const PieceLocation startLoc = m_spec.ingotInChest ? PieceLocation::Chest : PieceLocation::Rack;

		if (IsSmeltMode()) {
			// Fluxo Fundicao (Armadura / Escudo / Kit):
			// Smelter comeca em brasa media para receber os lingotes do bau;
			// a forja esquerda segue a mecanica completa de carvao (comeca fria se requireCoal=true)
			// e tem teto termico menor que a fundicao para nao superaquecer armaduras sem carvao.
			if (m_spec.requireCoal) {
				m_forgeHeated = false;
				m_coalAdded = 0;
				m_coalFuel = 0.0;
				m_forgeTemp = 0.0;
			} else {
				m_forgeHeated = true;
				m_coalAdded = m_coalRequired;
				m_coalFuel = 0.85;
				m_forgeTemp = 0.52;
			}
			m_smelterTemp = 0.0;
			m_heatProgress = 1.0;
			m_stage = Stage::HeatMetal; // Na fundicao, etapa 1 = aquecer e derreter os lingotes no Smelter!
			m_loc = startLoc;
		} else if (m_spec.forgeAlreadyHeated && !m_spec.requireCoal) {
			m_forgeHeated = true;
			m_coalAdded = m_coalRequired;
			m_coalFuel = 1.0;
			m_forgeTemp = (m_heatLo + m_heatHi) * 0.5;
			m_smelterTemp = 0.0;
			m_air = 0.45;
			m_heatProgress = 1.0;
			m_stage = Stage::HeatMetal;
			m_loc = startLoc;
		} else {
			m_forgeHeated = false;
			m_forgeTemp = 0.0;
			m_smelterTemp = 0.0;
			m_stage = Stage::HeatForge;
			m_loc = startLoc;
		}
		m_metalTemp = 0.0;
	}

	void ForgeSim::GenerateTargets()
	{
		const int    r = m_spec.rankTier - 1;
		const int    m = m_spec.materialTier - 1;
		const double radius = hb::m::Clamp(0.32 + 0.015 * r - 0.018 * m, 0.22, 0.40);
		const double forceWidth = hb::m::Clamp(0.20 + 0.040 * r - 0.044 * m, 0.10, 0.36);
		const double halfWin = forceWidth * 0.5;
		for (int i = 0; i < m_targetCount; ++i) {
			StrikeTarget& tg = m_targets[i];
			const int     passLen = (m_targetCount >= 9) ? 4 : m_targetCount;
			const int     passIdx = i / passLen;
			const int     inPass = i % passLen;
			const double  rawFrac = passLen > 1 ? (static_cast<double>(inPass) / (passLen - 1)) : 0.5;
			const double  frac = (passIdx % 2 == 0) ? rawFrac : (1.0 - rawFrac);
			double        ox = -0.72 + frac * 1.44;
			double        oy = m_rng.Range(-0.14, 0.14);

			switch (m_spec.weaponShape) {
			case WeaponShape::Dagger:
				ox = -0.48 + frac * 1.08;
				oy = m_rng.Range(-0.08, 0.08);
				break;
			case WeaponShape::WarAxe:
				ox = -0.25 + frac * 0.92;
				oy = (inPass >= 2) ? (0.26 + 0.06 * (passIdx % 2)) : 0.0;
				break;
			case WeaponShape::Mace:
				ox = -0.10 + frac * 0.80;
				oy = (i % 2 == 0) ? 0.18 : -0.18;
				break;
			case WeaponShape::Battleaxe:
				ox = -0.15 + frac * 0.86;
				oy = (inPass == 0) ? 0.0 : ((i % 2 == 1) ? 0.32 : -0.32);
				break;
			case WeaponShape::Warhammer:
				ox = -0.20 + frac * 0.92;
				oy = (i % 2 == 0) ? 0.24 : -0.22;
				break;
			case WeaponShape::Crossbow:
				if (passIdx % 2 == 0) {
					ox = -0.75 + frac * 1.40;
					oy = 0.0;
				} else {
					ox = 0.45 - frac * 0.35;
					oy = (i % 2 == 0) ? 0.36 : -0.36;
				}
				break;
			case WeaponShape::ArmorPlate: {
				// Contorno anatomico do peitoral em pe (+Y = ombros/gola, -Y = cintura, +-X = laterais)
				const int    row = i % 3;
				const double rx = -0.44 + frac * 0.88;
				ox = (row == 2) ? (rx * 0.72) : rx;
				oy = (row == 0) ? 0.34 : ((row == 1) ? 0.02 : -0.32);
				break;
			}
			case WeaponShape::ArmorHelmet: {
				// Cupula redonda universal: topo da coroa no centro + anel circular ao redor do domo
				if (i == 0 || i == m_targetCount - 1) {
					ox = 0.0;
					oy = 0.05;
				} else {
					const double ang = 6.2831853 * static_cast<double>(i - 1) / hb::m::Max(1, m_targetCount - 2);
					ox = hb::m::Cos(ang) * 0.42;
					oy = hb::m::Sin(ang) * 0.36;
				}
				break;
			}
			case WeaponShape::ArmorBoots:
			case WeaponShape::ArmorGauntlets: {
				// Par espelhado lado a lado (-X esquerda, +X direita) ao longo do comprimento Y
				const bool   leftSide = (i % 2 == 0);
				const int    band = (i / 2) % 3;
				ox = leftSide ? (-0.48 + (frac - 0.5) * 0.16) : (0.48 + (frac - 0.5) * 0.16);
				oy = (band == 0) ? 0.42 : ((band == 1) ? 0.02 : -0.38);
				break;
			}
			case WeaponShape::Shield: {
				// Anel em torno do escudo + umbo central
				if (i == m_targetCount - 1 || i == 0) {
					ox = 0.0;
					oy = 0.0;
				} else {
					const double ang = 6.2831853 * static_cast<double>(i) / (m_targetCount - 1);
					ox = hb::m::Cos(ang) * 0.58;
					oy = hb::m::Sin(ang) * 0.34;
				}
				break;
			}
			case WeaponShape::ToolKit:
				ox = -0.58 + frac * 1.16;
				oy = (i % 2 == 0) ? -0.20 : 0.20;
				break;
			default:
				ox = hb::m::Clamp(ox + m_rng.Range(-0.06, 0.06), -0.82, 0.82);
				break;
			}

			tg.offsetX = hb::m::Clamp(ox, -0.85, 0.85);
			tg.offsetY = hb::m::Clamp(oy, -0.42, 0.42);
			tg.radius = radius;
			const double centerF = m_rng.Range(0.58, 0.72);
			tg.forceLo = hb::m::Clamp(centerF - halfWin, 0.22, 0.86);
			tg.forceHi = hb::m::Clamp(centerF + halfWin, tg.forceLo + 0.10, 0.95);
			tg.done = false;
		}
		m_activeTarget = 0;
	}

	void ForgeSim::ResetViseSubState()
	{
		m_viseStepProgress = 0.0;
		m_viseSubIdx = 0;
		m_viseDirSign = 1;
		m_viseAccum = 0.0;
		m_viseRingPhase = 0.15;
		m_visePrevAngle = 0.0;
		m_viseHasPrevAngle = false;
		m_viseDragging = false;
		m_visePrevProj = 0.0;
		m_viseHasPrevProj = false;
		m_viseTensionSweet = false;
		m_viseSharpenContact = 0.0;
		m_wheelSpeed = 0.0;
		m_wheelPedalAnim = 0.0;
		m_wheelBurnHold = 0.0;
		m_wheelOverheat = false;
		m_viseErrCooldown = 0.0;
	}

	void ForgeSim::AdvanceViseStep()
	{
		++m_viseStepsDone;
		ResetViseSubState();
		if (m_viseStepsDone >= m_viseStepsRequired) {
			FinishSuccess();
		}
	}

	void ForgeSim::GenerateViseSteps()
	{
		const int    r = m_spec.rankTier - 1;     // 0..4
		const int    m = m_spec.materialTier - 1; // 0..5
		const double w = hb::m::Max(0.12, m_viseHi - m_viseLo);
		const double tol = hb::m::Clamp(0.26 + 0.022 * r - 0.024 * m, 0.15, 0.36);

		const auto makeStep = [&](
			const char* a_label,
			const char* a_hint,
			ViseGesture a_gesture,
			ViseActionKind a_kind,
			double a_ox,
			double a_oy,
			double a_sx,
			double a_sy,
			int a_reps,
			double a_speedMul) {
			ViseStepSpec s{};
			s.label = a_label;
			s.hint = a_hint;
			s.gesture = a_gesture;
			s.kind = a_kind;
			s.offsetX = a_ox;
			s.offsetY = a_oy;
			s.spanX = a_sx;
			s.spanY = a_sy;
			s.tolerance = tol;
			s.repsRequired = a_reps;
			s.zoneLo = hb::m::Clamp(0.68 - w * 0.55, 0.42, 0.78);
			s.zoneHi = hb::m::Clamp(0.68 + w * 0.55, s.zoneLo + 0.14, 0.96);
			s.chargeSpeed = (0.72 + 0.05 * m) * a_speedMul;
			return s;
		};

		switch (m_spec.craftMode) {
		case CraftMode::SmeltArmor: {
			// Helper para gravar posicoes exatas dos rebites em cada lado (ate 6 pinos por passo)
			const auto setPins = [](ViseStepSpec& a_step, int a_count, const double* a_xs, const double* a_ys) {
				const int n = (a_count > 6) ? 6 : a_count;
				a_step.customPinCount = n;
				a_step.repsRequired = n;
				for (int k = 0; k < n; ++k) {
					a_step.customPinX[k] = a_xs[k];
					a_step.customPinY[k] = a_ys[k];
				}
			};

			if (m_spec.weaponShape == WeaponShape::ArmorHelmet) {
				// Capacete 3D universal: 1 Polir + 8 Rebites (4 esq + 4 dir em arco) + 2 Fitas jugulares = 5 etapas
				m_viseStepsRequired = 5;
				m_viseSteps[0] = makeStep("Polir o elmo", "Segure e passe o polidor suavemente pela cúpula",
					ViseGesture::Polish, ViseActionKind::Polish, 0.0, 0.0, 0.56, 0.68, 6, 1.00);
				m_viseSteps[1] = makeStep("Rebitar lateral esquerda", "Clique nos 4 rebites da lateral no ritmo",
					ViseGesture::Rivet, ViseActionKind::Rivet, -0.40, 0.18, 0.10, 0.10, 4, 0.95);
				static constexpr double kHelLx[4] = { -0.20, -0.42, -0.50, -0.44 };
				static constexpr double kHelLy[4] = {  0.60,  0.40,  0.06, -0.26 };
				setPins(m_viseSteps[1], 4, kHelLx, kHelLy);

				m_viseSteps[2] = makeStep("Rebitar lateral direita", "Clique nos 4 rebites da lateral no ritmo",
					ViseGesture::Rivet, ViseActionKind::Rivet, 0.40, 0.18, 0.10, 0.10, 4, 1.00);
				static constexpr double kHelRx[4] = {  0.20,  0.42,  0.50,  0.44 };
				static constexpr double kHelRy[4] = {  0.60,  0.40,  0.06, -0.26 };
				setPins(m_viseSteps[2], 4, kHelRx, kHelRy);

				// Jugulares ancoradas 100% dentro da borda inferior do elmo, convergindo em direcao ao queixo
				m_viseSteps[3] = makeStep("Prender jugular esquerda", "Segure a tira na borda e puxe até a fivela",
					ViseGesture::Tension, ViseActionKind::Leather, -0.42, -0.46, -0.14, -0.58, 1, 0.90);
				m_viseSteps[4] = makeStep("Prender jugular direita", "Segure a tira na borda e puxe até a fivela",
					ViseGesture::Tension, ViseActionKind::Leather, 0.42, -0.46, 0.14, -0.58, 1, 0.90);
			} else if (m_spec.weaponShape == WeaponShape::ArmorBoots) {
				// Botas: 1 Polir + 8 Rebites (4 bota esq + 4 bota dir) + 4 Fitas (2 esq + 2 dir) = 7 etapas
				m_viseStepsRequired = 7;
				m_viseSteps[0] = makeStep("Polir as botas", "Segure e passe o polidor suavemente pelas grevas",
					ViseGesture::Polish, ViseActionKind::Polish, 0.0, 0.0, 0.72, 0.70, 6, 1.00);
				m_viseSteps[1] = makeStep("Rebitar bota esquerda", "Clique nos 4 rebites da bota esquerda no ritmo",
					ViseGesture::Rivet, ViseActionKind::Rivet, -0.56, 0.20, 0.12, 0.12, 4, 0.95);
				static constexpr double kBotLx[4] = { -0.68, -0.44, -0.56, -0.56 };
				static constexpr double kBotLy[4] = {  0.72,  0.72,  0.12, -0.46 };
				setPins(m_viseSteps[1], 4, kBotLx, kBotLy);

				m_viseSteps[2] = makeStep("Rebitar bota direita", "Clique nos 4 rebites da bota direita no ritmo",
					ViseGesture::Rivet, ViseActionKind::Rivet, 0.56, 0.20, 0.12, 0.12, 4, 1.00);
				static constexpr double kBotRx[4] = {  0.68,  0.44,  0.56,  0.56 };
				static constexpr double kBotRy[4] = {  0.72,  0.72,  0.12, -0.46 };
				setPins(m_viseSteps[2], 4, kBotRx, kBotRy);

				// Fitas 100% dentro da largura real da bota (eixo |lx|=0.56, bordas ~0.22..0.91)
				m_viseSteps[3] = makeStep("Prender fivela superior esq.", "Segure a tira na borda e puxe até a fivela",
					ViseGesture::Tension, ViseActionKind::Leather, -0.74, 0.36, -0.42, 0.36, 1, 0.90);
				m_viseSteps[4] = makeStep("Prender fivela inferior esq.", "Segure a tira na borda e puxe até a fivela",
					ViseGesture::Tension, ViseActionKind::Leather, -0.70, -0.22, -0.42, -0.22, 1, 0.90);
				m_viseSteps[5] = makeStep("Prender fivela superior dir.", "Segure a tira na borda e puxe até a fivela",
					ViseGesture::Tension, ViseActionKind::Leather, 0.74, 0.36, 0.42, 0.36, 1, 0.90);
				m_viseSteps[6] = makeStep("Prender fivela inferior dir.", "Segure a tira na borda e puxe até a fivela",
					ViseGesture::Tension, ViseActionKind::Leather, 0.70, -0.22, 0.42, -0.22, 1, 0.90);
			} else if (m_spec.weaponShape == WeaponShape::ArmorGauntlets) {
				// Manoplas: 1 Polir + 6 Rebites (3 manopla esq + 3 manopla dir) + 4 Fitas (2 esq + 2 dir) = 7 etapas
				m_viseStepsRequired = 7;
				m_viseSteps[0] = makeStep("Polir as manoplas", "Segure e passe o polidor suavemente pelas placas",
					ViseGesture::Polish, ViseActionKind::Polish, 0.0, 0.0, 0.72, 0.70, 6, 1.00);
				m_viseSteps[1] = makeStep("Rebitar manopla esquerda", "Clique nos 3 rebites da manopla no ritmo",
					ViseGesture::Rivet, ViseActionKind::Rivet, -0.57, 0.0, 0.10, 0.10, 3, 0.95);
				static constexpr double kGauLx[3] = { -0.57, -0.57, -0.57 };
				static constexpr double kGauLy[3] = {  0.48,  0.12, -0.36 };
				setPins(m_viseSteps[1], 3, kGauLx, kGauLy);

				m_viseSteps[2] = makeStep("Rebitar manopla direita", "Clique nos 3 rebites da manopla no ritmo",
					ViseGesture::Rivet, ViseActionKind::Rivet, 0.57, 0.0, 0.10, 0.10, 3, 1.00);
				static constexpr double kGauRx[3] = {  0.57,  0.57,  0.57 };
				static constexpr double kGauRy[3] = {  0.48,  0.12, -0.36 };
				setPins(m_viseSteps[2], 3, kGauRx, kGauRy);

				// Fitas 100% dentro da largura real do punho/antebraco (eixo |lx|=0.57, sem sair pra manta!)
				m_viseSteps[3] = makeStep("Prender correia do punho esq.", "Segure a tira na borda e puxe até a fivela",
					ViseGesture::Tension, ViseActionKind::Leather, -0.72, -0.14, -0.42, -0.14, 1, 0.90);
				m_viseSteps[4] = makeStep("Prender correia inferior esq.", "Segure a tira na borda e puxe até a fivela",
					ViseGesture::Tension, ViseActionKind::Leather, -0.74, -0.56, -0.42, -0.56, 1, 0.90);
				m_viseSteps[5] = makeStep("Prender correia do punho dir.", "Segure a tira na borda e puxe até a fivela",
					ViseGesture::Tension, ViseActionKind::Leather, 0.72, -0.14, 0.42, -0.14, 1, 0.90);
				m_viseSteps[6] = makeStep("Prender correia inferior dir.", "Segure a tira na borda e puxe até a fivela",
					ViseGesture::Tension, ViseActionKind::Leather, 0.74, -0.56, 0.42, -0.56, 1, 0.90);
			} else {
				// Peitoral em pe (+Y = gola/ombros, -Y = cintura): 1 Polir + 12 Rebites (6 esq + 6 dir) + 6 Fitas (3 esq + 3 dir) = 9 etapas
				m_viseStepsRequired = 9;
				m_viseSteps[0] = makeStep("Polir a chapa", "Segure e passe o polidor suavemente pela armadura",
					ViseGesture::Polish, ViseActionKind::Polish, 0.0, 0.0, 0.68, 0.72, 6, 1.00);
				m_viseSteps[1] = makeStep("Rebitar lado esquerdo", "Clique nos 6 rebites do lado esquerdo no ritmo",
					ViseGesture::Rivet, ViseActionKind::Rivet, -0.52, 0.40, 0.12, 0.12, 6, 0.95);
				// 3 no ombro + 3 na borda lateral intercalados entre as fitas (zero colisao com fitas/fivelas!)
				static constexpr double kPltLx[6] = { -0.56, -0.44, -0.32, -0.64, -0.70, -0.60 };
				static constexpr double kPltLy[6] = {  0.90,  0.94,  0.90,  0.42,  0.00, -0.36 };
				setPins(m_viseSteps[1], 6, kPltLx, kPltLy);

				m_viseSteps[2] = makeStep("Rebitar lado direito", "Clique nos 6 rebites do lado direito no ritmo",
					ViseGesture::Rivet, ViseActionKind::Rivet, 0.52, 0.40, 0.12, 0.12, 6, 1.00);
				static constexpr double kPltRx[6] = {  0.56,  0.44,  0.32,  0.64,  0.70,  0.60 };
				static constexpr double kPltRy[6] = {  0.90,  0.94,  0.90,  0.42,  0.00, -0.36 };
				setPins(m_viseSteps[2], 6, kPltRx, kPltRy);

				// Fitas 100% dentro da silhueta da chapa; fitas inferiores trazidas mais para o centro da cintura
				m_viseSteps[3] = makeStep("Prender fivela superior esq.", "Segure a tira na borda e puxe até a fivela",
					ViseGesture::Tension, ViseActionKind::Leather, -0.68, 0.18, -0.36, 0.18, 1, 0.90);
				m_viseSteps[4] = makeStep("Prender fivela central esq.", "Segure a tira na borda e puxe até a fivela",
					ViseGesture::Tension, ViseActionKind::Leather, -0.62, -0.18, -0.32, -0.18, 1, 0.90);
				m_viseSteps[5] = makeStep("Prender fivela inferior esq.", "Segure a tira na borda e puxe até a fivela",
					ViseGesture::Tension, ViseActionKind::Leather, -0.52, -0.54, -0.22, -0.54, 1, 0.90);
				m_viseSteps[6] = makeStep("Prender fivela superior dir.", "Segure a tira na borda e puxe até a fivela",
					ViseGesture::Tension, ViseActionKind::Leather, 0.68, 0.18, 0.36, 0.18, 1, 0.90);
				m_viseSteps[7] = makeStep("Prender fivela central dir.", "Segure a tira na borda e puxe até a fivela",
					ViseGesture::Tension, ViseActionKind::Leather, 0.62, -0.18, 0.32, -0.18, 1, 0.90);
				m_viseSteps[8] = makeStep("Prender fivela inferior dir.", "Segure a tira na borda e puxe até a fivela",
					ViseGesture::Tension, ViseActionKind::Leather, 0.52, -0.54, 0.22, -0.54, 1, 0.90);
			}
			break;
		}
		case CraftMode::SmeltShield:
			m_viseStepsRequired = 3;
			m_viseSteps[0] = makeStep("Centralizar e rebitar umbo", "Clique nos 4 rebites do umbo",
				ViseGesture::Rivet, ViseActionKind::Rivet, 0.0, 0.0, 0.24, 0.24, 4, 1.00);
			m_viseSteps[1] = makeStep("Cravar aro da borda", "Segure e contorne 360° pela borda",
				ViseGesture::TraceRim, ViseActionKind::Rivet, 0.0, 0.0, 0.64, 0.64, 1, 1.00);
			m_viseSteps[2] = makeStep("Fixar alça de couro", "Puxe a alça 3D até o pino",
				ViseGesture::Tension, ViseActionKind::Leather, -0.46, -0.06, 0.46, -0.06, 1, 0.90);
			break;
		case CraftMode::SmeltKit:
			m_viseStepsRequired = 3;
			m_viseSteps[0] = makeStep("Alinhar pino central", "Deslize o pino até o centro",
				ViseGesture::Tension, ViseActionKind::Clamp, -0.52, 0.0, 0.0, 0.0, 1, 0.90);
			m_viseSteps[1] = makeStep("Fixar encaixes", "Segure e gire em círculo",
				ViseGesture::Twist, ViseActionKind::Rivet, 0.0, 0.0, 0.34, 0.34, 2, 1.00);
			m_viseSteps[2] = makeStep("Calibrar corte com pedra", "Pegue a pedra e passe devagar pelo corte",
				ViseGesture::Sharpen, ViseActionKind::Sharpen, 0.22, 0.0, 0.42, 0.0, 4, 1.00);
			break;
		default: // CraftMode::WeaponForge — peca HORIZONTAL (cabo a esquerda -X, lamina a direita +X)!
			// Ordem em armas (SEM etapas de rebite): Polir metal -> [Guarda/Arco] -> Couro / Corda -> [Afiar]
			{
				double polSpanX = 0.76, polSpanY = 0.18;
				switch (m_spec.weaponShape) {
				case WeaponShape::Dagger:
					polSpanX = 0.68; polSpanY = 0.16;
					break;
				case WeaponShape::Sword:
				case WeaponShape::Greatsword:
				case WeaponShape::Generic:
					polSpanX = 0.80; polSpanY = 0.16;
					break;
				case WeaponShape::WarAxe:
				case WeaponShape::Battleaxe:
				case WeaponShape::Mace:
				case WeaponShape::Warhammer:
					polSpanX = 0.72; polSpanY = 0.34;
					break;
				case WeaponShape::Crossbow:
					polSpanX = 0.72; polSpanY = 0.42;
					break;
				default:
					break;
				}
				m_viseSteps[0] = makeStep("Polir o metal", "Segure e passe o polidor suavemente pela peça",
					ViseGesture::Polish, ViseActionKind::Polish, 0.0, 0.0, polSpanX, polSpanY, 5, 1.00);
			}
			switch (m_spec.weaponShape) {
			case WeaponShape::Dagger:
			case WeaponShape::Sword:
			case WeaponShape::Greatsword:
				if (m_spec.ironDaggerHandleProto) {
					const char* grindLabel = (m_spec.weaponShape == WeaponShape::Dagger)
						? "Afiar adaga no rebolo"
						: ((m_spec.weaponShape == WeaponShape::Greatsword) ? "Afiar espadão no rebolo" : "Afiar espada no rebolo");
					const int    grindReps = (m_spec.weaponShape == WeaponShape::Dagger) ? 4 : 5;
					const double grindSpan = (m_spec.weaponShape == WeaponShape::Dagger) ? 0.72 : 0.78;
					const double grindSpd = (m_spec.weaponShape == WeaponShape::Dagger) ? 1.00 : 1.04;
					m_viseStepsRequired = 5;
					m_viseSteps[1] = makeStep("Posicionar cabo na espiga", "Segure o cabo e encaixe na ponta da espiga",
						ViseGesture::Tension, ViseActionKind::Clamp, -1.14, 0.0, -0.84, 0.0, 1, 0.90);
					m_viseSteps[2] = makeStep("Martelar cabo até a guarda", "Clique no pomo no ritmo para assentar o cabo",
						ViseGesture::Rivet, ViseActionKind::Clamp, -0.98, 0.0, 0.34, 0.0, 4, 0.95);
					m_viseSteps[3] = makeStep("Cravar rebites no cabo", "Clique nos 2 rebites do cabo no ritmo",
						ViseGesture::Rivet, ViseActionKind::Rivet, -0.59, 0.0, 0.15, 0.0, 2, 0.98);
					m_viseSteps[4] = makeStep(grindLabel, "Segure [ESPAÇO] e deslize a lâmina na roda",
						ViseGesture::GrindWheel, ViseActionKind::Sharpen, 0.0, 0.0, grindSpan, 0.0, grindReps, grindSpd);
				} else if (m_spec.weaponShape == WeaponShape::Dagger) {
					m_viseStepsRequired = 3;
					m_viseSteps[1] = makeStep("Enrolar couro no cabo", "Segure e passe de um lado ao outro no cabo",
						ViseGesture::Wrap, ViseActionKind::Leather, -0.50, 0.0, 0.22, 0.32, 5, 0.90);
					m_viseSteps[2] = makeStep("Afiar adaga no rebolo", "Segure [ESPAÇO] e deslize a lâmina na roda",
						ViseGesture::GrindWheel, ViseActionKind::Sharpen, 0.0, 0.0, 0.72, 0.0, 4, 1.00);
				} else {
					m_viseStepsRequired = 4;
					m_viseSteps[1] = makeStep("Encaixar guarda", "Segure e gire em círculo para travar",
						ViseGesture::Twist, ViseActionKind::Clamp, -0.30, 0.0, 0.30, 0.30, 2, 0.96);
					m_viseSteps[2] = makeStep("Enrolar couro no cabo", "Segure e passe de um lado ao outro no cabo",
						ViseGesture::Wrap, ViseActionKind::Leather, -0.60, 0.0, 0.24, 0.32, 6, 0.90);
					m_viseSteps[3] = makeStep("Afiar lâmina no rebolo", "Segure [ESPAÇO] e deslize a lâmina na roda",
						ViseGesture::GrindWheel, ViseActionKind::Sharpen, 0.0, 0.0, 0.78, 0.0, 5, 1.04);
				}
				break;
			case WeaponShape::WarAxe:
				// Shape_WarAxe_4 e assimetrico em +Y (lamina pra cima), entao o cabo fica em ly=-0.33 e o gume em ly=+0.87!
				m_viseStepsRequired = 3;
				m_viseSteps[1] = makeStep("Enrolar couro no cabo", "Segure e passe de um lado ao outro na pegada",
					ViseGesture::Wrap, ViseActionKind::Leather, -0.50, -0.33, 0.36, 0.34, 6, 0.90);
				m_viseSteps[2] = makeStep("Afiar gume com pedra", "Pegue a pedra e passe devagar no gume",
					ViseGesture::Sharpen, ViseActionKind::Sharpen, 0.50, 0.87, 0.62, 0.0, 5, 1.02);
				break;
			case WeaponShape::Battleaxe:
				// Shape_Battleaxe_4 tem 2 laminas simetricas em ly=+1.21 e ly=-1.21; Sharpen aceita ambos os gumes!
				m_viseStepsRequired = 3;
				m_viseSteps[1] = makeStep("Enrolar couro no cabo", "Segure e passe de um lado ao outro na pegada",
					ViseGesture::Wrap, ViseActionKind::Leather, -0.58, 0.0, 0.38, 0.34, 6, 0.90);
				m_viseSteps[2] = makeStep("Afiar gume com pedra", "Pegue a pedra e passe devagar no gume",
					ViseGesture::Sharpen, ViseActionKind::Sharpen, 0.65, 1.21, 0.68, 0.0, 5, 1.02);
				break;
			case WeaponShape::Mace:
				m_viseStepsRequired = 2;
				m_viseSteps[1] = makeStep("Enrolar couro no cabo", "Segure e passe de um lado ao outro na pegada",
					ViseGesture::Wrap, ViseActionKind::Leather, -0.45, 0.0, 0.32, 0.32, 6, 0.90);
				break;
			case WeaponShape::Warhammer:
				m_viseStepsRequired = 2;
				m_viseSteps[1] = makeStep("Enrolar couro no cabo", "Segure e passe de um lado ao outro na pegada",
					ViseGesture::Wrap, ViseActionKind::Leather, -0.46, 0.13, 0.36, 0.34, 6, 0.90);
				break;
			case WeaponShape::Crossbow:
				m_viseStepsRequired = 4;
				m_viseSteps[1] = makeStep("Encaixar arco e gatilho", "Segure e gire em círculo para travar",
					ViseGesture::Twist, ViseActionKind::Clamp, 0.18, 0.0, 0.34, 0.34, 2, 0.98);
				m_viseSteps[2] = makeStep("Tensionar corda no arco", "Puxe a corda até a trava e solte",
					ViseGesture::Tension, ViseActionKind::Leather, 0.46, 0.0, -0.22, 0.0, 1, 0.92);
				m_viseSteps[3] = makeStep("Calibrar trilho com pedra", "Pegue a pedra e passe pelo trilho",
					ViseGesture::Sharpen, ViseActionKind::Sharpen, 0.12, 0.0, 0.46, 0.0, 4, 1.00);
				break;
			default: // Espada, Espadao, Generic -> Rebolo giratorio (Caminho B estilo KCD2!)
				m_viseStepsRequired = 4;
				m_viseSteps[1] = makeStep("Encaixar guarda", "Segure e gire em círculo para travar",
					ViseGesture::Twist, ViseActionKind::Clamp, -0.30, 0.0, 0.30, 0.30, 2, 0.96);
				m_viseSteps[2] = makeStep("Enrolar couro no cabo", "Segure e passe de um lado ao outro no cabo",
					ViseGesture::Wrap, ViseActionKind::Leather, -0.60, 0.0, 0.24, 0.32, 6, 0.90);
				m_viseSteps[3] = makeStep("Afiar lâmina no rebolo", "Segure [ESPAÇO] e deslize a lâmina na roda",
					ViseGesture::GrindWheel, ViseActionKind::Sharpen, 0.0, 0.0, 0.78, 0.0, 5, 1.04);
				break;
			}
			break;
		}
		ResetViseSubState();
	}

	void ForgeSim::SetWeaponHandleViseLayout(double a_guardLx, double a_handleLenLx, double a_bladeLenLx, double a_bladeHalfWLy)
	{
		if (!m_spec.ironDaggerHandleProto || m_viseStepsRequired < 5) {
			return;
		}
		const double guardLx = hb::m::Clamp(a_guardLx, -0.55, 0.10);
		const double handleLen = hb::m::Clamp(a_handleLenLx, 0.38, 1.15);
		const double bladeLen = hb::m::Clamp(a_bladeLenLx, 0.55, 2.20);
		const double bladeHalfW = hb::m::Clamp(a_bladeHalfWLy, 0.14, 0.32);

		// Passo 0 (Polir): retangulo justo cobrindo da guarda ate a ponta visivel da lamina (sem pegar fora da peca!)
		const double visibleBlade = hb::m::Min(bladeLen, 1.45);
		m_viseSteps[0].offsetX = guardLx + visibleBlade * 0.46;
		m_viseSteps[0].offsetY = 0.0;
		m_viseSteps[0].spanX = visibleBlade * 0.48;
		m_viseSteps[0].spanY = bladeHalfW;

		// Passo 1 (Posicionar cabo na espiga): arrasta o cabo deslizado ate a ponta da espiga (0% -> 25%)
		const double slideMaxLx = hb::m::Min(handleLen * 0.86, 0.58);
		const double dragStart = hb::m::Clamp(guardLx - handleLen - slideMaxLx * 0.36, -1.36, -0.76);
		const double dragTarget = hb::m::Clamp(dragStart + hb::m::Clamp(handleLen * 0.46, 0.24, 0.38), dragStart + 0.22, guardLx - 0.18);
		m_viseSteps[1].offsetX = dragStart;
		m_viseSteps[1].offsetY = 0.0;
		m_viseSteps[1].spanX = dragTarget;
		m_viseSteps[1].spanY = 0.0;

		// Passo 2 (Martelar cabo ate a guarda): acompanha o pomo do cabo de 25% ate 100% encostado na guarda
		const double pomoStart = hb::m::Clamp(guardLx - handleLen * 0.78 - slideMaxLx * 0.42, -1.28, -0.68);
		const double pomoEnd = hb::m::Clamp(guardLx - handleLen * 0.62, pomoStart + 0.18, guardLx - 0.14);
		m_viseSteps[2].offsetX = pomoStart;
		m_viseSteps[2].offsetY = 0.0;
		m_viseSteps[2].spanX = pomoEnd - pomoStart;
		m_viseSteps[2].spanY = 0.0;

		// Passo 3 (Cravar 2 rebites no cabo): centralizados em ~32% e ~72% do comprimento do cabo assentado
		m_viseSteps[3].offsetX = guardLx - handleLen * 0.52;
		m_viseSteps[3].offsetY = 0.0;
		m_viseSteps[3].spanX = hb::m::Clamp(handleLen * 0.22, 0.10, 0.25);
		m_viseSteps[3].spanY = 0.0;
	}

	const ViseStepSpec& ForgeSim::CurrentViseStep() const
	{
		const int idx = (m_viseStepsDone >= 0 && m_viseStepsDone < m_viseStepsRequired) ? m_viseStepsDone : (m_viseStepsRequired > 0 ? m_viseStepsRequired - 1 : 0);
		return m_viseSteps[idx];
	}

	const ViseStepSpec& ForgeSim::ViseStep(int a_index) const
	{
		const int maxIdx = (m_viseStepsRequired > 0) ? (m_viseStepsRequired - 1) : 0;
		const int idx = (a_index < 0) ? 0 : ((a_index > maxIdx) ? maxIdx : a_index);
		return m_viseSteps[idx];
	}

	double ForgeSim::ViseLo() const
	{
		return CurrentViseStep().zoneLo;
	}

	double ForgeSim::ViseHi() const
	{
		return CurrentViseStep().zoneHi;
	}

	double ForgeSim::ArmorPolishProgress() const
	{
		if (m_spec.craftMode != CraftMode::SmeltArmor && m_spec.craftMode != CraftMode::WeaponForge) {
			return 0.0;
		}
		if (m_stage == Stage::Finished) {
			return m_viseStepsDone >= 1 ? 1.0 : 0.0;
		}
		if (m_stage != Stage::FinishVise || m_loc != PieceLocation::Vise) {
			return 0.0;
		}
		if (m_viseStepsDone >= 1) {
			return 1.0;
		}
		return (CurrentViseStep().gesture == ViseGesture::Polish) ? m_viseStepProgress : 0.0;
	}

	bool ForgeSim::HasCompletedViseGesture(ViseGesture a_gesture) const
	{
		for (int i = 0; i < m_viseStepsDone && i < m_viseStepsRequired; ++i) {
			if (m_viseSteps[i].gesture == a_gesture) {
				return true;
			}
		}
		return false;
	}

	void ForgeSim::ViseStepRivetPinPos(int a_stepIdx, int a_pinIdx, double& a_outX, double& a_outY) const
	{
		const auto& s = ViseStep(a_stepIdx);
		if (s.customPinCount > 0) {
			const int k = (a_pinIdx >= 0) ? (a_pinIdx % s.customPinCount) : 0;
			a_outX = s.customPinX[k];
			a_outY = s.customPinY[k];
			return;
		}
		if (s.kind == ViseActionKind::Clamp && m_spec.ironDaggerHandleProto) {
			// Acompanha dinamicamente o topo do pomo do cabo conforme ele desce pela espiga a cada martelada!
			const double frac = (s.repsRequired > 0)
				? hb::m::Clamp(static_cast<double>(a_pinIdx) / static_cast<double>(s.repsRequired), 0.0, 1.0)
				: 0.0;
			a_outX = s.offsetX + s.spanX * frac;
			a_outY = s.offsetY;
			return;
		}
		if (s.repsRequired == 4) {
			static constexpr double kOx[4] = { 0.0, 1.0, 0.0, -1.0 };
			static constexpr double kOy[4] = { 1.0, 0.0, -1.0, 0.0 };
			a_outX = s.offsetX + kOx[a_pinIdx % 4] * s.spanX;
			a_outY = s.offsetY + kOy[a_pinIdx % 4] * s.spanY;
			return;
		}
		if (s.repsRequired == 3) {
			static constexpr double kOx[3] = { -1.0, 0.0, 1.0 };
			static constexpr double kOy[3] = { 0.35, -0.45, 0.35 };
			a_outX = s.offsetX + kOx[a_pinIdx % 3] * s.spanX;
			a_outY = s.offsetY + kOy[a_pinIdx % 3] * s.spanY;
			return;
		}
		a_outX = s.offsetX + ((a_pinIdx % 2 == 0) ? -s.spanX : s.spanX);
		a_outY = s.offsetY + ((a_pinIdx % 2 == 0) ? -s.spanY : s.spanY);
	}

	void ForgeSim::ViseRivetPinPos(int a_idx, double& a_outX, double& a_outY) const
	{
		const int curIdx = (m_viseStepsDone >= 0 && m_viseStepsDone < m_viseStepsRequired)
			? m_viseStepsDone
			: (m_viseStepsRequired > 0 ? m_viseStepsRequired - 1 : 0);
		ViseStepRivetPinPos(curIdx, a_idx, a_outX, a_outY);
	}

	double ForgeSim::ViseGuideX() const
	{
		const auto& s = CurrentViseStep();
		switch (s.gesture) {
		case ViseGesture::Wrap: {
			// Avanca cada volta da esquerda para a direita ao longo do cabo horizontal!
			const double frac = s.repsRequired > 1 ? (static_cast<double>(m_viseSubIdx) / (s.repsRequired - 1)) : 0.5;
			return s.offsetX + (frac - 0.5) * (s.spanX * 1.6);
		}
		case ViseGesture::Sharpen:
		case ViseGesture::GrindWheel:
			return s.offsetX + s.spanX * m_viseDirSign;
		case ViseGesture::Rivet: {
			double rx = s.offsetX, ry = s.offsetY;
			ViseRivetPinPos(m_viseSubIdx, rx, ry);
			return rx;
		}
		case ViseGesture::Tension:
			return m_viseDragging ? s.spanX : s.offsetX;
		case ViseGesture::TraceRim:
			return s.offsetX + hb::m::Cos(m_viseAccum) * s.spanX;
		case ViseGesture::Polish:
			return s.offsetX + hb::m::Cos(m_elapsed * 2.2) * (s.spanX * 0.45);
		default: // Twist
			return s.offsetX + hb::m::Cos(m_viseAccum) * s.spanX;
		}
	}

	double ForgeSim::ViseGuideY() const
	{
		const auto& s = CurrentViseStep();
		switch (s.gesture) {
		case ViseGesture::Wrap:
			// Zigue-zague vertical (cima <-> baixo) cruzando o cabo horizontal!
			return s.offsetY + s.spanY * 0.72 * m_viseDirSign;
		case ViseGesture::Sharpen:
		case ViseGesture::GrindWheel:
			return s.offsetY + s.spanY * m_viseDirSign;
		case ViseGesture::Rivet: {
			double rx = s.offsetX, ry = s.offsetY;
			ViseRivetPinPos(m_viseSubIdx, rx, ry);
			return ry;
		}
		case ViseGesture::Tension:
			return m_viseDragging ? s.spanY : s.offsetY;
		case ViseGesture::TraceRim:
			return s.offsetY + hb::m::Sin(m_viseAccum) * s.spanY;
		case ViseGesture::Polish:
			return s.offsetY + hb::m::Sin(m_elapsed * 1.7) * (s.spanY * 0.45);
		default: // Twist
			return s.offsetY + hb::m::Sin(m_viseAccum) * s.spanY;
		}
	}

	const char* ForgeSim::ViseStageLabel() const
	{
		switch (m_spec.craftMode) {
		case CraftMode::SmeltArmor:
			return "6. Polir, rebitar e prender fivelas";
		case CraftMode::SmeltShield:
			return "6. Umbo, aro e alça na bancada";
		case CraftMode::SmeltKit:
			return "6. Montagem e calibração na morsa";
		default:
			if (m_spec.ironDaggerHandleProto) {
				return "5. Polir, montar cabo e afiar";
			}
			if (m_spec.weaponShape == WeaponShape::Mace || m_spec.weaponShape == WeaponShape::Warhammer) {
				return "5. Polir e enrolar couro no cabo";
			}
			if (m_spec.weaponShape == WeaponShape::Crossbow) {
				return "5. Polir, arco, corda e trilho";
			}
			return "5. Polir, couro e afiação";
		}
	}

	StepEvents ForgeSim::Step(double a_dt)
	{
		StepEvents ev{};
		if (m_stage == Stage::Finished) {
			return ev;
		}

		const double dt = hb::m::Clamp(a_dt, 0.0, 0.05);
		m_elapsed += dt;

		// Movimento suave e natural do fole (sem spam de cliques!):
		// Ao segurar a corda (ou clicar), a corda desce suavemente (~0.8s) soprando ar continuo;
		// ao chegar no fundo ou soltar, retorna suavemente (~0.85s) abrindo o fole novamente!
		if (m_bellowsPulling || m_bellowsAutoStroke) {
			const double prev = m_bellowsAnim;
			m_bellowsAnim = hb::m::Min(1.0, m_bellowsAnim + dt * 1.30);
			if (HasCoal() && m_bellowsAnim > prev) {
				m_air = hb::m::Clamp(m_air + (m_bellowsAnim - prev) * 0.36, 0.0, 1.0);
			}
			if (m_bellowsAnim >= 0.999) {
				m_bellowsAutoStroke = false;
				// Se o jogador continuar segurando a corda, faz um ciclo natural lento de soltar e puxar de novo!
				if (m_bellowsPulling) {
					m_bellowsPulling = false;
				}
			}
		} else if (m_bellowsAnim > 0.0) {
			m_bellowsAnim = hb::m::Max(0.0, m_bellowsAnim - dt * 1.15);
		}

		// === Consumo progressivo de carvão em forjas longas (ativo em TODOS os modos — queima perceptivel!) ===
		if (m_spec.requireCoal && !NeedsCoal() && m_forgeTemp > 0.32) {
			const double burnRate = 0.0085 + 0.015 * m_air;
			m_coalFuel = hb::m::Max(0.0, m_coalFuel - burnRate * dt);
			if (m_coalFuel < 0.24 && !m_coalWarned) {
				m_coalWarned = true;
				ev.coalLowWarning = true;
			}
		}

		// Dinâmica da fornalha (esquerda): começa fria em 0% e permite aquecer até 100% em todos os modos —
		// se passar da faixa ideal, o jogador assume o risco real de superaquecer e oxidar o metal!
		m_air = hb::m::Max(0.0, m_air - dt * 0.18);
		const double fuelFactor = m_spec.requireCoal ? hb::m::Clamp(m_coalFuel * 2.8, 0.0, 1.0) : 1.0;
		const double ambient = (m_forgeHeated && fuelFactor > 0.15) ? (0.42 * fuelFactor) : 0.0;
		const double heatGain = HasCoal() ? (m_air * 0.265 * (0.35 + 0.65 * fuelFactor)) : 0.0;
		const double heatLoss = (m_forgeTemp - ambient) * (m_forgeHeated ? 0.075 : 0.11);
		m_forgeTemp = hb::m::Clamp(m_forgeTemp + (heatGain - heatLoss) * dt, 0.0, 1.0);
		if (IsSmeltMode() && HasCoal() && m_forgeTemp >= 0.48) {
			m_forgeHeated = true;
		}

		// Dinâmica da Fundição / Smelter (direita): inicia sempre em 0% e calibrada para ~5 pás chegarem ao verde (~72%) sem overshoot!
		m_smelterAir = hb::m::Max(0.0, m_smelterAir - dt * 0.22);
		const double smelterAmb = (m_smelterStoked && IsSmeltMode()) ? 0.28 : 0.0;
		const double smelterGain = m_smelterAir * 0.28;
		const double smelterLoss = (m_smelterTemp - smelterAmb) * 0.050;
		m_smelterTemp = hb::m::Clamp(m_smelterTemp + (smelterGain - smelterLoss) * dt, 0.0, 1.0);

		// Etapa 1 (Armas): Aquecer a fornalha (passar do verde PAUSA o estabilizar!)
		m_overheating = false;
		if (m_stage == Stage::HeatForge) {
			if (m_forgeTemp >= m_heatLo && m_forgeTemp <= m_heatHi) {
				m_heatHold += dt;
			} else if (m_forgeTemp > m_heatHi) {
				// Superaquecida: pausa o progresso e avisa!
				m_overheating = true;
			} else {
				m_heatHold = hb::m::Max(0.0, m_heatHold - dt * 0.25);
			}
			m_heatProgress = hb::m::Clamp(m_heatHold / m_heatHoldTarget, 0.0, 1.0);
			if (m_heatProgress >= 1.0) {
				m_forgeHeated = true;
				m_stage = Stage::HeatMetal;
				ev.forgeHeatedNow = true;
			}
		}

		// Dinâmica térmica da peça conforme onde ela está
		if (m_loc == PieceLocation::Coals) {
			const double diff = m_forgeTemp - m_metalTemp;
			// Reaquecimento agil durante a etapa de martelar (~3-4s com fornalha quente) para manter o ritmo gostoso!
			const double heatRate = (m_stage == Stage::ShapeMetal) ? (m_metalHeatRate * 1.65) : m_metalHeatRate;
			const double rate = diff >= 0.0 ? heatRate : 0.11;
			m_metalTemp = hb::m::Clamp(m_metalTemp + diff * rate * dt, 0.10, 1.0);

			// Penalidade de superaquecimento: passar do verde do metal (ou fornalha excessivamente quente) pausa incandescencia e oxida!
			const bool critTemp = (m_metalTemp >= m_burnTemp);
			const bool overTemp = (m_metalTemp > m_metalWorkHi) || (m_forgeTemp > m_metalWorkHi + 0.06 && m_metalTemp >= m_metalWorkLo);
			if (critTemp) {
				m_overheating = true;
				m_burnTime += dt * 1.15;
				m_integrity = hb::m::Max(0.25, m_integrity - 0.075 * dt);
				if (m_burnTime >= m_burnLimit) {
					ev.burnedMetal = true;
					FinishFail("Metal queimado nas brasas");
					return ev;
				}
			} else if (overTemp) {
				m_overheating = true;
				m_burnTime += dt * 0.38;
				m_integrity = hb::m::Max(0.35, m_integrity - 0.030 * dt);
				if (m_burnTime >= m_burnLimit) {
					ev.burnedMetal = true;
					FinishFail("Metal oxidado e queimado por excesso de calor");
					return ev;
				}
			} else {
				m_burnTime = hb::m::Max(0.0, m_burnTime - dt * 0.65);
			}

			if (m_stage == Stage::HeatMetal && AllIngotsLoaded()) {
				// Incandescencia SO progride limpo dentro da faixa verde (sem superaquecer!)
				if (m_metalTemp >= m_metalWorkLo && m_metalTemp <= m_metalWorkHi && !overTemp) {
					const bool wasReady = m_soakProgress >= 1.0;
					m_soakTime += dt;
					m_soakProgress = hb::m::Clamp(m_soakTime / m_soakTarget, 0.0, 1.0);
					if (!wasReady && m_soakProgress >= 1.0) {
						ev.metalReadyNow = true;
					}
				}
			}
		} else if (m_loc == PieceLocation::Smelter) {
			// Fundindo os lingotes na Fundicao (Smelter)
			const double diff = m_smelterTemp - m_metalTemp;
			const double heatRate = (m_stage == Stage::ShapeMetal) ? (m_metalHeatRate * 1.35) : (m_metalHeatRate * 1.15);
			const double rate = diff >= 0.0 ? heatRate : 0.10;
			m_metalTemp = hb::m::Clamp(m_metalTemp + diff * rate * dt, 0.12, 1.0);

			// Penalidade de superaquecimento na Fundicao: acima do verde pausa a Fusao, gera escoria (perde integridade) e queima!
			const bool critTemp = (m_metalTemp >= m_burnTemp);
			const bool overTemp = (m_metalTemp > m_metalWorkHi) || (m_smelterTemp > m_metalWorkHi + 0.02 && m_metalTemp >= m_metalWorkLo);
			if (critTemp) {
				m_overheating = true;
				m_burnTime += dt * 1.15;
				m_integrity = hb::m::Max(0.25, m_integrity - 0.075 * dt);
				if (m_burnTime >= m_burnLimit) {
					ev.burnedMetal = true;
					FinishFail("Metal superaquecido na fundição");
					return ev;
				}
			} else if (overTemp) {
				m_overheating = true;
				m_burnTime += dt * 0.38;
				m_integrity = hb::m::Max(0.35, m_integrity - 0.032 * dt);
				if (m_burnTime >= m_burnLimit) {
					ev.burnedMetal = true;
					FinishFail("Metal oxidado por excesso de calor na fundição");
					return ev;
				}
			} else {
				m_burnTime = hb::m::Max(0.0, m_burnTime - dt * 0.65);
			}

			if (m_stage == Stage::HeatMetal && IsSmeltMode() && AllIngotsLoaded()) {
				// Fusao SO progride dentro da faixa verde (passar do verde pausa a fusao e gera escoria!)
				if (m_metalTemp >= m_metalWorkLo && m_metalTemp <= m_metalWorkHi && !overTemp) {
					const bool wasReady = m_soakProgress >= 1.0;
					m_soakTime += dt;
					m_soakProgress = hb::m::Clamp(m_soakTime / (m_soakTarget * 0.85), 0.0, 1.0);
					if (!wasReady && m_soakProgress >= 1.0) {
						m_stage = Stage::CastMold;
						m_loc = PieceLocation::Crucible;
						ev.metalReadyNow = true;
					}
				}
			}
		} else if (m_loc == PieceLocation::Crucible) {
			// Metal liquido no cadinho mantem calor alto perto da Fundicao
			m_metalTemp = hb::m::Max(m_metalWorkLo, m_metalTemp - 0.008 * dt);
			m_burnTime = hb::m::Max(0.0, m_burnTime - dt * 1.0);
			// Despejo gradual no molde enquanto o jogador inclina o cadinho (~4.8s)
			if (m_stage == Stage::CastMold && m_pouring) {
				m_pourProgress = hb::m::Clamp(m_pourProgress + dt * 0.21, 0.0, 1.0);
				if (m_pourProgress >= 1.0) {
					m_pouring = false;
					if (PourIntoMold()) {
						ev.pourCompletedNow = true;
					}
				}
			}
		} else if (m_loc == PieceLocation::Mold) {
			// Solidificacao realista dentro do molde: esfria suavemente ate rubro/vermelho-escuro (logo abaixo de m_metalColdMin),
			// exigindo levar a peca ainda vermelha de quente para a fornalha antes de martelar na bigorna!
			const bool wasSolid = m_moldSolidProgress >= 1.0;
			m_moldSolidTime += dt;
			m_moldSolidProgress = hb::m::Clamp(m_moldSolidTime / m_moldSolidTarget, 0.0, 1.0);
			const double endTemp = hb::m::Max(0.32, m_metalColdMin - 0.015);
			const double coolRate = (0.96 - endTemp) / m_moldSolidTarget;
			m_metalTemp = hb::m::Max(endTemp, m_metalTemp - coolRate * dt);
			if (m_moldSolidProgress >= 1.0) {
				m_metalTemp = hb::m::Min(m_metalTemp, endTemp);
			}
			if (!wasSolid && m_moldSolidProgress >= 1.0) {
				ev.moldSolidNow = true;
			}
		} else if (m_loc == PieceLocation::Anvil) {
			m_metalTemp = hb::m::Max(0.02, m_metalTemp - m_anvilCoolRate * dt);
			m_burnTime = hb::m::Max(0.0, m_burnTime - dt * 1.2);
		} else if (m_loc == PieceLocation::Rack || m_loc == PieceLocation::Chest || m_loc == PieceLocation::Vise) {
			m_metalTemp = hb::m::Max(0.0, m_metalTemp - 0.035 * dt);
		} else if (m_loc == PieceLocation::Quench) {
			if (m_submerged) {
				m_metalTemp = hb::m::Max(0.0, m_metalTemp - 0.34 * dt);
				m_quenchProgress += m_quenchFillRate * dt;
				ev.steamBurst = true;
				if (m_quenchProgress > 1.04) {
					ev.quenchOverheatedFail = true;
					FinishFail("Choque térmico na têmpera");
					return ev;
				}
			} else {
				m_metalTemp = hb::m::Max(0.0, m_metalTemp - 0.03 * dt);
			}
		}

		// Carga oscilante do martelo na bigorna
		if (m_stage == Stage::ShapeMetal && m_loc == PieceLocation::Anvil && m_chargingHammer) {
			m_hammerCharge += m_hammerChargeDir * m_hammerChargeSpeed * dt;
			if (m_hammerCharge >= 1.0) {
				m_hammerCharge = 1.0;
				m_hammerChargeDir = -1;
			} else if (m_hammerCharge <= 0.0) {
				m_hammerCharge = 0.0;
				m_hammerChargeDir = 1;
			}
		}

		// Morsa / Rebolo: atualiza anel pulsante de ritmo (Rivet), inercia da roda giratoria e cooldown
		if (m_stage == Stage::FinishVise && m_loc == PieceLocation::Vise) {
			if (m_viseErrCooldown > 0.0) {
				m_viseErrCooldown = hb::m::Max(0.0, m_viseErrCooldown - dt);
			}
			// Inercia e giro da roda de amolar (Rebolo estilo KCD2): desacelera mais rapido + atrito forte ao pressionar a lamina!
			if (m_wheelPedalAnim > 0.0) {
				m_wheelPedalAnim = hb::m::Max(0.0, m_wheelPedalAnim - dt * 4.6);
			}
			if (m_wheelSpeed > 0.0) {
				m_wheelAngle += m_wheelSpeed * 10.5 * dt;
				const double drag = m_viseDragging ? 0.50 : 0.25;
				m_wheelSpeed = hb::m::Max(0.0, m_wheelSpeed - drag * dt);
			}
			if (!m_viseDragging) {
				m_wheelBurnHold = hb::m::Max(0.0, m_wheelBurnHold - dt * 2.5);
				m_wheelOverheat = false;
			}
			const auto& vs = CurrentViseStep();
			if (vs.gesture == ViseGesture::Rivet) {
				m_viseRingPhase += vs.chargeSpeed * 0.72 * dt;
				if (m_viseRingPhase >= 1.08) {
					m_viseRingPhase = 0.0;
				}
			}
			if (m_chargingVise) {
				m_viseCharge += m_viseChargeDir * vs.chargeSpeed * dt;
				if (m_viseCharge >= 1.0) {
					m_viseCharge = 1.0;
					m_viseChargeDir = -1;
				} else if (m_viseCharge <= 0.0) {
					m_viseCharge = 0.0;
					m_viseChargeDir = 1;
				}
			}
		}

		return ev;
	}

	bool ForgeSim::AddCoal()
	{
		if (m_stage == Stage::Finished) {
			return false;
		}
		if (NeedsCoal()) {
			++m_coalAdded;
			m_coalFuel = hb::m::Clamp(m_coalFuel + 0.15, 0.0, 1.0);
			m_coalWarned = false;
			// Temperatura permanece em 0% na fase inicial — so sobe ao puxar o fole!
			return true;
		}
		// Sempre permite jogar carvao na fornalha enquanto o minigame estiver ativo (+15% por pedaco)
		m_coalFuel = hb::m::Clamp(m_coalFuel + 0.15, 0.0, 1.0);
		m_coalWarned = false;
		return true;
	}

	bool ForgeSim::TakeIngotFromChest()
	{
		if (m_stage == Stage::Finished || m_loc != PieceLocation::Chest) {
			return false;
		}
		m_loc = PieceLocation::Rack;
		return true;
	}

	bool ForgeSim::PumpBellows(double a_strength)
	{
		if (m_stage == Stage::Finished) {
			return false;
		}
		// So permite iniciar nova puxada quando a animacao anterior do fole tiver terminado por completo!
		if (!CanPullBellows() || !HasCoal()) {
			return false;
		}
		m_bellowsAutoStroke = true;
		const double s = hb::m::Clamp(a_strength, 0.25, 1.5);
		m_air = hb::m::Clamp(m_air + 0.20 * s, 0.0, 1.0);
		return true;
	}

	void ForgeSim::SetBellowsPulling(bool a_pulling)
	{
		if (m_stage == Stage::Finished) {
			m_bellowsPulling = false;
			return;
		}
		if (a_pulling) {
			// So permite nova puxada quando a animacao anterior do fole terminou por completo (voltou ao repouso)
			if (CanPullBellows()) {
				m_bellowsPulling = true;
			}
		} else {
			m_bellowsPulling = false;
		}
	}

	bool ForgeSim::PlaceInCoals()
	{
		if (m_stage == Stage::Finished || m_stage == Stage::Quench || m_stage == Stage::FinishVise) {
			return false;
		}
		// Desenformar direto do molde para as brasas da fornalha (para reaquecer a peca vermelha antes da bigorna!)
		if (m_stage == Stage::CastMold && MoldReadyToUnmold()) {
			m_stage = Stage::ShapeMetal;
			m_loc = PieceLocation::Coals;
			return true;
		}
		// Em HeatMetal (armas), so permite colocar lingotes nas brasas DEPOIS de aquecer a fornalha!
		if (m_stage == Stage::HeatForge) {
			return false;
		}
		if (m_stage == Stage::HeatMetal && !IsSmeltMode()) {
			if (!AllIngotsLoaded()) {
				++m_ingotsLoaded;
				m_chargingHammer = false;
				m_hammerCharge = 0.0;
				if (!AllIngotsLoaded() && m_spec.ingotInChest) {
					// Ainda faltam lingotes no bau: volta pro bau para buscar o proximo!
					m_loc = PieceLocation::Chest;
				} else {
					m_loc = PieceLocation::Coals;
				}
				return true;
			}
			if (m_loc == PieceLocation::Coals) {
				return false;
			}
			m_loc = PieceLocation::Coals;
			return true;
		}
		if (m_loc == PieceLocation::Coals) {
			return false;
		}
		if (m_stage == Stage::ShapeMetal && m_loc == PieceLocation::Anvil) {
			++m_reheatCount;
		}
		m_chargingHammer = false;
		m_hammerCharge = 0.0;
		m_loc = PieceLocation::Coals;
		return true;
	}

	bool ForgeSim::LoadIngotToSmelter()
	{
		if (m_stage == Stage::Finished) {
			return false;
		}
		if (m_stage == Stage::HeatMetal && IsSmeltMode()) {
			if (!AllIngotsLoaded()) {
				++m_ingotsLoaded;
				if (!AllIngotsLoaded() && m_spec.ingotInChest) {
					m_loc = PieceLocation::Chest;
				} else {
					m_loc = PieceLocation::Smelter;
				}
				return true;
			}
			if (m_loc != PieceLocation::Smelter) {
				m_loc = PieceLocation::Smelter;
				return true;
			}
			return false;
		}
		// Desenformar direto do molde para a Fundicao
		if (m_stage == Stage::CastMold && IsSmeltMode() && MoldReadyToUnmold()) {
			m_stage = Stage::ShapeMetal;
			m_loc = PieceLocation::Smelter;
			return true;
		}
		// Permite reaquecer a peca fundida na Fundicao durante ShapeMetal!
		if (m_stage == Stage::ShapeMetal && IsSmeltMode() && m_loc == PieceLocation::Anvil) {
			++m_reheatCount;
			m_chargingHammer = false;
			m_hammerCharge = 0.0;
			m_loc = PieceLocation::Smelter;
			return true;
		}
		return false;
	}

	bool ForgeSim::StokeSmelter(double a_strength)
	{
		if (m_stage == Stage::Finished) {
			return false;
		}
		m_smelterStoked = true;
		const double s = hb::m::Clamp(a_strength, 0.25, 1.5);
		m_smelterAir = hb::m::Clamp(m_smelterAir + 0.36 * s, 0.0, 1.0);
		m_smelterTemp = hb::m::Clamp(m_smelterTemp + 0.055 * s, 0.0, 1.0);
		return true;
	}

	void ForgeSim::SetPouring(bool a_pouring)
	{
		if (m_stage != Stage::CastMold || m_loc != PieceLocation::Crucible) {
			m_pouring = false;
			return;
		}
		m_pouring = a_pouring;
	}

	bool ForgeSim::PourIntoMold()
	{
		if (m_stage != Stage::CastMold || m_loc != PieceLocation::Crucible) {
			return false;
		}
		m_pouring = false;
		m_pourProgress = 1.0;
		m_loc = PieceLocation::Mold;
		m_moldSolidTime = 0.0;
		m_moldSolidProgress = 0.0;
		m_metalTemp = hb::m::Max(m_metalTemp, 0.88);
		return true;
	}

	bool ForgeSim::MoveToAnvil()
	{
		if (m_stage == Stage::Finished) {
			return false;
		}
		if (m_stage == Stage::HeatMetal && !IsSmeltMode()) {
			if (!MetalReadyForAnvil()) {
				return false;
			}
			m_stage = Stage::ShapeMetal;
			m_loc = PieceLocation::Anvil;
			return true;
		}
		if (m_stage == Stage::CastMold && MoldReadyToUnmold()) {
			m_stage = Stage::ShapeMetal;
			m_loc = PieceLocation::Anvil;
			return true;
		}
		if (m_stage == Stage::ShapeMetal && (m_loc == PieceLocation::Coals || m_loc == PieceLocation::Smelter)) {
			if (m_metalTemp < m_metalColdMin + 0.08) {
				return false;
			}
			m_loc = PieceLocation::Anvil;
			return true;
		}
		return false;
	}

	bool ForgeSim::MoveToQuench()
	{
		if (m_stage != Stage::ShapeMetal || m_strikesDone < m_targetCount) {
			return false;
		}
		m_chargingHammer = false;
		m_hammerCharge = 0.0;
		m_stage = Stage::Quench;
		m_loc = PieceLocation::Quench;
		m_submerged = false;
		m_quenchProgress = 0.0;
		m_quenchDips = 0;
		return true;
	}

	bool ForgeSim::MoveToVise()
	{
		if (m_stage != Stage::FinishVise || m_loc == PieceLocation::Vise) {
			return false;
		}
		m_loc = PieceLocation::Vise;
		m_chargingVise = false;
		m_viseCharge = 0.0;
		ResetViseSubState();
		return true;
	}

	void ForgeSim::BeginHammerCharge()
	{
		if (m_stage != Stage::ShapeMetal || m_loc != PieceLocation::Anvil || m_strikesDone >= m_targetCount) {
			return;
		}
		m_chargingHammer = true;
		m_hammerCharge = 0.05;
		m_hammerChargeDir = 1;
	}

	void ForgeSim::CancelHammerCharge()
	{
		m_chargingHammer = false;
		m_hammerCharge = 0.0;
		m_hammerChargeDir = 1;
	}

	StrikeFeedback ForgeSim::ReleaseHammerStrike(double a_normX, double a_normY)
	{
		if (m_stage != Stage::ShapeMetal || m_loc != PieceLocation::Anvil || !m_chargingHammer) {
			return StrikeFeedback::None;
		}
		const double force = m_hammerCharge;
		m_chargingHammer = false;
		m_hammerCharge = 0.0;
		m_hammerChargeDir = 1;

		if (m_activeTarget < 0 || m_activeTarget >= m_targetCount) {
			return StrikeFeedback::None;
		}

		++m_totalStrikes;

		if (m_metalTemp < m_metalColdMin) {
			m_integrity = hb::m::Max(0.0, m_integrity - 0.28);
			if (m_integrity <= 0.001) {
				FinishFail("Peça rachada por martelar metal frio");
				return StrikeFeedback::Cracked;
			}
			return StrikeFeedback::ColdMetal;
		}

		StrikeTarget& tg = m_targets[m_activeTarget];
		const double  dx = a_normX - tg.offsetX;
		const double  dy = a_normY - tg.offsetY;
		const double  dist = hb::m::Sqrt(dx * dx + dy * dy);

		if (dist > tg.radius) {
			m_integrity = hb::m::Max(0.0, m_integrity - 0.16);
			if (m_integrity <= 0.001) {
				FinishFail("Peça deformada na bigorna");
				return StrikeFeedback::Cracked;
			}
			return StrikeFeedback::Miss;
		}

		if (force < tg.forceLo) {
			m_integrity = hb::m::Max(0.0, m_integrity - 0.08);
			if (m_integrity <= 0.001) {
				FinishFail("Peça rachada na bigorna");
				return StrikeFeedback::Cracked;
			}
			return StrikeFeedback::Weak;
		}

		if (force > tg.forceHi) {
			m_integrity = hb::m::Max(0.0, m_integrity - 0.24);
			if (m_integrity <= 0.001) {
				FinishFail("Peça rachada por golpe excessivo");
				return StrikeFeedback::Cracked;
			}
			return StrikeFeedback::TooHard;
		}

		tg.done = true;
		++m_strikesDone;
		++m_goodStrikes;
		++m_activeTarget;
		if (m_spec.weaponShape != WeaponShape::Generic) {
			m_metalTemp = hb::m::Max(0.18, m_metalTemp - m_strikeCoolDrop);
		}
		return StrikeFeedback::Good;
	}

	void ForgeSim::SetQuenching(bool a_submerged)
	{
		if (m_stage != Stage::Quench || m_loc != PieceLocation::Quench) {
			return;
		}
		m_submerged = a_submerged;
	}

	QuenchFeedback ForgeSim::ReleaseQuench()
	{
		if (m_stage != Stage::Quench || m_loc != PieceLocation::Quench || !m_submerged) {
			return QuenchFeedback::None;
		}
		m_submerged = false;
		++m_quenchDips;

		if (m_quenchProgress >= m_quenchLo && m_quenchProgress <= m_quenchHi) {
			if (m_spec.requireViseFinish) {
				m_stage = Stage::FinishVise;
				// Peça continua pronta no barril para levar a morsa (ou pode clicar/arrastar ate a morsa!)
				return QuenchFeedback::Success;
			}
			FinishSuccess();
			return QuenchFeedback::Success;
		}

		if (m_quenchProgress > m_quenchHi) {
			FinishFail("Choque térmico na têmpera");
			return QuenchFeedback::Cracked;
		}

		if (m_quenchDips >= m_maxQuenchDips) {
			FinishFail("Têmpera insuficiente e irregular");
			return QuenchFeedback::Cracked;
		}

		return QuenchFeedback::NeedMore;
	}

	void ForgeSim::BeginViseCharge()
	{
		if (m_stage != Stage::FinishVise || m_loc != PieceLocation::Vise || m_viseStepsDone >= m_viseStepsRequired) {
			return;
		}
		m_chargingVise = true;
		m_viseCharge = 0.05;
		m_viseChargeDir = 1;
	}

	void ForgeSim::CancelViseCharge()
	{
		m_chargingVise = false;
		m_viseCharge = 0.0;
		m_viseChargeDir = 1;
	}

	ViseFeedback ForgeSim::ReleaseViseAction()
	{
		if (m_stage != Stage::FinishVise || m_loc != PieceLocation::Vise || !m_chargingVise) {
			return ViseFeedback::None;
		}
		const double val = m_viseCharge;
		m_chargingVise = false;
		m_viseCharge = 0.0;
		m_viseChargeDir = 1;

		const double lo = ViseLo();
		const double hi = ViseHi();
		if (val < lo) {
			return ViseFeedback::Weak;
		}
		if (val > hi) {
			m_integrity = hb::m::Max(0.0, m_integrity - 0.25);
			if (m_integrity <= 0.001) {
				FinishFail("Acabamento danificado na morsa");
				return ViseFeedback::Broken;
			}
			return ViseFeedback::TooHard;
		}

		AdvanceViseStep();
		return ViseFeedback::Good;
	}

	void ForgeSim::PedalGrindWheel(double a_strength)
	{
		if (m_stage != Stage::FinishVise || m_loc != PieceLocation::Vise) {
			return;
		}
		const double s = hb::m::Clamp(a_strength, 0.2, 1.5);
		// Impulso mais curto por pisada: exige apertar [ESPACO] com frequencia ritmada para manter na faixa verde!
		m_wheelSpeed = hb::m::Clamp(m_wheelSpeed + 0.19 * s, 0.0, 1.0);
		m_wheelPedalAnim = 1.0;
	}

	ViseFeedback ForgeSim::UpdateVisePointer(
		double a_localX,
		double a_localY,
		bool   a_down,
		bool   a_justPressed,
		bool   a_justReleased,
		double a_dt)
	{
		if (m_stage != Stage::FinishVise || m_loc != PieceLocation::Vise || m_viseStepsDone >= m_viseStepsRequired) {
			return ViseFeedback::None;
		}

		const auto&  s = CurrentViseStep();
		const double dt = hb::m::Clamp(a_dt, 0.001, 0.05);
		const double prevX = m_viseLastX;
		const double prevY = m_viseLastY;
		m_viseLastX = a_localX;
		m_viseLastY = a_localY;

		const auto applyMistake = [&](double a_dmg) -> ViseFeedback {
			m_viseErrCooldown = 0.55;
			m_integrity = hb::m::Max(0.0, m_integrity - a_dmg);
			if (m_integrity <= 0.001) {
				FinishFail("Acabamento danificado na morsa");
				return ViseFeedback::Broken;
			}
			return ViseFeedback::TooHard;
		};

		switch (s.gesture) {
		case ViseGesture::Twist: {
			if (!a_down) {
				m_viseHasPrevAngle = false;
				m_viseDragging = false;
				return ViseFeedback::None;
			}
			const double dx = a_localX - s.offsetX;
			const double dy = a_localY - s.offsetY;
			const double r = hb::m::Sqrt(dx * dx + dy * dy);
			if (r < 0.07 || r > 1.25) {
				m_viseHasPrevAngle = false;
				return ViseFeedback::None;
			}
			const double ang = hb::m::Atan2(dy, dx);
			m_viseDragging = true;
			if (!m_viseHasPrevAngle) {
				m_visePrevAngle = ang;
				m_viseHasPrevAngle = true;
				return ViseFeedback::None;
			}
			double da = ang - m_visePrevAngle;
			while (da > hb::m::kPi) da -= 2.0 * hb::m::kPi;
			while (da < -hb::m::kPi) da += 2.0 * hb::m::kPi;
			m_visePrevAngle = ang;

			const double prevHalfTurns = static_cast<int>(m_viseAccum / hb::m::kPi);
			m_viseAccum += hb::m::Abs(da);
			const double goal = static_cast<double>(s.repsRequired) * 2.0 * hb::m::kPi * 0.92;
			m_viseStepProgress = hb::m::Clamp(m_viseAccum / goal, 0.0, 1.0);
			if (m_viseAccum >= goal) {
				AdvanceViseStep();
				return ViseFeedback::Good;
			}
			const double nowHalfTurns = static_cast<int>(m_viseAccum / hb::m::kPi);
			if (nowHalfTurns > prevHalfTurns) {
				return ViseFeedback::Tick;
			}
			return ViseFeedback::None;
		}

		case ViseGesture::Wrap: {
			// Peca HORIZONTAL: zigue-zague vertical (Y) cruzando o cabo horizontal (X)!
			if (!a_down) {
				m_viseDragging = false;
				return ViseFeedback::None;
			}
			m_viseDragging = true;
			const double dx = hb::m::Abs(a_localX - s.offsetX);
			if (dx > s.spanX + s.tolerance * 1.65) {
				if (m_viseErrCooldown <= 0.0) {
					m_viseErrCooldown = 0.50;
					return ViseFeedback::Weak;
				}
				return ViseFeedback::None;
			}
			const double targetY = s.offsetY + s.spanY * 0.62 * m_viseDirSign;
			const bool   reached = (m_viseDirSign > 0) ? (a_localY >= targetY) : (a_localY <= targetY);
			if (reached) {
				const double spd = hb::m::Abs(a_localY - prevY) / dt;
				if (spd > 18.0 && m_viseErrCooldown <= 0.0) {
					m_viseErrCooldown = 0.45;
					return ViseFeedback::Weak;
				}
				++m_viseSubIdx;
				m_viseDirSign = -m_viseDirSign;
				m_viseStepProgress = hb::m::Clamp(static_cast<double>(m_viseSubIdx) / s.repsRequired, 0.0, 1.0);
				if (m_viseSubIdx >= s.repsRequired) {
					AdvanceViseStep();
					return ViseFeedback::Good;
				}
				return ViseFeedback::Tick;
			}
			return ViseFeedback::None;
		}

		case ViseGesture::Sharpen: {
			if (!a_down) {
				m_viseDragging = false;
				m_viseHasPrevProj = false;
				m_viseSharpenContact = 0.0;
				return ViseFeedback::None;
			}
			m_viseDragging = true;
			// Segmento do gume/trilho: P0=(ox-sx, oy-sy) ate P1=(ox+sx, oy+sy)
			const double vx = s.spanX;
			const double vy = s.spanY;
			const double lenSq = vx * vx + vy * vy;
			if (lenSq < 1e-6) {
				m_viseSharpenContact = 0.0;
				return ViseFeedback::None;
			}
			const double len = hb::m::Sqrt(lenSq);
			const double ux = vx / len;
			const double uy = vy / len;
			const double rx = a_localX - s.offsetX;
			// Machado de Batalha tem 2 laminas simetricas (+Y e -Y): aceita afiar em qualquer um dos dois gumes!
			const double effY = (m_spec.weaponShape == WeaponShape::Battleaxe) ? hb::m::Abs(a_localY) : a_localY;
			const double ry = effY - s.offsetY;
			const double tProj = (rx * ux + ry * uy) / len; // -1..+1 ao longo do gume
			const double perpDist = hb::m::Abs(rx * (-uy) + ry * ux);
			const bool   isCurvedAxe = (m_spec.weaponShape == WeaponShape::WarAxe || m_spec.weaponShape == WeaponShape::Battleaxe);
			const double edgeAccept = isCurvedAxe ? (s.tolerance * 1.75) : (s.tolerance * 1.35);
			const double edgeFail = isCurvedAxe ? (s.tolerance * 2.65) : (s.tolerance * 1.85);
			const double moveDist = hb::m::Sqrt((a_localX - prevX) * (a_localX - prevX) + (a_localY - prevY) * (a_localY - prevY));

			// Fora do gume enquanto esfrega ativamente a pedra longe da borda: arranha suavemente sem punir clique parado
			if (perpDist > edgeFail && hb::m::Abs(tProj) <= 1.28) {
				m_viseHasPrevProj = false;
				m_viseSharpenContact = 0.0;
				if (moveDist > 0.012 && m_viseErrCooldown <= 0.0) {
					m_viseErrCooldown = 0.85;
					return applyMistake(0.025);
				}
				return ViseFeedback::None;
			}

			// Dentro da faixa do gume: deslize continuo e controlado (sem esfregar igual um doido!)
			if (perpDist <= edgeAccept && hb::m::Abs(tProj) <= 1.22) {
				if (!m_viseHasPrevProj) {
					m_visePrevProj = tProj;
					m_viseHasPrevProj = true;
					m_viseSharpenContact = 0.15;
					return ViseFeedback::None;
				}
				const double deltaProj = hb::m::Abs(tProj - m_visePrevProj);
				m_visePrevProj = tProj;
				const double speed = deltaProj / dt;

				// Alterna a direcao sugerida nas pontas do gume
				if (tProj >= 0.72) m_viseDirSign = -1;
				else if (tProj <= -0.72) m_viseDirSign = 1;

				if (speed < 0.14) {
					m_viseSharpenContact = 0.0;
					return ViseFeedback::None;
				}
				if (speed > 6.5) {
					// Esfregando rapido demais: nao avanca a afiacao e avisa para passar com calma!
					m_viseSharpenContact = 0.18;
					if (m_viseErrCooldown <= 0.0) {
						m_viseErrCooldown = 0.65;
						return ViseFeedback::Weak;
					}
					return ViseFeedback::None;
				}

				// Eficiencia maxima em velocidade calma/firme (0.8..3.8); cai perto do limite
				const double paceEff = (speed <= 3.8) ? 1.0 : hb::m::Clamp(1.0 - (speed - 3.8) / 3.2, 0.20, 1.0);
				const double prevTicks = static_cast<int>(m_viseAccum / 1.9);
				m_viseAccum += deltaProj * paceEff;
				const double goal = static_cast<double>(s.repsRequired) * 2.35;
				m_viseStepProgress = hb::m::Clamp(m_viseAccum / goal, 0.0, 1.0);
				m_viseSharpenContact = hb::m::Clamp(speed / 2.2, 0.25, 1.0) * paceEff;

				if (m_viseStepProgress >= 1.0) {
					m_viseSharpenContact = 0.0;
					AdvanceViseStep();
					return ViseFeedback::Good;
				}
				const double nowTicks = static_cast<int>(m_viseAccum / 1.9);
				if (nowTicks > prevTicks) {
					return ViseFeedback::Tick;
				}
				return ViseFeedback::None;
			}

			m_viseHasPrevProj = false;
			m_viseSharpenContact = 0.0;
			return ViseFeedback::None;
		}

		case ViseGesture::Rivet: {
			if (!a_justPressed) {
				return ViseFeedback::None;
			}
			const double gx = ViseGuideX();
			const double gy = ViseGuideY();
			const double dist = hb::m::Sqrt((a_localX - gx) * (a_localX - gx) + (a_localY - gy) * (a_localY - gy));
			if (dist > s.tolerance * 1.55) {
				return ViseFeedback::None; // Clicou longe do pino: ignora sem punir
			}
			if (m_viseRingPhase >= s.zoneLo && m_viseRingPhase <= s.zoneHi) {
				++m_viseSubIdx;
				m_viseRingPhase = 0.08;
				m_viseStepProgress = hb::m::Clamp(static_cast<double>(m_viseSubIdx) / s.repsRequired, 0.0, 1.0);
				if (m_viseSubIdx >= s.repsRequired) {
					AdvanceViseStep();
					return ViseFeedback::Good;
				}
				return ViseFeedback::Tick;
			}
			return applyMistake(0.09);
		}

		case ViseGesture::Tension: {
			const double sx = s.offsetX;
			const double sy = s.offsetY;
			const double tx = s.spanX;
			const double ty = s.spanY;
			const double dx = tx - sx;
			const double dy = ty - sy;
			const double len = hb::m::Max(0.05, hb::m::Sqrt(dx * dx + dy * dy));
			const double ux = dx / len;
			const double uy = dy / len;
			const bool   isHandleFit = (s.kind == ViseActionKind::Clamp && m_spec.ironDaggerHandleProto);

			if (a_justPressed) {
				// Pegada generosa: aceita clicar na origem (sx,sy) OU ao longo da tira solta / cabo real!
				const double rx = a_localX - sx;
				const double ry = a_localY - sy;
				const double uClick = (rx * ux + ry * uy) / len;
				const double perpClick = hb::m::Abs(rx * (-uy) + ry * ux);
				const double dStart = hb::m::Sqrt(rx * rx + ry * ry);
				const bool   onLoose = isHandleFit
					? (uClick >= -0.55 && uClick <= 0.75 && perpClick <= s.tolerance * 1.75)
					: (uClick >= -0.25 && uClick <= 0.55 && perpClick <= s.tolerance * 1.35);
				if (dStart <= s.tolerance * (isHandleFit ? 2.45 : 2.15) || onLoose) {
					m_viseDragging = true;
					m_viseTensionSweet = false;
					m_viseRingPhase = isHandleFit ? hb::m::Clamp(uClick, 0.0, 0.35) : hb::m::Clamp(uClick, 0.0, 0.55);
					m_viseStepProgress = hb::m::Clamp(m_viseRingPhase, 0.0, 1.0);
					return ViseFeedback::Tick;
				}
				return ViseFeedback::None;
			}
			if (m_viseDragging && a_down) {
				const double uRaw = ((a_localX - sx) * dx + (a_localY - sy) * dy) / (len * len);
				if (isHandleFit) {
					// Encaixe de cabo na espiga: a guarda atua como batente fisico em u=1.0 (sem estourar!)
					const double u = hb::m::Clamp(uRaw, 0.0, 1.0);
					m_viseRingPhase = u;
					m_viseStepProgress = u;
					const bool seated = (u >= 0.88);
					if (seated && !m_viseTensionSweet) {
						m_viseTensionSweet = true;
						return ViseFeedback::Tick;
					}
					if (!seated && u < 0.76) {
						m_viseTensionSweet = false;
					}
					return ViseFeedback::None;
				}
				// Resistencia fisica progressiva perto/alem da fivela (o couro "pesa" antes de estourar!)
				double u = uRaw;
				if (uRaw > 0.85) {
					u = 0.85 + (uRaw - 0.85) * 0.62;
				}
				m_viseRingPhase = hb::m::Clamp(u, 0.0, 1.38);
				m_viseStepProgress = hb::m::Clamp(u, 0.0, 1.0);

				const bool inSweet = (u >= 0.82 && u <= 1.18);
				if (inSweet && !m_viseTensionSweet) {
					m_viseTensionSweet = true;
					return ViseFeedback::Tick; // Feedback tatil/sonoro exato ao encaixar na trava!
				}
				if (!inSweet && u < 0.72) {
					m_viseTensionSweet = false;
				}
				if (u > 1.32) {
					m_viseDragging = false;
					m_viseTensionSweet = false;
					m_viseRingPhase = 0.0;
					m_viseStepProgress = 0.0;
					return applyMistake(0.08);
				}
				return ViseFeedback::None;
			}
			if (a_justReleased && m_viseDragging) {
				m_viseDragging = false;
				m_viseTensionSweet = false;
				const double u = m_viseRingPhase;
				const double rx = a_localX - sx;
				const double ry = a_localY - sy;
				const double perpDist = hb::m::Abs(rx * (-uy) + ry * ux);
				const double dTarget = hb::m::Sqrt((a_localX - tx) * (a_localX - tx) + (a_localY - ty) * (a_localY - ty));
				const bool   ok = isHandleFit
					? (u >= 0.82)
					: ((u >= 0.72 && dTarget <= s.tolerance * 1.45) || (u >= 0.78 && u <= 1.24 && perpDist <= s.tolerance * 1.55));
				if (ok) {
					AdvanceViseStep();
					return ViseFeedback::Good;
				}
				m_viseRingPhase = 0.0;
				m_viseStepProgress = 0.0;
				return ViseFeedback::Weak;
			}
			return ViseFeedback::None;
		}

		case ViseGesture::TraceRim: {
			if (!a_down) {
				m_viseHasPrevAngle = false;
				m_viseDragging = false;
				return ViseFeedback::None;
			}
			const double dx = a_localX - s.offsetX;
			const double dy = a_localY - s.offsetY;
			const double r = hb::m::Sqrt(dx * dx + dy * dy);
			const double errR = hb::m::Abs(r - s.spanX);
			if (errR > s.tolerance * 1.75) {
				m_viseHasPrevAngle = false;
				if (m_viseDragging && m_viseErrCooldown <= 0.0) {
					return applyMistake(0.05);
				}
				return ViseFeedback::None;
			}
			const double ang = hb::m::Atan2(dy, dx);
			m_viseDragging = true;
			if (!m_viseHasPrevAngle) {
				m_visePrevAngle = ang;
				m_viseHasPrevAngle = true;
				return ViseFeedback::None;
			}
			double da = ang - m_visePrevAngle;
			while (da > hb::m::kPi) da -= 2.0 * hb::m::kPi;
			while (da < -hb::m::kPi) da += 2.0 * hb::m::kPi;
			m_visePrevAngle = ang;

			const int prevQuarters = static_cast<int>(m_viseAccum / (hb::m::kPi * 0.5));
			m_viseAccum += hb::m::Abs(da);
			const double goal = 2.0 * hb::m::kPi * 0.94;
			m_viseStepProgress = hb::m::Clamp(m_viseAccum / goal, 0.0, 1.0);
			if (m_viseAccum >= goal) {
				AdvanceViseStep();
				return ViseFeedback::Good;
			}
			const int nowQuarters = static_cast<int>(m_viseAccum / (hb::m::kPi * 0.5));
			if (nowQuarters > prevQuarters) {
				return ViseFeedback::Tick;
			}
			return ViseFeedback::None;
		}

		case ViseGesture::GrindWheel: {
			// Rebolo Giratorio estilo KCD2:
			// - Pedalar com [ESPACO] gira a roda (m_wheelSpeed)
			// - Segurar LMB encosta a lamina horizontal na roda girando; deslizar esquerda <-> direita afia suavemente!
			if (!a_down) {
				m_viseDragging = false;
				m_viseHasPrevProj = false;
				m_viseSharpenContact = 0.0;
				return ViseFeedback::None;
			}
			m_viseDragging = true;
			if (m_wheelSpeed < 0.16) {
				m_viseSharpenContact = 0.0;
				m_viseHasPrevProj = false;
				if (m_viseErrCooldown <= 0.0) {
					m_viseErrCooldown = 0.90;
					return ViseFeedback::Weak; // Avisa para apertar ESPACO para girar a roda!
				}
				return ViseFeedback::None;
			}

			const double bx = hb::m::Clamp(a_localX, -0.85, 0.85);
			if (!m_viseHasPrevProj) {
				m_visePrevProj = bx;
				m_viseHasPrevProj = true;
				m_viseSharpenContact = m_wheelSpeed * 0.55;
				return ViseFeedback::None;
			}
			const double deltaX = hb::m::Abs(bx - m_visePrevProj);
			m_visePrevProj = bx;
			const double slideSpeed = deltaX / dt;

			// Risco de superaquecer o gume no Rebolo (estilo KCD2): segurar parado no mesmo ponto queima o fio!
			if (slideSpeed < 0.10 && m_wheelSpeed > 0.22) {
				m_wheelBurnHold += dt;
				if (m_wheelBurnHold >= 1.35) {
					m_wheelOverheat = true;
					m_viseSharpenContact = m_wheelSpeed * 0.75;
					if (m_viseErrCooldown <= 0.0) {
						m_viseErrCooldown = 0.75;
						return applyMistake(0.035);
					}
					return ViseFeedback::None;
				}
			} else {
				m_wheelBurnHold = hb::m::Max(0.0, m_wheelBurnHold - dt * 2.2);
				m_wheelOverheat = false;
			}

			// Deslizar a lamina com calma ao longo da roda (sem chacoalhar freneticamente!)
			if (slideSpeed > 6.8) {
				m_viseSharpenContact = m_wheelSpeed * 0.25;
				if (m_viseErrCooldown <= 0.0) {
					m_viseErrCooldown = 0.65;
					return ViseFeedback::Weak;
				}
				return ViseFeedback::None;
			}

			// Deslizar suave pela lamina afia com eficiencia maxima; segurar parado mal avanca e logo superaquece o fio!
			const double moveBonus = (slideSpeed < 0.10) ? 0.12 : ((slideSpeed <= 3.6) ? 1.0 : hb::m::Clamp(1.0 - (slideSpeed - 3.6) / 3.2, 0.25, 1.0));
			const double prevTicks = static_cast<int>(m_viseAccum / 1.8);
			m_viseAccum += (deltaX > 0.002 ? (deltaX * 1.45 * m_wheelSpeed * moveBonus) : (dt * 0.18 * m_wheelSpeed * moveBonus));
			const double goal = static_cast<double>(s.repsRequired) * 1.95;
			m_viseStepProgress = hb::m::Clamp(m_viseAccum / goal, 0.0, 1.0);
			m_viseSharpenContact = hb::m::Clamp(m_wheelSpeed * (0.45 + 0.55 * moveBonus), 0.25, 1.0);

			if (m_viseStepProgress >= 1.0) {
				m_viseSharpenContact = 0.0;
				AdvanceViseStep();
				return ViseFeedback::Good;
			}
			const double nowTicks = static_cast<int>(m_viseAccum / 1.8);
			if (nowTicks > prevTicks) {
				return ViseFeedback::Tick;
			}
			return ViseFeedback::None;
		}

		case ViseGesture::Polish: {
			// Polimento suave e continuo sobre a superficie da armadura (remove carepa escura -> aco polido brilhante!)
			if (!a_down) {
				m_viseDragging = false;
				m_viseSharpenContact = 0.0;
				return ViseFeedback::None;
			}
			m_viseDragging = true;
			const double rx = (a_localX - s.offsetX) / hb::m::Max(0.14, s.spanX * 1.04);
			const double ry = (a_localY - s.offsetY) / hb::m::Max(0.14, s.spanY * 1.05);
			const bool   outside = (m_spec.craftMode == CraftMode::SmeltArmor)
				? ((rx * rx + ry * ry) > 1.15)
				: (hb::m::Abs(rx) > 1.0 || hb::m::Abs(ry) > 1.0);
			if (outside) {
				m_viseSharpenContact = 0.0;
				return ViseFeedback::None;
			}
			if (a_justPressed) {
				m_viseSharpenContact = 0.18;
				return ViseFeedback::None;
			}
			const double moveDist = hb::m::Sqrt((a_localX - prevX) * (a_localX - prevX) + (a_localY - prevY) * (a_localY - prevY));
			const double speed = moveDist / dt;
			if (speed < 0.12) {
				m_viseSharpenContact = 0.0;
				return ViseFeedback::None;
			}
			if (speed > 9.5) {
				m_viseSharpenContact = 0.18;
				if (m_viseErrCooldown <= 0.0) {
					m_viseErrCooldown = 0.70;
					return ViseFeedback::Weak;
				}
				return ViseFeedback::None;
			}
			const double paceEff = (speed <= 5.2) ? 1.0 : hb::m::Clamp(1.0 - (speed - 5.2) / 4.8, 0.25, 1.0);
			const int    prevTicks = static_cast<int>(m_viseAccum / 2.15);
			m_viseAccum += moveDist * paceEff;
			const double goal = static_cast<double>(s.repsRequired) * 2.15;
			m_viseStepProgress = hb::m::Clamp(m_viseAccum / goal, 0.0, 1.0);
			m_viseSharpenContact = hb::m::Clamp(speed / 2.4, 0.28, 1.0) * paceEff;

			if (m_viseStepProgress >= 1.0) {
				m_viseSharpenContact = 0.0;
				AdvanceViseStep();
				return ViseFeedback::Good;
			}
			const int nowTicks = static_cast<int>(m_viseAccum / 2.15);
			if (nowTicks > prevTicks) {
				return ViseFeedback::Tick;
			}
			return ViseFeedback::None;
		}
		}
		return ViseFeedback::None;
	}

	void ForgeSim::FinishFail(const char* a_reason)
	{
		m_outcome = Outcome::Failed;
		m_failReason = a_reason ? a_reason : "Falha na forja";
		m_stage = Stage::Finished;
		m_chargingHammer = false;
		m_chargingVise = false;
		m_pouring = false;
		m_submerged = false;
	}

	void ForgeSim::FinishSuccess()
	{
		m_outcome = Outcome::Success;
		m_failReason = "";
		m_stage = Stage::Finished;
		m_chargingHammer = false;
		m_chargingVise = false;
		m_pouring = false;
		m_submerged = false;
	}

	Result ForgeSim::Evaluate() const
	{
		Result r{};
		r.outcome = m_outcome;
		r.success = (m_outcome == Outcome::Success);
		r.failReason = m_failReason;

		if (IsSmeltMode()) {
			r.lines[0].label = "Fundição";
			r.lines[0].score = m_burnTime >= m_burnLimit ? 0.0 : m_soakProgress;
			r.lines[0].verdict = m_burnTime >= m_burnLimit ? "Queimado" : (m_soakProgress >= 1.0 ? "Fundido" : "Incompleto");

			r.lines[1].label = "Molde";
			r.lines[1].score = m_moldSolidProgress;
			r.lines[1].verdict = m_moldSolidProgress >= 1.0 ? "Moldado" : "Incompleto";
		} else {
			r.lines[0].label = "Fornalha";
			r.lines[0].score = m_forgeHeated ? 1.0 : m_heatProgress;
			r.lines[0].verdict = m_forgeHeated ? "Brasas vivas" : "Fria";

			r.lines[1].label = "Aquecimento";
			r.lines[1].score = m_burnTime >= m_burnLimit ? 0.0 : m_soakProgress;
			r.lines[1].verdict = m_burnTime >= m_burnLimit ? "Queimado" : (m_soakProgress >= 1.0 ? "Incandescente" : "Incompleto");
		}

		r.lines[2].label = "Bigorna";
		r.lines[2].score = m_targetCount > 0 ? (ShapeProgress() * m_integrity) : 0.0;
		r.lines[2].verdict = m_integrity <= 0.001 ? "Rachada" : (m_strikesDone >= m_targetCount ? "Moldada" : "Incompleta");

		r.lines[3].label = "Têmpera";
		const bool quenchDone = (m_outcome == Outcome::Success) || (m_stage == Stage::FinishVise);
		if (quenchDone) {
			r.lines[3].score = 1.0;
			r.lines[3].verdict = "Temperada";
		} else if (m_stage == Stage::Quench || (m_stage == Stage::Finished && m_strikesDone >= m_targetCount)) {
			r.lines[3].score = 0.0;
			r.lines[3].verdict = "Falhou";
		} else {
			r.lines[3].score = 0.0;
			r.lines[3].verdict = "Pendente";
		}
		r.count = 4;

		if (m_spec.requireViseFinish) {
			r.lines[4].label = "Morsa";
			r.lines[4].score = ViseProgress();
			r.lines[4].verdict = (m_viseStepsDone >= m_viseStepsRequired) ? "Finalizada" : (m_stage == Stage::Finished ? "Falhou" : "Pendente");
			r.count = 5;
		}
		return r;
	}
}
