// AETHERIUS - FORJA: Ponte SKSE ModCallbackEvent <-> SkyMP Client (AetheriusUI_Northstar)
#include "AetheriusForgeBridge.h"

#include "Forge.h"

#include <algorithm>
#include <nlohmann/json.hpp>

namespace AetheriusForgeBridge
{
	namespace
	{
		using Json = nlohmann::json;

		constexpr std::string_view kStartEvent  = "AetheriusForge.StartMinigame";
		constexpr std::string_view kCancelEvent = "AetheriusForge.CancelMinigame";
		constexpr const char*      kResultEvent = "AetheriusForge.MinigameResult";

		int RankToTier(const std::string& a_rank, int a_fallback)
		{
			if (a_rank == "novice") return 1;
			if (a_rank == "apprentice") return 2;
			if (a_rank == "adept") return 3;
			if (a_rank == "expert" || a_rank == "specialist") return 4;
			if (a_rank == "master") return 5;
			return std::clamp(a_fallback, 1, 5);
		}

		class MinigameEventSink final : public RE::BSTEventSink<SKSE::ModCallbackEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(
				const SKSE::ModCallbackEvent* a_event,
				RE::BSTEventSource<SKSE::ModCallbackEvent>*) override
			{
				if (!a_event) {
					return RE::BSEventNotifyControl::kContinue;
				}
				const std::string_view evName = a_event->eventName.c_str() ? a_event->eventName.c_str() : "";
				if (evName == kCancelEvent) {
					const std::string reason = (a_event->strArg.c_str() && *a_event->strArg.c_str())
						? a_event->strArg.c_str()
						: "cancelled_by_client";
					if (auto* tasks = SKSE::GetTaskInterface()) {
						tasks->AddTask([reason]() {
							Forge::CancelAetheriusSession(reason.c_str());
						});
					}
					return RE::BSEventNotifyControl::kContinue;
				}
				if (evName != kStartEvent) {
					return RE::BSEventNotifyControl::kContinue;
				}

				const char* raw = a_event->strArg.c_str();
				auto        parsed = Json::parse(raw ? raw : "", nullptr, false);
				if (parsed.is_discarded() || !parsed.is_object()) {
					spdlog::warn("[AetheriusForgeBridge] Payload JSON invalido em {}", kStartEvent);
					return RE::BSEventNotifyControl::kContinue;
				}

				Session s;
				s.sessionId          = parsed.value("sessionId", "");
				s.token              = parsed.value("token", "");
				s.recipeId           = parsed.value("recipeId", "");
				s.outputName         = parsed.value("outputName", "Peça Forjada");
				s.outputPlugin       = parsed.value("outputPlugin", "");
				s.outputLocalFormId  = parsed.value("outputLocalFormId", std::uint32_t{ 0 });
				s.rank               = parsed.value("rank", "novice");
				s.rankTier           = RankToTier(s.rank, parsed.value("rankTier", 1));
				s.category           = parsed.value("category", "weapons");
				s.craftingProfile    = parsed.value("craftingProfile", "small");
				s.materialFamily     = parsed.value("materialFamily", "iron");
				s.forgeAlreadyHeated = parsed.value("forgeAlreadyHeated", false);
				s.seed               = parsed.value("seed", std::uint32_t{ 0 });

				if (parsed.contains("inputs") && parsed["inputs"].is_array()) {
					for (const auto& item : parsed["inputs"]) {
						if (!item.is_object()) {
							continue;
						}
						MaterialRef ref;
						ref.plugin      = item.value("plugin", "");
						ref.localFormId = item.value("localFormId", std::uint32_t{ 0 });
						ref.name        = item.value("name", "Material");
						ref.count       = (std::max)(1, item.value("count", 1));
						s.inputs.push_back(std::move(ref));
					}
				}

				if (s.sessionId.empty() || s.recipeId.empty()) {
					spdlog::warn("[AetheriusForgeBridge] Sessao incompleta: id='{}', recipeId='{}'", s.sessionId, s.recipeId);
					return RE::BSEventNotifyControl::kContinue;
				}

				spdlog::info("[AetheriusForgeBridge] Iniciando sessao {} ('{}', recipe={}, rank={}, profile={}, heated={})",
					s.sessionId, s.outputName, s.recipeId, s.rank, s.craftingProfile, s.forgeAlreadyHeated);

				if (auto* tasks = SKSE::GetTaskInterface()) {
					tasks->AddTask([session = std::move(s)]() {
						Forge::StartAetheriusSession(session);
					});
				}
				return RE::BSEventNotifyControl::kContinue;
			}
		};

		MinigameEventSink g_sink;
		bool              g_registered = false;
	}

	void Register()
	{
		if (g_registered) {
			return;
		}
		if (auto* src = SKSE::GetModCallbackEventSource()) {
			src->AddEventSink(&g_sink);
			g_registered = true;
			spdlog::info("[AetheriusForgeBridge] Listener ModEvent registrado ({}, {})", kStartEvent, kCancelEvent);
		} else {
			spdlog::error("[AetheriusForgeBridge] ModCallbackEventSource indisponivel!");
		}
	}

	void SendResult(
		const Session&     a_session,
		bool               a_completed,
		bool               a_cancelled,
		bool               a_forgeHeated,
		const af::Result&  a_result,
		std::int64_t       a_elapsedMs,
		const std::string& a_cancelReason)
	{
		auto* src = SKSE::GetModCallbackEventSource();
		if (!src) {
			spdlog::error("[AetheriusForgeBridge] Nao foi possivel enviar {}: source nulo", kResultEvent);
			return;
		}

		const bool        ok = a_completed && !a_cancelled && a_result.success;
		const std::string outcome = a_cancelled ? "Cancelled" : (ok ? "Success" : "Failed");

		Json out;
		out["sessionId"]   = a_session.sessionId;
		out["token"]       = a_session.token;
		out["recipeId"]    = a_session.recipeId;
		out["completed"]   = a_completed;
		out["cancelled"]   = a_cancelled;
		out["outcome"]     = outcome;
		out["success"]     = ok;
		out["forgeHeated"] = a_forgeHeated;
		out["elapsedMs"]   = a_elapsedMs;
		if (!a_cancelReason.empty()) {
			out["reason"] = a_cancelReason;
		} else if (!ok && a_result.failReason && *a_result.failReason) {
			out["reason"] = a_result.failReason;
		}

		Json lines = Json::array();
		for (int i = 0; i < a_result.count; ++i) {
			lines.push_back({
				{ "label", a_result.lines[i].label ? a_result.lines[i].label : "" },
				{ "verdict", a_result.lines[i].verdict ? a_result.lines[i].verdict : "" },
				{ "score", a_result.lines[i].score }
			});
		}
		out["lines"] = std::move(lines);

		const std::string      payload = out.dump();
		SKSE::ModCallbackEvent ev{};
		ev.eventName = kResultEvent;
		ev.strArg    = payload.c_str();
		ev.numArg    = ok ? 1.0f : 0.0f;
		ev.sender    = RE::PlayerCharacter::GetSingleton();
		src->SendEvent(&ev);

		spdlog::info("[AetheriusForgeBridge] {} enviado (session={}, outcome={}, heated={}, elapsed={}ms)",
			kResultEvent, a_session.sessionId, outcome, a_forgeHeated, a_elapsedMs);
	}
}
