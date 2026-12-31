// halo3 - when the console's clocks change (halo3_relojes.cpp), as rules with no system calls: tools/pruebas checks them.

#pragma once

#include <cstdint>

namespace halo3::relojes {

// Whether the game is loading: it reads the card fast while it draws next to nothing. A level, the menu's scene and the
// cutscenes made with the engine draw over a thousand times a frame; a movie reads far less than a load.
class ReglaCarga {
 public:
  static constexpr double kEntraBytesSegundo = 4.0e6;
  static constexpr double kSigueBytesSegundo = 1.0e6;
  static constexpr double kDibujosDeEscena = 100.0;  // a frame with this many is a scene, not a loading screen
  static constexpr double kEsperaSegundos = 1.5;     // unpacking between two reads
  static constexpr double kArranqueSegundos = 10.0;  // the start counts as loading

  // What happened in the last `segundos`. Returns whether it is loading now.
  bool Paso(uint64_t bytes, uint64_t dibujos, uint64_t fotogramas, double segundos) {
    if (segundos <= 0.0) {
      return cargando_;
    }
    arranque_ += segundos;
    const double velocidad = double(bytes) / segundos;
    if (fotogramas && double(dibujos) / double(fotogramas) >= kDibujosDeEscena) {
      cargando_ = false;
      arranque_ = kArranqueSegundos;
    } else if (velocidad >= kEntraBytesSegundo) {
      cargando_ = true;
      tranquilo_ = 0.0;
    } else if (cargando_ && arranque_ >= kArranqueSegundos) {
      tranquilo_ = velocidad >= kSigueBytesSegundo ? 0.0 : tranquilo_ + segundos;
      cargando_ = tranquilo_ < kEsperaSegundos;
    }
    return cargando_;
  }

 private:
  bool cargando_ = true;
  double tranquilo_ = 0.0, arranque_ = 0.0;
};

// The CPU speed the player chose. Put back by the system (after sleep, say) it is set again; put back three times in a
// row, something else owns the clock (a clock tool's profile) and it is left alone.
class ReglaCpu {
 public:
  explicit ReglaCpu(uint32_t hz) : objetivo_(hz) {}

  // The speed to set, or 0 for nothing. ahora: the speed read just now (0 = unknown).
  uint32_t Paso(uint32_t ahora) {
    if (!objetivo_ || !ahora || cedido_) {
      return 0;
    }
    if (ahora >= objetivo_) {
      seguidas_ = 0;
      return 0;
    }
    if (puesto_ && ++seguidas_ >= 3) {
      cedido_ = true;
      return 0;
    }
    if (!puesto_) {
      antes_ = ahora;
    }
    puesto_ = true;
    return objetivo_;
  }
  // The loading boost ended and the system put its own speed: that does not count as someone else's.
  void TrasCarga() { seguidas_ = 0; puesto_ = false; }
  // On closing: the speed it had, or 0 if there is nothing to put back.
  uint32_t Original(uint32_t ahora) const { return puesto_ && !cedido_ && ahora == objetivo_ ? antes_ : 0; }

 private:
  uint32_t objetivo_, antes_ = 0;
  int seguidas_ = 0;
  bool puesto_ = false, cedido_ = false;
};

}  // namespace halo3::relojes
