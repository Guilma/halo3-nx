// Checks halo3/src/halo3_copias.h against the plain loops it replaces, and the rules of halo3_relojes_reglas.h.
//   aarch64-linux-gnu-g++ -std=c++23 -O2 -static -Ihalo3/src tools/pruebas/halo3_reglas_test.cpp -o /tmp/t && qemu-aarch64-static /tmp/t
#include <cstdio>
#include <cstdlib>
#include <chrono>
#include <random>

#include "halo3_copias.h"
#include "halo3_relojes_reglas.h"
#include "halo3_ritmo.h"

#define EXIGIR(c) do { if (!(c)) { std::printf("FALLO %s:%d %s\n", __FILE__, __LINE__, #c); std::exit(1); } } while (0)
using namespace halo3;

static void Constantes() {
  std::mt19937 azar(1);
  std::vector<uint32_t> a(1024 + 8, 7), b = a;
  std::vector<uint8_t> origen(4096 + 16);
  for (int vuelta = 0; vuelta < 300000; ++vuelta) {
    const uint32_t primera = azar() % 1024, n = azar() % (1025 - primera);
    uint8_t* o = origen.data() + azar() % 8;  // any alignment
    const int cambia = azar() % 4;            // 0: nothing changes
    for (uint32_t i = 0; i < n; ++i) {
      const uint32_t v = cambia && azar() % 16 < uint32_t(cambia * 5) ? azar() : a[primera + i];
      const uint32_t be = std::byteswap(v);
      std::memcpy(o + i * 4, &be, 4);
    }
    uint64_t cambiados[4], esperados[4];
    for (int k = 0; k < 4; ++k) cambiados[k] = esperados[k] = azar() % 3 ? 0 : uint64_t(azar()) << 20;  // it only adds
    const bool alguno = CopiarConstantes(a.data(), primera, o, n, cambiados);
    bool cambio = false;  // as the loop it replaces
    for (uint32_t i = 0; i < n; ++i) {
      const uint32_t v = uint32_t(o[i * 4]) << 24 | uint32_t(o[i * 4 + 1]) << 16 | uint32_t(o[i * 4 + 2]) << 8 | o[i * 4 + 3];
      if (b[primera + i] == v) continue;
      b[primera + i] = v;
      cambio = true;
      const uint32_t reg = (primera + i) / 4;
      esperados[reg / 64] |= uint64_t(1) << (reg % 64);
    }
    EXIGIR(a == b);
    EXIGIR(alguno == cambio && std::equal(cambiados, cambiados + 4, esperados));
  }
}

static void Microcodigo() {
  std::mt19937 azar(2);
  Programas p;
  int nuevos = 0;
  const auto huella = [&](std::span<const uint32_t> mc) {
    ++nuevos;
    return uint64_t(mc.size()) << 32 | (mc.empty() ? 0 : mc[0]);
  };
  std::vector<uint8_t> memoria(1 << 20);
  for (auto& x : memoria) x = uint8_t(azar());
  struct Uno {
    uint32_t en, n, etapa;
  };
  std::vector<Uno> unos;
  for (uint32_t en = 0; en + 9000 < memoria.size();) {
    const uint32_t n = 3 + azar() % 700;
    unos.push_back({en, n, uint32_t(azar() % 2)});
    en += n * 4;
  }
  const auto pedir = [&](const Uno& u, bool en_memoria) {
    const uint8_t* o = memoria.data() + u.en;
    const Programa* r = p.Buscar(u.etapa, o, u.n, en_memoria ? (uint64_t(u.en | u.etapa) << 32) | u.n : 0, huella);
    EXIGIR(r->palabras.size() == u.n);
    for (uint32_t i = 0; i < u.n; ++i) EXIGIR(r->palabras[i] == LeerBE(o + i * 4));  // always what is there now
    return r;
  };
  for (int f = 0; f < 60; ++f) {
    for (int k = 0; k < 400; ++k) {
      const Uno& u = unos[azar() % unos.size()];
      const Programa* a = pedir(u, k % 5 != 0);
      EXIGIR(a == pedir(u, true) && a == pedir(u, false));  // each program once, however it comes
    }
    p.NuevoFotograma();
    for (int k = 0; k < 6; ++k) {  // between frames any word can change, also back to what it was
      const Uno& u = unos[azar() % unos.size()];
      memoria[u.en + azar() % (u.n * 4)] ^= 1u << (azar() % 8);
    }
  }
  EXIGIR(nuevos <= int(unos.size()) + 360);
  const int antes = nuevos;
  Uno copia = unos[3];  // a program again at another address: known
  std::memcpy(memoria.data() + memoria.size() - 4000, memoria.data() + copia.en, copia.n * 4);
  pedir(copia, true);
  const int con_ella = nuevos;
  copia.en = uint32_t(memoria.size() - 4000);
  pedir(copia, true);
  EXIGIR(nuevos == con_ella && con_ella <= antes + 1);
  EXIGIR(p.Buscar(0, memoria.data(), 0, 4, huella)->palabras.empty());
}

static void Carga() {
  using relojes::ReglaCarga;
  ReglaCarga r;
  const double t = 0.25;
  for (int i = 0; i < 20; ++i) EXIGIR(r.Paso(0, 0, 0, t));       // the start, nothing read yet
  EXIGIR(r.Paso(10'000'000, 30, 15, t));                        // loading behind a movie or a loading screen
  EXIGIR(!r.Paso(10'000'000, 2300 * 6, 6, t));                  // the menu's scene: at once, even if it still reads
  for (int i = 0; i < 40; ++i) EXIGIR(!r.Paso(200'000, 5 * 7, 7, t));  // a movie: 0.8 MB/s, few draws
  for (int i = 0; i < 40; ++i) EXIGIR(!r.Paso(8'000'000, 1500 * 2, 2, t));  // streaming in a level: a scene is drawn
  EXIGIR(r.Paso(8'000'000, 20, 5, t));                          // a level loads
  for (int i = 0; i < 5; ++i) EXIGIR(r.Paso(0, 20, 5, t));      // unpacking
  EXIGIR(r.Paso(8'000'000, 20, 5, t));
  for (int i = 0; i < 5; ++i) EXIGIR(r.Paso(0, 20, 5, t));
  EXIGIR(!r.Paso(0, 20, 5, t));                                 // a second and a half without reading
  EXIGIR(!r.Paso(0, 0, 0, 0.0));
}

static void Cpu() {
  using relojes::ReglaCpu;
  ReglaCpu nada(0);
  EXIGIR(nada.Paso(1020000000) == 0);
  ReglaCpu r(1785000000);
  EXIGIR(r.Paso(0) == 0 && r.Paso(1020000000) == 1785000000);
  EXIGIR(r.Paso(1785000000) == 0 && r.Original(1785000000) == 1020000000);
  EXIGIR(r.Original(1224000000) == 0);                          // someone else's: not touched on closing
  EXIGIR(r.Paso(1020000000) == 1785000000 && r.Paso(1785000000) == 0);  // after sleep: again
  for (int i = 0; i < 10; ++i) { r.TrasCarga(); EXIGIR(r.Paso(1020000000) == 1785000000); }
  EXIGIR(r.Paso(1020000000) == 1785000000 && r.Paso(1020000000) == 1785000000);
  EXIGIR(r.Paso(1020000000) == 0 && r.Paso(1020000000) == 0 && r.Original(1785000000) == 0);  // given up
  ReglaCpu rapido(1224000000);
  EXIGIR(rapido.Paso(1785000000) == 0 && rapido.Original(1785000000) == 0);  // already faster
}

struct Reloj { using duration = std::chrono::microseconds; using time_point = std::chrono::time_point<Reloj, duration>; };

// A game whose frames take `trabajo` and are shown at a refresh: ms a frame, and the refreshes given.
static double Juego(int trabajo, bool adelantar, int& dados, int azar_us = 0) {
  using D = Reloj::duration;
  std::mt19937 azar(3);
  RitmoPantalla<Reloj> r(Reloj::time_point{}, D(16667));
  long t = 0, swap = 0;
  int fotogramas = 0;
  dados = 0;
  while (t < 60'000'000) {
    long fin = t + trabajo + (azar_us ? long(azar() % azar_us) : 0);
    for (; t < fin; t += 100) dados += r.Tocan(Reloj::time_point(D(t)), false);
    for (int n = 0; !n; t += 100) dados += n = r.Tocan(Reloj::time_point(D(t)), adelantar && t - swap >= 16667);
    swap = t;
    ++fotogramas;
  }
  EXIGIR(std::abs(dados - t / 16667) <= 2);  // the game's clock does not change
  return t / 1000.0 / fotogramas;
}

static void Ritmo() {
  int antes = 0, ahora = 0;
  for (int trabajo : {5000, 12000, 16000, 20000, 26000, 40000, 51000, 70000, 84000}) {
    const double a = Juego(trabajo, false, antes, 4000), b = Juego(trabajo, true, ahora, 4000);
    std::printf("  work %4.1f ms: %5.1f -> %5.1f ms a frame\n", trabajo / 1000.0 + 2, a, b);
    EXIGIR(b <= a + 0.05 && b >= 16.5);     // never slower, never above 60
    EXIGIR(trabajo < 20000 || b < trabajo / 1000.0 + 2.6);
  }
  RitmoPantalla<Reloj> r(Reloj::time_point{}, Reloj::duration(16667));
  const auto en = [](long us) { return Reloj::time_point(Reloj::duration(us)); };
  EXIGIR(r.Tocan(en(100), true) == 1 && r.Dado() && r.Tocan(en(200), true) == 0);
  EXIGIR(r.Tocan(en(16700), false) == 0 && !r.Dado() && r.Tocan(en(33400), false) == 1);
  EXIGIR(r.Tocan(en(70000), true) == 2 && !r.Dado());
  EXIGIR(r.Tocan(en(900000), false) == 1);  // a long pause is not made up for
}

int main() {
  Ritmo();
  Constantes();
  Microcodigo();
  Carga();
  Cpu();
  std::puts("todo bien");
}
