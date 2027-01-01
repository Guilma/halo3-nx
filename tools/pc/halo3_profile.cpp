// Where the game's processor time goes, on a PC (tools/pc/profile.py reads the file).
//
// A timer interrupts whichever thread is at work, as often as the system allows, and the handler notes the thread and the
// instruction it was at; in the system's own library, also who called it: the first address of our code on the stack; and
// outside of the game's code, the first address of that. Nothing else runs in the game for it, so it costs next to nothing.

#include <algorithm>
#include <atomic>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <tuple>
#include <vector>

#include <dlfcn.h>
#include <sys/time.h>
#include <ucontext.h>
#include <unistd.h>

namespace {

struct Sample {
  int thread;
  uintptr_t at, from, game;
};
struct Range {
  uintptr_t begin, end;
  bool game;
};
std::vector<Range> g_ours;  // the code of the game and of the engine

// 0 not ours, 1 the engine's, 2 the game's
int Whose(uintptr_t at) {
  for (const Range& r : g_ours) {
    if (at >= r.begin && at < r.end) return r.game ? 2 : 1;
  }
  return 0;
}
constexpr uint32_t kMost = 1 << 18;
std::vector<Sample> g_samples;
std::atomic<uint32_t> g_count{0};

void Note(int, siginfo_t*, void* context) {
  const uint32_t i = g_count.fetch_add(1, std::memory_order_relaxed);
  if (i < kMost) {
    const auto& registers = static_cast<ucontext_t*>(context)->uc_mcontext.gregs;
    const uintptr_t at = uintptr_t(registers[REG_RIP]);
    uintptr_t from = 0, game = 0;
    if (const int whose = Whose(at); whose < 2) {
      const auto* stack = reinterpret_cast<const uintptr_t*>(registers[REG_RSP]);
      for (int k = 0; k < 128 && !game; ++k) {
        const int there = Whose(stack[k]);
        if (there == 2) game = stack[k] - 1;
        if (there && !from && !whose) from = stack[k] - 1;
      }
    }
    g_samples[i] = {int(gettid()), at, from, game};
  }
}

void Every(int microseconds) {
  itimerval t{};
  t.it_interval.tv_usec = t.it_value.tv_usec = microseconds;
  setitimer(ITIMER_PROF, &t, nullptr);
}

std::string Name(int thread) {
  std::ifstream f("/proc/self/task/" + std::to_string(thread) + "/comm");
  std::string name;
  std::getline(f, name);
  return name.empty() ? "gone" : name;
}

}  // namespace

void Halo3ProfileBegin() {
  g_samples.assign(kMost, {});
  g_count = 0;
  g_ours.clear();
  std::ifstream maps("/proc/self/maps");
  for (std::string line; std::getline(maps, line);) {
    unsigned long begin = 0, end = 0;
    char rights[8] = {};
    if (std::sscanf(line.c_str(), "%lx-%lx %7s", &begin, &end, rights) == 3 && rights[2] == 'x' &&
        (line.find("/librex") != std::string::npos || line.find("/libhalo3_") != std::string::npos || line.ends_with("/halo3"))) {
      g_ours.push_back({begin, end, line.find("/librex") == std::string::npos});
    }
  }
  struct sigaction action{};
  action.sa_sigaction = Note;
  action.sa_flags = SA_SIGINFO | SA_RESTART | SA_ONSTACK;
  sigaction(SIGPROF, &action, nullptr);
  Every(1000);
}

// Lines of: samples, thread, file, offset in it, and the same two for who called it, and for the game's function.
uint32_t Halo3ProfileEnd(const char* path, double seconds, uint64_t frames) {
  Every(0);
  const uint32_t n = std::min(g_count.load(), kMost);
  std::map<std::tuple<int, uintptr_t, uintptr_t, uintptr_t>, uint32_t> places;
  for (uint32_t i = 0; i < n; ++i) ++places[{g_samples[i].thread, g_samples[i].at, g_samples[i].from, g_samples[i].game}];
  std::ofstream out(path);
  out << "seconds " << seconds << " frames " << frames << "\n";
  const auto place = [&](uintptr_t at) {
    Dl_info info{};
    const bool known = at && dladdr(reinterpret_cast<void*>(at), &info) && info.dli_fname;
    out << '\t' << (known ? info.dli_fname : "?") << '\t' << std::hex
        << (known ? at - reinterpret_cast<uintptr_t>(info.dli_fbase) : at) << std::dec;
  };
  std::map<int, std::string> names;
  for (const auto& [key, count] : places) {
    const auto [thread, at, from, game] = key;
    auto& name = names[thread];
    if (name.empty()) name = Name(thread) + "-" + std::to_string(thread);
    out << count << '\t' << name;
    place(at);
    place(from);
    place(game);
    out << '\n';
  }
  return n;
}
