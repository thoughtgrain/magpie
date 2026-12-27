// What goes out over MIDI: notes on each track's channel, as they're played or sequenced.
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

/* ---------------------------------------------------------------- MIDI out */

// A track's note as MIDI: STRIKE voices 36-43 (accented 44-51), synths' degrees around 60,
// SAMPLER's notes as they are. The same map MIDI in uses, so a round trip lands where it left.
int Track::scale_now() const {
  if (scale >= 0) return scale;
  return source() && source()->tuning() >= 0 ? dsp::kChromatic : dsp::kMinorScale;
}

// JOIN on drums: GEN plays around the drums I placed on this step, not instead of the whole step.
bool Engine::beside(const Pattern& pat, int step, GenStep& g) {
  int n = 0;
  for (int j = 0; j < g.nnotes; ++j) {
    const auto k = static_cast<size_t>(j);
    const int d = g.notes[k] & 7;
    if (pat.rows[static_cast<size_t>(d)][static_cast<size_t>(step)].on) continue;
    if (d == 4 && pat.rows[5][static_cast<size_t>(step)].on) continue;  // my open hat stays open
    g.notes[static_cast<size_t>(n)] = g.notes[k]; g.level[static_cast<size_t>(n++)] = g.level[k];
  }
  g.nnotes = n;
  return n > 0;
}

void Engine::in_key(const Track& tr, GenStep& g) {
  const auto* s = tr.source();
  if (tr.scale <= 0 || !s || s->id() == "strike" || s->counts_pieces()) return;
  int n = 0;
  for (int j = 0; j < g.nnotes; ++j) {  // two that land on the same note are one
    const int note = dsp::scale_snap(tr.scale, s->tuning(), g.notes[static_cast<size_t>(j)]);
    if (std::find(g.notes.begin(), g.notes.begin() + n, note) == g.notes.begin() + n) g.notes[static_cast<size_t>(n++)] = note;
  }
  g.nnotes = n;
}

int Engine::midi_note(int t, int note) const {
  const auto* s = track(t).source();
  if (!s) return note;
  if (s->id() == "strike") return 36 + std::clamp(note, 0, 15);
  if (s->slices()) return std::clamp(36 + note, 0, 127);
  if (s->tuning() >= 0) return std::clamp(60 + note, 0, 127);
  return std::clamp(note, 0, 127);
}

void Engine::emit_raw(uint8_t a, uint8_t b, uint8_t c, uint8_t n) {
  const uint8_t bytes[3] = {a, b, c};
  emit_bytes(bytes, n);
}

void Engine::emit_bytes(const uint8_t* b, uint8_t n) {
  const uint32_t w = midi_w_.load(std::memory_order_relaxed);
  if (w - midi_r_.load(std::memory_order_acquire) >= midi_q_.size()) return;  // full: drop rather than wait
  auto& m = midi_q_[w % midi_q_.size()];
  std::copy(b, b + n, m.b);
  m.n = n;
  midi_w_.store(w + 1, std::memory_order_release);
}

void Engine::emit(int t, int note, float vel, bool on, bool by_hand) {
  notes_now_.fetch_add(on, std::memory_order_relaxed);
  if (t < 0 || t >= kTracks) return;
  if (!on) {  // off goes out whenever its on did, on the same channel, whatever the settings say by now
    auto& held = out_held_[static_cast<size_t>(t)][static_cast<size_t>(midi_note(t, note))];
    if (held) emit_raw(static_cast<uint8_t>(0x80 | (held - 1)), static_cast<uint8_t>(midi_note(t, note)), 0, 3);
    held = 0;
    return;
  }
  if (midi.notes_out == 0 || (midi.notes_out == 1 && !by_hand)) return;
  const auto ch = static_cast<uint8_t>(midi.channel[static_cast<size_t>(t)] & 15);
  const auto nn = static_cast<uint8_t>(midi_note(t, note));
  auto& held = out_held_[static_cast<size_t>(t)][nn];
  if (held && held != ch + 1) emit_raw(static_cast<uint8_t>(0x80 | (held - 1)), nn, 0, 3);  // the channel changed under it
  held = static_cast<uint8_t>(ch + 1);
  emit_raw(static_cast<uint8_t>(0x90 | ch), nn, static_cast<uint8_t>(std::clamp(static_cast<int>(vel * 127.0f + 0.5f), 1, 127)), 3);
}

void Engine::out_off(int t) {
  auto& row = out_held_[static_cast<size_t>(t)];
  for (size_t n = 0; n < row.size(); ++n)
    if (row[n]) { emit_raw(static_cast<uint8_t>(0x80 | (row[n] - 1)), static_cast<uint8_t>(n), 0, 3); row[n] = 0; }
}

bool Engine::pop_midi(MidiOut& m) {
  const uint32_t r = midi_r_.load(std::memory_order_relaxed);
  if (r == midi_w_.load(std::memory_order_acquire)) return false;
  m = midi_q_[r % midi_q_.size()];
  midi_r_.store(r + 1, std::memory_order_release);
  return true;
}

}  // namespace magpie::engine
