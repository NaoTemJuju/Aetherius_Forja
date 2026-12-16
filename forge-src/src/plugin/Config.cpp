// AETHERIUS - FORJA: Leitura e escrita de Data\SKSE\Plugins\AetheriusForja.ini
#include "Config.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <windows.h>

namespace Config
{
	namespace
	{
		const char* kPath = "Data\\SKSE\\Plugins\\AetheriusForja.ini";
		Values      g_values{};

		bool ReadBool(const char* a_sec, const char* a_key, bool a_def)
		{
			return ::GetPrivateProfileIntA(a_sec, a_key, a_def ? 1 : 0, kPath) != 0;
		}

		float ReadFloat(const char* a_sec, const char* a_key, float a_def, float a_lo, float a_hi)
		{
			char buf[64]{};
			::GetPrivateProfileStringA(a_sec, a_key, "", buf, sizeof(buf), kPath);
			if (!buf[0]) {
				return a_def;
			}
			char*       end = nullptr;
			const float v = std::strtof(buf, &end);
			if (end == buf) {
				return a_def;
			}
			return std::clamp(v, a_lo, a_hi);
		}
	}

	const Values& Get() { return g_values; }
	Values&       Edit() { return g_values; }

	void Load()
	{
		Values v{};
		if (std::filesystem::exists(kPath)) {
			v.aetheriusMode = ReadBool("Aetherius", "Enabled", v.aetheriusMode);
			v.enabled = ReadBool("General", "Enabled", v.enabled);

			v.tiltDeg = ReadFloat("Forge", "TiltDegrees", v.tiltDeg, 25.0f, 75.0f);
			v.zoom = ReadFloat("Forge", "Zoom", v.zoom, 0.6f, 1.8f);

			v.mouseSpeed = ReadFloat("Play", "MouseSpeed", v.mouseSpeed, 0.3f, 2.5f);
			v.uiScale = ReadFloat("Play", "UiScale", v.uiScale, 0.65f, 1.6f);
			v.sound = ReadBool("Play", "Sound", v.sound);
			v.volume = ReadFloat("Play", "Volume", v.volume, 0.0f, 1.5f);
			v.ambience = ReadFloat("Play", "Ambience", v.ambience, 0.0f, 1.5f);
			v.effectsVolume = ReadFloat("Play", "EffectsVolume", v.effectsVolume, 0.0f, 1.5f);
			v.hints = ReadBool("Play", "Hints", v.hints);

			v.debugOverlay = ReadBool("Debug", "Overlay", v.debugOverlay);
			v.logInput = ReadBool("Debug", "LogInput", v.logInput);

			for (const char* name : kSoundNames) {
				const float lvl = ReadFloat("Sounds", name, -1.0f, 0.0f, 2.0f);
				if (lvl >= 0.0f) {
					v.soundLevels[name] = lvl;
				}
			}
		}
		g_values = std::move(v);
		spdlog::info("[Config] Carregado (aetheriusMode={}, enabled={}, tilt={:.1f}, zoom={:.2f})",
			g_values.aetheriusMode, g_values.enabled, g_values.tiltDeg, g_values.zoom);
	}

	void Save()
	{
		std::error_code ec;
		std::filesystem::create_directories(std::filesystem::path(kPath).parent_path(), ec);
		std::ofstream f(kPath, std::ios::trunc);
		if (!f) {
			return;
		}
		f << "; AETHERIUS - FORJA: Configuracao do plugin SKSE\n\n"
		  << "[Aetherius]\n"
		  << "Enabled = " << (g_values.aetheriusMode ? 1 : 0) << "\n\n"
		  << "[General]\n"
		  << "Enabled = " << (g_values.enabled ? 1 : 0) << "\n"
		  << "Language = PORTUGUESE\n\n"
		  << "[Forge]\n"
		  << "TiltDegrees = " << g_values.tiltDeg << "\n"
		  << "Zoom = " << g_values.zoom << "\n\n"
		  << "[Play]\n"
		  << "MouseSpeed = " << g_values.mouseSpeed << "\n"
		  << "UiScale = " << g_values.uiScale << "\n"
		  << "Sound = " << (g_values.sound ? 1 : 0) << "\n"
		  << "Volume = " << g_values.volume << "\n"
		  << "Ambience = " << g_values.ambience << "\n"
		  << "EffectsVolume = " << g_values.effectsVolume << "\n"
		  << "Hints = " << (g_values.hints ? 1 : 0) << "\n\n"
		  << "[Debug]\n"
		  << "Overlay = " << (g_values.debugOverlay ? 1 : 0) << "\n"
		  << "LogInput = " << (g_values.logInput ? 1 : 0) << "\n";
	}
}
