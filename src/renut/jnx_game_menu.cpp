// JabulaniNX (2026-12-27): the base's in-game menu (app/src/game_menu.cpp, blur-nx, GPL-3.0) in this port.
//
// The base makes it in its executable (renut_app.h); this port's executable reaches it through the renderer's table
// (jnx_renut_exports.h), as the profiler window. Closed it asks for no ImGui frame (WantsFrame) and draws nothing.
// The rows are cut to the settings that act on this game (Rows below).
#include <filesystem>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <rex/cvar.h>
#include <rex/logging.h>

#include "game_menu.h"

REXCVAR_DEFINE_BOOL(jnx_game_menu, true, "JabulaniNX",
                    "The in-game menu (settings, achievements, controls), opened with input_menu_combo. false: not made")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

namespace {

using Setting = blur::GameMenuDialog::Setting;
using Choice = blur::GameMenuDialog::Choice;

std::unique_ptr<blur::GameMenuDialog> g_menu;

struct Texts {
  const char *cap, *handheld, *docked, *four_core;
};
// The game's three languages (data/loc/locale.big: eng_us, spa_mx, fre_fr).
constexpr Texts kEnglish = {
    "The most frames a second. Off, the recommended value: no limit.",
    "The size of the whole picture in handheld mode. 1280x720 is the default value: a smaller one, such as "
    "960x540, is less sharp and lightens the work. Applies when this menu closes.",
    "The size of the whole picture on the TV. 1280x720 is the default value: a smaller one, such as 960x540, "
    "is less sharp and lightens the work. Applies when this menu closes.",
    "Leave it on: the game uses the processor's four cores. Off, the game runs much slower. The change needs the game "
    "closed and started again from its HOME menu icon."};
constexpr Texts kSpanish = {
    "El máximo de fotogramas por segundo. No, el valor recomendado: sin límite.",
    "El tamaño de toda la imagen en modo portátil. 1280x720 es el valor por defecto: uno menor, como "
    "960x540, se ve menos nítido y aligera el trabajo. Se aplica al cerrar este menú.",
    "El tamaño de toda la imagen en la TV. 1280x720 es el valor por defecto: uno menor, como 960x540, se ve "
    "menos nítido y aligera el trabajo. Se aplica al cerrar este menú.",
    "Déjalo activado: el juego usa los cuatro núcleos del procesador. Desactivado, el juego va mucho más lento. Para "
    "que el cambio tenga efecto, cierra el juego y vuelve a abrirlo desde su icono del menú HOME."};
constexpr Texts kFrench = {
    "Le maximum d'images par seconde. Non, la valeur conseillée : sans limite.",
    "La taille de toute l'image en mode portable. 1280x720 est la valeur par défaut : plus petite, comme "
    "960x540, l'image est moins nette et le travail plus léger. Appliqué à la fermeture de ce menu.",
    "La taille de toute l'image sur la TV. 1280x720 est la valeur par défaut : plus petite, comme 960x540, "
    "l'image est moins nette et le travail plus léger. Appliqué à la fermeture de ce menu.",
    "Laissez-le activé : le jeu utilise les quatre cœurs du processeur. Désactivé, le jeu est bien plus lent. Pour que "
    "le changement prenne effet, fermez le jeu et relancez-le depuis son icône du menu HOME."};

// Only the choices named, in that order; the first is the default unless said otherwise.
void Keep(Setting& s, std::initializer_list<const char*> raws, int default_choice = 0) {
  std::vector<Choice> kept;
  for (const char* raw : raws)
    for (Choice& c : s.choices)
      if (c.raw == raw) {
        kept.push_back(std::move(c));
        break;
      }
  s.choices = std::move(kept);
  s.default_choice = default_choice;
}

void Heights(Setting& s, std::initializer_list<int> heights, const char* help) {
  s.choices.clear();
  for (const int h : heights) {
    const std::string lines = std::to_string(h);
    s.choices.push_back({std::to_string(h * 16 / 9) + "x" + lines, lines, lines});
  }
  s.default_choice = 0;
  s.help = help;
}

// Left out, because they do nothing here: SMAA / FXAA (they run after a composite shader this game does not have),
// the upscaling filters and dynamic resolution (the whole game is drawn at one size, jnx_display_at_render_height),
// MSAA (not seen to act). Left out, because it would turn A and B round in the menus: the Xbox layout
// (jnx_menu_confirm_a counts on it). The profiler window has no row.
void Rows(std::vector<Setting>& rows, int language_row, const std::string&) {
  const Texts& t = language_row == 4 ? kSpanish : language_row == 1 ? kFrench : kEnglish;
  std::vector<Setting> ours;
  for (const char* key : {"language", "frame_cap", "banjo_renut_render_height_handheld",
                          "banjo_renut_render_height_docked", "ssasr_brightness", "input_rumble", "four_core_mode",
                          "input_menu_combo", "menu_color", "menu_background_opacity"}) {
    for (Setting& s : rows) {
      if (s.key != key) continue;
      if (s.key == "language") {
        Keep(s, {"System", "English", "Spanish", "French"});
      } else if (s.key == "frame_cap") {
        Keep(s, {"Off", "30", "35", "40", "45", "50", "55", "60"});
        s.help = t.cap;
      } else if (s.key == "banjo_renut_render_height_handheld") {
        Heights(s, {540, 576, 612, 648, 684, 720}, t.handheld);
      } else if (s.key == "banjo_renut_render_height_docked") {
        Heights(s, {540, 720, 900, 1080}, t.docked);
      } else if (s.key == "four_core_mode") {
        // On by default (the owner, 2026-12-27: the option stays). The SDK writes or removes the NPDM of this game's own
        // forwarder only (threading_switch.cpp, ForwarderNpdm).
        s.help = t.four_core;
      } else if (s.key == "input_menu_combo") {
        // Not both sticks: they were the profiler window's (jnx_overlay_combo).
        Keep(s, {"L+R+MINUS", "A+B+X+Y+L+R", "ZL+ZR+MINUS"});
      }
      ours.push_back(std::move(s));
      break;
    }
  }
  rows = std::move(ours);
}

}  // namespace

void JnxConfigureFonts(ImFontAtlas* atlas) {
  if (REXCVAR_GET(jnx_game_menu)) blur::AddGameMenuFonts(atlas);
}

void JnxCreateGameMenu(rex::ui::ImGuiDrawer* drawer, const std::filesystem::path& config_path,
                       rex::Runtime* (*runtime)(void*), rex::ui::ImmediateDrawer* (*immediate_drawer)(void*),
                       void* user) {
  if (!drawer || g_menu || !REXCVAR_GET(jnx_game_menu)) return;
  blur::SetGameMenuRows(&Rows);
  g_menu = std::make_unique<blur::GameMenuDialog>(
      drawer, config_path, [runtime, user] { return runtime(user); },
      [immediate_drawer, user] { return immediate_drawer(user); });
  REXLOG_INFO("[game menu] ready ({})", rex::cvar::GetFlagByName("input_menu_combo"));
}

// While the SDK's ImGuiDrawer still exists (the base's port 269).
void JnxDestroyGameMenu() { g_menu.reset(); }
