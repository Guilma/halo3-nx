// System Link on a PC: several consoles in one program, talking over 127.0.0.1 only. No game file, no engine.
// Usage: halo3_link_test [seconds of the long part] [port of a server started with --bind 127.0.0.1].
// How to build it: tools/README.md.

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <memory>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "../../halo3/src/halo3_link.h"
#include "xam/link_sockets.h"

using halo3::link::Link;
using halo3::link::Network;
using halo3::link::Options;
using halo3::link::State;
using namespace rex::xam;
using Bytes = std::vector<uint8_t>;

static std::atomic<int> g_bad{0};
#define CHECK(x) \
  do { \
    if (!(x)) { \
      std::printf("BAD line %d: %s\n", __LINE__, #x); \
      ++g_bad; \
    } \
  } while (0)

static bool Until(const std::function<bool()>& done, int ms = 4000) {
  const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
  while (std::chrono::steady_clock::now() < end) {
    if (done()) return true;
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
  return done();
}
static void Sleep(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }
static Bytes Text(const std::string& s) { return {s.begin(), s.end()}; }

// A plain UDP socket: a stranger, or a server.
struct Raw {
  int s = socket(AF_INET, SOCK_DGRAM, 0);
  uint16_t port = 0;
  Raw() {
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    bind(s, (sockaddr*)&a, sizeof(a));
    socklen_t n = sizeof(a);
    getsockname(s, (sockaddr*)&a, &n);
    port = ntohs(a.sin_port);
    timeval t{0, 20000};
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &t, sizeof(t));
  }
  ~Raw() { close(s); }
  void Send(uint16_t to, const Bytes& b) {
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    a.sin_port = htons(to);
    sendto(s, b.data(), b.size(), 0, (sockaddr*)&a, sizeof(a));
  }
  Bytes Receive() {
    Bytes b(4096);
    const ssize_t n = recv(s, b.data(), b.size(), 0);
    b.resize(n > 0 ? size_t(n) : 0);
    return b;
  }
  // The first datagram that begins so.
  Bytes Wait(const Bytes& start, int ms = 4000) {
    const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
    while (std::chrono::steady_clock::now() < end) {
      Bytes b = Receive();
      if (b.size() >= start.size() && std::equal(start.begin(), start.end(), b.begin())) return b;
    }
    return {};
  }
};
static uint16_t FreePort() {
  Raw r;
  return r.port;
}

static std::unique_ptr<Link> Console(uint16_t port, const std::vector<uint16_t>& neighbours, const std::string& servers = "",
                                     std::function<Network()> network = {}, uint32_t build = halo3::link::kBuild) {
  Options o;
  o.port = port;
  o.build = build;
  o.network = std::move(network);
  for (const uint16_t n : neighbours) o.lan.push_back("127.0.0.1:" + std::to_string(n));
  if (o.lan.empty()) o.lan.push_back("127.0.0.1:9");  // nobody: never the real network
  auto link = std::make_unique<Link>(std::move(o));
  link->SetServers(servers);
  link->Start();
  return link;
}
static bool Take(Link& link, uint16_t port, rex::ISystemLink::Datagram& d, int ms = 2000) { return link.Receive(port, d, ms); }

static void Addresses() {
  uint8_t x[kXnAddrSize];
  WriteXnAddr(x, 0x0A0B0C0D);
  CHECK(ReadXnAddr(x) == 0x0A0B0C0D);
  const uint8_t wanted[24] = {10, 11, 12, 13, 0, 0, 0, 0, 0, 0, 0x00, 0x22, 0x48, 11, 12, 13, 10, 11, 12, 13, 'H', '3', 'S', 'L'};
  CHECK(std::memcmp(x, wanted, sizeof(wanted)) == 0);
  std::memset(x, 0, 4);
  CHECK(ReadXnAddr(x) == 0x0A0B0C0D);
  std::memset(x + 16, 0, 20);
  CHECK(ReadXnAddr(x) == 0x0A0B0C0D);
  std::memset(x, 0, sizeof(x));
  CHECK(ReadXnAddr(x) == 0);
  CHECK(ToSecureAddress(0x0A0B0C0D) == 0x000B0C0D && IsSecureAddress(0x000B0C0D) && !IsSecureAddress(0) && !IsSecureAddress(0x0A0B0C0D));
  CHECK(ToConsoleAddress(0x000B0C0D) == 0x0A0B0C0D && ToConsoleAddress(0x0A0B0C0D) == 0x0A0B0C0D);

  std::string name;
  uint16_t port = 0;
  CHECK(halo3::link::ParseServer("halo.example.net", name, port) && name == "halo.example.net" && port == 41001);
  CHECK(halo3::link::ParseServer("192.168.1.20:5000", name, port) && name == "192.168.1.20" && port == 5000);
  for (const char* bad : {"", ":5", "a:", "a:0", "a:65536", "a:12x", "a b", "http://a", "é.net", "a:123456", "1.2.3", "192.168.1.256", "1234"}) {
    CHECK(!halo3::link::ParseServer(bad, name, port));
  }
}

static void Names() {
  using halo3::link::CleanServers;
  using halo3::link::PlayerName;
  CHECK(CleanServers(" halo.example.net ,, 192.168.1.20:5000;a:41001 \n") == "halo.example.net, 192.168.1.20:5000, a");
  CHECK(CleanServers("http://x \"y\" 1.2.3").empty() && CleanServers("").empty());
  CHECK(CleanServers("a b c d e f g h i j") == "a, b, c, d, e, f, g, h");
  CHECK(PlayerName("Zoé") == "Zoe" && PlayerName("ÀÉÎÕÜßçÿ") == "AEIOUscy" && PlayerName("  a b ") == "a b");
  CHECK(PlayerName("123456789012345678") == "123456789012345" && PlayerName("12345678901234 67") == "12345678901234");
  CHECK(PlayerName("日本").empty() && PlayerName("★ Max").compare("Max") == 0 && PlayerName("\xC3").empty() && PlayerName("\n\x01").empty());
}

static void TwoConsoles() {
  const uint16_t pa = FreePort(), pb = FreePort();
  auto a = Console(pa, {pa, pb}), b = Console(pb, {pa, pb});
  CHECK(a->GetLocalIp() != b->GetLocalIp() && a->GetLocalIp() >> 24 == 10);
  CHECK(Until([&] { return a->GetState().near == 1 && b->GetState().near == 1; }));
  CHECK(a->IsUp() && b->IsUp());

  LinkSockets sa, sb;
  CHECK(sa.Open(2, 1, 6).error == 10043 && sa.Open(23, 2, 17).error == 10047);
  const uint32_t search_a = sa.Open(2, 2, 17).value, search_b = sb.Open(2, 2, 17).value;
  const uint32_t game_a = sa.Open(2, 2, 254).value, game_b = sb.Open(2, 2, 254).value;
  CHECK(!sa.Bind(*a, search_a, 1001).error && !sb.Bind(*b, search_b, 1001).error);
  CHECK(!sa.Bind(*a, game_a, 1000).error && !sb.Bind(*b, game_b, 1000).error);
  CHECK(sa.Bind(*a, sa.Open(2, 2, 17).value, 1000).error == 10048);
  for (const uint32_t s : {search_a, game_a}) CHECK(!sa.SetNonBlocking(s, true).error);
  for (const uint32_t s : {search_b, game_b}) CHECK(!sb.SetNonBlocking(s, true).error);
  CHECK(sa.Close(*a, 77).error == 10038 && sa.SetNonBlocking(77, true).error == 10038);

  // Nothing there yet
  uint8_t buffer[2048];
  LinkSockets::Address from;
  CHECK(sb.Receive(*b, search_b, buffer, &from).error == 10035);

  // A search to everyone, and its answer to the one who asked
  const LinkSockets::Address everyone{0xFFFFFFFF, 1001};
  CHECK(sa.Send(*a, search_a, Text("who has a game?"), &everyone).value == 15);
  CHECK(Until([&] { return sb.IsPending(*b, search_b).value == 1; }));
  CHECK(sb.Receive(*b, search_b, buffer, &from).value == 15 && std::memcmp(buffer, "who has a game?", 15) == 0);
  CHECK(from.ip == a->GetLocalIp() && from.port == 1001);
  CHECK(sb.Send(*b, search_b, Text("I do"), &from).value == 4);
  CHECK(Until([&] { return sa.Receive(*a, search_a, buffer, &from).value == 4; }));
  CHECK(from.ip == b->GetLocalIp());

  // The session: what goes to the secure address comes from the secure address
  uint8_t x[kXnAddrSize];
  WriteXnAddr(x, b->GetLocalIp());
  const LinkSockets::Address secure{ToSecureAddress(ReadXnAddr(x)), 1000};
  CHECK(IsSecureAddress(secure.ip));
  CHECK(sa.Send(*a, game_a, Text("join"), &secure).value == 4);
  CHECK(Until([&] { return sb.Receive(*b, game_b, buffer, &from).value == 4; }));
  CHECK(from.ip == ToSecureAddress(a->GetLocalIp()) && from.port == 1000);
  CHECK(sb.Receive(*b, search_b, buffer, &from).error == 10035);  // one port does not hear the other

  // Sizes
  CHECK(sa.Send(*a, game_a, Bytes(1500, 7), &secure).value == 1500);
  CHECK(Until([&] { return sb.Receive(*b, game_b, buffer, &from).value == 1500; }));
  CHECK(sa.Send(*a, game_a, Bytes(1501, 7), &secure).error == 10040);
  CHECK(sa.Send(*a, game_a, Bytes(100, 7), &secure).value == 100);
  Until([&] { return sb.IsPending(*b, game_b).value == 1; });
  CHECK(sb.Receive(*b, game_b, {buffer, 10}, &from).error == 10040);
  CHECK(sa.Send(*a, game_a, Bytes(), &secure).value == 0);
  CHECK(Until([&] { return sb.IsPending(*b, game_b).value == 1; }));
  CHECK(sb.Receive(*b, game_b, buffer, &from).value == 0 && from.port == 1000);

  // connect, send without an address, select, a free port
  const uint32_t other = sa.Open(2, 2, 0).value;
  CHECK(sa.Send(*a, other, Text("x"), nullptr).error == 10039);
  CHECK(!sa.Connect(other, secure).error && sa.Send(*a, other, Text("x"), nullptr).value == 1);
  LinkSockets::Address mine;
  CHECK(!sa.GetName(*a, other, mine).error && mine.port >= 49152 && mine.ip == a->GetLocalIp());
  std::vector<uint32_t> readers{search_b, game_b}, writers;
  CHECK(sb.Select(*b, readers, writers, 2000).value == 1 && readers == std::vector<uint32_t>{game_b});
  CHECK(sb.Receive(*b, game_b, buffer, &from).value == 1 && from.port == mine.port);
  readers = {search_b, game_b};
  CHECK(sb.Select(*b, readers, writers, 30).value == 0 && readers.empty());
  writers = {game_b};
  CHECK(sb.Select(*b, readers, writers, 0).value == 1 && writers.size() == 1);
  readers = {77};
  CHECK(sb.Select(*b, readers, writers, 0).error == 10038);

  // A socket that waits, closed by another thread
  const uint32_t waits = sb.Open(2, 2, 17).value;
  sb.Bind(*b, waits, 1002);
  std::thread closer([&] { Sleep(100); sb.Close(*b, waits); });
  CHECK(sb.Receive(*b, waits, buffer, &from).error == 10038);
  closer.join();

  // Keys
  CHECK(sa.GetKey() == 0);
  sa.RegisterKey(5), sa.RegisterKey(5), sa.RegisterKey(6), sa.UnregisterKey(5);
  CHECK(sa.GetKey() == 6);

  // Random numbers: different everywhere, but for the four bytes that place the game's memory
  uint8_t r1[20], r2[20], r3[4];
  a->FillRandom(r1), b->FillRandom(r2), a->FillRandom(r3);
  CHECK(std::memcmp(r1, r2, 20) != 0 && std::memcmp(r1, r1 + 8, 8) != 0);
  CHECK(r3[0] == 0xBB && r3[3] == 0xBB);
}

// A console that only knows the host: what it sends to the third one goes through the host, once.
static void ThroughTheHost() {
  const uint16_t ph = FreePort(), pa = FreePort(), pb = FreePort();
  auto host = Console(ph, {}), a = Console(pa, {ph}), b = Console(pb, {ph});
  for (Link* l : {host.get(), a.get(), b.get()}) l->Bind(1000);
  CHECK(Until([&] { return host->GetState().near == 2; }));
  rex::ISystemLink::Datagram d;
  CHECK(a->Send(1000, b->GetLocalIp(), 1000, Text("hello b"), true));
  CHECK(Take(*b, 1000, d) && d.source_ip == a->GetLocalIp() && d.secure && d.data == Text("hello b"));
  CHECK(!host->IsPending(1000));
  CHECK(b->Send(1000, a->GetLocalIp(), 1000, Text("hello a"), false));
  CHECK(Take(*a, 1000, d) && d.source_ip == b->GetLocalIp() && !d.secure);
  CHECK(!a->Receive(1000, d, 50) && !b->Receive(1000, d, 50));
}

static void Strangers() {
  const uint16_t pa = FreePort(), pb = FreePort();
  auto a = Console(pa, {pb}), b = Console(pb, {pa}, "", {}, 0x12345678);
  a->Bind(1001), b->Bind(1001);
  CHECK(Until([&] { return a->GetState().others == 1 && b->GetState().others == 1; }));
  CHECK(a->GetState().near == 0);
  rex::ISystemLink::Datagram d;
  b->Send(1001, rex::ISystemLink::kEveryone, 1001, Text("x"), false);
  CHECK(!a->Receive(1001, d, 200));
  // Rubbish, cut headers, other versions, an address that is no console's: nothing arrives, nothing breaks
  Raw r;
  Bytes good = {'H', '3', 'S', 'L', 1, 0, 0, 30, 0xE9, 0x6D, 0x1E, 0xE7, 10, 1, 2, 3, 255, 255, 255, 255, 3, 0xE9, 3, 0xE9, 'o', 'k'};
  std::srand(1);
  for (int i = 0; i < 3000; ++i) {
    Bytes b2(size_t(std::rand() % 1600));
    for (auto& c : b2) c = uint8_t(std::rand());
    if (i % 2 && b2.size() > 4) std::memcpy(b2.data(), i % 4 == 1 ? "H3SL" : "H3SC", 4);
    if (i % 2 && b2.size() > 5) b2[4] = 1;
    r.Send(pa, b2);
    if (i % 100 == 0) Sleep(1);
  }
  for (size_t n = 0; n < 24; ++n) r.Send(pa, Bytes(good.begin(), good.begin() + long(n)));
  for (const auto& [at, value] : {std::pair<size_t, uint8_t>{4, 2}, {7, 60}, {8, 0}, {12, 11}, {15, 0}, {15, 255}}) {
    Bytes b2 = good;
    b2[at] = value;
    r.Send(pa, b2);
  }
  CHECK(!a->Receive(1001, d, 200));
  r.Send(pa, good);
  CHECK(Take(*a, 1001, d) && d.data == Text("ok") && d.source_ip == 0x0A010203 && d.source_port == 1001);
  // A port nobody reads keeps the newest 512
  for (int i = 0; i < 700; ++i) {
    Bytes b2 = good;
    b2.push_back(uint8_t(i >> 8)), b2.push_back(uint8_t(i));
    r.Send(pa, b2);
    if (i % 50 == 0) Sleep(2);
  }
  Sleep(200);
  int n = 0, last = 0;
  while (a->Receive(1001, d, 0)) ++n, last = d.data[2] << 8 | d.data[3];
  CHECK(n == 512 && last == 699);
}

static void AServer() {
  Raw server, stranger;
  const uint16_t pa = FreePort();
  auto a = Console(pa, {}, "127.0.0.1:" + std::to_string(server.port));
  CHECK(Until([&] { return a->GetState().up; }) && a->GetState().server == State::Server::kSilent);
  a->Bind(1000);
  const Bytes hello = server.Wait({'H', '3', 'S', 'C', 1, 1});
  CHECK(hello.size() == 16 && hello[7] == 30);
  const Bytes ping = {'H', '3', 'S', 'C', 1, 2, 3, 1, 0, 42, 1, 2, 3, 4, 5, 6, 7, 8};
  server.Send(pa, ping);
  const Bytes pong = server.Wait({'H', '3', 'S', 'C', 1, 3});
  CHECK(pong.size() == 18 && Bytes(pong.begin() + 10, pong.end()) == Bytes(ping.begin() + 10, ping.end()));
  CHECK(pong.size() == 18 && std::equal(pong.begin() + 6, pong.begin() + 10, hello.begin() + 12));
  State s = a->GetState();
  CHECK(s.server == State::Server::kHere && s.server_players == 3 && s.others == 1 && s.server_ms == 42);
  // Somebody else gets no answer
  stranger.Send(pa, ping);
  CHECK(stranger.Wait({'H', '3', 'S', 'C'}, 300).empty());

  // A console behind the server: the route is the server, until it is heard directly, and again 5 s after that stops
  Raw direct;
  Bytes game = {'H', '3', 'S', 'L', 1, 2, 0, 30, 0xE9, 0x6D, 0x1E, 0xE7, 10, 1, 2, 3, 255, 255, 255, 255, 3, 0xE8, 3, 0xE8, 'a'};
  rex::ISystemLink::Datagram d;
  server.Send(pa, game);
  CHECK(Take(*a, 1000, d));
  a->Send(1000, 0x0A010203, 1000, Text("one"), false);
  CHECK(!server.Wait({'H', '3', 'S', 'L'}).empty());
  game[5] = 0;
  direct.Send(pa, game);
  CHECK(Take(*a, 1000, d));
  game[5] = 2;
  server.Send(pa, game);
  CHECK(Take(*a, 1000, d));
  a->Send(1000, 0x0A010203, 1000, Text("two"), false);
  CHECK(!direct.Wait({'H', '3', 'S', 'L'}).empty() && server.Wait({'H', '3', 'S', 'L'}, 200).empty());
  Sleep(3200);  // silent: both
  a->Send(1000, 0x0A010203, 1000, Text("three"), false);
  CHECK(!direct.Wait({'H', '3', 'S', 'L'}).empty() && !server.Wait({'H', '3', 'S', 'L'}).empty());
  Sleep(2000);
  server.Send(pa, game);
  CHECK(Take(*a, 1000, d));
  a->Send(1000, 0x0A010203, 1000, Text("four"), false);
  CHECK(!server.Wait({'H', '3', 'S', 'L'}).empty());
  while (!direct.Receive().empty()) {}
  a->Send(1000, 0x0A010203, 1000, Text("five"), false);
  CHECK(direct.Wait({'H', '3', 'S', 'L'}, 200).empty());

  // Names, and none at all
  a->SetServers("localhost:" + std::to_string(server.port) + ", ,nonsense::, localhost:" + std::to_string(server.port));
  while (!server.Receive().empty()) {}
  CHECK(!server.Wait({'H', '3', 'S', 'C', 1, 1}).empty());
  a->SetServers("no-such-name.invalid");
  CHECK(Until([&] { return a->GetState().server == State::Server::kUnknownName; }, 8000));
  a->SetServers("");
  CHECK(a->GetState().server == State::Server::kNone);
  while (!server.Receive().empty()) {}
  CHECK(server.Wait({'H', '3', 'S', 'C', 1, 1}, 1800).empty());
}

// A server on our own network, which nobody typed: it heard our broadcast.
static void AServerAtHome() {
  Raw server, stranger;
  const uint16_t pa = FreePort();
  auto a = Console(pa, {server.port});
  a->Bind(1000);
  CHECK(Until([&] { return a->GetState().up; }) && a->GetState().server == State::Server::kNone);
  CHECK(!server.Wait({'H', '3', 'S', 'C', 1, 1}).empty());
  const Bytes ping = {'H', '3', 'S', 'C', 1, 2, 2, 0, 0xFF, 0xFF, 1, 2, 3, 4, 5, 6, 7, 8};
  stranger.Send(pa, ping);
  CHECK(stranger.Wait({'H', '3', 'S', 'C'}, 300).empty() && a->GetState().server == State::Server::kNone);
  server.Send(pa, ping);
  CHECK(!server.Wait({'H', '3', 'S', 'C', 1, 3}).empty());
  const State s = a->GetState();
  CHECK(s.server == State::Server::kHere && s.server_players == 2 && s.server_ms == -1);
  const Bytes game = {'H', '3', 'S', 'L', 1, 2, 0, 30, 0xE9, 0x6D, 0x1E, 0xE7, 10, 1, 2, 3, 255, 255, 255, 255, 3, 0xE8, 3, 0xE8, 'a'};
  rex::ISystemLink::Datagram d;
  server.Send(pa, game);
  CHECK(Take(*a, 1000, d) && d.source_ip == 0x0A010203);
  a->Send(1000, 0x0A010203, 1000, Text("back"), false);
  CHECK(!server.Wait({'H', '3', 'S', 'L'}).empty());
}

// The network that comes and goes, and a port somebody has.
static void Wifi() {
  const uint16_t pa = FreePort(), pb = FreePort();
  std::atomic<bool> there{false};
  std::atomic<uint32_t> ip{0xC0A80102};
  auto a = Console(pa, {pb}, "", [&] { return Network{there, ip, 0xFFFFFF00}; }), b = Console(pb, {pa});
  Sleep(400);
  CHECK(!a->IsUp() && !a->GetState().up);
  CHECK(a->Send(1, rex::ISystemLink::kEveryone, 1, Text("x"), false));  // into nothing
  there = true;
  CHECK(Until([&] { return a->IsUp() && b->GetState().near == 1; }));
  there = false;
  CHECK(Until([&] { return !a->IsUp(); }, 6000));
  there = true;
  CHECK(Until([&] { return a->IsUp(); }));
  ip = 0xC0A80103;  // another network: a new socket, and everything works again
  Sleep(3300);
  a->Bind(5), b->Bind(5);
  rex::ISystemLink::Datagram d;
  a->Send(5, rex::ISystemLink::kEveryone, 5, Text("again"), false);
  CHECK(Take(*b, 5, d) && d.data == Text("again"));
}
static void PortTaken() {
  const uint16_t pa = FreePort();
  int s = socket(AF_INET, SOCK_DGRAM, 0);
  sockaddr_in x{};
  x.sin_family = AF_INET;
  x.sin_port = htons(pa);
  bind(s, (sockaddr*)&x, sizeof(x));
  auto a = Console(pa, {});
  CHECK(Until([&] { return a->GetState().port_taken; }) && !a->IsUp());
  close(s);
  CHECK(Until([&] { return a->IsUp() && !a->GetState().port_taken; }, 5000));
}

// Sixteen consoles that all talk to each other, 30 times a second, from several threads, while two come and go.
static void ManyConsoles(int seconds) {
  constexpr int kConsoles = 16;
  std::vector<uint16_t> ports;
  for (int i = 0; i < kConsoles; ++i) ports.push_back(FreePort());
  std::vector<std::unique_ptr<Link>> c;
  for (int i = 0; i < kConsoles; ++i) {
    c.push_back(Console(ports[size_t(i)], ports));
    c.back()->Bind(1000);
  }
  CHECK(Until([&] {
    for (auto& l : c) if (l->GetState().near != kConsoles - 1) return false;
    return true;
  }, 10000));
  std::atomic<bool> stop{false};
  std::atomic<uint64_t> sent{0}, got{0}, wrong{0};
  std::vector<std::thread> threads;
  for (int i = 0; i < kConsoles - 2; ++i) {
    threads.emplace_back([&, i] {
      rex::ISystemLink::Datagram d;
      auto next = std::chrono::steady_clock::now();
      while (!stop) {
        for (int j = 0; j < kConsoles - 2; ++j) {
          if (j == i) continue;
          Bytes b(200, uint8_t(i));
          b[0] = uint8_t(j);
          c[size_t(i)]->Send(1000, c[size_t(j)]->GetLocalIp(), 1000, b, true);
          ++sent;
        }
        next += std::chrono::milliseconds(33);
        while (std::chrono::steady_clock::now() < next) {
          if (c[size_t(i)]->Receive(1000, d, 2)) {
            ++got;
            wrong += d.data.size() != 200 || d.data[0] != i || d.source_ip != c[d.data[1]]->GetLocalIp();
          }
        }
      }
    });
  }
  std::thread come_and_go([&] {
    while (!stop) {
      for (size_t i : {size_t(kConsoles - 2), size_t(kConsoles - 1)}) {
        c[i]->Stop();
        Sleep(150);
        c[i]->Start();
        c[i]->SetServers(i % 2 ? "127.0.0.1:9" : "");
      }
    }
  });
  Sleep(seconds * 1000);
  stop = true;
  for (auto& t : threads) t.join();
  come_and_go.join();
  std::printf("16 consoles, %d s: %llu sent, %llu received, %llu wrong\n", seconds, (unsigned long long)sent.load(),
              (unsigned long long)got.load(), (unsigned long long)wrong.load());
  CHECK(wrong == 0 && got > sent * 98 / 100);
}

// Six consoles that know nothing but the server: a game of 30 datagrams a second between each two of them.
static void ThroughTheServer(const std::string& server) {
  constexpr int kConsoles = 6, kRounds = 120;
  std::vector<std::unique_ptr<Link>> c;
  for (int i = 0; i < kConsoles; ++i) {
    c.push_back(Console(FreePort(), {}, server));
    for (uint16_t port : {1000, 1001}) c.back()->Bind(port);
  }
  CHECK(Until([&] {
    for (auto& l : c) {
      const State s = l->GetState();
      if (s.server != State::Server::kHere || s.server_players != kConsoles) return false;
    }
    return true;
  }, 12000));
  rex::ISystemLink::Datagram d;
  c[0]->Send(1001, rex::ISystemLink::kEveryone, 1001, Text("who has a game?"), false);
  for (int i = 1; i < kConsoles; ++i) {
    CHECK(Take(*c[size_t(i)], 1001, d) && d.source_ip == c[0]->GetLocalIp());
    CHECK(c[size_t(i)]->Send(1001, d.source_ip, 1001, Text("I do"), false));
    CHECK(Take(*c[0], 1001, d) && d.source_ip == c[size_t(i)]->GetLocalIp());
  }
  int got = 0;
  for (int round = 0; round < kRounds; ++round) {
    for (auto& from : c) {
      for (auto& to : c) {
        if (from != to) from->Send(1000, to->GetLocalIp(), 1000, Bytes(400, uint8_t(round)), true);
      }
    }
    Sleep(33);
    for (auto& l : c) while (l->Receive(1000, d, 0)) got += d.secure && d.data == Bytes(400, d.data[0]);
  }
  Sleep(300);
  for (auto& l : c) while (l->Receive(1000, d, 0)) ++got;
  const int sent = kRounds * kConsoles * (kConsoles - 1);
  std::printf("through the server: %d sent, %d received, %d ms\n", sent, got, c[0]->GetState().server_ms);
  CHECK(got >= sent * 99 / 100 && got <= sent && c[0]->GetState().near == 0);
}

int main(int n, char** v) {
  // The parts do not depend on each other: all at once.
  Addresses();
  Names();
  std::vector<std::thread> parts;
  for (void (*part)() : {TwoConsoles, ThroughTheHost, Strangers, AServer, AServerAtHome, Wifi, PortTaken}) parts.emplace_back(part);
  for (auto& p : parts) p.join();
  if (n > 2) ThroughTheServer(std::string("127.0.0.1:") + v[2]);
  ManyConsoles(n > 1 ? std::atoi(v[1]) : 5);
  std::printf(g_bad ? "%d wrong\n" : "all right\n", g_bad.load());
  return g_bad != 0;
}
