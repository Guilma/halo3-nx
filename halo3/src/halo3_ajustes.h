// halo3 - the settings file the in-game menu writes (halo3-menu.toml, read after halo3.toml and so above it). Text in,
// text out: tools/pruebas checks it.

#pragma once

#include <algorithm>
#include <cstdlib>
#include <string>
#include <string_view>

namespace halo3::ajustes {

constexpr std::string_view kCabecera =
    "# Written by the in-game menu, and read after halo3.toml: what is here wins. Delete this file to forget it.\n"
    "# version 2\n";
constexpr std::string_view kVersion = "# version 2";

// The value of a key at the top level, as written; empty if it is not there.
inline std::string Leer(std::string_view texto, std::string_view clave) {
  for (size_t i = 0; i < texto.size();) {
    const size_t fin = std::min(texto.find('\n', i), texto.size());
    std::string_view linea = texto.substr(i, fin - i);
    i = fin + 1;
    if (linea.starts_with(clave)) {
      linea.remove_prefix(clave.size());
      const size_t valor = linea.find_first_not_of(" \t");
      if (valor != linea.npos && linea[valor] == '=') {
        const size_t desde = linea.find_first_not_of(" \t", valor + 1);
        const size_t hasta = linea.find_last_not_of(" \t\r");
        return desde == linea.npos ? std::string() : std::string(linea.substr(desde, hasta - desde + 1));
      }
    }
  }
  return {};
}

// The text with `clave = valor`, in the line it had or in a new one at the end.
inline std::string Poner(std::string_view texto, std::string_view clave, std::string_view valor) {
  std::string salida(texto.empty() ? kCabecera : std::string_view());
  bool puesto = false;
  const std::string nueva = std::string(clave) + " = " + std::string(valor) + "\n";
  for (size_t i = 0; i < texto.size();) {
    const size_t fin = std::min(texto.find('\n', i), texto.size());
    const std::string_view linea = texto.substr(i, fin - i);
    i = fin + 1;
    const size_t tras = linea.starts_with(clave) ? linea.find_first_not_of(" \t", clave.size()) : linea.npos;
    if (tras != linea.npos && linea[tras] == '=') {
      if (!puesto) {
        salida += nueva;
      }
      puesto = true;
    } else {
      salida.append(linea).append("\n");
    }
  }
  return puesto ? salida : salida + nueva;
}

// A file written before SDK 0.16, with the names of now.
inline std::string Actualizar(std::string_view texto) {
  static constexpr std::string_view kNombres[][2] = {
      {"halo3_motion_blur", "halo3.motion_blur"},
      {"halo3_brightness", "halo3.brightness"},
      {"halo3_cpu_mhz", "halo3.cpu_mhz"},
      {"halo3_handheld_performance", "halo3.handheld_performance"},
      {"halo3_loading_boost", "halo3.loading_boost"},
      {"halo3_no_esperar_pantalla", "halo3.no_esperar_pantalla"},
      {"debug_overlay_at_start", "halo3.frame_counter"},
      {"deko_anisotropico_del_juego", "gpu.deko.anisotropico_del_juego"},
      {"deko_exportacion_memoria", "gpu.deko.exportacion_memoria"},
      {"deko_parches", "gpu.deko.parches"},
      {"nfsmw_dk_perfil_gpu_s", "gpu.deko.perfil_gpu_s"},
      {"audio_mute", "apu.mute"},
      {"audio_switch_tramas_en_cola", "apu.max_queued_frames"},
      {"input_xbox_layout", "hid.switch.xbox_layout"},
      {"input_vibracion", "hid.vibration"},
      {"user_language", "kernel.user_language"},
      {"registro_ralentizaciones", "perf.registro_ralentizaciones"},
      {"relojes_consola", "perf.relojes_consola"},
  };
  std::string salida;
  // Version 2: the resolution is automatic and changes while playing, and the deep measuring is no longer left on from an
  // earlier day. What was kept of those two is forgotten, once.
  const bool antiguo = texto.find(kVersion) == texto.npos;
  for (size_t i = 0; i < texto.size();) {
    const size_t fin = std::min(texto.find('\n', i), texto.size());
    std::string linea(texto.substr(i, fin - i));
    i = fin + 1;
    const std::string_view clave = std::string_view(linea).substr(0, linea.find_first_of(" \t="));
    if (antiguo && (clave == "gpu.deko.escena_octavos" || clave == "gpu.deko.perfil_gpu_s" || clave == "nfsmw_dk_perfil_gpu_s")) {
      continue;
    }
    if (clave == "audio_volume") {  // 0 to 100; now a factor
      const int v = std::clamp(std::atoi(Leer(linea, clave).c_str()), 0, 100);
      linea = "apu.gain = " + std::to_string(v / 100) + "." + std::to_string(v / 10 % 10);
    } else {
      for (const auto& [antes, ahora] : kNombres) {
        if (clave == antes) {
          linea.replace(0, antes.size(), ahora);
          break;
        }
      }
    }
    salida += linea + "\n";
  }
  if (antiguo && !texto.empty()) {
    salida.append(kVersion).append("\n");
  }
  return salida;
}

}  // namespace halo3::ajustes
