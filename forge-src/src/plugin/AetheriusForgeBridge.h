// AETHERIUS - FORJA: Ponte SKSE ModCallbackEvent <-> SkyMP Client (AetheriusUI_Northstar)
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "../sim/ForgeSim.h"

namespace AetheriusForgeBridge
{
	struct MaterialRef
	{
		std::string   plugin;
		std::uint32_t localFormId = 0;
		std::string   name;
		int           count = 1;
	};

	struct Session
	{
		std::string              sessionId;
		std::string              token;
		std::string              recipeId;
		std::string              outputName;
		std::string              outputPlugin;
		std::uint32_t            outputLocalFormId = 0;
		std::string              rank = "novice";
		int                      rankTier = 1;  // 1..5
		std::string              category = "weapons";
		std::string              craftingProfile = "small";  // "small" | "large"
		std::string              materialFamily = "iron";
		bool                     forgeAlreadyHeated = false;
		std::uint32_t            seed = 0;
		std::vector<MaterialRef> inputs;
	};

	void Register();

	// Envia apenas resultado binário (Success / Failed) ou Cancelled para o cliente SkyMP -> servidor.
	void SendResult(
		const Session&     a_session,
		bool               a_completed,
		bool               a_cancelled,
		bool               a_forgeHeated,
		const af::Result&  a_result,
		std::int64_t       a_elapsedMs,
		const std::string& a_cancelReason = "");
}
