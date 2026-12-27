// Shared by the engine's own files, and nobody else.
#pragma once
#include <string_view>

#include "engine/engine.hpp"

namespace magpie::engine {
constexpr size_t kCapNotes = 512, kCapPress = 8192;  // what's kept of playing that wasn't recorded
inline bool is_effect(const params::DeviceSpec& s) { return s.kind != params::DeviceKind::Source; }
inline size_t drum_of(int note) { return static_cast<size_t>(((note % 8) + 8) % 8); }
}  // namespace magpie::engine
