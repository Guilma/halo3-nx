// halo3 - how the in-game menu looks and moves (halo3_menu.cpp fills it in). Only Dear ImGui, no engine: it can be
// drawn on a PC (tools/pruebas/halo3_menu_test.cpp).

#pragma once

#include <functional>
#include <string>
#include <vector>

struct ImFont;
struct ImGuiIO;

namespace halo3::menu {

struct Valor {
  std::string clave;  // what is stored
  std::string texto;  // what is shown
};

struct Opcion {
  int seccion = 0;
  std::string nombre, ayuda;
  std::vector<Valor> valores;  // none: an action, or only something to read
  std::function<std::string()> leer;  // of an action: what to show beside it, if anything
  std::function<void(const std::string&)> poner;
  std::function<void()> accion;  // none, and no values: only something to read
  bool ciclo = true;        // after the last value comes the first; false for amounts
  bool reinicio = false;    // takes effect at the next start
  bool confirmar = false;   // an action that asks twice
};

struct Textos {
  std::string titulo, elegir, cerrar, pestana, confirmar, reinicio;
};

class Vista {
 public:
  Vista(std::vector<std::string> secciones, std::vector<Opcion> opciones, Textos textos)
      : secciones_(std::move(secciones)), opciones_(std::move(opciones)), textos_(std::move(textos)) {}

  // One frame. `estado`: the line at the top right. `con_iconos`: the font has Nintendo's button glyphs. Returns false
  // when the player closes the menu.
  bool Dibujar(const ImGuiIO& io, ImFont* fuente, bool con_iconos, const std::string& estado);

  int seccion() const { return seccion_; }
  int fila() const { return fila_; }

 private:
  void Mover(const Opcion& o, int sentido);
  void Activar(const Opcion& o);

  std::vector<std::string> secciones_;
  std::vector<Opcion> opciones_;
  Textos textos_;
  int seccion_ = 0, fila_ = 0;
  const Opcion* por_confirmar_ = nullptr;
  bool aviso_reinicio_ = false, abierto_ = false;
};

}  // namespace halo3::menu
