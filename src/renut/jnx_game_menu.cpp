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
#include "game_menu_pages.h"

REXCVAR_DEFINE_BOOL(jnx_game_menu, true, "JabulaniNX",
                    "The in-game menu (settings, achievements, controls), opened with input_menu_combo. false: not made")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

namespace {

using Setting = blur::GameMenuDialog::Setting;
using Choice = blur::GameMenuDialog::Choice;

std::unique_ptr<blur::GameMenuDialog> g_menu;

struct Texts {
  const char *cap, *handheld, *docked, *four_core;
  // 0.9.99: anti-aliasing, upscaling, dynamic resolution.
  const char *aa, *upscaler_name, *upscaler, *off, *nearest, *bilinear, *mako_sharp, *dyn_handheld, *dyn_docked, *msaa;
};
// The game's three languages (data/loc/locale.big: eng_us, spa_mx, fre_fr).
constexpr Texts kEnglish = {
    "The most frames a second. Off, the recommended value: no limit.",
    "The size of the whole picture in handheld mode. 1280x720 is the default value: a smaller one, such as "
    "960x540, is less sharp and lightens the work. Applies when this menu closes.",
    "The size of the whole picture on the TV. 1280x720 is the default value: a smaller one, such as 960x540, "
    "is less sharp and lightens the work. Applies when this menu closes.",
    "Leave it on: the game uses the processor's four cores. Off, the game runs much slower. The change needs the game "
    "closed and started again from its HOME menu icon.",
    "Smooths the jagged edges of the whole picture, texts included. FXAA is the lightest and softens the picture a "
    "little; SMAA keeps it sharper and costs more. Off is the default value.",
    "Upscaling",
    "How a picture smaller than the screen is enlarged to 1280x720 (handheld) or 1920x1080 (TV). Off, the default value: "
    "the console does it, at no cost. Nearest: hard pixels. Bilinear: soft. FSR 1 and MAKO: sharper, and heavier. It does "
    "nothing where the resolution is already the screen's.",
    "Off", "Nearest", "Bilinear",
    "How much MAKO sharpens the picture. Only acts with MAKO chosen above.",
    "In handheld mode, draws between 960x540 and 1280x720: fewer pixels when the graphics chip falls behind, more when it "
    "has room. It replaces the handheld resolution above. A change of size can be felt as a short hitch. On is the "
    "default value: it gives the most frames a second.",
    "On the TV, draws between 1280x720 and 1920x1080: fewer pixels when the graphics chip falls behind, more when it has "
    "room. It replaces the TV resolution above. A change of size can be felt as a short hitch. Off is the default value.",
    "Smooths the edges of the 3D objects the game itself marks, not its texts. 4x is smoother than 2x and weighs more on the "
    "graphics chip, most of all when the teams walk out. Off is the default value."};
constexpr Texts kSpanish = {
    "El máximo de fotogramas por segundo. No, el valor recomendado: sin límite.",
    "El tamaño de toda la imagen en modo portátil. 1280x720 es el valor por defecto: uno menor, como "
    "960x540, se ve menos nítido y aligera el trabajo. Se aplica al cerrar este menú.",
    "El tamaño de toda la imagen en la TV. 1280x720 es el valor por defecto: uno menor, como 960x540, se ve "
    "menos nítido y aligera el trabajo. Se aplica al cerrar este menú.",
    "Déjalo activado: el juego usa los cuatro núcleos del procesador. Desactivado, el juego va mucho más lento. Para "
    "que el cambio tenga efecto, cierra el juego y vuelve a abrirlo desde su icono del menú HOME.",
    "Suaviza los bordes dentados de toda la imagen, textos incluidos. FXAA es el más ligero y ablanda un poco la imagen; "
    "SMAA la deja más nítida y cuesta más. No es el valor por defecto.",
    "Escalado",
    "Cómo se agranda a 1280x720 (portátil) o 1920x1080 (TV) una imagen menor que la pantalla. No, el valor por defecto: "
    "lo hace la consola, sin coste. Vecino más cercano: píxeles duros. Bilineal: suave. FSR 1 y MAKO: más nítidos y más "
    "pesados. No hace nada si la resolución ya es la de la pantalla.",
    "No", "Vecino más cercano", "Bilineal",
    "Cuánto realza MAKO la nitidez. Solo actúa con MAKO elegido arriba.",
    "En modo portátil, dibuja entre 960x540 y 1280x720: menos píxeles cuando el chip gráfico no llega, más cuando le "
    "sobra. Sustituye a la resolución portátil de arriba. Un cambio de tamaño puede notarse como un tirón breve. Sí es "
    "el valor por defecto: es lo que da más fotogramas por segundo.",
    "En la TV, dibuja entre 1280x720 y 1920x1080: menos píxeles cuando el chip gráfico no llega, más cuando le sobra. "
    "Sustituye a la resolución de TV de arriba. Un cambio de tamaño puede notarse como un tirón breve. No es el valor "
    "por defecto.",
    "Suaviza los bordes de los objetos 3D que marca el propio juego, sin tocar los textos. 4x suaviza más que 2x y carga más "
    "el chip gráfico, sobre todo en la salida de los equipos. No es el valor por defecto."};
constexpr Texts kFrench = {
    "Le maximum d'images par seconde. Non, la valeur conseillée : sans limite.",
    "La taille de toute l'image en mode portable. 1280x720 est la valeur par défaut : plus petite, comme "
    "960x540, l'image est moins nette et le travail plus léger. Appliqué à la fermeture de ce menu.",
    "La taille de toute l'image sur la TV. 1280x720 est la valeur par défaut : plus petite, comme 960x540, "
    "l'image est moins nette et le travail plus léger. Appliqué à la fermeture de ce menu.",
    "Laissez-le activé : le jeu utilise les quatre cœurs du processeur. Désactivé, le jeu est bien plus lent. Pour que "
    "le changement prenne effet, fermez le jeu et relancez-le depuis son icône du menu HOME.",
    "Lisse les bords en escalier de toute l'image, textes compris. FXAA est le plus léger et adoucit un peu l'image ; SMAA "
    "la garde plus nette et coûte plus. Non est la valeur par défaut.",
    "Mise à l'échelle",
    "Comment une image plus petite que l'écran est agrandie en 1280x720 (portable) ou 1920x1080 (TV). Non, la valeur par "
    "défaut : la console s'en charge, sans coût. Plus proche voisin : pixels durs. Bilinéaire : doux. FSR 1 et MAKO : plus "
    "nets et plus lourds. Sans effet si la résolution est déjà celle de l'écran.",
    "Non", "Plus proche voisin", "Bilinéaire",
    "La netteté ajoutée par MAKO. N'agit que si MAKO est choisi ci-dessus.",
    "En mode portable, dessine entre 960x540 et 1280x720 : moins de pixels quand la puce graphique ne suit pas, plus quand "
    "elle a de la marge. Remplace la résolution portable ci-dessus. Un changement de taille peut causer un bref à-coup. Oui "
    "est la valeur par défaut : c'est ce qui donne le plus d'images par seconde.",
    "Sur la TV, dessine entre 1280x720 et 1920x1080 : moins de pixels quand la puce graphique ne suit pas, plus quand elle "
    "a de la marge. Remplace la résolution TV ci-dessus. Un changement de taille peut causer un bref à-coup. Non est la "
    "valeur par défaut.",
    "Lisse les bords des objets 3D que le jeu lui-même désigne, sans toucher aux textes. 4x lisse plus que 2x et charge plus "
    "la puce graphique, surtout à l'entrée des équipes. Non est la valeur par défaut."};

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

// 0.9.99: who scales the picture to the screen (jnx_upscaler, our own key: the base's filter row has no "off").
Setting UpscalerRow(const Texts& t, const Setting& like) {
  Setting s;
  s.label = t.upscaler_name;
  s.key = "jnx_upscaler";
  s.help = t.upscaler;
  s.always_in_file = false;
  s.choices = {{t.off, "-1", "-1"}, {t.nearest, "3", "3"}, {t.bilinear, "0", "0"}, {"FSR 1", "2", "2"}, {"MAKO", "6", "6"}};
  s.default_choice = 0;
  // Docked it changes the size of the output: taken as the resolutions are.
  s.heavy = like.heavy;
  s.apply_on_close = like.apply_on_close;
  s.page = blur::kPageResolution;
  return s;
}

// The base's anti-aliasing rows act here since 0.9.99 (on the finished picture: render/draw.cpp, JnxPictureResolveLocked), with the
// two kinds tried; its dynamic resolution rows too. MSAA acts on the targets the game
// marks (seen on the console, 2026-12-31). Left out: TAA and CMAA2 (they need the scene before the
// HUD). Left out, because it would turn A and B round in the menus: the Xbox layout
// (jnx_menu_confirm_a counts on it). The profiler window has no row.
void Rows(std::vector<Setting>& rows, int language_row, const std::string&) {
  const Texts& t = language_row == 4 ? kSpanish : language_row == 1 ? kFrench : kEnglish;
  std::vector<Setting> ours;
  for (const char* key : {"language", "frame_cap", "banjo_renut_render_height_handheld",
                          "banjo_renut_render_height_docked", "banjo_renut_dynamic_resolution_handheld",
                          "banjo_renut_dynamic_resolution_docked", "banjo_renut_upscale_filter", "renut_mako_sharpness",
                          "renut_aa_handheld", "renut_aa_docked", "msaa_level", "msaa_level_handheld",
                          "msaa_level_docked", "ssasr_brightness", "input_rumble", "four_core_mode",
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
      } else if (s.key == "banjo_renut_upscale_filter") {
        // (the base's row is where ours goes; the height's row is taken already: ours[0..] has it)
        const Setting* height = nullptr;
        for (const Setting& o : ours)
          if (o.key == "banjo_renut_render_height_handheld") height = &o;
        if (height && rex::cvar::GetFlagInfo("jnx_upscaler")) ours.push_back(UpscalerRow(t, *height));
        break;
      } else if (s.key == "renut_mako_sharpness") {
        s.help = t.mako_sharp;
      } else if (s.key == "renut_aa_handheld" || s.key == "renut_aa_docked") {
        Keep(s, {"Off", "FXAA", "SMAA"});
        s.help = t.aa;
      } else if (s.key.starts_with("msaa_level")) {  // one row, or one a mode (MsaaPerMode)
        Keep(s, {"1", "2", "4"});
        s.help = t.msaa;
      } else if (s.key == "banjo_renut_dynamic_resolution_handheld" || s.key == "banjo_renut_dynamic_resolution_docked") {
        // Handheld on by default (the owner, 2026-12-31: the option with the most FPS); docked off: not measured.
        Keep(s, {"false", "true"}, s.key == "banjo_renut_dynamic_resolution_handheld" ? 1 : 0);
        s.help = s.key == "banjo_renut_dynamic_resolution_docked" ? t.dyn_docked : t.dyn_handheld;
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
