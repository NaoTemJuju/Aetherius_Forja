// AETHERIUS - FORJA: Configuração do plugin (Data\SKSE\Plugins\AetheriusForja.ini)
#pragma once

#include <map>
#include <string>

namespace Config
{
	inline constexpr const char* kSoundNames[] = {
		"bellows", "coal", "ignite", "hammer_hot", "hammer_cold",
		"tongs", "quench", "crack", "loop_flame", "loop_quench",
		"done", "fizzle"
	};

	struct Values
	{
		bool  enabled = true;
		bool  aetheriusMode = true;  // Controlado via eventos SkyMP (sem pausar o jogo no multiplayer)

		// Câmera da bancada 3D
		float tiltDeg = 42.0f;
		float zoom = 1.0f;

		// Controles e áudio
		float mouseSpeed = 1.0f;
		float uiScale = 1.0f;
		bool  sound = true;
		float volume = 0.65f;
		float ambience = 0.22f;
		float effectsVolume = 0.8f;
		static constexpr float kSoundDefault = 0.85f;
		std::map<std::string, float> soundLevels;
		bool  hints = true;

		// Diagnóstico
		bool debugOverlay = false;
		bool logInput = false;
	};

	const Values& Get();
	Values&       Edit();
	void          Load();
	void          Save();
}
