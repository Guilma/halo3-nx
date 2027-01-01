#include "halo3_network.h"

#include <utility>

#include <rex/logging/log_category.h>
#include <rex/platform.h>

#include "halo3_settings.h"

#if REX_PLATFORM_SWITCH
#include <arpa/inet.h>
#include <switch.h>

extern "C" bool RexSwitchSetCurrentThreadPriorityOk(int priority);  // sdk/src/base/switch/threading_switch.cpp
#endif

namespace halo3::network {
namespace {

link::Link* g_link = nullptr;  // never freed: a thread of the game can be inside a call when the program ends

#if REX_PLATFORM_SWITCH
bool g_sockets = false, g_nifm = false;

bool OpenServices() {
  // Room for a busy match without a wait: a datagram that finds the queue full is lost.
  SocketInitConfig config = *socketGetDefaultInitConfig();
  config.tcp_tx_buf_size = config.tcp_rx_buf_size = 0x2000;
  config.tcp_tx_buf_max_size = config.tcp_rx_buf_max_size = 0x4000;
  config.udp_tx_buf_size = 0x10000;
  config.udp_rx_buf_size = 0x20000;
  config.sb_efficiency = 2;
  Result rc = socketInitialize(&config);
  if (R_FAILED(rc) && rc != MAKERESULT(Module_Libnx, LibnxError_AlreadyInitialized)) {
    REXLOG_WARN("[link] the console's sockets cannot be opened with our sizes ({:08X})", rc);
    rc = socketInitializeDefault();
  }
  g_sockets = R_SUCCEEDED(rc);
  if (R_FAILED(rc) && rc != MAKERESULT(Module_Libnx, LibnxError_AlreadyInitialized)) {
    REXLOG_ERROR("[link] the console's sockets cannot be opened ({:08X})", rc);
    return false;
  }
  rc = nifmInitialize(NifmServiceType_User);
  g_nifm = R_SUCCEEDED(rc);
  if (!g_nifm) {
    REXLOG_WARN("[link] the console does not say when it is on a network ({:08X})", rc);
  }
  return true;
}
void CloseServices() {
  if (g_nifm) {
    nifmExit();
  }
  if (g_sockets) {
    socketExit();
  }
  g_nifm = g_sockets = false;
}

link::Network AskNetwork() {
  if (!g_nifm) {
    return {true};
  }
  u32 ip = 0, mask = 0, gateway = 0, dns1 = 0, dns2 = 0;
  if (R_FAILED(nifmGetCurrentIpConfigInfo(&ip, &mask, &gateway, &dns1, &dns2)) || !ip) {
    return {};
  }
  return {true, ntohl(ip), ntohl(mask)};
}

// The player's name on the console: the one chosen when the game was opened, or the last one who played.
std::string Nickname() {
  std::string name;
  if (R_FAILED(accountInitialize(AccountServiceType_Application))) {
    return name;
  }
  AccountUid user{};
  s32 count = 0;
  bool found = R_SUCCEEDED(accountGetPreselectedUser(&user)) && accountUidIsValid(&user);
  found = found || (R_SUCCEEDED(accountGetLastOpenedUser(&user)) && accountUidIsValid(&user));
  found = found || (R_SUCCEEDED(accountListAllUsers(&user, 1, &count)) && count > 0 && accountUidIsValid(&user));
  AccountProfile profile;
  if (found && R_SUCCEEDED(accountGetProfile(&profile, user))) {
    AccountProfileBase base{};
    if (R_SUCCEEDED(accountProfileGet(&profile, nullptr, &base))) {
      base.nickname[sizeof(base.nickname) - 1] = 0;
      name = base.nickname;
    }
    accountProfileClose(&profile);
  }
  accountExit();
  return name;
}
#else
bool OpenServices() { return true; }
void CloseServices() {}
std::string Nickname() { return {}; }
#endif

}  // namespace

void Start() {
  const Settings& settings = GetSettings();
  if (g_link || !settings.system_link.Get()) {
    return;
  }
  if (!OpenServices()) {
    CloseServices();
    return;
  }
  link::Options options;
  options.port = uint16_t(settings.link_port.Get());
  options.player_name = link::PlayerName(settings.player_name.Get());
  if (options.player_name.empty()) {
    options.player_name = link::PlayerName(Nickname());
  }
  options.log = [](const std::string& text) { REXLOG_INFO("[link] {}", text); };
#if REX_PLATFORM_SWITCH
  options.network = AskNetwork;
  // As the vblank's: short work that the game waits for.
  options.on_thread = [] { (void)RexSwitchSetCurrentThreadPriorityOk(0x2C); };
#endif
  g_link = new link::Link(std::move(options));
  g_link->SetServers(settings.link_server.Get());
  g_link->Start();
  rex::SetSystemLink(g_link);
  REXLOG_INFO("[link] System Link is on, UDP port {}", settings.link_port.Get());
}

void Stop() {
  if (!g_link) {
    return;
  }
  g_link->Stop();
  CloseServices();
}

bool Running() { return g_link != nullptr; }
uint32_t LocalAddress() { return g_link ? g_link->GetLocalIp() : 0; }
link::State GetState() { return g_link ? g_link->GetState() : link::State(); }

void SetServers(const std::string& list) {
  if (g_link) {
    g_link->SetServers(list);
  }
}

bool AskText([[maybe_unused]] const char* title, [[maybe_unused]] const char* example, [[maybe_unused]] std::string& text) {
#if REX_PLATFORM_SWITCH
  SwkbdConfig keyboard;
  Result rc = swkbdCreate(&keyboard, 0);
  if (R_FAILED(rc)) {
    REXLOG_WARN("[link] no keyboard ({:08X})", rc);
    return false;
  }
  char typed[256] = "";
  swkbdConfigMakePresetDefault(&keyboard);
  swkbdConfigSetHeaderText(&keyboard, title);
  swkbdConfigSetGuideText(&keyboard, example);
  swkbdConfigSetInitialText(&keyboard, text.c_str());
  swkbdConfigSetStringLenMax(&keyboard, 120);
  rc = swkbdShow(&keyboard, typed, sizeof(typed));
  swkbdClose(&keyboard);
  if (R_FAILED(rc)) {  // closed without accepting, too
    return false;
  }
  text = typed;
  return true;
#else
  return false;
#endif
}

}  // namespace halo3::network
