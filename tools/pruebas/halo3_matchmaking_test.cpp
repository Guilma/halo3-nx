// MATCHMAKING over System Link, decided by many consoles in a pretend world: no game file, no engine, no network.
// Build: c++ -std=c++23 tools/pruebas/halo3_matchmaking_test.cpp halo3/src/halo3_matchmaking.cpp

#include <algorithm>
#include <cstdio>
#include <functional>
#include <memory>
#include <random>
#include <utility>
#include <vector>

#include "../../halo3/src/halo3_matchmaking.h"

using namespace halo3::matchmaking;

static int g_bad = 0;
#define CHECK(x) \
  do { \
    if (!(x)) { \
      std::printf("BAD line %d: %s\n", __LINE__, #x); \
      ++g_bad; \
    } \
  } while (0)

struct Console;
struct World {
  int64_t now = 1000;
  std::vector<std::unique_ptr<Console>> all;
  std::mt19937 random{1};
  int hear = 1000;  // a lobby is heard at most so long after it opens
  Console& Add(uint32_t address, int players = 1);
  void Run(int64_t ms);
  std::vector<int> Groups() const;  // sizes of the lobbies, largest first
};

// A console and its game: a lobby of its own or a place in another's. Opening, joining and leaving take time, as in the game.
struct Console final : Game {
  World& w;
  Matchmaker m;
  uint32_t address;
  int here;
  Console* leader = nullptr;  // whose lobby; null: none
  bool system_link = false, starting = false, in_match = false, search = false, cannot_open = false, refuses = false;
  int64_t ready_at = 0;       // the lobby is being made
  int64_t open_since = 0;     // on the network
  Console* wants = nullptr;
  int64_t joins_at = 0;
  int joins = 0;

  Console(World& world, uint32_t a, int players) : w(world), address(a), here(players) {}
  int Random(int from, int to) { return std::uniform_int_distribution(from, to)(w.random); }
  void Press() {
    leader = this, system_link = false, ready_at = w.now + Random(100, 1500);
    m.Begin(w.now);
  }
  int Count() const {
    int n = 0;
    for (auto& c : w.all) n += c->leader == this ? c->here : 0;
    return n;
  }

  bool InLobby() override { return leader && !in_match && w.now >= ready_at; }
  bool OnSystemLink() override { return leader->system_link; }
  bool Leads() override { return leader == this; }
  int Players() override { return leader->Count(); }
  int PlayersHere() override { return here; }
  bool Starting() override { return leader->starting; }
  uint32_t OwnAddress() override { return address; }
  void OpenToNetwork() override {
    if (!cannot_open) system_link = true, ready_at = w.now + Random(100, 1500), open_since = ready_at + Random(0, w.hear);
  }
  bool Search(bool on) override { return search = on; }
  std::vector<Lobby> Found() override {
    CHECK(search);
    std::vector<Lobby> v;
    for (auto& c : w.all) {
      if (c.get() != leader && c->leader == c.get() && c->system_link && !c->in_match && w.now >= c->open_since && c->Count() + here <= 16) {
        v.push_back({c->address, c->Count(), int(&c - w.all.data())});
      }
    }
    return v;
  }
  void Join(const Lobby& l) override {
    CHECK(Players() == here && !wants);
    wants = w.all[size_t(l.number)].get();
    joins_at = w.now + Random(200, 3000);
    ++joins;
  }
  void Step() {
    if (wants && w.now >= joins_at) {
      Console* to = std::exchange(wants, nullptr);
      // It may have gone elsewhere, be full or be playing; ours may have got somebody meanwhile
      if (to->leader == to && to->system_link && !to->in_match && !to->refuses && to->Count() + here <= 16 && Count() == here) {
        leader = to, ready_at = w.now + Random(0, 500);
      }
    }
    m.Update(*this, w.now);
  }
};
Console& World::Add(uint32_t address, int players) {
  all.push_back(std::make_unique<Console>(*this, address, players));
  return *all.back();
}
void World::Run(int64_t ms) {
  for (const int64_t end = now + ms; now < end; now += 33) {
    for (auto& c : all) c->Step();
  }
}
std::vector<int> World::Groups() const {
  std::vector<int> v;
  for (auto& c : all) {
    if (c->leader == c.get()) v.push_back(c->Count());
  }
  std::ranges::sort(v, std::greater());
  return v;
}

static void Simple() {
  World w;
  Console &a = w.Add(10), &b = w.Add(20), &c = w.Add(5);
  a.Press();
  CHECK(a.m.GetStatus() == Status::kLooking);
  w.Run(15000);
  CHECK(a.m.GetStatus() == Status::kHosting && a.m.IsActive() && a.system_link && a.joins == 0);
  b.Press();  // finds the open lobby
  w.Run(10000);
  CHECK(b.leader == &a && b.m.GetStatus() == Status::kJoined && a.m.GetStatus() == Status::kFound);
  CHECK(!a.m.IsActive() && !b.m.IsActive() && !a.search && !b.search);
  c.Press();  // the lowest address of all, but the lobby with two is worth more
  w.Run(10000);
  CHECK(c.leader == &a && w.Groups() == std::vector<int>{3});
}

static void AHostWhoDoesNotLook() {  // made by hand, or by the PC version
  World w;
  Console &a = w.Add(10), &host = w.Add(20);
  host.leader = &host, host.system_link = true;
  a.Press();
  w.Run(20000);
  CHECK(a.leader == &host && a.m.GetStatus() == Status::kJoined);
}

static void Refused() {
  World w;
  Console &a = w.Add(10), &no = w.Add(5), &yes = w.Add(7);
  no.leader = &no, no.system_link = true, no.refuses = true;
  a.Press();
  w.Run(14000);
  CHECK(a.joins == 1);
  w.Run(5000);
  CHECK(a.leader == &a && a.m.IsActive() && a.joins == 1);  // left alone for a while
  yes.leader = &yes, yes.system_link = true;
  w.Run(8000);
  CHECK(a.leader == &yes);
}

static void TheGameGoesOn() {
  World w;
  Console &a = w.Add(10), &b = w.Add(5), &c = w.Add(3), &d = w.Add(4), &e = w.Add(2);
  a.Press();
  w.Run(12000);
  a.starting = true;  // alone: then nobody else's lobby matters
  b.leader = &b, b.system_link = true;
  w.Run(15000);
  CHECK(a.leader == &a && a.joins == 0);
  a.in_match = true;
  w.Run(5000);
  CHECK(!a.m.IsActive() && a.m.GetStatus() == Status::kNone && !a.search);
  b.leader = nullptr;
  c.Press();
  w.Run(12000);
  c.leader = nullptr;  // back to the main menu
  w.Run(5000);
  CHECK(!c.m.IsActive() && c.m.GetStatus() == Status::kNone);
  d.Press();
  w.Run(12000);
  d.system_link = false;  // the player chose OFFLINE
  w.Run(1000);
  CHECK(!d.m.IsActive() && d.m.GetStatus() == Status::kNone);
  e.cannot_open = true;
  e.Press();
  w.Run(25000);
  CHECK(!e.m.IsActive() && e.m.GetStatus() == Status::kFailed);
  w.Run(1000);
  e.Press();  // and again
  e.cannot_open = false;
  w.Run(12000);
  CHECK(e.m.GetStatus() == Status::kHosting);
}

// Any number of consoles, at the same moment or one after the other: within two minutes at the most nobody is alone.
static void Crowds() {
  int alone = 0, several = 0, runs = 0;
  int64_t slowest = 0, total = 0;
  for (unsigned seed = 1; seed <= 3000; ++seed) {
    World w;
    w.random.seed(seed);
    w.hear = 200 + int(seed % 5) * 500;
    const int n = 2 + int(seed % 7);
    std::vector<std::pair<int64_t, Console*>> press;
    for (int i = 0; i < n; ++i) {
      Console& c = w.Add(1 + w.random() % 0xFFFFFF, seed % 11 == 0 ? 2 : 1);
      press.push_back({w.now + (seed % 3 ? int64_t(w.random() % (seed % 3 == 1 ? 1000 : 20000)) : 0), &c});
    }
    const int64_t start = w.now;
    const auto done = [&] {
      return press.empty() && std::ranges::none_of(w.all, [](auto& c) { return c->m.IsActive(); });
    };
    while (w.now < start + 120000 && !done()) {
      std::erase_if(press, [&](auto& p) { return w.now >= p.first && (p.second->Press(), true); });
      w.Run(33);
    }
    ++runs;
    slowest = std::max(slowest, w.now - start), total += w.now - start;
    const auto groups = w.Groups();
    alone += groups.back() == w.all[0]->here;
    several += groups.size() > 1;
  }
  std::printf("%d crowds of 2 to 8: %d with somebody alone, %d in more than one lobby, %.1f s on average, %.1f s at most\n", runs, alone,
              several, double(total) / runs / 1000, double(slowest) / 1000);
  CHECK(alone == 0);
}

int main() {
  Simple();
  AHostWhoDoesNotLook();
  Refused();
  TheGameGoesOn();
  Crowds();
  std::printf(g_bad ? "%d wrong\n" : "all right\n", g_bad);
  return g_bad != 0;
}
