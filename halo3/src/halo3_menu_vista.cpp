#include "halo3_menu_vista.h"

#include <algorithm>

#include <imgui.h>

namespace halo3::menu {
namespace {

constexpr ImU32 kFondo = IM_COL32(14, 20, 24, 238), kBorde = IM_COL32(70, 96, 104, 255);
constexpr ImU32 kTexto = IM_COL32(232, 238, 238, 255), kSuave = IM_COL32(150, 168, 172, 255);
constexpr ImU32 kAcento = IM_COL32(120, 200, 190, 255), kElegida = IM_COL32(44, 84, 88, 255);
constexpr ImU32 kAviso = IM_COL32(240, 190, 100, 255);

bool Tecla(ImGuiKey a, ImGuiKey b, ImGuiKey c, bool repetir) {
  return ImGui::IsKeyPressed(a, repetir) || ImGui::IsKeyPressed(b, repetir) || ImGui::IsKeyPressed(c, repetir);
}

}  // namespace

void Vista::Mover(const Opcion& o, int sentido) {
  const int n = int(o.valores.size());
  if (!n) {
    return;
  }
  const std::string ahora = o.leer();
  int i = -1;
  for (int k = 0; k < n; ++k) {
    if (o.valores[size_t(k)].clave == ahora) {
      i = k;
    }
  }
  int j = i < 0 ? 0 : i + sentido;  // a value that is not in the list (written by hand): the first one
  if (j < 0 || j >= n) {
    if (!o.ciclo) {
      return;
    }
    j = (j + n) % n;
  }
  if (j != i) {
    o.poner(o.valores[size_t(j)].clave);
    aviso_reinicio_ = aviso_reinicio_ || o.reinicio;
  }
}

void Vista::Activar(const Opcion& o) {
  if (!o.valores.empty()) {
    Mover(o, 1);
  } else if (!o.accion) {
    return;
  } else if (o.confirmar && por_confirmar_ != &o) {
    por_confirmar_ = &o;
  } else {
    por_confirmar_ = nullptr;
    o.accion();
  }
}

bool Vista::Dibujar(const ImGuiIO& io, ImFont* fuente, bool con_iconos, const std::string& estado) {
  const float e = std::max(0.5f, std::min(io.DisplaySize.x / 1280.0f, io.DisplaySize.y / 720.0f));
  std::vector<const Opcion*> filas;
  for (const Opcion& o : opciones_) {
    if (o.seccion == seccion_) {
      filas.push_back(&o);
    }
  }

  // ---- the controller. The key that opened the menu is still down in its first frame.
  bool sigue = true;
  if (abierto_) {
    const ImGuiKey aceptar = io.ConfigNavSwapGamepadButtons ? ImGuiKey_GamepadFaceRight : ImGuiKey_GamepadFaceDown;
    const ImGuiKey volver = io.ConfigNavSwapGamepadButtons ? ImGuiKey_GamepadFaceDown : ImGuiKey_GamepadFaceRight;
    const int antes_fila = fila_, antes_seccion = seccion_, n = int(filas.size()), m = int(secciones_.size());
    if (Tecla(ImGuiKey_GamepadDpadDown, ImGuiKey_GamepadLStickDown, ImGuiKey_DownArrow, true)) {
      fila_ = (fila_ + 1) % n;
    }
    if (Tecla(ImGuiKey_GamepadDpadUp, ImGuiKey_GamepadLStickUp, ImGuiKey_UpArrow, true)) {
      fila_ = (fila_ + n - 1) % n;
    }
    if (Tecla(ImGuiKey_GamepadR2, ImGuiKey_PageDown, ImGuiKey_PageDown, false)) {
      seccion_ = (seccion_ + 1) % m;
    }
    if (Tecla(ImGuiKey_GamepadL2, ImGuiKey_PageUp, ImGuiKey_PageUp, false)) {
      seccion_ = (seccion_ + m - 1) % m;
    }
    if (seccion_ != antes_seccion) {
      fila_ = 0;
      por_confirmar_ = nullptr;
      filas.clear();
      for (const Opcion& o : opciones_) {
        if (o.seccion == seccion_) {
          filas.push_back(&o);
        }
      }
    } else if (fila_ != antes_fila) {
      por_confirmar_ = nullptr;
    } else if (Tecla(ImGuiKey_GamepadDpadLeft, ImGuiKey_GamepadLStickLeft, ImGuiKey_LeftArrow, true)) {
      Mover(*filas[size_t(fila_)], -1);
    } else if (Tecla(ImGuiKey_GamepadDpadRight, ImGuiKey_GamepadLStickRight, ImGuiKey_RightArrow, true)) {
      Mover(*filas[size_t(fila_)], 1);
    } else if (Tecla(aceptar, ImGuiKey_Enter, ImGuiKey_Space, false)) {
      Activar(*filas[size_t(fila_)]);
    } else if (Tecla(volver, ImGuiKey_Escape, ImGuiKey_Escape, false)) {
      sigue = por_confirmar_ != nullptr;  // the first one only takes the question back
      por_confirmar_ = nullptr;
    }
  }
  abierto_ = true;

  // ---- the window
  const ImVec2 talla(1040 * e, 640 * e);
  const ImVec2 origen((io.DisplaySize.x - talla.x) * 0.5f, (io.DisplaySize.y - talla.y) * 0.5f);
  ImGui::SetNextWindowPos(origen);
  ImGui::SetNextWindowSize(talla);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0);
  ImGui::Begin("##halo3_menu", nullptr,
               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                   ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoNav);
  ImGui::PushFont(fuente, fuente ? 26 * e : 0.0f);
  ImDrawList* d = ImGui::GetWindowDrawList();
  ImFont* f = ImGui::GetFont();
  const float grande = 34 * e, medio = 26 * e, chico = 21 * e, margen = 34 * e;
  const auto ancho = [&](const std::string& t, float s) { return f->CalcTextSizeA(s, 1e6f, 0, t.c_str()).x; };
  const auto texto = [&](float x, float y, float s, ImU32 c, const std::string& t, float corte = 0) {
    d->AddText(f, s, ImVec2(origen.x + x, origen.y + y), c, t.c_str(), nullptr, corte);
  };
  const auto tocado = [&](const char* id, float x, float y, float w, float h) {
    ImGui::SetCursorScreenPos(ImVec2(origen.x + x, origen.y + y));
    return ImGui::InvisibleButton(id, ImVec2(w, h));
  };
  d->AddRectFilled(origen, ImVec2(origen.x + talla.x, origen.y + talla.y), kFondo, 14 * e);
  d->AddRect(origen, ImVec2(origen.x + talla.x, origen.y + talla.y), kBorde, 14 * e, 0, 1.5f * e);
  texto(margen, 22 * e, grande, kTexto, textos_.titulo);
  texto(talla.x - margen - ancho(estado, chico), 32 * e, chico, kSuave, estado);

  // Sections
  float x = margen;
  int tocada = -1;
  for (int i = 0; i < int(secciones_.size()); ++i) {
    const std::string& t = secciones_[size_t(i)];
    const float w = ancho(t, medio);
    ImGui::PushID(i);
    if (tocado("s", x - 8 * e, 72 * e, w + 16 * e, 48 * e)) {
      tocada = i;
    }
    ImGui::PopID();
    texto(x, 80 * e, medio, i == seccion_ ? kAcento : kSuave, t);
    if (i == seccion_) {
      d->AddRectFilled(ImVec2(origen.x + x, origen.y + 114 * e), ImVec2(origen.x + x + w, origen.y + 117 * e), kAcento);
    }
    x += w + 40 * e;
  }

  // Rows
  const float alto = 48 * e, primero = 134 * e, valor_x = 640 * e;
  for (int i = 0; i < int(filas.size()); ++i) {
    const Opcion& o = *filas[size_t(i)];
    const float y = primero + alto * float(i), ty = y + (alto - medio) * 0.5f;
    const bool elegida = i == fila_;
    if (elegida) {
      d->AddRectFilled(ImVec2(origen.x + margen - 14 * e, origen.y + y),
                       ImVec2(origen.x + talla.x - margen + 14 * e, origen.y + y + alto - 4 * e), kElegida, 8 * e);
    }
    texto(margen, ty - 2 * e, medio, kTexto, o.nombre);
    // A finger: on the arrows, one value less or more; on the rest of the row, as the A button.
    ImGui::PushID(100 + i);
    const float fin = talla.x - margen;
    if (o.valores.empty()) {
      if (tocado("fila", 0, y, talla.x, alto)) {
        fila_ = i;
        Activar(o);
      }
      if (por_confirmar_ == &o) {
        texto(fin - ancho(textos_.confirmar, chico), ty, chico, kAviso, textos_.confirmar);
      } else if (o.leer) {
        const std::string t = o.leer();
        const float s = medio * std::min(1.0f, (fin - valor_x) / std::max(1.0f, ancho(t, medio)));  // a long address: smaller
        texto((valor_x + fin - ancho(t, s)) * 0.5f, ty - 2 * e + (medio - s) * 0.5f, s, elegida ? kTexto : kAcento, t);
      }
    } else {
      if (tocado("fila", 0, y, valor_x, alto)) {
        fila_ = i;
        Activar(o);
      }
      if (tocado("menos", valor_x, y, (talla.x - valor_x) * 0.5f, alto)) {
        fila_ = i;
        Mover(o, -1);
      }
      if (tocado("mas", (talla.x + valor_x) * 0.5f, y, (talla.x - valor_x) * 0.5f, alto)) {
        fila_ = i;
        Mover(o, 1);
      }
      const std::string ahora = o.leer();
      std::string t = ahora;
      for (const Valor& v : o.valores) {
        if (v.clave == ahora) {
          t = v.texto;
        }
      }
      const float centro = (valor_x + fin) * 0.5f;
      texto(centro - ancho(t, medio) * 0.5f, ty - 2 * e, medio, elegida ? kTexto : kAcento, t);
      if (elegida) {
        const bool primera = !o.ciclo && ahora == o.valores.front().clave, ultima = !o.ciclo && ahora == o.valores.back().clave;
        texto(valor_x, ty - 2 * e, medio, primera ? kElegida : kTexto, "<");
        texto(fin - ancho(">", medio), ty - 2 * e, medio, ultima ? kElegida : kTexto, ">");
      }
    }
    ImGui::PopID();
  }
  if (tocada >= 0 && tocada != seccion_) {
    seccion_ = tocada;
    fila_ = 0;
    por_confirmar_ = nullptr;
  }

  // What the chosen row does, and the buttons
  const float linea = talla.y - 132 * e;
  d->AddLine(ImVec2(origen.x + margen, origen.y + linea), ImVec2(origen.x + talla.x - margen, origen.y + linea), kBorde, e);
  if (fila_ < int(filas.size())) {
    const Opcion& o = *filas[size_t(std::min(fila_, int(filas.size()) - 1))];
    texto(margen, linea + 12 * e, chico, kTexto, o.ayuda + (o.reinicio ? " " + textos_.reinicio : ""),
          talla.x - 2 * margen);
  }
  const auto boton = [&](const char* icono, const char* letra, const std::string& t) {
    return (con_iconos ? std::string(icono) : "[" + std::string(letra) + "]") + " " + t;
  };
  const bool por_letra = true;  // the SDK sends A as Space and B as Escape, whatever the game's own layout
  const std::string pie = boton(por_letra ? "\xEE\x83\xA0" : "\xEE\x83\xA1", por_letra ? "A" : "B", textos_.elegir) + "     " +
                          boton(por_letra ? "\xEE\x83\xA1" : "\xEE\x83\xA0", por_letra ? "B" : "A", textos_.cerrar) + "     " +
                          boton("\xEE\x83\xA6\xEE\x83\xA7", "ZL/ZR", textos_.pestana);
  texto(margen, talla.y - 42 * e, chico, kSuave, pie);
  if (tocado("cerrar", margen + ancho(pie.substr(0, pie.find("     ")), chico), talla.y - 56 * e, 200 * e, 50 * e)) {
    sigue = false;
  }
  if (aviso_reinicio_) {
    texto(talla.x - margen - ancho(textos_.reinicio, chico), talla.y - 42 * e, chico, kAviso, textos_.reinicio);
  }
  ImGui::PopFont();
  ImGui::End();
  ImGui::PopStyleVar(2);
  return sigue;
}

}  // namespace halo3::menu
