// AETHERIUS - FORJA: Controlador da bancada 3D, animações, som e HUD ImGui
#pragma once

#include "AetheriusForgeBridge.h"

namespace Forge
{
	void OnDataLoaded();
	void OnGameLoaded();
	void StartAetheriusSession(const AetheriusForgeBridge::Session& a_session);
	void CancelAetheriusSession(const char* a_reason);
	void Tick(float a_dt);
	void Abort();
	void SetupUi(float a_screenH);
	void DrawUi();
}
