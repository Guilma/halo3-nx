// halo3 - what halo3_matchmaking.h asks of the game, and the two places where it comes in.
//
// Where these functions are and what they do is known from halo-3-recomp's account of Halo 3's own code
// (github.com/george0815/halo-3-recomp, H3Native/, MIT, (c) 2026 George Hunter Shipman); the names are its names.
// All of this runs on the game's thread that runs the menus.

#include "generated/default/halo3_pch.h"  // REX_RAW_ADDR

#include <atomic>
#include <chrono>

#include <rex/kernel/heap.h>
#include <rex/kernel/title_runtime.h>
#include <rex/logging/log_category.h>
#include <rex/ppc/hook.h>

#include "halo3_matchmaking.h"
#include "halo3_menu.h"
#include "halo3_network.h"

REX_EXTERN(__imp__sub_824790C8);  // lobby_open_of_kind(kind) -> done
REX_EXTERN(__imp__sub_82088FA0);  // user_interface_update(f1 seconds): the menus' work in each frame
REX_EXTERN(sub_8208C7E8);         // session_is_active()
REX_EXTERN(sub_8246CB28);         // session_get_menu_state() -> 2 in the lobby
REX_EXTERN(sub_8208DC48);         // network_session_get_mode() -> 2 custom games
REX_EXTERN(sub_823B3110);         // network_session_get_class() -> 0 this console, 1 System Link, 2 Xbox Live
REX_EXTERN(sub_823A2748);         // network_session_is_host()
REX_EXTERN(sub_8246B890);         // session_get_player_count()
REX_EXTERN(sub_8246B8E8);         // lobby_count_players_here()
REX_EXTERN(sub_8246CBE0);         // lobby_get_start_status(0, 0) -> 6 the countdown runs
REX_EXTERN(sub_82479300);         // lobby_set_network_kind(3 System Link)
REX_EXTERN(sub_82402BC0);         // nearby_games_begin_search(controller) -> it searches
REX_EXTERN(sub_82402B40);         // nearby_game_get_by_index(index) -> the entry or 0
REX_EXTERN(sub_8246B3B8);         // found_game_can_be_joined(description)
REX_EXTERN(sub_8246B578);         // found_game_has_user(description)
REX_EXTERN(sub_824797F8);         // lobby_join_game(how, class, number, address, key)

namespace halo3::matchmaking {
namespace {

constexpr uint32_t kMatchmaking = 1, kCustomGames = 2;  // kinds of lobby
constexpr uint32_t kSystemLinkChoice = 3, kSystemLinkClass = 1;

// The game's search for open lobbies, which its own page of games shares.
constexpr uint32_t kSearchWhere = 0x8280A2E4;   // 0: on the network
constexpr uint32_t kSearchPages = 0x8280A2E8;   // how many use it
constexpr uint32_t kSearchMost = 0x8280A2EC, kSearchKind = 0x8280A2F0, kSearchMemory = 0x8280A2F4;
constexpr uint32_t kSearchCount = 0x8280A2F8, kSearchGames = 0x8280A2FC;
constexpr uint32_t kSearchRuns = 0x8280A39C;    // (byte)
constexpr uint32_t kGameBytes = 5120, kMostGames = 25;
// An entry: +8 (byte) its console answered, +56 the description: +24 the class of its session, +102 its number, +110 its
// console's address, +146 its key, +170 (short) the kind of lobby, +316 (short) players
constexpr uint32_t kAnswered = 8, kDescription = 56;

rex::kernel::ISystemHeap* g_heap = nullptr;
Matchmaker g_matchmaker;
std::atomic<Status> g_status{Status::kNone};

int64_t Now() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

class Halo3 final : public Game {
 public:
  Halo3(PPCContext& ctx, uint8_t* base) : ctx_(ctx), base(base) {}

  bool InLobby() override { return Ask(sub_8208C7E8) && Call(sub_8246CB28) == 2 && Call(sub_8208DC48) == kCustomGames; }
  bool OnSystemLink() override { return Call(sub_823B3110) == kSystemLinkClass; }
  bool Leads() override { return Ask(sub_823A2748); }
  int Players() override { return int(Call(sub_8246B890)); }
  int PlayersHere() override { return int(Call(sub_8246B8E8)); }
  bool Starting() override { return Call(sub_8246CBE0, 0, 0) == 6; }
  uint32_t OwnAddress() override { return network::LocalAddress(); }
  void OpenToNetwork() override { Call(sub_82479300, kSystemLinkChoice); }

  bool Search(bool on) override {
    const auto pages = int32_t(REX_LOAD_U32(kSearchPages));
    if (on == searching_) {
      return on;
    }
    if (on) {
      if (pages <= 0) {
        // In memory of our own: the game's store for its lists has to serve the lobby's pages meanwhile.
        if (!memory_ && g_heap) {
          memory_ = g_heap->SystemHeapAlloc(kGameBytes * kMostGames);
        }
        if (!memory_) {
          return false;
        }
        REX_STORE_U32(kSearchMost, kMostGames);
        REX_STORE_U32(kSearchKind, 0);
        REX_STORE_U32(kSearchWhere, 0);
        REX_STORE_U32(kSearchMemory, 0);
        REX_STORE_U32(kSearchGames, memory_);
      }
      if (!Ask(sub_82402BC0, 0)) {
        if (pages <= 0) {
          Forget();
        }
        return false;
      }
      REX_STORE_U32(kSearchPages, uint32_t(pages > 0 ? pages + 1 : 1));
      searching_ = true;
      return true;
    }
    searching_ = false;
    ending_ = true;
    End();
    return false;
  }

  // The list may still be on the screen, in the game's own page: it stays until that closes.
  static bool Ending() { return ending_; }
  void End() {
    if (!ending_ || int32_t(REX_LOAD_U32(kSearchPages)) > 1) {
      return;
    }
    ending_ = false;
    REX_STORE_U32(kSearchPages, 0);
    if (REX_LOAD_U32(kSearchGames) == memory_) {
      REX_STORE_U8(kSearchRuns, 0);
      Forget();
    }
  }

  std::vector<Lobby> Found() override {
    std::vector<Lobby> found;
    for (uint32_t i = 0; i < kMostGames; ++i) {
      const uint32_t entry = Call(sub_82402B40, i);
      if (!entry || !REX_LOAD_U8(entry + kAnswered)) {
        continue;
      }
      const uint32_t d = entry + kDescription;
      const auto players = int16_t(REX_LOAD_U16(d + 316));
      const uint32_t leader = REX_LOAD_U32(d + 110);
      if (players < 1 || players > 15 || REX_LOAD_U16(d + 170) != kCustomGames || !REX_LOAD_U32(d + 24) || leader == OwnAddress()) {
        continue;
      }
      if (Ask(sub_8246B3B8, d) && !Ask(sub_8246B578, d)) {
        found.push_back({leader, players, int(i)});
      }
    }
    return found;
  }

  void Join(const Lobby& lobby) override {
    const uint32_t entry = Call(sub_82402B40, uint32_t(lobby.number));
    const uint32_t d = entry + kDescription;
    if (entry && REX_LOAD_U32(d + 110) == lobby.leader) {
      Call(sub_824797F8, 0, REX_LOAD_U32(d + 24), d + 102, d + 110, d + 146);
    }
  }

 private:
  void Forget() {
    for (const uint32_t at : {kSearchMost, kSearchMemory, kSearchGames, kSearchCount}) {
      REX_STORE_U32(at, 0);
    }
  }

  template <class... A>
  uint32_t Call(void (*function)(PPCContext&, uint8_t*), A... arguments) {
    PPCRegister* const r[] = {&ctx_.r3, &ctx_.r4, &ctx_.r5, &ctx_.r6, &ctx_.r7};
    const uint32_t values[] = {uint32_t(arguments)..., 0};
    for (size_t i = 0; i < sizeof...(arguments); ++i) {
      r[i]->u64 = values[i];
    }
    function(ctx_, base);
    return ctx_.r3.u32;
  }
  template <class... A>
  bool Ask(void (*function)(PPCContext&, uint8_t*), A... arguments) {
    return Call(function, arguments...) & 0xFF;  // the game's bool is a byte
  }

  PPCContext& ctx_;
  uint8_t* const base;  // the name REX_LOAD_U32 and the others look for
  static inline uint32_t memory_ = 0;
  static inline bool searching_ = false, ending_ = false;
};

// Calls of ours in the middle of the game's: a frame of their own on its stack, and every register back as it was.
template <class F>
void Aside(PPCContext& ctx, uint8_t* base, F&& work) {
  constexpr uint32_t kFrame = 0x100;
  const PPCContext kept = ctx;
  const uint32_t stack = ctx.r1.u32;
  ctx.r1.u64 = stack - kFrame;
  REX_STORE_U32(ctx.r1.u32, stack);
  Halo3 game(ctx, base);
  work(game);
  ctx = kept;
}

void Tell(Status status) {
  if (g_status.exchange(status) != status && status != Status::kNone) {
    menu::ShowMatchmaking();
  }
}

}  // namespace

void Prepare(rex::kernel::TitleRuntime& title) { g_heap = &title.GetGuestHeap(); }
Status GetStatus() { return g_status.load(); }

}  // namespace halo3::matchmaking

// The main menu's MATCHMAKING, and the same choice in a lobby's own list.
REX_HOOK_RAW(sub_824790C8) {
  using namespace halo3::matchmaking;
  if (ctx.r3.u32 != kMatchmaking) {
    __imp__sub_824790C8(ctx, base);
    return;
  }
  if (!halo3::network::Running()) {
    Tell(Status::kNone);
    Tell(Status::kOff);
    __imp__sub_824790C8(ctx, base);  // the game says what it always did
    return;
  }
  Tell(Status::kNone);
  if (!halo3::network::GetState().up) {
    Tell(Status::kNoNetwork);
    ctx.r3.u64 = 0;
    return;
  }
  ctx.r3.u64 = kCustomGames;
  __imp__sub_824790C8(ctx, base);
  if (ctx.r3.u32 & 0xFF) {
    REXLOG_INFO("[matchmaking] looking for a lobby");
    g_matchmaker.Begin(Now());
    Tell(g_matchmaker.GetStatus());
  }
}

REX_HOOK_RAW(sub_82088FA0) {
  using namespace halo3::matchmaking;
  __imp__sub_82088FA0(ctx, base);
  if (!g_matchmaker.IsActive() && !Halo3::Ending()) {
    return;
  }
  Aside(ctx, base, [](Halo3& game) {
    if (!g_matchmaker.IsActive()) {
      game.End();
      return;
    }
    const Status before = g_matchmaker.GetStatus();
    g_matchmaker.Update(game, Now());
    if (const Status now = g_matchmaker.GetStatus(); now != before) {
      REXLOG_INFO("[matchmaking] status {}", int(now));
      Tell(now);
    }
  });
}
