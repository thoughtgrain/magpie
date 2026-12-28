// What a web page that draws the panel needs: which lights are on, and the page's presses as panel events.
// The browser version uses it, and so does the dev harness (dev/).
#pragma once
#include <cstdint>
#include <optional>
#include <span>

#include "hal/surface.hpp"

namespace magpie::surface {

// What the app writes to the panel, worked back into which lights are on.
struct Lights {
  uint8_t button[kButtonCount] = {};  // 0 off, 1 dim, 2 full
  uint8_t bank[8] = {};
  uint8_t pad[16][3] = {};

  void saw(std::span<const uint8_t> b) {
    if (b.size() >= 12 && b[0] == 0xF0 && b[4] == 0x65) {  // pad colour SysEx: index, R, G, B (7-bit)
      const int p = b[7];
      if (p < 16) for (int c = 0; c < 3; ++c) pad[p][c] = static_cast<uint8_t>(b[8 + static_cast<size_t>(c)] * 2);
      return;
    }
    if (b.size() < 3 || (b[0] & 0xF0) != 0xB0) return;
    if (b[1] >= 57 && b[1] <= 64) { bank[b[1] - 57] = b[2]; return; }
    if (auto btn = button_for_note(b[1])) button[static_cast<size_t>(*btn)] = static_cast<uint8_t>(info(*btn).led == Led::Bicolour ? b[2] / 4 : b[2]);
  }
};

// type: 0 pad down, 1 pad up, 2 pad pressure, 3 button down, 4 button up,
//       5 knob/fader (a: 0-2 K1-K3, 3 main volume, 4 fader; value 0-127), 6 encoder (value = steps)
inline std::optional<Event> from_page(int type, int a, int value) {
  Event ev;
  using T = Event::Type;
  const bool pad = a >= 1 && a <= 16, button = a >= 0 && a < kButtonCount;
  switch (type) {
    case 0: if (!pad) return {}; ev.type = T::PadDown; ev.pad = a; ev.value = value; break;
    case 1: if (!pad) return {}; ev.type = T::PadUp; ev.pad = a; break;
    case 2: if (!pad) return {}; ev.type = T::PadPressure; ev.pad = a; ev.value = value; break;
    case 3: if (!button) return {}; ev.type = T::ButtonDown; ev.button = static_cast<Button>(a); break;
    case 4: if (!button) return {}; ev.type = T::ButtonUp; ev.button = static_cast<Button>(a); break;
    case 5: if (a < 0 || a > 4) return {}; ev.type = T::Absolute; ev.control = static_cast<Control>(a); ev.value = value; break;
    case 6: ev.type = T::Encoder; ev.control = Control::Encoder; ev.delta = value; break;
    default: return {};
  }
  return ev;
}

}  // namespace magpie::surface
