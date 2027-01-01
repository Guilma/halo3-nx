// halo3 - the in-game menu: the settings a player changes, on the controller (L + R + Plus) or by touch. What can change
// while playing changes at once; the rest at the next start. Kept in halo3-menu.toml (halo3_ajustes.h).

#pragma once

#include <filesystem>
#include <functional>
#include <memory>

namespace rex::ui {
class IDialog;
class IUISystem;
}  // namespace rex::ui

namespace halo3::menu {

// What only the application can do.
struct Acciones {
  std::function<void(bool)> contador;
  std::function<void()> logros, todos_los_ajustes, salir;
  std::function<void(std::function<void()>)> despues;  // runs it once this frame is drawn
};

void CargarAjustes(const std::filesystem::path& ruta);  // App::OnConfigure: the file, above halo3.toml
void Preparar(rex::ui::IUISystem& ui);                  // App::OnInit: the fonts and the hotkey
// The same settings on a plain text screen before the game starts, if L is held then: no part of the engine is needed.
void Previo();                                          // App::OnConfigure, after CargarAjustes
// At each frame of the game: L + R + Plus read here too, in case the engine's own shortcut does not arrive, and what
// became of the menu in the log.
void Vigilar();
void Retirar();                                         // App::OnShutdown: Vigilar does nothing from here on
std::unique_ptr<rex::ui::IDialog> Crear(Acciones acciones);
void ShowMatchmaking();                                 // what MATCHMAKING is doing, at the top of the screen. Any thread
std::unique_ptr<rex::ui::IDialog> CreateMatchmakingLine();

}  // namespace halo3::menu
