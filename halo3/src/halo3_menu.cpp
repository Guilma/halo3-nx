#include "halo3_menu.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <iterator>
#include <mutex>
#include <string>
#include <system_error>

#include <imgui.h>

#include <rex/diario.h>
#include <rex/logging/log_category.h>
#include <rex/app/app.h>
#include <rex/platform.h>
#include <rex/setting.h>
#include <rex/settings_registry.h>
#include <rex/ui/ui_system.h>

#include "halo3_ajustes.h"
#include "halo3_captura.h"
#include "halo3_contadores.h"
#include "halo3_matchmaking.h"
#include "halo3_menu_vista.h"
#include "halo3_network.h"
#include "halo3_relojes.h"
#include "halo3_settings.h"

#if REX_PLATFORM_SWITCH
#include <switch.h>
#endif

namespace halo3::menu {
namespace {

std::filesystem::path g_ruta;
std::string g_texto;  // the file, as it is on the card
ImFont* g_fuente = nullptr;
bool g_iconos = false;
bool g_contador = false;  // the frame counter is on screen

bool g_previo = false;  // the text screen before the game (Previo): the file's value is the one that counts

// The value in use, as text; empty for a setting that does not exist (another driver).
std::string Vigente(std::string_view clave) {
  if (g_previo) {
    if (std::string guardado = ajustes::Leer(g_texto, clave); !guardado.empty()) {
      return guardado;
    }
  }
  const auto ajuste = REX_SETTINGS().Find(clave);
  return ajuste ? (*ajuste)->GetText() : std::string();
}
bool Cambiar(std::string_view clave, std::string_view valor) {
  return REX_SETTINGS().SetText(rex::SettingLayer::kRuntime, clave, valor).has_value();
}

void Escribir() {
  // Whole or not at all: the console can be switched off at any time.
  std::filesystem::path parte = g_ruta;
  parte += ".part";
  std::error_code ec;
  {
    std::ofstream f(parte, std::ios::binary | std::ios::trunc);
    f.write(g_texto.data(), std::streamsize(g_texto.size()));
    f.flush();
    if (!f) {
      REXLOG_WARN("[menu] {} could not be written", parte.string());
      return;
    }
  }
  std::filesystem::remove(g_ruta, ec);  // FAT does not rename over a file
  std::filesystem::rename(parte, g_ruta, ec);
  if (ec) {
    REXLOG_WARN("[menu] {} could not be written: {}", g_ruta.string(), ec.message());
  }
}

void Guardar(const std::string& clave, const std::string& valor) {
  g_texto = ajustes::Poner(g_texto, clave, valor);
  Escribir();
}

bool EnFrances() {
#if REX_PLATFORM_SWITCH
  static const bool frances = [] {
    u64 codigo = 0;
    SetLanguage idioma = SetLanguage_ENUS;
    if (R_FAILED(setInitialize())) {
      return false;
    }
    const bool bien = R_SUCCEEDED(setGetSystemLanguage(&codigo)) && R_SUCCEEDED(setMakeLanguage(codigo, &idioma));
    setExit();
    return bien && (idioma == SetLanguage_FR || idioma == SetLanguage_FRCA);
  }();
  return frances;
#else
  const char* l = std::getenv("LANG");
  return l && std::strncmp(l, "fr", 2) == 0;
#endif
}

const char* T(const char* fr, const char* en) { return EnFrances() ? fr : en; }

// The value of the list that means the same ("1" and "1.0").
std::string EnLista(const std::vector<Valor>& valores, const std::string& ahora) {
  for (const Valor& v : valores) {
    if (v.clave == ahora) {
      return v.clave;
    }
  }
  char *fin_a = nullptr, *fin_v = nullptr;
  const double a = std::strtod(ahora.c_str(), &fin_a);
  for (const Valor& v : valores) {
    const double b = std::strtod(v.clave.c_str(), &fin_v);
    if (fin_a != ahora.c_str() && fin_v != v.clave.c_str() && std::abs(a - b) < 1e-3) {
      return v.clave;
    }
  }
  return ahora;
}

// A setting the engine reads all the time.
Opcion EnMarcha(int seccion, std::string nombre, std::string ayuda, const char* clave, std::vector<Valor> valores) {
  Opcion o;
  o.seccion = seccion;
  o.nombre = std::move(nombre);
  o.ayuda = std::move(ayuda);
  o.leer = [clave, valores] { return EnLista(valores, Vigente(clave)); };
  o.poner = [clave](const std::string& v) {
    if (g_previo || Cambiar(clave, v)) {
      Guardar(clave, v);
    }
  };
  o.valores = std::move(valores);
  return o;
}

// A setting read when the game starts: only the file changes.
Opcion AlEmpezar(int seccion, std::string nombre, std::string ayuda, const char* clave, std::vector<Valor> valores) {
  Opcion o = EnMarcha(seccion, std::move(nombre), std::move(ayuda), clave, std::move(valores));
  o.reinicio = true;
  o.leer = [clave, valores = o.valores] {
    const std::string guardado = ajustes::Leer(g_texto, clave);
    return EnLista(valores, guardado.empty() ? Vigente(clave) : guardado);
  };
  o.poner = [clave](const std::string& v) { Guardar(clave, v); };
  return o;
}

Opcion Accion(int seccion, std::string nombre, std::string ayuda, std::function<void()> accion, bool confirmar = false) {
  Opcion o;
  o.seccion = seccion;
  o.nombre = std::move(nombre);
  o.ayuda = std::move(ayuda);
  o.accion = std::move(accion);
  o.confirmar = confirmar;
  return o;
}

constexpr const char* kDesenfoque = "halo3.motion_blur";
constexpr const char* kAnisotropia = "gpu.deko.anisotropico_del_juego";

// ---- The network's rows

bool g_mala_direccion = false;  // what was typed last is no address

void PedirServidor() {
  std::string texto = GetSettings().link_server.Get();
  if (!network::AskText(T("Adresse du serveur", "Server's address"), "192.168.1.20   halo.example.net", texto)) {
    return;
  }
  const std::string limpio = link::CleanServers(texto);
  g_mala_direccion = limpio.empty() && texto.find_first_not_of(" ,;") != texto.npos;
  if (g_mala_direccion) {
    return;  // the one before stays
  }
  if (Cambiar("halo3.link_server", limpio)) {
    Guardar("halo3.link_server", "\"" + limpio + "\"");  // CleanServers leaves nothing that needs more
    network::SetServers(limpio);
  }
}

std::string TextoServidor() {
  if (g_mala_direccion) {
    return T("Adresse pas comprise", "Not an address");
  }
  const std::string ahora = GetSettings().link_server.Get();
  return ahora.empty() ? T("Aucune", "None") : ahora;
}

std::string TextoConsolas() {
  if (!network::Running()) {
    return T("Coupé", "Off");
  }
  const link::State s = network::GetState();
  if (s.port_taken) {
    return T("Port déjà utilisé", "Port in use");
  }
  if (!s.up) {
    return T("Pas de réseau", "No network");
  }
  std::string texto = s.near ? std::to_string(s.near) : std::string(T("Aucune", "None"));
  if (s.others) {
    texto += T(", autre version : ", ", other version: ") + std::to_string(s.others);
  }
  return texto;
}

std::string TextoRespuesta() {
  const link::State s = network::GetState();
  if (!s.up) {
    return "-";
  }
  switch (s.server) {
    case link::State::Server::kNone: return "-";
    case link::State::Server::kLooking: return T("Recherche...", "Looking...");
    case link::State::Server::kUnknownName: return T("Nom introuvable", "Name not found");
    case link::State::Server::kSilent: return T("Pas de réponse", "No answer");
    case link::State::Server::kHere: break;
  }
  std::string texto = T("Oui", "Yes");
  if (s.server_players) {
    texto += ", " + std::to_string(s.server_players) +
             (s.server_players == 1 ? T(" joueur", " player") : T(" joueurs", " players"));
  }
  if (s.server_ms >= 0) {
    texto += ", " + std::to_string(s.server_ms) + " ms";
  }
  return texto;
}

// What turned the CPU sampler on before perf.perfil_cpu (nx-mod 1.0): only looked for to bring the choice over.
std::filesystem::path TestigoMedidas() { return g_ruta.parent_path() / "logs" / "rex" / "perfil_pilas.flag"; }

std::vector<Opcion> Opciones(const Acciones& acciones) {
  const std::vector<Valor> si_no = {{"false", T("Non", "No")}, {"true", T("Oui", "Yes")}};
  std::vector<Opcion> v;

  // ---- 0: speed
  Opcion graficos = EnMarcha(0, T("Graphismes", "Graphics"),
                             T("Allégés : sans flou de mouvement, et les textures vues de biais sont moins nettes. La puce "
                               "graphique a moins de travail.",
                               "Light: no motion blur, and textures seen at an angle are less sharp. Less work for the GPU."),
                             kDesenfoque, {});
  graficos.leer = [] {
    const std::string a = Vigente(kDesenfoque), b = Vigente(kAnisotropia);
    return a == b ? a : std::string(T("Personnalisés", "Custom"));
  };
  graficos.poner = [](const std::string& x) {
    for (const char* clave : {kDesenfoque, kAnisotropia}) {
      Cambiar(clave, x);
      Guardar(clave, x);
    }
  };
  graficos.valores = {{"true", T("Complets", "Full")}, {"false", T("Allégés", "Light")}};
  v.push_back(std::move(graficos));
  v.push_back(EnMarcha(0, T("Résolution", "Resolution"),
                        T("Automatique : baisse un peu pendant les scènes lourdes, et remonte dès que possible. Plus bas : moins de "
                          "travail pour la puce graphique, mais un décor plus flou ; les textes et le viseur restent nets.",
                          "Automatic: a little lower in heavy scenes, and back up as soon as it can. Lower: less work for the GPU, "
                          "but a blurrier scene; the text and the HUD stay sharp."),
                        "gpu.deko.escena_octavos",
                        {{"0", T("Automatique", "Automatic")}, {"8", T("Normale (1152 x 640)", "Normal (1152 x 640)")}, {"7", "1008 x 560"}, {"6", "864 x 480"},
                         {"5", "720 x 400"}, {"4", "576 x 320"}}));
  v.push_back(AlEmpezar(0, T("Contours du menu principal", "Main menu edges"),
                        T("Lissés, comme sur la Xbox 360 : quatre fois plus de points à calculer, seulement dans le menu "
                          "principal du jeu.",
                          "Smooth, as on the Xbox 360: four times the points to work out, only in the game's main menu."),
                        "gpu.deko.muestras_4x", {{"false", T("Rapides", "Fast")}, {"true", T("Lissés", "Smooth")}}));
  v.push_back(EnMarcha(0, T("Processeur pendant le jeu", "Processor while playing"),
                       T("Plus vite quand c'est lui qui limite. La console chauffe plus et la batterie se vide plus vite.",
                         "Faster when it is the limit. The console gets hotter and the battery lasts less."),
                       "halo3.cpu_mhz",
                       {{"0", T("Normal", "Normal")}, {"1224", "1224 MHz"}, {"1785", "1785 MHz"}}));
  v.push_back(EnMarcha(0, T("Mode portable rapide", "Fast handheld mode"),
                       T("Le mode officiel des jeux exigeants, en portable : puce graphique à 460 MHz au lieu de 307.",
                         "The official mode of demanding games, handheld: GPU at 460 MHz instead of 307."),
                       "halo3.handheld_performance", si_no));
  v.push_back(EnMarcha(0, T("Chargements accélérés", "Faster loading"),
                       T("Le processeur à 1785 MHz pendant les chargements, comme les jeux du commerce.",
                         "The processor at 1785 MHz while loading, as commercial games do."),
                       "halo3.loading_boost", si_no));
  Opcion contador = EnMarcha(0, T("Compteur d'images", "Frame counter"),
                             T("Affiche les images par seconde à l'écran.", "Shows the frames per second on screen."),
                             "halo3.frame_counter", si_no);
  contador.leer = [] { return std::string(g_contador ? "true" : "false"); };
  contador.poner = [mostrar = acciones.contador](const std::string& x) {
    g_contador = x == "true";
    mostrar(g_contador);
    Guardar("halo3.frame_counter", x);
  };
  v.push_back(std::move(contador));

  // ---- 1: picture
  std::vector<Valor> brillo;
  for (int i = 5; i <= 20; ++i) {
    char clave[8], texto[8];
    std::snprintf(clave, sizeof(clave), "%d.%d", i / 10, i % 10);
    std::snprintf(texto, sizeof(texto), "%d %%", i * 10);
    brillo.push_back({clave, texto});
  }
  v.push_back(EnMarcha(1, T("Luminosité", "Brightness"), T("100 % : l'image d'origine.", "100 %: the original picture."),
                       "halo3.brightness", brillo));
  v.back().ciclo = false;
  v.push_back(EnMarcha(1, T("Flou de mouvement", "Motion blur"),
                       T("Celui de la Xbox 360. Sans lui, la puce graphique a un peu moins de travail.",
                         "The Xbox 360's. Without it the GPU has a little less work."),
                       kDesenfoque, si_no));
  v.push_back(EnMarcha(1, T("Textures nettes de biais", "Sharp textures at an angle"),
                       T("Les sols et les murs qui s'éloignent restent nets.", "Floors and walls stay sharp far away."),
                       kAnisotropia, si_no));
  v.push_back(EnMarcha(1, T("Particules et halos", "Particles and flares"),
                       T("Étincelles, fumées, halos de lumière et remous. Sans elles, des effets du jeu manquent.",
                         "Sparks, smoke, light flares and ripples. Without them some of the game's effects are missing."),
                       "gpu.deko.exportacion_memoria", si_no));
  v.push_back(EnMarcha(1, T("Eau", "Water"), T("Sans elle, l'eau n'est plus dessinée.", "Without it water is not drawn."),
                       "gpu.deko.parches", si_no));

  // ---- 2: sound
  std::vector<Valor> volumen;
  for (int i = 0; i <= 100; i += 10) {
    char clave[8];
    std::snprintf(clave, sizeof(clave), "%d.%d", i / 100, i / 10 % 10);
    volumen.push_back({clave, std::to_string(i) + " %"});
  }
  v.push_back(EnMarcha(2, T("Volume du jeu", "Game volume"),
                       T("En plus du volume de la console.", "On top of the console's own volume."), "apu.gain", volumen));
  v.back().ciclo = false;
  v.push_back(EnMarcha(2, T("Couper le son", "Mute"), T("Le jeu continue sans son.", "The game goes on without sound."),
                       "apu.mute", si_no));
  v.push_back(AlEmpezar(2, T("Réserve de son", "Sound kept ready"),
                        T("Plus grande : moins de grésillements, mais le son arrive un peu plus tard.",
                          "Larger: less crackling, but the sound comes a little later."),
                        "apu.max_queued_frames",
                        {{"6", T("Petite", "Small")}, {"10", T("Normale", "Normal")}, {"16", T("Grande", "Large")},
                         {"24", T("Très grande", "Very large")}}));

  // ---- 3: controls
  v.push_back(EnMarcha(3, T("Boutons A, B, X, Y", "A, B, X, Y buttons"),
                       T("Par lettre : A accepte, comme sur Switch. Par position : le bouton du bas accepte, comme sur Xbox.",
                         "By letter: A accepts, as on the Switch. By position: the bottom button accepts, as on an Xbox."),
                       "hid.switch.xbox_layout",
                       {{"false", T("Par lettre", "By letter")}, {"true", T("Par position", "By position")}}));
  v.push_back(EnMarcha(3, T("Vibrations", "Vibration"), T("Celles du jeu.", "The game's."), "hid.vibration", si_no));
  v.push_back(AlEmpezar(3, T("Langue du jeu", "Game language"),
                        T("Seulement si votre disque contient cette langue.", "Only if your disc has that language."),
                        "kernel.user_language",
                        {{"1", "English"}, {"4", "Français"}, {"3", "Deutsch"}, {"5", "Español"}, {"6", "Italiano"},
                         {"9", "Português"}}));

  // ---- 4: network
  v.push_back(AlEmpezar(4, "System Link",
                        T("Jouer avec d'autres consoles qui ont ce port : dans le jeu, choisissez MATCHMAKING. Coupé, rien n'est "
                          "envoyé. Nintendo peut bannir une Switch moddée en ligne.",
                          "Play with other consoles that have this port: in the game, choose MATCHMAKING. Off, nothing is sent. "
                          "Nintendo can ban a modded Switch that is online."),
                        "halo3.system_link", si_no));
  v.push_back(Accion(4, T("Adresse du serveur", "Server's address"),
                     T("Seulement pour jouer par internet, et la même pour tous. Sur un même réseau, les consoles se trouvent toutes "
                       "seules. Effacez-la pour ne plus l'utiliser.",
                       "Only to play over the internet, and the same for everybody. On one network the consoles find each other. "
                       "Clear it to stop using it."),
                     [despues = acciones.despues] { despues(PedirServidor); }));
  v.back().leer = TextoServidor;
  v.push_back(Accion(4, T("Consoles sur ce réseau", "Consoles on this network"),
                     T("Celles qui s'entendent sans serveur. Pour jouer ensemble, il faut la même version de ce port.",
                       "Those that hear each other without a server. To play together everybody needs the same version of this port."),
                     {}));
  v.back().leer = TextoConsolas;
  v.push_back(Accion(4, T("Réponse du serveur", "Server's answer"),
                     T("Le temps est celui d'un aller simple. Dans le jeu, MATCHMAKING rejoint le salon le plus rempli, ou en ouvre "
                       "un s'il n'y a personne.",
                       "The time is one way. In the game, MATCHMAKING joins the fullest lobby, or opens one if nobody is there."),
                     {}));
  v.back().leer = TextoRespuesta;

  // ---- 5: more
  v.push_back(EnMarcha(5, T("Journal des ralentissements", "Slowdown log"),
                       T("Dès que les images par seconde baissent, note dans logs/rex/ralentissements.log ce que faisait le jeu.",
                         "Whenever the frame rate falls, writes to logs/rex/ralentissements.log what the game was doing."),
                       "perf.registro_ralentizaciones", si_no));
  v.push_back(Accion(5, T("Noter ce moment", "Note this moment"),
                     T("Ajoute au journal les 8 secondes d'avant ce menu. Le journal doit être allumé.",
                       "Adds the 8 seconds before this menu to the log. The log has to be on."),
                     [] {
                       if (rex::diario::Encendido()) {
                         rex::diario::Marcar();
                       }
                     }));
  v.push_back(Accion(5, T("Photo pour l'analyse", "Photo to look into"),
                     T("Fermez ce menu et regardez ce qui est mal dessiné : 5 secondes après, l'image et tout ce qui la compose "
                       "vont dans logs/rex. Petite pause normale.",
                       "Close this menu and look at what is drawn wrong: 5 seconds later the picture and all it is made of go "
                       "to logs/rex. A short pause is normal."),
                     [] { nfsmw::captura::PedirFoto(5); }));
  Opcion medidas = AlEmpezar(5, T("Mesures poussées", "Deep measuring"),
                             T("Mesure tout, tout le temps, dans logs/rex/rex_perfil.log. Ralentit le jeu : seulement sur demande.",
                               "Measures everything all the time, in logs/rex/rex_perfil.log. Slows the game: only if asked."),
                             "gpu.deko.perfil_gpu_s", {{"0", T("Non", "No")}, {"20", T("Oui", "Yes")}});
  medidas.poner = [](const std::string& x) {
    Guardar("gpu.deko.perfil_gpu_s", x);
    Guardar("perf.perfil_cpu", x == "0" ? "false" : "true");
  };
  v.push_back(std::move(medidas));
  v.push_back(Accion(5, T("Succès", "Achievements"), T("La liste des succès de Halo 3.", "Halo 3's achievements."),
                     acciones.logros));
  v.push_back(Accion(5, T("Tous les réglages du moteur", "All the engine's settings"),
                     T("La liste complète, en anglais, pour les essais. L + R + droite la ferme.",
                       "The whole list, for testing. L + R + right closes it."),
                     acciones.todos_los_ajustes));
  v.push_back(Accion(5, T("Oublier les choix faits ici", "Forget the choices made here"),
                     T("Au prochain démarrage, le jeu reprend les réglages de halo3.toml.",
                       "At the next start the game goes back to the settings of halo3.toml."),
                     [] {
                       std::error_code ec;
                       std::filesystem::remove(g_ruta, ec);
                       g_texto.clear();
                     },
                     true));
  v.push_back(Accion(5, T("Quitter Halo 3", "Quit Halo 3"),
                     T("Ce qui n'est pas enregistré dans le jeu est perdu.", "What the game has not saved is lost."),
                     acciones.salir, true));
  return v;
}

class Menu;
Menu* g_menu = nullptr;  // the one on screen. UI thread
std::atomic<uint32_t> g_dibujados{0};   // its frames built
std::atomic<uint32_t> g_pulsaciones{0};  // times the hotkey reached Tecla
std::atomic<bool> g_abierto{false};
std::atomic<int64_t> g_pulsada_ms{-10000};  // when it last did

int64_t AhoraMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

class Menu final : public rex::ui::DialogBase {
 public:
  explicit Menu(Acciones acciones)
      : vista_({T("Vitesse", "Speed"), T("Image", "Picture"), T("Son", "Sound"), T("Commandes", "Controls"),
                T("Réseau", "Network"), T("Plus", "More")},
               Opciones(acciones),
               {T("Halo 3 : réglages", "Halo 3: settings"), T("Choisir", "Choose"), T("Fermer", "Close"),
                T("Rubrique", "Section"), T("Encore une fois pour confirmer", "Once more to confirm"),
                T("Au prochain démarrage du jeu.", "At the next start of the game.")}) {
    g_menu = this;
    g_dibujados = 0;
    g_mala_direccion = false;
    g_abierto = true;
    relojes::Mirar(true);
    rex::diario::Pausar(true);  // the menu itself changes the frame rate
  }
  ~Menu() override {
    if (g_menu == this) {
      g_menu = nullptr;
    }
    g_abierto = false;
    rex::diario::Pausar(false);
    relojes::Mirar(false);
  }

  bool WantsExclusiveInput() const override { return true; }

  void Cerrar() {
    if (!cerrado_) {
      cerrado_ = true;
      cerrado_a_ = std::chrono::steady_clock::now();
    }
  }

  bool Draw(ImGuiIO& io) override {
    const auto ahora = std::chrono::steady_clock::now();
    if (cerrado_) {  // the button that closed it is still down: the game gets the controller back a moment later
      return ahora - cerrado_a_ < std::chrono::milliseconds(300);
    }
    const uint64_t total = gpu::g_swaps.load(std::memory_order_relaxed);
    const double s = std::chrono::duration<double>(ahora - marca_).count();
    if (!medido_ || s >= 0.5) {
      char texto[160];
      const relojes::Velocidades mhz = relojes::Ahora();
      int n = medido_ ? std::snprintf(texto, sizeof(texto), T("%.0f images/s", "%.0f frames/s"), double(total - antes_) / s)
                      : 0;
      if (mhz.cpu) {
        n += std::snprintf(texto + n, sizeof(texto) - size_t(n), T("%sprocesseur %d MHz", "%sCPU %d MHz"), n ? "  |  " : "",
                           mhz.cpu);
      }
      if (mhz.gpu) {
        n += std::snprintf(texto + n, sizeof(texto) - size_t(n), T("%sgraphique %d MHz", "%sGPU %d MHz"), n ? "  |  " : "",
                           mhz.gpu);
      }
      if (rex::diario::Encendido()) {
        const unsigned anotados = rex::diario::Anotados();
        n += std::snprintf(texto + n, sizeof(texto) - size_t(n), T("%sjournal : %u", "%slog: %u"), n ? "  |  " : "", anotados);
      }
      estado_.assign(texto, size_t(n));
      marca_ = ahora;
      antes_ = total;
      medido_ = true;
    }
    if (!vista_.Dibujar(io, g_fuente, g_iconos, estado_)) {
      Cerrar();
    }
    if (g_dibujados.fetch_add(1, std::memory_order_relaxed) == 0) {
      REXLOG_INFO("[menu] first frame, {}x{}, {}", int(io.DisplaySize.x), int(io.DisplaySize.y),
                  g_fuente ? "the console's font" : "the engine's font");
    }
    return true;
  }

 private:
  Vista vista_;
  std::string estado_;
  std::chrono::steady_clock::time_point marca_{}, cerrado_a_{};
  uint64_t antes_ = 0;
  bool medido_ = false, cerrado_ = false;
};

// The hotkey (ui.bind.game_menu): never on screen itself, it opens and closes the menu, a new one each time.
class Tecla final : public rex::ui::DialogBase {
 public:
  explicit Tecla(rex::ui::IUISystem& ui) : ui_(ui) {}
  bool Draw(ImGuiIO&) override { return false; }
  bool OnToggle() override {
    // One press can come twice, through the engine and from Vigilar: the second would undo the first.
    const int64_t ahora = AhoraMs();
    if (ahora - g_pulsada_ms.load() < 400) {
      return true;
    }
    g_pulsada_ms = ahora;
    g_pulsaciones.fetch_add(1, std::memory_order_relaxed);
    REXLOG_INFO("[menu] {}", g_menu ? "closing" : "opening");
    if (g_menu) {
      g_menu->Cerrar();
      return true;
    }
    Acciones a;
    a.contador = [&ui = ui_](bool si) { ui.ShowOverlay("debug", si); };
    a.logros = [&ui = ui_] { Otra(ui, "achievements"); };
    a.todos_los_ajustes = [&ui = ui_] { Otra(ui, "settings"); };
    a.salir = [] { rex::app::RequestShutdown(0); };
    a.despues = [&ui = ui_](std::function<void()> f) { ui.PostTask(std::move(f)); };
    ui_.AddDialog(Crear(std::move(a)));
    return true;
  }

 private:
  // After this frame: the menu is being drawn now.
  static void Otra(rex::ui::IUISystem& ui, const char* nombre) {
    g_menu->Cerrar();
    ui.PostTask([&ui, nombre] { ui.ShowOverlay(nombre, true); });
  }
  rex::ui::IUISystem& ui_;
};

std::atomic<rex::ui::IUISystem*> g_ui{nullptr};  // from Preparar to Retirar

void PonerFuentes([[maybe_unused]] ImFontAtlas* atlas) {
#if REX_PLATFORM_SWITCH
  if (R_FAILED(plInitialize(PlServiceType_User))) {
    return;
  }
  // The atlas frees its copy; the originals are the system's shared memory.
  const auto poner = [&](PlSharedFontType tipo, const ImWchar* letras, bool sumar) -> ImFont* {
    PlFontData datos{};
    if (R_FAILED(plGetSharedFontByType(&datos, tipo)) || !datos.address || !datos.size) {
      return nullptr;
    }
    void* copia = IM_ALLOC(datos.size);
    std::memcpy(copia, datos.address, datos.size);
    ImFontConfig config;
    config.MergeMode = sumar;
    config.OversampleH = 2;
    return atlas->AddFontFromMemoryTTF(copia, int(datos.size), 26.0f, &config, letras);
  };
  static const ImWchar kLatino[] = {0x20, 0xFF, 0x152, 0x153, 0x2019, 0x2019, 0};
  static const ImWchar kBotones[] = {0xE0E0, 0xE0F0, 0};
  g_fuente = poner(PlSharedFontType_Standard, kLatino, false);
  g_iconos = g_fuente && poner(PlSharedFontType_NintendoExt, kBotones, true);
  plExit();
#endif
}

}  // namespace

void CargarAjustes(const std::filesystem::path& ruta) {
  g_ruta = ruta;
  std::error_code ec;
  std::filesystem::path parte = ruta;
  parte += ".part";
  if (!std::filesystem::exists(ruta, ec) && std::filesystem::exists(parte, ec)) {
    std::filesystem::rename(parte, ruta, ec);  // switched off between the two steps of Guardar
  }
  if (std::filesystem::is_regular_file(ruta, ec)) {
    std::ifstream f(ruta, std::ios::binary);
    g_texto.assign(std::istreambuf_iterator<char>(f), {});
    f.close();
    if (std::string nuevo = ajustes::Actualizar(g_texto); nuevo != g_texto) {  // written by an earlier version
      if (g_texto.find(ajustes::kVersion) == g_texto.npos) {
        std::filesystem::remove(TestigoMedidas(), ec);
      }
      g_texto = std::move(nuevo);
      Escribir();
    }
    if (std::filesystem::remove(TestigoMedidas(), ec) && ajustes::Leer(g_texto, "gpu.deko.perfil_gpu_s") == "20") {
      Guardar("perf.perfil_cpu", "true");
    }
    // Above halo3.toml, which has not been read yet.
    if (const auto r = REX_SETTINGS().Load(ruta, rex::SettingLayer::kEnvironment); !r) {
      REXLOG_WARN("[menu] {}: {}", ruta.string(), r.error().message);
    }
  }
}

void Preparar(rex::ui::IUISystem& ui) {
  PonerFuentes(&ui.GetFonts());
  const rex::ui::OverlayConfig tecla[] = {
      {"game_menu", {rex::VirtualKey::kF10}, [](rex::ui::IUISystem& u) -> std::unique_ptr<rex::ui::IDialog> {
         return std::make_unique<Tecla>(u);
       }}};
  if (const auto r = ui.AddOverlays(tecla); !r) {
    REXLOG_WARN("[menu] no menu: {}", r.error().message);
  } else {
    REXLOG_INFO("[menu] ready: L + R + Plus");
    g_ui = &ui;
  }
  if (Vigente("halo3.frame_counter") == "true") {
    g_contador = true;
    ui.ShowOverlay("debug", true);
  }
}

void Retirar() { g_ui = nullptr; }

#if REX_PLATFORM_SWITCH
void Vigilar() {
  static PadState mando = [] {
    PadState p;
    padInitializeAny(&p);
    return p;
  }();
  static bool antes = false;
  static uint32_t pulsaciones = 0, espera = 0, sin_dibujar = 0;
  rex::ui::IUISystem* const ui = g_ui.load();
  if (!ui) {
    return;
  }
  padUpdate(&mando);
  constexpr u64 kTecla = HidNpadButton_L | HidNpadButton_R | HidNpadButton_Plus;
  const bool ahora = (padGetButtons(&mando) & kTecla) == kTecla;
  if (ahora && !antes) {
    pulsaciones = g_pulsaciones.load();
    espera = 6;  // frames for the engine's own shortcut to do it
  }
  antes = ahora;
  // A long frame (a level loading) can bring the press here a second after the engine served it.
  if (espera && --espera == 0 && g_pulsaciones.load() == pulsaciones && AhoraMs() - g_pulsada_ms.load() > 1500) {
    REXLOG_WARN("[menu] L + R + Plus did not come through the engine: opened from here");
    ui->PostTask([ui] { ui->ToggleOverlay("game_menu"); });
  }
  // Open and never on screen: the game would be left without its controller.
  sin_dibujar = g_abierto.load() && g_dibujados.load() == 0 ? sin_dibujar + 1 : 0;
  if (sin_dibujar == 90) {
    REXLOG_WARN("[menu] open for 90 frames and never drawn: closed. Hold L while the game starts for the text menu");
    ui->PostTask([ui] {
      if (g_abierto.load()) ui->ToggleOverlay("game_menu");
    });
  }
}

namespace {
// The console's font has no accents.
std::string SinAcentos(const std::string& s) {
  static constexpr struct { const char *de, *a; } kLetras[] = {
      {"é", "e"}, {"è", "e"}, {"ê", "e"}, {"ë", "e"}, {"à", "a"}, {"â", "a"}, {"ç", "c"}, {"î", "i"}, {"ï", "i"}, {"ô", "o"},
      {"ù", "u"}, {"û", "u"}, {"É", "E"}, {"À", "A"}, {"ñ", "n"}, {"ê", "e"}, {"’", "'"}, {"ü", "u"}, {"ã", "a"}};
  std::string r;
  for (size_t i = 0; i < s.size();) {
    if (uint8_t(s[i]) < 0x80) {
      r += s[i++];
      continue;
    }
    const char* a = "?";
    for (const auto& l : kLetras) {
      if (s.compare(i, std::strlen(l.de), l.de) == 0) a = l.a;
    }
    r += a;
    for (++i; i < s.size() && (uint8_t(s[i]) & 0xC0) == 0x80;) ++i;
  }
  return r;
}
}  // namespace

void Previo() {
  padConfigureInput(1, HidNpadStyleSet_NpadStandard);
  PadState mando;
  padInitializeAny(&mando);
  bool pedido = false;
  for (int i = 0; i < 50 && !pedido; ++i) {  // the first readings after start-up are empty
    padUpdate(&mando);
    pedido = padGetButtons(&mando) & HidNpadButton_L;
    svcSleepThread(16'000'000);
  }
  if (!pedido) {
    return;
  }
  g_previo = true;
  g_contador = ajustes::Leer(g_texto, "halo3.frame_counter") == "true";
  Acciones nada;
  nada.contador = [](bool) {};
  std::vector<Opcion> opciones = Opciones(nada);
  std::erase_if(opciones, [](const Opcion& o) { return o.valores.empty(); });
  const char* const secciones[] = {T("VITESSE", "SPEED"), T("IMAGE", "PICTURE"), T("SON", "SOUND"),
                                   T("COMMANDES", "CONTROLS"), T("RESEAU", "NETWORK"), T("PLUS", "MORE")};
  consoleInit(nullptr);
  size_t fila = 0;
  bool pintar = true;
  while (appletMainLoop()) {
    if (pintar) {
      pintar = false;
      std::printf("\x1b[2J\x1b[1;1H\n  %s\n", SinAcentos(T("HALO 3 : réglages avant de jouer", "HALO 3: settings before playing")).c_str());
      int seccion = -1;
      for (size_t i = 0; i < opciones.size(); ++i) {
        const Opcion& o = opciones[i];
        if (o.seccion != seccion) {
          seccion = o.seccion;
          std::printf("\n  %s\n", SinAcentos(secciones[seccion]).c_str());
        }
        const std::string valor = o.leer();
        std::string texto = T("(par defaut)", "(default)");
        for (const Valor& v : o.valores) {
          if (v.clave == valor) texto = v.texto;
        }
        std::printf("%s %c %-34s %s\x1b[0m\n", i == fila ? "\x1b[7m" : "", i == fila ? '>' : ' ',
                    SinAcentos(o.nombre).c_str(), SinAcentos(texto).c_str());
      }
      std::printf("\n  %s\n\n  %s\n", SinAcentos(opciones[fila].ayuda).c_str(),
                  SinAcentos(T("Haut et bas : choisir.  Gauche et droite : changer.  B ou + : jouer.",
                               "Up and down: choose.  Left and right: change.  B or +: play."))
                      .c_str());
      consoleUpdate(nullptr);
    }
    padUpdate(&mando);
    const u64 k = padGetButtonsDown(&mando);
    if (k & (HidNpadButton_B | HidNpadButton_Plus)) {
      break;
    }
    if (k & HidNpadButton_AnyDown) {
      fila = (fila + 1) % opciones.size(), pintar = true;
    }
    if (k & HidNpadButton_AnyUp) {
      fila = (fila + opciones.size() - 1) % opciones.size(), pintar = true;
    }
    const int sentido = (k & (HidNpadButton_AnyRight | HidNpadButton_A)) ? 1 : (k & HidNpadButton_AnyLeft) ? -1 : 0;
    if (sentido) {
      const Opcion& o = opciones[fila];
      const std::string valor = o.leer();
      int en = 0;
      const int n = int(o.valores.size());
      for (int i = 0; i < n; ++i) {
        if (o.valores[size_t(i)].clave == valor) en = i;
      }
      en = o.ciclo ? (en + sentido + n) % n : std::clamp(en + sentido, 0, n - 1);
      o.poner(o.valores[size_t(en)].clave);
      pintar = true;
    }
    svcSleepThread(16'000'000);
  }
  std::printf("\x1b[2J\x1b[1;1H\n  %s\n", T("Demarrage...", "Starting..."));
  consoleUpdate(nullptr);
  consoleExit(nullptr);
  g_previo = false;
  if (const auto r = REX_SETTINGS().Load(g_ruta, rex::SettingLayer::kEnvironment); !r) {
    REXLOG_WARN("[menu] {}: {}", g_ruta.string(), r.error().message);
  }
}
#else
void Vigilar() {}
void Previo() {}
#endif

// ---- What MATCHMAKING is doing (halo3_matchmaking.h): a line at the top of the screen, which goes by itself.

namespace {

std::atomic<bool> g_linea{false};  // it is on the screen

const char* TextoBusqueda(matchmaking::Status s) {
  using matchmaking::Status;
  switch (s) {
    case Status::kNone: return nullptr;
    case Status::kOff:
      return T("Pour jouer avec d'autres consoles : L + R + Plus, Réseau, System Link, puis relancez le jeu.",
               "To play with other consoles: L + R + Plus, Network, System Link, then start the game again.");
    case Status::kNoNetwork: return T("La console n'est sur aucun réseau.", "The console is not on a network.");
    case Status::kLooking: return T("Recherche d'une partie...", "Looking for a game...");
    case Status::kJoining: return T("Partie trouvée, connexion...", "Found a game, joining...");
    case Status::kJoined: return T("Vous êtes dans la partie. Son chef choisit la carte et lance.",
                                   "You are in. The leader chooses the map and starts.");
    case Status::kHosting: return T("Personne pour l'instant. Votre salon est ouvert : les autres arriveront ici.",
                                    "Nobody yet. Your lobby is open: the others will come here.");
    case Status::kFound: return T("Quelqu'un est arrivé. Choisissez la carte, puis lancez.",
                                  "Somebody is here. Choose the map, then start.");
    case Status::kFailed: return T("Le salon n'a pas pu s'ouvrir sur le réseau.", "The lobby could not open on the network.");
  }
  return nullptr;
}

class Linea final : public rex::ui::DialogBase {
 public:
  ~Linea() override { g_linea = false; }

  bool Draw(ImGuiIO& io) override {
    using matchmaking::Status;
    const Status s = matchmaking::GetStatus();
    const int64_t ahora = AhoraMs();
    if (s != estado_) {
      estado_ = s;
      desde_ = ahora;
    }
    const char* texto = TextoBusqueda(s);
    const bool espera = s == Status::kLooking || s == Status::kJoining || s == Status::kHosting;
    if (!texto || (!espera && ahora - desde_ > 8000)) {
      return false;
    }
    if (g_menu) {
      return true;  // the settings are over it
    }
    const float e = std::max(0.5f, std::min(io.DisplaySize.x / 1280.0f, io.DisplaySize.y / 720.0f));
    ImFont* f = g_fuente ? g_fuente : ImGui::GetFont();
    const float talla = 24 * e, margen = 22 * e;
    const ImVec2 t = f->CalcTextSizeA(talla, 1e6f, 0, texto);
    const ImVec2 a((io.DisplaySize.x - t.x) * 0.5f - margen, 26 * e), b(a.x + t.x + 2 * margen, a.y + t.y + margen);
    ImDrawList* d = ImGui::GetForegroundDrawList();
    d->AddRectFilled(a, b, IM_COL32(14, 20, 24, 225), 10 * e);
    d->AddRect(a, b, IM_COL32(70, 96, 104, 255), 10 * e, 0, 1.5f * e);
    d->AddText(f, talla, ImVec2(a.x + margen, a.y + margen * 0.5f), IM_COL32(232, 238, 238, 255), texto);
    return true;
  }

 private:
  matchmaking::Status estado_ = matchmaking::Status::kNone;
  int64_t desde_ = 0;
};

}  // namespace

void ShowMatchmaking() {
  rex::ui::IUISystem* const ui = g_ui.load();
  if (ui && !g_linea.exchange(true)) {
    ui->PostTask([ui] { ui->AddDialog(CreateMatchmakingLine()); });
  }
}
std::unique_ptr<rex::ui::IDialog> CreateMatchmakingLine() { return std::make_unique<Linea>(); }

std::unique_ptr<rex::ui::IDialog> Crear(Acciones acciones) { return std::make_unique<Menu>(std::move(acciones)); }

}  // namespace halo3::menu
