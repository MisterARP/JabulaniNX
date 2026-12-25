// JabulaniNX: the application's own switches (jnx_app_switches.cpp).
#pragma once

namespace jnx::app {
// jnx_analisis: turns the measurements on; call once the config is loaded and before logging starts (OnPostConfig).
void ApplyAnalysisSwitch();
// jnx_gpu_boost: the official handheld 460.8 MHz GPU profile (nothing when docked or off).
void StartGpuBoost();
void StopGpuBoost();
}  // namespace jnx::app
