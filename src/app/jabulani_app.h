// JabulaniNX: the ReXGlue application. The recompiled launcher (default.xex) is the entry point; it loads the
// recompiled game DLL (fifadllzf.xex -> jabulani_fifadllzf) through XexLoadImage, which the runtime maps to the
// module registry the code generator writes (generated/launcher/module_registry.cpp).
#pragma once

#include <rex/cvar.h>
#include <rex/rex_app.h>

class JabulaniApp : public rex::ReXApp {
 public:
  using rex::ReXApp::ReXApp;

  static std::unique_ptr<rex::ui::WindowedApp> Create(rex::ui::WindowedAppContext& ctx) {
    return std::unique_ptr<JabulaniApp>(new JabulaniApp(ctx, "jabulaninx", PPCImageConfig));
  }

  // The game's own settings, before the runtime reads them.
  void OnPreSetup(rex::RuntimeConfig& config) override {
    (void)config;
    // The save system passes the profile's XUID as a 64-bit argument (sub_8319C5D0: ld r3,80(r1), then the call to
    // XamContentAggregateCreateEnumerator at 0x8319C670). With the base's default (the low word only) it lists
    // 00000000BABEBABE instead of B13EBABEBABEBABE, never sees the WCSettings save it just wrote, and stops on
    // "Checking your history" at the profile setup (PC run, 2026-12-16; the PC port's NOTES.md, rounds 28-29).
    rex::cvar::SetFlagByName("kernel_u64_args_whole", "true");
  }
};
