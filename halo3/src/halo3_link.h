// halo3 - System Link between consoles: the network the game sees when it is on (rex/system_link.h).
//
// The game's sockets are virtual. Every console has a random address of its own, 10.x.y.z, and each datagram travels in
// one of ours, from the one real UDP port. On a home network the consoles hear each other's broadcasts and there is
// nothing to set up. Over the internet they meet at a server (server/, docs/multiplayer.md), or at a friend's open port.
//
// The datagrams are halo-3-recomp's (github.com/george0815/halo-3-recomp, net/link.cpp, MIT, (c) 2026 George Hunter
// Shipman), which this file is adapted from: its PC version 0.75.0 at 30 frames a second and this port understand each
// other. Added here: what a console needs (a network that comes and goes, names looked up apart, routes that grow old)
// and a few datagrams of our own, which the PC version ignores:
//
//   "H3SL" 1 flags rate(2) build(4) from(4) to(4) from_port(2) to_port(2) data    a datagram of the game
//   "H3SC" 1 1 rate(2) build(4) from(4)                                          hello: I am here, every 5 s
//   "H3SC" 1 2 players others delay_ms(2) number(8)                              the server's ping
//   "H3SC" 1 3 from(4) number(8)                                                 its answer
//
// Nothing here needs the engine: tools/pruebas/halo3_link_test.cpp runs several consoles in one program.

#pragma once

#include <array>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <span>
#include <string>
#include <thread>
#include <vector>

#include <rex/system_link.h>

namespace halo3::link {

constexpr uint16_t kPort = 41001;
constexpr size_t kHelloSize = 16;

// What consoles must share to play together: FNV-1a of halo-3-recomp's version, "0.75.0", of the game's code as it
// loads it (0x82080000 to 0x8270E554, the imported functions emptied), and of a byte that is 0 at 30 frames a second.
constexpr uint32_t kBuild = 0xE96D1EE7;
constexpr uint16_t kRate = 30;

// The console's own network.
struct Network {
  bool up = false;
  uint32_t ip = 0, mask = 0;  // host byte order; 0: not known
};

struct Options {
  uint16_t port = kPort;
  uint32_t build = kBuild;
  uint16_t rate = kRate;
  std::string player_name;
  std::function<Network()> network;                    // asked every few seconds; none: always up
  std::function<void()> on_thread;                     // called at the start of each thread
  std::function<void(const std::string&)> log;
  std::vector<std::string> lan;                        // for tests: where broadcasts go, instead of the network's
};

struct State {
  enum class Server { kNone, kLooking, kUnknownName, kSilent, kHere };
  bool up = false;          // on a network, with the port open
  bool port_taken = false;
  int near = 0;             // consoles heard without a server in between
  int others = 0;           // consoles with another version of the game or of the port
  Server server = Server::kNone;
  int server_players = 0;   // this console included; 0: it is a friend's game, not a server
  int server_ms = -1;
};

class Link final : public rex::ISystemLink {
 public:
  explicit Link(Options options);
  ~Link() override { Stop(); }

  void Start();
  void Stop();

  // Addresses or names, each with :port if it is another, separated by commas or spaces. At once.
  void SetServers(const std::string& list);
  State GetState();

  // rex::ISystemLink
  bool IsUp() override { return up_.load(std::memory_order_relaxed); }
  uint32_t GetLocalIp() override { return local_ip_; }
  std::string GetPlayerName() override { return options_.player_name; }
  void FillRandom(std::span<uint8_t> out) override;
  bool Send(uint16_t source_port, uint32_t to_ip, uint16_t to_port, std::span<const uint8_t> data, bool secure) override;
  void Bind(uint16_t port) override;
  void Unbind(uint16_t port) override;
  bool Receive(uint16_t port, Datagram& datagram, int timeout_ms) override;
  bool IsPending(uint16_t port) override;

 private:
  struct Endpoint {  // host byte order
    uint32_t ip = 0;
    uint16_t port = 0;
    auto operator<=>(const Endpoint&) const = default;
  };
  // Where a console is.
  struct Route {
    Endpoint at;
    bool relayed = false;  // heard through a server or another console
    int64_t heard = 0;
  };
  struct Server {
    std::string name;          // empty: it found us, on our own network
    uint16_t port = kPort;
    Endpoint at;               // ip 0: not known yet
    bool failed = false;       // the name does not exist, or nobody could be asked
    int64_t asked = 0;         // when the name was last looked up; 0: never
    int64_t heard = 0;
    int ms = -1, players = 0, others = 0;
  };

  void ReceiveLoop();
  void LookUpLoop();
  void CheckNetwork(int64_t now);
  bool Open();
  void Close();
  void Hear(const uint8_t* packet, size_t size, Endpoint from, int64_t now);
  bool OnOurNetwork(Endpoint e) const;
  void Learn(uint32_t ip, Endpoint from, bool relayed, int64_t now);
  std::array<uint8_t, kHelloSize> MakeHello() const;
  void Hello(int64_t now);
  std::vector<Endpoint> Everyone();                     // with mutex_ held
  void Transmit(Endpoint to, const uint8_t* packet, size_t size);
  void Log(const std::string& text) { if (options_.log) options_.log(text); }

  Options options_;
  uint32_t local_ip_ = 0;
  std::atomic<bool> up_{false}, stop_{false};
  std::thread receiver_, looker_;

  std::mutex socket_mutex_;  // the real socket: sending and opening a new one
  intptr_t socket_ = -1;

  std::mutex mutex_;         // everything below
  std::condition_variable arrived_, changed_;
  std::map<uint16_t, std::deque<Datagram>> ports_;
  std::map<uint32_t, Route> routes_;
  std::map<uint32_t, int64_t> others_;  // consoles of another version, and when they were last heard
  std::vector<Server> servers_;
  std::vector<Endpoint> lan_;
  bool port_taken_ = false, other_said_ = false;

  // The receiver's own
  Network network_;
  int misses_ = 0, soon_ = 0;  // hellos to send closer together
  int64_t next_check_ = 0, next_hello_ = 0;
  bool broken_ = false;
};

// "address", "address:port", "name:port". False if it cannot be one.
bool ParseServer(const std::string& text, std::string& name, uint16_t& port);

// What SetServers keeps of a list, written as "one, another"; empty if nothing in it can be a server.
std::string CleanServers(const std::string& list);

// A name as the game can show it: 15 plain letters, digits and signs at most, accents taken off. Can come out empty.
std::string PlayerName(const std::string& utf8);

}  // namespace halo3::link
