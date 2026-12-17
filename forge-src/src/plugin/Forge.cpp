// AETHERIUS - FORJA: Cena 3D interativa de ferraria (100% Mouse-First estilo Hearthbrew)
// - Parede de pedra/madeira nativa do Skyrim fechando a oficina + luz dupla viva (Forja + Fundicao)
// - Cor e material real na peca em forja (Tier 1..6), hover 3D diegetico e faiscas proporcionais ao calor
// - Fluxo Armas (Carvao + Fole -> Multiplos Lingotes -> Bigorna -> Tempera -> Morsa opcional)
// - Fluxo Fundicao (Multiplos Lingotes -> Smelter -> Cadinho -> Molde -> Bigorna -> Tempera -> Morsa)
// - Camera 100% livre controlada pelo jogador (A/D ou setas, sem puxoes automaticos entre estagios!)
#include "SteamOverlay.h"
#include "Forge.h"

#include "Audio.h"
#include "Config.h"
#include "Lang.h"
#include "Overlay.h"
#include "Scene.h"
#include "Ui.h"

#include "../sim/ForgeSim.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

namespace Forge
{
	namespace
	{
		using af::Quat;
		using af::Vec3;
		namespace L = af::layout;

		constexpr double kPi = 3.14159265358979323846;

		constexpr int kKeyEsc = 0x01;
		constexpr int kKeyEnter = 0x1C;
		constexpr int kKeySpace = 0x39;
		constexpr int kKeyA = 0x1E;
		constexpr int kKeyD = 0x20;
		constexpr int kKeyLeft = 0xCB;
		constexpr int kKeyRight = 0xCD;

		// Assets nativos do Skyrim (herdam replacers SMIM / Embers XD / Skyland / Enhanced Interiors do MO2)
		constexpr const char* kNativeWorkbench = "clutter\\blacksmith\\blacksmithworkbench01.nif";
		constexpr const char* kNativeTable     = "clutter\\common\\commontable01.nif";
		constexpr const char* kNativeForge     = "clutter\\blacksmith\\blacksmithforge01\\blacksmithforge01.nif";
		constexpr const char* kNativeAnvil     = "clutter\\blacksmith\\blacksmithanvil01.nif";
		constexpr const char* kNativeBellows   = "clutter\\blacksmith\\blacksmithnovicebellows01.nif";
		constexpr const char* kNativeHammer    = "clutter\\blacksmith\\blacksmithnovicehammer01.nif";
		constexpr const char* kNativeTongs     = "clutter\\blacksmith\\blacksmithnovicetongs01.nif";
		constexpr const char* kNativeWhetstone = "clutter\\blacksmith\\whetstone.nif";
		constexpr const char* kNativeTub       = "clutter\\largerainbarrel01.nif";
		constexpr const char* kNativeBucket    = "clutter\\bucket02a.nif";
		constexpr const char* kNativeIngot     = "dungeons\\mines\\ore\\ingotiron01.nif";
		constexpr const char* kNativeSmelter   = "furniture\\smeltermarker.nif";
		constexpr const char* kNativeGrindstone = "furniture\\clutter\\blacksmithsharpeningwheelanimating.nif";
		constexpr const char* kNativeShovel    = "clutter\\common\\shovel01.nif";
		constexpr const char* kNativeShovel2   = "clutter\\common\\shovel02.nif";
		constexpr const char* kNativeCoalPile  = "Oaristys\\Forge\\CoalPile.nif";
		constexpr const char* kNativeIngotBox  = "Oaristys\\Forge\\ChestIngots.nif";

		enum class Phase
		{
			Idle = 0,
			Forging = 1,
			Result = 2
		};

		enum class Hold
		{
			None = 0,
			Bellows = 1,  // Puxando o fole com o mouse
			Piece = 2,    // Carregando lingote/peca no ar
			Hammer = 3,   // Carregando golpe de martelo na bigorna
			Quench = 4,   // Mergulhando a peca na agua do barril
			Coal = 5,     // Carregando carvao da pilha ate a fornalha
			Crucible = 6, // Carregando cadinho com metal fundido ate o molde
			Vise = 7      // Apertando/finalizando a peca na morsa
		};

		enum class HandTool
		{
			None = 0,
			Tongs = 1,
			Hammer = 2,
			Whetstone = 3,
			Crucible = 4
		};

		enum class HoverTarget
		{
			None = 0,
			CoalPile,
			Bellows,
			IngotBox,
			Tongs,
			Hammer,
			Whetstone,
			Piece,
			Anvil,
			Tub,
			Smelter,
			Crucible,
			MoldKit,
			MoldArmor,
			MoldShield,
			Vise
		};

		struct MaterialVisual
		{
			int         tier = 1;
			const char* label = "Ferro";
			float       tint[3]{ 0.78f, 0.80f, 0.84f };
			float       lift[4]{ 0.0f, 0.0f, 0.0f, 0.0f };
			float       residualEmissive[3]{ 0.0f, 0.0f, 0.0f };
		};

		struct Particle
		{
			Vec3                   pos{};
			Vec3                   vel{};
			float                  age = 0.0f;
			float                  life = 1.0f;
			float                  size = 1.5f;
			float                  stretch = 1.0f;
			float                  seed = 0.0f;
			float                  color[4]{ 1, 1, 1, 1 };
			Render3D::Sprite::Kind kind = Render3D::Sprite::Kind::Ember;
		};

		double Clamp(double v, double a, double b) { return v < a ? a : (v > b ? b : v); }

		struct SmoothPose
		{
			bool   init = false;
			Vec3   pos{};
			Quat   rot{};
			double scale = 1.0;
		};

		Quat NlerpQuat(const Quat& a, const Quat& b, double t)
		{
			double       bw = b.w, bx = b.x, by = b.y, bz = b.z;
			const double dot = a.w * bw + a.x * bx + a.y * by + a.z * bz;
			if (dot < 0.0) {
				bw = -bw; bx = -bx; by = -by; bz = -bz;
			}
			Quat q{
				a.w + (bw - a.w) * t,
				a.x + (bx - a.x) * t,
				a.y + (by - a.y) * t,
				a.z + (bz - a.z) * t
			};
			const double l = std::sqrt(q.w * q.w + q.x * q.x + q.y * q.y + q.z * q.z);
			if (l > 1e-12) {
				q.w /= l; q.x /= l; q.y /= l; q.z /= l;
			}
			return q;
		}

		void StepSmoothPose(SmoothPose& st, const Vec3& dstPos, const Quat& dstRot, double dstScale, float dt, double speed, double arcMaxZ = 6.5)
		{
			if (!st.init) {
				st.init = true;
				st.pos = dstPos;
				st.rot = dstRot;
				st.scale = dstScale;
				return;
			}
			const double k = 1.0 - std::exp(-static_cast<double>(dt) * speed);
			const Vec3   delta = dstPos - st.pos;
			const double dist = delta.Length();
			st.pos = st.pos + delta * k;
			if (arcMaxZ > 0.01 && dist > 3.5) {
				const double lift = Clamp((dist - 3.5) * 0.14, 0.0, arcMaxZ);
				st.pos.z += lift * k;
			}
			st.rot = NlerpQuat(st.rot, dstRot, k);
			st.scale = st.scale + (dstScale - st.scale) * k;
		}
		float  Rand01() { return static_cast<float>(std::rand()) / static_cast<float>(RAND_MAX); }
		Quat   RotX(double a) { return Quat::FromAxisAngle({ 1, 0, 0 }, a); }
		Quat   RotY(double a) { return Quat::FromAxisAngle({ 0, 1, 0 }, a); }
		Quat   RotZ(double a) { return Quat::FromAxisAngle({ 0, 0, 1 }, a); }

		const char* RankDisplayName(int a_rankTier)
		{
			switch (a_rankTier) {
			case 1: return "Novato";
			case 2: return "Aprendiz";
			case 3: return "Adepto";
			case 4: return "Especialista";
			case 5: return "Mestre";
			default: return "Ferreiro";
			}
		}

		void MetalEmissive(double a_temp, float (&a_out)[3], float a_intensity = 1.0f)
		{
			// Comeca em 0.26 para pecas desenformadas (~0.36) ainda brilharem vermelho-rubro quente!
			const double t = Clamp((a_temp - 0.26) / 0.74, 0.0, 1.0);
			if (t <= 0.001) {
				a_out[0] = a_out[1] = a_out[2] = 0.0f;
				return;
			}
			a_out[0] = static_cast<float>(std::pow(t, 0.80) * 1.55) * a_intensity;
			a_out[1] = static_cast<float>(std::pow(Clamp((t - 0.28) / 0.72, 0.0, 1.0), 1.55) * 0.98) * a_intensity;
			a_out[2] = static_cast<float>(std::pow(Clamp((t - 0.66) / 0.34, 0.0, 1.0), 2.0) * 0.45) * a_intensity;
		}

		void CoalsEmissive(double a_temp, float (&a_out)[3])
		{
			const double t = Clamp((a_temp - 0.22) / 0.78, 0.0, 1.0);
			if (t <= 0.001) {
				a_out[0] = a_out[1] = a_out[2] = 0.0f;
				return;
			}
			a_out[0] = static_cast<float>(std::pow(t, 1.15) * 1.45);
			a_out[1] = static_cast<float>(std::pow(t, 1.85) * 0.62);
			a_out[2] = static_cast<float>(std::pow(Clamp((t - 0.55) / 0.45, 0.0, 1.0), 2.0) * 0.16);
		}

		// Estado global da sessao
		Phase                                 g_phase = Phase::Idle;
		Hold                                  g_hold = Hold::None;
		AetheriusForgeBridge::Session         g_session{};
		af::ForgeSim                          g_sim{};
		af::Result                            g_result{};
		MaterialVisual                        g_matVis{};
		bool                                  g_resultSent = false;
		std::chrono::steady_clock::time_point g_startedAt{};

		// Props 3D principais
		Scene::Id g_pFloor = -1;
		Scene::Id g_pStoneFloor = -1;
		Scene::Id g_pBackWall = -1;
		Scene::Id g_pHearth = -1;
		Scene::Id g_pCoals = -1;
		Scene::Id g_pBellows = -1;
		Scene::Id g_pRopeHandle = -1;
		Scene::Id g_pStump = -1;
		Scene::Id g_pAnvil = -1;
		Scene::Id g_pWorkpiece = -1;
		Scene::Id g_pExtraIngots[4] = { -1, -1, -1, -1 }; // Lingotes adicionais visiveis nas brasas
		Scene::Id g_pWeaponShapes[6] = { -1, -1, -1, -1, -1, -1 };
		Scene::Id g_pCoalChunk = -1;
		Scene::Id g_pHammer = -1;
		Scene::Id g_pTongs = -1;
		Scene::Id g_pWhetstone = -1;
		Scene::Id g_pTub = -1;
		Scene::Id g_pWater = -1;
		Scene::Id g_pOutput = -1;

		// Props de Fundicao, Estante de Moldes, Base de Fundicao, Pa e Morsa
		Scene::Id g_pSmelter = -1;
		Scene::Id g_pSmelterCoalPile = -1;
		Scene::Id g_pShovel = -1;
		Scene::Id g_pCoalPile = -1;
		Scene::Id g_pIngotBox = -1;
		Scene::Id g_pMoldShelf = -1;
		Scene::Id g_pMoldPad = -1;
		Scene::Id g_pMoldKit = -1;
		Scene::Id g_pMoldShield = -1;
		Scene::Id g_pMoldArmor = -1;
		// Qual molde foi retirado da estante para a bancada (0=nenhum, 1=Kit, 2=Armor, 3=Shield) + animacao suave 0..1
		int   g_benchMold = 0;
		float g_moldAnim[3] = { 0.0f, 0.0f, 0.0f };
		double g_moldShelfTopZ = L::kMoldShelfTopLocalZ;
		Scene::Id g_pCrucible = -1;
		Scene::Id g_pCrucibleMolten = -1;
		Scene::Id g_pMoltenFillKit = -1;
		Scene::Id g_pMoltenFillArmor = -1;
		Scene::Id g_pMoltenFillShield = -1;
		Scene::Id g_pLeatherWrap = -1;
		Scene::Id g_pLeatherRings[6] = { -1, -1, -1, -1, -1, -1 };
		Scene::Id g_pRivetPins[12] = { -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 };
		Scene::Id g_pStrapSegs[6] = { -1, -1, -1, -1, -1, -1 };
		Scene::Id g_pStrapAnchors[6] = { -1, -1, -1, -1, -1, -1 };
		Scene::Id g_pBuckles[6] = { -1, -1, -1, -1, -1, -1 };
		Scene::Id g_pPolishPad = -1;
		Scene::Id g_pWorkMat = -1;
		Scene::Id g_pGrindFrame = -1;
		Scene::Id g_pGrindWheel = -1;
		Scene::Id g_pGrindPedal = -1;
		Scene::Id g_pWeaponRealNoScb = -1;
		Scene::Id g_pWeaponRealHandle = -1;
		Scene::Id g_pDaggerTang = -1;
		Scene::Id                   g_pVise = -1;
		bool                        g_isIronDaggerProto = false;
		Scene::WeaponHandleMetrics  g_weaponMetrics{};
		bool                        g_weaponViseLayoutApplied = false;
		Vec3                        g_handlePommelWorld{};
		bool                        g_hasHandlePommelWorld = false;

		struct ClutterProp
		{
			Scene::Id id = -1;
			Vec3      pos{};
			double    yaw = 0.0;
			double    pitch = 0.0;
			double    size = 40.0;
			int       fitMode = 1; // 1 = altura Z, 2 = footprint XY
		};
		std::vector<ClutterProp> g_clutter;

		bool   g_usingNativeWorkbench = false;
		bool   g_usingNativeTable = false;
		bool   g_usingNativeForge = false;
		bool   g_usingNativeBellowsPart = false;
		bool   g_usingNativeRopePart = false;
		bool   g_usingNativeAnvil = false;
		bool   g_usingNativeTub = false;
		bool   g_usingNativeSmelter = false;
		bool   g_usingNativeGrindstone = false;
		double g_groundZ = -52.0;

		HandTool    g_handTool = HandTool::None;
		HoverTarget g_hover = HoverTarget::None;
		double      g_visualShape = 0.0;
		Vec3        g_coalChunkPos{ L::kCoalPileX, L::kCoalPileY, -10.0 };
		bool        g_coalTossing = false;
		float       g_coalTossTime = 0.0f;
		Vec3        g_coalTossStart{};
		Vec3        g_coalTossEnd{};
		bool        g_coalTossToSmelter = false;
		Vec3        g_cruciblePos{ L::kSmelterMouthX, L::kSmelterMouthY, L::kSmelterMouthZ };
		float       g_crucibleTilt = 0.0f;
		float       g_pourDropAcc = 0.0f;

		// Camera 100% livre controlada pelo jogador (A/D ou setas + Scroll zoom + edge-scroll ao arrastar!)
		double g_camPanX = -32.0;
		float  g_camZoomOffset = 0.0f;
		float  g_outputPitch = 0.0f;
		bool   g_draggingOutput = false;
		float  g_dragOutLastX = 0.0f;
		float  g_dragOutLastY = 0.0f;

		// Posicoes reais medidas na GPU
		Vec3   g_hearthFirePos{ L::kHearthX, L::kHearthY, L::kCoalsZ };
		Vec3   g_bellowsPos{ L::kHearthX - 18.0, L::kHearthY - 46.0, L::kCoalsZ + 18.0 };
		Vec3   g_ropeTopPos{ L::kHearthX - 18.0, L::kHearthY - 46.0, L::kCoalsZ + 90.0 };
		Vec3   g_smelterMouthPos{ L::kSmelterMouthX, L::kSmelterMouthY, L::kSmelterMouthZ };
		Vec3   g_smelterDoorPos{ L::kSmelterX + 36.0, L::kSmelterY - 38.0, 22.0 };
		Vec3   g_smelterSpoutPos{ L::kSmelterX - 38.0, L::kSmelterY - 52.0, -16.0 };
		Vec3   g_smelterFireboxPos{ L::kSmelterX + 34.0, L::kSmelterY - 44.0, -24.0 };
		Vec3   g_smelterBodyPos{ L::kSmelterX, L::kSmelterY, 18.0 };
		double g_anvilTopZ = L::kAnvilTopZ;
		double g_tubTopZ = L::kTubTopZ;
		double g_tubInnerR = 16.0;
		Vec3   g_grindWheelCenter{ L::kGrindX, L::kGrindY, -26.5 };
		double g_grindWheelTopZ = -12.0;
		Vec3   g_viseClampPos{ L::kViseX, L::kViseY, L::kViseZ + 4.8 };
		double g_visePieceTopZ = 3.2;
		double g_viseHandleTopZ = 3.2;

		// Animacao da pa jogando carvao na Fundicao (com delay natural)
		float g_shovelAnim = 0.0f;
		bool  g_shovelDumped = false;

		// Animacao, arraste e feedback
		Vec3                  g_piecePos{ L::kHearthX + 34.0, L::kHearthY - 26.0, L::kCoalsZ + 2.0 };
		Vec3                  g_hammerImpactPos{ L::kAnvilX, L::kAnvilY, L::kAnvilTopZ + 3.0 };
		bool                  g_hammerStriking = false;
		float                 g_hammerStrikeTime = 0.0f;
		float                 g_hammerStrikeCharge = 0.5f;
		float                 g_hammerStrikeIntensity = 1.0f;
		float                 g_hammerImpactFlash = 0.0f;
		float                 g_strikeDeformAnim = 0.0f;
		float                 g_handleSeatVisual = 0.0f;
		float                 g_viseTapHammerAnim = 0.0f;
		bool                  g_viseTapHammerAxial = false;
		Vec3                  g_viseTapHammerPos{};
		float                 g_resultLockTimer = 0.0f;
		SmoothPose            g_hammerPose{};
		SmoothPose            g_tongsPose{};
		SmoothPose            g_whetstonePose{};
		SmoothPose            g_cruciblePose{};
		float                 g_bellowsSoundCd = 0.0f;
		float                 g_screenFlash = 0.0f;
		float                 g_outputSpin = 0.0f;
		float                 g_time = 0.0f;
		float                 g_flameSpawnAcc = 0.0f;
		float                 g_emberSpawnAcc = 0.0f;
		float                 g_smelterSparkAcc = 0.0f;
		float                 g_steamSpawnAcc = 0.0f;
		float                 g_overheatSmokeAcc = 0.0f;
		float                 g_sharpenSparkAcc = 0.0f;
		float                 g_bellowsDragAnchorY = 0.0f;
		std::vector<Particle> g_particles;

		std::string g_toastText;
		ImU32       g_toastColor = Ui::kGold;
		float       g_toastTimer = 0.0f;

		float g_mouseX = 960.0f;
		float g_mouseY = 540.0f;
		bool  g_pendingCloseConfirm = false;
		bool  g_pendingCancel = false;
		bool  g_snapCameraNext = true;

		void Toast(const std::string& a_msg, ImU32 a_col = Ui::kGold, float a_sec = 2.4f)
		{
			g_toastText = a_msg;
			g_toastColor = a_col;
			g_toastTimer = a_sec;
		}

		// Armadura e Escudo recebem acabamento sobre a manta de couro no CENTRO da bancada (fora da morsa!)
		bool UsesBenchFinish()
		{
			return g_sim.Mode() == af::CraftMode::SmeltArmor || g_sim.Mode() == af::CraftMode::SmeltShield;
		}

		// Orientacao e centro real da peca no acabamento (Morsa ou centro da Bancada):
		// - Adagas/Espadas/Espadoes: vertical (-pi/2) com a LAMINA presa dentro da fenda vertical dos mordentes e guarda/cabo livres acima!
		// - Machados/Macas/Martelos: vertical (+pi/2) com o CABO preso dentro da fenda vertical e a cabeca livre acima para amolar/rebitar!
		// - Armaduras/Escudos: horizontais/em pe sobre a manta de couro limpa no centro da bancada.
		// - Kits: horizontais apoiados na morsa.
		double VisePieceYaw()
		{
			if (g_sim.IsSmeltMode()) {
				return 0.0;
			}
			switch (g_sim.Shape()) {
			case af::WeaponShape::WarAxe:
			case af::WeaponShape::Battleaxe:
			case af::WeaponShape::Mace:
			case af::WeaponShape::Warhammer:
				return kPi * 0.5;
			default:
				return -kPi * 0.5;
			}
		}

		Vec3 VisePieceCenter()
		{
			if (UsesBenchFinish()) {
				return { L::kMoldWorkX, L::kMoldWorkY, 0.72 };
			}
			if (g_sim.IsSmeltMode()) {
				return g_viseClampPos + Vec3{ 0.0, 2.0, 2.4 };
			}
			switch (g_sim.Shape()) {
			case af::WeaponShape::Dagger:
				return g_viseClampPos + Vec3{ 0.0, 6.0, 0.0 };
			case af::WeaponShape::Sword:
			case af::WeaponShape::Crossbow:
			case af::WeaponShape::Generic:
				return g_viseClampPos + Vec3{ 0.0, 6.2, 0.0 };
			case af::WeaponShape::Greatsword:
				return g_viseClampPos + Vec3{ 0.0, 6.6, 0.0 };
			case af::WeaponShape::WarAxe:
			case af::WeaponShape::Battleaxe:
			case af::WeaponShape::Mace:
			case af::WeaponShape::Warhammer:
				return g_viseClampPos + Vec3{ 0.0, 5.4, 0.0 };
			default:
				return g_viseClampPos + Vec3{ 0.0, 6.0, 0.0 };
			}
		}

		// Altura Z local real da superficie da peca no acabamento (acompanha o domo da Armadura/Escudo para rebites ficarem rentes!)
		double ViseSurfaceZ(double a_lx, double a_ly)
		{
			const Vec3 center = VisePieceCenter();
			if (!UsesBenchFinish()) {
				if (g_isIronDaggerProto) {
					const auto& st = g_sim.CurrentViseStep();
					if ((st.kind == af::ViseActionKind::Rivet || st.kind == af::ViseActionKind::Clamp) && g_viseHandleTopZ > center.z + 0.5) {
						return g_viseHandleTopZ;
					}
					if (g_visePieceTopZ > center.z + 1.8) {
						return g_visePieceTopZ;
					}
				}
				return center.z + 1.8;
			}
			const double pieceH = (std::max)(1.2, g_visePieceTopZ - center.z);
			if (g_sim.Mode() == af::CraftMode::SmeltArmor) {
				if (g_sim.Shape() == af::WeaponShape::ArmorHelmet) {
					// Capacete 3D hemisferico (calibrado direto nos vertices de Shape_Helmet_6.nif)
					const double u = a_lx / 0.628;
					const double v = a_ly / 0.818;
					const double r2 = u * u + v * v;
					const double domeFrac = (r2 < 0.98) ? (0.10 + 0.90 * std::sqrt((std::max)(0.0, 1.0 - r2))) : 0.16;
					return center.z + pieceH * domeFrac;
				}
				if (g_sim.Shape() == af::WeaponShape::ArmorBoots) {
					// Par de Botas (calibrado direto em Shape_Boots_6.nif: joelheira ly=+0.72 -> 0.50, crista ly=0 -> 1.0)
					const double dx = (std::abs(a_lx) - 0.565) / 0.34;
					const double dy = (a_ly + 0.04) / 0.96;
					const double fx = std::pow((std::max)(0.0, 1.0 - 0.85 * dx * dx), 1.35);
					const double fy = std::pow((std::max)(0.0, 1.0 - 0.76 * dy * dy), 1.30);
					const double domeFrac = Clamp(0.20 + 0.80 * fx * fy, 0.22, 1.0);
					return center.z + pieceH * domeFrac;
				}
				if (g_sim.Shape() == af::WeaponShape::ArmorGauntlets) {
					// Par de Manoplas (calibrado direto em Shape_Gauntlets_6.nif)
					const double dx = (std::abs(a_lx) - 0.570) / 0.34;
					const double dy = (a_ly + 0.08) / 1.05;
					const double fx = std::pow((std::max)(0.0, 1.0 - 0.82 * dx * dx), 1.25);
					const double fy = std::pow((std::max)(0.0, 1.0 - 0.68 * dy * dy), 1.15);
					const double domeFrac = Clamp(0.22 + 0.78 * fx * fy, 0.22, 1.0);
					return center.z + pieceH * domeFrac;
				}
				// Peitoral (calibrado direto em Shape_Armor_6.nif: centro=1.0, ombros e laterais=0.25..0.35)
				const double u = (std::min)(1.0, std::abs(a_lx) / 0.88);
				const double v = (std::min)(1.0, std::abs(a_ly - 0.04) / 1.15);
				const double fx = std::pow((std::max)(0.0, 1.0 - u * u), 2.20);
				const double fy = std::pow((std::max)(0.0, 1.0 - 0.94 * v * v), 1.35);
				const double domeFrac = Clamp(0.21 + 0.79 * fx * fy, 0.20, 1.0);
				return center.z + pieceH * domeFrac;
			}
			// Escudo: domo radial central
			const double r2 = a_lx * a_lx + a_ly * a_ly;
			const double domeFrac = Clamp(1.0 - 0.64 * r2, 0.26, 1.0);
			return center.z + pieceH * domeFrac;
		}

		Vec3 ViseLocalToWorld(double a_lx, double a_ly)
		{
			if (g_sim.IsGrindWheelStep()) {
				const Vec3 off = RotZ(L::kGrindYaw).Rotate(Vec3{ a_lx * 18.0, a_ly * 12.0, 0.0 });
				return { g_grindWheelCenter.x + off.x, g_grindWheelCenter.y + off.y, g_grindWheelTopZ + 0.6 };
			}
			const Vec3   center = VisePieceCenter();
			const double yaw = VisePieceYaw();
			const double sx = UsesBenchFinish() ? 19.5 : 18.0;
			const double sy = UsesBenchFinish() ? 16.5 : 13.0;
			const double planeZ = ViseSurfaceZ(a_lx, a_ly);
			const Vec3   off = RotZ(yaw).Rotate(Vec3{ a_lx * sx, a_ly * sy, 0.0 });
			return { center.x + off.x, center.y + off.y, planeZ };
		}

		void ScreenToViseLocal(float a_sx, float a_sy, double& a_outLx, double& a_outLy)
		{
			if (g_sim.IsGrindWheelStep()) {
				double wx = g_grindWheelCenter.x, wy = g_grindWheelCenter.y;
				Scene::Unproject(a_sx, a_sy, g_grindWheelTopZ + 0.6, wx, wy);
				const Vec3 local = RotZ(-L::kGrindYaw).Rotate(Vec3{ wx - g_grindWheelCenter.x, wy - g_grindWheelCenter.y, 0.0 });
				a_outLx = local.x / 18.0;
				a_outLy = local.y / 12.0;
				return;
			}
			const Vec3   center = VisePieceCenter();
			const double yaw = VisePieceYaw();
			const double sx = UsesBenchFinish() ? 19.5 : 18.0;
			const double sy = UsesBenchFinish() ? 16.5 : 13.0;
			double       planeZ = UsesBenchFinish() ? g_visePieceTopZ : (center.z + 1.8);
			const int    iters = (UsesBenchFinish() && g_sim.Shape() == af::WeaponShape::ArmorHelmet) ? 3 : 1;
			double       wx = center.x, wy = center.y;
			for (int it = 0; it < iters; ++it) {
				Scene::Unproject(a_sx, a_sy, planeZ, wx, wy);
				const Vec3 local = RotZ(-yaw).Rotate(Vec3{ wx - center.x, wy - center.y, 0.0 });
				a_outLx = local.x / sx;
				a_outLy = local.y / sy;
				if (it + 1 < iters) {
					planeZ = ViseSurfaceZ(a_outLx, a_outLy);
				}
			}
		}

		int RequiredMoldIndex()
		{
			switch (g_sim.Mode()) {
			case af::CraftMode::SmeltKit:    return 1;
			case af::CraftMode::SmeltArmor:  return 2;
			case af::CraftMode::SmeltShield: return 3;
			default:                         return 0;
			}
		}

		bool IsActiveMoldOnBench()
		{
			const int req = RequiredMoldIndex();
			return req != 0 && g_benchMold == req;
		}

		bool CanSwapBenchMold()
		{
			if (g_sim.CurrentStage() == af::Stage::CastMold &&
			    (g_sim.PourProgress() > 0.02 || g_sim.Location() == af::PieceLocation::Mold)) {
				return false;
			}
			return true;
		}

		Vec3 ShelfMoldPos(int a_idx)
		{
			// 1=Kit (hy=7.3, sc=1.12), 2=Armor (hy=9.9, sc=1.12), 3=Shield (hy=11.5, sc=1.08), inclinados 73 graus!
			static constexpr double kSinTilt = 0.956304756; // sin(73 deg)
			switch (a_idx) {
			case 1:  return { L::kMoldKitX, L::kMoldY, g_moldShelfTopZ + 7.3 * 1.12 * kSinTilt + 0.3 };
			case 2:  return { L::kMoldArmorX, L::kMoldY, g_moldShelfTopZ + 9.9 * 1.12 * kSinTilt + 0.3 };
			default: return { L::kMoldShieldX, L::kMoldY, g_moldShelfTopZ + 11.5 * 1.08 * kSinTilt + 0.3 };
			}
		}

		Vec3 ActiveMoldPos()
		{
			if (IsActiveMoldOnBench()) {
				return { L::kMoldWorkX, L::kMoldWorkY, 3.6 };
			}
			const int req = RequiredMoldIndex();
			return req != 0 ? ShelfMoldPos(req) : Vec3{ L::kMoldWorkX, L::kMoldWorkY, 3.6 };
		}

		const char* ActiveMoldLabel()
		{
			switch (g_sim.Mode()) {
			case af::CraftMode::SmeltKit:    return "Molde de Ferramenta";
			case af::CraftMode::SmeltShield: return "Molde de Escudo";
			default:
				switch (g_sim.Shape()) {
				case af::WeaponShape::ArmorHelmet:    return "Molde de Capacete";
				case af::WeaponShape::ArmorBoots:     return "Molde de Botas";
				case af::WeaponShape::ArmorGauntlets: return "Molde de Manoplas";
				default:                              return "Molde de Peitoral";
				}
			}
		}

		const char* ArmorMoldMeshPath(af::WeaponShape a_shape)
		{
			switch (a_shape) {
			case af::WeaponShape::ArmorHelmet:    return "AetheriusForja\\ForgeMoldHelmet.nif";
			case af::WeaponShape::ArmorBoots:     return "AetheriusForja\\ForgeMoldBoots.nif";
			case af::WeaponShape::ArmorGauntlets: return "AetheriusForja\\ForgeMoldGauntlets.nif";
			default:                              return "AetheriusForja\\ForgeMoldArmor.nif";
			}
		}

		const char* ArmorMoltenFillMeshPath(af::WeaponShape a_shape)
		{
			switch (a_shape) {
			case af::WeaponShape::ArmorHelmet:    return "AetheriusForja\\ForgeMoltenFill_Helmet.nif";
			case af::WeaponShape::ArmorBoots:     return "AetheriusForja\\ForgeMoltenFill_Boots.nif";
			case af::WeaponShape::ArmorGauntlets: return "AetheriusForja\\ForgeMoltenFill_Gauntlets.nif";
			default:                              return "AetheriusForja\\ForgeMoltenFill_Armor.nif";
			}
		}

		bool PlaceFitted(
			Scene::Id   a_id,
			const Vec3& a_target,
			const Quat& a_rot,
			double      a_desiredSize,
			int         a_fitMode = 0,
			int         a_anchorZ = 0,
			bool        a_alignLongToX = false,
			float       a_stretchX = 1.0f,
			float       a_stretchY = 1.0f,
			float       a_stretchZ = 1.0f,
			double*     a_outScale = nullptr)
		{
			if (!Scene::Valid(a_id)) {
				return false;
			}
			Vec3 bmin{}, bmax{};
			if (!Scene::Bounds(a_id, bmin, bmax)) {
				Scene::Hide(a_id, true);
				return false;
			}
			const Vec3   sz = bmax - bmin;
			const double dx = (std::max)(0.01, sz.x);
			const double dy = (std::max)(0.01, sz.y);
			const double dz = (std::max)(0.01, sz.z);

			double refDim = (std::max)({ dx, dy, dz });
			if (a_fitMode == 1) {
				refDim = dz;
			} else if (a_fitMode == 2) {
				refDim = (std::max)(dx, dy);
			}
			const double scale = a_desiredSize / refDim;
			if (a_outScale) {
				*a_outScale = scale;
			}

			Quat finalRot = a_rot;
			if (a_alignLongToX) {
				if (dz > dx * 1.15 && dz > dy * 1.15) {
					finalRot = finalRot * RotY(kPi * 0.5);
				} else if (dy > dx * 1.15) {
					finalRot = finalRot * RotZ(kPi * 0.5);
				}
			}

			Vec3 pivot{
				(bmin.x + bmax.x) * 0.5,
				(bmin.y + bmax.y) * 0.5,
				(a_anchorZ == 0) ? bmin.z : ((a_anchorZ == 1) ? bmax.z : (bmin.z + bmax.z) * 0.5)
			};
			Vec3 scaledPivot{ pivot.x * scale * a_stretchX, pivot.y * scale * a_stretchY, pivot.z * scale * a_stretchZ };
			Vec3 pos = a_target - finalRot.Rotate(scaledPivot);

			Scene::Hide(a_id, false);
			Scene::Place(a_id, pos, finalRot, static_cast<float>(scale));
			Scene::Stretch(a_id, a_stretchX, a_stretchY, a_stretchZ);
			return true;
		}

		bool IsExcludedFromHandleAssembly(const std::string& a_lowPlugin, const std::string& a_lowModel, const std::string& a_lowName, std::uint32_t a_localFormId)
		{
			// Exclui armas sem empunhadura metalica/guarda tradicional:
			// Novato: Espada de Madeira, Navalha e Faca de mesa
			// Especialista: Espada de Renegado (osso/pedra amarrada) e Espada Falmer / Falmer Afiada (quitina organica)
			const bool isSkyrimEsm = a_lowPlugin.empty() || a_lowPlugin == "skyrim.esm";
			const bool isHearthFires = a_lowPlugin.empty() || a_lowPlugin == "hearthfires.esm";
			if (isHearthFires && a_localFormId == 0x00004D91u) {
				return true;
			}
			if (isSkyrimEsm &&
			    (a_localFormId == 0x000426C8u || a_localFormId == 0x0001F25Au ||
			     a_localFormId == 0x000CADE9u || a_localFormId == 0x0002E6D1u || a_localFormId == 0x0006F6FFu)) {
				return true;
			}
			if (a_lowModel.find("woodensword") != std::string::npos || a_lowName.find("espada de madeira") != std::string::npos ||
			    a_lowName.find("wooden sword") != std::string::npos) {
				return true;
			}
			if (a_lowModel.find("shiv") != std::string::npos || a_lowName.find("navalha") != std::string::npos ||
			    a_lowName.find("shiv") != std::string::npos) {
				return true;
			}
			if (a_lowModel.find("basicknife") != std::string::npos || a_lowModel.find("knife01") != std::string::npos) {
				return true;
			}
			if (a_lowModel.find("forsworn") != std::string::npos || a_lowName.find("renegado") != std::string::npos ||
			    a_lowName.find("forsworn") != std::string::npos) {
				return true;
			}
			if (a_lowModel.find("falmer") != std::string::npos || a_lowName.find("falmer") != std::string::npos) {
				return true;
			}
			return false;
		}

		double DefaultWeaponHandleFrac(af::WeaponShape a_shape)
		{
			switch (a_shape) {
			case af::WeaponShape::Dagger:     return 0.348;
			case af::WeaponShape::Sword:      return 0.235;
			case af::WeaponShape::Greatsword: return 0.265;
			default:                          return 0.280;
			}
		}

		double WeaponRealDisplayLength(af::WeaponShape a_shape, af::PieceLocation a_loc, bool a_inGrind, bool a_held)
		{
			// Tamanhos reais coerentes com a moldagem na bigorna e imponentes na morsa (Espada 2H grande de verdade!)
			if (a_loc == af::PieceLocation::Quench && !a_held) {
				switch (a_shape) {
				case af::WeaponShape::Dagger:     return 34.0;
				case af::WeaponShape::Sword:      return 48.0;
				case af::WeaponShape::Greatsword: return 56.0;
				default:                          return 42.0;
				}
			}
			if (a_loc == af::PieceLocation::Vise && !a_held) {
				if (a_inGrind) {
					switch (a_shape) {
					case af::WeaponShape::Dagger:     return 36.0;
					case af::WeaponShape::Sword:      return 62.0;
					case af::WeaponShape::Greatsword: return 80.0;
					default:                          return 52.0;
					}
				}
				switch (a_shape) {
				case af::WeaponShape::Dagger:     return 36.0;
				case af::WeaponShape::Sword:      return 62.0;
				case af::WeaponShape::Greatsword: return 84.0;
				default:                          return 50.0;
				}
			}
			switch (a_shape) {
			case af::WeaponShape::Dagger:     return 34.0;
			case af::WeaponShape::Sword:      return 62.0;
			case af::WeaponShape::Greatsword: return 84.0;
			default:                          return 50.0;
			}
		}

		Quat QuatFromRows3x3(const Vec3& r0, const Vec3& r1, const Vec3& r2)
		{
			// Converte matriz ortogonal R (onde v' = { r0.v, r1.v, r2.v }) em quaternion unitario
			const double m00 = r0.x, m01 = r0.y, m02 = r0.z;
			const double m10 = r1.x, m11 = r1.y, m12 = r1.z;
			const double m20 = r2.x, m21 = r2.y, m22 = r2.z;
			const double tr = m00 + m11 + m22;
			Quat         q{};
			if (tr > 0.0) {
				const double s = std::sqrt(tr + 1.0) * 2.0;
				q.w = 0.25 * s;
				q.x = (m21 - m12) / s;
				q.y = (m02 - m20) / s;
				q.z = (m10 - m01) / s;
			} else if (m00 > m11 && m00 > m22) {
				const double s = std::sqrt(1.0 + m00 - m11 - m22) * 2.0;
				q.w = (m21 - m12) / s;
				q.x = 0.25 * s;
				q.y = (m01 + m10) / s;
				q.z = (m02 + m20) / s;
			} else if (m11 > m22) {
				const double s = std::sqrt(1.0 + m11 - m00 - m22) * 2.0;
				q.w = (m02 - m20) / s;
				q.x = (m01 + m10) / s;
				q.y = 0.25 * s;
				q.z = (m12 + m21) / s;
			} else {
				const double s = std::sqrt(1.0 + m22 - m00 - m11) * 2.0;
				q.w = (m10 - m01) / s;
				q.x = (m02 + m20) / s;
				q.y = (m12 + m21) / s;
				q.z = 0.25 * s;
			}
			q.Normalize();
			return q;
		}

		Quat WeaponRealAlignRot(const Scene::WeaponHandleMetrics& a_m)
		{
			auto axisVec = [](int ax) -> Vec3 {
				if (ax == 0) return { 1.0, 0.0, 0.0 };
				if (ax == 1) return { 0.0, 1.0, 0.0 };
				return { 0.0, 0.0, 1.0 };
			};
			// Mapeia: cabo (+handleSign em longAxis) -> +X, espessura fina (thickAxis) -> +Z, largura (wideAxis) -> +Y (mao direita!)
			const Vec3 srcLong = axisVec(a_m.longAxis) * a_m.handleSign;
			const Vec3 srcThick = axisVec(a_m.thickAxis);
			const Vec3 srcWide = srcThick.Cross(srcLong).Normalized();
			return QuatFromRows3x3(srcLong, srcWide, srcThick);
		}

		bool PlaceWeaponReal(
			Scene::Id                         a_id,
			const Vec3&                       a_target,
			const Quat&                       a_rot,
			double                            a_desiredLen,
			const Scene::WeaponHandleMetrics* a_metrics,
			double*                           a_outScale = nullptr)
		{
			if (!a_metrics || !a_metrics->ready) {
				return PlaceFitted(a_id, a_target, a_rot, a_desiredLen, 0, 2, true, 1.0f, 1.0f, 1.0f, a_outScale);
			}
			if (!Scene::Valid(a_id)) {
				return false;
			}
			Vec3 bmin{}, bmax{};
			if (!Scene::Bounds(a_id, bmin, bmax)) {
				Scene::Hide(a_id, true);
				return false;
			}
			const Vec3   sz = bmax - bmin;
			const double dims[3] = { (std::max)(0.01, sz.x), (std::max)(0.01, sz.y), (std::max)(0.01, sz.z) };
			const double scale = a_desiredLen / dims[a_metrics->longAxis];
			if (a_outScale) {
				*a_outScale = scale;
			}
			const Quat finalRot = a_rot * WeaponRealAlignRot(*a_metrics);
			const Vec3 pivot = (bmin + bmax) * 0.5;
			const Vec3 pos = a_target - finalRot.Rotate(pivot * scale);
			Scene::Hide(a_id, false);
			Scene::Place(a_id, pos, finalRot, static_cast<float>(scale));
			Scene::Stretch(a_id, 1.0f, 1.0f, 1.0f);
			return true;
		}

		bool PlaceFittedSmooth(
			Scene::Id   a_id,
			SmoothPose& a_pose,
			const Vec3& a_target,
			const Quat& a_rot,
			double      a_desiredSize,
			int         a_fitMode,
			int         a_anchorZ,
			bool        a_alignLongToX,
			float       a_dt,
			double      a_speed,
			double      a_arcMaxZ = 6.5)
		{
			if (!Scene::Valid(a_id)) {
				return false;
			}
			Vec3 bmin{}, bmax{};
			if (!Scene::Bounds(a_id, bmin, bmax)) {
				Scene::Hide(a_id, true);
				return false;
			}
			const Vec3   sz = bmax - bmin;
			const double dx = (std::max)(0.01, sz.x);
			const double dy = (std::max)(0.01, sz.y);
			const double dz = (std::max)(0.01, sz.z);
			double       refDim = (std::max)({ dx, dy, dz });
			if (a_fitMode == 1) refDim = dz;
			else if (a_fitMode == 2) refDim = (std::max)(dx, dy);
			const double scale = a_desiredSize / refDim;

			Quat finalRot = a_rot;
			if (a_alignLongToX) {
				if (dz > dx * 1.15 && dz > dy * 1.15) finalRot = finalRot * RotY(kPi * 0.5);
				else if (dy > dx * 1.15) finalRot = finalRot * RotZ(kPi * 0.5);
			}
			Vec3 pivot{
				(bmin.x + bmax.x) * 0.5,
				(bmin.y + bmax.y) * 0.5,
				(a_anchorZ == 0) ? bmin.z : ((a_anchorZ == 1) ? bmax.z : (bmin.z + bmax.z) * 0.5)
			};
			Vec3 dstPos = a_target - finalRot.Rotate(pivot * scale);
			StepSmoothPose(a_pose, dstPos, finalRot, scale, a_dt, a_speed, a_arcMaxZ);

			Scene::Hide(a_id, false);
			Scene::Place(a_id, a_pose.pos, a_pose.rot, static_cast<float>(a_pose.scale));
			Scene::Stretch(a_id, 1.0f, 1.0f, 1.0f);
			return true;
		}

		float ScreenDistTo(const Vec3& a_worldPos, float a_mx, float a_my)
		{
			float sx = 0.0f, sy = 0.0f;
			if (!Scene::Project(a_worldPos, sx, sy)) {
				return 1e9f;
			}
			return std::hypot(a_mx - sx, a_my - sy);
		}

		// Distancia em pixels ate um segmento 3D projetado (usado na corda inteira do fole!)
		float ScreenDistToSegment(const Vec3& a_p0, const Vec3& a_p1, float a_mx, float a_my)
		{
			float x0 = 0.0f, y0 = 0.0f, x1 = 0.0f, y1 = 0.0f;
			if (!Scene::Project(a_p0, x0, y0) || !Scene::Project(a_p1, x1, y1)) {
				return ScreenDistTo(a_p0, a_mx, a_my);
			}
			const float dx = x1 - x0;
			const float dy = y1 - y0;
			const float lenSq = dx * dx + dy * dy;
			if (lenSq < 1e-3f) {
				return std::hypot(a_mx - x0, a_my - y0);
			}
			const float t = std::clamp(((a_mx - x0) * dx + (a_my - y0) * dy) / lenSq, 0.0f, 1.0f);
			return std::hypot(a_mx - (x0 + dx * t), a_my - (y0 + dy * t));
		}

		Scene::Id AddWithFallback(const std::vector<std::string>& a_candidates, int* a_pickedIndex = nullptr)
		{
			for (std::size_t i = 0; i < a_candidates.size(); ++i) {
				if (a_candidates[i].empty()) {
					continue;
				}
				Scene::Id id = Scene::Add(a_candidates[i]);
				if (Scene::Valid(id)) {
					if (a_pickedIndex) {
						*a_pickedIndex = static_cast<int>(i);
					}
					return id;
				}
			}
			if (a_pickedIndex) {
				*a_pickedIndex = -1;
			}
			return -1;
		}

		// Aplica destaque diegetico suave direto no prop 3D (hover ou objetivo ativo)
		void SetPropHighlight(Scene::Id a_id, float a_strength, float a_r = 1.0f, float a_g = 0.78f, float a_b = 0.36f)
		{
			if (!Scene::Valid(a_id)) {
				return;
			}
			auto& lk = Scene::LookOf(a_id);
			if (a_strength > 0.005f) {
				const float pulse = 0.78f + 0.22f * std::sin(g_time * 5.2f);
				const float s = a_strength * pulse;
				lk.emissive[0] = a_r * s * 0.32f;
				lk.emissive[1] = a_g * s * 0.26f;
				lk.emissive[2] = a_b * s * 0.14f;
			} else {
				lk.emissive[0] = lk.emissive[1] = lk.emissive[2] = 0.0f;
			}
		}

		// Aplica cor/material real da receita + incandescencia termica + hover na peca em forja!
		void ApplyMaterialLook(Scene::Id a_id, double a_temp, float a_emissiveScale = 0.95f, bool a_hovered = false)
		{
			if (!Scene::Valid(a_id)) {
				return;
			}
			auto& lk = Scene::LookOf(a_id);
			lk.tint[0] = g_matVis.tint[0];
			lk.tint[1] = g_matVis.tint[1];
			lk.tint[2] = g_matVis.tint[2];
			lk.lift[0] = g_matVis.lift[0];
			lk.lift[1] = g_matVis.lift[1];
			lk.lift[2] = g_matVis.lift[2];
			lk.lift[3] = g_matVis.lift[3];

			float em[3]{};
			MetalEmissive(a_temp, em, a_emissiveScale);
			lk.emissive[0] = em[0] + g_matVis.residualEmissive[0];
			lk.emissive[1] = em[1] + g_matVis.residualEmissive[1];
			lk.emissive[2] = em[2] + g_matVis.residualEmissive[2];
			if (a_hovered) {
				const float p = 0.16f + 0.06f * std::sin(g_time * 5.5f);
				lk.emissive[0] += p * 1.0f;
				lk.emissive[1] += p * 0.82f;
				lk.emissive[2] += p * 0.42f;
			}
		}

		void SpawnSparks(const Vec3& a_origin, int a_count, float a_speed = 42.0f, float a_hotness = 0.8f)
		{
			const float hot = static_cast<float>(Clamp(a_hotness, 0.0, 1.0));
			for (int i = 0; i < a_count; ++i) {
				Particle p{};
				p.pos = a_origin;
				const float ang = Rand01() * static_cast<float>(2.0 * kPi);
				const float spd = a_speed * (0.40f + 0.90f * Rand01());
				p.vel = { std::cos(ang) * spd, std::sin(ang) * spd, (18.0 + 44.0 * Rand01()) * (0.55 + 0.55 * hot) };
				p.life = (0.24f + 0.46f * Rand01()) * (0.65f + 0.50f * hot);
				p.size = (0.48f + 0.68f * Rand01()) * (0.72f + 0.48f * hot);
				p.stretch = 1.45f + 0.95f * hot;
				p.seed = Rand01() * 100.0f;
				p.kind = Render3D::Sprite::Kind::Ember;
				// Muito quente: branco-dourado vivo; menos quente: laranja-avermelhado escuro
				p.color[0] = 1.0f;
				p.color[1] = 0.25f + 0.72f * hot * (0.75f + 0.25f * Rand01());
				p.color[2] = 0.04f + 0.52f * std::pow(hot, 2.0f) * Rand01();
				p.color[3] = 0.75f + 0.25f * hot;
				g_particles.push_back(p);
			}
		}

		// Particulas de faiscas proporcionais a temperatura do metal ao martelar (jato rasante + arco alto!)
		void SpawnHammerSparks(const Vec3& a_origin, double a_metalTemp, float a_forceScale, bool a_goodStrike)
		{
			const double hotT = Clamp((a_metalTemp - 0.34) / 0.62, 0.0, 1.0);
			if (hotT <= 0.03) {
				return; // Metal frio nao solta faisca!
			}
			const int   baseCount = a_goodStrike ? 54 : 24;
			const int   count = (std::max)(2, static_cast<int>(std::round(baseCount * std::pow(hotT, 1.35) * a_forceScale)));
			const float speed = static_cast<float>((26.0 + 48.0 * hotT) * (0.78 + 0.45 * a_forceScale));
			SpawnSparks(a_origin, count, speed, static_cast<float>(hotT));

			// Segunda camada: faiscas rasantes rapidas espirrando sobre a bigorna em material muito quente!
			if (hotT > 0.45 && a_goodStrike) {
				const int spray = static_cast<int>(16 * hotT * a_forceScale);
				for (int i = 0; i < spray; ++i) {
					Particle p{};
					p.pos = a_origin;
					const float ang = Rand01() * static_cast<float>(2.0 * kPi);
					const float spd = speed * (1.25f + 0.65f * Rand01());
					p.vel = { std::cos(ang) * spd, std::sin(ang) * spd, 6.0 + 16.0 * Rand01() };
					p.life = 0.18f + 0.24f * Rand01();
					p.size = 0.72f + 0.65f * Rand01();
					p.stretch = 2.6f;
					p.seed = Rand01() * 100.0f;
					p.kind = Render3D::Sprite::Kind::Ember;
					p.color[0] = 1.0f;
					p.color[1] = 0.80f + 0.20f * static_cast<float>(hotT);
					p.color[2] = 0.45f * static_cast<float>(hotT);
					p.color[3] = 1.0f;
					g_particles.push_back(p);
				}
			}
		}

		void SpawnCoalDust(const Vec3& a_origin, int a_count)
		{
			for (int i = 0; i < a_count; ++i) {
				Particle p{};
				p.pos = {
					a_origin.x + (Rand01() - 0.5) * 14.0,
					a_origin.y + (Rand01() - 0.5) * 14.0,
					a_origin.z + 1.5
				};
				p.vel = { (Rand01() - 0.5) * 12.0, (Rand01() - 0.5) * 12.0, 10.0 + 12.0 * Rand01() };
				p.life = 0.65f + 0.55f * Rand01();
				p.size = 3.2f + 2.8f * Rand01();
				p.stretch = 1.05f;
				p.seed = Rand01() * 100.0f;
				p.kind = Render3D::Sprite::Kind::Smoke;
				p.color[0] = 0.22f;
				p.color[1] = 0.20f;
				p.color[2] = 0.20f;
				p.color[3] = 0.46f;
				g_particles.push_back(p);
			}
		}

		void SpawnRisingEmber(const Vec3& a_origin, float a_heat)
		{
			Particle p{};
			p.pos = {
				a_origin.x + (Rand01() - 0.5) * 24.0,
				a_origin.y + (Rand01() - 0.5) * 20.0,
				a_origin.z + 2.0
			};
			p.vel = { (Rand01() - 0.5) * 7.5, (Rand01() - 0.5) * 7.5, 16.0 + 24.0 * a_heat * Rand01() };
			p.life = 0.85f + 0.90f * Rand01();
			p.size = 0.55f + 0.55f * Rand01();
			p.stretch = 1.25f;
			p.seed = Rand01() * 100.0f;
			p.kind = Render3D::Sprite::Kind::Glow;
			p.color[0] = 1.0f;
			p.color[1] = 0.46f + 0.34f * a_heat;
			p.color[2] = 0.10f;
			p.color[3] = 0.72f * a_heat;
			g_particles.push_back(p);
		}

		void SpawnSteam(const Vec3& a_origin, int a_count)
		{
			for (int i = 0; i < a_count; ++i) {
				Particle p{};
				p.pos = {
					a_origin.x + (Rand01() - 0.5) * 16.0,
					a_origin.y + (Rand01() - 0.5) * 16.0,
					a_origin.z + Rand01() * 3.0
				};
				p.vel = { (Rand01() - 0.5) * 8.5, (Rand01() - 0.5) * 8.5, 18.0 + 18.0 * Rand01() };
				p.life = 0.95f + 0.80f * Rand01();
				p.size = 5.4f + 4.8f * Rand01();
				p.stretch = 1.18f;
				p.seed = Rand01() * 100.0f;
				p.kind = Render3D::Sprite::Kind::Smoke;
				p.color[0] = 0.88f;
				p.color[1] = 0.91f;
				p.color[2] = 0.95f;
				p.color[3] = 0.56f;
				g_particles.push_back(p);
			}
		}

		void SpawnFlame(const Vec3& a_origin, float a_heat, float a_spread = 18.0f)
		{
			Particle p{};
			p.pos = {
				a_origin.x + (Rand01() - 0.5) * a_spread,
				a_origin.y + (Rand01() - 0.5) * (a_spread * 0.85),
				a_origin.z + 1.0
			};
			p.vel = { (Rand01() - 0.5) * 4.0, (Rand01() - 0.5) * 4.0, 14.0 + 22.0 * a_heat };
			p.life = 0.35f + 0.38f * Rand01();
			p.size = (2.8f + 4.2f * a_heat) * (0.75f + 0.5f * Rand01());
			p.stretch = 1.6f;
			p.seed = Rand01() * 100.0f;
			p.kind = Render3D::Sprite::Kind::Flame;
			p.color[0] = 1.0f;
			p.color[1] = 0.38f + 0.40f * a_heat;
			p.color[2] = 0.08f + 0.14f * a_heat;
			p.color[3] = 0.55f + 0.35f * a_heat;
			g_particles.push_back(p);
		}

		std::string ToLowerStr(std::string s)
		{
			std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
			return s;
		}

		std::string ResolveFormModelPath(const std::string& a_plugin, std::uint32_t a_localId)
		{
			if (a_plugin.empty() || a_localId == 0) {
				return {};
			}
			auto* dh = RE::TESDataHandler::GetSingleton();
			if (!dh) {
				return {};
			}
			auto* form = dh->LookupForm(a_localId, a_plugin);
			if (!form) {
				return {};
			}
			if (auto* model = form->As<RE::TESModel>()) {
				const char* p = model->GetModel();
				if (p && *p) {
					return p;
				}
			}
			if (auto* arma = form->As<RE::TESObjectARMO>()) {
				for (const auto& wm : arma->worldModels) {
					const char* p = wm.GetModel();
					if (p && *p) {
						return p;
					}
				}
			}
			return {};
		}

		std::string PickIngotMeshPath()
		{
			for (const auto& inp : g_session.inputs) {
				const std::string p = ResolveFormModelPath(inp.plugin, inp.localFormId);
				if (!p.empty()) {
					const std::string low = ToLowerStr(p);
					if (low.find("ingot") != std::string::npos || low.find("ore") != std::string::npos) {
						return p;
					}
				}
			}
			if (g_session.materialFamily == "steel" || g_session.materialFamily == "nordic") {
				return "dungeons\\mines\\ore\\ingotsteel.nif";
			}
			if (g_session.materialFamily == "dwemer") {
				return "dungeons\\mines\\ore\\ingotdwarven.nif";
			}
			if (g_session.materialFamily == "orcish") {
				return "dungeons\\mines\\ore\\ingotorichalcum.nif";
			}
			if (g_session.materialFamily == "ebony") {
				return "dungeons\\mines\\ore\\ingotebony.nif";
			}
			return kNativeIngot;
		}

		// Soma a quantidade REAL de lingotes/minerios nos inputs da receita (limitado a 1..5)
		int DetectIngotsRequired()
		{
			int total = 0;
			for (const auto& inp : g_session.inputs) {
				const std::string low = ToLowerStr(inp.name);
				const bool isMetal =
					low.find("ingot") != std::string::npos || low.find("lingote") != std::string::npos ||
					low.find("ore") != std::string::npos || low.find("minério") != std::string::npos || low.find("minerio") != std::string::npos ||
					low.find("barra") != std::string::npos || low.find("stalhrim") != std::string::npos ||
					low.find("malachite") != std::string::npos || low.find("malaquita") != std::string::npos ||
					low.find("moonstone") != std::string::npos || low.find("corundum") != std::string::npos ||
					low.find("corindo") != std::string::npos || low.find("quicksilver") != std::string::npos ||
					low.find("mercúrio") != std::string::npos || low.find("orichalcum") != std::string::npos ||
					low.find("oricalco") != std::string::npos || low.find("ebony") != std::string::npos ||
					low.find("ébano") != std::string::npos || low.find("ebano") != std::string::npos ||
					low.find("iron") != std::string::npos || low.find("ferro") != std::string::npos ||
					low.find("steel") != std::string::npos || low.find("aço") != std::string::npos ||
					low.find("silver") != std::string::npos || low.find("prata") != std::string::npos ||
					low.find("dwarven") != std::string::npos || low.find("dwemer") != std::string::npos ||
					low.find("dragon") != std::string::npos || low.find("dragão") != std::string::npos || low.find("dragao") != std::string::npos;
				const bool isTrim =
					low.find("leather") != std::string::npos || low.find("couro") != std::string::npos ||
					low.find("strip") != std::string::npos || low.find("tira") != std::string::npos ||
					low.find("wood") != std::string::npos || low.find("madeira") != std::string::npos ||
					low.find("lenha") != std::string::npos || low.find("heart") != std::string::npos ||
					low.find("coração") != std::string::npos;
				if (isMetal && !isTrim) {
					total += (std::max)(1, inp.count);
				}
			}
			if (total <= 0) {
				return 1;
			}
			return std::clamp(total, 1, 5);
		}

		// Detecta se a receita usa couro / madeira / tiras (ativa acabamento na Morsa!)
		bool DetectHasLeatherOrWoodTrim()
		{
			for (const auto& inp : g_session.inputs) {
				const std::string low = ToLowerStr(inp.name);
				if (low.find("leather") != std::string::npos || low.find("couro") != std::string::npos ||
				    low.find("strip") != std::string::npos || low.find("tira") != std::string::npos ||
				    low.find("wood") != std::string::npos || low.find("madeira") != std::string::npos ||
				    low.find("lenha") != std::string::npos || low.find("cabo") != std::string::npos ||
				    low.find("hilt") != std::string::npos) {
					return true;
				}
			}
			return false;
		}

		// Detecta modo da receita (Forja de Arma vs Fundicao de Armadura / Escudo / Kit) e o Shape!
		void DetectCraftModeAndShape(af::CraftMode& a_outMode, af::WeaponShape& a_outShape)
		{
			const std::string lowName = ToLowerStr(g_session.outputName);
			const std::string lowCat = ToLowerStr(g_session.category);

			// 1. Kits de Manutencao / Ferramentas -> Molde de Ferramenta!
			if (lowName.find("kit") != std::string::npos || lowName.find("manuten") != std::string::npos ||
			    lowName.find("ferramenta") != std::string::npos || lowName.find("picareta") != std::string::npos ||
			    lowName.find("pickaxe") != std::string::npos || lowName.find("repair") != std::string::npos ||
			    lowCat.find("kit") != std::string::npos || lowCat.find("tool") != std::string::npos) {
				a_outMode = af::CraftMode::SmeltKit;
				a_outShape = af::WeaponShape::ToolKit;
				return;
			}

			// 2. Checagem oficial via TESDataHandler (Weapon vs Armor vs Shield)
			if (!g_session.outputPlugin.empty() && g_session.outputLocalFormId != 0) {
				if (auto* dh = RE::TESDataHandler::GetSingleton()) {
					if (auto* form = dh->LookupForm(g_session.outputLocalFormId, g_session.outputPlugin)) {
						if (auto* armo = form->As<RE::TESObjectARMO>()) {
							using Slot = RE::BGSBipedObjectForm::BipedObjectSlot;
							if (armo->HasPartOf(Slot::kShield) ||
							    armo->HasKeywordString("ArmorShield") ||
							    lowName.find("escudo") != std::string::npos || lowName.find("shield") != std::string::npos) {
								a_outMode = af::CraftMode::SmeltShield;
								a_outShape = af::WeaponShape::Shield;
								return;
							}
							a_outMode = af::CraftMode::SmeltArmor;
							if (armo->HasPartOf(Slot::kFeet) || armo->HasKeywordString("ArmorBoots") ||
							    lowName.find("bota") != std::string::npos || lowName.find("greva") != std::string::npos ||
							    lowName.find("boots") != std::string::npos || lowName.find("greaves") != std::string::npos) {
								a_outShape = af::WeaponShape::ArmorBoots;
							} else if (armo->HasPartOf(Slot::kHands) || armo->HasPartOf(Slot::kForearms) || armo->HasKeywordString("ArmorGauntlets") ||
							           lowName.find("manopla") != std::string::npos || lowName.find("braçadeira") != std::string::npos ||
							           lowName.find("bracadeira") != std::string::npos || lowName.find("bracelete") != std::string::npos ||
							           lowName.find("luva") != std::string::npos || lowName.find("gauntlet") != std::string::npos ||
							           lowName.find("bracer") != std::string::npos || lowName.find("gloves") != std::string::npos) {
								a_outShape = af::WeaponShape::ArmorGauntlets;
							} else if (armo->HasPartOf(Slot::kHead) || armo->HasPartOf(Slot::kHair) || armo->HasPartOf(Slot::kLongHair) ||
							           armo->HasPartOf(Slot::kCirclet) || armo->HasKeywordString("ArmorHelmet") ||
							           lowName.find("elmo") != std::string::npos || lowName.find("capacete") != std::string::npos ||
							           lowName.find("bacinete") != std::string::npos || lowName.find("celada") != std::string::npos ||
							           lowName.find("coifa") != std::string::npos || lowName.find("capuz") != std::string::npos ||
							           lowName.find("helmet") != std::string::npos || lowName.find("helm") != std::string::npos ||
							           lowName.find("hood") != std::string::npos) {
								a_outShape = af::WeaponShape::ArmorHelmet;
							} else {
								a_outShape = af::WeaponShape::ArmorPlate;
							}
							return;
						}
						if (auto* weap = form->As<RE::TESObjectWEAP>()) {
							a_outMode = af::CraftMode::WeaponForge;
							const char* edid = weap->GetFormEditorID();
							const std::string lowEdid = ToLowerStr(edid ? edid : "");
							switch (weap->GetWeaponType()) {
							case RE::WEAPON_TYPE::kOneHandDagger: a_outShape = af::WeaponShape::Dagger; return;
							case RE::WEAPON_TYPE::kOneHandSword:  a_outShape = af::WeaponShape::Sword; return;
							case RE::WEAPON_TYPE::kOneHandAxe:    a_outShape = af::WeaponShape::WarAxe; return;
							case RE::WEAPON_TYPE::kOneHandMace:   a_outShape = af::WeaponShape::Mace; return;
							case RE::WEAPON_TYPE::kTwoHandSword:  a_outShape = af::WeaponShape::Greatsword; return;
							case RE::WEAPON_TYPE::kTwoHandAxe:
								if (weap->HasKeywordString("WeapTypeWarhammer") ||
								    lowEdid.find("warhammer") != std::string::npos ||
								    lowName.find("martelo") != std::string::npos ||
								    lowName.find("warhammer") != std::string::npos) {
									a_outShape = af::WeaponShape::Warhammer;
								} else {
									a_outShape = af::WeaponShape::Battleaxe;
								}
								return;
							case RE::WEAPON_TYPE::kCrossbow: a_outShape = af::WeaponShape::Crossbow; return;
							default: break;
							}
						}
					}
				}
			}

			// 3. Fallback por nome / categoria PT-BR e EN
			if (lowName.find("escudo") != std::string::npos || lowName.find("shield") != std::string::npos || lowCat.find("shield") != std::string::npos) {
				a_outMode = af::CraftMode::SmeltShield;
				a_outShape = af::WeaponShape::Shield;
				return;
			}
			if (lowCat.find("armor") != std::string::npos || lowCat.find("armadura") != std::string::npos ||
			    lowName.find("armadura") != std::string::npos || lowName.find("peitoral") != std::string::npos ||
			    lowName.find("couraça") != std::string::npos || lowName.find("couraca") != std::string::npos ||
			    lowName.find("elmo") != std::string::npos || lowName.find("capacete") != std::string::npos ||
			    lowName.find("bacinete") != std::string::npos || lowName.find("celada") != std::string::npos ||
			    lowName.find("helmet") != std::string::npos || lowName.find("bota") != std::string::npos ||
			    lowName.find("greva") != std::string::npos || lowName.find("boots") != std::string::npos ||
			    lowName.find("manopla") != std::string::npos || lowName.find("braçadeira") != std::string::npos ||
			    lowName.find("bracadeira") != std::string::npos || lowName.find("bracelete") != std::string::npos ||
			    lowName.find("gauntlet") != std::string::npos || lowName.find("bracer") != std::string::npos ||
			    lowName.find("cuirass") != std::string::npos || lowName.find("armor") != std::string::npos) {
				a_outMode = af::CraftMode::SmeltArmor;
				if (lowName.find("bota") != std::string::npos || lowName.find("greva") != std::string::npos || lowName.find("boots") != std::string::npos) {
					a_outShape = af::WeaponShape::ArmorBoots;
				} else if (lowName.find("manopla") != std::string::npos || lowName.find("braçadeira") != std::string::npos ||
				           lowName.find("bracadeira") != std::string::npos || lowName.find("bracelete") != std::string::npos ||
				           lowName.find("gauntlet") != std::string::npos || lowName.find("bracer") != std::string::npos) {
					a_outShape = af::WeaponShape::ArmorGauntlets;
				} else if (lowName.find("elmo") != std::string::npos || lowName.find("capacete") != std::string::npos ||
				           lowName.find("bacinete") != std::string::npos || lowName.find("celada") != std::string::npos ||
				           lowName.find("helmet") != std::string::npos || lowName.find("helm") != std::string::npos) {
					a_outShape = af::WeaponShape::ArmorHelmet;
				} else {
					a_outShape = af::WeaponShape::ArmorPlate;
				}
				return;
			}

			a_outMode = af::CraftMode::WeaponForge;
			if (lowName.find("besta") != std::string::npos || lowName.find("crossbow") != std::string::npos) { a_outShape = af::WeaponShape::Crossbow; return; }
			if (lowName.find("adaga") != std::string::npos || lowName.find("dagger") != std::string::npos ||
			    lowName.find("lâmina bosmer") != std::string::npos || lowName.find("lamina bosmer") != std::string::npos) { a_outShape = af::WeaponShape::Dagger; return; }
			if (lowName.find("espadão") != std::string::npos || lowName.find("espadao") != std::string::npos ||
			    lowName.find("espada grande") != std::string::npos || lowName.find("montante") != std::string::npos ||
			    lowName.find("greatsword") != std::string::npos || lowName.find("claymore") != std::string::npos ||
			    lowName.find("twohander") != std::string::npos || lowName.find("twoohander") != std::string::npos) { a_outShape = af::WeaponShape::Greatsword; return; }
			if (lowName.find("martelo de guerra") != std::string::npos || lowName.find("martelo de batalha") != std::string::npos ||
			    lowName.find("materlo de guerra") != std::string::npos || lowName.find("warhammer") != std::string::npos ||
			    lowName.find("battlehammer") != std::string::npos) { a_outShape = af::WeaponShape::Warhammer; return; }
			if (lowName.find("machado de batalha") != std::string::npos || lowName.find("machado de combate") != std::string::npos ||
			    lowName.find("machado largo") != std::string::npos || lowName.find("machado encabado") != std::string::npos ||
			    lowName.find("battleaxe") != std::string::npos) { a_outShape = af::WeaponShape::Battleaxe; return; }
			if (lowName.find("maça") != std::string::npos || lowName.find("maca") != std::string::npos || lowName.find("mace") != std::string::npos) { a_outShape = af::WeaponShape::Mace; return; }
			if (lowName.find("machadinha") != std::string::npos || lowName.find("machado") != std::string::npos || lowName.find("axe") != std::string::npos) { a_outShape = af::WeaponShape::WarAxe; return; }
			if (lowName.find("espada") != std::string::npos || lowName.find("sword") != std::string::npos ||
			    lowName.find("cimitarra") != std::string::npos || lowName.find("scimitar") != std::string::npos ||
			    lowName.find("grossmesser") != std::string::npos || lowName.find("katana") != std::string::npos ||
			    lowName.find("sabre") != std::string::npos || lowName.find("saber") != std::string::npos ||
			    lowName.find("lâmina") != std::string::npos || lowName.find("lamina") != std::string::npos ||
			    lowName.find("blade") != std::string::npos) { a_outShape = af::WeaponShape::Sword; return; }
			a_outShape = af::WeaponShape::Generic;
		}

		// Detecta Tier (1..6) + Paleta visual realista do material da receita!
		MaterialVisual DetectMaterialVisual()
		{
			auto makeVis = [](int tier, const char* label, float r, float g, float b, float lr, float lg, float lb, float la, float er = 0.0f, float eg = 0.0f, float eb = 0.0f) {
				MaterialVisual v{};
				v.tier = tier;
				v.label = label;
				v.tint[0] = r; v.tint[1] = g; v.tint[2] = b;
				v.lift[0] = lr; v.lift[1] = lg; v.lift[2] = lb; v.lift[3] = la;
				v.residualEmissive[0] = er; v.residualEmissive[1] = eg; v.residualEmissive[2] = eb;
				return v;
			};

			auto matchText = [&](const std::string& s, MaterialVisual& out) -> bool {
				if (s.empty()) return false;
				if (s.find("daedr") != std::string::npos || s.find("daédr") != std::string::npos) {
					out = makeVis(6, "Daédrico", 0.24f, 0.16f, 0.18f, 0.12f, 0.04f, 0.05f, 0.22f, 0.18f, 0.015f, 0.015f);
					return true;
				}
				if (s.find("dragon") != std::string::npos || s.find("dragão") != std::string::npos || s.find("dragao") != std::string::npos ||
				    s.find("dracônic") != std::string::npos || s.find("draconic") != std::string::npos) {
					out = makeVis(6, "Dragão", 1.15f, 1.06f, 0.86f, 0.88f, 0.82f, 0.68f, 0.34f);
					return true;
				}
				if (s.find("amber") != std::string::npos || s.find("âmbar") != std::string::npos || s.find("ambar") != std::string::npos) {
					out = makeVis(5, "Âmbar", 1.24f, 0.72f, 0.22f, 0.92f, 0.48f, 0.12f, 0.36f, 0.05f, 0.025f, 0.004f);
					return true;
				}
				if (s.find("ebony") != std::string::npos || s.find("ébano") != std::string::npos || s.find("ebano") != std::string::npos ||
				    s.find("nightingale") != std::string::npos) {
					out = makeVis(5, "Ébano", 0.24f, 0.27f, 0.36f, 0.12f, 0.15f, 0.22f, 0.30f);
					return true;
				}
				if (s.find("glass") != std::string::npos || s.find("vidro") != std::string::npos || s.find("malachite") != std::string::npos || s.find("malaquita") != std::string::npos) {
					out = makeVis(5, "Vidro", 0.35f, 1.05f, 0.82f, 0.22f, 0.78f, 0.58f, 0.42f, 0.02f, 0.07f, 0.05f);
					return true;
				}
				if (s.find("stalhrim") != std::string::npos || s.find("stahlrim") != std::string::npos) {
					out = makeVis(5, "Stalhrim", 0.56f, 0.96f, 1.28f, 0.48f, 0.84f, 1.00f, 0.44f, 0.02f, 0.06f, 0.10f);
					return true;
				}
				if (s.find("dwarven") != std::string::npos || s.find("dwemer") != std::string::npos ||
				    s.find("anão") != std::string::npos || s.find("anao") != std::string::npos ||
				    s.find("enânic") != std::string::npos || s.find("enanic") != std::string::npos) {
					out = makeVis(4, "Dwemer", 1.24f, 0.90f, 0.40f, 0.82f, 0.58f, 0.22f, 0.34f);
					return true;
				}
				if (s.find("orcish") != std::string::npos || s.find("orichalcum") != std::string::npos || s.find("oricalc") != std::string::npos ||
				    s.find("órquic") != std::string::npos || s.find("orquic") != std::string::npos || s.find(" orc") != std::string::npos) {
					out = makeVis(4, "Órquico", 0.54f, 0.74f, 0.48f, 0.32f, 0.48f, 0.28f, 0.36f);
					return true;
				}
				if (s.find("draugr") != std::string::npos || s.find("nórdica antiga") != std::string::npos || s.find("nordica antiga") != std::string::npos ||
				    s.find("nórdico antigo") != std::string::npos || s.find("nordico antigo") != std::string::npos) {
					out = makeVis(4, "Nórdico Antigo", 0.68f, 0.72f, 0.78f, 0.36f, 0.40f, 0.46f, 0.18f);
					return true;
				}
				if (s.find("nordhero") != std::string::npos || s.find("herói nórdico") != std::string::npos || s.find("heroi nordico") != std::string::npos ||
				    s.find("nordic") != std::string::npos || s.find("nórdic") != std::string::npos) {
					out = makeVis(4, "Nórdico", 0.96f, 1.04f, 1.14f, 0.66f, 0.72f, 0.78f, 0.20f);
					return true;
				}
				if (s.find("bonemold") != std::string::npos || s.find("chitin") != std::string::npos ||
				    s.find("quitina") != std::string::npos || s.find("falmer") != std::string::npos) {
					out = makeVis(4, "Quitina/Osso", 1.08f, 0.92f, 0.64f, 0.78f, 0.64f, 0.40f, 0.30f);
					return true;
				}
				if (s.find("elven") != std::string::npos || s.find("élfic") != std::string::npos || s.find("elfic") != std::string::npos ||
				    s.find("moonstone") != std::string::npos || s.find("pedra da lua") != std::string::npos || s.find("bosmer") != std::string::npos) {
					out = makeVis(3, "Élfico", 1.26f, 1.10f, 0.60f, 0.92f, 0.78f, 0.36f, 0.34f);
					return true;
				}
				if (s.find("skyforge") != std::string::npos || s.find("forja celeste") != std::string::npos) {
					out = makeVis(3, "Forja Celeste", 1.16f, 1.20f, 1.28f, 0.80f, 0.84f, 0.90f, 0.26f);
					return true;
				}
				if (s.find("dawnguard") != std::string::npos || s.find("guarda da aurora") != std::string::npos || s.find("guarda da alvorada") != std::string::npos) {
					out = makeVis(3, "Guarda da Aurora", 1.14f, 1.18f, 1.24f, 0.78f, 0.82f, 0.88f, 0.24f);
					return true;
				}
				if (s.find("akaviri") != std::string::npos || s.find("blades") != std::string::npos || s.find("katana") != std::string::npos) {
					out = makeVis(3, "Aço Akaviri", 1.12f, 1.16f, 1.22f, 0.74f, 0.78f, 0.84f, 0.22f);
					return true;
				}
				if (s.find("steelplate") != std::string::npos || s.find("steel plate") != std::string::npos ||
				    s.find("placas de aço") != std::string::npos || s.find("placa de aço") != std::string::npos || s.find("placas de aco") != std::string::npos ||
				    s.find("scaled") != std::string::npos) {
					out = makeVis(3, "Placas de Aço", 1.14f, 1.18f, 1.26f, 0.76f, 0.80f, 0.86f, 0.24f);
					return true;
				}
				if (s.find("silver") != std::string::npos || s.find("prata") != std::string::npos) {
					out = makeVis(2, "Prata", 1.28f, 1.32f, 1.38f, 0.88f, 0.90f, 0.95f, 0.34f);
					return true;
				}
				if (s.find("forsworn") != std::string::npos || s.find("renegado") != std::string::npos) {
					out = makeVis(2, "Renegado", 0.88f, 0.80f, 0.66f, 0.56f, 0.48f, 0.36f, 0.20f);
					return true;
				}
				if (s.find("steel") != std::string::npos || s.find("aço") != std::string::npos || s.find("aco") != std::string::npos ||
				    s.find("imperial") != std::string::npos || s.find("scimitar") != std::string::npos ||
				    s.find("cimitarra") != std::string::npos || s.find("grossmesser") != std::string::npos) {
					out = makeVis(2, "Aço", 1.06f, 1.10f, 1.16f, 0.72f, 0.75f, 0.80f, 0.18f);
					return true;
				}
				if (s.find("leather") != std::string::npos || s.find("couro") != std::string::npos) {
					out = makeVis(2, "Couro", 0.82f, 0.56f, 0.38f, 0.52f, 0.32f, 0.18f, 0.28f);
					return true;
				}
				if (s.find("iron") != std::string::npos || s.find("ferro") != std::string::npos) {
					out = makeVis(1, "Ferro", 0.78f, 0.80f, 0.84f, 0.0f, 0.0f, 0.0f, 0.0f);
					return true;
				}
				if (s.find("hide") != std::string::npos || s.find("fur") != std::string::npos || s.find("pele") != std::string::npos) {
					out = makeVis(1, "Pele", 0.86f, 0.72f, 0.56f, 0.56f, 0.44f, 0.30f, 0.22f);
					return true;
				}
				return false;
			};

			MaterialVisual out{};
			const std::string lowOutName = ToLowerStr(g_session.outputName);
			// 1. Checa keywords oficiais do Skyrim no form de saida (e subtipos nobres de aco/prata antes de WeapMaterialSteel)
			if (!g_session.outputPlugin.empty() && g_session.outputLocalFormId != 0) {
				if (auto* dh = RE::TESDataHandler::GetSingleton()) {
					if (auto* form = dh->LookupForm(g_session.outputLocalFormId, g_session.outputPlugin)) {
						const char* edidRaw = form->GetFormEditorID();
						const std::string lowEdid = ToLowerStr(edidRaw ? edidRaw : "");
						if (auto* kwf = form->As<RE::BGSKeywordForm>()) {
							if (kwf->HasKeywordString("WeapMaterialDaedric") || kwf->HasKeywordString("ArmorMaterialDaedric"))
								return makeVis(6, "Daédrico", 0.24f, 0.16f, 0.18f, 0.12f, 0.04f, 0.05f, 0.22f, 0.18f, 0.015f, 0.015f);
							if (kwf->HasKeywordString("DLC1WeapMaterialDragonbone") || kwf->HasKeywordString("ArmorMaterialDragonplate") || kwf->HasKeywordString("ArmorMaterialDragonscale"))
								return makeVis(6, "Dragão", 1.15f, 1.06f, 0.86f, 0.88f, 0.82f, 0.68f, 0.34f);
							if (kwf->HasKeywordString("ccBGSSSE025_WeapMaterialAmber") || kwf->HasKeywordString("ccBGSSSE025_ArmorMaterialAmber"))
								return makeVis(5, "Âmbar", 1.24f, 0.72f, 0.22f, 0.92f, 0.48f, 0.12f, 0.36f, 0.05f, 0.025f, 0.004f);
							if (kwf->HasKeywordString("WeapMaterialEbony") || kwf->HasKeywordString("ArmorMaterialEbony"))
								return makeVis(5, "Ébano", 0.24f, 0.27f, 0.36f, 0.12f, 0.15f, 0.22f, 0.30f);
							if (kwf->HasKeywordString("WeapMaterialGlass") || kwf->HasKeywordString("ArmorMaterialGlass"))
								return makeVis(5, "Vidro", 0.35f, 1.05f, 0.82f, 0.22f, 0.78f, 0.58f, 0.42f, 0.02f, 0.07f, 0.05f);
							if (kwf->HasKeywordString("DLC2WeapMaterialStalhrim") || kwf->HasKeywordString("DLC2ArmorMaterialStalhrimHeavy") || kwf->HasKeywordString("DLC2ArmorMaterialStalhrimLight"))
								return makeVis(5, "Stalhrim", 0.56f, 0.96f, 1.28f, 0.48f, 0.84f, 1.00f, 0.44f, 0.02f, 0.06f, 0.10f);
							if (kwf->HasKeywordString("WeapMaterialDwarven") || kwf->HasKeywordString("ArmorMaterialDwarven"))
								return makeVis(4, "Dwemer", 1.24f, 0.90f, 0.40f, 0.82f, 0.58f, 0.22f, 0.34f);
							if (kwf->HasKeywordString("WeapMaterialOrcish") || kwf->HasKeywordString("ArmorMaterialOrcish"))
								return makeVis(4, "Órquico", 0.54f, 0.74f, 0.48f, 0.32f, 0.48f, 0.28f, 0.36f);
							if (kwf->HasKeywordString("WeapMaterialDraugr") || kwf->HasKeywordString("WeapMaterialDraugrHoned"))
								return makeVis(4, "Nórdico Antigo", 0.68f, 0.72f, 0.78f, 0.36f, 0.40f, 0.46f, 0.18f);
							if (kwf->HasKeywordString("DLC2WeapMaterialNordic") || kwf->HasKeywordString("DLC2ArmorMaterialNordicHeavy") || kwf->HasKeywordString("WeapMaterialNordHero"))
								return makeVis(4, "Nórdico", 0.96f, 1.04f, 1.14f, 0.66f, 0.72f, 0.78f, 0.20f);
							if (kwf->HasKeywordString("WeapMaterialFalmer") || kwf->HasKeywordString("WeapMaterialFalmerHoned"))
								return makeVis(4, "Quitina/Osso", 1.08f, 0.92f, 0.64f, 0.78f, 0.64f, 0.40f, 0.30f);
							if (kwf->HasKeywordString("WeapMaterialElven") || kwf->HasKeywordString("ArmorMaterialElven") || kwf->HasKeywordString("ArmorMaterialElvenGilded"))
								return makeVis(3, "Élfico", 1.26f, 1.10f, 0.60f, 0.92f, 0.78f, 0.36f, 0.34f);
							if (kwf->HasKeywordString("ArmorMaterialSteelPlate") || kwf->HasKeywordString("ArmorMaterialScaled"))
								return makeVis(3, "Placas de Aço", 1.14f, 1.18f, 1.26f, 0.76f, 0.80f, 0.86f, 0.24f);
							if (kwf->HasKeywordString("WeapMaterialSilver"))
								return makeVis(2, "Prata", 1.28f, 1.32f, 1.38f, 0.88f, 0.90f, 0.95f, 0.34f);
							if (kwf->HasKeywordString("WeapMaterialSteel") || kwf->HasKeywordString("ArmorMaterialSteel") || kwf->HasKeywordString("ArmorMaterialImperialHeavy") || kwf->HasKeywordString("ArmorMaterialImperialLight")) {
								if (lowEdid.find("skyforge") != std::string::npos || lowOutName.find("forja celeste") != std::string::npos || lowOutName.find("skyforge") != std::string::npos)
									return makeVis(3, "Forja Celeste", 1.16f, 1.20f, 1.28f, 0.80f, 0.84f, 0.90f, 0.26f);
								if (lowEdid.find("dawnguard") != std::string::npos || lowOutName.find("guarda da aurora") != std::string::npos || lowOutName.find("dawnguard") != std::string::npos)
									return makeVis(3, "Guarda da Aurora", 1.14f, 1.18f, 1.24f, 0.78f, 0.82f, 0.88f, 0.24f);
								if (lowEdid.find("akaviri") != std::string::npos || lowOutName.find("akaviri") != std::string::npos || lowOutName.find("blades") != std::string::npos)
									return makeVis(3, "Aço Akaviri", 1.12f, 1.16f, 1.22f, 0.74f, 0.78f, 0.84f, 0.22f);
								return makeVis(2, "Aço", 1.06f, 1.10f, 1.16f, 0.72f, 0.75f, 0.80f, 0.18f);
							}
							if (kwf->HasKeywordString("WeapMaterialIron") || kwf->HasKeywordString("ArmorMaterialIron") || kwf->HasKeywordString("ArmorMaterialIronBanded"))
								return makeVis(1, "Ferro", 0.78f, 0.80f, 0.84f, 0.0f, 0.0f, 0.0f, 0.0f);
						}
						if (!lowEdid.empty()) {
							if (matchText(lowEdid, out)) return out;
						}
					}
				}
			}

			if (matchText(lowOutName, out)) return out;
			if (matchText(ToLowerStr(g_session.materialFamily), out)) return out;
			for (const auto& inp : g_session.inputs) {
				MaterialVisual cand{};
				if (matchText(ToLowerStr(inp.name), cand) && cand.tier > out.tier) {
					out = cand;
				}
			}
			if (out.tier > 0) return out;
			return makeVis(1, "Ferro", 0.78f, 0.80f, 0.84f, 0.0f, 0.0f, 0.0f, 0.0f);
		}

		double WeaponDisplayLength(af::WeaponShape a_shape, double a_shapedProgress)
		{
			const double t = Clamp((a_shapedProgress - 0.22) / 0.78, 0.0, 1.0);
			double targetLen = 30.0;
			switch (a_shape) {
			case af::WeaponShape::Dagger:     targetLen = 34.0; break;
			case af::WeaponShape::WarAxe:     targetLen = 40.0; break;
			case af::WeaponShape::Mace:       targetLen = 40.0; break;
			case af::WeaponShape::Sword:      targetLen = 62.0; break;
			case af::WeaponShape::Crossbow:   targetLen = 54.0; break;
			case af::WeaponShape::Battleaxe:  targetLen = 62.0; break;
			case af::WeaponShape::Warhammer:  targetLen = 62.0; break;
			case af::WeaponShape::Greatsword: targetLen = 84.0; break;
			case af::WeaponShape::ArmorHelmet: return 24.0 + 3.0 * a_shapedProgress;
			case af::WeaponShape::ArmorPlate:
			case af::WeaponShape::ArmorBoots:
			case af::WeaponShape::ArmorGauntlets: return 28.0 + 4.0 * a_shapedProgress;
			case af::WeaponShape::Shield:     return 28.0 + 4.0 * a_shapedProgress;
			case af::WeaponShape::ToolKit:    return 24.0 + 4.0 * a_shapedProgress;
			default:                          targetLen = 30.0; break;
			}
			return 25.5 + (targetLen - 25.5) * t;
		}

		double ActivePieceTargetHalfLen()
		{
			double fullHalf = L::kPieceHalfLen;
			switch (g_sim.Shape()) {
			case af::WeaponShape::Greatsword: fullHalf = 19.0; break;
			case af::WeaponShape::Battleaxe:
			case af::WeaponShape::Warhammer:  fullHalf = 16.0; break;
			case af::WeaponShape::Sword:
			case af::WeaponShape::Crossbow:   fullHalf = 14.0; break;
			case af::WeaponShape::ArmorPlate:
			case af::WeaponShape::ArmorHelmet:
			case af::WeaponShape::ArmorBoots:
			case af::WeaponShape::ArmorGauntlets:
			case af::WeaponShape::Shield:     return 13.5;
			case af::WeaponShape::ToolKit:    return 11.5;
			default:                          fullHalf = L::kPieceHalfLen; break;
			}
			const double growT = Clamp(g_visualShape, 0.0, 1.0);
			return 7.8 + (fullHalf - 7.8) * growT;
		}

		bool ActiveStrikeTargetScreen(float& a_outSx, float& a_outSy, float& a_outRadiusPx)
		{
			const int idx = g_sim.ActiveTargetIndex();
			if (idx < 0 || idx >= g_sim.TargetCount()) {
				return false;
			}
			const auto&  tg = g_sim.Target(idx);
			const double halfLen = ActivePieceTargetHalfLen();
			const Vec3   wp{
				L::kAnvilX + tg.offsetX * halfLen,
				L::kAnvilY + tg.offsetY * (L::kAnvilFaceHalfY * 0.85),
				g_anvilTopZ + 3.0
			};
			if (!Scene::Project(wp, a_outSx, a_outSy)) {
				return false;
			}
			const float ppu = Scene::PixelsPerUnit(wp);
			a_outRadiusPx = (std::max)(Ui::S(24), static_cast<float>(tg.radius * halfLen) * ppu * 0.62f);
			return true;
		}

		const char* ShapeMeshPrefix(af::WeaponShape a_shape)
		{
			switch (a_shape) {
			case af::WeaponShape::Dagger:     return "AetheriusForja\\Shape_Dagger_";
			case af::WeaponShape::WarAxe:     return "AetheriusForja\\Shape_WarAxe_";
			case af::WeaponShape::Mace:       return "AetheriusForja\\Shape_Mace_";
			case af::WeaponShape::Sword:      return "AetheriusForja\\Shape_Sword_";
			case af::WeaponShape::Battleaxe:  return "AetheriusForja\\Shape_Battleaxe_";
			case af::WeaponShape::Greatsword: return "AetheriusForja\\Shape_Greatsword_";
			case af::WeaponShape::Warhammer:  return "AetheriusForja\\Shape_Warhammer_";
			case af::WeaponShape::Crossbow:   return "AetheriusForja\\Shape_Crossbow_";
			case af::WeaponShape::ArmorPlate:     return "AetheriusForja\\Shape_Armor_";
			case af::WeaponShape::ArmorHelmet:    return "AetheriusForja\\Shape_Helmet_";
			case af::WeaponShape::ArmorBoots:     return "AetheriusForja\\Shape_Boots_";
			case af::WeaponShape::ArmorGauntlets: return "AetheriusForja\\Shape_Gauntlets_";
			case af::WeaponShape::Shield:     return "AetheriusForja\\Shape_Shield_";
			case af::WeaponShape::ToolKit:    return "AetheriusForja\\Shape_Kit_";
			default:                          return nullptr;
			}
		}

		void BuildSceneProps()
		{
			Scene::RemoveAll();
			int picked = -1;

			// 1. Bancada + Chao de pedra + Parede rustica fechando o fundo da oficina!
			g_pFloor = AddWithFallback({ kNativeWorkbench, kNativeTable, "AetheriusForja\\ForgeTable.nif" }, &picked);
			g_usingNativeWorkbench = (picked == 0);
			g_usingNativeTable = (picked == 0 || picked == 1);
			g_pVise = -1;
			if (g_usingNativeWorkbench && Scene::Valid(g_pFloor)) {
				// Separa a morsa (Vise:0 + Object06 parafuso + Object02:0 mordente fixo) da bancada
				// para girar 90 graus (parafuso a direita, mordentes a esquerda) e posicionar perto da beira inferior!
				Scene::HideShapes(g_pFloor, { "vise:0", "object06", "object02:0" });
				g_pVise = Scene::Add(kNativeWorkbench);
				if (Scene::Valid(g_pVise)) {
					Scene::KeepShapes(g_pVise, { "vise:0", "object06", "object02:0" });
				}
			}
			if (!g_usingNativeTable && Scene::Valid(g_pFloor)) {
				auto& lk = Scene::LookOf(g_pFloor);
				lk.tint[0] = 0.56f; lk.tint[1] = 0.48f; lk.tint[2] = 0.40f;
			}
			g_pStoneFloor = Scene::Add("AetheriusForja\\ForgeStoneFloor.nif");
			if (Scene::Valid(g_pStoneFloor)) {
				auto& lk = Scene::LookOf(g_pStoneFloor);
				lk.tint[0] = 0.66f; lk.tint[1] = 0.64f; lk.tint[2] = 0.62f;
			}
			g_pBackWall = Scene::Add("AetheriusForja\\ForgeBackWall.nif");
			if (Scene::Valid(g_pBackWall)) {
				auto& lk = Scene::LookOf(g_pBackWall);
				lk.tint[0] = 0.58f; lk.tint[1] = 0.55f; lk.tint[2] = 0.52f;
			}

			// 2. Forja real + Embers XD (4 partes)
			g_pHearth = AddWithFallback({ kNativeForge, "AetheriusForja\\ForgeHearth.nif" }, &picked);
			g_usingNativeForge = (picked == 0);
			g_usingNativeBellowsPart = false;
			g_usingNativeRopePart = false;
			g_pRopeHandle = -1;
			if (g_usingNativeForge && Scene::Valid(g_pHearth)) {
				// Mantem L1_Bellows:0 (suporte/poste de madeira e bico) fixo na forja — so separa o fole de couro (bellows:6)
				// e a corda/puxador frontal (l2_handle + l2_ropescaling) para animar naturalmente como no Skyrim!
				Scene::HideShapes(g_pHearth, {
					"warp", "glow", "flame", "fire", "smoke", "trigger", "billboard",
					"mx_blacksmithforge01", "bellows:6", "l2_handle", "l2_ropescaling", "8", "5"
				});

				g_pCoals = Scene::Add(kNativeForge);
				if (Scene::Valid(g_pCoals)) {
					Scene::KeepShapes(g_pCoals, { "mx_blacksmithforge01" });
					auto& lk = Scene::LookOf(g_pCoals);
					lk.unshadowed = false;
					lk.tint[0] = 0.16f; lk.tint[1] = 0.15f; lk.tint[2] = 0.16f;
				}
				g_pBellows = Scene::Add(kNativeForge);
				if (Scene::Valid(g_pBellows)) {
					Scene::KeepShapes(g_pBellows, { "bellows:6" });
					g_usingNativeBellowsPart = true;
				}
				g_pRopeHandle = Scene::Add(kNativeForge);
				if (Scene::Valid(g_pRopeHandle)) {
					Scene::KeepShapes(g_pRopeHandle, { "l2_handle", "l2_ropescaling" });
					g_usingNativeRopePart = true;
				}
			} else {
				g_pCoals = Scene::Add("AetheriusForja\\ForgeCoals.nif");
				if (Scene::Valid(g_pCoals)) {
					Scene::LookOf(g_pCoals).unshadowed = true;
				}
				g_pBellows = Scene::Add("AetheriusForja\\ForgeBellows.nif");
			}

			// 3. Bigorna real
			g_pAnvil = AddWithFallback({ kNativeAnvil, "AetheriusForja\\ForgeAnvil.nif" }, &picked);
			g_usingNativeAnvil = (picked == 0);
			g_pStump = g_usingNativeAnvil ? -1 : Scene::Add("AetheriusForja\\ForgeStump.nif");

			// 4. Lingote real + lingotes extras + 4 shapes progressivos + carvao arrastavel
			const std::string ingotPath = PickIngotMeshPath();
			g_pWorkpiece = AddWithFallback({ ingotPath, kNativeIngot, "AetheriusForja\\ForgeWorkpiece.nif" });
			for (int k = 0; k < 4; ++k) {
				g_pExtraIngots[k] = (k + 1 < g_sim.IngotsRequired())
					? AddWithFallback({ ingotPath, kNativeIngot, "AetheriusForja\\ForgeWorkpiece.nif" })
					: -1;
			}
			for (int s = 0; s < 6; ++s) g_pWeaponShapes[s] = -1;
			if (const char* pfx = ShapeMeshPrefix(g_sim.Shape())) {
				const int maxStage = (af::IsArmorShape(g_sim.Shape()) || g_sim.Shape() == af::WeaponShape::Shield) ? 6 : 4;
				for (int s = 0; s < maxStage; ++s) {
					g_pWeaponShapes[s] = Scene::Add(std::string(pfx) + std::to_string(s + 1) + ".nif");
				}
			}
			g_pCoalChunk = Scene::Add("AetheriusForja\\ForgeCoalChunk.nif");
			if (Scene::Valid(g_pCoalChunk)) {
				auto& lk = Scene::LookOf(g_pCoalChunk);
				lk.tint[0] = 0.35f; lk.tint[1] = 0.35f; lk.tint[2] = 0.38f;
			}

			// 5. Martelo, Tenaz e Pedra de Amolar (Whetstone)
			g_pHammer = AddWithFallback({ kNativeHammer, "AetheriusForja\\ForgeHammer.nif" });
			g_pTongs = AddWithFallback({ kNativeTongs, "AetheriusForja\\ForgeTongs.nif" });
			g_pWhetstone = Scene::Add(kNativeWhetstone);

			// 6. Barril de agua
			g_pTub = AddWithFallback({ kNativeTub, kNativeBucket, "AetheriusForja\\ForgeQuenchTub.nif" }, &picked);
			g_usingNativeTub = (picked == 0 || picked == 1);
			g_pWater = Scene::Add("AetheriusForja\\ForgeQuenchWater.nif");
			if (Scene::Valid(g_pWater)) {
				auto& lk = Scene::LookOf(g_pWater);
				lk.alpha = 0.78f;
				lk.tint[0] = 0.16f; lk.tint[1] = 0.30f; lk.tint[2] = 0.38f;
				lk.unshadowed = false;
				lk.fx2[0] = 0.65f;
				lk.fx2[1] = 0.35f;
			}

			// 7. Fundicao (Smelter), Pilha de Carvao, Bau de Lingotes, 3 Moldes, Cadinho, Metal nos Moldes e Couro da Morsa!
			g_pSmelter = Scene::Add(kNativeSmelter);
			g_usingNativeSmelter = Scene::Valid(g_pSmelter);
			if (g_usingNativeSmelter) {
				Scene::KeepShapes(g_pSmelter, {
					"dome", "metal", "spout", "door", "inside walls", "inside charcoal",
					"smelter01coal", "gravy", "slag", "bucket", "handle"
				});
				Scene::HideShapes(g_pSmelter, {
					"alpha", "heatblur", "blur", "marker", "body", "hand", "foot", "head", "weapon", "npc", "underwear", "skirt"
				});
			}

			// Saco de carvao aberto (2a foto: estopa real miscbag01 + carvao real charcoal01!)
			g_pCoalPile = AddWithFallback({ "AetheriusForja\\ForgeCoalSack.nif", kNativeCoalPile, "AetheriusForja\\ForgeCoalPile.nif" });
			if (Scene::Valid(g_pCoalPile)) {
				auto& lk = Scene::LookOf(g_pCoalPile);
				lk.tint[0] = 0.96f; lk.tint[1] = 0.94f; lk.tint[2] = 0.90f;
			}
			g_pSmelterCoalPile = AddWithFallback({ kNativeCoalPile, "AetheriusForja\\ForgeCoalPile.nif" });
			if (Scene::Valid(g_pSmelterCoalPile)) {
				auto& lk = Scene::LookOf(g_pSmelterCoalPile);
				lk.tint[0] = 0.52f; lk.tint[1] = 0.52f; lk.tint[2] = 0.55f;
			}
			g_pShovel = AddWithFallback({ kNativeShovel, kNativeShovel2 });
			g_pIngotBox = AddWithFallback({ kNativeIngotBox, "AetheriusForja\\ForgeIngotBox.nif" });

			g_pMoldShelf        = Scene::Add("AetheriusForja\\ForgeMoldShelf.nif");
			g_pMoldPad          = Scene::Add("AetheriusForja\\ForgeMoldPad.nif");
			g_pMoldKit          = Scene::Add("AetheriusForja\\ForgeMoldKit.nif");
			g_pMoldShield       = Scene::Add("AetheriusForja\\ForgeMoldShield.nif");
			g_pMoldArmor        = Scene::Add(ArmorMoldMeshPath(g_sim.Shape()));
			g_pCrucible         = Scene::Add("AetheriusForja\\ForgeCrucible.nif");
			g_pCrucibleMolten   = Scene::Add("AetheriusForja\\ForgeCrucibleMolten.nif");
			g_pMoltenFillKit    = Scene::Add("AetheriusForja\\ForgeMoltenFill_Kit.nif");
			g_pMoltenFillArmor  = Scene::Add(ArmorMoltenFillMeshPath(g_sim.Shape()));
			g_pMoltenFillShield = Scene::Add("AetheriusForja\\ForgeMoltenFill_Shield.nif");
			g_pLeatherWrap      = Scene::Add("AetheriusForja\\ForgeLeatherWrap.nif");
			for (int i = 0; i < 6; ++i) g_pLeatherRings[i] = Scene::Add("AetheriusForja\\ForgeLeatherRing.nif");
			for (int i = 0; i < 12; ++i) g_pRivetPins[i] = Scene::Add("AetheriusForja\\ForgeRivetPin.nif");
			for (int i = 0; i < 6; ++i) g_pStrapSegs[i] = Scene::Add("AetheriusForja\\ForgeStrapSeg.nif");
			for (int i = 0; i < 6; ++i) g_pStrapAnchors[i] = Scene::Add("AetheriusForja\\ForgeStrapAnchor.nif");
			for (int i = 0; i < 6; ++i) g_pBuckles[i] = Scene::Add("AetheriusForja\\ForgeBuckle.nif");
			g_pPolishPad        = Scene::Add("AetheriusForja\\ForgePolishPad.nif");
			g_pWorkMat          = Scene::Add("AetheriusForja\\ForgeWorkMat.nif");
			// Rebolo giratorio NATIVO do Skyrim (separa cavalete, roda giratoria e PEDAL animado!)
			g_pGrindFrame = AddWithFallback({ kNativeGrindstone, "AetheriusForja\\ForgeGrindFrame.nif" }, &picked);
			g_usingNativeGrindstone = (picked == 0);
			g_pGrindPedal = -1;
			if (g_usingNativeGrindstone && Scene::Valid(g_pGrindFrame)) {
				// Mantem cavalete, banco, Linkage:0, balde, manivela; separa roda e Pedal:0 para animacao real!
				Scene::HideShapes(g_pGrindFrame, { "wheel:0", "wheel:1", "wheel:15", "pedal:0", "fxsparks", "sparksemitgeo", "marker" });
				g_pGrindWheel = Scene::Add(kNativeGrindstone);
				if (Scene::Valid(g_pGrindWheel)) {
					Scene::KeepShapes(g_pGrindWheel, { "wheel:0", "wheel:1", "wheel:15" });
				}
				g_pGrindPedal = Scene::Add(kNativeGrindstone);
				if (Scene::Valid(g_pGrindPedal)) {
					Scene::KeepShapes(g_pGrindPedal, { "pedal:0" });
				}
			} else {
				g_pGrindWheel = Scene::Add("AetheriusForja\\ForgeGrindWheel.nif");
			}

			// Modelo 3D REAL da arma do Skyrim SEM BAINHA (Scb/Scabbard ocultados) para a etapa de afiacao no Rebolo
			// e prototipo da Adaga de Ferro (lamina real sem cabo + espiga crua desde a tempera ate enrolar o couro)!
			// Na tela de conclusao (g_pOutput), o item aparece completo COM a bainha!
			g_pWeaponRealNoScb = -1;
			g_pWeaponRealHandle = -1;
			g_pDaggerTang = -1;
			g_isIronDaggerProto = false;
			g_weaponMetrics = {};
			g_weaponViseLayoutApplied = false;
			g_hasHandlePommelWorld = false;
			if (!g_sim.IsSmeltMode() &&
			    (g_sim.Shape() == af::WeaponShape::Dagger || g_sim.Shape() == af::WeaponShape::Sword ||
			     g_sim.Shape() == af::WeaponShape::Greatsword || g_sim.Shape() == af::WeaponShape::Generic)) {
				const std::string weaponModel = ResolveFormModelPath(g_session.outputPlugin, g_session.outputLocalFormId);
				if (!weaponModel.empty()) {
					g_pWeaponRealNoScb = Scene::Add(weaponModel);
					if (Scene::Valid(g_pWeaponRealNoScb)) {
						Scene::HideBranches(g_pWeaponRealNoScb, { "scb", "scabbard", "sheath", "quiver" });
					}
				}
				std::string lowModel = weaponModel;
				std::transform(lowModel.begin(), lowModel.end(), lowModel.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
				const bool eligibleBlade = (g_sim.Shape() == af::WeaponShape::Dagger || g_sim.Shape() == af::WeaponShape::Sword || g_sim.Shape() == af::WeaponShape::Greatsword);
				const bool excluded = IsExcludedFromHandleAssembly(ToLowerStr(g_session.outputPlugin), lowModel, ToLowerStr(g_session.outputName), g_session.outputLocalFormId);
				if (eligibleBlade && !excluded && Scene::Valid(g_pWeaponRealNoScb)) {
					g_pWeaponRealHandle = Scene::Add(weaponModel);
					if (Scene::Valid(g_pWeaponRealHandle)) {
						Scene::HideBranches(g_pWeaponRealHandle, { "scb", "scabbard", "sheath", "quiver" });
					}
					g_pDaggerTang = Scene::Add("AetheriusForja\\ForgeDaggerTang.nif");
					g_isIronDaggerProto = true;
					spdlog::info("[Forge] Montagem de empunhadura real ativa para '{}' ({})", g_session.outputName, weaponModel);
				}
			}

			g_pOutput = -1;
			g_groundZ = -52.0;
			g_hearthFirePos = { L::kHearthX, L::kHearthY, L::kCoalsZ };
			g_bellowsPos = { L::kHearthX - 42.0, L::kHearthY - 26.0, L::kCoalsZ + 12.0 };
			g_smelterMouthPos = { L::kSmelterMouthX, L::kSmelterMouthY, L::kSmelterMouthZ };
			g_smelterDoorPos = { L::kSmelterX + 36.0, L::kSmelterY - 38.0, 22.0 };
			g_smelterSpoutPos = { L::kSmelterX - 38.0, L::kSmelterY - 52.0, -16.0 };
			g_smelterFireboxPos = { L::kSmelterX + 34.0, L::kSmelterY - 44.0, -24.0 };
			g_tubTopZ = L::kTubTopZ;
			g_tubInnerR = 16.0;

			// Conjuntos prontos de clutter organico de oficina/ferraria do Skyrim + Enhanced Interiors Lite (ZERO clipping!)
			g_clutter.clear();
			auto addClutterSet = [&](const std::vector<std::string>& a_paths, double a_x, double a_y, double a_zOff, double a_yaw, double a_size, int a_fitMode = 0, double a_pitch = 0.0) {
				const Scene::Id cid = AddWithFallback(a_paths);
				if (Scene::Valid(cid)) {
					Scene::Hide(cid, true);
					g_clutter.push_back({ cid, { a_x, a_y, a_zOff }, a_yaw, a_pitch, a_size, a_fitMode });
				}
			};
			// Extremo esquerda ao fundo (atras da bigorna/forja): grupo organico de barris do Skyrim + pilha de minerio (sem clipar)
			addClutterSet({ "clutter\\barrel01.nif" },                                                                 -308.0, 182.0, 0.0,  0.65,  64.0, 1);
			addClutterSet({ "clutter\\barrel02.nif" },                                                                 -254.0, 194.0, 0.0, -0.42,  58.0, 1);
			addClutterSet({ "Oaristys\\Forge\\OreStack_Iron.nif", "clutter\\firewood\\firewoodpilesmall01.nif" },      -298.0, 124.0, 0.0,  0.38,  54.0, 0);
			// Fundo esquerdo (entre a forja e a bancada): pilha pronta de lenha do Skyrim
			addClutterSet({ "clutter\\firewood\\firewoodpilemedium01.nif", "clutter\\firewood\\firewoodpilesmall01.nif" }, -172.0, 186.0, 0.0,  0.22, 94.0, 0);
			// Fundo centro-esquerdo (atras da bancada): cavalete de curtimento + barril aberto com rolos/peles
			addClutterSet({ "clutter\\common\\tanningrack01.nif", "clutter\\barrel01.nif" },                             -62.0, 182.0, 0.0, -0.18,  86.0, 0);
			addClutterSet({ "LoliceptResource\\Barrel\\RugOpenBarrel.nif", "clutter\\barrel02.nif" },                     14.0, 192.0, 0.0,  0.55,  60.0, 0);
			// Fundo centro-direita (atras da bancada): barril aberto com armas DOBRADO de tamanho!
			addClutterSet({ "LoliceptResource\\Barrel\\WeaponsBarrel.nif", "clutter\\barrel01.nif" },                     68.0, 170.0, 0.0,  0.42, 110.0, 0);
			// Fundo direita (entre a bancada e a Fundicao, atras da grindstone): grupo de caixotes com lingotes/caixas do Skyrim (zero clipping)
			addClutterSet({ "LoliceptResource\\Common\\IngotCrate01.nif", "clutter\\common\\crateopen01.nif" },          126.0, 184.0, 0.0, -0.28,  56.0, 0);
			addClutterSet({ "clutter\\common\\cratesmall01.nif" },                                                       184.0, 192.0, 0.0,  0.36,  46.0, 1);
			addClutterSet({ "clutter\\common\\crateopen01.nif" },                                                        150.0, 134.0, 0.0, -0.52,  38.0, 0);
			// Atras da Fundicao: balde pronto cheio de minerio de ferro
			addClutterSet({ "Oaristys\\Forge\\OreBucket_Iron.nif", "clutter\\bucket02a.nif" },                           236.0, 188.0, 0.0,  0.55,  38.0, 0);
			// Canto extremo direito da Fundicao (sem o bau invertido!): grupo organico de barris abertos + caixote longo do Skyrim
			addClutterSet({ "LoliceptResource\\Barrel\\MiscBarrelOpen01.nif", "clutter\\barrel01.nif" },                 378.0, 170.0, 0.0, -0.35,  66.0, 0);
			addClutterSet({ "clutter\\barrel02.nif" },                                                                   422.0, 124.0, 0.0,  0.85,  56.0, 1);
			addClutterSet({ "clutter\\common\\cratesmalllong01.nif" },                                                   398.0,  62.0, 0.0, -0.60,  48.0, 2);

			for (Scene::Id id : {
				g_pFloor, g_pVise, g_pStoneFloor, g_pBackWall, g_pHearth, g_pCoals, g_pBellows, g_pRopeHandle, g_pStump, g_pAnvil,
				g_pWorkpiece, g_pExtraIngots[0], g_pExtraIngots[1], g_pExtraIngots[2], g_pExtraIngots[3],
				g_pWeaponShapes[0], g_pWeaponShapes[1], g_pWeaponShapes[2], g_pWeaponShapes[3], g_pWeaponShapes[4], g_pWeaponShapes[5], g_pWeaponRealNoScb, g_pWeaponRealHandle, g_pDaggerTang, g_pCoalChunk,
				g_pHammer, g_pTongs, g_pWhetstone, g_pTub, g_pWater, g_pSmelter, g_pSmelterCoalPile, g_pShovel, g_pCoalPile, g_pIngotBox,
				g_pMoldShelf, g_pMoldPad, g_pMoldKit, g_pMoldShield, g_pMoldArmor, g_pCrucible, g_pCrucibleMolten,
				g_pMoltenFillKit, g_pMoltenFillArmor, g_pMoltenFillShield, g_pLeatherWrap,
				g_pLeatherRings[0], g_pLeatherRings[1], g_pLeatherRings[2], g_pLeatherRings[3], g_pLeatherRings[4], g_pLeatherRings[5],
				g_pRivetPins[0], g_pRivetPins[1], g_pRivetPins[2], g_pRivetPins[3], g_pRivetPins[4], g_pRivetPins[5],
				g_pRivetPins[6], g_pRivetPins[7], g_pRivetPins[8], g_pRivetPins[9], g_pRivetPins[10], g_pRivetPins[11],
				g_pStrapSegs[0], g_pStrapSegs[1], g_pStrapSegs[2], g_pStrapSegs[3], g_pStrapSegs[4], g_pStrapSegs[5],
				g_pStrapAnchors[0], g_pStrapAnchors[1], g_pStrapAnchors[2], g_pStrapAnchors[3], g_pStrapAnchors[4], g_pStrapAnchors[5],
				g_pBuckles[0], g_pBuckles[1], g_pBuckles[2], g_pBuckles[3], g_pBuckles[4], g_pBuckles[5],
				g_pPolishPad, g_pWorkMat, g_pGrindFrame, g_pGrindWheel, g_pGrindPedal
			}) {
				if (Scene::Valid(id)) {
					Scene::Hide(id, true);
				}
			}
		}

		void SpawnOutputPreviewIfSuccess()
		{
			if (!g_result.success || Scene::Valid(g_pOutput)) {
				return;
			}
			const std::string modelPath = ResolveFormModelPath(g_session.outputPlugin, g_session.outputLocalFormId);
			if (!modelPath.empty()) {
				g_pOutput = Scene::Add(modelPath);
				if (Scene::Valid(g_pOutput)) {
					Scene::Hide(g_pWorkpiece, true);
					for (Scene::Id sid : g_pWeaponShapes) {
						if (Scene::Valid(sid)) Scene::Hide(sid, true);
					}
					if (Scene::Valid(g_pWeaponRealNoScb)) Scene::Hide(g_pWeaponRealNoScb, true);
					if (Scene::Valid(g_pWeaponRealHandle)) Scene::Hide(g_pWeaponRealHandle, true);
					if (Scene::Valid(g_pDaggerTang)) Scene::Hide(g_pDaggerTang, true);
					Scene::Hide(g_pOutput, true);
				}
			}
		}

		void CloseSession(bool a_cancelled, const std::string& a_cancelReason = "")
		{
			if (!g_resultSent && !g_session.sessionId.empty()) {
				const auto       now = std::chrono::steady_clock::now();
				const auto       elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(now - g_startedAt).count();
				const af::Result res = (g_phase == Phase::Result) ? g_result : g_sim.Evaluate();
				AetheriusForgeBridge::SendResult(
					g_session,
					!a_cancelled && g_sim.IsFinished(),
					a_cancelled,
					g_sim.ForgeHeated(),
					res,
					elapsedMs,
					a_cancelReason);
				g_resultSent = true;
			}

			Audio::StopAll();
			Scene::RemoveAll();
			Scene::Close();

			if (auto* q = RE::UIMessageQueue::GetSingleton()) {
				q->AddMessage("Crafting Menu", RE::UI_MESSAGE_TYPE::kHide, nullptr);
			}
			if (auto* pl = RE::PlayerCharacter::GetSingleton()) {
				pl->NotifyAnimationGraph("IdleForceDefaultState");
			}

			g_particles.clear();
			g_clutter.clear();
			g_pVise = -1;
			g_phase = Phase::Idle;
			g_hold = Hold::None;
			g_handTool = HandTool::None;
			g_hover = HoverTarget::None;
			g_visualShape = 0.0;
			g_crucibleTilt = 0.0f;
			g_pourDropAcc = 0.0f;
			g_camZoomOffset = 0.0f;
			g_outputPitch = 0.0f;
			g_draggingOutput = false;
			g_shovelAnim = 0.0f;
			g_shovelDumped = false;
			g_hammerStriking = false;
			g_hammerStrikeTime = 0.0f;
			g_handleSeatVisual = 0.0f;
			g_viseTapHammerAnim = 0.0f;
			g_viseTapHammerAxial = false;
			g_resultLockTimer = 0.0f;
			g_hammerPose.init = false;
			g_tongsPose.init = false;
			g_whetstonePose.init = false;
			g_cruciblePose.init = false;
			g_pendingCloseConfirm = false;
			g_pendingCancel = false;
		}

		void EnterResultPhase()
		{
			g_result = g_sim.Evaluate();
			g_phase = Phase::Result;
			g_resultLockTimer = 0.35f;
			g_hold = Hold::None;
			g_handTool = HandTool::None;
			g_crucibleTilt = 0.0f;
			g_outputSpin = 0.0f;
			g_outputPitch = 0.0f;
			g_draggingOutput = false;
			g_camZoomOffset = 0.0f;
			Audio::SetLoop("loop_flame", 0.0f);
			Audio::SetLoop("loop_quench", 0.0f);
			Audio::SetLoop("loop_smelter", 0.0f);
			Audio::SetLoop("loop_pour", 0.0f);
			Audio::SetLoop("loop_sharpen", 0.0f);
			Audio::SetLoop("loop_polish", 0.0f);
			Audio::SetLoop("loop_wheel_spin", 0.0f);
			Audio::SetLoop("loop_wheel_grind", 0.0f);
			if (g_result.success) {
				Audio::Take("done", 0.62f, 0.0f);
				SpawnOutputPreviewIfSuccess();
				Toast(Tr("Forja concluída com sucesso!"), Ui::kGold, 3.0f);
			} else {
				Audio::Take("crack", 0.56f, 0.05f);
				Audio::Take("fizzle", 0.45f, 0.0f);
				Toast(g_result.failReason && *g_result.failReason ? g_result.failReason : Tr("A forja falhou!"),
					IM_COL32(235, 95, 80, 255), 3.5f);
			}
		}

		bool CanPickUpPiece()
		{
			if (g_phase != Phase::Forging) {
				return false;
			}
			const auto st = g_sim.CurrentStage();
			const auto loc = g_sim.Location();
			if (st == af::Stage::HeatForge || st == af::Stage::HeatMetal) {
				// Permite pegar o lingote se estiver na mesa (em QUALQUER modo — nunca trava!) ou pronto nas brasas
				if (loc == af::PieceLocation::Rack) {
					return true;
				}
				if (st == af::Stage::HeatMetal && !g_sim.IsSmeltMode() && loc == af::PieceLocation::Coals && g_sim.MetalReadyForAnvil()) {
					return true;
				}
			}
			if (st == af::Stage::CastMold) {
				return loc == af::PieceLocation::Mold && g_sim.MoldReadyToUnmold();
			}
			if (st == af::Stage::ShapeMetal) {
				if (loc == af::PieceLocation::Coals || loc == af::PieceLocation::Smelter) {
					return g_sim.MetalTemp() >= g_sim.MetalColdMin() + 0.08;
				}
				if (loc == af::PieceLocation::Anvil) {
					return g_sim.StrikesDone() >= g_sim.TargetCount() || !g_sim.MetalHotEnough();
				}
			}
			if (st == af::Stage::FinishVise && loc == af::PieceLocation::Quench) {
				return true;
			}
			return false;
		}

		Vec3 DesiredPiecePos()
		{
			if (g_hold == Hold::Piece) {
				double wx = g_piecePos.x, wy = g_piecePos.y;
				const double carryZ = 34.0;
				Scene::Unproject(g_mouseX, g_mouseY, carryZ, wx, wy);
				return { Clamp(wx, -245.0, 235.0), Clamp(wy, -78.0, 82.0), carryZ };
			}
			switch (g_sim.Location()) {
			case af::PieceLocation::Chest:
				return { L::kIngotBoxX, L::kIngotBoxY, g_groundZ + 22.0 };
			case af::PieceLocation::Coals:
				return { g_hearthFirePos.x, g_hearthFirePos.y, g_hearthFirePos.z + 2.0 };
			case af::PieceLocation::Smelter:
				return g_smelterMouthPos + Vec3{ 0.0, 4.0, 2.0 };
			case af::PieceLocation::Crucible:
				return g_cruciblePos + Vec3{ 0.0, 0.0, 5.0 };
			case af::PieceLocation::Mold:
				return ActiveMoldPos();
			case af::PieceLocation::Anvil:
				return { L::kAnvilX, L::kAnvilY, g_anvilTopZ + 0.4 };
			case af::PieceLocation::Quench:
				return {
					L::kTubX,
					L::kTubY,
					g_sim.IsSubmerged() ? (g_tubTopZ - 8.5) : (g_tubTopZ + 9.0)
				};
			case af::PieceLocation::Vise:
				if (g_sim.IsGrindWheelStep()) {
					// Trava o curso horizontal exclusivamente sobre a LAMINA (ponta a esquerda -X, guarda/cabo a direita +X),
					// usando o corte real da guarda para nunca encostar guarda ou cabo na pedra do rebolo!
					const double u = Clamp((g_sim.ViseCursorX() + 0.85) / 1.70, 0.0, 1.0);
					const double dispLen = WeaponRealDisplayLength(g_sim.Shape(), af::PieceLocation::Vise, true, false);
					const double guardCut = g_weaponMetrics.ready ? g_weaponMetrics.guardCutFrac : (0.5 - DefaultWeaponHandleFrac(g_sim.Shape()));
					const double baseOff = Clamp((-guardCut + 0.16) * dispLen, -0.22 * dispLen, 0.06 * dispLen);
					const double tipOff = 0.44 * dispLen;
					const double offX = baseOff + (tipOff - baseOff) * u;
					const bool   pressing = (g_hold == Hold::Vise && Overlay::ButtonHeld(0));
					const Vec3   off = RotZ(L::kGrindYaw).Rotate(Vec3{ offX, -1.2, 0.0 });
					return { g_grindWheelCenter.x + off.x, g_grindWheelCenter.y + off.y, g_grindWheelTopZ + (pressing ? 0.55 : 3.2) };
				}
				// Encaixa a lamina/cabo exatamente no vao vertical entre os mordentes da morsa (sem tocar o parafuso!)
				return VisePieceCenter();
			default:
				return { -66.0, -16.0, 1.4 };
			}
		}

		void TriggerPump()
		{
			if (!g_sim.CanPullBellows()) {
				return; // Aguarda a animacao atual do fole terminar completamente!
			}
			if (!g_sim.PumpBellows(1.0)) {
				if (!g_sim.HasCoal()) {
					if (g_bellowsSoundCd <= 0.0f) {
						Audio::Take("bellows", 0.30f, 0.08f, -0.45f);
						g_bellowsSoundCd = 0.75f;
					}
					Toast(g_sim.NeedsCoal() ? Tr("Coloque carvão na fornalha primeiro!") : Tr("Sem carvão nas brasas!"),
						IM_COL32(240, 185, 85, 255), 2.0f);
				}
				return;
			}
			if (g_bellowsSoundCd <= 0.0f) {
				Audio::Take("bellows", 0.54f, 0.06f, -0.45f);
				g_bellowsSoundCd = 0.85f;
			}
			SpawnFlame(g_hearthFirePos, static_cast<float>(g_sim.ForgeTemp()));
			SpawnRisingEmber(g_hearthFirePos, static_cast<float>(g_sim.ForgeTemp()));
		}

		void TriggerStokeSmelter()
		{
			// Anima a pa jogando carvao na fornalha da Fundicao com delay natural (sem spam de cliques!)
			if (g_shovelAnim > 0.0f) {
				return;
			}
			g_shovelAnim = 0.001f;
			g_shovelDumped = false;
			Audio::Take("shovel_scoop", 0.48f, 0.07f, 0.45f);
		}

		void HandlePieceDrop(float a_sx, float a_sy)
		{
			const float dCoals = ScreenDistTo(g_hearthFirePos, a_sx, a_sy);
			const float dSmelterDoor = ScreenDistTo(g_smelterDoorPos, a_sx, a_sy);
			const float dSmelterBody = ScreenDistTo(g_smelterBodyPos, a_sx, a_sy);
			const float dAnvil = ScreenDistTo({ L::kAnvilX, L::kAnvilY, g_anvilTopZ }, a_sx, a_sy);
			const float dTub = ScreenDistTo({ L::kTubX, L::kTubY, g_tubTopZ }, a_sx, a_sy);
			const float dVise = ScreenDistTo(VisePieceCenter(), a_sx, a_sy);

			const auto st = g_sim.CurrentStage();
			const auto loc = g_sim.Location();

			// 1. Modo Fundicao (Armadura / Escudo / Kit): hitbox alinhada com a porta superior direita da Fundicao (Door:0)!
			if (st == af::Stage::HeatMetal && g_sim.IsSmeltMode() && (loc == af::PieceLocation::Chest || loc == af::PieceLocation::Rack)) {
				if (dSmelterDoor < Ui::S(165)) {
					if (g_sim.LoadIngotToSmelter()) {
						Audio::Take("ingot_drop", 0.44f, 0.06f, 0.4f);
						SpawnSparks(g_smelterDoorPos, 16, 26.0f, 0.80f);
					}
				}
				// Se soltar fora da porta da Fundicao, volta limpo pro bau/mesa sem travar!
				return;
			}

			// 2. Modo Arma: carregar lingotes do bau direto para as brasas (se soltar fora das brasas, volta para a caixa de lingotes — nunca pousa na bancada!)
			if (st == af::Stage::HeatMetal && !g_sim.IsSmeltMode() && (loc == af::PieceLocation::Rack || loc == af::PieceLocation::Chest)) {
				if (dCoals < Ui::S(225)) {
					if (g_sim.PlaceInCoals()) {
						Audio::Take("ingot_drop", 0.44f, 0.06f, -0.3f);
						SpawnSparks(g_hearthFirePos, 8, 22.0f, static_cast<float>(g_sim.ForgeTemp()));
					}
				} else {
					Audio::Take("ingot_drop", 0.28f, 0.06f, 0.15f);
				}
				return;
			}

			// 3. Desmoldar do Molde -> Fornalha (reaquecer peca vermelha), Fundicao ou Bigorna!
			if (st == af::Stage::CastMold && loc == af::PieceLocation::Mold) {
				if (dCoals < Ui::S(225) && g_sim.PlaceInCoals()) {
					Audio::Take("ingot_drop", 0.44f, 0.06f, -0.30f);
				} else if (dAnvil < Ui::S(210) && g_sim.MoveToAnvil()) {
					Audio::Take("tongs", 0.48f, 0.06f, -0.15f);
				} else if (g_sim.IsSmeltMode() && (dSmelterDoor < Ui::S(180) || dSmelterBody < Ui::S(180)) && g_sim.LoadIngotToSmelter()) {
					Audio::Take("ingot_drop", 0.44f, 0.06f, 0.40f);
				}
				return;
			}

			// 4. Brasas / Fundicao -> Bigorna
			if (((st == af::Stage::HeatMetal && !g_sim.IsSmeltMode()) || st == af::Stage::ShapeMetal) &&
			    (loc == af::PieceLocation::Coals || loc == af::PieceLocation::Smelter)) {
				if (dAnvil < Ui::S(200)) {
					if (g_sim.MoveToAnvil()) {
						Audio::Take("tongs", 0.48f, 0.06f, 0.0f);
					}
				}
				return;
			}

			// 5. Bigorna -> Barril (se pronta) ou de volta para Brasas / Fundicao (se esfriou)
			if (st == af::Stage::ShapeMetal && loc == af::PieceLocation::Anvil) {
				if (g_sim.StrikesDone() >= g_sim.TargetCount() && dTub < Ui::S(200)) {
					if (g_sim.MoveToQuench()) {
						Audio::Take("tongs", 0.46f, 0.06f, 0.35f);
					}
				} else if (dCoals < Ui::S(200)) {
					if (g_sim.PlaceInCoals()) {
						Audio::Take("ingot_drop", 0.42f, 0.06f, -0.30f);
					}
				} else if (g_sim.IsSmeltMode() && (dSmelterDoor < Ui::S(180) || dSmelterBody < Ui::S(180))) {
					if (g_sim.LoadIngotToSmelter()) {
						Audio::Take("ingot_drop", 0.42f, 0.06f, 0.40f);
					}
				}
				return;
			}

			// 6. Barril -> Morsa ou centro da Bancada (acabamento final!)
			if (st == af::Stage::FinishVise && loc == af::PieceLocation::Quench) {
				if (dVise < Ui::S(225) && g_sim.MoveToVise()) {
					if (UsesBenchFinish()) {
						g_benchMold = 0; // Devolve qualquer molde para a estante para liberar a manta de couro na bancada!
					}
					Audio::Take(UsesBenchFinish() ? "vise_leather" : "vise", 0.50f, 0.06f, 0.25f);
				}
			}
		}

		void HandleHammerRelease(float a_sx, float a_sy)
		{
			double wx = L::kAnvilX;
			double wy = L::kAnvilY;
			Scene::Unproject(a_sx, a_sy, g_anvilTopZ + 2.0, wx, wy);
			const double halfLen = ActivePieceTargetHalfLen();
			double       nx = (wx - L::kAnvilX) / halfLen;
			double       ny = (wy - L::kAnvilY) / (L::kAnvilFaceHalfY * 0.85);

			// Se o jogador puxou e soltou o martelo FORA da peca/bigorna (ex.: metal esfriou e quis abortar o golpe),
			// cancela a martelada sem bater no metal frio e sem descontar integridade!
			const float dAnvil = ScreenDistTo({ L::kAnvilX, L::kAnvilY, g_anvilTopZ }, a_sx, a_sy);
			if ((std::abs(nx) > 1.35 || std::abs(ny) > 1.85) && dAnvil > Ui::S(145)) {
				g_sim.CancelHammerCharge();
				return;
			}

			float     tx = 0.0f, ty = 0.0f, rPx = 0.0f;
			const int activeIdx = g_sim.ActiveTargetIndex();
			if (activeIdx >= 0 && activeIdx < g_sim.TargetCount() && ActiveStrikeTargetScreen(tx, ty, rPx)) {
				const auto& tg = g_sim.Target(activeIdx);
				const float pxDist = std::hypot(a_sx - tx, a_sy - ty);
				if (pxDist <= rPx * 1.18f) {
					nx = tg.offsetX;
					ny = tg.offsetY;
				} else {
					const double dNorm = std::hypot(nx - tg.offsetX, ny - tg.offsetY);
					if (dNorm <= tg.radius) {
						nx = tg.offsetX + (tg.radius + 0.25);
					}
				}
			}

			const double tempBefore = g_sim.MetalTemp();
			const float  chargeBefore = static_cast<float>(g_sim.HammerCharge());
			const auto   fb = g_sim.ReleaseHammerStrike(nx, ny);
			if (fb == af::StrikeFeedback::None) {
				return;
			}
			const Vec3 impactPos{
				L::kAnvilX + Clamp(nx, -1.0, 1.0) * halfLen,
				L::kAnvilY + Clamp(ny, -0.5, 0.5) * L::kAnvilFaceHalfY,
				g_anvilTopZ + 2.4
			};
			// Animacao pesada de 3 fases no martelo (queda rapida -> pausa com leve tremida NO MARTELO -> retorno);
			// camera fica 100% estavel (ZERO tremor de camera)!
			g_hammerStriking = true;
			g_hammerStrikeTime = 0.0f;
			g_hammerStrikeCharge = chargeBefore;
			g_hammerStrikeIntensity = (fb == af::StrikeFeedback::TooHard) ? 1.25f
				: ((fb == af::StrikeFeedback::Good) ? (0.85f + 0.35f * chargeBefore) : 0.48f);
			g_hammerImpactPos = impactPos;
			g_hammerImpactFlash = (fb == af::StrikeFeedback::Good) ? static_cast<float>(Clamp((tempBefore - 0.30) / 0.65, 0.2, 1.0)) : 0.35f;
			g_screenFlash = (fb == af::StrikeFeedback::Good) ? (0.65f + 0.25f * chargeBefore) : 0.35f;

			switch (fb) {
			case af::StrikeFeedback::Good:
				// Pulso elastico de deformacao visual na peca a cada golpe quente bem acertado!
				g_strikeDeformAnim = 1.0f;
				// Diferenciacao sonora real por temperatura na Bigorna:
				// bem quente = tilintar metalico vivo; esfriando = timbre progressivamente mais seco/grave avisando pelo ouvido!
				if (tempBefore >= 0.72) {
					Audio::Take("hammer_hot", 0.62f, 0.03f, -0.22f);
				} else if (tempBefore >= 0.52) {
					Audio::Take("hammer_hot", 0.54f, 0.06f, -0.22f);
					Audio::Take("hammer_cold", 0.16f, 0.08f, -0.22f);
				} else {
					Audio::Take("hammer_hot", 0.36f, 0.09f, -0.22f);
					Audio::Take("hammer_cold", 0.44f, 0.06f, -0.22f);
				}
				SpawnHammerSparks(impactPos, tempBefore, 0.95f + 0.50f * chargeBefore, true);
				break;
			case af::StrikeFeedback::Weak:
				Audio::Take("hammer_hot", 0.36f, 0.12f, -0.22f);
				SpawnHammerSparks(impactPos, tempBefore, 0.35f, false);
				Toast(Tr("Golpe fraco"), IM_COL32(240, 195, 95, 255), 1.2f);
				break;
			case af::StrikeFeedback::TooHard:
				Audio::Take("hammer_cold", 0.58f, 0.05f, -0.22f);
				SpawnHammerSparks(impactPos, tempBefore, 1.25f, false);
				Toast(Tr("Força excessiva!"), IM_COL32(235, 105, 85, 255), 1.5f);
				break;
			case af::StrikeFeedback::Miss:
				Audio::Take("hammer_cold", 0.50f, 0.08f, -0.22f);
				SpawnHammerSparks(impactPos, tempBefore * 0.65, 0.40f, false);
				Toast(Tr("Fora do alvo!"), IM_COL32(235, 120, 90, 255), 1.2f);
				break;
			case af::StrikeFeedback::ColdMetal:
				Audio::Take("hammer_cold", 0.56f, 0.04f, -0.22f);
				Toast(Tr("Metal frio!"), IM_COL32(235, 100, 80, 255), 1.8f);
				break;
			case af::StrikeFeedback::Cracked:
				EnterResultPhase();
				break;
			default:
				break;
			}
		}

		void UpdateHoverTarget()
		{
			g_hover = HoverTarget::None;
			if (g_phase != Phase::Forging || g_hold != Hold::None) {
				return;
			}
			const auto  st = g_sim.CurrentStage();
			const auto  loc = g_sim.Location();
			const float mx = g_mouseX, my = g_mouseY;

			if (g_sim.CanAddCoalNow() && ScreenDistTo({ L::kCoalPileX, L::kCoalPileY, g_groundZ + 14.0 }, mx, my) < Ui::S(150)) {
				g_hover = HoverTarget::CoalPile; return;
			}
			if (ScreenDistTo(g_bellowsPos, mx, my) < Ui::S(135)) {
				g_hover = HoverTarget::Bellows; return;
			}
			if (ScreenDistTo({ L::kHammerRestX, L::kHammerRestY, 2.0 }, mx, my) < Ui::S(95)) {
				g_hover = HoverTarget::Hammer; return;
			}
			if (ScreenDistTo({ L::kTongsRestX, L::kTongsRestY, 2.0 }, mx, my) < Ui::S(95)) {
				g_hover = HoverTarget::Tongs; return;
			}
			if (ScreenDistTo({ L::kWhetstoneRestX, L::kWhetstoneRestY, 1.5 }, mx, my) < Ui::S(95)) {
				g_hover = HoverTarget::Whetstone; return;
			}
			if (st == af::Stage::HeatMetal && loc == af::PieceLocation::Chest &&
			    ScreenDistTo({ L::kIngotBoxX, L::kIngotBoxY, g_groundZ + 22.0 }, mx, my) < Ui::S(185)) {
				g_hover = HoverTarget::IngotBox; return;
			}
			if (st == af::Stage::CastMold && loc == af::PieceLocation::Crucible &&
			    ScreenDistTo(g_cruciblePos + Vec3{ 0, 0, 5.0 }, mx, my) < Ui::S(155)) {
				g_hover = HoverTarget::Crucible; return;
			}
			if (g_sim.IsSmeltMode() && ScreenDistTo(g_smelterMouthPos, mx, my) < Ui::S(175)) {
				g_hover = HoverTarget::Smelter; return;
			}
			if (st == af::Stage::FinishVise && ScreenDistTo(VisePieceCenter(), mx, my) < Ui::S(145)) {
				g_hover = HoverTarget::Vise; return;
			}
			if (st == af::Stage::Quench && ScreenDistTo({ L::kTubX, L::kTubY, g_tubTopZ }, mx, my) < Ui::S(195)) {
				g_hover = HoverTarget::Tub; return;
			}
			if (CanPickUpPiece() && ScreenDistTo(g_piecePos, mx, my) < Ui::S(125)) {
				g_hover = HoverTarget::Piece; return;
			}
			if (st == af::Stage::ShapeMetal && loc == af::PieceLocation::Anvil &&
			    ScreenDistTo({ L::kAnvilX, L::kAnvilY, g_anvilTopZ }, mx, my) < Ui::S(190)) {
				g_hover = HoverTarget::Anvil; return;
			}
		}

		void HandleViseFeedback(af::ViseFeedback a_fb, const af::ViseStepSpec& a_step, const Vec3& a_spot)
		{
			if (a_fb == af::ViseFeedback::None) {
				return;
			}
			if (a_fb == af::ViseFeedback::Tick || a_fb == af::ViseFeedback::Good) {
				const float vol = (a_fb == af::ViseFeedback::Good) ? 0.56f : 0.46f;
				switch (a_step.kind) {
				case af::ViseActionKind::Sharpen:
					if (a_fb == af::ViseFeedback::Good) {
						Audio::Take("vise_sharpen", 0.52f, 0.05f, 0.25f);
						SpawnSparks(a_spot, 22, 26.0f, 0.95f);
					} else {
						SpawnSparks(a_spot, 8, 22.0f, 0.95f);
					}
					break;
				case af::ViseActionKind::Polish:
					if (a_fb == af::ViseFeedback::Good) {
						SpawnSparks(a_spot, 18, 20.0f, 0.95f);
						Toast(Tr(g_sim.Mode() == af::CraftMode::SmeltArmor ? "Chapa polida e brilhante!" : "Metal polido e brilhante!"), IM_COL32(195, 228, 250, 255), 1.8f);
					}
					break;
				case af::ViseActionKind::Rivet:
					Audio::Take("vise_rivet", vol, 0.06f, 0.25f);
					SpawnSparks(a_spot, a_fb == af::ViseFeedback::Good ? 16 : 9, 20.0f, 0.72f);
					g_viseTapHammerAnim = 1.0f;
					g_viseTapHammerAxial = false;
					g_viseTapHammerPos = a_spot + Vec3{ 0.0, 0.0, 0.8 };
					break;
				case af::ViseActionKind::Leather:
					Audio::Take("vise_leather", vol, 0.07f, 0.25f);
					break;
				default:
					if (g_isIronDaggerProto && a_step.kind == af::ViseActionKind::Clamp) {
						if (a_step.gesture == af::ViseGesture::Rivet) {
							// Martelada horizontal ritmada no topo do pomo empurrando o cabo na espiga!
							g_viseTapHammerAnim = 1.0f;
							g_viseTapHammerAxial = true;
							g_viseTapHammerPos = g_hasHandlePommelWorld
								? (g_handlePommelWorld + Vec3{ 0.0, 0.6, 0.0 })
								: (a_spot + Vec3{ 0.0, 1.4, -0.4 });
							Audio::Take("mold_place", a_fb == af::ViseFeedback::Good ? 0.52f : 0.42f, 0.06f, 0.15f);
							Audio::Take("hammer_cold", 0.22f, 0.08f, 0.15f);
							if (a_fb == af::ViseFeedback::Good) {
								Toast(Tr("Cabo assentado na guarda! Crave os 2 rebites"), IM_COL32(225, 205, 145, 255), 1.8f);
							}
						} else if (a_step.gesture == af::ViseGesture::Tension) {
							if (a_fb == af::ViseFeedback::Good) {
								Audio::Take("mold_place", 0.44f, 0.05f, 0.15f);
								Toast(Tr("Cabo posicionado! Martele o pomo até encostar na guarda"), IM_COL32(225, 205, 145, 255), 1.8f);
							} else {
								Audio::Take("mold_pick", 0.34f, 0.06f, 0.15f);
							}
						} else {
							Audio::Take("vise", vol, 0.06f, 0.25f);
						}
					} else {
						Audio::Take("vise", vol, 0.06f, 0.25f);
					}
					break;
				}
				if (a_fb == af::ViseFeedback::Good && g_sim.IsFinished()) {
					EnterResultPhase();
				}
				return;
			}
			if (a_fb == af::ViseFeedback::Weak) {
				Audio::Take("vise", 0.28f, 0.14f, 0.25f);
				const char* wmsg = "Mantenha o ritmo sobre a peça";
				if (a_step.gesture == af::ViseGesture::Tension) {
					wmsg = (g_isIronDaggerProto && a_step.kind == af::ViseActionKind::Clamp)
						? "Deslize o cabo até encostar na guarda!"
						: "Puxe até a trava!";
				}
				else if (a_step.gesture == af::ViseGesture::Sharpen) wmsg = "Devagar! Passe a pedra com calma pelo fio";
				else if (a_step.gesture == af::ViseGesture::Polish) wmsg = "Passe o polidor com calma sobre a peça!";
				else if (a_step.gesture == af::ViseGesture::GrindWheel) {
					wmsg = (g_sim.GrindWheelSpeed() < 0.16)
						? "Aperte [ESPAÇO] repetidamente para girar o rebolo!"
						: "Deslize a lâmina devagar sobre a roda!";
				}
				Toast(Tr(wmsg), IM_COL32(240, 195, 95, 255), 1.4f);
				return;
			}
			if (a_fb == af::ViseFeedback::TooHard) {
				if (a_step.gesture == af::ViseGesture::Sharpen || a_step.gesture == af::ViseGesture::GrindWheel) {
					Audio::Take("whetstone", 0.36f, 0.14f, 0.25f);
					SpawnSparks(a_spot, 5, 16.0f, 0.22f);
					if (a_step.gesture == af::ViseGesture::GrindWheel && g_sim.IsGrindOverheating()) {
						SpawnSteam(a_spot, 2);
					}
				} else if (a_step.gesture == af::ViseGesture::Tension || a_step.gesture == af::ViseGesture::Wrap) {
					Audio::Take("vise_leather", 0.38f, 0.12f, 0.25f);
				} else {
					Audio::Take("hammer_cold", 0.44f, 0.08f, 0.25f);
					SpawnSparks(a_spot, 6, 18.0f, 0.22f);
				}
				const char* msg = "Fora do ponto!";
				if (a_step.gesture == af::ViseGesture::Tension) msg = "Esticou demais!";
				else if (a_step.gesture == af::ViseGesture::Sharpen) msg = "Saiu do gume!";
				else if (a_step.gesture == af::ViseGesture::GrindWheel) msg = "Deslize a lâmina! Superaquecendo o fio!";
				else if (a_step.gesture == af::ViseGesture::Rivet) msg = "Fora do ritmo do rebite!";
				else if (a_step.gesture == af::ViseGesture::TraceRim) msg = "Saiu da borda!";
				Toast(Tr(msg), IM_COL32(235, 105, 85, 255), 1.3f);
				return;
			}
			if (a_fb == af::ViseFeedback::Broken) {
				EnterResultPhase();
			}
		}

		void FinishCoalToss()
		{
			if (!g_coalTossing) {
				return;
			}
			g_coalTossing = false;
			g_coalTossTime = 0.0f;
			if (!g_coalTossToSmelter) {
				if (g_sim.AddCoal()) {
					Audio::Take("coal", 0.46f, 0.08f, -0.35f);
					SpawnCoalDust(g_hearthFirePos, 6);
					if (g_sim.ForgeTemp() > 0.08) {
						SpawnSparks(g_hearthFirePos, 10, 22.0f, static_cast<float>(Clamp(g_sim.ForgeTemp(), 0.25, 1.0)));
					}
				}
			} else {
				if (g_sim.IsSmeltMode() && g_sim.StokeSmelter(1.0)) {
					Audio::Take("shovel_dump", 0.48f, 0.08f, 0.45f);
					SpawnCoalDust(g_smelterFireboxPos, 5);
					SpawnSparks(g_smelterFireboxPos, 14, 24.0f, static_cast<float>(g_sim.SmelterTemp()));
				}
			}
		}

		void ProcessInput(float a_dt)
		{
			Overlay::MousePos(g_mouseX, g_mouseY);

			const auto  keys = Overlay::TakeKeys();
			const auto  presses = Overlay::TakePresses();
			const float wheel = Overlay::TakeWheel();
			if (std::abs(wheel) > 0.001f) {
				g_camZoomOffset = static_cast<float>(Clamp(g_camZoomOffset - wheel * 10.0, -45.0, 55.0));
			}

			if (g_pendingCancel) {
				g_pendingCancel = false;
				CloseSession(true, "cancelled_by_player");
				return;
			}
			if (g_pendingCloseConfirm && g_phase == Phase::Result) {
				g_pendingCloseConfirm = false;
				CloseSession(false);
				return;
			}

			if (g_resultLockTimer > 0.0f) {
				g_resultLockTimer = (std::max)(0.0f, g_resultLockTimer - a_dt);
			}

			for (int sc : keys) {
				if (sc == kKeyEsc) {
					if (g_phase != Phase::Result) {
						CloseSession(true, "cancelled_by_player");
					}
					return;
				}
				// Rebolo giratorio (estilo KCD2): cada aperto de [ESPACO] da uma pisada ritmada no pedal!
				// (Nota: [ESPACO] NAO fecha mais a tela de conclusao para evitar fechar sem querer ao sair do rebolo!)
				if (g_phase == Phase::Forging && g_sim.IsGrindWheelStep() && sc == kKeySpace) {
					g_sim.PedalGrindWheel(1.0);
				}
			}

			// Tela de conclusao: permite girar livremente o item pronto arrastando com o mouse!
			if (g_phase == Phase::Result) {
				for (const auto& pr : presses) {
					if (pr.button == 0) {
						if (pr.down && !pr.onUi) {
							g_draggingOutput = true;
							g_dragOutLastX = pr.x;
							g_dragOutLastY = pr.y;
						} else if (!pr.down) {
							g_draggingOutput = false;
						}
					}
				}
				if (g_draggingOutput && Overlay::ButtonHeld(0)) {
					const float dx = g_mouseX - g_dragOutLastX;
					const float dy = g_mouseY - g_dragOutLastY;
					g_dragOutLastX = g_mouseX;
					g_dragOutLastY = g_mouseY;
					g_outputSpin += dx * 0.011f;
					g_outputPitch = static_cast<float>(Clamp(g_outputPitch + dy * 0.008, -0.85, 0.85));
				} else {
					g_draggingOutput = false;
				}
				return;
			}

			if (g_phase != Phase::Forging) {
				return;
			}

			bool viseJustPressed = false;
			bool viseJustReleased = false;
			float viseEventX = g_mouseX;
			float viseEventY = g_mouseY;

			// Puxada suave e continua do fole enquanto o jogador SEGURA o clique na corda:
			// so inicia nova puxada quando a animacao anterior terminou por completo (CanPullBellows)!
			if (g_hold == Hold::Bellows) {
				if (Overlay::ButtonHeld(0)) {
					if (g_sim.CanPullBellows()) {
						g_sim.SetBellowsPulling(true);
						if (g_sim.HasCoal() && g_bellowsSoundCd <= 0.0f) {
							Audio::Take("bellows", 0.52f, 0.06f, -0.45f);
							SpawnFlame(g_hearthFirePos, static_cast<float>(g_sim.ForgeTemp()));
							SpawnRisingEmber(g_hearthFirePos, static_cast<float>(g_sim.ForgeTemp()));
							g_bellowsSoundCd = 0.95f;
						}
					}
				} else {
					g_sim.SetBellowsPulling(false);
					g_hold = Hold::None;
				}
			}

			// Despejo gradual do cadinho: so derrama enquanto SEGURA LMB em cima do molde CORRETO ja colocado na bancada!
			// Ao soltar LMB, o cadinho desvira e continua livre na mao (HandTool::Crucible)!
			if (g_hold == Hold::Crucible) {
				if (g_handTool == HandTool::Crucible && Overlay::ButtonHeld(0) &&
				    g_sim.CurrentStage() == af::Stage::CastMold && g_sim.Location() == af::PieceLocation::Crucible &&
				    IsActiveMoldOnBench()) {
					const float dMold = ScreenDistTo(ActiveMoldPos(), g_mouseX, g_mouseY);
					g_sim.SetPouring(dMold < Ui::S(215));
				} else {
					g_sim.SetPouring(false);
					g_hold = Hold::None;
				}
			}

			for (const auto& pr : presses) {
				// Botao direito: pousa ferramenta atual no suporte padrao
				if (pr.button == 1 && pr.down) {
					if (g_handTool != HandTool::None && g_hold == Hold::None) {
						const char* putSfx = (g_handTool == HandTool::Crucible) ? "mold_place"
							: (g_handTool == HandTool::Whetstone ? "whetstone" : "tongs");
						g_handTool = HandTool::None;
						Audio::Take(putSfx, 0.34f, 0.08f, 0.0f);
					}
					continue;
				}
				if (pr.button != 0) {
					continue;
				}
				if (pr.down && pr.onUi) {
					continue;
				}

				if (pr.down) {
					const auto  st = g_sim.CurrentStage();
					const auto  loc = g_sim.Location();
					const float dPiece = ScreenDistTo(g_piecePos, pr.x, pr.y);
					const float dRope = ScreenDistToSegment(g_bellowsPos, g_ropeTopPos, pr.x, pr.y);
					const float dCoalPile = ScreenDistTo({ L::kCoalPileX, L::kCoalPileY, g_groundZ + 14.0 }, pr.x, pr.y);
					const float dChest = ScreenDistTo({ L::kIngotBoxX, L::kIngotBoxY, g_groundZ + 22.0 }, pr.x, pr.y);
					const float dTongsRest = ScreenDistTo({ L::kTongsRestX, L::kTongsRestY, 2.0 }, pr.x, pr.y);
					const float dHammerRest = ScreenDistTo({ L::kHammerRestX, L::kHammerRestY, 2.0 }, pr.x, pr.y);
					const float dWhetstoneRest = ScreenDistTo({ L::kWhetstoneRestX, L::kWhetstoneRestY, 1.5 }, pr.x, pr.y);
					const float dAnvil = ScreenDistTo({ L::kAnvilX, L::kAnvilY, g_anvilTopZ }, pr.x, pr.y);
					const float dTub = ScreenDistTo({ L::kTubX, L::kTubY, g_tubTopZ }, pr.x, pr.y);
					const float dSmelterFirebox = ScreenDistTo(g_smelterFireboxPos, pr.x, pr.y);
					const float dSmelter = (std::min)(dSmelterFirebox, ScreenDistTo(g_smelterBodyPos, pr.x, pr.y));
					const Vec3  crucibleRestPos = g_smelterSpoutPos + Vec3{ 0.0, -3.5, 0.5 };
					const float dCrucibleRest = ScreenDistTo(crucibleRestPos + Vec3{ 0, 0, 5.0 }, pr.x, pr.y);
					const float dCrucible = ScreenDistTo(g_cruciblePos + Vec3{ 0, 0, 5.0 }, pr.x, pr.y);
					const float dActiveMold = ScreenDistTo(ActiveMoldPos(), pr.x, pr.y);
					const float dVise = ScreenDistTo(VisePieceCenter(), pr.x, pr.y);
					const auto  denyBusyTool = []() {
						Audio::Take("ui_deny", 0.34f, 0.04f, 0.0f);
						Toast(Tr("Guarde a ferramenta atual antes!"), IM_COL32(245, 195, 95, 255), 1.6f);
					};

					// 0. Carvao: disponivel para jogar na fornalha (exige maos vazias — nao troca ferramenta automaticamente!)
					if (g_sim.CanAddCoalNow() && dCoalPile < Ui::S(180)) {
						if (g_handTool != HandTool::None) {
							denyBusyTool();
							continue;
						}
						if (g_coalTossing) {
							FinishCoalToss();
						}
						g_hold = Hold::Coal;
						g_coalChunkPos = { L::kCoalPileX, L::kCoalPileY, g_groundZ + 18.0 };
						Audio::Take("coal", 0.36f, 0.10f, -0.25f);
						continue;
					}

					// 1. Corda do fole: liberada a qualquer momento (inclusive durante Fundicao/Molde/Tempera de Armadura/Escudo!)
					if (st != af::Stage::Finished && !(st == af::Stage::FinishVise && loc == af::PieceLocation::Vise) &&
					    dRope < Ui::S(92)) {
						if (g_handTool != HandTool::None) {
							denyBusyTool();
							continue;
						}
						if (!g_sim.CanPullBellows()) {
							continue; // Ignora clique no meio da animacao!
						}
						g_hold = Hold::Bellows;
						g_bellowsDragAnchorY = pr.y;
						if (!g_sim.HasCoal()) {
							TriggerPump();
						} else {
							g_sim.SetBellowsPulling(true);
							if (g_bellowsSoundCd <= 0.0f) {
								Audio::Take("bellows", 0.52f, 0.06f, -0.45f);
								SpawnFlame(g_hearthFirePos, static_cast<float>(g_sim.ForgeTemp()));
								SpawnRisingEmber(g_hearthFirePos, static_cast<float>(g_sim.ForgeTemp()));
								g_bellowsSoundCd = 0.95f;
							}
						}
						continue;
					}

					// 1a2. Estante de moldes ao fundo: exige maos vazias (nao permite pegar/trocar molde segurando cadinho ou ferramenta!)
					if (CanSwapBenchMold() && !(st == af::Stage::FinishVise && loc == af::PieceLocation::Vise)) {
						int   bestMold = 0;
						float bestDist = Ui::S(115);
						for (int mIdx = 1; mIdx <= 3; ++mIdx) {
							const float dShelf = ScreenDistTo(ShelfMoldPos(mIdx), pr.x, pr.y);
							if (dShelf < bestDist) {
								bestDist = dShelf;
								bestMold = mIdx;
							}
						}
						if (bestMold != 0) {
							if (g_handTool != HandTool::None) {
								denyBusyTool();
								continue;
							}
							if (g_benchMold == bestMold) {
								g_benchMold = 0;
								Audio::Take("mold_place", 0.48f, 0.06f, 0.0f);
							} else {
								g_benchMold = bestMold;
								Audio::Take("mold_pick", 0.50f, 0.05f, 0.0f);
							}
							continue;
						}
					}

					// 1b. Cadinho livre na mao (HandTool::Crucible):
					// - Clicar no cadinho na saida da Fundicao pega na mao (exige maos vazias!)
					// - Clicar com o esquerdo no lugar padrao do cadinho pousa ele de volta na Fundicao!
					// - Com o cadinho na mao sobre o molde na bancada, segurar clique esquerdo vira de lado e despeja!
					if (g_handTool == HandTool::Crucible && dCrucibleRest < Ui::S(180)) {
						g_handTool = HandTool::None;
						g_sim.SetPouring(false);
						Audio::Take("mold_place", 0.38f, 0.06f, 0.35f);
						continue;
					}
					if (st == af::Stage::CastMold && loc == af::PieceLocation::Crucible) {
						if (g_handTool == HandTool::Crucible) {
							const float dWorkPad = ScreenDistTo({ L::kMoldWorkX, L::kMoldWorkY, 2.5 }, pr.x, pr.y);
							if (IsActiveMoldOnBench() && dActiveMold < Ui::S(195)) {
								g_hold = Hold::Crucible;
								g_sim.SetPouring(true);
								continue;
							} else if (!IsActiveMoldOnBench() && dWorkPad < Ui::S(175)) {
								Audio::Take("ui_deny", 0.36f, 0.04f, 0.0f);
								Toast(std::string("Guarde o cadinho e pegue o ") + ActiveMoldLabel() + " na estante!", IM_COL32(245, 195, 95, 255), 2.2f);
								continue;
							}
						} else if (dCrucible < Ui::S(180)) {
							if (g_handTool != HandTool::None) {
								denyBusyTool();
								continue;
							}
							g_handTool = HandTool::Crucible;
							Audio::Take("tongs", 0.42f, 0.06f, 0.35f);
							continue;
						}
					}

					// 1c. Lingote(s) dentro do Bau: em armas, exige aquecer a fornalha antes; em fundicao, liberado desde HeatMetal!
					if ((st == af::Stage::HeatForge || st == af::Stage::HeatMetal) && loc == af::PieceLocation::Chest && dChest < Ui::S(200)) {
						if (st == af::Stage::HeatForge && !g_sim.IsSmeltMode()) {
							Audio::Take("ui_deny", 0.34f, 0.04f, 0.0f);
							Toast(Tr("Aqueça a fornalha antes de colocar o lingote!"), IM_COL32(245, 195, 95, 255), 1.8f);
							continue;
						}
						if (g_handTool != HandTool::None) {
							denyBusyTool();
							continue;
						}
						g_piecePos = { L::kIngotBoxX, L::kIngotBoxY, g_groundZ + 26.0 };
						g_hold = Hold::Piece;
						Audio::Take("ingot_pick", 0.44f, 0.07f, 0.25f);
						continue;
					}

					// 1d. Fundicao (Smelter): clicar na Fundicao ou na pa para jogar carvao a qualquer momento (exige maos vazias!)
					if (g_sim.IsSmeltMode() && st != af::Stage::Finished && !(st == af::Stage::FinishVise && loc == af::PieceLocation::Vise) &&
					    (dSmelter < Ui::S(245) || ScreenDistTo({ L::kSmelterX + 58.0, L::kSmelterY - 62.0, g_groundZ + 20.0 }, pr.x, pr.y) < Ui::S(145))) {
						if (st == af::Stage::ShapeMetal && loc == af::PieceLocation::Smelter &&
						    g_sim.MetalTemp() >= g_sim.MetalColdMin() + 0.08 && g_handTool == HandTool::Tongs && dPiece < Ui::S(120)) {
							// Permite puxar a peca reaquecida com a pinca
						} else {
							if (g_handTool != HandTool::None) {
								denyBusyTool();
								continue;
							}
							TriggerStokeSmelter();
							continue;
						}
					}

					// 2. Pegar/guardar ferramenta na mesa: SEM troca automatica — precisa guardar a atual antes de pegar outra!
					if (dHammerRest < Ui::S(110)) {
						if (g_handTool == HandTool::Hammer) {
							g_handTool = HandTool::None;
							Audio::Take("tongs", 0.34f, 0.08f, 0.0f);
						} else if (g_handTool == HandTool::None) {
							g_handTool = HandTool::Hammer;
							Audio::Take("hammer_cold", 0.30f, 0.08f, -0.15f);
						} else {
							denyBusyTool();
						}
						continue;
					}
					if (dTongsRest < Ui::S(115)) {
						if (g_handTool == HandTool::Tongs) {
							g_handTool = HandTool::None;
							Audio::Take("tongs", 0.34f, 0.08f, 0.0f);
						} else if (g_handTool == HandTool::None) {
							g_handTool = HandTool::Tongs;
							Audio::Take("tongs", 0.42f, 0.06f, 0.0f);
						} else {
							denyBusyTool();
						}
						continue;
					}
					if (dWhetstoneRest < Ui::S(105)) {
						if (g_handTool == HandTool::Whetstone) {
							g_handTool = HandTool::None;
							Audio::Take("whetstone", 0.36f, 0.08f, 0.15f);
						} else if (g_handTool == HandTool::None) {
							g_handTool = HandTool::Whetstone;
							Audio::Take("whetstone", 0.46f, 0.06f, 0.15f);
						} else {
							denyBusyTool();
						}
						continue;
					}

					// 3. Pegar o lingote/peca (frio na mesa ou pos-tempera pega de maos vazias; metal quente exige Pinca!)
					if (CanPickUpPiece() && dPiece < Ui::S(155)) {
						const bool isCold = (loc == af::PieceLocation::Rack && g_sim.MetalTemp() < 0.35) ||
						                    (st == af::Stage::FinishVise && loc == af::PieceLocation::Quench);
						if (!isCold && g_handTool != HandTool::Tongs) {
							Audio::Take("ui_deny", 0.36f, 0.04f, 0.0f);
							continue;
						}
						if (isCold && g_handTool != HandTool::None && g_handTool != HandTool::Tongs) {
							denyBusyTool();
							continue;
						}
						g_hold = Hold::Piece;
						Audio::Take(isCold ? "ingot_pick" : "tongs", 0.44f, 0.07f, 0.0f);
						continue;
					}

					// 4. Bigorna: martelar exige estar com o MARTELO na mao
					if (st == af::Stage::ShapeMetal && loc == af::PieceLocation::Anvil &&
					    g_sim.StrikesDone() < g_sim.TargetCount()) {
						float tx = 0.0f, ty = 0.0f, rPx = 0.0f;
						const bool nearTarget = ActiveStrikeTargetScreen(tx, ty, rPx) && (std::hypot(pr.x - tx, pr.y - ty) < rPx * 2.4f);
						if (dAnvil < Ui::S(240) || nearTarget) {
							if (g_handTool != HandTool::Hammer) {
								Audio::Take("ui_deny", 0.36f, 0.04f, 0.0f);
								continue;
							}
							g_hold = Hold::Hammer;
							g_sim.BeginHammerCharge();
							continue;
						}
					}

					// 5. Tempera no barril de agua (aceita maos vazias ou Pinca; nao aceita martelo/pedra/cadinho!)
					if (st == af::Stage::Quench && dTub < Ui::S(220)) {
						if (g_handTool != HandTool::None && g_handTool != HandTool::Tongs) {
							denyBusyTool();
							continue;
						}
						g_hold = Hold::Quench;
						g_sim.SetQuenching(true);
						Audio::Take("quench", 0.52f, 0.06f, 0.45f);
						continue;
					}

					// 6. Morsa / Rebolo Giratorio (close-up de cima com gestos reais e props 3D!)
					const bool  inCloseUpVise = (st == af::Stage::FinishVise && loc == af::PieceLocation::Vise);
					const float viseHitR = inCloseUpVise ? Ui::S(520) : Ui::S(245);
					const float dWork = g_sim.IsGrindWheelStep()
						? ScreenDistTo({ g_grindWheelCenter.x, g_grindWheelCenter.y, g_grindWheelTopZ }, pr.x, pr.y)
						: dVise;
					if (st == af::Stage::FinishVise && dWork < viseHitR) {
						if (loc != af::PieceLocation::Vise) {
							if (g_sim.MoveToVise()) {
								g_handTool = HandTool::None;
								if (UsesBenchFinish()) {
									g_benchMold = 0;
								}
								Audio::Take(UsesBenchFinish() ? "vise_leather" : "vise", 0.48f, 0.06f, 0.25f);
							}
						} else {
							const bool needsStone = (g_sim.CurrentViseStep().gesture == af::ViseGesture::Sharpen);
							if (needsStone && g_handTool != HandTool::Whetstone) {
								Audio::Take("ui_deny", 0.36f, 0.04f, 0.0f);
								Toast(Tr("Pegue a pedra de amolar na bancada!"), IM_COL32(240, 195, 95, 255), 1.8f);
								continue;
							}
							if (!needsStone && g_handTool != HandTool::None) {
								denyBusyTool();
								continue;
							}
							g_hold = Hold::Vise;
							viseJustPressed = true;
							viseEventX = pr.x;
							viseEventY = pr.y;
						}
						continue;
					}
				} else {
					const Hold prev = g_hold;
					g_hold = Hold::None;

					if (prev == Hold::Bellows) {
						g_sim.SetBellowsPulling(false);
					} else if (prev == Hold::Coal) {
						const float dCoals = ScreenDistTo(g_hearthFirePos, pr.x, pr.y);
						const float dFirebox = ScreenDistTo(g_smelterFireboxPos, pr.x, pr.y);
						if (dCoals < Ui::S(235)) {
							g_coalTossing = true;
							g_coalTossTime = 0.0f;
							g_coalTossStart = g_coalChunkPos;
							g_coalTossEnd = g_hearthFirePos + Vec3{ (Rand01() - 0.5) * 14.0, (Rand01() - 0.5) * 10.0, 2.5 };
							g_coalTossToSmelter = false;
						} else if (g_sim.IsSmeltMode() && dFirebox < Ui::S(195)) {
							g_coalTossing = true;
							g_coalTossTime = 0.0f;
							g_coalTossStart = g_coalChunkPos;
							g_coalTossEnd = g_smelterFireboxPos + Vec3{ 0.0, -2.0, 2.5 };
							g_coalTossToSmelter = true;
						}
					} else if (prev == Hold::Crucible) {
						// Ao soltar o clique esquerdo, para de despejar mas o cadinho CONTINUA livre na mao (HandTool::Crucible)!
						g_sim.SetPouring(false);
					} else if (prev == Hold::Piece) {
						const auto beforeLoc = g_sim.Location();
						HandlePieceDrop(pr.x, pr.y);
						if (g_sim.Location() != beforeLoc && g_sim.Location() == af::PieceLocation::Vise) {
							g_handTool = HandTool::None;
						}
					} else if (prev == Hold::Hammer && g_sim.IsChargingHammer()) {
						HandleHammerRelease(pr.x, pr.y);
						if (g_phase == Phase::Result) return;
					} else if (prev == Hold::Quench) {
						const auto qfb = g_sim.ReleaseQuench();
						if (qfb == af::QuenchFeedback::Cracked || (qfb == af::QuenchFeedback::Success && g_sim.IsFinished())) {
							EnterResultPhase();
							return;
						} else if (qfb == af::QuenchFeedback::Success && g_sim.CurrentStage() == af::Stage::FinishVise) {
							Audio::Take("quench", 0.44f, 0.05f, 0.4f);
						} else if (qfb == af::QuenchFeedback::NeedMore) {
							Toast(Tr("Ainda quente!"), IM_COL32(240, 195, 95, 255), 1.4f);
						}
					} else if (prev == Hold::Vise) {
						viseJustReleased = true;
						viseEventX = pr.x;
						viseEventY = pr.y;
					}
				}
			}

			// Atualizacao continua dos gestos tateis da Morsa (Twist, Wrap, Sharpen, Rivet, Tension, TraceRim)!
			if (g_phase == Phase::Forging && g_sim.CurrentStage() == af::Stage::FinishVise &&
			    g_sim.Location() == af::PieceLocation::Vise) {
				const float sx = (viseJustPressed || viseJustReleased) ? viseEventX : g_mouseX;
				const float sy = (viseJustPressed || viseJustReleased) ? viseEventY : g_mouseY;
				double      lx = 0.0, ly = 0.0;
				ScreenToViseLocal(sx, sy, lx, ly);
				const auto  stepBefore = g_sim.CurrentViseStep();
				const bool  stoneOk = (stepBefore.gesture != af::ViseGesture::Sharpen) || (g_handTool == HandTool::Whetstone);
				const bool  down = stoneOk && (g_hold == Hold::Vise) && Overlay::ButtonHeld(0);
				if (g_hold == Hold::Vise && !Overlay::ButtonHeld(0) && !viseJustReleased) {
					g_hold = Hold::None;
					viseJustReleased = true;
				}
				const Vec3 spot = ViseLocalToWorld(lx, ly);
				const auto vfb = g_sim.UpdateVisePointer(lx, ly, down, stoneOk && viseJustPressed, viseJustReleased, a_dt);
				HandleViseFeedback(vfb, stepBefore, spot);
			}
		}

		void UpdateVisualsAndParticles(float a_dt)
		{
			g_time += a_dt;
			if (g_toastTimer > 0.0f) g_toastTimer = (std::max)(0.0f, g_toastTimer - a_dt);
			if (g_hammerStriking) {
				g_hammerStrikeTime += a_dt;
				if (g_hammerStrikeTime >= 0.38f) {
					g_hammerStriking = false;
					g_hammerStrikeTime = 0.0f;
				}
			}
			if (g_hammerImpactFlash > 0.0f) g_hammerImpactFlash = (std::max)(0.0f, g_hammerImpactFlash - a_dt * 7.5f);
			if (g_bellowsSoundCd > 0.0f) g_bellowsSoundCd = (std::max)(0.0f, g_bellowsSoundCd - a_dt);
			if (g_screenFlash > 0.0f) g_screenFlash = (std::max)(0.0f, g_screenFlash - a_dt * 6.0f);
			if (g_strikeDeformAnim > 0.0f) g_strikeDeformAnim = (std::max)(0.0f, g_strikeDeformAnim - a_dt * 4.2f);

			// Animacao suave da pa jogando carvao na Fundicao (com delay natural de ~1.35s)
			if (g_shovelAnim > 0.0f) {
				g_shovelAnim += a_dt / 1.35f;
				if (g_shovelAnim >= 0.62f && !g_shovelDumped) {
					g_shovelDumped = true;
					if (g_sim.StokeSmelter(1.0)) {
						Audio::Take("shovel_dump", 0.50f, 0.07f, 0.45f);
						SpawnFlame(g_smelterFireboxPos, static_cast<float>(g_sim.SmelterTemp()), 8.0f);
						SpawnSparks(g_smelterFireboxPos + Vec3{ 0.0, -6.0, 3.0 }, 16, 26.0f, static_cast<float>(g_sim.SmelterTemp()));
						SpawnCoalDust(g_smelterFireboxPos, 5);
					}
				}
				if (g_shovelAnim >= 1.0f) {
					g_shovelAnim = 0.0f;
					g_shovelDumped = false;
				}
			}

			// Inclinacao gradual do cadinho ao despejar metal liquido no molde
			const float targetTilt = g_sim.IsPouring() ? 1.0f : 0.0f;
			g_crucibleTilt += (targetTilt - g_crucibleTilt) * static_cast<float>(Clamp(a_dt * 4.2, 0.0, 1.0));

			// 1. Bancada + Morsa separada (rotacionada 90 graus, parafuso a direita +X, mordentes a esquerda -X, alinhada com pequena margem embaixo e na direita!)
			double tblScale = 1.18;
			double slabMaxX = 81.7;
			double slabMinY = -33.2;
			if (g_usingNativeTable && Scene::Valid(g_pFloor)) {
				// Com a morsa separada da bancada, tmax.z agora e o tampo de pedra RockSlab exato em z = 0.0!
				const double topAnchorZ = 0.0;
				const double tableLen = g_usingNativeWorkbench ? 172.0 : 168.0;
				const float  tableStretchY = g_usingNativeWorkbench ? 0.95f : 1.0f;
				if (PlaceFitted(g_pFloor, { 0.0, -2.0, topAnchorZ }, {}, tableLen, 2, 1, true, 1.0f, tableStretchY, 1.0f, &tblScale)) {
					Vec3 tmin{}, tmax{};
					if (Scene::Bounds(g_pFloor, tmin, tmax)) {
						g_groundZ = topAnchorZ - (tmax.z - tmin.z) * tblScale;
						// alignLongToX rotaciona dy (eixo longo) para X mundo e dx para Y mundo
						const double tdx = tmax.x - tmin.x;
						const double tdy = tmax.y - tmin.y;
						if (tdy > tdx * 1.15) {
							slabMaxX = (tdy * 0.5) * tblScale * tableStretchY;
							slabMinY = -2.0 - (tdx * 0.5) * tblScale;
						} else {
							slabMaxX = (tdx * 0.5) * tblScale;
							slabMinY = -2.0 - (tdy * 0.5) * tblScale * tableStretchY;
						}
					}
				}
			} else if (Scene::Valid(g_pFloor)) {
				Scene::Hide(g_pFloor, false);
				Scene::Place(g_pFloor, { 0.0, -2.0, 0.0 }, {});
				g_groundZ = -52.0;
			}
			// Morsa independente: RotZ(kPi) coloca Object06 (parafuso) na DIREITA (+X), bloco movel central Object02:0 no meio,
			// bloco fixo esquerdo em +X_local (esquerda no mundo), com o VAO REAL DOS MORDENTES entre o bloco esquerdo e o central!
			// Alinha a base de madeira da morsa com pequena margem da borda direita e inferior da mesa (Imagem 2).
			if (Scene::Valid(g_pVise)) {
				Vec3 vmin{}, vmax{};
				if (Scene::Bounds(g_pVise, vmin, vmax)) {
					// Compensa o leve desalinhamento anti-horario do modelo original girando no sentido horario (-0.048 rad)
					// para alinhar a base e os mordentes perfeitamente paralelos as bordas da bancada e a lamina!
					const Quat   viseRot = RotZ(kPi - 0.048);
					const double vScale = tblScale;
					double       woodMinX = vmin.x;
					double       woodMaxY = vmax.y;
					double       woodMinY = vmin.y;
					double       localGapX = +9.6;
					bool         hasWoodBox = false;
					for (const auto& sb : Scene::ShapeBoxes(g_pVise)) {
						if (sb.name.find("object06") == std::string::npos) {
							if (!hasWoodBox) {
								woodMinX = sb.lo.x;
								woodMinY = sb.lo.y;
								woodMaxY = sb.hi.y;
								hasWoodBox = true;
							} else {
								woodMinX = (std::min)(woodMinX, sb.lo.x);
								woodMinY = (std::min)(woodMinY, sb.lo.y);
								woodMaxY = (std::max)(woodMaxY, sb.hi.y);
							}
						}
						if (sb.name.find("object02") != std::string::npos) {
							// Object02:0 e o mordente movel central [-0.24..+7.31]; o vao real dos mordentes fica logo a ESQUERDA (+X_local = sb.hi.x + 2.3)!
							localGapX = sb.hi.x + 2.3;
						}
					}
					// Ancora o canto inferior direito da base de madeira (woodMinX, woodMaxY) usando viseRot.Rotate
					// para manter pequena margem limpa tanto na borda direita quanto na borda inferior da bancada!
					const Vec3   anchorLocal{ woodMinX, woodMaxY, vmin.z };
					const Vec3   anchorRot = viseRot.Rotate(anchorLocal * vScale);
					const double desiredRightEdge = slabMaxX - 1.2;
					const double desiredBottomEdge = slabMinY + 1.8;
					const Vec3   vPos{
						desiredRightEdge - anchorRot.x,
						desiredBottomEdge - anchorRot.y,
						-anchorRot.z
					};
					Scene::Hide(g_pVise, false);
					Scene::Place(g_pVise, vPos, viseRot, static_cast<float>(vScale));
					SetPropHighlight(g_pVise, 0.0f);

					// Centro exato da fenda vertical entre os dois mordentes esquerdo e central!
					const Vec3 localGap{ localGapX, (woodMinY + woodMaxY) * 0.5, vmax.z - 1.10 };
					g_viseClampPos = vPos + viseRot.Rotate(localGap * vScale);
				}
			}
			if (Scene::Valid(g_pStoneFloor)) {
				Scene::Hide(g_pStoneFloor, false);
				Scene::Place(g_pStoneFloor, { 0.0, 0.0, g_groundZ }, {});
			}
			if (Scene::Valid(g_pBackWall)) {
				Scene::Hide(g_pBackWall, false);
				Scene::Place(g_pBackWall, { 0.0, 248.0, g_groundZ }, {});
			}
			// Clutter organico de oficina apoiado no piso (ou empilhado sobre caixotes!)
			for (const auto& c : g_clutter) {
				if (!Scene::Valid(c.id)) continue;
				const Quat cRot = (std::abs(c.pitch) > 0.001) ? (RotZ(c.yaw) * RotX(c.pitch)) : RotZ(c.yaw);
				PlaceFitted(c.id, { c.pos.x, c.pos.y, g_groundZ + c.pos.z }, cRot, c.size, c.fitMode, 0, false);
			}

			// 2. Forja real + brasas + fole de couro natural (SEM espremer suporte!) + corda/puxador exatos!
			if (g_usingNativeForge) {
				Vec3 fmin{}, fmax{};
				if (Scene::Valid(g_pHearth) && Scene::Bounds(g_pHearth, fmin, fmax)) {
					const Vec3   sz = fmax - fmin;
					const double refDim = (std::max)({ 0.01, sz.x, sz.y });
					const double fScale = 276.0 / refDim;
					Quat         fRot = RotZ(-2.35);
					if (sz.y > sz.x * 1.15) fRot = fRot * RotZ(kPi * 0.5);
					const Vec3 pivot{ (fmin.x + fmax.x) * 0.5, (fmin.y + fmax.y) * 0.5, fmin.z };
					const Vec3 fPos = Vec3{ L::kHearthX, L::kHearthY, g_groundZ } - fRot.Rotate(pivot * fScale);

					Scene::Hide(g_pHearth, false);
					Scene::Place(g_pHearth, fPos, fRot, static_cast<float>(fScale));

					if (Scene::Valid(g_pCoals)) {
						Scene::Hide(g_pCoals, false);
						Scene::Place(g_pCoals, fPos, fRot, static_cast<float>(fScale));
						auto&       clk = Scene::LookOf(g_pCoals);
						const float glowT = static_cast<float>(Clamp((g_sim.ForgeTemp() - 0.22) / 0.78, 0.0, 1.0));
						clk.unshadowed = (glowT > 0.15f);
						clk.tint[0] = 0.16f + 0.34f * glowT;
						clk.tint[1] = 0.15f + 0.14f * glowT;
						clk.tint[2] = 0.16f + 0.04f * glowT;
						CoalsEmissive(g_sim.ForgeTemp(), clk.emissive);

						Vec3 cmin{}, cmax{};
						if (Scene::Bounds(g_pCoals, cmin, cmax)) {
							const Vec3 cMid{ (cmin.x + cmax.x) * 0.5, (cmin.y + cmax.y) * 0.5, cmax.z };
							g_hearthFirePos = fPos + fRot.Rotate(cMid * fScale);
						}
					}

					// Curva S suave (Hermite) para movimento natural e fluido do fole e da corda!
					const float rawComp = static_cast<float>(g_sim.BellowsAnim());
					const float comp = rawComp * rawComp * (3.0f - 2.0f * rawComp);

					if (g_usingNativeBellowsPart && Scene::Valid(g_pBellows)) {
						Scene::Hide(g_pBellows, false);
						// Fecha apenas o fole de couro (bellows:6) mantendo sua base fixa no lugar (sem espremer o suporte nem o poste!)
						const float zShrink = 1.0f - 0.14f * comp;
						double      baseCompZ = 0.0;
						Vec3        bmin{}, bmax{};
						if (Scene::Bounds(g_pBellows, bmin, bmax)) {
							// Mantem bmin.z exatamente parado no mundo enquanto o topo do fole fecha suavemente para baixo!
							baseCompZ = bmin.z * fScale * (1.0 - zShrink);
						}
						Scene::Place(g_pBellows, fPos + Vec3{ 0.0, 0.0, baseCompZ }, fRot, static_cast<float>(fScale));
						Scene::Stretch(g_pBellows, 1.0f, 1.0f, zShrink);
					}

					if (g_usingNativeRopePart && Scene::Valid(g_pRopeHandle)) {
						const double ropeDrop = -comp * 11.5;
						Scene::Hide(g_pRopeHandle, false);
						Scene::Place(g_pRopeHandle, fPos + Vec3{ 0.0, 0.0, ropeDrop }, fRot, static_cast<float>(fScale));
						SetPropHighlight(g_pRopeHandle, 0.0f); // Sem piscar amarelo!

						// Mede o puxador real L2_Handle:6 isoladamente para a hitbox ficar EXATAMENTE na corda e no puxador!
						bool foundHandle = false;
						for (const auto& sb : Scene::ShapeBoxes(g_pRopeHandle)) {
							if (sb.name.find("l2_handle") != std::string::npos) {
								const Vec3 hMid{ (sb.lo.x + sb.hi.x) * 0.5, (sb.lo.y + sb.hi.y) * 0.5, (sb.lo.z + sb.hi.z) * 0.5 };
								g_bellowsPos = fPos + Vec3{ 0.0, 0.0, ropeDrop } + fRot.Rotate(hMid * fScale);
								g_ropeTopPos = g_bellowsPos + Vec3{ 0.0, 0.0, 75.0 };
								foundHandle = true;
								break;
							}
						}
						if (!foundHandle) {
							Vec3 rmin{}, rmax{};
							if (Scene::Bounds(g_pRopeHandle, rmin, rmax)) {
								const Vec3 rLow{ (rmin.x + rmax.x) * 0.5, (rmin.y + rmax.y) * 0.5, rmin.z + 10.0 };
								const Vec3 rHigh{ (rmin.x + rmax.x) * 0.5, (rmin.y + rmax.y) * 0.5, rmax.z };
								g_bellowsPos = fPos + Vec3{ 0.0, 0.0, ropeDrop } + fRot.Rotate(rLow * fScale);
								g_ropeTopPos = fPos + Vec3{ 0.0, 0.0, ropeDrop } + fRot.Rotate(rHigh * fScale);
							}
						}
					}
				}
			} else {
				if (Scene::Valid(g_pHearth)) {
					Scene::Hide(g_pHearth, false);
					Scene::Place(g_pHearth, { L::kHearthX, L::kHearthY, g_groundZ }, RotZ(-2.35), 8.2f);
				}
				if (Scene::Valid(g_pCoals)) {
					Scene::Hide(g_pCoals, false);
					Scene::Place(g_pCoals, { L::kHearthX, L::kHearthY, L::kCoalsZ }, {}, 7.6f);
					CoalsEmissive(g_sim.ForgeTemp(), Scene::LookOf(g_pCoals).emissive);
				}
				if (Scene::Valid(g_pBellows)) {
					const float comp = static_cast<float>(g_sim.BellowsAnim());
					PlaceFitted(g_pBellows, { L::kBellowsX, L::kBellowsY, g_groundZ }, RotZ(-0.55), 52.0, 2, 0, true,
						1.0f, 1.0f, 1.0f - 0.28f * comp);
					g_bellowsPos = { L::kBellowsX, L::kBellowsY, g_groundZ + 12.0 };
				}
			}

			// 3. Bigorna
			const double anvilH = (std::max)(34.0, (L::kAnvilTopZ - g_groundZ) * 0.80);
			g_anvilTopZ = g_groundZ + anvilH;
			if (g_usingNativeAnvil) {
				PlaceFitted(g_pAnvil, { L::kAnvilX, L::kAnvilY, g_groundZ }, RotZ(0.18), anvilH, 1, 0, true);
			} else {
				if (Scene::Valid(g_pStump)) { Scene::Hide(g_pStump, false); Scene::Place(g_pStump, { L::kAnvilX, L::kAnvilY, g_groundZ }, {}, 6.0f); }
				if (Scene::Valid(g_pAnvil)) { Scene::Hide(g_pAnvil, false); Scene::Place(g_pAnvil, { L::kAnvilX, L::kAnvilY, g_anvilTopZ - 14.0 }, {}, 5.0f); }
			}

			// 4. Barril de agua
			const double tubBaseZ = g_groundZ - 22.0;
			const double tubH = 54.0;
			if (g_usingNativeTub) {
				double tScale = 1.0;
				if (PlaceFitted(g_pTub, { L::kTubX, L::kTubY, tubBaseZ }, RotZ(-0.45), tubH, 1, 0, false, 0.82f, 0.82f, 1.0f, &tScale)) {
					Vec3 tmin{}, tmax{};
					if (Scene::Bounds(g_pTub, tmin, tmax)) {
						const double diam = (std::min)(tmax.x - tmin.x, tmax.y - tmin.y) * tScale * 0.82;
						g_tubInnerR = Clamp(diam * 0.455, 8.0, 26.0);
						g_tubTopZ = tubBaseZ + tubH;
					}
				}
				if (Scene::Valid(g_pWater)) {
					const float waterScale = static_cast<float>(g_tubInnerR / 5.55);
					Scene::Hide(g_pWater, false);
					Scene::Place(g_pWater, { L::kTubX, L::kTubY, g_tubTopZ - 4.8 }, {}, waterScale);
				}
			} else {
				if (Scene::Valid(g_pTub)) { Scene::Hide(g_pTub, false); Scene::Place(g_pTub, { L::kTubX, L::kTubY, g_groundZ }, {}, 4.6f); }
				if (Scene::Valid(g_pWater)) { Scene::Hide(g_pWater, false); Scene::Place(g_pWater, { L::kTubX, L::kTubY, L::kTubWaterZ }, {}, 4.4f); }
			}
			SetPropHighlight(g_pTub, 0.0f);

			// 4b. Fundicao (Smelter) aumentada em +30% (362u) + medicao exata de Porta (Door:0), Saida/Bica e Fornalha!
			if (g_usingNativeSmelter && Scene::Valid(g_pSmelter)) {
				Vec3 smin{}, smax{};
				if (Scene::Bounds(g_pSmelter, smin, smax)) {
					const Vec3   sz = smax - smin;
					const double refDim = (std::max)({ 0.01, sz.x, sz.y });
					const double sScale = 362.0 / refDim;
					const Quat   sRot = RotZ(-0.55);
					const Vec3   pivot{ (smin.x + smax.x) * 0.5, (smin.y + smax.y) * 0.5, smin.z };
					const Vec3   sPos = Vec3{ L::kSmelterX, L::kSmelterY, g_groundZ } - sRot.Rotate(pivot * sScale);

					Scene::Hide(g_pSmelter, false);
					Scene::Place(g_pSmelter, sPos, sRot, static_cast<float>(sScale));
					SetPropHighlight(g_pSmelter, 0.0f);

					g_smelterBodyPos = { L::kSmelterX, L::kSmelterY, g_groundZ + 86.0 };
					bool foundDoor = false, foundSpout = false, foundMouldSpout = false, foundFirebox = false;
					for (const auto& sb : Scene::ShapeBoxes(g_pSmelter)) {
						const Vec3 mid{ (sb.lo.x + sb.hi.x) * 0.5, (sb.lo.y + sb.hi.y) * 0.5, (sb.lo.z + sb.hi.z) * 0.5 };
						const Vec3 topMid{ (sb.lo.x + sb.hi.x) * 0.5, (sb.lo.y + sb.hi.y) * 0.5, sb.hi.z };
						if (!foundDoor && sb.name.find("door") != std::string::npos) {
							g_smelterDoorPos = sPos + sRot.Rotate(mid * sScale);
							foundDoor = true;
						}
						if (sb.name.find("slag (mould)") != std::string::npos) {
							g_smelterSpoutPos = sPos + sRot.Rotate(topMid * sScale) + Vec3{ 0.0, -4.0, 2.0 };
							foundMouldSpout = true;
							foundSpout = true;
						} else if (!foundMouldSpout && !foundSpout && (sb.name.find("bucket") != std::string::npos || sb.name.find("spout") != std::string::npos)) {
							g_smelterSpoutPos = sPos + sRot.Rotate(mid * sScale) + Vec3{ 0.0, -8.0, -4.0 };
							foundSpout = true;
						}
						if (!foundFirebox && (sb.name.find("inside charcoal") != std::string::npos || sb.name.find("smelter01coal") != std::string::npos)) {
							g_smelterFireboxPos = sPos + sRot.Rotate(mid * sScale);
							foundFirebox = true;
						}
					}
					if (!foundDoor) {
						g_smelterDoorPos = { L::kSmelterX + 34.0, L::kSmelterY - 40.0, g_groundZ + 76.0 };
					}
					if (!foundSpout) {
						g_smelterSpoutPos = { L::kSmelterX - 42.0, L::kSmelterY - 56.0, g_groundZ + 28.0 };
					}
					if (!foundFirebox) {
						g_smelterFireboxPos = { L::kSmelterX + 36.0, L::kSmelterY - 48.0, g_groundZ + 22.0 };
					}
					g_smelterMouthPos = g_smelterSpoutPos;
				}
			}

			// Pilha de carvao ao lado da Fundicao + Pa animada entrando de FRENTE (lamina na boca, cabo pra fora!)
			const Vec3 smelterCoalPos{ L::kSmelterX + 66.0, L::kSmelterY - 68.0, g_groundZ };
			if (Scene::Valid(g_pSmelterCoalPile)) {
				PlaceFitted(g_pSmelterCoalPile, smelterCoalPos, RotZ(-0.42), 46.0, 2, 0, false);
				SetPropHighlight(g_pSmelterCoalPile, 0.0f);
			}
			bool shovelCarryingCoal = false;
			Vec3 shovelCoalWorld{};
			if (Scene::Valid(g_pShovel)) {
				auto smooth = [](double u) {
					const double c = Clamp(u, 0.0, 1.0);
					return c * c * (3.0 - 2.0 * c);
				};
				// Direcao horizontal da pilha de carvao ate a boca inferior da Fundicao (lamina aponta para la!)
				const double toFireDx = g_smelterFireboxPos.x - smelterCoalPos.x;
				const double toFireDy = g_smelterFireboxPos.y - smelterCoalPos.y;
				const double fireYaw = std::atan2(toFireDy, toFireDx);

				// Posicoes exatas da PONTA DA LAMINA (nunca atravessa a parede nem entra de costas!)
				const Vec3 restTip{ smelterCoalPos.x + 4.0, smelterCoalPos.y - 2.0, g_groundZ + 4.0 };
				const Vec3 scoopTip{ smelterCoalPos.x - 6.0, smelterCoalPos.y + 2.0, g_groundZ + 3.0 };
				const Vec3 fireApproachTip{ g_smelterFireboxPos.x + 22.0, g_smelterFireboxPos.y - 22.0, g_smelterFireboxPos.z + 4.0 };
				const Vec3 fireDumpTip{ g_smelterFireboxPos.x + 8.0, g_smelterFireboxPos.y - 10.0, g_smelterFireboxPos.z + 2.0 };

				Vec3   tipPos = restTip;
				double shYaw = fireYaw - 0.18;
				double shDip = 1.08;   // > 0 aponta a lamina (-Z local) para baixo e o cabo para cima
				double shTwist = 0.0;  // rotacao em torno do proprio cabo para virar a concha ao despejar

				if (g_shovelAnim > 0.0f) {
					const double t = g_shovelAnim;
					if (t < 0.28) {
						// Fase 1: baixa o cabo e cava o carvao com a lamina de frente
						const double s = smooth(t / 0.28);
						tipPos = restTip + (scoopTip - restTip) * s;
						shYaw = (fireYaw - 0.18) + 0.18 * s;
						shDip = 1.08 - 0.78 * s; // 1.08 -> 0.30
					} else if (t < 0.62) {
						// Fase 2: ergue a lamina carregada em arco suave ate a entrada da fornalha
						const double s = smooth((t - 0.28) / 0.34);
						tipPos = scoopTip + (fireApproachTip - scoopTip) * s;
						tipPos.z += std::sin(s * kPi) * 14.0;
						shYaw = fireYaw;
						shDip = 0.30 - 0.22 * s; // 0.30 -> 0.08 (quase horizontal levando o carvao)
						shovelCarryingCoal = true;
					} else if (t < 0.78) {
						// Fase 3: encosta a lamina na boca da fornalha e gira a concha despejando o carvao!
						const double s = smooth((t - 0.62) / 0.16);
						tipPos = fireApproachTip + (fireDumpTip - fireApproachTip) * s;
						shYaw = fireYaw;
						shDip = 0.08 + 0.24 * s;
						shTwist = 1.65 * s;
					} else {
						// Fase 4: recua suavemente de volta a pilha de carvao
						const double s = smooth((t - 0.78) / 0.22);
						tipPos = fireDumpTip + (restTip - fireDumpTip) * s;
						tipPos.z += std::sin(s * kPi) * 8.0;
						shYaw = fireYaw - 0.18 * s;
						shDip = 0.32 + 0.76 * s;
						shTwist = 1.65 * (1.0 - s);
					}
				}
				const Quat shRot = RotZ(shYaw) * RotY(-kPi * 0.5 + shDip) * RotZ(shTwist);
				// Centro da pa recuado 27u a partir da ponta da lamina (-Z local)
				const Vec3 shCenter = tipPos - shRot.Rotate(Vec3{ 0.0, 0.0, -27.0 });
				PlaceFitted(g_pShovel, shCenter, shRot, 54.0, 0, 2, false);
				SetPropHighlight(g_pShovel, 0.0f);
				if (shovelCarryingCoal) {
					shovelCoalWorld = tipPos - shRot.Rotate(Vec3{ 0.0, 0.0, -7.0 }) + Vec3{ 0.0, 0.0, 3.0 };
				}
			}

			if (Scene::Valid(g_pCoalPile)) {
				// Saco aberto de estopa com carvao transbordando apoiado firme no chao (2a foto!)
				PlaceFitted(g_pCoalPile, { L::kCoalPileX, L::kCoalPileY, g_groundZ }, RotZ(-0.28), 34.0, 1, 0, false);
				SetPropHighlight(g_pCoalPile, 0.0f);
			}
			if (Scene::Valid(g_pIngotBox)) {
				// Bau de lingotes +10% maior e mais recuado embaixo da bancada
				PlaceFitted(g_pIngotBox, { L::kIngotBoxX, L::kIngotBoxY, g_groundZ }, RotZ(kPi - 0.14), 53.0, 2, 0, false);
				SetPropHighlight(g_pIngotBox, 0.0f);
			}

			// Estante de Moldes logo atras da bancada + Base refrataria limpa no centro da mesa!
			const double shelfBaseZ = g_groundZ + 52.0;
			g_moldShelfTopZ = shelfBaseZ + L::kMoldShelfTopLocalZ;
			if (Scene::Valid(g_pMoldShelf)) {
				Scene::Hide(g_pMoldShelf, false);
				Scene::Place(g_pMoldShelf, { L::kMoldShelfX, L::kMoldShelfY, shelfBaseZ }, {}, 1.0f);
				SetPropHighlight(g_pMoldShelf, 0.0f);
			}
			const bool showBenchWorkMat = (UsesBenchFinish() && g_sim.CurrentStage() == af::Stage::FinishVise);
			if (showBenchWorkMat && g_benchMold != 0) {
				g_benchMold = 0; // Mantem o centro da bancada 100% limpo para a manta de montagem da Armadura/Escudo!
			}
			if (Scene::Valid(g_pMoldPad)) {
				Scene::Hide(g_pMoldPad, showBenchWorkMat);
				if (!showBenchWorkMat) {
					Scene::Place(g_pMoldPad, { L::kMoldWorkX, L::kMoldWorkY, 0.0 }, {}, 1.0f);
					SetPropHighlight(g_pMoldPad, 0.0f);
				}
			}
			if (Scene::Valid(g_pWorkMat)) {
				Scene::Hide(g_pWorkMat, !showBenchWorkMat);
				if (showBenchWorkMat) {
					Scene::Place(g_pWorkMat, { L::kMoldWorkX, L::kMoldWorkY, 0.02 }, {}, 1.0f);
					SetPropHighlight(g_pWorkMat, 0.0f);
				}
			}

			// 3 Moldes esculpidos: em pe inclinados 73 graus na estante ao fundo; ao clicar, voam em arco suave ate a base da bancada!
			const Scene::Id moldIds[3] = { g_pMoldKit, g_pMoldArmor, g_pMoldShield };
			const float     shelfScales[3] = { 1.12f, 1.12f, 1.08f };
			const float     tableScales[3] = { 1.04f, 1.04f, 1.00f };
			static constexpr double kShelfTiltRad = 73.0 * kPi / 180.0;
			for (int mi = 0; mi < 3; ++mi) {
				const float want = (g_benchMold == (mi + 1)) ? 1.0f : 0.0f;
				g_moldAnim[mi] += (want - g_moldAnim[mi]) * static_cast<float>(Clamp(a_dt * 7.5, 0.0, 1.0));
				if (std::abs(want - g_moldAnim[mi]) < 0.002f) {
					g_moldAnim[mi] = want;
				}
				if (!Scene::Valid(moldIds[mi])) {
					continue;
				}
				const double u = g_moldAnim[mi];
				const double s = u * u * (3.0 - 2.0 * u);
				const Vec3   sPos = ShelfMoldPos(mi + 1);
				const Vec3   tPos{ L::kMoldWorkX, L::kMoldWorkY, 0.65 };
				const double arcZ = std::sin(s * kPi) * 14.0;
				const Vec3   curPos{
					sPos.x + (tPos.x - sPos.x) * s,
					sPos.y + (tPos.y - sPos.y) * s,
					sPos.z + (tPos.z - sPos.z) * s + arcZ
				};
				const Quat  curRot = RotX(kShelfTiltRad * (1.0 - s));
				const float curSc = shelfScales[mi] + (tableScales[mi] - shelfScales[mi]) * static_cast<float>(s);
				Scene::Hide(moldIds[mi], false);
				Scene::Place(moldIds[mi], curPos, curRot, curSc);
				SetPropHighlight(moldIds[mi], 0.0f);
			}

			// Cadinho de fundicao: livre na mao (HandTool::Crucible) sem lockar no molde; ao segurar LMB sobre o molde,
			// gira suavemente DE LADO em torno do proprio cabo horizontal (-Y), despejando pelo bico lateral (-X)!
			const bool showCrucible = g_sim.IsSmeltMode() &&
				(g_handTool == HandTool::Crucible || g_hold == Hold::Crucible ||
				 (g_sim.CurrentStage() == af::Stage::CastMold && g_sim.Location() == af::PieceLocation::Crucible));
			if (showCrucible && Scene::Valid(g_pCrucible)) {
				Vec3 dstCruciblePos{};
				Quat dstCrucibleRot = RotZ(0.32);
				double crucibleSpeed = 14.0;
				if (g_handTool == HandTool::Crucible) {
					double wx = g_cruciblePos.x, wy = g_cruciblePos.y;
					const double carryZ = 22.0 - 4.5 * g_crucibleTilt;
					Scene::Unproject(g_mouseX, g_mouseY, carryZ, wx, wy);
					// Desloca o copo levemente para a direita do cursor ao virar para o bico lateral (-X) cair exatamente onde o mouse aponta!
					dstCruciblePos = { Clamp(wx + 7.5 * g_crucibleTilt, -160.0, 295.0), Clamp(wy, -68.0, 78.0), carryZ };
					// Cabo (-Y local) permanece HORIZONTAL na mao enquanto RotY negativo gira o copo DE LADO para a esquerda (-X)!
					dstCrucibleRot = RotZ(-0.14) * RotY(-g_crucibleTilt * 1.18);
					crucibleSpeed = 18.0;
				} else {
					dstCruciblePos = g_smelterSpoutPos + Vec3{ 0.0, -3.5, 0.5 };
					dstCrucibleRot = RotZ(0.35);
					crucibleSpeed = 12.0;
				}
				StepSmoothPose(g_cruciblePose, dstCruciblePos, dstCrucibleRot, 1.55, a_dt, crucibleSpeed, 8.0);
				g_cruciblePos = g_cruciblePose.pos;
				const Quat cRot = g_cruciblePose.rot;
				Scene::Hide(g_pCrucible, false);
				Scene::Place(g_pCrucible, g_cruciblePos, cRot, 1.55f);
				SetPropHighlight(g_pCrucible, 0.0f);

				const double pourP = g_sim.PourProgress();
				if (Scene::Valid(g_pCrucibleMolten) && pourP < 0.96) {
					const float remainScale = static_cast<float>(1.55 * (1.0 - 0.42 * pourP));
					const Vec3  moltenOff = cRot.Rotate(Vec3{ 0.0, 0.0, -2.6 * pourP });
					Scene::Hide(g_pCrucibleMolten, false);
					Scene::Place(g_pCrucibleMolten, g_cruciblePos + moltenOff, cRot, remainScale);
					ApplyMaterialLook(g_pCrucibleMolten, 0.96, 1.35f, false);
				} else if (Scene::Valid(g_pCrucibleMolten)) {
					Scene::Hide(g_pCrucibleMolten, true);
				}

				// Fio continuo de metal liquido derretido caindo do BICO LATERAL (-X local) do cadinho direto no molde!
				if (g_sim.IsPouring() && g_crucibleTilt > 0.25f) {
					const Vec3 lipPos = g_cruciblePos + cRot.Rotate(Vec3{ -8.6, 0.0, 6.8 });
					const Vec3 moldCenter = ActiveMoldPos() + Vec3{ 0.0, 0.0, 1.0 };
					g_pourDropAcc += a_dt * 42.0f;
					while (g_pourDropAcc >= 1.0f) {
						g_pourDropAcc -= 1.0f;
						Particle drop{};
						drop.pos = lipPos + Vec3{ (Rand01() - 0.5) * 1.4, (Rand01() - 0.5) * 1.4, 0.0 };
						const Vec3 toMold = moldCenter - drop.pos;
						drop.vel = { toMold.x * 2.4 + (Rand01() - 0.5) * 2.0, toMold.y * 2.4 + (Rand01() - 0.5) * 2.0, -34.0 - 12.0 * Rand01() };
						drop.life = 0.28f + 0.10f * Rand01();
						drop.size = 1.6f + 0.9f * Rand01();
						drop.stretch = 2.8f;
						drop.seed = Rand01() * 100.0f;
						drop.kind = Render3D::Sprite::Kind::Ember;
						drop.color[0] = 1.0f;
						drop.color[1] = 0.68f + 0.26f * Rand01();
						drop.color[2] = 0.18f + 0.24f * Rand01();
						drop.color[3] = 0.96f;
						g_particles.push_back(drop);
					}
					if (Rand01() < a_dt * 14.0f) {
						SpawnSparks(moldCenter + Vec3{ 0.0, 0.0, 1.5 }, 2, 16.0f, 0.92f);
					}
				}
			} else {
				if (Scene::Valid(g_pCrucible)) Scene::Hide(g_pCrucible, true);
				if (Scene::Valid(g_pCrucibleMolten)) Scene::Hide(g_pCrucibleMolten, true);
			}

			// Metal liquido/solidificando dentro do molde na bancada: sobe suavemente do fundo da cavidade esculpida!
			for (Scene::Id mid : { g_pMoltenFillKit, g_pMoltenFillArmor, g_pMoltenFillShield }) {
				if (Scene::Valid(mid)) Scene::Hide(mid, true);
			}
			const bool showPouringFill = (g_sim.CurrentStage() == af::Stage::CastMold && g_sim.Location() == af::PieceLocation::Crucible && g_sim.PourProgress() > 0.02);
			const bool showSolidFill = (g_sim.CurrentStage() == af::Stage::CastMold && g_sim.Location() == af::PieceLocation::Mold && g_hold != Hold::Piece);
			if ((showPouringFill || showSolidFill) && IsActiveMoldOnBench()) {
				Scene::Id fillId = g_pMoltenFillArmor;
				float     fsc = 1.04f;
				if (g_sim.Mode() == af::CraftMode::SmeltKit) { fillId = g_pMoltenFillKit; fsc = 1.04f; }
				else if (g_sim.Mode() == af::CraftMode::SmeltShield) { fillId = g_pMoltenFillShield; fsc = 1.00f; }
				if (Scene::Valid(fillId)) {
					const float fillFrac = showSolidFill ? 1.0f : static_cast<float>(Clamp(g_sim.PourProgress(), 0.05, 1.0));
					const double riseZ = 0.70 - (1.0 - fillFrac) * 1.15;
					Scene::Hide(fillId, false);
					Scene::Place(fillId, { L::kMoldWorkX, L::kMoldWorkY, riseZ }, {}, fsc);
					Scene::Stretch(fillId, 1.0f, 1.0f, 1.0f);
					ApplyMaterialLook(fillId, showSolidFill ? g_sim.MetalTemp() : 0.95, 1.22f, g_hover == HoverTarget::Piece);
				}
			}

			// Carvao 3D: arraste suave, arremesso parabolico realista na fornalha, ou carregado na pa da Fundicao!
			if (g_coalTossing) {
				constexpr float kCoalTossDur = 0.36f;
				g_coalTossTime += a_dt;
				if (g_coalTossTime >= kCoalTossDur) {
					FinishCoalToss();
				}
			}
			if (Scene::Valid(g_pCoalChunk)) {
				if (g_hold == Hold::Coal) {
					double wx = g_coalChunkPos.x, wy = g_coalChunkPos.y;
					Scene::Unproject(g_mouseX, g_mouseY, 26.0, wx, wy);
					const Vec3 targetCoal{ Clamp(wx, -245.0, 235.0), Clamp(wy, -78.0, 82.0), 26.0 };
					g_coalChunkPos = g_coalChunkPos + (targetCoal - g_coalChunkPos) * Clamp(a_dt * 18.0, 0.0, 1.0);
					Scene::Hide(g_pCoalChunk, false);
					Scene::Place(g_pCoalChunk, g_coalChunkPos, RotZ(0.45 + 0.14 * std::sin(g_time * 3.0)) * RotX(0.18), 1.65f);
				} else if (g_coalTossing) {
					constexpr float kCoalTossDur = 0.36f;
					const double u = Clamp(static_cast<double>(g_coalTossTime / kCoalTossDur), 0.0, 1.0);
					Vec3 p = g_coalTossStart + (g_coalTossEnd - g_coalTossStart) * u;
					p.z += 16.0 * 4.0 * u * (1.0 - u); // Arco parabolico natural caindo no leito de brasas
					const float sc = static_cast<float>(1.65 - 0.45 * u);
					Scene::Hide(g_pCoalChunk, false);
					Scene::Place(g_pCoalChunk, p, RotX(u * 4.2) * RotZ(0.45 + u * 2.4), sc);
				} else if (shovelCarryingCoal) {
					Scene::Hide(g_pCoalChunk, false);
					Scene::Place(g_pCoalChunk, shovelCoalWorld, RotZ(0.6), 1.85f);
				} else {
					Scene::Hide(g_pCoalChunk, true);
				}
			}

			// 4c. Rebolo Giratorio NATIVO do Skyrim em diagonal organica (L::kGrindYaw) e 100% livre da Fundicao,
			// com roda giratoria no eixo X local e PEDAL animado a cada pisada no [ESPACO]!
			if (g_usingNativeGrindstone && Scene::Valid(g_pGrindFrame)) {
				Vec3 fmin{}, fmax{}, wmin{}, wmax{};
				if (Scene::Bounds(g_pGrindFrame, fmin, fmax)) {
					const bool hasWheel = Scene::Valid(g_pGrindWheel) && Scene::Bounds(g_pGrindWheel, wmin, wmax);
					const double fH = (std::max)(0.01, fmax.z - fmin.z);
					const double gScale = 64.0 / fH;
					const Quat   frameRot = RotZ(L::kGrindYaw);
					const Vec3   fPivot{ (fmin.x + fmax.x) * 0.5, (fmin.y + fmax.y) * 0.5, fmin.z };
					const Vec3   fPos = Vec3{ L::kGrindX, L::kGrindY, g_groundZ } - frameRot.Rotate(fPivot * gScale);

					Scene::Hide(g_pGrindFrame, false);
					Scene::Place(g_pGrindFrame, fPos, frameRot, static_cast<float>(gScale));

					if (Scene::Valid(g_pGrindPedal)) {
						// Pedal desce suavemente a cada pisada no [ESPACO] e volta a subir com a inercia!
						const double pedalDrop = -g_sim.GrindPedalAnim() * 4.2 * gScale;
						Scene::Hide(g_pGrindPedal, false);
						Scene::Place(g_pGrindPedal, fPos + Vec3{ 0.0, 0.0, pedalDrop }, frameRot, static_cast<float>(gScale));
					}

					if (hasWheel) {
						const Vec3   wMid{ (wmin.x + wmax.x) * 0.5, (wmin.y + wmax.y) * 0.5, (wmin.z + wmax.z) * 0.5 };
						const Vec3   wCenterWorld = fPos + frameRot.Rotate(wMid * gScale);
						const double wRadius = (wmax.z - wmin.z) * 0.5 * gScale;
						g_grindWheelCenter = wCenterWorld;
						g_grindWheelTopZ = wCenterWorld.z + wRadius;

						const Quat spinLocal = RotX(g_sim.GrindWheelAngle());
						const Quat wRot = frameRot * spinLocal;
						const Vec3 wPos = wCenterWorld - wRot.Rotate(wMid * gScale);
						Scene::Hide(g_pGrindWheel, false);
						Scene::Place(g_pGrindWheel, wPos, wRot, static_cast<float>(gScale));
					} else {
						g_grindWheelCenter = { L::kGrindX, L::kGrindY, g_groundZ + 38.0 };
						g_grindWheelTopZ = g_groundZ + 52.0;
					}
				}
			} else {
				if (Scene::Valid(g_pGrindFrame)) {
					Scene::Hide(g_pGrindFrame, false);
					Scene::Place(g_pGrindFrame, { L::kGrindX, L::kGrindY, g_groundZ }, RotZ(L::kGrindYaw), 1.0f);
				}
				if (Scene::Valid(g_pGrindWheel)) {
					Scene::Hide(g_pGrindWheel, false);
					Scene::Place(g_pGrindWheel, { L::kGrindX, L::kGrindY, g_groundZ + 25.5 }, RotZ(L::kGrindYaw) * RotX(g_sim.GrindWheelAngle()), 1.0f);
				}
				g_grindWheelCenter = { L::kGrindX, L::kGrindY, g_groundZ + 25.5 };
				g_grindWheelTopZ = g_groundZ + 40.0;
			}

			// 5. CAMERA: livre com A/D + Zoom livre no Scroll + Orbital suave na Morsa / Rebolo!
			const bool   keyLeft = Overlay::KeyHeld(kKeyA) || Overlay::KeyHeld(kKeyLeft);
			const bool   keyRight = Overlay::KeyHeld(kKeyD) || Overlay::KeyHeld(kKeyRight);
			const double panSpeed = 205.0;
			if (keyLeft) g_camPanX -= panSpeed * a_dt;
			if (keyRight) g_camPanX += panSpeed * a_dt;

			// Edge-scroll suave enquanto carrega item, carvao ou cadinho na mao ate a borda da tela
			if (g_hold == Hold::Piece || g_hold == Hold::Coal || g_hold == Hold::Crucible || g_handTool == HandTool::Crucible) {
				float sw = 1920.0f, sh = 1080.0f;
				Overlay::ScreenSize(sw, sh);
				if (g_mouseX < sw * 0.12f) g_camPanX -= 175.0 * a_dt;
				else if (g_mouseX > sw * 0.88f) g_camPanX += 175.0 * a_dt;
			}
			g_camPanX = Clamp(g_camPanX, -195.0, 250.0);

			Vec3  camTarget{ g_camPanX, -24.0, -10.0 };
			float camDist = static_cast<float>(Clamp(192.0 + g_camZoomOffset, 120.0, 260.0));
			float camYaw = 0.0f;
			float camTilt = 33.5f;

			if (g_phase == Phase::Result) {
				camTarget = { 0.0, -4.0, 26.0 };
				camDist = static_cast<float>(Clamp(112.0 + g_camZoomOffset, 68.0, 165.0));
				camTilt = 20.0f;
			} else if (g_phase == Phase::Forging && g_sim.CurrentStage() == af::Stage::FinishVise && g_sim.Location() == af::PieceLocation::Vise) {
				if (g_sim.IsGrindWheelStep()) {
					// Camera orbita suavemente para -L::kGrindYaw (mesma direcao de RotZ(kGrindYaw)*+Y): roda perfeitamente VERTICAL, lamina HORIZONTAL + pedal animado embaixo!
					const Vec3 back = RotZ(L::kGrindYaw).Rotate(Vec3{ 0.0, -13.0, 0.0 });
					camTarget = { g_grindWheelCenter.x + back.x, g_grindWheelCenter.y + back.y, g_grindWheelTopZ - 11.0 };
					camYaw = static_cast<float>(-L::kGrindYaw);
					camDist = static_cast<float>(Clamp(112.0 + g_camZoomOffset, 68.0, 165.0));
					camTilt = 56.0f;
				} else if (UsesBenchFinish()) {
					// Close-up zenital no centro limpo da bancada sobre a manta de couro (Armadura e Escudo fora da morsa!)
					const Vec3 vc = VisePieceCenter();
					camTarget = { vc.x, vc.y + 0.5, vc.z + 2.0 };
					camDist = static_cast<float>(Clamp(78.0 + g_camZoomOffset, 50.0, 128.0));
					camTilt = 64.0f;
				} else {
					// Close-up na Morsa alinhada: afasta suavemente em Espadas/Espadoes para mostrar guarda + cabo longo + lamina atravessando os mordentes!
					const Vec3   vc = VisePieceCenter();
					const double extraY = (g_sim.Shape() == af::WeaponShape::Greatsword) ? 3.2 : ((g_sim.Shape() == af::WeaponShape::Sword) ? 1.4 : 0.0);
					const double baseDist = (g_sim.Shape() == af::WeaponShape::Greatsword) ? 94.0 : ((g_sim.Shape() == af::WeaponShape::Sword) ? 84.0 : 76.0);
					camTarget = { vc.x + 2.5, vc.y + 0.5 + extraY, vc.z + 1.5 };
					camDist = static_cast<float>(Clamp(baseDist + g_camZoomOffset, 48.0, 145.0));
					camTilt = 58.0f;
				}
			} else if (g_hold == Hold::Piece || g_hold == Hold::Coal || g_hold == Hold::Crucible || g_handTool == HandTool::Crucible) {
				camDist = static_cast<float>(Clamp(208.0 + g_camZoomOffset, 130.0, 275.0));
				camTilt = 34.5f;
			}
			Scene::SetCamera(camTarget, camDist, g_snapCameraNext);
			Scene::SetCameraOrbit(camYaw, camTilt, g_snapCameraNext);
			g_snapCameraNext = false;

			// 6. Iluminacao VIVA da Forja (sem spotlight artificial no chao perto da Fundicao!)
			const float fHeat = static_cast<float>(g_sim.ForgeTemp());
			const float heatNorm = static_cast<float>(Clamp((g_sim.ForgeTemp() - 0.10) / 0.90, 0.0, 1.0));
			const float lightStrength = 0.08f + 1.32f * std::pow(heatNorm, 1.15f) + g_screenFlash * 0.22f;
			Scene::SetFire({ g_hearthFirePos.x, g_hearthFirePos.y, g_hearthFirePos.z + 16.0 }, lightStrength);
			Scene::SetHaze({ g_hearthFirePos.x, g_hearthFirePos.y, g_hearthFirePos.z + 20.0 }, heatNorm * 0.85f);

			const float sHeatNorm = static_cast<float>(Clamp((g_sim.SmelterTemp() - 0.10) / 0.90, 0.0, 1.0));
			Scene::SetFire2({}, 0.0f);

			// 7. Lingotes / Shape progressivo suave com COR E MATERIAL REAL DA RECEITA!
			const Vec3   targetPos = DesiredPiecePos();
			const double lerpK = (g_hold == Hold::Piece) ? Clamp(a_dt * 18.0, 0.0, 1.0) : Clamp(a_dt * 8.5, 0.0, 1.0);
			g_piecePos = g_piecePos + (targetPos - g_piecePos) * lerpK;
			g_visualShape += (g_sim.ShapeProgress() - g_visualShape) * Clamp(a_dt * 5.0, 0.0, 1.0);

			// Lingotes extras ja depositados nas brasas (enquanto o jogador busca os proximos no bau!)
			for (int k = 0; k < 4; ++k) {
				if (!Scene::Valid(g_pExtraIngots[k])) continue;
				const bool showExtra = !g_sim.IsSmeltMode() &&
					(g_sim.CurrentStage() == af::Stage::HeatForge || g_sim.CurrentStage() == af::Stage::HeatMetal) &&
					g_sim.IngotsLoaded() > k &&
					!(g_sim.AllIngotsLoaded() && g_sim.ShapeStage() > 0) &&
					!(g_hold == Hold::Piece && g_sim.AllIngotsLoaded());
				if (showExtra) {
					const Vec3 off{ (k - 1.5) * 5.2, ((k % 2 == 0) ? -3.6 : 3.8), 2.2 };
					PlaceFitted(g_pExtraIngots[k], g_hearthFirePos + off, RotZ(0.35 + k * 0.4), 22.0, 2, 0, true);
					ApplyMaterialLook(g_pExtraIngots[k], g_sim.MetalTemp(), 0.95f, false);
				} else {
					Scene::Hide(g_pExtraIngots[k], true);
				}
			}

			if (Scene::Valid(g_pWeaponRealNoScb) && !g_weaponMetrics.ready) {
				Scene::MeasureWeaponHandle(g_pWeaponRealNoScb, g_weaponMetrics, DefaultWeaponHandleFrac(g_sim.Shape()));
			}
			if (g_isIronDaggerProto && g_weaponMetrics.ready && !g_weaponViseLayoutApplied) {
				const double viseDispLen = WeaponRealDisplayLength(g_sim.Shape(), af::PieceLocation::Vise, false, false);
				const double desiredGuardAbove = (g_sim.Shape() == af::WeaponShape::Greatsword) ? 2.8 : ((g_sim.Shape() == af::WeaponShape::Sword) ? 3.8 : 5.2);
				const double guardLx = -desiredGuardAbove / 18.0;
				const double handleLenLx = (g_weaponMetrics.handleLenFrac * viseDispLen) / 18.0;
				const double bladeLenLx = ((1.0 - g_weaponMetrics.handleLenFrac) * viseDispLen) / 18.0;
				const double bladeHalfWLy = Clamp((g_weaponMetrics.bladeWidthFrac * viseDispLen * 0.65) / 13.0, 0.16, 0.30);
				g_sim.SetWeaponHandleViseLayout(guardLx, handleLenLx, bladeLenLx, bladeHalfWLy);
				g_weaponViseLayoutApplied = true;
			}
			g_hasHandlePommelWorld = false;

			Scene::Id placedPieceId = -1;
			Quat      placedPieceRot{};
			double    placedPieceScale = 1.0;
			bool      usingRealNoScb = false;
			bool      ironDaggerTangActive = false;
			Vec3      ironTangGuardBase{};
			Vec3      ironTangHandleDir{ -1.0, 0.0, 0.0 };
			double    ironTangLength = 10.0;
			if (Scene::Valid(g_pDaggerTang)) {
				Scene::Hide(g_pDaggerTang, true);
			}
			if (Scene::Valid(g_pWeaponRealHandle)) {
				Scene::Hide(g_pWeaponRealHandle, true);
			}

			if (!Scene::Valid(g_pOutput)) {
				const bool hiddenInChest = (g_sim.Location() == af::PieceLocation::Chest && g_hold != Hold::Piece);
				const bool hiddenInSmelter = (g_sim.Location() == af::PieceLocation::Smelter && g_hold != Hold::Piece);
				const bool hiddenInCrucible = (g_sim.Location() == af::PieceLocation::Crucible && g_hold != Hold::Piece);
				const bool hiddenInMold = (g_sim.Location() == af::PieceLocation::Mold && g_hold != Hold::Piece);
				const bool hidePiece = hiddenInChest || hiddenInSmelter || hiddenInCrucible || hiddenInMold;

				const bool hasSixStages = (af::IsArmorShape(g_sim.Shape()) || g_sim.Shape() == af::WeaponShape::Shield);
				const int  shapeStage = hasSixStages ? g_sim.ShapeStage6() : g_sim.ShapeStage();
				Scene::Id  activePiece = g_pWorkpiece;
				if (shapeStage >= 1 && shapeStage <= 6 && Scene::Valid(g_pWeaponShapes[shapeStage - 1])) {
					activePiece = g_pWeaponShapes[shapeStage - 1];
				} else if (shapeStage >= 1) {
					for (int fbIdx = (std::min)(shapeStage - 1, 5); fbIdx >= 0; --fbIdx) {
						if (Scene::Valid(g_pWeaponShapes[fbIdx])) {
							activePiece = g_pWeaponShapes[fbIdx];
							break;
						}
					}
				}
				// Exibe o MODELO 3D REAL da arma sem bainha:
				// - No Rebolo Giratorio (para adagas/espadas)
				// - Prototipo Adaga de Ferro: ja assim que completa o ultimo golpe na bigorna (9/9), na Tempera e na Morsa (sem cabo + espiga!)
				Vec3 realMin{}, realMax{};
				const bool ironDaggerRealPhase = g_isIronDaggerProto && (
					(g_sim.CurrentStage() == af::Stage::ShapeMetal && g_sim.StrikesDone() >= g_sim.TargetCount()) ||
					g_sim.CurrentStage() == af::Stage::Quench ||
					g_sim.CurrentStage() == af::Stage::FinishVise);
				const bool ironDaggerWithoutHandle = ironDaggerRealPhase && !g_sim.IsGrindWheelStep();
				if ((g_sim.IsGrindWheelStep() || ironDaggerRealPhase) &&
				    Scene::Valid(g_pWeaponRealNoScb) && Scene::Bounds(g_pWeaponRealNoScb, realMin, realMax)) {
					activePiece = g_pWeaponRealNoScb;
					usingRealNoScb = true;
				}
				for (Scene::Id pid : { g_pWorkpiece, g_pWeaponShapes[0], g_pWeaponShapes[1], g_pWeaponShapes[2], g_pWeaponShapes[3], g_pWeaponShapes[4], g_pWeaponShapes[5], g_pWeaponRealNoScb }) {
					if (Scene::Valid(pid) && (hidePiece || pid != activePiece)) {
						Scene::Hide(pid, true);
					}
				}
				if (!hidePiece && Scene::Valid(activePiece)) {
					Quat   pieceRot{};
					double displaySize = 18.0;
					if (g_sim.Location() == af::PieceLocation::Quench && g_hold != Hold::Piece) {
						// Inclina verticalmente dentro do raio do barril (no modelo real da Adaga de Ferro, +X e o cabo e -X a ponta -> RotY negativo mergulha a lamina!)
						pieceRot = usingRealNoScb ? (RotZ(-0.45) * RotY(-kPi * 0.48)) : (RotZ(-0.45) * RotY(kPi * 0.48));
					} else if (g_sim.Location() == af::PieceLocation::Coals && g_hold != Hold::Piece) {
						pieceRot = RotZ(0.45 + (usingRealNoScb ? kPi : 0.0));
					} else if (g_sim.Location() == af::PieceLocation::Vise && g_hold != Hold::Piece) {
						// No Rebolo: horizontal alinhada ao angulo kGrindYaw; na Morsa: alinhada a fenda dos mordentes (cabo em -X, lamina em +X!)
						if (g_sim.IsGrindWheelStep()) {
							const bool pressing = (g_hold == Hold::Vise && Overlay::ButtonHeld(0));
							pieceRot = RotZ(L::kGrindYaw) * RotX(pressing ? 0.14 : 0.05);
						} else {
							pieceRot = RotZ(VisePieceYaw() + (usingRealNoScb ? kPi : 0.0));
						}
					} else if (usingRealNoScb && (g_hold == Hold::Piece || g_sim.Location() == af::PieceLocation::Anvil)) {
						pieceRot = RotZ(kPi);
					}

					if (activePiece == g_pWorkpiece) {
						const float  stretchT = static_cast<float>(Clamp(g_visualShape / 0.22, 0.0, 1.0));
						const float  sx = 1.0f + 0.44f * stretchT;
						const float  sy = 1.0f + 0.08f * stretchT;
						const float  sz = 1.0f - 0.22f * stretchT;
						// Lingote maior nas brasas da forja (3a imagem) para ficar bem proporcional a bacia!
						const double ingotSize = (g_sim.Location() == af::PieceLocation::Coals && g_hold != Hold::Piece) ? 25.5 : 19.5;
						PlaceFitted(activePiece, g_piecePos, pieceRot, ingotSize, 2, 0, true, sx, sy, sz, &placedPieceScale);
					} else if (usingRealNoScb) {
						// Modelo 3D real sem bainha: orientacao 3-eixos automatica (cabo em +X, ponta em -X, espessura em +Z)!
						displaySize = WeaponRealDisplayLength(g_sim.Shape(), g_sim.Location(), g_sim.IsGrindWheelStep(), g_hold == Hold::Piece);
						const Vec3   rsz = realMax - realMin;
						const double maxD = (std::max)({ 0.01, rsz.x, rsz.y, rsz.z });
						const double minD = (std::min)({ rsz.x, rsz.y, rsz.z });
						const double handleLenFrac = g_weaponMetrics.ready ? g_weaponMetrics.handleLenFrac : DefaultWeaponHandleFrac(g_sim.Shape());
						const double guardCutFrac = g_weaponMetrics.ready ? g_weaponMetrics.guardCutFrac : (0.5 - handleLenFrac);
						const double totalThickFrac = g_weaponMetrics.ready ? g_weaponMetrics.totalThickFrac : (minD / maxD);
						const double gripThickFrac = g_weaponMetrics.ready ? g_weaponMetrics.gripThickFrac : (totalThickFrac * 0.85);
						const double gripWidthFrac = g_weaponMetrics.ready ? g_weaponMetrics.gripWidthFrac : 0.085;
						const double halfThick = (totalThickFrac * displaySize) * 0.5;
						const double halfGripThick = (gripThickFrac * displaySize) * 0.5;
						const bool   liftToSupport = (g_hold != Hold::Piece) &&
							(g_sim.Location() == af::PieceLocation::Vise || g_sim.Location() == af::PieceLocation::Anvil);
						const Vec3   handleDir = pieceRot.Rotate(Vec3{ 1.0, 0.0, 0.0 });

						// Na Morsa, ancora a guarda logo acima dos mordentes (lamina de espadas/espadoes atravessa os mordentes de verdade!)
						Vec3 realCenter = g_piecePos + Vec3{ 0.0, 0.0, liftToSupport ? (halfThick + 0.4) : 0.0 };
						if (g_isIronDaggerProto && g_sim.Location() == af::PieceLocation::Vise && g_hold != Hold::Piece && !g_sim.IsGrindWheelStep()) {
							const double desiredGuardAbove = (g_sim.Shape() == af::WeaponShape::Greatsword) ? 2.8 : ((g_sim.Shape() == af::WeaponShape::Sword) ? 3.8 : 5.2);
							const double guardShift = Clamp(guardCutFrac * displaySize - desiredGuardAbove, -4.0, 26.0);
							realCenter -= handleDir * guardShift;
						}
						PlaceWeaponReal(activePiece, realCenter, pieceRot, displaySize, g_weaponMetrics.ready ? &g_weaponMetrics : nullptr, &placedPieceScale);
						if (g_sim.Location() == af::PieceLocation::Vise && g_hold != Hold::Piece && !g_sim.IsGrindWheelStep()) {
							g_visePieceTopZ = realCenter.z + halfThick;
							g_viseHandleTopZ = realCenter.z + halfGripThick;
						}

						auto& rlk = Scene::LookOf(activePiece);
						for (int k = 0; k < 6; ++k) {
							rlk.clips[k][0] = rlk.clips[k][1] = rlk.clips[k][2] = rlk.clips[k][3] = 0.0f;
						}
						rlk.flesh[3] = 0.0f;

						if (ironDaggerWithoutHandle) {
							// Recorta exatamente na base da guarda (medida da geometria real da arma) ocultando o cabo!
							// IMPORTANTE: flesh[3] = 0.0 para NAO ativar CutFace (evita cor chapada quando a camera cruza o plano)!
							const Vec3 guardBase = realCenter + handleDir * (guardCutFrac * displaySize);
							rlk.clips[0][0] = static_cast<float>(handleDir.x);
							rlk.clips[0][1] = static_cast<float>(handleDir.y);
							rlk.clips[0][2] = static_cast<float>(handleDir.z);
							rlk.clips[0][3] = static_cast<float>(handleDir.x * guardBase.x + handleDir.y * guardBase.y + handleDir.z * guardBase.z);
							rlk.flesh[3] = 0.0f;

							const double handleWorldLen = handleLenFrac * displaySize;
							const double gripWidthWorld = gripWidthFrac * displaySize;
							const double gripThickWorld = gripThickFrac * displaySize;

							ironDaggerTangActive = true;
							ironTangGuardBase = guardBase;
							ironTangHandleDir = handleDir;
							ironTangLength = handleWorldLen * 0.90; // 90% do cabo: nunca vaza pela ponta do pomo!

							const auto& vstepNow = g_sim.CurrentViseStep();
							const bool  inViseMount = (g_sim.CurrentStage() == af::Stage::FinishVise && g_sim.Location() == af::PieceLocation::Vise &&
								g_sim.ViseStepsDone() >= 1 && !g_sim.IsGrindWheelStep());
							const bool  hideTangUnderSeatedHandle = (inViseMount && g_sim.ViseStepsDone() >= 3);

							if (Scene::Valid(g_pDaggerTang)) {
								if (!hideTangUnderSeatedHandle) {
									Scene::Hide(g_pDaggerTang, false);
									Scene::Place(g_pDaggerTang, guardBase, pieceRot, static_cast<float>(ironTangLength));
									// Ajusta largura/espessura da espiga ao cabo real da arma para ZERO clipping lateral!
									const float tangStretchY = static_cast<float>(Clamp((gripWidthWorld * 0.54) / (std::max)(0.4, ironTangLength * 0.12), 0.55, 1.15));
									const float tangStretchZ = static_cast<float>(Clamp((gripThickWorld * 0.52) / (std::max)(0.3, ironTangLength * 0.08), 0.55, 1.05));
									Scene::Stretch(g_pDaggerTang, 1.0f, tangStretchY, tangStretchZ);
								} else {
									Scene::Hide(g_pDaggerTang, true);
								}
							}

							// Etapas 1..3 (Posicionar cabo -> Martelar 4x ate a guarda -> Cravar 2 rebites):
							// Renderiza o cabo REAL da arma com textura rica de madeira/couro deslizando suavemente sobre a espiga!
							if (inViseMount && Scene::Valid(g_pWeaponRealHandle)) {
								double targetSeat = 0.0;
								if (g_sim.ViseStepsDone() == 1 && vstepNow.gesture == af::ViseGesture::Tension) {
									targetSeat = g_sim.ViseDragging() ? (0.25 * Clamp(g_sim.ViseRingPhase(), 0.0, 1.0)) : 0.0;
								} else if (g_sim.ViseStepsDone() == 2 && vstepNow.gesture == af::ViseGesture::Rivet) {
									const int reps = (std::max)(1, vstepNow.repsRequired);
									targetSeat = 0.25 + 0.75 * (static_cast<double>(g_sim.ViseSubIndex()) / static_cast<double>(reps));
								} else {
									targetSeat = 1.0;
								}
								g_handleSeatVisual += (static_cast<float>(targetSeat) - g_handleSeatVisual) * static_cast<float>(Clamp(a_dt * 12.0, 0.0, 1.0));
								const double slideMax = (std::min)(ironTangLength * 0.90, 10.5);
								const double slideDist = slideMax * (1.0 - static_cast<double>(g_handleSeatVisual));
								const Vec3   handleCenter = realCenter + handleDir * slideDist;
								const Vec3   handleCutPt = guardBase + handleDir * slideDist;
								g_handlePommelWorld = guardBase + handleDir * (handleWorldLen + slideDist);
								g_hasHandlePommelWorld = true;

								PlaceWeaponReal(g_pWeaponRealHandle, handleCenter, pieceRot, displaySize, g_weaponMetrics.ready ? &g_weaponMetrics : nullptr);
								auto& hlk = Scene::LookOf(g_pWeaponRealHandle);
								for (int k = 0; k < 6; ++k) {
									hlk.clips[k][0] = hlk.clips[k][1] = hlk.clips[k][2] = hlk.clips[k][3] = 0.0f;
								}
								hlk.clips[0][0] = static_cast<float>(-handleDir.x);
								hlk.clips[0][1] = static_cast<float>(-handleDir.y);
								hlk.clips[0][2] = static_cast<float>(-handleDir.z);
								hlk.clips[0][3] = static_cast<float>(-(handleDir.x * handleCutPt.x + handleDir.y * handleCutPt.y + handleDir.z * handleCutPt.z));
								// Preserva 100% da textura e normal map reais do cabo da arma (SEM CutFace chapado e SEM apagar normal map!)
								hlk.skin = nullptr;
								hlk.fleshTex = nullptr;
								hlk.uv[0] = 1.0f; hlk.uv[1] = 1.0f; hlk.uv[2] = 0.0f; hlk.uv[3] = 0.0f;
								hlk.flesh[3] = 0.0f;
								hlk.tint[0] = 1.00f;
								hlk.tint[1] = 1.00f;
								hlk.tint[2] = 1.00f;
								hlk.cookMode = 0;
								hlk.cook[0] = 0.0f;
								hlk.fx[2] = 0.0f;
								hlk.fx2[2] = 0.0f;
								hlk.fx2[3] = 0.0f;
								hlk.emissive[0] = hlk.emissive[1] = hlk.emissive[2] = 0.0f;
								hlk.unshadowed = false;
							} else {
								g_handleSeatVisual = 0.0f;
							}
						}
					} else {
						displaySize = WeaponDisplayLength(g_sim.Shape(), g_visualShape);
						if (g_sim.Location() == af::PieceLocation::Quench && g_hold != Hold::Piece) {
							// Garante que armas enormes nao varem a lateral do barril durante o mergulho!
							displaySize = (std::min)(displaySize, 42.0);
						} else if (g_sim.Location() == af::PieceLocation::Vise && g_hold != Hold::Piece) {
							const double benchSize = (g_sim.Shape() == af::WeaponShape::ArmorHelmet) ? 27.0 : 39.0;
							displaySize = UsesBenchFinish() ? benchSize : Clamp(displaySize, 32.0, 48.0);
						}
						// Deformacao continua suave entre golpes + micro-pulso elastico a cada pancada na bigorna!
						float defSx = 1.0f, defSy = 1.0f, defSz = 1.0f;
						if (g_sim.CurrentStage() == af::Stage::ShapeMetal && g_sim.Location() == af::PieceLocation::Anvil && g_hold != Hold::Piece) {
							const float hitPulse = std::sin(g_strikeDeformAnim * static_cast<float>(kPi)) * g_strikeDeformAnim;
							const float subT = static_cast<float>(g_visualShape);
							defSx = 0.94f + 0.06f * subT + 0.038f * hitPulse;
							defSy = 0.95f + 0.05f * subT + 0.032f * hitPulse;
							defSz = 1.12f - 0.12f * subT - 0.11f * hitPulse;
						}
						// Armaduras (Peitoral/Capacete/Botas/Manoplas) e Escudo preservam orientacao propria (+Y para cima, sem girar de lado!)
						const bool alignLong = !(af::IsArmorShape(g_sim.Shape()) || g_sim.Shape() == af::WeaponShape::Shield);
						PlaceFitted(activePiece, g_piecePos, pieceRot, displaySize, 2, 0, alignLong, defSx, defSy, defSz, &placedPieceScale);
						if (g_sim.Location() == af::PieceLocation::Vise && g_hold != Hold::Piece) {
							Vec3 pmin{}, pmax{};
							if (Scene::Bounds(activePiece, pmin, pmax)) {
								g_visePieceTopZ = g_piecePos.z + (pmax.z - pmin.z) * placedPieceScale;
							}
						}
					}
					placedPieceId = activePiece;
					placedPieceRot = pieceRot;

					if (usingRealNoScb) {
						auto& rlk = Scene::LookOf(activePiece);
						rlk.unshadowed = false;
						// ZERO brilho plastico/molhado (fx2.w = 0): preserva 100% da textura e acabamento metalico/madeira reais do Skyrim!
						rlk.fx2[3] = 0.0f;
						if (ironDaggerRealPhase && !g_sim.IsGrindWheelStep()) {
							// Prototipo Adaga de Ferro: quente em 9/9 na bigorna -> esfria na agua ficando suja/fosca (carepa) -> polimento limpa!
							const float polish = static_cast<float>(g_sim.ArmorPolishProgress());
							const float coolT = (g_sim.CurrentStage() == af::Stage::ShapeMetal || g_sim.CurrentStage() == af::Stage::Quench)
								? static_cast<float>(Clamp(1.0 - g_sim.MetalTemp() / 0.65, 0.0, 1.0))
								: 1.0f;
							const float dirty = (1.0f - polish) * coolT;
							const float shade = 0.84f + 0.18f * polish - 0.06f * dirty;
							rlk.tint[0] = shade;
							rlk.tint[1] = shade;
							rlk.tint[2] = shade + 0.02f * polish;
							rlk.cookMode = (dirty > 0.01f) ? 1 : 0;
							rlk.sear = true;
							rlk.cook[0] = 0.86f * dirty;
							rlk.fx[2] = 0.65f * dirty;
							rlk.fx2[2] = 0.72f * dirty;
							MetalEmissive(g_sim.MetalTemp(), rlk.emissive, 0.95f);

							if (ironDaggerTangActive && Scene::Valid(g_pDaggerTang)) {
								// Espiga acompanhando fielmente a cor do material real da arma (Ferro, Aco, Prata, Elfico, Dwemer, Orquico, Nordico, Stalhrim, Ambar, Ebano, Vidro, Daedrico, Dragao)
								auto& tlk = Scene::LookOf(g_pDaggerTang);
								const float tScale = 0.56f + 0.18f * polish - 0.06f * dirty;
								tlk.tint[0] = g_matVis.tint[0] * tScale;
								tlk.tint[1] = g_matVis.tint[1] * tScale;
								tlk.tint[2] = g_matVis.tint[2] * tScale;
								tlk.lift[0] = g_matVis.lift[0] * tScale;
								tlk.lift[1] = g_matVis.lift[1] * tScale;
								tlk.lift[2] = g_matVis.lift[2] * tScale;
								tlk.lift[3] = g_matVis.lift[3] * (0.55f + 0.35f * polish);
								tlk.cookMode = (dirty > 0.01f) ? 1 : 0;
								tlk.sear = true;
								tlk.cook[0] = 0.82f * dirty;
								tlk.fx[2] = 0.62f * dirty;
								tlk.fx2[2] = 0.70f * dirty;
								tlk.fx2[3] = 0.0f;
								tlk.unshadowed = false;
								MetalEmissive(g_sim.MetalTemp(), tlk.emissive, 0.95f);
								tlk.emissive[0] += g_matVis.residualEmissive[0];
								tlk.emissive[1] += g_matVis.residualEmissive[1];
								tlk.emissive[2] += g_matVis.residualEmissive[2];
							}
						} else {
							// Etapa final no Rebolo Giratorio (cabo completo, acabamento natural sem brilho plastico!)
							const float polishT = ironDaggerRealPhase ? 1.0f : static_cast<float>(g_sim.ViseStepProgress());
							const float shade = 0.72f + 0.28f * polishT;
							rlk.tint[0] = shade;
							rlk.tint[1] = shade;
							rlk.tint[2] = shade;
							rlk.cookMode = 0;
							rlk.cook[0] = 0.0f;
							rlk.fx[2] = 0.0f;
							rlk.fx2[2] = 0.0f;
							rlk.emissive[0] = 0.0f;
							rlk.emissive[1] = 0.0f;
							rlk.emissive[2] = 0.0f;
						}
					} else {
						ApplyMaterialLook(activePiece, g_sim.MetalTemp(), 0.95f, g_hover == HoverTarget::Piece);
						// Polimento progressivo real na Armadura / Armas (fx2.w = 0..1 remove carepa/ferrugem -> aco brilhante!)
						auto& plk = Scene::LookOf(activePiece);
						plk.fx2[3] = static_cast<float>(g_sim.ArmorPolishProgress());
						// Acabamento visual progressivo na afiacao manual (machados/kits) ou rebolo fallback
						if (g_sim.CurrentStage() == af::Stage::FinishVise &&
						    (g_sim.CurrentViseStep().gesture == af::ViseGesture::Sharpen || g_sim.CurrentViseStep().gesture == af::ViseGesture::GrindWheel)) {
							const float polishT = static_cast<float>(g_sim.ViseStepProgress());
							const float mult = 0.72f + 0.40f * polishT;
							plk.tint[0] *= mult;
							plk.tint[1] *= mult;
							plk.tint[2] *= mult;
						}
					}
				}
			}

			// === Detalhes 3D REAIS no Close-up da Morsa (adeus rolo gordo e linhas 2D!) ===
			if (Scene::Valid(g_pLeatherWrap)) {
				Scene::Hide(g_pLeatherWrap, true); // Substituido pelos 6 aneis continuos 3D (ForgeLeatherRing)!
			}
			const bool inViseClose = (g_phase == Phase::Forging && g_sim.CurrentStage() == af::Stage::FinishVise && g_sim.Location() == af::PieceLocation::Vise);
			const auto curViseStep = g_sim.CurrentViseStep();

			// 1) Voltas continuas de couro 3D abracando o EIXO REAL do cabo/espiga (ocultadas no Rebolo quando o cabo ja esta pronto!)
			int ringsShown = 0;
			int ringsTotal = (g_sim.Shape() == af::WeaponShape::Dagger) ? 5 : 6;
			if (inViseClose && (!usingRealNoScb || ironDaggerTangActive) && !g_sim.IsSmeltMode() && g_sim.Shape() != af::WeaponShape::Crossbow) {
				if (curViseStep.gesture == af::ViseGesture::Wrap) {
					ringsShown = (std::min)(ringsTotal, g_sim.ViseSubIndex());
				} else if (g_sim.HasCompletedViseGesture(af::ViseGesture::Wrap)) {
					ringsShown = ringsTotal;
				}
			}
			// Coordenadas locais do cabo em make_forge_meshes.py (todas as armas tem eixo do cabo em y_local = 0.0!)
			double gripX0 = -9.6, gripX1 = -5.2, gripZ = 0.24, gripRadius = 0.48;
			switch (g_sim.Shape()) {
			case af::WeaponShape::Dagger:
				gripX0 = -5.8; gripX1 = -2.6; gripZ = 0.24; gripRadius = 0.45;
				break;
			case af::WeaponShape::Sword:
				gripX0 = -9.6; gripX1 = -5.2; gripZ = 0.24; gripRadius = 0.48;
				break;
			case af::WeaponShape::Greatsword:
				gripX0 = -11.6; gripX1 = -6.2; gripZ = 0.26; gripRadius = 0.54;
				break;
			case af::WeaponShape::WarAxe:
				gripX0 = -7.4; gripX1 = -2.2; gripZ = 0.85; gripRadius = 0.68;
				break;
			case af::WeaponShape::Battleaxe:
				gripX0 = -9.4; gripX1 = -3.4; gripZ = 0.92; gripRadius = 0.72;
				break;
			case af::WeaponShape::Mace:
				gripX0 = -7.4; gripX1 = -2.2; gripZ = 1.10; gripRadius = 0.66;
				break;
			case af::WeaponShape::Warhammer:
				gripX0 = -9.4; gripX1 = -3.4; gripZ = 1.05; gripRadius = 0.72;
				break;
			default:
				gripX0 = -9.0; gripX1 = -4.8; gripZ = 0.30; gripRadius = 0.48;
				break;
			}
			Vec3 pieceBmin{}, pieceBmax{};
			const bool hasPieceBounds = (ringsShown > 0 && Scene::Valid(placedPieceId) && Scene::Bounds(placedPieceId, pieceBmin, pieceBmax));
			const Vec3 piecePivot = hasPieceBounds
				? Vec3{ (pieceBmin.x + pieceBmax.x) * 0.5, (pieceBmin.y + pieceBmax.y) * 0.5, pieceBmin.z }
				: Vec3{};
			const double ringScale = ironDaggerTangActive
				? 1.04
				: (hasPieceBounds
					? Clamp(gripRadius * placedPieceScale * 1.32, 0.95, 2.55)
					: ((g_sim.Shape() == af::WeaponShape::Dagger) ? 1.15 : 1.38));

			for (int i = 0; i < 6; ++i) {
				if (!Scene::Valid(g_pLeatherRings[i])) continue;
				if (i < ringsShown && (ironDaggerTangActive || hasPieceBounds)) {
					const double tRing = (ringsTotal > 1) ? (static_cast<double>(i) / static_cast<double>(ringsTotal - 1)) : 0.5;
					Vec3         rPos{};
					if (ironDaggerTangActive) {
						// Enrola as 5 voltas de couro rentes e continuas ao longo da espiga real da Adaga de Ferro!
						rPos = ironTangGuardBase + ironTangHandleDir * (ironTangLength * (0.09 + 0.80 * tRing));
					} else {
						const Vec3 localOnShaft{ gripX0 + (gripX1 - gripX0) * tRing, 0.0, gripZ };
						rPos = g_piecePos + placedPieceRot.Rotate((localOnShaft - piecePivot) * placedPieceScale);
					}
					const Quat rRot = placedPieceRot * RotZ(ironDaggerTangActive ? 0.0 : (0.06 * ((i % 2 == 0) ? 1.0 : -1.0)));
					Scene::Hide(g_pLeatherRings[i], false);
					Scene::Place(g_pLeatherRings[i], rPos, rRot, static_cast<float>(ringScale));
					Scene::Stretch(g_pLeatherRings[i], ironDaggerTangActive ? 1.52f : 1.0f, ironDaggerTangActive ? 0.72f : 1.0f, ironDaggerTangActive ? 0.72f : 1.0f);
				} else {
					Scene::Hide(g_pLeatherRings[i], true);
				}
			}

			// 2) Rebites / pinos metalicos 3D nos furos (saltados quando pendentes, afundados e PERMANENTES quando cravados!)
			for (int i = 0; i < 12; ++i) {
				if (Scene::Valid(g_pRivetPins[i])) Scene::Hide(g_pRivetPins[i], true);
			}
			auto placeRivetPin = [](int slot, double rx, double ry, bool driven, bool active) {
				if (slot < 0 || slot >= 12 || !Scene::Valid(g_pRivetPins[slot])) return;
				// ForgeRivetPin tem haste 0..1.55 + cabeca esferica 1.23..2.07 (equador em 1.65)
				const bool smallPin = g_isIronDaggerProto;
				const bool armorPin = (g_sim.Mode() == af::CraftMode::SmeltArmor);
				float      pinScale = armorPin ? 1.05f : 1.25f;
				if (smallPin) {
					const double viseLen = WeaponRealDisplayLength(g_sim.Shape(), af::PieceLocation::Vise, false, false);
					const double gripW = (g_weaponMetrics.ready ? g_weaponMetrics.gripWidthFrac : 0.085) * viseLen;
					pinScale = static_cast<float>(Clamp(gripW * 0.21, 0.50, 0.72));
				}
				const double surfOffset = smallPin
					? (driven ? (-1.48 * pinScale) : (-0.45 * pinScale))
					: (driven ? (-1.72 * pinScale) : (-0.70 * pinScale));
				const Vec3 surfPos = ViseLocalToWorld(rx, ry);
				Vec3       pinPos = surfPos + Vec3{ 0.0, 0.0, surfOffset };
				Quat       pinRot{};
				if (armorPin && g_sim.Shape() == af::WeaponShape::ArmorHelmet) {
					// Capacete 3D curvo: calcula normal real da cupula e alinha o pino perpendicularmente a casca!
					const double eps = 0.035;
					const Vec3   px1 = ViseLocalToWorld(rx + eps, ry);
					const Vec3   px0 = ViseLocalToWorld(rx - eps, ry);
					const Vec3   py1 = ViseLocalToWorld(rx, ry + eps);
					const Vec3   py0 = ViseLocalToWorld(rx, ry - eps);
					const Vec3   tx{ px1.x - px0.x, px1.y - px0.y, px1.z - px0.z };
					const Vec3   ty{ py1.x - py0.x, py1.y - py0.y, py1.z - py0.z };
					Vec3         nrm{
                        tx.y * ty.z - tx.z * ty.y,
                        tx.z * ty.x - tx.x * ty.z,
                        tx.x * ty.y - tx.y * ty.x
                    };
					if (nrm.z < 0.0) {
						nrm.x = -nrm.x; nrm.y = -nrm.y; nrm.z = -nrm.z;
					}
					const double nLen = std::sqrt(nrm.x * nrm.x + nrm.y * nrm.y + nrm.z * nrm.z);
					if (nLen > 1e-4) {
						nrm.x /= nLen; nrm.y /= nLen; nrm.z /= nLen;
						const double horiz = std::hypot(nrm.x, nrm.y);
						const double tilt = Clamp(std::atan2(horiz, (std::max)(0.15, nrm.z)), 0.0, 1.05);
						const double yaw = (horiz > 1e-4) ? std::atan2(nrm.y, nrm.x) : 0.0;
						pinRot = RotZ(yaw) * RotY(tilt);
						pinPos = surfPos + nrm * surfOffset;
					}
				}
				Scene::Hide(g_pRivetPins[slot], false);
				Scene::Place(g_pRivetPins[slot], pinPos, pinRot, pinScale);
				ApplyMaterialLook(g_pRivetPins[slot], 0.15, 0.0f, !driven && active);
				Scene::LookOf(g_pRivetPins[slot]).fx2[3] = (armorPin || g_isIronDaggerProto) ? 0.65f : 0.0f;
			};
			if (inViseClose) {
				if (g_sim.Mode() == af::CraftMode::SmeltArmor) {
					// Passos 1 e 2 sao rebitagem esquerda e direita (Peitoral: 6+6=12, Capacete/Botas: 4+4=8, Manoplas: 3+3=6)
					const int doneSteps = g_sim.ViseStepsDone();
					const int leftCount = (std::min)(6, g_sim.ViseStep(1).repsRequired);
					if (doneSteps >= 1) {
						for (int i = 0; i < leftCount; ++i) {
							double rx = 0.0, ry = 0.0;
							g_sim.ViseStepRivetPinPos(1, i, rx, ry);
							const bool driven = (doneSteps > 1) || (doneSteps == 1 && i < g_sim.ViseSubIndex());
							const bool active = (doneSteps == 1 && i == g_sim.ViseSubIndex());
							placeRivetPin(i, rx, ry, driven, active);
						}
					}
					if (doneSteps >= 2) {
						const int rightCount = (std::min)(12 - leftCount, g_sim.ViseStep(2).repsRequired);
						for (int i = 0; i < rightCount; ++i) {
							double rx = 0.0, ry = 0.0;
							g_sim.ViseStepRivetPinPos(2, i, rx, ry);
							const bool driven = (doneSteps > 2) || (doneSteps == 2 && i < g_sim.ViseSubIndex());
							const bool active = (doneSteps == 2 && i == g_sim.ViseSubIndex());
							placeRivetPin(leftCount + i, rx, ry, driven, active);
						}
					}
				} else if (curViseStep.gesture == af::ViseGesture::Rivet && curViseStep.kind == af::ViseActionKind::Rivet) {
					for (int i = 0; i < curViseStep.repsRequired && i < 12; ++i) {
						double rx = 0.0, ry = 0.0;
						g_sim.ViseRivetPinPos(i, rx, ry);
						const bool driven = (i < g_sim.ViseSubIndex());
						placeRivetPin(i, rx, ry, driven, i == g_sim.ViseSubIndex());
					}
				}
			}

			// 3) Tiras de couro ancoradas na chapa + Fivelas metalicas 3D com rebites e saida pelo passador!
			for (int i = 0; i < 6; ++i) {
				if (Scene::Valid(g_pStrapSegs[i])) Scene::Hide(g_pStrapSegs[i], true);
				if (Scene::Valid(g_pStrapAnchors[i])) Scene::Hide(g_pStrapAnchors[i], true);
				if (Scene::Valid(g_pBuckles[i])) Scene::Hide(g_pBuckles[i], true);
			}
			const bool   compactArmorStrap = (g_sim.Mode() == af::CraftMode::SmeltArmor && g_sim.Shape() != af::WeaponShape::ArmorPlate);
			const float  strapWidthScale = compactArmorStrap ? 0.86f : 1.00f;
			const float  anchorScale = compactArmorStrap ? 0.82f : 0.98f;
			const float  buckleScale = compactArmorStrap ? 0.84f : 1.04f;
			const double strapExitSpan = compactArmorStrap ? 0.11 : 0.15;
			// Calcula elevacao automatica minima para a tira nunca mergulhar dentro da crista convexa (Capacete, Botas, Manoplas)
			auto strapBridgeLift = [](double x0, double y0, double x1, double y1) -> double {
				const double z0 = ViseSurfaceZ(x0, y0);
				const double z1 = ViseSurfaceZ(x1, y1);
				double maxNeed = 0.0;
				for (int k = 1; k <= 4; ++k) {
					const double t = static_cast<double>(k) / 5.0;
					const double mx = x0 + (x1 - x0) * t;
					const double my = y0 + (y1 - y0) * t;
					const double chordZ = z0 + (z1 - z0) * t;
					const double need = ViseSurfaceZ(mx, my) - chordZ;
					if (need > maxNeed) maxNeed = need;
				}
				return (maxNeed > 0.05) ? (maxNeed + 0.12) : 0.0;
			};
			auto placeStrap3D = [&](Scene::Id id, const Vec3& a, const Vec3& b, float warnRed = 0.0f) {
				if (!Scene::Valid(id)) return;
				const double dx = b.x - a.x;
				const double dy = b.y - a.y;
				const double dz = b.z - a.z;
				const double horiz = (std::max)(0.01, std::hypot(dx, dy));
				const double len3d = (std::max)(1.6, std::sqrt(dx * dx + dy * dy + dz * dz));
				const double yaw = std::atan2(dy, dx);
				const double pitch = -std::atan2(dz, horiz);
				Scene::Hide(id, false);
				Scene::Place(id, a + Vec3{ 0.0, 0.0, 0.22 }, RotZ(yaw) * RotY(pitch), 1.0f);
				Scene::Stretch(id, static_cast<float>(len3d), strapWidthScale, strapWidthScale);
				auto& lk = Scene::LookOf(id);
				lk.tint[0] = 1.0f + 0.35f * warnRed;
				lk.tint[1] = 1.0f - 0.42f * warnRed;
				lk.tint[2] = 1.0f - 0.48f * warnRed;
				lk.emissive[0] = 0.42f * warnRed;
				lk.emissive[1] = 0.06f * warnRed;
				lk.emissive[2] = 0.04f * warnRed;
			};
			auto placeAnchor3D = [&](Scene::Id id, const Vec3& pos, double yaw, double pitch) {
				if (!Scene::Valid(id)) return;
				Scene::Hide(id, false);
				Scene::Place(id, pos + Vec3{ 0.0, 0.0, 0.14 }, RotZ(yaw) * RotY(pitch), anchorScale);
				auto& lk = Scene::LookOf(id);
				lk.tint[0] = 0.96f; lk.tint[1] = 0.94f; lk.tint[2] = 0.92f;
				lk.emissive[0] = lk.emissive[1] = lk.emissive[2] = 0.0f;
			};
			auto placeBuckle3D = [&](Scene::Id id, const Vec3& pos, double yaw, double pitch, bool greenGlow, float warnRed) {
				if (!Scene::Valid(id)) return;
				Scene::Hide(id, false);
				Scene::Place(id, pos + Vec3{ 0.0, 0.0, 0.18 }, RotZ(yaw) * RotY(pitch), buckleScale);
				auto& lk = Scene::LookOf(id);
				lk.fx2[3] = (g_sim.Mode() == af::CraftMode::SmeltArmor) ? 0.55f : 0.0f;
				if (warnRed > 0.05f) {
					lk.tint[0] = 1.25f; lk.tint[1] = 0.55f; lk.tint[2] = 0.48f;
					lk.emissive[0] = 0.55f * warnRed; lk.emissive[1] = 0.08f * warnRed; lk.emissive[2] = 0.05f * warnRed;
				} else if (greenGlow) {
					lk.tint[0] = 0.85f; lk.tint[1] = 1.25f; lk.tint[2] = 0.90f;
					lk.emissive[0] = 0.14f; lk.emissive[1] = 0.42f; lk.emissive[2] = 0.18f;
				} else {
					lk.tint[0] = 0.92f; lk.tint[1] = 0.90f; lk.tint[2] = 0.86f;
					lk.emissive[0] = 0.0f; lk.emissive[1] = 0.0f; lk.emissive[2] = 0.0f;
				}
			};
			if (inViseClose) {
				// Mantem TODAS as fitas/fivelas ja presas visiveis em 3D ate concluir (slots 1..5; slot 0 = fita ativa)
				if (g_sim.Mode() == af::CraftMode::SmeltArmor && g_sim.ViseStepsDone() > 3) {
					for (int sIdx = 3; sIdx < g_sim.ViseStepsDone() && (1 + (sIdx - 3)) < 6; ++sIdx) {
						const int    slot = 1 + (sIdx - 3);
						const auto&  stB = g_sim.ViseStep(sIdx);
						const double bxDir = stB.spanX - stB.offsetX;
						const double byDir = stB.spanY - stB.offsetY;
						const double bLen = (std::max)(0.05, std::hypot(bxDir, byDir));
						const double exitLx = stB.spanX + (bxDir / bLen) * strapExitSpan;
						const double exitLy = stB.spanY + (byDir / bLen) * strapExitSpan;
						const double lift = strapBridgeLift(stB.offsetX, stB.offsetY, stB.spanX, stB.spanY);
						const Vec3   ls0 = ViseLocalToWorld(stB.offsetX, stB.offsetY) + Vec3{ 0.0, 0.0, lift };
						const Vec3   ls1 = ViseLocalToWorld(stB.spanX, stB.spanY) + Vec3{ 0.0, 0.0, lift };
						const Vec3   lsExit = ViseLocalToWorld(exitLx, exitLy) + Vec3{ 0.0, 0.0, lift };
						const double lYaw = std::atan2(ls1.y - ls0.y, ls1.x - ls0.x);
						const double lPitch = -std::atan2(ls1.z - ls0.z, (std::max)(0.01, std::hypot(ls1.x - ls0.x, ls1.y - ls0.y)));
						const double lBkPitch = -std::atan2(lsExit.z - ls1.z, (std::max)(0.01, std::hypot(lsExit.x - ls1.x, lsExit.y - ls1.y)));
						placeAnchor3D(g_pStrapAnchors[slot], ls0, lYaw, lPitch);
						placeStrap3D(g_pStrapSegs[slot], ls0, lsExit, 0.0f);
						placeBuckle3D(g_pBuckles[slot], ls1, lYaw, lBkPitch, false, 0.0f);
					}
				}
				if (curViseStep.gesture == af::ViseGesture::Tension &&
				    !(g_isIronDaggerProto && curViseStep.kind == af::ViseActionKind::Clamp)) {
					const double lxDir = curViseStep.spanX - curViseStep.offsetX;
					const double lyDir = curViseStep.spanY - curViseStep.offsetY;
					const double lLen = (std::max)(0.05, std::hypot(lxDir, lyDir));
					const double exitLx = curViseStep.spanX + (lxDir / lLen) * strapExitSpan;
					const double exitLy = curViseStep.spanY + (lyDir / lLen) * strapExitSpan;
					const double lift = (g_sim.Mode() == af::CraftMode::SmeltArmor)
						? strapBridgeLift(curViseStep.offsetX, curViseStep.offsetY, curViseStep.spanX, curViseStep.spanY)
						: 0.0;
					const Vec3   pStart = ViseLocalToWorld(curViseStep.offsetX, curViseStep.offsetY) + Vec3{ 0.0, 0.0, lift };
					const Vec3   pTarget = ViseLocalToWorld(curViseStep.spanX, curViseStep.spanY) + Vec3{ 0.0, 0.0, lift };
					const Vec3   pExit = ViseLocalToWorld(exitLx, exitLy) + Vec3{ 0.0, 0.0, lift };
					const double dirAng = std::atan2(pTarget.y - pStart.y, pTarget.x - pStart.x);
					const double slopePitch = -std::atan2(pTarget.z - pStart.z, (std::max)(0.01, std::hypot(pTarget.x - pStart.x, pTarget.y - pStart.y)));
					const double bkPitch = -std::atan2(pExit.z - pTarget.z, (std::max)(0.01, std::hypot(pExit.x - pTarget.x, pExit.y - pTarget.y)));
					const double u = g_sim.ViseDragging() ? g_sim.ViseRingPhase() : 0.36;
					const float  warnRed = (g_sim.ViseDragging() && u > 1.15)
						? static_cast<float>(Clamp((u - 1.15) / 0.17, 0.0, 1.0))
						: 0.0f;
					const bool   inSweet = (g_sim.ViseDragging() && u >= 0.78 && u <= 1.18);
					// Quando u chega na fivela (>= 0.85), a ponta da tira atravessa a fivela e sai pelo passador (pExit)!
					Vec3 pEnd{};
					if (u <= 0.85) {
						const double frac = u / 0.85;
						pEnd = pStart + (pTarget - pStart) * frac;
					} else {
						const double tailFrac = Clamp((u - 0.85) / 0.32, 0.0, 1.25);
						pEnd = pTarget + (pExit - pTarget) * tailFrac;
					}
					if (warnRed > 0.01f) {
						// Vibracao tatil de tensao maxima antes de estourar o couro!
						const double vib = std::sin(g_time * 72.0) * 0.55 * warnRed;
						pEnd.x += -std::sin(dirAng) * vib;
						pEnd.y += std::cos(dirAng) * vib;
					}
					placeAnchor3D(g_pStrapAnchors[0], pStart, dirAng, slopePitch);
					placeStrap3D(g_pStrapSegs[0], pStart, pEnd, warnRed);
					placeBuckle3D(g_pBuckles[0], pTarget, dirAng, bkPitch, inSweet, warnRed);
				}
			}

			// 3b) Bloco/pano de polimento 3D na etapa de Polimento da Armadura (acompanha suavemente o cursor sobre a chapa!)
			if (Scene::Valid(g_pPolishPad)) {
				if (inViseClose && curViseStep.gesture == af::ViseGesture::Polish) {
					double lx = 0.0, ly = 0.0;
					ScreenToViseLocal(g_mouseX, g_mouseY, lx, ly);
					lx = Clamp(lx, -0.92, 0.92);
					ly = Clamp(ly, -0.95, 0.95);
					const bool pressing = (g_hold == Hold::Vise && Overlay::ButtonHeld(0));
					const Vec3 surf = ViseLocalToWorld(lx, ly);
					const Vec3 padPos = surf + Vec3{ 0.0, 0.0, pressing ? 0.12 : 4.2 };
					const double tiltX = Clamp(-ly * 0.22, -0.24, 0.24);
					const double tiltY = Clamp(lx * 0.24, -0.26, 0.26);
					const double yaw = pressing ? (-0.28 + 0.14 * std::sin(g_time * 6.0)) : -0.35;
					Scene::Hide(g_pPolishPad, false);
					Scene::Place(g_pPolishPad, padPos, RotZ(yaw) * RotX(tiltX) * RotY(tiltY), UsesBenchFinish() ? 1.45f : 1.15f);
					auto& pplk = Scene::LookOf(g_pPolishPad);
					pplk.tint[0] = 1.06f; pplk.tint[1] = 1.02f; pplk.tint[2] = 0.95f;
					pplk.emissive[0] = pplk.emissive[1] = pplk.emissive[2] = 0.0f;
				} else {
					Scene::Hide(g_pPolishPad, true);
				}
			}

			if (Scene::Valid(g_pOutput)) {
				if (!g_draggingOutput) {
					g_outputSpin += a_dt * 0.85f;
				}
				const double outSize = (g_sim.Mode() == af::CraftMode::SmeltArmor) ? 56.0 : 72.0;
				const double outZ = (g_sim.Mode() == af::CraftMode::SmeltArmor) ? 35.5 : 34.0;
				PlaceFitted(g_pOutput, { 0.0, -4.0, outZ + std::sin(g_time * 2.2) * 1.4 },
					RotZ(g_outputSpin) * RotX(g_outputPitch), outSize, 0, 2, false);
			}

			// 8. Tenaz/Pinca (troca manual com animacao suave em arco entre a bancada e a mao!)
			const bool carryWithTongs = (g_hold == Hold::Piece && g_handTool == HandTool::Tongs);
			if (carryWithTongs || (g_sim.Location() == af::PieceLocation::Quench && g_sim.CurrentStage() == af::Stage::Quench)) {
				const double grabZ = (g_sim.Shape() == af::WeaponShape::Dagger) ? 10.5 : 13.0;
				const Vec3 tOff = (g_hold == Hold::Piece)
					? Vec3{ -2.2, -11.4, 0.5 }
					: Vec3{ -5.0, -10.4, grabZ + 2.5 };
				const Quat tRot = (g_hold == Hold::Piece)
					? (RotX(0.08) * RotZ(-kPi * 0.5) * RotX(kPi * 0.5))
					: (RotZ(-0.45 + kPi) * RotX(0.22) * RotZ(kPi * 0.5));
				PlaceFittedSmooth(g_pTongs, g_tongsPose, g_piecePos + tOff, tRot, 26.0, 2, 2, true, a_dt, 24.0, 4.0);
				SetPropHighlight(g_pTongs, 0.0f);
			} else if (g_handTool == HandTool::Tongs && g_phase == Phase::Forging) {
				double wx = L::kTongsRestX, wy = L::kTongsRestY;
				Scene::Unproject(g_mouseX, g_mouseY, 26.0, wx, wy);
				wx = Clamp(wx, -240.0, 230.0);
				wy = Clamp(wy, -78.0, 82.0);
				PlaceFittedSmooth(g_pTongs, g_tongsPose, { wx, wy - 14.0, 26.0 }, RotX(0.18) * RotZ(-kPi * 0.5) * RotX(kPi * 0.5), 26.0, 2, 2, true, a_dt, 16.0, 6.5);
				SetPropHighlight(g_pTongs, 0.0f);
			} else {
				// Cabos apontando para frente (-Y) e mandibulas para tras (+Y), ja alinhados com a mao (ZERO flip de 180 graus!)
				PlaceFittedSmooth(g_pTongs, g_tongsPose, { L::kTongsRestX, L::kTongsRestY, 0.28 }, RotZ(-kPi * 0.5 + 0.08), 24.0, 2, 0, true, a_dt, 13.0, 7.5);
				SetPropHighlight(g_pTongs, 0.0f);
			}

			// 9. Martelo: orientacao real + impacto pesado + animacao suave ao pegar/pousar na mesa!
			if (g_viseTapHammerAnim > 0.0f) {
				g_viseTapHammerAnim = (std::max)(0.0f, g_viseTapHammerAnim - a_dt * 4.4f);
			}
			const bool inViseHammerStep = (g_phase == Phase::Forging && inViseClose && curViseStep.gesture == af::ViseGesture::Rivet);
			if ((inViseHammerStep || (g_phase == Phase::Forging && inViseClose && g_viseTapHammerAnim > 0.001f)) && Scene::Valid(g_pHammer)) {
				// Na Morsa (Martelar cabo ou Cravar rebites): martelo PERMANECE pronto na mao perto do alvo entre batidas!
				// - Axial (Etapa 2): martelo DEITADO NA HORIZONTAL batendo de topo no pomo empurrando o cabo na espiga (-Y)!
				// - Vertical (Etapa 3 / rebites): martelo pronto acima do rebite ativo batendo de cima para baixo (-Z)!
				Vec3 hmin{}, hmax{};
				if (Scene::Bounds(g_pHammer, hmin, hmax)) {
					const Vec3   hsz = hmax - hmin;
					const double maxDim = (std::max)({ 0.01, hsz.x, hsz.y, hsz.z });
					const double hScale = 23.0 / maxDim;
					const bool   tapping = (g_viseTapHammerAnim > 0.001f);
					const bool   axial = tapping ? g_viseTapHammerAxial : (g_isIronDaggerProto && curViseStep.kind == af::ViseActionKind::Clamp);
					const Vec3   guideAnchor = (axial && g_hasHandlePommelWorld)
						? (g_handlePommelWorld + Vec3{ 0.0, 0.6, 0.0 })
						: (ViseLocalToWorld(g_sim.ViseGuideX(), g_sim.ViseGuideY()) + (axial ? Vec3{ 0.0, 1.4, -0.4 } : Vec3{ 0.0, 0.0, 0.8 }));
					const Vec3   hitBase = tapping ? g_viseTapHammerPos : guideAnchor;
					double       hitT = 1.0; // 1.0 = postura pronta; 0.0 = impacto
					if (tapping) {
						const double p = 1.0 - static_cast<double>(g_viseTapHammerAnim);
						hitT = (p < 0.35) ? (1.0 - p / 0.35) : ((p - 0.35) / 0.65);
					}
					Quat hRot{};
					Vec3 targetHead{};
					if (axial) {
						// Martelo a DIREITA do pomo (cabo em +X / -Y na mao direita do ferreiro), descendo firme contra o topo do pomo (-Y)!
						const double swingAngle = -0.14 - hitT * 0.34;
						const double pullBackY = 0.25 + hitT * 6.4;
						const double pullRightX = 0.15 + hitT * 1.5;
						targetHead = hitBase + Vec3{ pullRightX, pullBackY, 0.2 };
						hRot = RotZ(swingAngle) * RotX(-kPi * 0.5) * RotY(-kPi * 0.5);
					} else {
						const double swingAngle = 0.08 + hitT * 0.54;
						const double liftZ = 0.4 + hitT * 7.4;
						targetHead = hitBase + Vec3{ 0.0, 0.0, liftZ };
						hRot = RotZ(-0.28) * RotY(-kPi * 0.5 + swingAngle);
					}
					const Vec3 faceLocal{ hmin.x, (hmin.y + hmax.y) * 0.5, 0.0 };
					const Vec3 hPos = targetHead - hRot.Rotate(faceLocal * hScale);
					if (tapping) {
						g_hammerPose.init = true;
						g_hammerPose.pos = hPos;
						g_hammerPose.rot = hRot;
						g_hammerPose.scale = hScale;
					} else {
						StepSmoothPose(g_hammerPose, hPos, hRot, hScale, a_dt, 14.0, 3.5);
					}
					Scene::Hide(g_pHammer, false);
					Scene::Place(g_pHammer, g_hammerPose.pos, g_hammerPose.rot, static_cast<float>(g_hammerPose.scale));
					Scene::Stretch(g_pHammer, 1.0f, 1.0f, 1.0f);
				}
				SetPropHighlight(g_pHammer, 0.0f);
			} else if (g_phase == Phase::Forging && g_handTool == HandTool::Hammer && g_hold != Hold::Piece) {
				double wx = L::kAnvilX, wy = L::kAnvilY;
				Scene::Unproject(g_mouseX, g_mouseY, g_anvilTopZ + 2.4, wx, wy);
				wx = Clamp(wx, -220.0, 120.0);
				wy = Clamp(wy, -68.0, 56.0);
				Vec3 cursorHit{ wx, wy, g_anvilTopZ + 2.4 };

				const double readyAngle = 0.28;
				double       swingAngle = readyAngle + g_sim.HammerCharge() * 0.92;
				double       liftZ = 6.5 + g_sim.HammerCharge() * 14.5;
				Vec3         targetHeadPos = cursorHit + Vec3{ 0.0, 0.0, liftZ };

				if (g_hammerStriking) {
					const float  t = g_hammerStrikeTime;
					const double startAngle = readyAngle + g_hammerStrikeCharge * 0.92;
					const double startLift = 6.5 + g_hammerStrikeCharge * 14.5;
					if (t < 0.062f) {
						// Fase 1 (0..62ms): descida rapida acelerada com peso ate o contato!
						const double u = t / 0.062;
						const double ease = u * u * u;
						swingAngle = startAngle * (1.0 - ease);
						const double curLift = startLift * (1.0 - ease);
						targetHeadPos = g_hammerImpactPos + Vec3{ 0.0, 0.0, curLift };
					} else if (t < 0.148f) {
						// Fase 2 (62..148ms): ~86ms parado em cima do impacto com leve tremida fisica NO MARTELO!
						const double dtHit = t - 0.062;
						const double decay = std::exp(-dtHit * 26.0) * g_hammerStrikeIntensity;
						const double vibA = std::abs(std::sin(dtHit * 155.0)) * 0.065 * decay;
						const double vibZ = std::sin(dtHit * 185.0) * 0.48 * decay;
						const double vibX = std::cos(dtHit * 135.0) * 0.28 * decay;
						swingAngle = vibA;
						targetHeadPos = g_hammerImpactPos + Vec3{ vibX, 0.0, (std::max)(0.0, vibZ) };
					} else {
						// Fase 3 (148..380ms): levanta pesado e suave de volta a postura pronta
						const double u = Clamp((t - 0.148) / 0.232, 0.0, 1.0);
						const double s = u * u * (3.0 - 2.0 * u);
						swingAngle = readyAngle * s;
						targetHeadPos = g_hammerImpactPos + (cursorHit - g_hammerImpactPos) * s + Vec3{ 0.0, 0.0, 6.5 * s };
					}
				}

				if (Scene::Valid(g_pHammer)) {
					Vec3 hmin{}, hmax{};
					if (Scene::Bounds(g_pHammer, hmin, hmax)) {
						const Vec3   hsz = hmax - hmin;
						const double maxDim = (std::max)({ 0.01, hsz.x, hsz.y, hsz.z });
						const double hScale = 26.0 / maxDim;
						// blacksmithnovicehammer01.nif: cabo em -Z (0..-27.4), face de impacto em -X (-4.1..+4.1)
						// RotY(-pi/2 + swingAngle) coloca a face -X reto para baixo (-Z) e o cabo para a direita (+X)!
						const Quat hRot = RotZ(-0.38) * RotY(-kPi * 0.5 + swingAngle);
						const Vec3 faceLocal{ hmin.x, (hmin.y + hmax.y) * 0.5, 0.0 };
						const Vec3 hPos = targetHeadPos - hRot.Rotate(faceLocal * hScale);
						if (g_hammerStriking) {
							g_hammerPose.init = true;
							g_hammerPose.pos = hPos;
							g_hammerPose.rot = hRot;
							g_hammerPose.scale = hScale;
						} else {
							StepSmoothPose(g_hammerPose, hPos, hRot, hScale, a_dt, 17.0, 6.5);
						}
						Scene::Hide(g_pHammer, false);
						Scene::Place(g_pHammer, g_hammerPose.pos, g_hammerPose.rot, static_cast<float>(g_hammerPose.scale));
						Scene::Stretch(g_pHammer, 1.0f, 1.0f, 1.0f);
					}
				}
				SetPropHighlight(g_pHammer, 0.0f);
			} else {
				// Martelo deitado de lado com o cabo ja apontando para a direita-frente (mesma direcao da mao — ZERO flip!)
				PlaceFittedSmooth(g_pHammer, g_hammerPose, { L::kHammerRestX, L::kHammerRestY, 1.45 }, RotZ(-0.38) * RotX(-kPi * 0.5) * RotY(-kPi * 0.5), 24.0, 0, 2, false, a_dt, 13.0, 7.5);
				SetPropHighlight(g_pHammer, 0.0f);
			}

			// 9b. Pedra de Amolar (Whetstone): animacao suave em arco entre a bancada e a mao!
			if (Scene::Valid(g_pWhetstone)) {
				if (g_phase == Phase::Forging && g_handTool == HandTool::Whetstone && g_hold != Hold::Piece) {
					const bool pressingBlade = (g_hold == Hold::Vise && g_sim.CurrentStage() == af::Stage::FinishVise &&
					                            g_sim.Location() == af::PieceLocation::Vise &&
					                            g_sim.CurrentViseStep().gesture == af::ViseGesture::Sharpen);
					const double planeZ = pressingBlade ? (VisePieceCenter().z + 1.8) : 18.0;
					double       wx = L::kWhetstoneRestX, wy = L::kWhetstoneRestY;
					Scene::Unproject(g_mouseX, g_mouseY, planeZ, wx, wy);
					wx = Clamp(wx, -160.0, 145.0);
					wy = Clamp(wy, -68.0, 68.0);
					const double sweepTilt = Clamp(g_sim.ViseCursorX() * 0.16, -0.18, 0.18);
					const Quat stoneRot = pressingBlade
						? (RotZ(-0.24 + sweepTilt) * RotX(0.42) * RotY(0.14))
						: (RotZ(-0.35) * RotX(0.24));
					PlaceFittedSmooth(g_pWhetstone, g_whetstonePose, { wx, wy, planeZ }, stoneRot, 11.5, 0, pressingBlade ? 0 : 2, false, a_dt, pressingBlade ? 26.0 : 16.0, 5.5);
				} else {
					PlaceFittedSmooth(g_pWhetstone, g_whetstonePose, { L::kWhetstoneRestX, L::kWhetstoneRestY, 0.15 }, RotZ(-0.28), 11.5, 0, 0, false, a_dt, 13.0, 6.0);
				}
				SetPropHighlight(g_pWhetstone, 0.0f);
			}

			// 10. Agua + Loops de audio (Forja, Fundicao, Despejo, Tempera, Polimento e Pedra de Amolar!)
			if (Scene::Valid(g_pWater)) {
				auto& wlk = Scene::LookOf(g_pWater);
				wlk.fx2[0] = g_sim.IsSubmerged() ? 2.15f : 0.65f;
				wlk.fx2[1] = 0.35f;
			}
			const bool  forgingActive = (g_phase == Phase::Forging);
			const bool  allowFurnaceLoops = forgingActive && !inViseClose;
			const float sharpenContact = (forgingActive && g_handTool == HandTool::Whetstone &&
			                              g_sim.CurrentStage() == af::Stage::FinishVise && g_sim.Location() == af::PieceLocation::Vise &&
			                              curViseStep.gesture == af::ViseGesture::Sharpen)
				? static_cast<float>(g_sim.ViseSharpenContact())
				: 0.0f;
			const float polishContact = (inViseClose && curViseStep.gesture == af::ViseGesture::Polish)
				? static_cast<float>(g_sim.ViseSharpenContact())
				: 0.0f;
			const float wheelSpd = (forgingActive && g_sim.IsGrindWheelStep())
				? static_cast<float>(g_sim.GrindWheelSpeed())
				: 0.0f;
			const float wheelGrind = (forgingActive && g_sim.IsGrindWheelStep())
				? static_cast<float>(g_sim.ViseSharpenContact())
				: 0.0f;

			// Fornalha esquerda: silenciada ao iniciar fria e no close-up/resultado; volume suave e acolhedor!
			const float flameLoopVol = (allowFurnaceLoops && heatNorm > 0.04f) ? (0.12f + 0.40f * heatNorm) : 0.0f;
			// Fundicao direita: muda em modo Arma e ao iniciar sem uso; so entra depois que o jogador ativar/carregar a fundicao!
			const bool smelterStageActive = g_sim.SmelterActive() &&
				(g_sim.CurrentStage() == af::Stage::HeatMetal ||
				 g_sim.CurrentStage() == af::Stage::CastMold ||
				 g_sim.CurrentStage() == af::Stage::ShapeMetal);
			const float smelterAboveIdle = static_cast<float>(Clamp((g_sim.SmelterTemp() - 0.10) / 0.90, 0.0, 1.0));
			const float smelterLoopVol = (allowFurnaceLoops && smelterStageActive && sHeatNorm > 0.05f)
				? (0.12f + 0.38f * smelterAboveIdle)
				: 0.0f;

			Audio::SetLoop("loop_flame", flameLoopVol);
			Audio::SetLoop("loop_smelter", smelterLoopVol);
			Audio::SetLoop("loop_quench", (forgingActive && g_sim.IsSubmerged()) ? 0.52f : 0.0f);
			Audio::SetLoop("loop_pour", (forgingActive && g_sim.IsPouring() && g_crucibleTilt > 0.22f) ? (0.20f + 0.32f * g_crucibleTilt) : 0.0f);
			Audio::SetLoop("loop_sharpen", sharpenContact > 0.05f ? (0.16f + 0.36f * sharpenContact) : 0.0f);
			Audio::SetLoop("loop_polish", polishContact > 0.05f ? (0.22f + 0.46f * polishContact) : 0.0f);
			Audio::SetLoop("loop_wheel_spin", wheelSpd > 0.04f ? (0.12f + 0.32f * wheelSpd) : 0.0f);
			Audio::SetLoop("loop_wheel_grind", wheelGrind > 0.05f ? (0.16f + 0.38f * wheelGrind) : 0.0f);

			// Faiscas finas continuas: Pedra de Amolar, Brilho de Polimento OU Jato Tangencial do Rebolo Giratorio!
			if (polishContact > 0.12f) {
				g_sharpenSparkAcc += a_dt * (7.0f + 16.0f * polishContact);
				const Vec3 contactPt = ViseLocalToWorld(g_sim.ViseCursorX(), g_sim.ViseCursorY());
				while (g_sharpenSparkAcc >= 1.0f) {
					g_sharpenSparkAcc -= 1.0f;
					Particle sp{};
					sp.pos = contactPt + Vec3{ (Rand01() - 0.5) * 3.0, (Rand01() - 0.5) * 3.0, 0.5 };
					const float ang = Rand01() * static_cast<float>(2.0 * kPi);
					const float spd = 4.0f + 8.0f * Rand01();
					sp.vel = { std::cos(ang) * spd, std::sin(ang) * spd, 4.0 + 8.0 * Rand01() };
					sp.life = 0.26f + 0.24f * Rand01();
					sp.size = 0.55f + 0.55f * Rand01();
					sp.stretch = 1.0f;
					sp.seed = Rand01() * 100.0f;
					sp.kind = Render3D::Sprite::Kind::Glow;
					sp.color[0] = 0.92f;
					sp.color[1] = 0.96f;
					sp.color[2] = 1.00f;
					sp.color[3] = 0.62f;
					g_particles.push_back(sp);
				}
			} else if (sharpenContact > 0.12f) {
				g_sharpenSparkAcc += a_dt * (9.0f + 22.0f * sharpenContact);
				const Vec3 contactPt = ViseLocalToWorld(g_sim.ViseCursorX(), g_sim.ViseCursorY());
				while (g_sharpenSparkAcc >= 1.0f) {
					g_sharpenSparkAcc -= 1.0f;
					Particle sp{};
					sp.pos = contactPt + Vec3{ (Rand01() - 0.5) * 1.2, (Rand01() - 0.5) * 1.2, 0.6 };
					const float ang = Rand01() * static_cast<float>(2.0 * kPi);
					const float spd = 14.0f + 20.0f * Rand01();
					sp.vel = { std::cos(ang) * spd, std::sin(ang) * spd, 8.0 + 18.0 * Rand01() };
					sp.life = 0.16f + 0.20f * Rand01();
					sp.size = 0.42f + 0.40f * Rand01();
					sp.stretch = 2.0f;
					sp.seed = Rand01() * 100.0f;
					sp.kind = Render3D::Sprite::Kind::Ember;
					sp.color[0] = 0.95f;
					sp.color[1] = 0.92f;
					sp.color[2] = 0.78f;
					sp.color[3] = 0.92f;
					g_particles.push_back(sp);
				}
			} else if (wheelGrind > 0.10f) {
				const bool overheated = g_sim.IsGrindOverheating();
				g_sharpenSparkAcc += a_dt * (26.0f + 54.0f * wheelGrind);
				const Vec3 localSpray = RotZ(L::kGrindYaw).Rotate(Vec3{ (Rand01() - 0.5) * 2.4, -1.0, 0.0 });
				const Vec3 contactPt{ g_grindWheelCenter.x + localSpray.x, g_grindWheelCenter.y + localSpray.y, g_grindWheelTopZ + 0.6 };
				while (g_sharpenSparkAcc >= 1.0f) {
					g_sharpenSparkAcc -= 1.0f;
					Particle sp{};
					sp.pos = contactPt;
					// Jato tangencial fino e nitido voando pra frente/baixo acompanhando L::kGrindYaw (vermelho se superaquecer!)
					const Vec3 velWorld = RotZ(L::kGrindYaw).Rotate(Vec3{ (Rand01() - 0.5) * 12.0, -34.0 - 34.0 * wheelGrind * Rand01(), 8.0 + 14.0 * Rand01() });
					sp.vel = velWorld;
					sp.life = 0.20f + 0.24f * Rand01();
					sp.size = overheated ? (0.34f + 0.36f * Rand01()) : (0.22f + 0.28f * Rand01());
					sp.stretch = 3.2f;
					sp.seed = Rand01() * 100.0f;
					sp.kind = Render3D::Sprite::Kind::Ember;
					sp.color[0] = 1.0f;
					sp.color[1] = overheated ? (0.22f + 0.18f * Rand01()) : (0.84f + 0.16f * Rand01());
					sp.color[2] = overheated ? 0.08f : (0.42f + 0.36f * Rand01());
					sp.color[3] = 0.98f;
					g_particles.push_back(sp);
				}
				if (overheated && Rand01() < a_dt * 12.0f) {
					SpawnSteam(contactPt, 1);
				}
			}

			// 11. Particulas vivas: chamas, brasas/cinzas subindo, faiscas na Fundicao e vapor denso na tempera!
			if (heatNorm > 0.06f) {
				g_flameSpawnAcc += a_dt * (2.0f + 20.0f * heatNorm);
				while (g_flameSpawnAcc >= 1.0f) {
					g_flameSpawnAcc -= 1.0f;
					SpawnFlame(g_hearthFirePos, fHeat);
				}
				g_emberSpawnAcc += a_dt * (1.5f + 7.5f * heatNorm);
				while (g_emberSpawnAcc >= 1.0f) {
					g_emberSpawnAcc -= 1.0f;
					SpawnRisingEmber(g_hearthFirePos, heatNorm);
				}
			}
			// Faiscas discretas saindo apenas da fornalha interna da Fundicao quando ela estiver quente (em 0% fica apagada!)
			if (sHeatNorm > 0.06f) {
				g_smelterSparkAcc += a_dt * (2.0f + 6.5f * sHeatNorm);
				while (g_smelterSparkAcc >= 1.0f) {
					g_smelterSparkAcc -= 1.0f;
					SpawnRisingEmber(g_smelterFireboxPos + Vec3{ 0.0, -4.0, 2.0 }, 0.45f + 0.50f * sHeatNorm);
				}
			}
			if (g_sim.IsSubmerged()) {
				g_steamSpawnAcc += a_dt * 26.0f;
				while (g_steamSpawnAcc >= 1.0f) {
					g_steamSpawnAcc -= 1.0f;
					SpawnSteam({ L::kTubX, L::kTubY, g_tubTopZ - 3.0 }, 2);
				}
			}
			// Feedback visual de superaquecimento/oxidacao acima da zona verde: fumaca escura + faiscas agressivas!
			if (g_sim.IsOverheating()) {
				g_overheatSmokeAcc += a_dt * 5.5f;
				while (g_overheatSmokeAcc >= 1.0f) {
					g_overheatSmokeAcc -= 1.0f;
					const Vec3 srcPos = (g_sim.Location() == af::PieceLocation::Smelter) ? g_smelterDoorPos : g_hearthFirePos;
					SpawnCoalDust(srcPos + Vec3{ 0.0, 0.0, 4.0 }, 2);
					SpawnSparks(srcPos + Vec3{ 0.0, 0.0, 3.0 }, 5, 34.0f, 1.0f);
				}
			}

			std::vector<Render3D::Sprite> sprites;
			sprites.reserve(g_particles.size() + 2);
			for (std::size_t i = 0; i < g_particles.size();) {
				auto& p = g_particles[i];
				p.age += a_dt;
				if (p.age >= p.life) {
					g_particles[i] = g_particles.back();
					g_particles.pop_back();
					continue;
				}
				if (p.kind == Render3D::Sprite::Kind::Ember) {
					p.vel.z -= 72.0 * a_dt;
				}
				p.pos += p.vel * a_dt;
				const float lifeT = p.age / p.life;

				Render3D::Sprite sp{};
				sp.pos[0] = static_cast<float>(p.pos.x);
				sp.pos[1] = static_cast<float>(p.pos.y);
				sp.pos[2] = static_cast<float>(p.pos.z);
				sp.size = p.size * (p.kind == Render3D::Sprite::Kind::Smoke ? (1.0f + lifeT * 1.45f) : (1.0f - lifeT * 0.45f));
				sp.stretch = p.stretch;
				sp.kind = p.kind;
				sp.seed = p.seed;
				sp.color[0] = p.color[0];
				sp.color[1] = p.color[1];
				sp.color[2] = p.color[2];
				sp.color[3] = p.color[3] * (1.0f - lifeT);
				sprites.push_back(sp);
				++i;
			}
			if (heatNorm > 0.12f) {
				Render3D::Sprite glow{};
				glow.pos[0] = static_cast<float>(g_hearthFirePos.x);
				glow.pos[1] = static_cast<float>(g_hearthFirePos.y);
				glow.pos[2] = static_cast<float>(g_hearthFirePos.z + 6.5);
				glow.size = 18.0f + 16.0f * heatNorm;
				glow.stretch = 0.85f;
				glow.kind = Render3D::Sprite::Kind::Glow;
				glow.color[0] = 1.0f;
				glow.color[1] = 0.38f + 0.28f * heatNorm;
				glow.color[2] = 0.06f + 0.10f * heatNorm;
				glow.color[3] = 0.26f * heatNorm;
				sprites.push_back(glow);
			}
			// Clarão localizado no ponto exato do impacto do martelo!
			if (g_hammerImpactFlash > 0.02f) {
				Render3D::Sprite iglow{};
				iglow.pos[0] = static_cast<float>(g_hammerImpactPos.x);
				iglow.pos[1] = static_cast<float>(g_hammerImpactPos.y);
				iglow.pos[2] = static_cast<float>(g_hammerImpactPos.z + 1.5);
				iglow.size = 11.0f + 16.0f * g_hammerImpactFlash;
				iglow.stretch = 0.85f;
				iglow.kind = Render3D::Sprite::Kind::Glow;
				iglow.color[0] = 1.0f;
				iglow.color[1] = 0.82f;
				iglow.color[2] = 0.36f;
				iglow.color[3] = 0.72f * g_hammerImpactFlash;
				sprites.push_back(iglow);
			}
			Scene::SetSprites(std::move(sprites));
		}

		// Prompt 3D diegetico bem mais discreto (anel fino + texto limpo, sem poluir a oficina!)
		void DrawDiegeticCue(ImDrawList* a_dl, const Vec3& a_pos, const char* a_label, ImU32 a_col, bool a_strong = false)
		{
			float sx = 0.0f, sy = 0.0f;
			if (!Scene::Project(a_pos, sx, sy)) {
				return;
			}
			const float pulse = 1.0f + 0.08f * std::sin(g_time * 4.8f);
			const float rad = Ui::S(a_strong ? 20.0f : 13.0f) * pulse;
			a_dl->AddCircle({ sx, sy }, rad, Ui::Alpha(a_col, a_strong ? 0.72f : 0.42f), 24, a_strong ? 1.8f : 1.3f);
			a_dl->AddCircleFilled({ sx, sy }, Ui::S(3.2f), Ui::Alpha(a_col, a_strong ? 0.85f : 0.55f));
			if (a_label && *a_label) {
				Ui::TextC(a_dl, Ui::F.tiny, sx, sy - rad - Ui::S(18), Ui::Alpha(a_col, a_strong ? 0.95f : 0.78f), a_label, 0.0f, 1.4f);
			}
		}

		void DrawGauge(
			ImDrawList* a_dl,
			float       a_x,
			float       a_y,
			float       a_w,
			float       a_h,
			const char* a_label,
			double      a_value,
			double      a_zoneLo,
			double      a_zoneHi,
			ImU32       a_fillCol,
			const char* a_rightText = nullptr)
		{
			Ui::Text(a_dl, Ui::F.sansSemi, { a_x, a_y }, Ui::kWhite, a_label);
			if (a_rightText && *a_rightText) {
				const float rw = Ui::Measure(Ui::F.tiny, a_rightText, 0.0f);
				Ui::Text(a_dl, Ui::F.tiny, { a_x + a_w - rw, a_y + Ui::S(2) }, Ui::kGrey, a_rightText);
			}
			const float by = a_y + Ui::S(22);
			a_dl->AddRectFilled({ a_x, by }, { a_x + a_w, by + a_h }, IM_COL32(18, 17, 16, 225), Ui::S(3));
			a_dl->AddRect({ a_x, by }, { a_x + a_w, by + a_h }, IM_COL32(140, 130, 115, 110), Ui::S(3));

			if (a_zoneHi > a_zoneLo) {
				const float z0 = a_x + a_w * static_cast<float>(Clamp(a_zoneLo, 0.0, 1.0));
				const float z1 = a_x + a_w * static_cast<float>(Clamp(a_zoneHi, 0.0, 1.0));
				a_dl->AddRectFilled({ z0, by + 1 }, { z1, by + a_h - 1 }, IM_COL32(72, 168, 96, 110));
				a_dl->AddLine({ z0, by }, { z0, by + a_h }, IM_COL32(115, 220, 135, 190), 1.5f);
				a_dl->AddLine({ z1, by }, { z1, by + a_h }, IM_COL32(115, 220, 135, 190), 1.5f);
			}

			const float v = static_cast<float>(Clamp(a_value, 0.0, 1.0));
			if (v > 0.005f) {
				a_dl->AddRectFilled({ a_x + 1, by + 2 }, { a_x + (a_w - 1) * v, by + a_h - 2 }, a_fillCol, Ui::S(2));
			}
			const float px = a_x + a_w * v;
			a_dl->AddLine({ px, by - Ui::S(2) }, { px, by + a_h + Ui::S(2) }, Ui::kWhite, 2.0f);
		}
	}

	void OnDataLoaded()
	{
		Scene::Register();
		Scene::Preload({
			kNativeWorkbench,
			kNativeTable,
			"AetheriusForja\\ForgeTable.nif",
			"AetheriusForja\\ForgeStoneFloor.nif",
			"AetheriusForja\\ForgeBackWall.nif",
			kNativeForge,
			kNativeAnvil,
			kNativeBellows,
			kNativeHammer,
			kNativeTongs,
			kNativeWhetstone,
			kNativeTub,
			kNativeBucket,
			kNativeIngot,
			kNativeSmelter,
			kNativeGrindstone,
			kNativeShovel,
			kNativeShovel2,
			kNativeCoalPile,
			kNativeIngotBox,
			"AetheriusForja\\ForgeQuenchWater.nif",
			"AetheriusForja\\ForgeCoalChunk.nif",
			"AetheriusForja\\ForgeMoldShelf.nif",
			"AetheriusForja\\ForgeMoldPad.nif",
			"AetheriusForja\\ForgeMoldKit.nif",
			"AetheriusForja\\ForgeMoldShield.nif",
			"AetheriusForja\\ForgeMoldArmor.nif",
			"AetheriusForja\\ForgeMoldHelmet.nif",
			"AetheriusForja\\ForgeMoldBoots.nif",
			"AetheriusForja\\ForgeMoldGauntlets.nif",
			"AetheriusForja\\ForgeCrucible.nif",
			"AetheriusForja\\ForgeCrucibleMolten.nif",
			"AetheriusForja\\ForgeMoltenFill_Kit.nif",
			"AetheriusForja\\ForgeMoltenFill_Armor.nif",
			"AetheriusForja\\ForgeMoltenFill_Helmet.nif",
			"AetheriusForja\\ForgeMoltenFill_Boots.nif",
			"AetheriusForja\\ForgeMoltenFill_Gauntlets.nif",
			"AetheriusForja\\ForgeMoltenFill_Shield.nif",
			"AetheriusForja\\ForgeLeatherWrap.nif",
			"AetheriusForja\\ForgeLeatherRing.nif",
			"AetheriusForja\\ForgeRivetPin.nif",
			"AetheriusForja\\ForgeStrapSeg.nif",
			"AetheriusForja\\ForgeStrapAnchor.nif",
			"AetheriusForja\\ForgeBuckle.nif",
			"AetheriusForja\\ForgePolishPad.nif",
			"AetheriusForja\\ForgeWorkMat.nif",
			"AetheriusForja\\ForgeGrindFrame.nif",
			"AetheriusForja\\ForgeGrindWheel.nif",
			"AetheriusForja\\ForgeDaggerTang.nif"
		});
		spdlog::info("[Forge] Cena 100%% mouse-first, Fundicao, Moldes e Morsa registrados");
	}

	void OnGameLoaded()
	{
		if (g_phase != Phase::Idle) {
			CloseSession(true, "game_reloaded");
		}
	}

	void StartAetheriusSession(const AetheriusForgeBridge::Session& a_session)
	{
		if (!Config::Get().enabled) {
			return;
		}
		if (g_phase != Phase::Idle) {
			CloseSession(true, "replaced_by_new_session");
		}

		g_session = a_session;
		g_resultSent = false;
		g_startedAt = std::chrono::steady_clock::now();
		g_particles.clear();
		g_toastText.clear();
		g_toastTimer = 0.0f;
		g_hold = Hold::None;
		g_handTool = HandTool::None;
		g_hover = HoverTarget::None;
		g_visualShape = 0.0;
		g_coalTossing = false;
		g_coalTossTime = 0.0f;
		g_coalTossToSmelter = false;
		g_crucibleTilt = 0.0f;
		g_pourDropAcc = 0.0f;
		g_benchMold = 0;
		g_moldAnim[0] = g_moldAnim[1] = g_moldAnim[2] = 0.0f;
		g_moldShelfTopZ = L::kMoldShelfTopLocalZ;
		g_camZoomOffset = 0.0f;
		g_outputPitch = 0.0f;
		g_draggingOutput = false;
		g_shovelAnim = 0.0f;
		g_shovelDumped = false;
		g_hammerStriking = false;
		g_hammerStrikeTime = 0.0f;
		g_strikeDeformAnim = 0.0f;
		g_handleSeatVisual = 0.0f;
		g_viseTapHammerAnim = 0.0f;
		g_viseTapHammerAxial = false;
		g_resultLockTimer = 0.0f;
		g_hammerPose.init = false;
		g_tongsPose.init = false;
		g_whetstonePose.init = false;
		g_cruciblePose.init = false;
		g_visePieceTopZ = 3.2;
		g_viseHandleTopZ = 3.2;
		g_weaponMetrics = {};
		g_weaponViseLayoutApplied = false;
		g_hasHandlePommelWorld = false;
		g_screenFlash = 0.0f;
		g_snapCameraNext = true;

		g_matVis = DetectMaterialVisual();
		af::CraftMode   mode = af::CraftMode::WeaponForge;
		af::WeaponShape shape = af::WeaponShape::Generic;
		DetectCraftModeAndShape(mode, shape);

		af::Spec sp{};
		sp.rankTier = std::clamp(a_session.rankTier, 1, 5);
		sp.materialTier = g_matVis.tier;
		sp.largeProfile = (a_session.craftingProfile == "large");
		sp.forgeAlreadyHeated = false;
		sp.requireCoal = true;
		sp.ingotInChest = true;
		sp.ingotsRequired = DetectIngotsRequired();
		sp.craftMode = mode;
		sp.weaponShape = shape;
		sp.requireViseFinish = true; // Minigame na morsa ativo para TODOS os equipamentos (Arma, Armadura, Escudo e Kit)!
		{
			std::string wm = ResolveFormModelPath(a_session.outputPlugin, a_session.outputLocalFormId);
			std::transform(wm.begin(), wm.end(), wm.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
			const bool eligibleBlade = (shape == af::WeaponShape::Dagger || shape == af::WeaponShape::Sword || shape == af::WeaponShape::Greatsword);
			const bool excluded = IsExcludedFromHandleAssembly(ToLowerStr(a_session.outputPlugin), wm, ToLowerStr(a_session.outputName), a_session.outputLocalFormId);
			sp.ironDaggerHandleProto = (mode == af::CraftMode::WeaponForge && eligibleBlade && !excluded);
		}
		sp.seed = a_session.seed ? a_session.seed : static_cast<unsigned int>(std::rand() | 1);
		g_sim.Start(sp);

		// Posicao inicial confortavel (centralizada na bancada; depois 100% livre sob controle do jogador!)
		g_camPanX = g_sim.IsSmeltMode() ? 42.0 : -52.0;

		spdlog::info("[Forge] Sessao iniciada: '{}' (mode={}, rankTier={}, mat={} [T{}], shape={}, ingots={}, vise={}, alvos={})",
			a_session.outputName, af::CraftModeName(mode), sp.rankTier, g_matVis.label, sp.materialTier,
			af::WeaponShapeName(sp.weaponShape), sp.ingotsRequired, sp.requireViseFinish, g_sim.TargetCount());

		BuildSceneProps();
		g_piecePos = DesiredPiecePos();
		if (auto* q = RE::UIMessageQueue::GetSingleton()) {
			q->AddMessage("Crafting Menu", RE::UI_MESSAGE_TYPE::kHide, nullptr);
		}
		// Tira imediatamente o personagem da animacao vanilla da forja para nao gerar som/movimento da forja vanilla ao fundo!
		if (auto* pl = RE::PlayerCharacter::GetSingleton()) {
			pl->NotifyAnimationGraph("IdleForceDefaultState");
		}
		Scene::Open();
		g_phase = Phase::Forging;
	}

	void CancelAetheriusSession(const char* a_reason)
	{
		if (g_phase == Phase::Idle) return;
		CloseSession(true, (a_reason && *a_reason) ? a_reason : "cancelled_by_server");
	}

	void Abort()
	{
		if (g_phase != Phase::Idle) CloseSession(true, "aborted");
	}

	void Tick(float a_dt)
	{
		if (g_phase == Phase::Idle) return;

		ProcessInput(a_dt);
		if (g_phase == Phase::Idle) return;

		if (g_phase == Phase::Forging) {
			const auto ev = g_sim.Step(a_dt);
			if (ev.forgeHeatedNow) {
				Audio::Take("ignite", 0.50f, 0.04f, -0.35f);
				Toast(Tr("Fornalha pronta! Aqueça o metal nas brasas"), Ui::kGold, 2.2f);
			}
			if (ev.metalReadyNow) {
				Audio::Take("tongs", 0.44f, 0.05f, g_sim.IsSmeltMode() ? 0.35f : -0.2f);
			}
			if (ev.pourCompletedNow) {
				g_crucibleTilt = 0.0f;
				g_hold = Hold::None;
				if (g_handTool == HandTool::Crucible) {
					g_handTool = HandTool::None;
				}
				Audio::SetLoop("loop_pour", 0.0f);
				Audio::Take("pour", 0.52f, 0.05f, 0.0f);
				SpawnSparks(ActiveMoldPos() + Vec3{ 0, 0, 3.0 }, 24, 28.0f, 0.95f);
				SpawnSteam(ActiveMoldPos() + Vec3{ 0, 0, 4.0 }, 5);
			}
			if (ev.moldSolidNow) {
				Audio::Take("mold_place", 0.44f, 0.06f, 0.0f);
			}
			if (ev.coalLowWarning) {
				Toast(Tr("Carvão da fornalha baixo!"), IM_COL32(245, 185, 80, 255), 2.4f);
			}
			if (ev.burnedMetal || ev.quenchOverheatedFail || g_sim.IsFinished()) {
				EnterResultPhase();
			}
		}

		UpdateVisualsAndParticles(a_dt);
	}

	void SetupUi(float a_screenH)
	{
		Ui::Setup(a_screenH);
	}

	void DrawUi()
	{
		if (g_phase == Phase::Idle) return;

		float w = 1920.0f, h = 1080.0f;
		Overlay::ScreenSize(w, h);
		auto* dl = ImGui::GetBackgroundDrawList();

		Ui::Vignette(dl, w, h);

		// 1. Cartao superior esquerdo (receita + Tier x Rank + lista de etapas — SEM carry hand nem prompts 2D!)
		const float px = Ui::S(26);
		const float py = Ui::S(24);
		const bool  isSmelt = g_sim.IsSmeltMode();
		const float pw = Ui::S(isSmelt ? 364 : 328);
		const int   stepCount = isSmelt
			? (g_sim.RequiresViseFinish() ? 6 : 5)
			: (g_sim.RequiresViseFinish() ? 5 : 4);
		const float ph = Ui::S(86 + stepCount * 26);
		Ui::MsgBox(dl, { px, py }, { px + pw, py + ph });
		Ui::Text(dl, Ui::F.sansSemi, { px + Ui::S(18), py + Ui::S(14) }, Ui::kGold, g_session.outputName);

		char subBuf[96]{};
		std::snprintf(subBuf, sizeof(subBuf), "Tier %d - %s | %s",
			g_matVis.tier, g_matVis.label, RankDisplayName(g_sim.RankTier()));
		Ui::Text(dl, Ui::F.tiny, { px + Ui::S(18), py + Ui::S(42) }, Ui::kGrey, subBuf);
		Ui::FadeRule(dl, px + Ui::S(16), px + pw - Ui::S(16), py + Ui::S(64), 0.45f);

		const char* stagesWeapon[5] = {
			"1. Aquecer a fornalha",
			"2. Aquecer o metal nas brasas",
			"3. Moldar a peça na bigorna",
			"4. Temperar na água",
			g_sim.ViseStageLabel()
		};
		const char* pickMoldStepLabel = "2. Pegar molde de peitoral na estante";
		if (g_sim.Mode() == af::CraftMode::SmeltKit) {
			pickMoldStepLabel = "2. Pegar molde de kit na estante";
		} else if (g_sim.Mode() == af::CraftMode::SmeltShield) {
			pickMoldStepLabel = "2. Pegar molde de escudo na estante";
		} else if (g_sim.Shape() == af::WeaponShape::ArmorHelmet) {
			pickMoldStepLabel = "2. Pegar molde de capacete na estante";
		} else if (g_sim.Shape() == af::WeaponShape::ArmorBoots) {
			pickMoldStepLabel = "2. Pegar molde de botas na estante";
		} else if (g_sim.Shape() == af::WeaponShape::ArmorGauntlets) {
			pickMoldStepLabel = "2. Pegar molde de manoplas na estante";
		}
		const char* stagesSmelt[6] = {
			"1. Fundir lingotes na Fundição",
			pickMoldStepLabel,
			"3. Despejar e solidificar no molde",
			"4. Ajustar e rebitar na bigorna",
			"5. Temperar na água",
			g_sim.ViseStageLabel()
		};
		const char** stageLabels = isSmelt ? stagesSmelt : stagesWeapon;

		// Mapeia Stage -> indice visual da lista (0..4 armas, 0..5 fundicao com passo dedicado do molde)
		int activeStep = 0;
		if (isSmelt) {
			switch (g_sim.CurrentStage()) {
			case af::Stage::HeatForge:
			case af::Stage::HeatMetal:  activeStep = 0; break;
			case af::Stage::CastMold:   activeStep = IsActiveMoldOnBench() ? 2 : 1; break;
			case af::Stage::ShapeMetal: activeStep = 3; break;
			case af::Stage::Quench:     activeStep = 4; break;
			case af::Stage::FinishVise: activeStep = 5; break;
			case af::Stage::Finished:   activeStep = stepCount; break;
			}
		} else {
			switch (g_sim.CurrentStage()) {
			case af::Stage::HeatForge:  activeStep = 0; break;
			case af::Stage::HeatMetal:  activeStep = 1; break;
			case af::Stage::CastMold:   activeStep = 1; break;
			case af::Stage::ShapeMetal: activeStep = 2; break;
			case af::Stage::Quench:     activeStep = 3; break;
			case af::Stage::FinishVise: activeStep = 4; break;
			case af::Stage::Finished:   activeStep = stepCount; break;
			}
		}
		for (int i = 0; i < stepCount; ++i) {
			const bool moldAlreadyPlacedEarly = (isSmelt && i == 1 && activeStep == 0 && IsActiveMoldOnBench());
			const bool done = (i < activeStep) || moldAlreadyPlacedEarly || (g_phase == Phase::Result && g_result.success);
			const bool curr = (i == activeStep && g_phase == Phase::Forging);
			ImU32      col = done ? IM_COL32(120, 215, 140, 255) : (curr ? Ui::kWhite : Ui::kDim);
			Ui::Text(dl, curr ? Ui::F.sansSemi : Ui::F.sans, { px + Ui::S(20), py + Ui::S(74) + i * Ui::S(26) }, col, stageLabels[i]);
		}

		// 3. Medidores compactos no canto superior direito
		// Remove barras termicas irrelevantes (Fornalha, Carvao, Metal) durante o close-up da Morsa/Rebolo e tela de Resultado!
		const bool inViseOrGrind = (g_sim.CurrentStage() == af::Stage::FinishVise && g_sim.Location() == af::PieceLocation::Vise);
		if (g_phase == Phase::Forging) {
			const float rw = Ui::S(304);
			const float rx = w - rw - Ui::S(26);
			const float ry = Ui::S(24);
			float       rh = inViseOrGrind ? Ui::S(24) : Ui::S(116);
			const bool  showCoalBar = !inViseOrGrind && (
				(!g_sim.IsSmeltMode() && (g_sim.CurrentStage() == af::Stage::HeatForge || g_sim.CoalFuel() < 0.78)) ||
				(g_sim.IsSmeltMode() && (g_sim.Location() == af::PieceLocation::Coals || g_hold == Hold::Bellows || g_hold == Hold::Coal || g_camPanX < -75.0 || g_sim.ForgeTemp() > 0.05 || g_sim.CoalFuel() > 0.01)));
			const bool  showOxidizedIntegrity = !inViseOrGrind && (g_sim.CurrentStage() == af::Stage::HeatMetal || g_sim.CurrentStage() == af::Stage::CastMold) && g_sim.Integrity() < 0.995;
			if (!inViseOrGrind && g_sim.CurrentStage() == af::Stage::HeatForge) rh += Ui::S(44);
			if (!inViseOrGrind && g_sim.CurrentStage() == af::Stage::HeatMetal) rh += Ui::S(44);
			if (!inViseOrGrind && g_sim.CurrentStage() == af::Stage::CastMold) rh += Ui::S(44);
			if (showCoalBar) rh += Ui::S(42);
			if (showOxidizedIntegrity) rh += Ui::S(44);
			if (!inViseOrGrind && g_sim.BurnMeter() > 0.02) rh += Ui::S(44);
			if (g_sim.CurrentStage() == af::Stage::ShapeMetal) rh += Ui::S(92);
			if (g_sim.CurrentStage() == af::Stage::Quench) rh += Ui::S(52);
			if (g_sim.CurrentStage() == af::Stage::FinishVise) rh += Ui::S(g_sim.IsGrindWheelStep() ? 202 : 160);

			Ui::MsgBox(dl, { rx, ry }, { rx + rw, ry + rh });

			float       gy = ry + Ui::S(14);
			const float gx = rx + Ui::S(16);
			const float gw = rw - Ui::S(32);
			char        buf[64]{};

			if (!inViseOrGrind) {
				// Mostra "Fornalha" sempre que estiver usando ou olhando a fornalha esquerda (a qualquer momento em armadura/escudo/kit!)
				const bool usingLeftHearth = !g_sim.IsSmeltMode() ||
					g_sim.Location() == af::PieceLocation::Coals ||
					g_hold == Hold::Bellows ||
					g_hold == Hold::Coal ||
					g_camPanX < -75.0;

				if (usingLeftHearth) {
					const bool   reheatingMode = (g_sim.CurrentStage() != af::Stage::HeatForge);
					const double fLo = reheatingMode ? g_sim.MetalWorkLo() : g_sim.HeatTargetLo();
					const double fHi = reheatingMode ? g_sim.MetalWorkHi() : g_sim.HeatTargetHi();
					std::snprintf(buf, sizeof(buf), "%d%%", static_cast<int>(g_sim.ForgeTemp() * 100.0 + 0.5));
					DrawGauge(dl, gx, gy, gw, Ui::S(12), "Fornalha", g_sim.ForgeTemp(), fLo, fHi,
						g_sim.ForgeTemp() > fHi ? IM_COL32(238, 72, 56, 245) : IM_COL32(232, 118, 42, 235), buf);
					gy += Ui::S(46);
				} else {
					std::snprintf(buf, sizeof(buf), "%d%%", static_cast<int>(g_sim.SmelterTemp() * 100.0 + 0.5));
					DrawGauge(dl, gx, gy, gw, Ui::S(12), "Fundição", g_sim.SmelterTemp(), g_sim.MetalWorkLo(), g_sim.MetalWorkHi(),
						g_sim.SmelterTemp() > g_sim.MetalWorkHi() ? IM_COL32(238, 72, 56, 245) : IM_COL32(236, 108, 36, 235), buf);
					gy += Ui::S(46);
				}

				if (showCoalBar) {
					std::snprintf(buf, sizeof(buf), "%d%%", static_cast<int>(g_sim.CoalFuel() * 100.0 + 0.5));
					DrawGauge(dl, gx, gy, gw, Ui::S(9), "Carvão (Fornalha)", g_sim.CoalFuel(), 0.0, 0.0,
						g_sim.NeedsCoalRefill() || g_sim.NeedsCoal() ? IM_COL32(235, 92, 68, 240) : IM_COL32(195, 132, 62, 230), buf);
					gy += Ui::S(40);
				}

				if (g_sim.CurrentStage() == af::Stage::HeatForge) {
					if (g_sim.IsOverheating()) {
						DrawGauge(dl, gx, gy, gw, Ui::S(10), "Estabilizar", g_sim.HeatProgress(), 0.0, 0.0,
							IM_COL32(235, 82, 64, 240), "QUENTE DEMAIS");
					} else {
						std::snprintf(buf, sizeof(buf), "%d%%", static_cast<int>(g_sim.HeatProgress() * 100.0 + 0.5));
						DrawGauge(dl, gx, gy, gw, Ui::S(10), "Estabilizar", g_sim.HeatProgress(), 0.0, 0.0,
							IM_COL32(240, 175, 68, 235), buf);
					}
					gy += Ui::S(42);
				}

				std::snprintf(buf, sizeof(buf), "%d%%", static_cast<int>(g_sim.MetalTemp() * 100.0 + 0.5));
				const ImU32 mCol = g_sim.MetalTemp() > g_sim.MetalWorkHi() ? IM_COL32(255, 76, 58, 245)
					: (g_sim.MetalTemp() >= g_sim.MetalWorkLo() ? IM_COL32(250, 180, 58, 240)
						: (g_sim.MetalHotEnough() ? IM_COL32(215, 98, 44, 235) : IM_COL32(115, 128, 145, 220)));
				DrawGauge(dl, gx, gy, gw, Ui::S(12), "Metal", g_sim.MetalTemp(), g_sim.MetalWorkLo(), g_sim.MetalWorkHi(), mCol, buf);
				gy += Ui::S(46);
			}

			if (g_sim.CurrentStage() == af::Stage::HeatMetal) {
				if (g_sim.IsOverheating()) {
					DrawGauge(dl, gx, gy, gw, Ui::S(10), g_sim.IsSmeltMode() ? "Fusão" : "Incandescência", g_sim.SoakProgress(), 0.0, 0.0,
						IM_COL32(232, 78, 62, 240), "PAUSADA (EXCESSO)");
				} else {
					std::snprintf(buf, sizeof(buf), "%d%%", static_cast<int>(g_sim.SoakProgress() * 100.0 + 0.5));
					DrawGauge(dl, gx, gy, gw, Ui::S(10), g_sim.IsSmeltMode() ? "Fusão" : "Incandescência", g_sim.SoakProgress(), 0.0, 0.0,
						IM_COL32(245, 195, 78, 235), buf);
				}
				gy += Ui::S(42);
			}

			if (g_sim.CurrentStage() == af::Stage::CastMold) {
				if (g_sim.Location() == af::PieceLocation::Crucible) {
					std::snprintf(buf, sizeof(buf), "%d%%", static_cast<int>(g_sim.PourProgress() * 100.0 + 0.5));
					DrawGauge(dl, gx, gy, gw, Ui::S(10), "Despejo no Molde", g_sim.PourProgress(), 0.0, 0.0,
						IM_COL32(252, 168, 56, 240), buf);
				} else {
					std::snprintf(buf, sizeof(buf), "%d%%", static_cast<int>(g_sim.MoldSolidProgress() * 100.0 + 0.5));
					DrawGauge(dl, gx, gy, gw, Ui::S(10), "Solidificação", g_sim.MoldSolidProgress(), 0.0, 0.0,
						IM_COL32(235, 158, 72, 235), buf);
				}
				gy += Ui::S(42);
			}

			if (!inViseOrGrind && g_sim.BurnMeter() > 0.02) {
				DrawGauge(dl, gx, gy, gw, Ui::S(10), "Oxidação / Queima!", g_sim.BurnMeter(), 0.0, 0.0,
					IM_COL32(230, 62, 52, 245), "PERIGO");
				gy += Ui::S(42);
			}

			if (showOxidizedIntegrity) {
				std::snprintf(buf, sizeof(buf), "%d%%", static_cast<int>(g_sim.Integrity() * 100.0 + 0.5));
				DrawGauge(dl, gx, gy, gw, Ui::S(10), "Integridade (Escória)", g_sim.Integrity(), 0.0, 0.0,
					g_sim.Integrity() > 0.65 ? IM_COL32(228, 178, 72, 235) : IM_COL32(230, 82, 70, 240), buf);
				gy += Ui::S(42);
			}

			if (g_sim.CurrentStage() == af::Stage::ShapeMetal) {
				std::snprintf(buf, sizeof(buf), "%d%%", static_cast<int>(g_sim.Integrity() * 100.0 + 0.5));
				DrawGauge(dl, gx, gy, gw, Ui::S(11), "Integridade", g_sim.Integrity(), 0.0, 0.0,
					g_sim.Integrity() > 0.45 ? IM_COL32(95, 198, 125, 235) : IM_COL32(230, 82, 70, 240), buf);
				gy += Ui::S(44);

				std::snprintf(buf, sizeof(buf), "%d / %d", g_sim.StrikesDone(), g_sim.TargetCount());
				DrawGauge(dl, gx, gy, gw, Ui::S(10), "Pontos", g_sim.ShapeProgress(), 0.0, 0.0,
					IM_COL32(222, 196, 140, 235), buf);
				gy += Ui::S(42);
			}

			if (g_sim.CurrentStage() == af::Stage::Quench) {
				std::snprintf(buf, sizeof(buf), "%d/%d", g_sim.QuenchDips() + 1, g_sim.MaxQuenchDips());
				DrawGauge(dl, gx, gy, gw, Ui::S(15), "Têmpera", g_sim.QuenchProgress(), g_sim.QuenchLo(), g_sim.QuenchHi(),
					IM_COL32(92, 178, 232, 240), buf);
				gy += Ui::S(50);
			}

			if (g_sim.CurrentStage() == af::Stage::FinishVise) {
				const auto& vstep = g_sim.CurrentViseStep();
				std::snprintf(buf, sizeof(buf), "%d%%", static_cast<int>(g_sim.Integrity() * 100.0 + 0.5));
				DrawGauge(dl, gx, gy, gw, Ui::S(10), "Integridade", g_sim.Integrity(), 0.0, 0.0,
					g_sim.Integrity() > 0.45 ? IM_COL32(95, 198, 125, 235) : IM_COL32(230, 82, 70, 240), buf);
				gy += Ui::S(42);

				std::snprintf(buf, sizeof(buf), "%d / %d", g_sim.ViseStepsDone(), g_sim.ViseStepsRequired());
				DrawGauge(dl, gx, gy, gw, Ui::S(10), UsesBenchFinish() ? "Etapas na Bancada" : "Etapas na Morsa", g_sim.ViseProgress(), 0.0, 0.0,
					IM_COL32(222, 196, 140, 235), buf);
				gy += Ui::S(42);

				if (g_sim.IsGrindWheelStep()) {
					std::snprintf(buf, sizeof(buf), "%d%%", static_cast<int>(g_sim.GrindWheelSpeed() * 100.0 + 0.5));
					DrawGauge(dl, gx, gy, gw, Ui::S(10), "Rotação do Rebolo", g_sim.GrindWheelSpeed(), 0.25, 1.0,
						g_sim.IsGrindOverheating() ? IM_COL32(238, 72, 56, 245) : IM_COL32(196, 178, 138, 235), buf);
					gy += Ui::S(42);
				}

				const ImU32 vCol = (vstep.kind == af::ViseActionKind::Polish) ? IM_COL32(198, 224, 248, 245)
					: (vstep.kind == af::ViseActionKind::Sharpen) ? IM_COL32(165, 215, 248, 245)
					: (vstep.kind == af::ViseActionKind::Leather ? IM_COL32(224, 152, 82, 245)
						: (vstep.kind == af::ViseActionKind::Rivet ? IM_COL32(248, 204, 86, 245) : IM_COL32(235, 185, 78, 240)));
				std::snprintf(buf, sizeof(buf), "%d%%", static_cast<int>(g_sim.ViseStepProgress() * 100.0 + 0.5));
				DrawGauge(dl, gx, gy, gw, Ui::S(12), vstep.label, g_sim.ViseStepProgress(), 0.0, 0.0, vCol, buf);
				gy += Ui::S(44);
				const char* hintText = vstep.hint;
				if (vstep.gesture == af::ViseGesture::Sharpen) {
					hintText = (g_handTool == HandTool::Whetstone)
						? "Segure e passe a pedra devagar pelo gume"
						: "Pegue a pedra de amolar na bancada";
				} else if (vstep.gesture == af::ViseGesture::GrindWheel) {
					hintText = "Aperte [ESPAÇO] | [LMB] Deslizar lâmina";
				}
				if (hintText && *hintText) {
					Ui::Text(dl, Ui::F.tiny, { gx, gy }, Ui::kGrey, hintText);
				}
				gy += Ui::S(22);
			}
		}

		// 4a. Indicacao diegetica discreta no molde correto da estante (CastMold) ou na manta da bancada (FinishVise para Armadura/Escudo)
		if (g_phase == Phase::Forging && g_sim.CurrentStage() == af::Stage::CastMold &&
		    g_sim.Location() == af::PieceLocation::Crucible && !IsActiveMoldOnBench()) {
			const int req = RequiredMoldIndex();
			if (req != 0) {
				DrawDiegeticCue(dl, ShelfMoldPos(req) + Vec3{ 0.0, -2.0, 2.0 }, ActiveMoldLabel(), Ui::kGold, false);
			}
		} else if (g_phase == Phase::Forging && g_sim.CurrentStage() == af::Stage::FinishVise &&
		           g_sim.Location() == af::PieceLocation::Quench && UsesBenchFinish()) {
			DrawDiegeticCue(dl, VisePieceCenter() + Vec3{ 0.0, 0.0, 2.5 }, "Bancada", Ui::kGold, false);
		}

		// 4. Alvo ATIVO de martelada na bigorna (sem carry-hand 2D em nenhum outro objeto!)
		if (g_phase == Phase::Forging && g_sim.CurrentStage() == af::Stage::ShapeMetal &&
		    g_sim.Location() == af::PieceLocation::Anvil && g_sim.MetalHotEnough() &&
		    g_hold != Hold::Piece && g_handTool == HandTool::Hammer) {
			float     sx = 0.0f, sy = 0.0f, rPx = 0.0f;
			const int activeIdx = g_sim.ActiveTargetIndex();
			if (activeIdx >= 0 && activeIdx < g_sim.TargetCount() && ActiveStrikeTargetScreen(sx, sy, rPx)) {
				const auto& tg = g_sim.Target(activeIdx);
				const float pulse = 1.0f + 0.10f * std::sin(g_time * 6.5f);
				dl->AddCircle({ sx, sy }, rPx * pulse, IM_COL32(255, 224, 130, 245), 32, 2.5f);
				dl->AddCircleFilled({ sx, sy }, Ui::S(4.5f), IM_COL32(255, 245, 200, 235));

				if (g_sim.IsChargingHammer()) {
					const float bw = Ui::S(160);
					const float bh = Ui::S(14);
					const float bx = sx - bw * 0.5f;
					const float by = sy - rPx - Ui::S(38);
					DrawGauge(dl, bx, by - Ui::S(20), bw, bh, "Força", g_sim.HammerCharge(), tg.forceLo, tg.forceHi,
						IM_COL32(242, 162, 54, 245));
				}
			}
		}

		// 4b. Minigames TATEIS na Morsa (gestos reais com o mouse projetados direto sobre a peca 3D!)
		if (g_phase == Phase::Forging && g_sim.CurrentStage() == af::Stage::FinishVise &&
		    g_sim.Location() == af::PieceLocation::Vise && g_sim.ViseStepsDone() < g_sim.ViseStepsRequired()) {
			const auto& vstep = g_sim.CurrentViseStep();
			const auto  projVise = [](double lx, double ly, float& ox, float& oy) -> bool {
				return Scene::Project(ViseLocalToWorld(lx, ly), ox, oy);
			};

			switch (vstep.gesture) {
			case af::ViseGesture::Twist: {
				// Circulo de rosca ao redor do encaixe + arco dourado de progresso + guia girando
				float cx = 0.0f, cy = 0.0f;
				if (projVise(vstep.offsetX, vstep.offsetY, cx, cy)) {
					const int segs = 36;
					ImVec2    prev{};
					bool      hasPrev = false;
					const float prog = static_cast<float>(g_sim.ViseStepProgress());
					for (int i = 0; i <= segs; ++i) {
						const double a = (2.0 * kPi * i) / segs;
						float        px2 = 0.0f, py2 = 0.0f;
						if (projVise(vstep.offsetX + std::cos(a) * vstep.spanX, vstep.offsetY + std::sin(a) * vstep.spanY, px2, py2)) {
							if (hasPrev) {
								const bool filled = (static_cast<float>(i) / segs) <= prog;
								dl->AddLine(prev, { px2, py2 }, filled ? IM_COL32(255, 215, 95, 245) : IM_COL32(220, 200, 155, 110), filled ? 3.5f : 1.8f);
							}
							prev = { px2, py2 };
							hasPrev = true;
						}
					}
					dl->AddCircleFilled({ cx, cy }, Ui::S(5.0f), IM_COL32(255, 224, 130, 235));
					float gx2 = 0.0f, gy2 = 0.0f;
					if (projVise(g_sim.ViseGuideX(), g_sim.ViseGuideY(), gx2, gy2)) {
						dl->AddCircleFilled({ gx2, gy2 }, Ui::S(6.5f), IM_COL32(255, 240, 175, 245));
					}
				}
				break;
			}
			case af::ViseGesture::Wrap: {
				// As voltas de couro 3D reais crescem no cabo; apenas um ponto discreto indicando cima <-> baixo!
				float tx = 0.0f, ty = 0.0f;
				if (projVise(g_sim.ViseGuideX(), g_sim.ViseGuideY(), tx, ty)) {
					const float pulse = 1.0f + 0.12f * std::sin(g_time * 7.0f);
					dl->AddCircle({ tx, ty }, Ui::S(11.0f) * pulse, IM_COL32(242, 178, 102, 180), 24, 1.8f);
					dl->AddCircleFilled({ tx, ty }, Ui::S(3.5f), IM_COL32(255, 224, 165, 200));
				}
				break;
			}
			case af::ViseGesture::Sharpen:
			case af::ViseGesture::GrindWheel: {
				// ZERO linha azul 2D! Visual 100% diegetico olhando direto pra lamina + pedra/rebolo 3D + som + faiscas!
				break;
			}
			case af::ViseGesture::Polish: {
				// Sem circulo guia 2D: o jogador olha diretamente para a peca e o bloco polidor 3D!
				break;
			}
			case af::ViseGesture::Rivet: {
				// Pinos 3D reais estao cravados/saltados na peca; apenas um anel fino de ritmo sobre o pino 3D ativo!
				float gx2 = 0.0f, gy2 = 0.0f;
				if (projVise(g_sim.ViseGuideX(), g_sim.ViseGuideY(), gx2, gy2)) {
					const float maxR = Ui::S(34.0f);
					const float minR = Ui::S(7.0f);
					const float zoneOuter = maxR - (maxR - minR) * static_cast<float>(vstep.zoneLo);
					const float zoneInner = maxR - (maxR - minR) * static_cast<float>(vstep.zoneHi);
					const float curR = maxR - (maxR - minR) * static_cast<float>(Clamp(g_sim.ViseRingPhase(), 0.0, 1.05));
					const bool  inGreen = (g_sim.ViseRingPhase() >= vstep.zoneLo && g_sim.ViseRingPhase() <= vstep.zoneHi);

					dl->AddCircle({ gx2, gy2 }, zoneOuter, IM_COL32(98, 220, 132, 135), 28, 1.6f);
					dl->AddCircle({ gx2, gy2 }, zoneInner, IM_COL32(98, 220, 132, 135), 28, 1.6f);
					dl->AddCircle({ gx2, gy2 }, (std::max)(Ui::S(5.0f), curR),
						inGreen ? IM_COL32(125, 255, 155, 240) : IM_COL32(255, 212, 110, 195), 28, inGreen ? 2.6f : 1.8f);
				}
				break;
			}
			case af::ViseGesture::Tension: {
				const bool isHandleFit = (g_isIronDaggerProto && vstep.kind == af::ViseActionKind::Clamp);
				float sx0 = 0.0f, sy0 = 0.0f;
				float tx0 = 0.0f, ty0 = 0.0f;
				const bool hasStart = projVise(vstep.offsetX, vstep.offsetY, sx0, sy0);
				const bool hasTarget = projVise(vstep.spanX, vstep.spanY, tx0, ty0);
				if (!g_sim.ViseDragging()) {
					if (hasStart && hasTarget) {
						for (int k = 1; k <= 4; ++k) {
							const float f = static_cast<float>(k) / 5.0f;
							dl->AddCircleFilled({ sx0 + (tx0 - sx0) * f, sy0 + (ty0 - sy0) * f }, Ui::S(2.2f), IM_COL32(235, 206, 138, isHandleFit ? 110 : 135));
						}
					}
					if (hasStart) {
						const float pulse = 1.0f + 0.12f * std::sin(g_time * 6.5f);
						dl->AddCircle({ sx0, sy0 }, Ui::S(isHandleFit ? 13.0f : 15.0f) * pulse, IM_COL32(255, 222, 125, isHandleFit ? 200 : 240), 28, 2.2f);
						dl->AddCircleFilled({ sx0, sy0 }, Ui::S(4.0f), IM_COL32(255, 242, 185, 220));
					}
					if (hasTarget && !isHandleFit) {
						dl->AddCircle({ tx0, ty0 }, Ui::S(10.0f), IM_COL32(215, 195, 145, 125), 24, 1.5f);
					}
				} else if (hasTarget) {
					const double u = g_sim.ViseRingPhase();
					const bool   over = !isHandleFit && (u > 1.16);
					const bool   sweet = isHandleFit ? (u >= 0.85) : (u >= 0.78 && u <= 1.18);
					const float  pulse = over ? (1.0f + 0.18f * std::sin(g_time * 24.0f)) : (sweet ? (1.0f + 0.10f * std::sin(g_time * 10.0f)) : 1.0f);
					const ImU32  col = over ? IM_COL32(248, 72, 58, 250)
						: (sweet ? IM_COL32(118, 245, 145, 248) : IM_COL32(242, 196, 108, isHandleFit ? 140 : 205));
					dl->AddCircle({ tx0, ty0 }, Ui::S(sweet ? 14.0f : 11.0f) * pulse, col, 28, (sweet || over) ? 2.6f : 1.7f);
				}
				break;
			}
			case af::ViseGesture::TraceRim: {
				// Aro 360 graus ao redor do escudo: trilha circular preenchendo em dourado conforme o jogador contorna!
				const int   segs = 48;
				ImVec2      prev{};
				bool        hasPrev = false;
				const float prog = static_cast<float>(g_sim.ViseStepProgress());
				for (int i = 0; i <= segs; ++i) {
					const double a = (2.0 * kPi * i) / segs;
					float        px2 = 0.0f, py2 = 0.0f;
					if (projVise(vstep.offsetX + std::cos(a) * vstep.spanX, vstep.offsetY + std::sin(a) * vstep.spanY, px2, py2)) {
						if (hasPrev) {
							const bool filled = (static_cast<float>(i) / segs) <= prog;
							dl->AddLine(prev, { px2, py2 }, filled ? IM_COL32(255, 212, 92, 250) : IM_COL32(225, 200, 150, 120), filled ? 4.0f : 2.0f);
						}
						prev = { px2, py2 };
						hasPrev = true;
					}
				}
				float gx2 = 0.0f, gy2 = 0.0f;
				if (projVise(g_sim.ViseGuideX(), g_sim.ViseGuideY(), gx2, gy2)) {
					const float pulse = 1.0f + 0.14f * std::sin(g_time * 7.0f);
					dl->AddCircle({ gx2, gy2 }, Ui::S(13.0f) * pulse, IM_COL32(255, 224, 125, 248), 24, 2.5f);
					dl->AddCircleFilled({ gx2, gy2 }, Ui::S(5.0f), IM_COL32(255, 245, 200, 250));
				}
				break;
			}
			}
		}

		// 6. Toast curto
		if (g_toastTimer > 0.0f && !g_toastText.empty()) {
			const float alpha = std::clamp(g_toastTimer * 1.4f, 0.0f, 1.0f);
			Ui::TextC(dl, Ui::F.toast, w * 0.5f, h - Ui::S(142), Ui::Alpha(g_toastColor, alpha), g_toastText, 0.0f, 2.0f);
		}

		// 7. Cartao final (apenas Sucesso ou Falha)
		const float cw = Ui::S(520);
		const float ch = Ui::S(306 + (g_result.count > 4 ? 26 : 0));
		const float cx = w * 0.5f - cw * 0.5f;
		const float cy2 = h - ch - Ui::S(76);
		if (g_phase == Phase::Result) {
			Ui::MsgBox(dl, { cx, cy2 }, { cx + cw, cy2 + ch });

			const ImU32 titleCol = g_result.success ? IM_COL32(125, 228, 145, 255) : IM_COL32(235, 92, 78, 255);
			Ui::TextC(dl, Ui::F.toast, w * 0.5f, cy2 + Ui::S(20), titleCol,
				g_result.success ? "FORJA CONCLUÍDA" : "FORJA FALHOU");
			Ui::TextC(dl, Ui::F.sansSemi, w * 0.5f, cy2 + Ui::S(58), Ui::kGold, g_session.outputName);

			if (!g_result.success && g_result.failReason && *g_result.failReason) {
				Ui::TextC(dl, Ui::F.sans, w * 0.5f, cy2 + Ui::S(86), IM_COL32(240, 155, 145, 255), g_result.failReason);
			}

			Ui::FadeRule(dl, cx + Ui::S(28), cx + cw - Ui::S(28), cy2 + Ui::S(114));

			float ly = cy2 + Ui::S(128);
			for (int i = 0; i < g_result.count; ++i) {
				const auto& ln = g_result.lines[i];
				Ui::Text(dl, Ui::F.sans, { cx + Ui::S(36), ly }, Ui::kWhite, ln.label ? ln.label : "");
				const std::string v = ln.verdict ? ln.verdict : "";
				const float       vw = Ui::Measure(Ui::F.sansSemi, v, 0.0f);
				Ui::Text(dl, Ui::F.sansSemi, { cx + cw - Ui::S(36) - vw, ly }, Ui::kGrey, v);
				ly += Ui::S(26);
			}
		}

		// 8. Botao discreto de Cancelar ou Concluir
		if (g_phase == Phase::Forging) {
			const float bx = Ui::S(22);
			const float by = h - Ui::S(62);
			const float bw = Ui::S(390);
			const float bh = Ui::S(48);
			if (Ui::BeginArea("forge_btn_cancel", { bx, by }, { bw, bh })) {
				if (Ui::MenuButton("btn_cancel", "Cancelar Forja [ESC]", bx + bw * 0.5f, by + Ui::S(6), true)) {
					g_pendingCancel = true;
				}
			}
			ImGui::End();
			Ui::Text(dl, Ui::F.tiny, { bx + bw + Ui::S(24), by + Ui::S(18) }, Ui::kDim, "[A / D]  MOVER CÂMERA LATERALMENTE");
		} else if (g_phase == Phase::Result) {
			const float bw = Ui::S(260);
			const float bh = Ui::S(48);
			const float bx = w * 0.5f - bw * 0.5f;
			const float by = cy2 + ch - Ui::S(54);
			if (Ui::BeginArea("forge_btn_done", { bx, by }, { bw, bh })) {
				if (Ui::MenuButton("btn_done", "Concluir", w * 0.5f, by + Ui::S(6))) {
					g_pendingCloseConfirm = true;
				}
			}
			ImGui::End();
		}

		if (!Overlay::GameCursorShown()) {
			Ui::Cursor();
		}
	}
}
