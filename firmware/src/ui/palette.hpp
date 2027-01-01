// MAGPIE's screen palette (docs/06-screen.md): one ink on a pale screen, like an LCD.
//
// There's only one ink, so nothing on the screen can depend on color or on a shade of gray. What
// used to be a gray is a pattern of dots in the same ink. The first byte of a color says which one,
// and Canvas::fill does the rest.
#pragma once
#include <atomic>
#include <cstdint>

namespace magpie::palette {
inline constexpr uint32_t kBg = 0xBFCAB4;
inline constexpr uint32_t kInk = 0x161F19;    // everything you need to read or find: 9.9:1 on kBg

// SCREEN: DARK, in TEXT AND TOUCH. Everything is drawn in ink on the background either way, and DARK trades
// the two at the end (Canvas::flip), so a screen can't look right in one and wrong in the other.
inline std::atomic<bool> dark{true};

inline constexpr uint32_t kTone = 0xFF000000;
inline constexpr uint32_t kDim = 0x01000000 | kInk;    // a shape that isn't the one I'm on: four dots in five, or half of them on a dark screen. Text in it is solid ink
inline constexpr uint32_t kFaint = 0x02000000 | kInk;  // an area behind something else: one dot in eight. Never the only sign of anything
inline constexpr uint32_t kRule = 0x03000000 | kInk;   // a thin line or the edge of an empty box: two dots, then a gap

// Recording is a filled circle and the word REC, in the same ink. Only the pads use red, and only for that.
inline constexpr uint32_t kRecPad = 0xFF0000;

// Is this dot of a pattern drawn? The patterns are fixed to the screen, so a shape that moves doesn't shimmer.
// Light dots on dark look bigger than they are, so DARK has half of kDim's in place of four in five. Otherwise
// the three faders I'm not on look as bright as the one I am.
inline bool tone_on(uint32_t rgb, int x, int y) {
  switch (rgb & kTone) {
    case kDim & kTone: return dark ? (x + y) % 2 == 0 : (x + 2 * y) % 5 != 0;
    case kFaint & kTone: return (x % 4 == 0 && y % 4 == 0) || (x % 4 == 2 && y % 4 == 2);
    case kRule & kTone: return (x + y) % 3 != 2;
    default: return true;
  }
}

// Pad colours: Okabe-Ito, one per track (1 to 4). Track 4 is reddish purple, not vermillion, so red stays for recording.
inline constexpr uint32_t kTrack[4] = {0x56B4E9, 0xF0E442, 0x009E73, 0xCC79A7};
}  // namespace magpie::palette
