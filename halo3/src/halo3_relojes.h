// halo3 - the console's clocks while the game runs (see halo3_relojes.cpp).

#pragma once

namespace halo3::relojes {

void Arrancar();
void Parar();  // puts back what it changed

// For the menu: the clocks as they are, in MHz (0 = unknown). Read only while someone is looking.
struct Velocidades {
  int cpu = 0, gpu = 0;
};
void Mirar(bool si);
Velocidades Ahora();

}  // namespace halo3::relojes
