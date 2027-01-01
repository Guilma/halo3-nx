// The in-game menu on a PC: its real options over the SDK's settings, driven with a simulated controller, and drawn to
// images without a GPU. Usage: halo3_menu_test <font.ttf> <folder for the images>. How to build it: tools/README.md.

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <imgui.h>

#include <rex/diario.h>
#include <rex/setting.h>
#include <rex/settings_registry.h>
#include <rex/ui/ui_system.h>
#include <rex/x360/deko/settings.h>

#include "../../halo3/src/halo3_ajustes.h"
#include "../../halo3/src/halo3_contadores.h"
#include "../../halo3/src/halo3_matchmaking.h"
#include "../../halo3/src/halo3_menu.h"
#include "../../halo3/src/halo3_network.h"
#include "../../halo3/src/halo3_relojes.h"
#include "../../halo3/src/halo3_settings.h"

// The settings of the systems this test leaves out, under the names they have.
using rex::Range;
struct Apu final : rex::SettingOwner {
  Apu() : SettingOwner("apu") {}
  REX_SETTING(bool, mute, false, "");
  REX_SETTING(rex::f64, gain, 1.0, "", Range{0.0, 4.0});
  REX_SETTING(rex::u32, max_queued_frames, 10, "", Range{2, 64}, rex::kInitOnly);
};
struct Hid final : rex::SettingOwner {
  Hid() : SettingOwner("hid") {}
  REX_SETTING(bool, vibration, true, "");
};
struct HidSwitch final : rex::SettingOwner {
  HidSwitch() : SettingOwner("hid.switch") {}
  REX_SETTING(bool, xbox_layout, false, "");
};
struct Kernel final : rex::SettingOwner {
  Kernel() : SettingOwner("kernel") {}
  REX_SETTING(rex::u32, user_language, 1, "", rex::kInitOnly);
};
static Apu g_apu;
static Hid g_hid;
static HidSwitch g_hid_switch;
static Kernel g_kernel;

namespace halo3::gpu {
std::atomic<uint64_t> g_swaps{0}, g_draws{0};
}
namespace halo3::relojes {
void Mirar(bool) {}
Velocidades Ahora() { return {1224, 460}; }
}  // namespace halo3::relojes
namespace nfsmw::captura {
bool PedirFoto(int) { return true; }
}
namespace rex::app {
void RequestShutdown(i32) {}
}
// A network and a keyboard to order
static bool g_en_red = false;
static halo3::link::State g_red;
static std::string g_escrito, g_antes, g_servidores = "-";
static bool g_acepta = true;
namespace halo3::network {
bool Running() { return g_en_red; }
link::State GetState() { return g_red; }
void SetServers(const std::string& lista) { g_servidores = lista; }
bool AskText(const char*, const char*, std::string& texto) {
  g_antes = texto;
  if (g_acepta) texto = g_escrito;
  return g_acepta;
}
}  // namespace halo3::network
static halo3::matchmaking::Status g_busqueda = halo3::matchmaking::Status::kNone;
namespace halo3::matchmaking {
Status GetStatus() { return g_busqueda; }
}
static bool g_contador = false;

static int g_mal = 0;
#define COMPROBAR(x) \
  do { \
    if (!(x)) { \
      std::printf("BAD line %d: %s\n", __LINE__, #x); \
      ++g_mal; \
    } \
  } while (0)

// ImGui's triangles, textured and blended, one pixel at a time.
static void Pintar(const ImDrawData* datos, const unsigned char* tex, int tw, int th, const char* ruta) {
  const int w = int(datos->DisplaySize.x), h = int(datos->DisplaySize.y);
  std::vector<float> rgb(size_t(w) * h * 3);
  for (int y = 0; y < h; ++y) {
    for (int x = 0; x < w; ++x) {  // a landscape of sorts behind
      float* p = &rgb[(size_t(y) * w + x) * 3];
      p[0] = 0.25f + 0.3f * y / h, p[1] = 0.45f, p[2] = 0.75f - 0.5f * y / h;
    }
  }
  for (const ImDrawList* l : datos->CmdLists) {
    for (const ImDrawCmd& c : l->CmdBuffer) {
      for (unsigned i = 0; i + 2 < c.ElemCount; i += 3) {
        const ImDrawVert* v[3];
        for (int k = 0; k < 3; ++k) v[k] = &l->VtxBuffer[int(l->IdxBuffer[int(c.IdxOffset + i + k)] + c.VtxOffset)];
        const auto borde = [](ImVec2 a, ImVec2 b, float x, float y) { return (b.x - a.x) * (y - a.y) - (b.y - a.y) * (x - a.x); };
        const float area = borde(v[0]->pos, v[1]->pos, v[2]->pos.x, v[2]->pos.y);
        if (area == 0) continue;
        const float x0 = std::fmax(c.ClipRect.x, std::fmin(v[0]->pos.x, std::fmin(v[1]->pos.x, v[2]->pos.x)));
        const float x1 = std::fmin(c.ClipRect.z, std::fmax(v[0]->pos.x, std::fmax(v[1]->pos.x, v[2]->pos.x)));
        const float y0 = std::fmax(c.ClipRect.y, std::fmin(v[0]->pos.y, std::fmin(v[1]->pos.y, v[2]->pos.y)));
        const float y1 = std::fmin(c.ClipRect.w, std::fmax(v[0]->pos.y, std::fmax(v[1]->pos.y, v[2]->pos.y)));
        for (int y = std::max(0, int(y0)); y < std::min(h, int(std::ceil(y1))); ++y) {
          for (int x = std::max(0, int(x0)); x < std::min(w, int(std::ceil(x1))); ++x) {
            const float px = x + 0.5f, py = y + 0.5f;
            const float a = borde(v[1]->pos, v[2]->pos, px, py) / area, b = borde(v[2]->pos, v[0]->pos, px, py) / area, g = 1 - a - b;
            if (a < 0 || b < 0 || g < 0 || (a == 0 && area < 0)) continue;
            const float u = a * v[0]->uv.x + b * v[1]->uv.x + g * v[2]->uv.x, t = a * v[0]->uv.y + b * v[1]->uv.y + g * v[2]->uv.y;
            const unsigned char* s = tex + (size_t(std::min(th - 1, int(t * th))) * tw + std::min(tw - 1, int(u * tw))) * 4;
            float color[4];
            for (int k = 0; k < 4; ++k) {
              color[k] = (a * ((v[0]->col >> (8 * k)) & 255) + b * ((v[1]->col >> (8 * k)) & 255) + g * ((v[2]->col >> (8 * k)) & 255)) / 255.0f * s[k] / 255.0f;
            }
            float* p = &rgb[(size_t(y) * w + x) * 3];
            for (int k = 0; k < 3; ++k) p[k] = p[k] * (1 - color[3]) + color[k] * color[3];
          }
        }
      }
    }
  }
  std::ofstream f(ruta, std::ios::binary);
  f << "P6\n" << w << " " << h << "\n255\n";
  for (float c : rgb) f.put(char(int(std::fmin(1.0f, c) * 255 + 0.5f)));
}

int main(int n, char** v) {
  if (n < 3) return 2;
  auto& h = halo3::GetSettings();
  auto& k = rex::x360::GetDekoSettings();
  for (rex::SettingOwner* o : {(rex::SettingOwner*)&h, (rex::SettingOwner*)&k, (rex::SettingOwner*)&g_apu,
                               (rex::SettingOwner*)&g_hid, (rex::SettingOwner*)&g_hid_switch, (rex::SettingOwner*)&g_kernel}) {
    COMPROBAR(REX_SETTINGS().Register(*o).has_value());
  }
  halo3::AddOldSettingNames(REX_SETTINGS());
  const std::filesystem::path carpeta = v[2], ruta = carpeta / "halo3-menu.toml";
  std::filesystem::create_directories(carpeta);
  if (n > 3) {
    { std::ofstream(carpeta / "halo3.toml") << "halo3_cpu_mhz = 0\n[halo3]\nbrightness = 1.5\n[apu]\nmute = true\n"; }
    halo3::menu::CargarAjustes(ruta);  // in the order of the app: the menu's file first, and still above
    COMPROBAR(REX_SETTINGS().Load(carpeta / "halo3.toml", rex::SettingLayer::kFile).has_value());
    COMPROBAR(h.cpu_mhz.Get() == 1785 && std::fabs(h.brightness.Get() - 1.1) < 1e-9);
    COMPROBAR(h.system_link.Get() && h.link_server.Get() == "halo.example.net, 192.168.1.20:5000");
    COMPROBAR(g_apu.max_queued_frames.Get() == 16 && std::fabs(g_apu.gain.Get() - 0.9) < 1e-9 && g_apu.mute.Get());
    return g_mal != 0;
  }
  std::filesystem::remove(ruta);

  // ---- the file
  using namespace halo3::ajustes;
  std::string t = Poner("", "a", "1");
  t = Poner(t, "ab", "2");
  t = Poner(t, "a", "3");
  COMPROBAR(t == std::string(kCabecera) + "a = 3\nab = 2\n");
  COMPROBAR(Leer(t, "a") == "3" && Leer(t, "ab") == "2" && Leer(t, "b").empty());
  COMPROBAR(Poner("# x\r\na=1\nc = 2", "a", "5") == "# x\r\na = 5\nc = 2\n");
  COMPROBAR(Leer("a =  7 \r\n", "a") == "7");
  COMPROBAR(Actualizar("# x\nhalo3_cpu_mhz = 1785\naudio_volume = 40\naudio_volume = 100\nhalo3.brightness = 1.2\nregistro_ralentizaciones = true\n") ==
            "# x\nhalo3.cpu_mhz = 1785\napu.gain = 0.4\napu.gain = 1.0\nhalo3.brightness = 1.2\nperf.registro_ralentizaciones = true\n# version 2\n");
  // Version 2 forgets the resolution and the deep measuring kept before it, once.
  COMPROBAR(Actualizar("gpu.deko.escena_octavos = 8\ngpu.deko.perfil_gpu_s = 20\napu.mute = true\n") == "apu.mute = true\n# version 2\n");
  COMPROBAR(Actualizar("gpu.deko.escena_octavos = 8\n# version 2\n") == "gpu.deko.escena_octavos = 8\n# version 2\n");
  COMPROBAR(Actualizar(Poner("", "gpu.deko.escena_octavos", "7")) == Poner("", "gpu.deko.escena_octavos", "7"));
  COMPROBAR(Actualizar("").empty());

  ImGui::CreateContext();
  ImGuiIO& io = ImGui::GetIO();
  io.IniFilename = nullptr;
  io.DisplaySize = ImVec2(1280, 720);
  io.DeltaTime = 1.0f / 30;
  io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;
  io.BackendFlags |= ImGuiBackendFlags_HasGamepad;
  io.ConfigNavSwapGamepadButtons = true;
  io.Fonts->AddFontFromFileTTF(v[1], 26.0f);
  unsigned char* tex;
  int tw, th;
  io.Fonts->GetTexDataAsRGBA32(&tex, &tw, &th);

  int logros = 0, todos = 0, salir = 0;
  bool abierto = true;
  std::vector<std::function<void()>> despues;  // what waits for the end of the frame
  halo3::menu::CargarAjustes(ruta);
  const auto crear = [&] {
    abierto = true;
    return halo3::menu::Crear({[&](bool si) { g_contador = si; }, [&] { ++logros; }, [&] { ++todos; }, [&] { ++salir; },
                               [&](std::function<void()> f) { despues.push_back(std::move(f)); }});
  };
  auto menu = crear();
  const auto cuadro = [&] {
    halo3::gpu::g_swaps += 1;
    ImGui::NewFrame();
    abierto = menu->Draw(io);
    ImGui::Render();
    for (auto& f : std::exchange(despues, {})) f();
  };
  const auto pulsar = [&](ImGuiKey k) {
    io.AddKeyEvent(k, true);
    cuadro();
    io.AddKeyEvent(k, false);
    cuadro();
  };
  const auto tocar = [&](float x, float y) {
    io.AddMousePosEvent(x, y);
    io.AddMouseButtonEvent(0, true);
    cuadro();
    cuadro();
    io.AddMouseButtonEvent(0, false);
    cuadro();
    io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
    cuadro();
  };
  const auto foto = [&](const char* nombre) { Pintar(ImGui::GetDrawData(), tex, tw, th, (carpeta / nombre).string().c_str()); };
  const auto archivo = [&] {
    std::ifstream f(ruta, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(f), {});
  };
  // As the Switch driver sends the controller (sdk/src/ui/switch/switch_ui_driver.cpp).
  constexpr ImGuiKey A = ImGuiKey_Space, B = ImGuiKey_Escape, L = ImGuiKey_PageUp, R = ImGuiKey_PageDown;
  constexpr ImGuiKey Abajo = ImGuiKey_DownArrow, Arriba = ImGuiKey_UpArrow, Izq = ImGuiKey_LeftArrow,
                     Der = ImGuiKey_RightArrow;

  // The buttons that opened it are still down: nothing may move.
  io.AddKeyEvent(ImGuiKey_F10, true);
  for (int i = 0; i < 40; ++i) cuadro();
  io.AddKeyEvent(ImGuiKey_F10, false);
  cuadro();
  foto("vitesse.ppm");

  // Graphics: light and back, both settings and the file
  pulsar(A);
  COMPROBAR(!h.motion_blur.Get() && !k.anisotropico_del_juego.Get());
  COMPROBAR(Leer(archivo(), "halo3.motion_blur") == "false" && Leer(archivo(), "gpu.deko.anisotropico_del_juego") == "false");
  pulsar(Der);
  COMPROBAR(h.motion_blur.Get() && k.anisotropico_del_juego.Get());
  // Resolution: at once
  pulsar(Abajo);
  const int32_t antes = k.escena_octavos.Get();
  pulsar(Der);
  COMPROBAR(k.escena_octavos.Get() != antes && Leer(archivo(), "gpu.deko.escena_octavos") == std::to_string(k.escena_octavos.Get()));
  // Processor, two rows down: right, right, round to normal, left to the last
  pulsar(Abajo);
  pulsar(Abajo);
  pulsar(Der);
  COMPROBAR(h.cpu_mhz.Get() == 1224);
  pulsar(Der);
  pulsar(Der);
  COMPROBAR(h.cpu_mhz.Get() == 0);
  pulsar(Izq);
  COMPROBAR(h.cpu_mhz.Get() == 1785 && Leer(archivo(), "halo3.cpu_mhz") == "1785");
  // The counter: up from the fourth row to the first, and once more the last
  for (int i = 0; i < 4; ++i) pulsar(Arriba);
  pulsar(A);
  COMPROBAR(g_contador && Leer(archivo(), "halo3.frame_counter") == "true");

  // Picture: brightness stops at its ends; a mixed preset
  pulsar(R);
  for (int i = 0; i < 30; ++i) pulsar(Der);
  COMPROBAR(std::fabs(h.brightness.Get() - 2.0) < 1e-9);
  for (int i = 0; i < 9; ++i) pulsar(Izq);
  COMPROBAR(std::fabs(h.brightness.Get() - 1.1) < 1e-9 && Leer(archivo(), "halo3.brightness") == "1.1");
  pulsar(Abajo);
  pulsar(A);
  COMPROBAR(!h.motion_blur.Get() && k.anisotropico_del_juego.Get());
  foto("image.ppm");
  // By touch: the first section, then the arrows and the name of a row
  tocar(180, 140);
  tocar(1140, 40 + 134 + 24);  // the mixed preset takes the first value
  COMPROBAR(h.motion_blur.Get() && k.anisotropico_del_juego.Get());
  tocar(300, 40 + 134 + 24);
  COMPROBAR(!h.motion_blur.Get() && !k.anisotropico_del_juego.Get());

  // Sound: what waits for the next start leaves the engine alone
  pulsar(R);
  pulsar(R);
  pulsar(Izq);
  COMPROBAR(std::fabs(g_apu.gain.Get() - 0.9) < 1e-9);
  pulsar(Abajo);
  pulsar(Abajo);
  pulsar(Der);
  COMPROBAR(g_apu.max_queued_frames.Get() == 10 && Leer(archivo(), "apu.max_queued_frames") == "16");
  foto("son.ppm");
  pulsar(R);
  foto("commandes.ppm");

  // Network: System Link waits for the next start; the address is at once, and only if it is one
  pulsar(R);
  cuadro();
  foto("reseau-coupe.ppm");
  pulsar(A);
  COMPROBAR(!h.system_link.Get() && Leer(archivo(), "halo3.system_link") == "true");
  g_en_red = true;
  g_red.up = true;
  pulsar(Abajo);
  g_escrito = "http://nope";
  pulsar(A);
  COMPROBAR(h.link_server.Get().empty() && g_servidores == "-" && Leer(archivo(), "halo3.link_server").empty());
  cuadro();
  foto("reseau-adresse.ppm");
  g_escrito = " halo.example.net;192.168.1.20:5000 ";
  pulsar(A);
  COMPROBAR(h.link_server.Get() == "halo.example.net, 192.168.1.20:5000" && g_servidores == h.link_server.Get());
  COMPROBAR(Leer(archivo(), "halo3.link_server") == "\"halo.example.net, 192.168.1.20:5000\"");
  g_acepta = false;
  g_escrito = "other";
  pulsar(A);
  COMPROBAR(g_antes == h.link_server.Get() && h.link_server.Get() == "halo.example.net, 192.168.1.20:5000");
  using Servidor = halo3::link::State::Server;
  g_red.near = 3, g_red.others = 1, g_red.server = Servidor::kHere, g_red.server_players = 7, g_red.server_ms = 45;
  pulsar(Abajo);
  pulsar(A);  // only to read
  pulsar(Der);
  cuadro();
  foto("reseau.ppm");
  for (const Servidor s : {Servidor::kNone, Servidor::kLooking, Servidor::kUnknownName, Servidor::kSilent}) {
    g_red.server = s;
    cuadro();
  }

  // More: the slowdown log turns on at once, and only then notes a moment
  pulsar(R);
  pulsar(Abajo);
  pulsar(A);
  COMPROBAR(!rex::diario::TomarMarca() && !rex::diario::Toca());
  pulsar(Arriba);
  pulsar(A);
  COMPROBAR(rex::diario::Encendido() && Leer(archivo(), "perf.registro_ralentizaciones") == "true");
  pulsar(Abajo);
  pulsar(A);
  COMPROBAR(rex::diario::TomarMarca());
  pulsar(Arriba);
  // Quitting asks; B takes the question back and does not close
  pulsar(Arriba);
  pulsar(A);
  COMPROBAR(salir == 0);
  foto("plus.ppm");
  pulsar(B);
  COMPROBAR(abierto);
  pulsar(A);
  pulsar(A);
  COMPROBAR(salir == 1);
  const auto cerrar = [&] {
    pulsar(B);
    COMPROBAR(abierto && menu->WantsExclusiveInput());  // the button is still down: the game does not see it
    std::this_thread::sleep_for(std::chrono::milliseconds(350));
    cuadro();
    COMPROBAR(!abierto);
  };
  cerrar();

  // The next start (a process of its own: what is chosen in one stays above the files) reads it back.
  menu.reset();
  COMPROBAR(std::system(("\"" + std::string(v[0]) + "\" \"" + v[1] + "\" \"" + v[2] + "\" again").c_str()) == 0);

  // Forgetting
  menu = crear();
  cuadro();
  pulsar(L);
  pulsar(Arriba);
  pulsar(Arriba);
  pulsar(A);
  pulsar(A);
  COMPROBAR(!std::filesystem::exists(ruta));
  cuadro();
  cerrar();
  io.DisplaySize = ImVec2(1920, 1080);
  menu = crear();
  cuadro();
  foto("1080.ppm");

  // ---- What MATCHMAKING says: the line stays while it waits, goes by itself after the end, and never covers the menu
  using matchmaking = halo3::matchmaking::Status;
  io.DisplaySize = ImVec2(1280, 720);
  const auto trazos = [] { return ImGui::GetDrawData()->TotalVtxCount; };
  auto linea = halo3::menu::CreateMatchmakingLine();
  const auto paso = [&] {
    ImGui::NewFrame();
    const bool sigue = linea->Draw(io);
    ImGui::Render();
    return sigue;
  };
  g_busqueda = matchmaking::kLooking;
  COMPROBAR(paso() && trazos() == 0);  // the menu is open
  menu.reset();
  COMPROBAR(!linea->WantsExclusiveInput());
  int numero = 0;
  for (const matchmaking s : {matchmaking::kOff, matchmaking::kNoNetwork, matchmaking::kLooking, matchmaking::kJoining,
                              matchmaking::kJoined, matchmaking::kHosting, matchmaking::kFound, matchmaking::kFailed}) {
    g_busqueda = s;
    COMPROBAR(paso() && trazos() > 0);
    for (const ImDrawVert& p : ImGui::GetForegroundDrawList()->VtxBuffer) {
      COMPROBAR(p.pos.x >= 0 && p.pos.x <= io.DisplaySize.x && p.pos.y >= 0);
    }
    foto(("matchmaking-" + std::to_string(numero++) + ".ppm").c_str());
  }
  std::this_thread::sleep_for(std::chrono::milliseconds(8100));
  COMPROBAR(!paso());  // kFailed: read by now
  linea = halo3::menu::CreateMatchmakingLine();
  g_busqueda = matchmaking::kHosting;
  COMPROBAR(paso());
  std::this_thread::sleep_for(std::chrono::milliseconds(8100));
  COMPROBAR(paso());  // it still waits for somebody
  g_busqueda = matchmaking::kNone;
  COMPROBAR(!paso());
  std::printf(g_mal ? "%d wrong\n" : "all right\n", g_mal);
  return g_mal != 0;
}
