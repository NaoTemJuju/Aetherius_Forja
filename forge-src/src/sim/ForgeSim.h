#pragma once

// AETHERIUS - FORJA: Simulação pura da bancada de ferraria (sem dependências do Skyrim/STL).
// Fluxos suportados:
//   - Armas (CraftMode::WeaponForge):
//       1. HeatForge  - Carvão + Fole até estabilizar a fornalha (com consumo de carvão em forjas longas).
//       2. HeatMetal  - Pegar os lingotes reais da receita no baú e aquecer nas brasas até incandescência.
//       3. ShapeMetal - Moldar na bigorna golpeando o alvo ativo com troca manual Pinça <-> Martelo.
//       4. Quench     - Temperar na tina de água dentro da janela térmica exata.
//       5. FinishVise - (Opcional: receitas com couro/madeira/cabo) Encaixe e acabamento na morsa.
//   - Armaduras / Escudos / Kits (CraftMode::SmeltArmor / SmeltShield / SmeltKit):
//       1. HeatMetal (Fundição) - Carregar lingotes do baú na Fundição (Smelter) e fundir no cadinho.
//       2. CastMold             - Despejar o cadinho no molde correto na bancada e aguardar solidificar.
//       3. ShapeMetal           - Levar a peça fundida à bigorna para moldar/rebitar (reaquece se esfriar).
//       4. Quench               - Temperar na tina de água.
//       5. FinishVise           - Acabamento/fixação de tiras e cabos na morsa.
//
// Regra de resultado (decisão do projeto): apenas Sucesso (Success) ou Falha (Failed), sem grau Master.

#include "Math.h"

namespace af
{
	using hb::Quat;
	using hb::Vec3;

	namespace layout
	{
		constexpr double kTopW = 460.0;
		constexpr double kTopD = 460.0;

		// Estacao Esquerda: Forja de pedra com fole/corda a esquerda/frente
		constexpr double kHearthX = -232.0;
		constexpr double kHearthY = 30.0;
		constexpr double kHearthBaseZ = -50.0;
		constexpr double kHearthR = 88.0;
		constexpr double kCoalsZ = 18.0;

		// Fole (fallback)
		constexpr double kBellowsX = -246.0;
		constexpr double kBellowsY = -18.0;
		constexpr double kBellowsZ = 0.0;

		// Bigorna: frente-esquerda
		constexpr double kAnvilX = -126.0;
		constexpr double kAnvilY = -28.0;
		constexpr double kAnvilBaseZ = -50.0;
		constexpr double kAnvilH = 62.0;
		constexpr double kAnvilTopZ = 12.0;
		constexpr double kAnvilFaceHalfX = 16.0;
		constexpr double kAnvilFaceHalfY = 7.0;

		constexpr double kPieceHalfLen = 12.0;

		// Ferramentas na frente esquerda da mesa (tampo z = 0)
		constexpr double kHammerRestX = -56.0;
		constexpr double kHammerRestY = -14.0;
		constexpr double kTongsRestX = -34.0;
		constexpr double kTongsRestY = -14.0;
		// Pedra de amolar (Whetstone) apoiada de forma organica na bancada, visivel ao lado esquerdo da morsa no close-up
		constexpr double kWhetstoneRestX = 24.0;
		constexpr double kWhetstoneRestY = -10.5;

		// Rebolo giratorio (Grindstone estilo KCD2) em estacao propria a direita, 100% livre do barril de agua e da Fundicao!
		constexpr double kGrindX = 152.0;
		constexpr double kGrindY = 38.0;
		constexpr double kGrindYaw = -0.22;

		// Estante / Prateleira de moldes logo atras da bancada + base refrataria central na mesa
		constexpr double kMoldShelfX = -8.0;
		constexpr double kMoldShelfY = 56.0;
		constexpr double kMoldShelfTopLocalZ = 16.5;
		constexpr double kMoldWorkX = -10.0;
		constexpr double kMoldWorkY = 6.0;
		// 3 Baias na estante (Esquerda: Ferramentas, Centro: Armadura, Direita: Escudo)
		constexpr double kMoldKitX = -47.0;
		constexpr double kMoldArmorX = -8.0;
		constexpr double kMoldShieldX = 31.0;
		constexpr double kMoldY = 56.8;

		// Morsa separada, rotacionada 90 graus (parafuso a direita +X, mordentes a esquerda -X) e proxima a beira inferior da bancada
		constexpr double kViseX = 40.0;
		constexpr double kViseY = -17.0;
		constexpr double kViseZ = 4.2;

		// Saco aberto de carvao e Bau de lingotes (+10%, mais recuado sob a borda frontal da mesa)
		constexpr double kCoalPileX = -56.0;
		constexpr double kCoalPileY = -42.0;
		constexpr double kCoalPileZ = -50.0;

		constexpr double kIngotBoxX = 44.0;
		constexpr double kIngotBoxY = -34.0;
		constexpr double kIngotBoxZ = -50.0;

		// Fundicao (Smelter) aumentada em 30%, posicionada a direita livre da grindstone, da parede e da bancada
		constexpr double kSmelterX = 296.0;
		constexpr double kSmelterY = 36.0;
		constexpr double kSmelterBaseZ = -50.0;
		constexpr double kSmelterMouthX = 256.0;
		constexpr double kSmelterMouthY = -2.0;
		constexpr double kSmelterMouthZ = 14.0;

		// Balde/Barril de agua na frente direita (folga limpa do bau de lingotes e do banco da grindstone)
		constexpr double kTubX = 110.0;
		constexpr double kTubY = -34.0;
		constexpr double kTubBaseZ = -50.0;
		constexpr double kTubR = 20.0;
		constexpr double kTubH = 54.0;
		constexpr double kTubTopZ = -18.0;
		constexpr double kTubWaterZ = -23.0;
	}

	enum class CraftMode
	{
		WeaponForge = 0, // Forja -> Brasas -> Bigorna -> Tempera (-> Morsa se usar couro/cabo)
		SmeltArmor = 1,  // Fundicao -> Molde de Placa -> Bigorna -> Tempera -> Morsa
		SmeltShield = 2, // Fundicao -> Molde de Escudo -> Bigorna -> Tempera -> Morsa
		SmeltKit = 3     // Fundicao -> Molde de Ferramenta -> Bigorna -> Tempera -> Morsa
	};

	enum class Stage
	{
		HeatForge = 0,   // Etapa 1 (Armas): aquecer a fornalha com carvao + fole
		HeatMetal = 1,   // Etapa 2 (Armas: aquecer nas brasas | Fundicao: derreter lingotes no Smelter)
		CastMold = 2,    // Etapa 2b (Fundicao): despejar cadinho no molde e aguardar solidificacao
		ShapeMetal = 3,  // Etapa 3: moldar / rebitar a peça na bigorna
		Quench = 4,      // Etapa 4: temperar na tina de agua
		FinishVise = 5,  // Etapa 5 (opcional): acabamento/montagem na morsa
		Finished = 6     // Encerrado (Success ou Failed)
	};

	enum class PieceLocation
	{
		Rack = 0,     // Sobre a bancada/mesa
		Coals = 1,    // Nas brasas da fornalha
		Anvil = 2,    // Sobre a face da bigorna
		Quench = 3,   // Mergulhada / posicionada na tina de têmpera
		Chest = 4,    // Dentro do baú de lingotes
		Smelter = 5,  // Dentro da Fundição (derretendo)
		Crucible = 6, // Pronta no cadinho na boca da Fundição
		Mold = 7,     // Despejada / solidificando dentro do molde na mesa
		Vise = 8      // Presa na morsa no canto direito da bancada
	};

	enum class Outcome
	{
		Pending = 0,
		Failed = 1,
		Success = 2
	};

	enum class StrikeFeedback
	{
		None = 0,
		Good = 1,      // Golpe certeiro na faixa de força e posição
		Weak = 2,      // Força insuficiente
		TooHard = 3,   // Força excessiva
		Miss = 4,      // Fora do alvo brilhante
		ColdMetal = 5, // Metal frio demais na bigorna
		Cracked = 6    // Integridade chegou a zero (Failed)
	};

	enum class QuenchFeedback
	{
		None = 0,
		NeedMore = 1, // Retirada antes da janela ideal (pode mergulhar de novo)
		Success = 2,  // Retirada dentro da janela ideal (conclui ou avanca para Morsa)
		Cracked = 3   // Choque térmico ou tentativas esgotadas (Failed)
	};

	enum class ViseFeedback
	{
		None = 0,
		Good = 1,    // Concluiu a etapa atual na morsa
		Weak = 2,    // Movimento/tensão insuficiente ou escorregou
		TooHard = 3, // Fora da linha / tensão excessiva / ritmo errado (perde integridade)
		Broken = 4,  // Integridade zerou
		Tick = 5     // Progresso intermediario positivo (1 volta, 1 rebite, 1 passada!)
	};

	enum class WeaponShape
	{
		Generic = 0,
		Dagger = 1,
		WarAxe = 2,
		Mace = 3,
		Sword = 4,
		Battleaxe = 5,
		Greatsword = 6,
		Warhammer = 7,
		Crossbow = 8,
		ArmorPlate = 9,
		Shield = 10,
		ToolKit = 11,
		ArmorHelmet = 12,
		ArmorBoots = 13,
		ArmorGauntlets = 14
	};

	inline bool IsArmorShape(WeaponShape a_shape)
	{
		return a_shape == WeaponShape::ArmorPlate ||
		       a_shape == WeaponShape::ArmorHelmet ||
		       a_shape == WeaponShape::ArmorBoots ||
		       a_shape == WeaponShape::ArmorGauntlets;
	}

	struct Spec
	{
		int          rankTier = 1;            // 1=Novato .. 5=Mestre
		int          materialTier = 1;        // 1=Ferro .. 6=Daedrico/Dragao
		bool         largeProfile = false;
		bool         forgeAlreadyHeated = false;
		bool         requireCoal = false;     // exige carvao da pilha antes do fole e consome em forjas longas
		bool         ingotInChest = false;    // lingotes comecam no bau
		int          ingotsRequired = 1;      // quantidade real de lingotes a puxar do bau (1..5)
		CraftMode    craftMode = CraftMode::WeaponForge;
		bool         requireViseFinish = false; // etapa final de acabamento/couro/cabo na morsa
		bool         ironDaggerHandleProto = false; // montagem de empunhadura real na espiga (Adagas, Espadas 1H e Espadas Grandes)
		WeaponShape  weaponShape = WeaponShape::Generic;
		unsigned int seed = 1;
	};

	struct StrikeTarget
	{
		double offsetX = 0.0;
		double offsetY = 0.0;
		double radius = 0.32;
		double forceLo = 0.48;
		double forceHi = 0.78;
		bool   done = false;
	};

	enum class ViseActionKind
	{
		Clamp = 0,   // Aperto / encaixe geral
		Leather = 1, // Couro / tiras / alca / corda
		Rivet = 2,   // Rebite / cunha / aro / umbo metalico
		Sharpen = 3, // Afiacao / lima no gume ou trilho
		Polish = 4   // Polimento da chapa metalica antes de montar ferragens
	};

	enum class ViseGesture
	{
		Twist = 0,      // Segurar e girar em circulo ao redor do ponto (rosquear guarda / travas / parafusos)
		Wrap = 1,       // Segurar e mover em zigue-zague transversal (enrolar voltas finas de couro no cabo)
		Sharpen = 2,    // Pedra de amolar manual (whetstone.nif) em laminas curvas / machados / kits
		Rivet = 3,      // Clicar nos pinos/rebites 3D no instante em que o anel fecha
		Tension = 4,    // Clicar na origem e puxar tira 3D ate a fivela/pino na tensao certa
		TraceRim = 5,   // Segurar e contornar 360 graus ao longo da borda do escudo
		GrindWheel = 6, // Rebolo giratorio estilo KCD2 (pedalar com Espaco + deslizar lamina horizontal na roda!)
		Polish = 7      // Polir chapa metalica com movimentos suaves cobrindo a superficie da armadura
	};

	struct ViseStepSpec
	{
		const char*    label = "Ajustar peça";
		const char*    hint = "Execute o ajuste";
		double         offsetX = 0.0;     // centro X em coordenadas locais da peca na morsa (-1..1)
		double         offsetY = 0.0;     // centro Y em coordenadas locais da peca na morsa (-1..1)
		double         spanX = 0.40;      // largura/raio X ou destino X (em Tension)
		double         spanY = 0.40;      // comprimento/raio Y ou destino Y (em Tension)
		double         tolerance = 0.24;  // tolerancia escalada por Rank x Material Tier
		int            repsRequired = 3;  // voltas / passadas / pinos necessarios
		double         zoneLo = 0.56;     // janela de precisao (Rivet/Tension)
		double         zoneHi = 0.84;
		double         chargeSpeed = 0.70;
		ViseActionKind kind = ViseActionKind::Clamp;
		ViseGesture    gesture = ViseGesture::Twist;
		int            customPinCount = 0; // se > 0, usa customPinX/Y em vez de linha/cruz automatica
		double         customPinX[6]{};
		double         customPinY[6]{};
	};

	struct Line
	{
		const char* label = "";
		const char* verdict = "";
		double      score = 0.0;
	};

	struct Result
	{
		Outcome     outcome = Outcome::Pending;
		bool        success = false;
		const char* failReason = "";
		Line        lines[5]{};
		int         count = 0;
	};

	struct StepEvents
	{
		bool forgeHeatedNow = false;
		bool metalReadyNow = false;
		bool pourCompletedNow = false;
		bool moldSolidNow = false;
		bool burnedMetal = false;
		bool quenchOverheatedFail = false;
		bool coalLowWarning = false;
		bool sparksBurst = false;
		bool steamBurst = false;
	};

	const char* OutcomeName(Outcome a_outcome);
	const char* StageName(Stage a_stage);
	const char* WeaponShapeName(WeaponShape a_shape);
	const char* CraftModeName(CraftMode a_mode);

	class ForgeSim
	{
	public:
		static constexpr int kMaxTargets = 20;

		void Start(const Spec& a_spec);
		StepEvents Step(double a_dt);

		// Ações do jogador — Forja / Fole / Carvão
		bool           AddCoal();
		bool           PumpBellows(double a_strength = 1.0);
		void           SetBellowsPulling(bool a_pulling);

		// Ações do jogador — Lingotes / Fundição / Moldes
		bool           TakeIngotFromChest();
		bool           PlaceInCoals();
		bool           LoadIngotToSmelter();
		bool           StokeSmelter(double a_strength = 1.0);
		void           SetPouring(bool a_pouring);
		bool           PourIntoMold();

		// Ações do jogador — Bigorna / Têmpera / Morsa
		bool           MoveToAnvil();
		bool           MoveToQuench();
		bool           MoveToVise();
		void           BeginHammerCharge();
		StrikeFeedback ReleaseHammerStrike(double a_normX, double a_normY);
		void           CancelHammerCharge();
		void           SetQuenching(bool a_submerged);
		QuenchFeedback ReleaseQuench();
		void           BeginViseCharge();
		ViseFeedback   ReleaseViseAction();
		void           CancelViseCharge();
		ViseFeedback   UpdateVisePointer(double a_localX, double a_localY, bool a_down, bool a_justPressed, bool a_justReleased, double a_dt);
		void           PedalGrindWheel(double a_strength = 1.0);
		void           SetWeaponHandleViseLayout(double a_guardLx, double a_handleLenLx, double a_bladeLenLx, double a_bladeHalfWLy);

		// Consultas de estado geral
		CraftMode     Mode() const { return m_spec.craftMode; }
		bool          IsSmeltMode() const { return m_spec.craftMode != CraftMode::WeaponForge; }
		bool          RequiresViseFinish() const { return m_spec.requireViseFinish; }
		Stage         CurrentStage() const { return m_stage; }
		PieceLocation Location() const { return m_loc; }
		Outcome       CurrentOutcome() const { return m_outcome; }
		bool          IsFinished() const { return m_stage == Stage::Finished; }
		bool          ForgeHeated() const { return m_forgeHeated; }
		WeaponShape   Shape() const { return m_spec.weaponShape; }
		int           MaterialTier() const { return m_spec.materialTier; }
		int           RankTier() const { return m_spec.rankTier; }
		int           ShapeStage() const;
		int           ShapeStage6() const;

		// Carvão e combustível dinâmico
		bool   NeedsCoal() const { return m_spec.requireCoal && m_coalAdded < m_coalRequired; }
		bool   HasCoal() const { return !NeedsCoal() && (!m_spec.requireCoal || m_coalFuel > 0.04); }
		bool   NeedsCoalRefill() const { return m_spec.requireCoal && !NeedsCoal() && m_coalFuel < 0.24; }
		bool   CanAddCoalNow() const { return m_stage != Stage::Finished; }
		int    CoalAdded() const { return m_coalAdded; }
		int    CoalRequired() const { return m_coalRequired; }
		double CoalFuel() const { return m_coalFuel; } // 0..1

		// Múltiplos lingotes do baú
		int  IngotsLoaded() const { return m_ingotsLoaded; }
		int  IngotsRequired() const { return m_ingotsRequired; }
		bool AllIngotsLoaded() const { return m_ingotsLoaded >= m_ingotsRequired; }

		// Fornalha / Fundição
		double ForgeTemp() const { return m_forgeTemp; }         // 0..1
		double SmelterTemp() const { return m_smelterTemp; }     // 0..1
		bool   SmelterActive() const { return IsSmeltMode() && (m_ingotsLoaded > 0 || m_smelterStoked); }
		double BellowsAir() const { return m_air; }              // 0..1
		double BellowsAnim() const { return m_bellowsAnim; }     // 0..1
		bool   CanPullBellows() const { return m_bellowsAnim <= 0.005 && !m_bellowsPulling && !m_bellowsAutoStroke; }
		double HeatProgress() const { return m_heatProgress; }   // 0..1
		double HeatTargetLo() const { return m_heatLo; }
		double HeatTargetHi() const { return m_heatHi; }

		// Metal & Fundição / Molde
		double MetalTemp() const { return m_metalTemp; }         // 0..1
		double MetalWorkLo() const { return m_metalWorkLo; }
		double MetalWorkHi() const { return m_metalWorkHi; }
		double MetalColdMin() const { return m_metalColdMin; }
		double SoakProgress() const { return m_soakProgress; }   // 0..1
		double BurnMeter() const { return m_burnTime / m_burnLimit; } // 0..1
		bool   IsOverheating() const { return m_overheating; }
		bool   MetalHotEnough() const { return m_metalTemp >= m_metalColdMin; }
		bool   MetalReadyForAnvil() const { return AllIngotsLoaded() && m_soakProgress >= 1.0 && m_metalTemp >= m_metalWorkLo; }
		bool   SmeltReadyToPour() const { return IsSmeltMode() && AllIngotsLoaded() && m_soakProgress >= 1.0 && m_metalTemp >= m_metalWorkLo; }
		bool   IsPouring() const { return m_pouring; }
		double PourProgress() const { return m_pourProgress; } // 0..1
		double MoldSolidProgress() const { return m_moldSolidProgress; } // 0..1
		bool   MoldReadyToUnmold() const { return m_stage == Stage::CastMold && m_loc == PieceLocation::Mold && m_moldSolidProgress >= 1.0; }

		// Bigorna
		double Integrity() const { return m_integrity; }         // 0..1
		double HammerCharge() const { return m_hammerCharge; }   // 0..1
		bool   IsChargingHammer() const { return m_chargingHammer; }
		int    TargetCount() const { return m_targetCount; }
		int    ActiveTargetIndex() const { return m_activeTarget; }
		int    StrikesDone() const { return m_strikesDone; }
		double ShapeProgress() const { return m_targetCount > 0 ? static_cast<double>(m_strikesDone) / m_targetCount : 0.0; }
		const StrikeTarget& Target(int a_idx) const { return m_targets[a_idx]; }

		// Têmpera
		bool   IsSubmerged() const { return m_submerged; }
		double QuenchProgress() const { return m_quenchProgress; } // 0..1.15
		double QuenchLo() const { return m_quenchLo; }
		double QuenchHi() const { return m_quenchHi; }
		int    QuenchDips() const { return m_quenchDips; }
		int    MaxQuenchDips() const { return m_maxQuenchDips; }

		// Morsa (minigame tatil diferenciado por Arma/Subtipo, Armadura, Escudo e Kit)
		static constexpr int kMaxViseSteps = 10;
		bool                 IsChargingVise() const { return m_chargingVise; }
		double               ViseCharge() const { return m_viseCharge; }       // 0..1
		double               ViseLo() const;
		double               ViseHi() const;
		int                  ViseStepsDone() const { return m_viseStepsDone; }
		int                  ViseStepsRequired() const { return m_viseStepsRequired; }
		double               ViseProgress() const { return m_viseStepsRequired > 0 ? static_cast<double>(m_viseStepsDone) / m_viseStepsRequired : 1.0; }
		double               ViseStepProgress() const { return m_viseStepProgress; } // 0..1 da etapa atual
		double               ArmorPolishProgress() const;                            // 0..1 progresso visual de polimento da armadura
		bool                 HasCompletedViseGesture(ViseGesture a_gesture) const;
		int                  ViseSubIndex() const { return m_viseSubIdx; }
		double               ViseRingPhase() const { return m_viseRingPhase; }       // 0..1 (anel fechando em Rivet / tensao em Tension)
		bool                 ViseDragging() const { return m_viseDragging; }
		double               ViseGuideX() const;
		double               ViseGuideY() const;
		void                 ViseRivetPinPos(int a_idx, double& a_outX, double& a_outY) const;
		void                 ViseStepRivetPinPos(int a_stepIdx, int a_pinIdx, double& a_outX, double& a_outY) const;
		double               ViseCursorX() const { return m_viseLastX; }
		double               ViseCursorY() const { return m_viseLastY; }
		double               ViseSharpenContact() const { return m_viseSharpenContact; } // 0..1 contato continuo da pedra/rebolo
		double               GrindWheelSpeed() const { return m_wheelSpeed; }             // 0..1 velocidade da roda de amolar
		double               GrindWheelAngle() const { return m_wheelAngle; }             // angulo em radianos da roda
		double               GrindPedalAnim() const { return m_wheelPedalAnim; }          // 0..1 animacao de pisada no pedal
		bool                 IsGrindOverheating() const { return m_wheelOverheat; }       // true se ficou parado queimando o fio
		bool                 IsGrindWheelStep() const { return m_stage == Stage::FinishVise && m_loc == PieceLocation::Vise && CurrentViseStep().gesture == ViseGesture::GrindWheel; }
		const ViseStepSpec&  CurrentViseStep() const;
		const ViseStepSpec&  ViseStep(int a_index) const;
		const char*          ViseStageLabel() const;

		double ElapsedSec() const { return m_elapsed; }
		int    ReheatCount() const { return m_reheatCount; }

		// Avalia resultado estruturado (apenas Success ou Failed)
		Result Evaluate() const;

	private:
		void GenerateTargets();
		void GenerateViseSteps();
		void FinishFail(const char* a_reason);
		void FinishSuccess();

		Spec          m_spec{};
		hb::Rng       m_rng{ 1 };
		Stage         m_stage = Stage::HeatForge;
		PieceLocation m_loc = PieceLocation::Rack;
		Outcome       m_outcome = Outcome::Pending;
		const char*   m_failReason = "";

		// Parâmetros escalados por Rank x Tier de Material
		double m_heatLo = 0.60;
		double m_heatHi = 0.90;
		double m_heatHoldTarget = 3.2;

		double m_metalWorkLo = 0.66;
		double m_metalWorkHi = 0.90;
		double m_metalColdMin = 0.42;
		double m_metalHeatRate = 0.18;
		double m_soakTarget = 3.0;
		double m_burnTemp = 0.95;
		double m_burnLimit = 2.6;
		double m_anvilCoolRate = 0.022;
		double m_strikeCoolDrop = 0.088;

		double m_quenchLo = 0.72;
		double m_quenchHi = 0.94;
		double m_quenchFillRate = 0.34;
		int    m_maxQuenchDips = 3;

		double m_viseLo = 0.56;
		double m_viseHi = 0.80;
		double m_viseChargeSpeed = 0.72;
		int    m_viseStepsRequired = 3;

		// Estado dinâmico
		double m_elapsed = 0.0;
		double m_air = 0.0;
		double m_bellowsAnim = 0.0;
		bool   m_bellowsPulling = false;
		bool   m_bellowsAutoStroke = false;
		double m_forgeTemp = 0.0;
		double m_smelterTemp = 0.0;
		double m_smelterAir = 0.0;
		bool   m_smelterStoked = false;
		double m_heatHold = 0.0;
		double m_heatProgress = 0.0;
		bool   m_forgeHeated = false;

		int    m_coalAdded = 0;
		int    m_coalRequired = 2;
		double m_coalFuel = 1.0;
		bool   m_coalWarned = false;

		int    m_ingotsLoaded = 0;
		int    m_ingotsRequired = 1;

		double m_metalTemp = 0.0;
		double m_soakTime = 0.0;
		double m_soakProgress = 0.0;
		double m_burnTime = 0.0;
		bool   m_overheating = false;

		bool   m_pouring = false;
		double m_pourProgress = 0.0;

		double m_moldSolidTime = 0.0;
		double m_moldSolidTarget = 5.4;
		double m_moldSolidProgress = 0.0;

		double       m_integrity = 1.0;
		bool         m_chargingHammer = false;
		double       m_hammerCharge = 0.0;
		double       m_hammerChargeSpeed = 0.78;
		int          m_hammerChargeDir = 1;
		StrikeTarget m_targets[kMaxTargets]{};
		int          m_targetCount = 4;
		int          m_activeTarget = 0;
		int          m_strikesDone = 0;
		int          m_goodStrikes = 0;
		int          m_totalStrikes = 0;
		int          m_reheatCount = 0;

		bool   m_submerged = false;
		double m_quenchProgress = 0.0;
		int    m_quenchDips = 0;

		bool         m_chargingVise = false;
		double       m_viseCharge = 0.0;
		int          m_viseChargeDir = 1;
		int          m_viseStepsDone = 0;
		double       m_viseStepProgress = 0.0;
		int          m_viseSubIdx = 0;
		int          m_viseDirSign = 1;
		double       m_viseAccum = 0.0;
		double       m_viseRingPhase = 0.0;
		double       m_visePrevAngle = 0.0;
		bool         m_viseHasPrevAngle = false;
		bool         m_viseDragging = false;
		double       m_viseLastX = 0.0;
		double       m_viseLastY = 0.0;
		double       m_visePrevProj = 0.0;
		bool         m_viseHasPrevProj = false;
		bool         m_viseTensionSweet = false;
		double       m_viseSharpenContact = 0.0;
		double       m_wheelSpeed = 0.0;
		double       m_wheelAngle = 0.0;
		double       m_wheelPedalAnim = 0.0;
		double       m_wheelBurnHold = 0.0;
		bool         m_wheelOverheat = false;
		double       m_viseErrCooldown = 0.0;
		ViseStepSpec m_viseSteps[kMaxViseSteps]{};
		void         ResetViseSubState();
		void         AdvanceViseStep();
	};
}
