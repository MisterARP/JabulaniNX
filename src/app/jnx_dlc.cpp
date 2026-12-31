// JabulaniNX 0.9.9: the player's own DLC packages and squads file, from the "dlc" folder next to the executable
// (sdmc:/switch/jabulaninx/dlc). Neither is part of the port: each player copies their own.
//
// - Xbox Live packages of this game (LIVE / PIRS, content type 2): read in place, nothing unpacked, as the reNut base's
//   installer does (app/src/renut_engine/dlc_install.cpp, GPL-3.0; credit reNut and rr6-nx). The only file written is
//   the small header the content manager lists the package from. The game does the rest: at every start it asks for
//   type 2 content, reads dlc/info.dlc and dlc/dlc.toc and mounts the package.
// - A squads save ("Squads0 20100612123506", the Xbox 360's CON package or the bare file inside it): copied once, as a
//   NEW save in a free squads slot. The saves that are there are never written, renamed or deleted. If all ten slots
//   are used, nothing is copied.
//
// How the game keeps squads (read in the game's code): the package and the file inside it are both named
// "Squads<slot> <yyyymmddhhmmss>", slots 0 to 9, and the slot is read back from the display name: the disc's own text
// SaveDisplay_Squads in the current language, a space and slot + 1. A display name in another language is not listed.
//
// Any failure is logged and the game starts as if the file were not there.
#include "jnx_dlc.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <span>
#include <string>
#include <system_error>
#include <vector>

#include <fmt/format.h>

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/filesystem/devices/stfs_container_device.h>
#include <rex/filesystem/entry.h>
#include <rex/filesystem/file.h>
#include <rex/logging.h>
#include <rex/runtime.h>
#include <rex/string.h>
#include <rex/system/kernel_state.h>
#include <rex/system/xam/content_device.h>
#include <rex/system/xam/content_manager.h>
#include <rex/system/xam/user_profile.h>

REXCVAR_DEFINE_BOOL(jnx_dlc, true, "JabulaniNX", "DLC packages and squads files are taken from the DLC folder")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);
REXCVAR_DEFINE_STRING(jnx_dlc_folder, "dlc", "JabulaniNX",
                      "Folder of the player's own DLC packages and squads file, relative to the executable's folder")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);
REXCVAR_DEFINE_BOOL(jnx_squads_import, true, "JabulaniNX",
                    "A squads file in the DLC folder is copied once into a free squads slot (no save is replaced)")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);
REXCVAR_DECLARE(uint32_t, user_language);

namespace jnx::dlc {
namespace {

namespace fs = std::filesystem;
using rex::X_RESULT;  // named by the X_ERROR_ and X_STATUS_ macros
using rex::X_STATUS;
using rex::system::XContentType;
using rex::system::xam::ContentManager;
using rex::system::xam::XCONTENT_AGGREGATE_DATA;

constexpr uint32_t kTitleId = 0x454108E4;
constexpr uint32_t kSquadSlots = 10;
constexpr char kSquadsPrefix[] = "Squads";
constexpr char kSquadsMagic[] = "SaveType_Squads";  // the start of a squads save, with its final zero
constexpr uintmax_t kSquadsBytes = 1646116;         // every squads save of this game
constexpr char kImportedList[] = "jnx_squads_imported.txt";

uint32_t LoadBe32(const uint8_t* p) {
  return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3];
}

struct PackageInfo {
  uint32_t content_type = 0;
  uint32_t title_id = 0;
};

// The start of an Xbox 360 package (big-endian): the magic, 0x344 the content type, 0x360 the title.
bool ReadPackageInfo(const fs::path& path, PackageInfo& out) {
  std::ifstream f(path, std::ios::binary);
  std::array<uint8_t, 0x400> h{};
  if (!f.read(reinterpret_cast<char*>(h.data()), h.size())) return false;
  if (std::memcmp(h.data(), "LIVE", 4) && std::memcmp(h.data(), "PIRS", 4) && std::memcmp(h.data(), "CON ", 4))
    return false;
  out.content_type = LoadBe32(h.data() + 0x344);
  out.title_id = LoadBe32(h.data() + 0x360);
  return true;
}

bool IsSquads(const std::vector<uint8_t>& data) {
  return data.size() == kSquadsBytes && !std::memcmp(data.data(), kSquadsMagic, sizeof(kSquadsMagic));
}

// "Squads<one digit> <14 digits>".
bool IsSquadsName(const std::string& name) {
  constexpr size_t n = sizeof(kSquadsPrefix) - 1;
  if (name.size() != n + 16 || name.compare(0, n, kSquadsPrefix) || name[n + 1] != ' ') return false;
  for (size_t i = n; i < name.size(); ++i)
    if (i != n + 1 && (name[i] < '0' || name[i] > '9')) return false;
  return true;
}

// ---- DLC ----

void RegisterDlc(ContentManager* content, const fs::path& path, const std::string& name) {
  const auto header = rex::filesystem::StfsContainerDevice::ReadPackageHeader(path);
  if (!header) {
    REXLOG_WARN("[jnx dlc] {}: its header could not be read; left out", name);
    return;
  }
  XCONTENT_AGGREGATE_DATA data{};
  data.device_id = static_cast<uint32_t>(rex::system::xam::DummyDeviceId::HDD);
  data.content_type = XContentType::kMarketplaceContent;
  data.title_id = kTitleId;
  data.xuid = 0;
  data.set_file_name(name);
  auto display = header->metadata.display_name(rex::system::XLanguage::kEnglish);
  data.set_display_name(display.empty() ? rex::path_to_utf16(path.filename()) : display);

  const fs::path listed =
      content->ResolvePackageHeaderPath(data.file_name(), 0, kTitleId, XContentType::kMarketplaceContent);
  std::error_code ec;
  if (fs::file_size(listed, ec) != sizeof(XCONTENT_AGGREGATE_DATA) + sizeof(uint32_t) || ec) {
    uint32_t license = 0;
    for (const auto& l : header->header.licenses)
      if (l.license_flags) license |= l.license_bits;
    // The ball pack's header carries no licence bits; the file is the player's own copy (as deadpool_dlc_license_nonzero).
    if (!license) license = 1;
    if (content->WriteContentHeaderFile(0, data, license) != X_ERROR_SUCCESS) {
      REXLOG_ERROR("[jnx dlc] {}: could not be listed (is the SD card full?)", name);
      return;
    }
  }
  content->RegisterPackageFile(data.file_name(), path);  // 42 characters at most, as the header has it
  REXLOG_WARN("[jnx dlc] '{}' ({}) ready, read in place", rex::string::to_utf8(data.display_name()), name);
}

// ---- Squads ----

bool ReadWhole(const fs::path& path, std::vector<uint8_t>& out) {
  std::error_code ec;
  const uintmax_t size = fs::file_size(path, ec);
  if (ec || size != kSquadsBytes) return false;
  out.resize(size);
  std::ifstream f(path, std::ios::binary);
  return bool(f.read(reinterpret_cast<char*>(out.data()), std::streamsize(size)));
}

// The squads file of a saved-game package, and its name in it.
bool ReadFromPackage(const fs::path& path, std::vector<uint8_t>& out, std::string& inner_name) {
  rex::filesystem::StfsContainerDevice device("", path);
  if (!device.Initialize()) return false;
  auto* root = device.ResolvePath("");
  if (!root) return false;
  for (const auto& child : root->children()) {
    if ((child->attributes() & rex::filesystem::kFileAttributeDirectory) || child->size() != kSquadsBytes) continue;
    rex::filesystem::File* file = nullptr;
    if (child->Open(rex::filesystem::FileAccess::kFileReadData, &file) != X_STATUS_SUCCESS || !file) continue;
    out.assign(child->size(), 0);
    size_t done = 0;
    while (done < out.size()) {
      size_t got = 0;
      file->ReadSync(std::span<uint8_t>(out.data() + done, out.size() - done), done, &got);
      if (!got) break;
      done += got;
    }
    file->Destroy();
    if (done == out.size() && IsSquads(out)) {
      inner_name = child->name();
      return true;
    }
  }
  return false;
}

// The disc's SaveDisplay_Squads. A squads save that is already there says it best: the game wrote it.
std::u16string SquadsDisplayPrefix(ContentManager* content, uint64_t xuid, const std::vector<std::string>& saved) {
  for (const std::string& name : saved) {
    XCONTENT_AGGREGATE_DATA data{};
    if (content->ReadContentHeaderFile(name, xuid, kTitleId, XContentType::kSavedGame, data) != X_ERROR_SUCCESS)
      continue;
    const std::u16string display = data.display_name();
    const size_t digit = display.find_first_of(u"0123456789");
    if (digit != std::u16string::npos && digit > 1 && display[digit - 1] == u' ') return display.substr(0, digit);
  }
  switch (REXCVAR_GET(user_language)) {
    case 4:  // French
      return u"Equipes ";
    case 5:  // Spanish
      return u"Alineaciones ";
    default:  // the disc has these three languages
      return u"Squads ";
  }
}

void ImportSquads(ContentManager* content, uint64_t xuid, const std::vector<uint8_t>& squads, const std::string& stamp) {
  // One line a file, for each profile: a save the player deletes later does not come back.
  const std::string mark = fmt::format("{:016X} {} {}", xuid, stamp, squads.size());
  const fs::path list = content->root_path() / kImportedList;
  {
    std::ifstream f(list);
    for (std::string line; std::getline(f, line);)
      if (line == mark) return;
  }

  XCONTENT_AGGREGATE_DATA data{};
  data.device_id = static_cast<uint32_t>(rex::system::xam::DummyDeviceId::HDD);
  data.content_type = XContentType::kSavedGame;
  data.title_id = kTitleId;
  data.xuid = xuid;
  data.set_file_name("x");
  const fs::path saves = content->ResolvePackagePath(xuid, data).parent_path();

  // As the game does first: a save whose last write was cut goes back to its place, so its slot counts as used.
  content->ListContent(data.device_id, xuid, XContentType::kSavedGame, kTitleId);

  std::array<bool, kSquadSlots> used{};
  bool there = false;
  std::vector<std::string> saved;
  std::error_code ec;
  if (fs::exists(saves, ec)) {
    fs::directory_iterator it(saves, ec);
    for (; !ec && it != fs::directory_iterator(); it.increment(ec)) {
      const std::string name = rex::path_to_utf8(it->path().filename());
      if (!IsSquadsName(name)) continue;
      used[name[sizeof(kSquadsPrefix) - 1] - '0'] = true;
      there = there || name.ends_with(stamp);
      saved.push_back(name);
    }
  }
  if (ec) {  // not the whole list: no slot is known to be free
    REXLOG_WARN("[jnx dlc] squads: the saves could not be listed; not copied");
    return;
  }
  if (there) {  // the player put it there already
    std::ofstream(list, std::ios::app) << mark << "\n";
    return;
  }
  std::sort(saved.begin(), saved.end());
  const size_t slot = size_t(std::find(used.begin(), used.end(), false) - used.begin());
  if (slot == kSquadSlots) {
    REXLOG_WARN("[jnx dlc] squads: the ten slots are used; not copied");
    return;
  }

  const std::string name = fmt::format("{}{} {}", kSquadsPrefix, slot, stamp);
  const std::u16string display = SquadsDisplayPrefix(content, xuid, saved) + rex::string::to_utf16(std::to_string(slot + 1));
  data.set_file_name(name);
  data.set_display_name(display);
  const fs::path package = content->ResolvePackagePath(xuid, data);
  if (fs::exists(package, ec)) return;

  // Written whole outside the saves, then moved in: a cut half-way leaves no broken save.
  const fs::path temp = content->root_path() / "jnx_squads_tmp";
  fs::remove_all(temp, ec);
  ec.clear();
  fs::create_directories(temp, ec);
  bool ok = false;
  if (FILE* f = rex::filesystem::OpenFile(temp / name, "wb")) {
    ok = std::fwrite(squads.data(), 1, squads.size(), f) == squads.size();
    ok = std::fclose(f) == 0 && ok;
  }
  if (ok) {
    fs::create_directories(saves, ec);
    ok = content->WriteContentHeaderFile(xuid, data) == X_ERROR_SUCCESS;
  }
  if (ok) {
    ec.clear();
    fs::rename(temp, package, ec);
    ok = !ec;
    if (!ok)
      fs::remove(content->ResolvePackageHeaderPath(name, xuid, kTitleId, XContentType::kSavedGame), ec);
  }
  if (!ok) {
    fs::remove_all(temp, ec);
    REXLOG_ERROR("[jnx dlc] squads: '{}' could not be written; the saves are as they were", name);
    return;
  }
  std::ofstream(list, std::ios::app) << mark << "\n";
  REXLOG_WARN("[jnx dlc] squads copied to a free slot: '{}' (shown as '{}')", name, rex::string::to_utf8(display));
}

void Squads(rex::Runtime* runtime, const fs::path& path, const std::string& file_name, bool package) {
  if (!REXCVAR_GET(jnx_squads_import)) return;
  std::vector<uint8_t> squads;
  std::string name = file_name;
  if (package ? !ReadFromPackage(path, squads, name) : !(ReadWhole(path, squads) && IsSquads(squads))) {
    REXLOG_WARN("[jnx dlc] {} is not a squads save of this game; left alone", file_name);
    return;
  }
  if (!IsSquadsName(name)) name = file_name;
  // The save keeps its own date. A renamed file: the date of EA's last squads update.
  const std::string stamp = IsSquadsName(name) ? name.substr(sizeof(kSquadsPrefix) + 1) : "20100612123506";
  const auto* profile = runtime->kernel_state()->user_profile();
  if (!profile) return;
  ImportSquads(runtime->kernel_state()->content_manager(), profile->xuid(), squads, stamp);
}

}  // namespace

void Install(rex::Runtime* runtime) {
  if (!REXCVAR_GET(jnx_dlc) || !runtime || !runtime->kernel_state()) return;
  auto* content = runtime->kernel_state()->content_manager();
  if (!content) return;
  fs::path folder = rex::to_path(REXCVAR_GET(jnx_dlc_folder));
  if (folder.empty()) return;
  if (folder.is_relative()) folder = rex::filesystem::GetExecutableFolder() / folder;
  std::error_code ec;
  if (!fs::is_directory(folder, ec)) return;

  std::vector<fs::path> files;
  fs::recursive_directory_iterator it(folder, fs::directory_options::skip_permission_denied, ec);
  for (; !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
    std::error_code type_ec;
    if (it->is_regular_file(type_ec)) files.push_back(it->path());
  }
  std::sort(files.begin(), files.end());

  for (const fs::path& path : files) {
    const std::string name = rex::path_to_utf8(path.filename());
    PackageInfo info;
    if (!ReadPackageInfo(path, info)) {
      std::error_code size_ec;
      if (fs::file_size(path, size_ec) == kSquadsBytes && !size_ec) Squads(runtime, path, name, false);
      continue;
    }
    if (info.content_type == uint32_t(XContentType::kSavedGame)) {
      Squads(runtime, path, name, true);
    } else if (info.content_type == uint32_t(XContentType::kMarketplaceContent) && info.title_id == kTitleId) {
      RegisterDlc(content, path, name);
    } else {
      REXLOG_WARN("[jnx dlc] {} is not DLC of this game (title {:08X}, type {:X}); left alone", name, info.title_id,
                  info.content_type);
    }
  }
}

}  // namespace jnx::dlc
