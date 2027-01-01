#include "halo3_link.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <random>
#include <set>
#include <string_view>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cerrno>
#endif
#ifdef __SWITCH__
extern "C" {
#include <switch/kernel/random.h>
}
#endif

namespace halo3::link {
namespace {

#ifdef _WIN32
constexpr int kNow = 0;  // Windows keeps UDP sends short by itself
using Length = int;
void CloseSocket(intptr_t s) { closesocket(SOCKET(s)); }
int Poll(intptr_t s, int ms) {
  WSAPOLLFD p{SOCKET(s), POLLIN, 0};
  return WSAPoll(&p, 1, ms);
}
bool OnlyEmpty() {  // or a player's port that closed, which Windows tells here
  const int e = WSAGetLastError();
  return e == WSAEWOULDBLOCK || e == WSAEINTR || e == WSAECONNRESET || e == WSAENETRESET || e == WSAEMSGSIZE;
}
void DoNotBlock(intptr_t s) {
  u_long yes = 1;
  ioctlsocket(SOCKET(s), FIONBIO, &yes);
}
#else
constexpr int kNow = MSG_DONTWAIT;  // a full queue drops the datagram: the game never waits for the network
using Length = socklen_t;
void CloseSocket(intptr_t s) { close(int(s)); }
int Poll(intptr_t s, int ms) {
  pollfd p{int(s), POLLIN, 0};
  const int n = poll(&p, 1, ms);
  return n > 0 && (p.revents & POLLNVAL) ? -1 : n;
}
bool OnlyEmpty() { return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR || errno == ECONNREFUSED; }
void DoNotBlock(intptr_t) {}
#endif

constexpr uint32_t kGame = 0x4833534C;     // "H3SL"
constexpr uint32_t kControl = 0x48335343;  // "H3SC"
constexpr uint8_t kVersion = 1;
constexpr uint8_t kHello = 1, kPing = 2, kPong = 3;
constexpr uint8_t kSecure = 1, kRelayed = 2;
constexpr size_t kHeader = 24, kPingSize = 18, kPongSize = 18;
constexpr size_t kMostData = 1500;    // the game's datagrams fit one of Ethernet's
constexpr size_t kMostQueued = 512;   // for a port; the oldest goes
constexpr size_t kMostRoutes = 256;   // anybody on the network can invent consoles
constexpr size_t kMostServers = 8;

constexpr int64_t kCheckMs = 3000, kCheckAgainMs = 1000;
constexpr int64_t kHelloMs = 5000, kHelloSoonMs = 1500;
constexpr int64_t kHereMs = 12000;       // heard so recently: here
constexpr int64_t kDirectStaysMs = 5000;  // a route without a relay is kept while it is alive
constexpr int64_t kDoubtMs = 3000;       // a route silent for so long: the servers get the datagram too
constexpr int64_t kSleptMs = 3000;       // the loop turns five times a second: the console slept
constexpr int64_t kLookAgainMs = 20000, kLookNewMs = 600000;

int64_t Now() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

void Put16(uint8_t* p, uint16_t v) { p[0] = uint8_t(v >> 8), p[1] = uint8_t(v); }
void Put32(uint8_t* p, uint32_t v) { Put16(p, uint16_t(v >> 16)), Put16(p + 2, uint16_t(v)); }
uint16_t Get16(const uint8_t* p) { return uint16_t(p[0] << 8 | p[1]); }
uint32_t Get32(const uint8_t* p) { return uint32_t(Get16(p)) << 16 | Get16(p + 2); }

sockaddr_in Native(uint32_t ip, uint16_t port) {
  sockaddr_in a{};
  a.sin_family = AF_INET;
  a.sin_addr.s_addr = htonl(ip);
  a.sin_port = htons(port);
  return a;
}

bool Numeric(const std::string& name, uint32_t& ip) {
  in_addr a{};
  if (inet_pton(AF_INET, name.c_str(), &a) != 1) {
    return false;
  }
  ip = ntohl(a.s_addr);
  return true;
}

void RandomBytes(std::span<uint8_t> out) {
#ifdef __SWITCH__
  // std::random_device is a fixed sequence there: every console would have the same address.
  randomGet(out.data(), out.size());
#else
  std::random_device random;
  for (size_t i = 0; i < out.size(); i += 4) {
    const uint32_t v = random();
    std::memcpy(&out[i], &v, std::min<size_t>(4, out.size() - i));
  }
#endif
}

// A console's address: 10.x.y.z, never one that ends in 0 or 255.
uint32_t RandomIp() {
  uint8_t b[4];
  RandomBytes(b);
  return 0x0A000000u | uint32_t(b[0]) << 16 | uint32_t(b[1]) << 8 | (1 + b[2] % 254u);
}
bool IsConsole(uint32_t ip) { return ip >> 24 == 10 && (ip & 0xFF) != 0 && (ip & 0xFF) != 0xFF; }

}  // namespace

bool ParseServer(const std::string& text, std::string& name, uint16_t& port) {
  name = text;
  port = kPort;
  if (const size_t colon = text.rfind(':'); colon != text.npos) {
    name = text.substr(0, colon);
    const std::string digits = text.substr(colon + 1);
    if (digits.empty() || digits.size() > 5 || digits.find_first_not_of("0123456789") != digits.npos) {
      return false;
    }
    const int number = std::stoi(digits);
    if (number < 1 || number > 65535) {
      return false;
    }
    port = uint16_t(number);
  }
  if (uint32_t ip = 0; name.find_first_not_of("0123456789.") == name.npos && !Numeric(name, ip)) {
    return false;  // an address with a mistake in it: no name looks so
  }
  return !name.empty() && name.size() <= 253 &&
         std::ranges::all_of(name, [](unsigned char c) {
           return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '-' || c == '_';
         });
}

namespace {
// Each part of a list, until `each` says enough.
void ForEachServer(const std::string& list, const std::function<bool(std::string, uint16_t)>& each) {
  for (size_t i = 0; i < list.size();) {
    const size_t end = std::min(list.find_first_of(", ;\t\r\n", i), list.size());
    std::string name;
    uint16_t port = 0;
    if (end > i && ParseServer(list.substr(i, end - i), name, port) && !each(std::move(name), port)) {
      return;
    }
    i = end + 1;
  }
}
}  // namespace

std::string CleanServers(const std::string& list) {
  std::string out;
  size_t count = 0;
  ForEachServer(list, [&](const std::string& name, uint16_t port) {
    out += (out.empty() ? "" : ", ") + name + (port == kPort ? "" : ":" + std::to_string(port));
    return ++count < kMostServers;
  });
  return out;
}

std::string PlayerName(const std::string& utf8) {
  // U+00C0 to U+00FF without their accents
  static constexpr std::string_view kPlain = "AAAAAAACEEEEIIIIDNOOOOO*OUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty";
  std::string name;
  for (size_t i = 0; i < utf8.size(); ++i) {
    const auto c = static_cast<unsigned char>(utf8[i]);
    if (c >= 0x20 && c < 0x7F) {
      name += char(c);
    } else if (c == 0xC3 && i + 1 < utf8.size() && (utf8[i + 1] & 0xC0) == 0x80) {
      name += kPlain[size_t(utf8[++i] & 0x3F)];
    }
  }
  const size_t start = name.find_first_not_of(' ');
  name = start == name.npos ? std::string() : name.substr(start, 15);
  name.erase(name.find_last_not_of(' ') + 1);
  return name;
}

Link::Link(Options options) : options_(std::move(options)), local_ip_(RandomIp()) {
#ifdef _WIN32
  WSADATA data;
  WSAStartup(MAKEWORD(2, 2), &data);
#endif
}

void Link::Start() {
  if (receiver_.joinable()) {
    return;
  }
  stop_ = false;
  receiver_ = std::thread([this] { ReceiveLoop(); });
  looker_ = std::thread([this] { LookUpLoop(); });
}

void Link::Stop() {
  {
    const std::lock_guard lock(mutex_);
    stop_ = true;
    up_ = false;
  }
  arrived_.notify_all();
  changed_.notify_all();
  if (receiver_.joinable()) {
    receiver_.join();
  }
  if (looker_.joinable()) {
    looker_.join();
  }
  Close();
}

// ---- The servers

void Link::SetServers(const std::string& list) {
  std::vector<Server> servers;
  ForEachServer(list, [&](std::string name, uint16_t port) {
    if (std::ranges::none_of(servers, [&](const Server& o) { return o.name == name && o.port == port; })) {
      Server& s = servers.emplace_back();
      Numeric(name, s.at.ip);
      s.name = std::move(name);
      s.at.port = s.port = port;
    }
    return servers.size() < kMostServers;
  });
  {
    const std::lock_guard lock(mutex_);
    servers_ = std::move(servers);
    std::erase_if(routes_, [](const auto& r) { return r.second.relayed; });
  }
  changed_.notify_all();
}

// Looking a name up can take seconds: a thread of its own.
void Link::LookUpLoop() {
  if (options_.on_thread) {
    options_.on_thread();
  }
  std::unique_lock lock(mutex_);
  while (!stop_) {
    const int64_t now = Now();
    std::string name;
    if (up_) {
      for (const Server& s : servers_) {
        uint32_t ip = 0;
        const int64_t again = s.at.ip ? kLookNewMs : kLookAgainMs;
        if (!s.name.empty() && !Numeric(s.name, ip) && (!s.asked || (now - s.asked > again && now - s.heard > again))) {
          name = s.name;
          break;
        }
      }
    }
    if (name.empty()) {
      changed_.wait_for(lock, std::chrono::milliseconds(500));
      continue;
    }
    lock.unlock();
    addrinfo hints{}, *found = nullptr;
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;
    uint32_t ip = 0;
    if (getaddrinfo(name.c_str(), nullptr, &hints, &found) == 0 && found) {
      sockaddr_in a;
      std::memcpy(&a, found->ai_addr, sizeof(a));
      ip = ntohl(a.sin_addr.s_addr);
    }
    if (found) {
      freeaddrinfo(found);
    }
    lock.lock();
    for (Server& s : servers_) {
      if (s.name == name) {
        s.asked = Now();
        s.failed = !ip;
        if (ip) {
          s.at.ip = ip;
        }
      }
    }
  }
}

// ---- The real socket

void Link::Close() {
  const std::lock_guard lock(socket_mutex_);
  if (socket_ != -1) {
    CloseSocket(socket_);
    socket_ = -1;
  }
}

bool Link::Open() {
  Close();
  const intptr_t s = intptr_t(socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP));
  bool ok = s != -1;
  bool taken = false;
  if (ok) {
    const int yes = 1;
    setsockopt(s, SOL_SOCKET, SO_BROADCAST, reinterpret_cast<const char*>(&yes), sizeof(yes));
    DoNotBlock(s);
    const sockaddr_in local = Native(INADDR_ANY, options_.port);
    ok = bind(s, reinterpret_cast<const sockaddr*>(&local), sizeof(local)) == 0;
    taken = !ok;
    if (!ok) {
      CloseSocket(s);
    }
  }
  std::vector<Endpoint> lan;
  for (const std::string& text : options_.lan) {
    Endpoint e;
    std::string name;
    if (ParseServer(text, name, e.port) && Numeric(name, e.ip)) {
      lan.push_back(e);
    }
  }
  if (options_.lan.empty()) {
    // The network's own broadcast address where it is known: not every router passes 255.255.255.255 on.
    const uint32_t everyone = network_.ip && network_.mask ? network_.ip | ~network_.mask : INADDR_BROADCAST;
    lan.push_back({everyone, kPort});
    if (options_.port != kPort) {
      lan.push_back({everyone, options_.port});
    }
  }
  {
    const std::lock_guard lock(mutex_);
    lan_ = std::move(lan);
    port_taken_ = taken;
  }
  if (ok) {
    const std::lock_guard lock(socket_mutex_);
    socket_ = s;
  }
  broken_ = false;
  return ok;
}

void Link::Transmit(Endpoint to, const uint8_t* packet, size_t size) {
  const sockaddr_in a = Native(to.ip, to.port);
  const std::lock_guard lock(socket_mutex_);
  if (socket_ != -1) {
    // What fails is lost, as on any network: the game sends again.
    (void)sendto(socket_, reinterpret_cast<const char*>(packet), Length(size), kNow, reinterpret_cast<const sockaddr*>(&a),
                 sizeof(a));
  }
}

void Link::CheckNetwork(int64_t now) {
  const Network n = options_.network ? options_.network() : Network{true};
  next_check_ = now + (n.up ? kCheckMs : kCheckAgainMs);
  if (!n.up) {
    // Once can be a mistake, and it would end the game of everybody here.
    if (++misses_ >= 2 && network_.up) {
      network_ = {};
      up_ = false;
      Close();
      Log("no network");
    }
    return;
  }
  misses_ = 0;
  const bool moved = !network_.up || n.ip != network_.ip || n.mask != network_.mask;
  const bool closed = !up_;
  if (!moved && !broken_ && !closed) {
    return;
  }
  const bool was = network_.up;
  network_ = n;
  const bool ok = Open();
  if (ok && moved) {
    const std::lock_guard lock(mutex_);
    std::erase_if(routes_, [](const auto& r) { return !r.second.relayed; });
    for (Server& s : servers_) {
      if (!s.at.ip) {
        s.asked = 0;  // the name may exist on this network
      }
    }
  }
  if (ok != up_ || !was) {
    Log(ok ? "on the network" : "the UDP port is taken or cannot be opened");
  }
  {
    const std::lock_guard lock(mutex_);
    up_ = ok && !stop_;
  }
  changed_.notify_all();
  next_hello_ = 0;
  soon_ = 3;
}

// ---- Datagrams

std::vector<Link::Endpoint> Link::Everyone() {
  std::set<Endpoint> all(lan_.begin(), lan_.end());
  for (const Server& s : servers_) {
    if (s.at.ip) {
      all.insert(s.at);
    }
  }
  for (const auto& [ip, route] : routes_) {
    all.insert(route.at);
  }
  return {all.begin(), all.end()};
}

std::array<uint8_t, kHelloSize> Link::MakeHello() const {
  std::array<uint8_t, kHelloSize> packet;
  Put32(&packet[0], kControl);
  packet[4] = kVersion;
  packet[5] = kHello;
  Put16(&packet[6], options_.rate);
  Put32(&packet[8], options_.build);
  Put32(&packet[12], local_ip_);
  return packet;
}

void Link::Hello(int64_t now) {
  const auto packet = MakeHello();
  std::vector<Endpoint> all;
  bool waiting = false;
  {
    const std::lock_guard lock(mutex_);
    all = Everyone();
    waiting = std::ranges::any_of(servers_, [&](const Server& s) { return !s.at.ip || now - s.heard > kHereMs; });
    std::erase_if(routes_, [&](const auto& r) { return now - r.second.heard > 60000; });
    std::erase_if(others_, [&](const auto& o) { return now - o.second > kHereMs; });
    std::erase_if(servers_, [&](const Server& s) { return s.name.empty() && now - s.heard > 30000; });
  }
  next_hello_ = now + (waiting || soon_ ? kHelloSoonMs : kHelloMs);
  soon_ -= soon_ > 0;
  for (const Endpoint& e : all) {
    Transmit(e, packet.data(), packet.size());
  }
}

bool Link::OnOurNetwork(Endpoint e) const {
  return (network_.mask && (e.ip & network_.mask) == (network_.ip & network_.mask)) ||
         (!options_.lan.empty() && std::ranges::find(lan_, e) != lan_.end());
}

// With mutex_ held.
void Link::Learn(uint32_t ip, Endpoint from, bool relayed, int64_t now) {
  const auto it = routes_.find(ip);
  if (it == routes_.end()) {
    if (routes_.size() < kMostRoutes) {
      routes_[ip] = {from, relayed, now};
    }
  } else if (!relayed || it->second.relayed || now - it->second.heard > kDirectStaysMs) {
    it->second = {from, relayed, now};
  }
}

void Link::Hear(const uint8_t* packet, size_t size, Endpoint from, int64_t now) {
  if (size < 6 || packet[4] != kVersion) {
    return;
  }
  const uint32_t magic = Get32(packet);
  const std::unique_lock lock(mutex_);
  auto server = std::ranges::find_if(servers_, [&](const Server& s) { return s.at == from; });

  if (magic == kControl && packet[5] == kPing && size == kPingSize) {
    if (server == servers_.end()) {
      // One on our own network, which heard our broadcast: nothing to type at home. Nobody else gets an answer.
      if (!OnOurNetwork(from) || servers_.size() >= kMostServers) {
        return;
      }
      server = servers_.emplace(servers_.end());
      server->port = from.port;
      server->at = from;
    }
    server->heard = now;
    server->players = packet[6];
    server->others = packet[7];
    server->ms = Get16(packet + 8) == 0xFFFF ? -1 : Get16(packet + 8);
    uint8_t answer[kPongSize];
    Put32(answer, kControl);
    answer[4] = kVersion;
    answer[5] = kPong;
    Put32(answer + 6, local_ip_);
    std::memcpy(answer + 10, packet + 10, 8);
    Transmit(from, answer, sizeof(answer));
    return;
  }

  const bool hello = magic == kControl && packet[5] == kHello && size == kHelloSize;
  if (!hello && (magic != kGame || size < kHeader)) {
    return;
  }
  const uint32_t source = Get32(packet + 12);
  if (source == local_ip_ || !IsConsole(source)) {
    return;  // our own broadcast, back
  }
  if (Get32(packet + 8) != options_.build || Get16(packet + 6) != options_.rate) {
    if (others_.size() < kMostRoutes || others_.contains(source)) {
      others_[source] = now;
    }
    if (!other_said_) {
      other_said_ = true;
      Log("a console with another version of the game is on the network: it is ignored");
    }
    return;
  }
  if (server != servers_.end()) {
    server->heard = now;
  }
  if (hello) {
    const bool is_new = !routes_.contains(source);
    Learn(source, from, false, now);
    if (is_new) {  // at once: ours may have gone before it was there
      const auto answer = MakeHello();
      Transmit(from, answer.data(), answer.size());
    }
    return;
  }

  const uint8_t flags = packet[5];
  const uint32_t to = Get32(packet + 16);
  if (to != local_ip_ && to != kEveryone) {
    // The consoles of a game all talk to each other, and one that joined by the internet may only know the host: who
    // knows where the other one is passes the datagram on, once. The answer comes back the same way.
    const auto there = routes_.find(to);
    if (!(flags & kRelayed) && there != routes_.end() && there->second.at != from) {
      Learn(source, from, false, now);
      uint8_t copy[kHeader + kMostData];
      std::memcpy(copy, packet, size);
      copy[5] = uint8_t(flags | kRelayed);
      Transmit(there->second.at, copy, size);
    }
    return;
  }
  Learn(source, from, (flags & kRelayed) != 0, now);
  const auto port = ports_.find(Get16(packet + 22));
  if (port == ports_.end()) {
    return;
  }
  if (port->second.size() >= kMostQueued) {
    port->second.pop_front();
  }
  port->second.push_back(
      {source, Get16(packet + 20), (flags & kSecure) != 0, std::vector<uint8_t>(packet + kHeader, packet + size)});
  arrived_.notify_all();
}

void Link::ReceiveLoop() {
  if (options_.on_thread) {
    options_.on_thread();
  }
  uint8_t packet[kHeader + kMostData + 1];
  int64_t before = Now();
  while (!stop_) {
    int64_t now = Now();
    if (now - before > kSleptMs) {  // the system closes the sockets of a console that sleeps
      broken_ = true;
    }
    before = now;
    if (broken_ || now >= next_check_) {
      CheckNetwork(now);
      before = Now();
    }
    if (!up_) {
      std::unique_lock lock(mutex_);
      changed_.wait_for(lock, std::chrono::milliseconds(200), [&] { return stop_.load(); });
      continue;
    }
    if (now >= next_hello_) {
      Hello(now);
    }
    const intptr_t s = socket_;  // only this thread changes it while it runs
    const int ready = Poll(s, 200);
    if (ready < 0) {
      broken_ = !OnlyEmpty();
      if (broken_) {
        next_check_ = 0;
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
      }
      continue;
    }
    now = Now();
    for (int i = 0; ready > 0 && i < 64; ++i) {
      sockaddr_in from{};
      Length length = sizeof(from);
      const auto size = recvfrom(s, reinterpret_cast<char*>(packet), sizeof(packet), kNow, reinterpret_cast<sockaddr*>(&from),
                                 &length);
      if (size < 0) {
        if (!OnlyEmpty()) {
          broken_ = true;
          std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        break;
      }
      if (size_t(size) < sizeof(packet)) {  // a full buffer: cut short, not one of ours
        Hear(packet, size_t(size), {ntohl(from.sin_addr.s_addr), ntohs(from.sin_port)}, now);
      }
    }
  }
}

State Link::GetState() {
  const int64_t now = Now();
  const std::lock_guard lock(mutex_);
  State state;
  state.up = up_;
  state.port_taken = port_taken_;
  for (const auto& [ip, route] : routes_) {
    state.near += !route.relayed && now - route.heard < kHereMs;
  }
  for (const auto& [ip, heard] : others_) {
    state.others += now - heard < kHereMs;
  }
  for (const Server& s : servers_) {
    State::Server how = State::Server::kSilent;
    if (s.heard && now - s.heard < kHereMs) {
      how = State::Server::kHere;
    } else if (!s.at.ip) {
      how = s.failed ? State::Server::kUnknownName : State::Server::kLooking;
    }
    if (how > state.server) {
      state.server = how;
      state.server_ms = how == State::Server::kHere ? s.ms : -1;
      state.server_players = how == State::Server::kHere ? s.players : 0;
      state.others = std::max(state.others, how == State::Server::kHere ? s.others : 0);
    }
  }
  return state;
}

// ---- rex::ISystemLink

void Link::FillRandom(std::span<uint8_t> out) {
  if (out.size() == 4) {
    // Halo 3 moves the memory of its game state by up to 64 KB with these four bytes, and with nothing else. They stay
    // what they are without a network, so that both run from the same addresses.
    std::ranges::fill(out, uint8_t(0xBB));
    return;
  }
  RandomBytes(out);
}

bool Link::Send(uint16_t source_port, uint32_t to_ip, uint16_t to_port, std::span<const uint8_t> data, bool secure) {
  if (data.size() > kMostData) {
    return false;
  }
  if (!up_) {
    return true;  // sent into nothing
  }
  uint8_t packet[kHeader + kMostData];
  Put32(packet, kGame);
  packet[4] = kVersion;
  packet[5] = secure ? kSecure : 0;
  Put16(packet + 6, options_.rate);
  Put32(packet + 8, options_.build);
  Put32(packet + 12, local_ip_);
  Put32(packet + 16, to_ip);
  Put16(packet + 20, source_port);
  Put16(packet + 22, to_port);
  if (!data.empty()) {
    std::memcpy(packet + kHeader, data.data(), data.size());
  }
  std::vector<Endpoint> targets;
  {
    const std::lock_guard lock(mutex_);
    const auto route = to_ip == kEveryone ? routes_.end() : routes_.find(to_ip);
    if (route == routes_.end()) {
      targets = Everyone();
    } else {
      targets.push_back(route->second.at);
      if (Now() - route->second.heard > kDoubtMs) {
        for (const Server& s : servers_) {
          if (s.at.ip && s.at != route->second.at) {
            targets.push_back(s.at);
          }
        }
      }
    }
  }
  for (const Endpoint& e : targets) {
    Transmit(e, packet, kHeader + data.size());
  }
  return true;
}

void Link::Bind(uint16_t port) {
  const std::lock_guard lock(mutex_);
  ports_[port];
}

void Link::Unbind(uint16_t port) {
  {
    const std::lock_guard lock(mutex_);
    ports_.erase(port);
  }
  arrived_.notify_all();
}

bool Link::Receive(uint16_t port, Datagram& datagram, int timeout_ms) {
  std::unique_lock lock(mutex_);
  const auto ready = [&] {
    const auto it = ports_.find(port);
    return stop_ || it == ports_.end() || !it->second.empty();
  };
  if (timeout_ms > 0) {
    arrived_.wait_for(lock, std::chrono::milliseconds(timeout_ms), ready);
  }
  const auto it = ports_.find(port);
  if (it == ports_.end() || it->second.empty()) {
    return false;
  }
  datagram = std::move(it->second.front());
  it->second.pop_front();
  return true;
}

bool Link::IsPending(uint16_t port) {
  const std::lock_guard lock(mutex_);
  const auto it = ports_.find(port);
  return it != ports_.end() && !it->second.empty();
}

}  // namespace halo3::link
