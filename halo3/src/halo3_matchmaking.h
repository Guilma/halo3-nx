// halo3 - MATCHMAKING in the game's main menu, over System Link.
//
// The Xbox 360's matchmaking belonged to servers that are gone. Here the same line of the menu looks for an open lobby
// among the consoles that System Link reaches, on the same network or at the server, and joins it. If there is none, it
// opens one and goes on looking while nobody has come, so that two who press it at the same time still meet. The lobby is
// the game's own CUSTOM GAMES lobby: its leader chooses the map and the rules, and starts.
//
// This file decides and knows nothing of the game: tools/pruebas/halo3_matchmaking_test.cpp plays it with many consoles.
// halo3_matchmaking_game.cpp asks and tells the game.

#pragma once

#include <cstdint>
#include <map>
#include <vector>

namespace rex::kernel {
class TitleRuntime;
}

namespace halo3::matchmaking {

// What the player is told.
enum class Status {
  kNone,
  kOff,        // System Link is off
  kNoNetwork,  // no network
  kLooking,
  kJoining,
  kJoined,     // in somebody's lobby
  kHosting,    // nobody yet: this lobby is open
  kFound,      // somebody came into it
  kFailed,
};

// An open lobby that answered.
struct Lobby {
  uint32_t leader = 0;  // its console's address
  int players = 0;
  int number = 0;       // in the game's list
};

class Game {
 public:
  virtual ~Game() = default;
  virtual bool InLobby() = 0;          // in a CUSTOM GAMES lobby, ready
  virtual bool OnSystemLink() = 0;     // and that lobby is open to the network
  virtual bool Leads() = 0;
  virtual int Players() = 0;           // in the lobby
  virtual int PlayersHere() = 0;       // of them, at this console
  virtual bool Starting() = 0;         // the countdown runs
  virtual uint32_t OwnAddress() = 0;
  virtual void OpenToNetwork() = 0;
  virtual bool Search(bool on) = 0;    // false if it could not begin
  virtual std::vector<Lobby> Found() = 0;  // those this console can join
  virtual void Join(const Lobby& lobby) = 0;
};

// Which lobby to join, if any: the one with the most players; among equals, the one with the lowest address. All consoles
// choose alike, so those that only have each other do not trade places.
class Matchmaker {
 public:
  void Begin(int64_t now_ms);
  void Update(Game& game, int64_t now_ms);
  bool IsActive() const { return step_ != Step::kIdle; }
  Status GetStatus() const { return status_; }

 private:
  enum class Step { kIdle, kOpening, kLooking, kJoining };
  void Stop(Game& game, Status status);
  void Look(Game& game, int64_t now);

  Step step_ = Step::kIdle;
  Status status_ = Status::kNone;
  int64_t since_ = 0;      // the step
  int64_t lost_ = 0;       // since when there is no lobby
  int64_t next_ = 0;       // the next time to do anything
  bool asked_ = false;
  uint32_t joining_ = 0;
  std::map<uint32_t, int64_t> seen_;  // lobbies, and since when without a gap
  std::map<uint32_t, int64_t> bad_;   // could not be joined, and until when to leave them alone
};

void Prepare(rex::kernel::TitleRuntime& title);  // App::OnTitleLaunch: before the game runs

// For the menu. Any thread.
Status GetStatus();

}  // namespace halo3::matchmaking
