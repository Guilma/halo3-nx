// halo3 - System Link on this machine (halo3_link.h): the settings it starts from, the console's network, its name for
// the other players, and the keyboard for the server's address.

#pragma once

#include <string>

#include "halo3_link.h"

namespace halo3::network {

void Start();  // App::OnInit, before the game runs: only if halo3.system_link says so
void Stop();   // App::OnShutdown

// Whether System Link runs, and what it sees. Any thread between Start and Stop.
bool Running();
link::State GetState();
uint32_t LocalAddress();  // this console's, as the game sees it; 0 without System Link

// The server's address, now: the setting halo3.link_server goes to the network at once.
void SetServers(const std::string& list);

// The console's keyboard, until the player is done. UI thread, outside of a frame. False if nothing was accepted.
bool AskText(const char* title, const char* example, std::string& text);

}  // namespace halo3::network
