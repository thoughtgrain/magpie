// A pattern's steps and the settings locked to them.
#include <chrono>
#include <cmath>
#include <cstring>

#include "dsp/scales.hpp"
#include "dsp/slicers.hpp"
#include "dsp/sources.hpp"
#include "engine/engine.hpp"
#include "engine/inside.hpp"
#include "modules/module.hpp"

namespace magpie::engine {
using dsp::kBlock;
using dsp::kSr;

/* ---------------------------------------------------------------- patterns */

bool cond_passes(int cond, int64_t pass, bool fill) {
  static constexpr int kA[] = {0, 0, 0, 0, 0, 1, 2, 1, 2, 3, 1, 2, 3, 4};
  static constexpr int kB[] = {0, 0, 0, 0, 0, 2, 2, 3, 3, 3, 4, 4, 4, 4};
  switch (cond) {
    case 0: return true;
    case 1: return fill;
    case 2: return !fill;
    case 3: return pass == 0;
    case 4: return pass != 0;
    default:
      if (cond < 0 || cond >= kCondCount) return true;
      return pass % kB[cond] == kA[cond] - 1;
  }
}

float Step::pressure(float x) const {
  if (lean <= 0) return 0;
  x = std::clamp(x, 0.0f, 1.0f);
  float p = 0;
  switch (lean_shape) {
    case 1: p = x; break;
    case 2: p = 1 - x; break;
    case 3: p = std::sin(0.5f * dsp::kTwoPi * x); break;
    case 4: p = 0.5f - 0.5f * std::cos(dsp::kTwoPi * 4 * x); break;
    default: {
      const float at = x * (kLeanPoints - 1);
      const auto i = std::min(static_cast<size_t>(at), curve.size() - 2);
      p = dsp::lerp(static_cast<float>(curve[i]), static_cast<float>(curve[i + 1]), at - static_cast<float>(i)) / 255.0f;
    }
  }
  return p * static_cast<float>(lean) / 100.0f;
}

bool Pattern::has_locks(int s) const {
  for (const auto& l : locks[static_cast<size_t>(s)]) if (l.pos >= 0) return true;
  return false;
}

const Lock* Pattern::find_lock(int s, int pos, int param, int voice) const {
  for (const auto& l : locks[static_cast<size_t>(s)]) if (l.pos == pos && l.param == param && l.voice == voice) return &l;
  return nullptr;
}

bool Pattern::set_lock(int s, int pos, int param, int voice, float value) {
  auto& ls = locks[static_cast<size_t>(s)];
  for (auto& l : ls) if (l.pos == pos && l.param == param && l.voice == voice) { l.value = value; return true; }
  for (auto& l : ls) if (l.pos < 0) { l = Lock{pos, param, voice, value}; return true; }
  return false;
}

void Pattern::clear_lock(int s, int pos, int param, int voice) {
  for (auto& l : locks[static_cast<size_t>(s)]) if (l.pos == pos && l.param == param && l.voice == voice) l = Lock{};
}

void Pattern::clear_step(int s) {
  for (auto& r : rows) r[static_cast<size_t>(s)] = Step{};
  locks[static_cast<size_t>(s)].fill(Lock{});
}

void Pattern::removed_pos(int pos) {  // GEN's locks (kGenPos) aren't in the lane and never move
  for (auto& ls : locks) for (auto& l : ls) { if (l.pos == kGenPos) continue; if (l.pos == pos) l = Lock{}; else if (l.pos > pos) --l.pos; }
}

void Pattern::inserted_pos(int pos) {
  for (auto& ls : locks) for (auto& l : ls) if (l.pos >= pos && l.pos != kGenPos) ++l.pos;
}

void Pattern::swapped_pos(int a, int b) {
  for (auto& ls : locks) for (auto& l : ls) { if (l.pos == a) l.pos = b; else if (l.pos == b) l.pos = a; }
}

void Pattern::replaced_pos(int pos) {
  for (auto& ls : locks) for (auto& l : ls) if (l.pos == pos) l = Lock{};
}

}  // namespace magpie::engine
