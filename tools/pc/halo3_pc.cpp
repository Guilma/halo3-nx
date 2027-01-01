// The game on a PC without a picture, to try what needs the real game: tools/pc/README.md.
//
// The null graphics driver runs the game's command list and draws nothing. This file gives what halo3_gpu.cpp and the
// pictures give on the Switch, and obeys a file of commands (HALO3_COMMANDS), read as it grows, between two of the
// menus' frames:
//
//   pad A 120            holds A (or START, BACK, X, UP, LB, RT...; several with +) for 120 ms
//   stick 0 100 0 0 900  pushes the left stick (x, y) and the right one, from -127 to 127, for 900 ms
//   wait 500             the next command in 500 ms
//   state                what the game is doing
//   screens              the menus that are open: layer, window, number of its name
//   players              in a game: each player's body, and where it is
//   call 824790C8 1      calls a function of the game with these numbers, and says what it returned
//   peek 8280A2E4 4      four words of the game's memory
//   dump 8280A2E4 4096 /tmp/d   copies that many bytes of the game's memory into a file
//   profile 20 /tmp/p    where the processor's time goes for 20 s, for profile.py
//   quit
//
// Answers go to the log, on lines that begin with [pc].

#include "generated/default/halo3_pch.h"

#include <algorithm>
#include <atomic>
#include <bit>
#include <chrono>
#include <cstdlib>
#include <format>
#include <fstream>
#include <sstream>
#include <string>
#include <utility>

#include <rex/app/app.h>
#include <rex/hid/pad.h>
#include <rex/logging/log_category.h>
#include <rex/ppc/hook.h>

#include "halo3_contadores.h"
#include "halo3_matchmaking.h"
#include "halo3_network.h"

namespace halo3::gpu {
std::atomic<uint64_t> g_swaps{0}, g_draws{0};
}
namespace nfsmw::captura {
bool PedirFoto(int) { return false; }
}

void Halo3PadHold(uint16_t buttons, int ms);  // halo3_pad.cpp
void Halo3PadSticks(uint32_t sticks, int ms);
void Halo3ProfileBegin();  // halo3_profile.cpp
uint32_t Halo3ProfileEnd(const char* path, double seconds, uint64_t frames);

REX_EXTERN(__real_sub_82088FA0);
REX_EXTERN(sub_82080618);  // game_in_progress
REX_EXTERN(sub_8208C7E8);
REX_EXTERN(sub_8246CB28);
REX_EXTERN(sub_8208DC48);
REX_EXTERN(sub_823B3110);
REX_EXTERN(sub_823A2748);
REX_EXTERN(sub_8246B890);
REX_EXTERN(sub_8246B8E8);
REX_EXTERN(sub_8246CBE0);

namespace {

int64_t Now() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

uint16_t Buttons(std::string text) {
  static constexpr std::pair<std::string_view, rex::hid::PadButton> kNames[] = {
      {"A", rex::hid::kPadA}, {"B", rex::hid::kPadB}, {"X", rex::hid::kPadX}, {"Y", rex::hid::kPadY},
      {"START", rex::hid::kPadStart}, {"BACK", rex::hid::kPadBack}, {"UP", rex::hid::kPadDPadUp},
      {"DOWN", rex::hid::kPadDPadDown}, {"LEFT", rex::hid::kPadDPadLeft}, {"RIGHT", rex::hid::kPadDPadRight},
      {"LB", rex::hid::kPadLeftShoulder}, {"RB", rex::hid::kPadRightShoulder},
      {"RT", rex::hid::PadButton(0x0800)}};
  uint16_t buttons = 0;
  std::replace(text.begin(), text.end(), '+', ' ');
  std::istringstream words(text);
  for (std::string word; words >> word;) {
    for (const auto& [name, button] : kNames) {
      if (word == name) buttons |= button;
    }
  }
  return buttons;
}

template <class... A>
uint32_t Call(PPCContext& ctx, uint8_t* base, void (*function)(PPCContext&, uint8_t*), A... arguments) {
  PPCRegister* const r[] = {&ctx.r3, &ctx.r4, &ctx.r5, &ctx.r6, &ctx.r7};
  const uint32_t values[] = {uint32_t(arguments)..., 0};
  for (size_t i = 0; i < sizeof...(arguments); ++i) r[i]->u64 = values[i];
  function(ctx, base);
  return ctx.r3.u32;
}

struct Profile {
  int64_t from = 0, until = 0;  // ms; 0: none
  uint64_t frames = 0;
  std::string path;
} g_profile;

void Obey(PPCContext& ctx, uint8_t* base, const std::string& line, int64_t& next) {
  std::istringstream words(line);
  std::string what;
  words >> what;
  const auto hex = [&] {
    std::string t;
    return words >> t ? uint32_t(std::strtoul(t.c_str(), nullptr, 16)) : 0u;
  };
  if (what == "pad") {
    std::string buttons;
    int ms = 120;
    words >> buttons >> ms;
    Halo3PadHold(Buttons(buttons), ms);
    next = Now() + ms + 120;
  } else if (what == "stick") {
    uint32_t sticks = 0;
    int ms = 120;
    for (int i = 0, v = 0; i < 4 && words >> v; ++i) sticks |= uint32_t(uint8_t(int8_t(v))) << (8 * i);
    words >> ms;
    Halo3PadSticks(sticks, ms);
    next = Now() + ms;
  } else if (what == "wait") {
    int ms = 0;
    words >> ms;
    next = Now() + ms;
  } else if (what == "state") {
    const auto ask = [&](auto* f, auto... a) { return Call(ctx, base, f, a...); };
    const uint32_t playing = ask(sub_82080618) & 0xFF, active = ask(sub_8208C7E8) & 0xFF, menu = ask(sub_8246CB28);
    const uint32_t mode = ask(sub_8208DC48), network = ask(sub_823B3110), leads = ask(sub_823A2748) & 0xFF;
    const uint32_t players = ask(sub_8246B890), here = ask(sub_8246B8E8), start = ask(sub_8246CBE0, 0, 0);
    REXLOG_INFO("[pc] state: playing {} session {} menu {} kind {} network {} leads {} players {} here {} start {} matchmaking {} near {}",
                playing, active, menu, mode, network, leads, players, here, start, int(halo3::matchmaking::GetStatus()),
                halo3::network::Running() ? int(halo3::network::GetState().near) : -1);
  } else if (what == "screens") {
    constexpr uint32_t kMenus = 0x83142940;  // five layers of ten windows, and how many there are in each
    std::string text;
    for (uint32_t layer = 0; layer < 5; ++layer) {
      const uint32_t n = std::min(REX_LOAD_U32(kMenus + 208 + layer * 4), 10u);
      for (uint32_t i = 0; i < n; ++i) {
        const uint32_t window = REX_LOAD_U32(kMenus + 8 + layer * 40 + i * 4);
        text += std::format(" {}:{:08X}:{:X}", layer, window, window ? REX_LOAD_U32(window + 64) : 0);
      }
    }
    REXLOG_INFO("[pc] screens:{}", text);
  } else if (what == "players") {
    // The game's tables, in this thread's list: 96 the players (880 bytes each), 168 the objects (16 each).
    const auto table = [&](uint32_t slot) { return REX_LOAD_U32(REX_LOAD_U32(ctx.r13.u32) + slot); };
    const uint32_t all = table(96), objects = table(168);
    std::string text;
    for (uint32_t i = 0; all && objects && i < 16; ++i) {
      const uint32_t player = REX_LOAD_U32(all + 68) + i * 880, body = REX_LOAD_U32(player + 40);
      if (REX_LOAD_U16(player) == 0) continue;
      std::string name;
      for (uint32_t at = player + 280; name.size() < 16 && REX_LOAD_U16(at); at += 2) name += char(REX_LOAD_U16(at));
      text += std::format(" {} {} {:08X}", i, name, body);
      if (body == 0xFFFFFFFF) continue;
      const uint32_t at = REX_LOAD_U32(REX_LOAD_U32(objects + 68) + ((body << 4) & 0x000FFFF0) + 12) + 84;
      for (uint32_t k = 0; k < 3; ++k) text += std::format("{}{:.2f}", k ? "," : "@", std::bit_cast<float>(REX_LOAD_U32(at + 4 * k)));
    }
    REXLOG_INFO("[pc] players:{}", text);
  } else if (what == "call") {
    const uint32_t address = hex();
    uint32_t a[5];
    for (uint32_t& x : a) x = hex();
    for (const PPCFuncMapping* f = kPPCFuncMappings; f->host; ++f) {
      if (f->address == address) {
        REXLOG_INFO("[pc] {} -> {:08X}", line, Call(ctx, base, f->host, a[0], a[1], a[2], a[3], a[4]));
        return;
      }
    }
    REXLOG_INFO("[pc] {}: no such function", line);
  } else if (what == "peek") {
    uint32_t at = hex();
    int n = 1;
    words >> n;
    std::string text;
    for (; n-- > 0; at += 4) text += std::format(" {:08X}", REX_LOAD_U32(at));
    REXLOG_INFO("[pc] {}:{}", line, text);
  } else if (what == "dump") {
    const uint32_t at = hex();
    std::streamsize n = 0;
    std::string path;
    words >> n >> path;
    std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char*>(REX_RAW_ADDR(at)), n);
    REXLOG_INFO("[pc] {}", line);
  } else if (what == "profile") {
    int seconds = 10;
    words >> seconds >> g_profile.path;
    g_profile.from = Now();
    g_profile.until = g_profile.from + seconds * 1000;
    g_profile.frames = halo3::gpu::g_swaps.load();
    Halo3ProfileBegin();
  } else if (what == "quit") {
    REXLOG_INFO("[pc] quit");
    rex::app::RequestShutdown(0);
  } else if (!what.empty() && what[0] != '#') {
    REXLOG_INFO("[pc] not a command: {}", line);
  }
}

}  // namespace

// The linker puts this in front of the menus' frame (--wrap, halo3/CMakeLists.txt).
extern "C" void __wrap_sub_82088FA0(PPCContext& ctx, uint8_t* base) {
  __real_sub_82088FA0(ctx, base);
  halo3::gpu::g_swaps.fetch_add(1);
  static const char* const path = std::getenv("HALO3_COMMANDS");
  static std::streamoff read = 0;
  static int64_t next = 0;
  static bool first = true;
  if (std::exchange(first, false)) REXLOG_INFO("[pc] the menus run");
  if (g_profile.until && Now() >= g_profile.until) {
    const double seconds = (Now() - g_profile.from) / 1000.0;
    const uint64_t frames = halo3::gpu::g_swaps.load() - g_profile.frames;
    const uint32_t n = Halo3ProfileEnd(g_profile.path.c_str(), seconds, frames);
    REXLOG_INFO("[pc] profile: {} samples, {:.1f} frames a second, in {}", n, frames / seconds, g_profile.path);
    g_profile.until = 0;
  }
  if (!path || Now() < next) return;
  std::ifstream file(path);
  file.seekg(read);
  std::string line;
  if (!std::getline(file, line) || file.eof()) return;  // a line still being written
  read = file.tellg();
  const PPCContext kept = ctx;
  ctx.r1.u64 = kept.r1.u32 - 0x100;
  REX_STORE_U32(ctx.r1.u32, kept.r1.u32);
  Obey(ctx, base, line, next);
  ctx = kept;
}
