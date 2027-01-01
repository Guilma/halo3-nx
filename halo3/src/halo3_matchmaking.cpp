#include "halo3_matchmaking.h"

#include <algorithm>

namespace halo3::matchmaking {
namespace {

constexpr int64_t kEveryMs = 200;
constexpr int64_t kOpenMs = 20000;       // the longest wait for this console's own lobby
constexpr int64_t kLookFirstMs = 1500;   // before the first choice: every lobby has answered by then
constexpr int64_t kAloneMs = 6000;       // without a lobby to join: this one is open, and says so
constexpr int64_t kNotLookingMs = 8000;  // one that could have come here and has not: it waits for us
constexpr int64_t kJoinMs = 12000;
constexpr int64_t kBadMs = 30000;
constexpr int64_t kLostMs = 3000;

}  // namespace

void Matchmaker::Begin(int64_t now) {
  *this = {};
  step_ = Step::kOpening;
  status_ = Status::kLooking;
  since_ = now;
}

void Matchmaker::Stop(Game& game, Status status) {
  game.Search(false);
  step_ = Step::kIdle;
  status_ = status;
}

void Matchmaker::Update(Game& game, int64_t now) {
  if (step_ == Step::kIdle || now < next_) {
    return;
  }
  next_ = now + kEveryMs;
  const bool lobby = game.InLobby();
  if (lobby) {
    lost_ = 0;
  } else if (!lost_) {
    lost_ = now;
  }

  switch (step_) {
    case Step::kIdle:
      break;

    case Step::kOpening:
      if (lobby && !game.Leads()) {
        Stop(game, Status::kNone);  // somebody else's already
      } else if (lobby && game.OnSystemLink() && game.Search(true)) {
        step_ = Step::kLooking;
        since_ = now;
      } else if (now - since_ > kOpenMs) {
        Stop(game, Status::kFailed);
      } else if (lobby && !asked_ && !game.OnSystemLink()) {
        asked_ = true;
        game.OpenToNetwork();
      }
      break;

    case Step::kLooking:
      if (!lobby) {
        if (now - lost_ > kLostMs) {
          Stop(game, Status::kNone);  // the player left, or plays
        }
      } else if (!game.Leads()) {
        Stop(game, Status::kJoined);  // by the game's own means
      } else if (!game.OnSystemLink()) {
        Stop(game, Status::kNone);  // the player chose another network
      } else if (game.Players() > game.PlayersHere()) {
        Stop(game, Status::kFound);
      } else if (!game.Starting()) {
        Look(game, now);
      }
      break;

    case Step::kJoining:
      if (lobby && !game.Leads()) {
        Stop(game, Status::kJoined);
      } else if (lobby && game.Players() > game.PlayersHere()) {
        Stop(game, Status::kFound);  // somebody was faster
      } else if (now - since_ > kJoinMs) {
        if (lobby) {
          bad_[joining_] = now + kBadMs;
          step_ = Step::kLooking;
          status_ = Status::kLooking;
          since_ = now;
          seen_.clear();
        } else if (now - since_ > 2 * kJoinMs) {
          Stop(game, Status::kFailed);
        }
      }
      break;
  }
}

void Matchmaker::Look(Game& game, int64_t now) {
  const std::vector<Lobby> found = game.Found();
  std::erase_if(seen_, [&](const auto& s) { return std::ranges::none_of(found, [&](const Lobby& l) { return l.leader == s.first; }); });
  std::erase_if(bad_, [&](const auto& b) { return now > b.second; });
  const int mine = game.Players();
  const uint32_t own = game.OwnAddress();
  const Lobby* best = nullptr;
  for (const Lobby& l : found) {
    const int64_t since = seen_.try_emplace(l.leader, now).first->second;
    if (l.leader == own || bad_.contains(l.leader)) {
      continue;
    }
    const bool worth = l.players > mine || (l.players == mine && l.leader < own) || now - since > kNotLookingMs;
    if (worth && (!best || l.players > best->players || (l.players == best->players && l.leader < best->leader))) {
      best = &l;
    }
  }
  if (now - since_ < kLookFirstMs) {
    return;
  }
  if (best) {
    joining_ = best->leader;
    step_ = Step::kJoining;
    status_ = Status::kJoining;
    since_ = now;
    game.Join(*best);
  } else if (now - since_ > kAloneMs) {
    status_ = Status::kHosting;
  }
}

}  // namespace halo3::matchmaking
