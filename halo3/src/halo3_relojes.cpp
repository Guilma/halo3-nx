// halo3 - the console's clocks while the game runs. Only speeds the system itself uses: this is no overclock.
//
//   handheld_performance  Handheld, a homebrew program starts at CPU 1020 / GPU 307.2 MHz. The system has a faster
//                               official configuration for the games that ask for it (0x92220008: CPU 1224, GPU 460.8,
//                               the same memory clock; sdk/src/ui/switch_apm.cpp). Need for Speed asked for it in its own
//                               code and Halo 3 never did. Asked for once: a clock chosen later in an overlay stays.
//   All three can change while playing (the in-game menu).
//   loading_boost         The system's boost for loading, as Nintendo's games use it: CPU at 1785 MHz and the GPU at
//                               its lowest. Only while the card is being read and next to nothing is drawn.
//   cpu_mhz               The CPU at 1224 or 1785 MHz while playing: more battery and heat, so off by default.

#include "halo3_relojes.h"

#include <rex/platform.h>


#if REX_PLATFORM_SWITCH

#include <switch.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <thread>

#include <rex/diario.h>
#include <rex/ui/relojes_consola.h>
#include <rex/ui/switch_apm.h>

#include "halo3_contadores.h"
#include "halo3_relojes_reglas.h"
#include "halo3_settings.h"

extern "C" bool RexSwitchSetCurrentThreadPriorityOk(int priority);  // sdk/src/base/switch/threading_switch.cpp

namespace halo3::relojes {
namespace {

namespace consola = rex::ui::relojes_consola;

constexpr s64 kTicNs = 250'000'000;

std::thread g_hilo;
std::atomic<bool> g_activo{false}, g_mirar{false};
std::atomic<int> g_cpu_mhz{0}, g_gpu_mhz{0};

uint32_t ObjetivoCpu() {
  switch (halo3::GetSettings().cpu_mhz.Get()) {  // clkrst takes exact speeds
    case 1224: return 1224000000u;
    case 1785: return 1785000000u;
    default: return 0;
  }
}

void Bucle() {
  RexSwitchSetCurrentThreadPriorityOk(0x2C);  // above the game's threads: it only wakes for an instant
  uint32_t objetivo = ObjetivoCpu();
  ReglaCpu regla_cpu(objetivo);
  const auto devolver_cpu = [&] {
    uint32_t hz = 0;
    if (objetivo && consola::Leer(consola::Modulo::kCpu, hz)) {
      if (const uint32_t original = regla_cpu.Original(hz)) {
        consola::Fijar(consola::Modulo::kCpu, original);
      }
    }
  };

  ReglaCarga carga;
  bool impulsado = false, pedido = false;
  uint32_t tics = 0, espera_cpu = 0;
  uint64_t bytes = rex::diario::Leidos();
  uint64_t dibujos = 0, fotogramas = 0;
  u64 marca = armGetSystemTick();
  while (g_activo.load(std::memory_order_acquire)) {
    const u64 ahora = armGetSystemTick();
    const double segundos = double(armTicksToNs(ahora - marca)) / 1e9;
    marca = ahora;
    const bool modo_rapido = halo3::GetSettings().handheld_performance.Get(), impulso = halo3::GetSettings().loading_boost.Get();
    if (const uint32_t nuevo = ObjetivoCpu(); nuevo != objetivo) {  // chosen in the menu
      if (!impulsado) {
        devolver_cpu();
      }
      objetivo = nuevo;
      regla_cpu = ReglaCpu(objetivo);
      espera_cpu = std::min(espera_cpu, 1u);
    }
    if (g_mirar.load(std::memory_order_relaxed)) {
      uint32_t hz = 0;
      g_cpu_mhz = consola::Leer(consola::Modulo::kCpu, hz, 1000) ? int(hz / 1000000u) : 0;
      g_gpu_mhz = consola::Leer(consola::Modulo::kGpu, hz, 1000) ? int(hz / 1000000u) : 0;
    }
    const uint64_t b = rex::diario::Leidos();
    const uint64_t d = gpu::g_draws.load(std::memory_order_relaxed), f = gpu::g_swaps.load(std::memory_order_relaxed);
    const bool cargando = impulso && carga.Paso(b - bytes, d - dibujos, f - fotogramas, segundos);
    bytes = b;
    dibujos = d;
    fotogramas = f;
    if (cargando != impulsado) {
      impulsado = cargando;
      if (cargando) {
        RexSwitchApmPausarVigilancia(1);
      }
      const ::Result r = appletSetCpuBoostMode(cargando ? ApmCpuBoostMode_FastLoad : ApmCpuBoostMode_Normal);
      std::fprintf(stderr, "[relojes] loading boost %s%s\n", cargando ? "on" : "off", R_SUCCEEDED(r) ? "" : " (refused)");
      if (!cargando) {
        regla_cpu.TrasCarga();
        espera_cpu = 8;  // the system takes up to a second to put its clocks back
      }
    }
    if (!impulsado) {
      // The faster mode is checked against the real clocks for a second and a half, which the boost would spoil.
      if (pedido && !modo_rapido) {
        RexSwitchApmRestaurar();
        pedido = false;
        tics = 8;
      }
      if (modo_rapido && !pedido && ++tics >= 8 && appletGetOperationMode() == AppletOperationMode_Handheld) {
        RexSwitchApmPedirGpuMhz(460);
        RexSwitchApmAplicar();
        pedido = true;
        espera_cpu = 0;
        continue;
      }
      if (espera_cpu) {
        if (--espera_cpu == 0) {
          RexSwitchApmPausarVigilancia(0);
        }
      } else if (objetivo) {
        espera_cpu = 8;  // every two seconds
        uint32_t hz = 0;
        if (consola::Leer(consola::Modulo::kCpu, hz)) {
          if (const uint32_t nueva = regla_cpu.Paso(hz)) {
            const bool puesta = consola::Fijar(consola::Modulo::kCpu, nueva);
            std::fprintf(stderr, "[relojes] CPU %u -> %u MHz%s\n", hz / 1000000u, nueva / 1000000u,
                         puesta ? "" : " (refused)");
          }
        }
      }
    } else {
      tics = 0;
    }
    svcSleepThread(kTicNs);
  }

  if (impulsado) {
    appletSetCpuBoostMode(ApmCpuBoostMode_Normal);
  }
  devolver_cpu();
}

}  // namespace

void Arrancar() {
  if (!g_activo.exchange(true)) {
    g_hilo = std::thread(Bucle);
  }
}

void Parar() {
  if (g_activo.exchange(false) && g_hilo.joinable()) {
    g_hilo.join();
  }
}

void Mirar(bool si) { g_mirar = si; }
Velocidades Ahora() { return {g_cpu_mhz.load(), g_gpu_mhz.load()}; }

}  // namespace halo3::relojes

#else

namespace halo3::relojes {
void Arrancar() {}
void Parar() {}
void Mirar(bool) {}
Velocidades Ahora() { return {}; }
}  // namespace halo3::relojes

#endif
