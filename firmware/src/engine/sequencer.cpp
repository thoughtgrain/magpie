// Notes and pressure, transport and tempo, and the steps: which are due in this period, and playing them.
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

/* ---------------------------------------------------------------- notes and transport */

void Engine::note_on(int t, int note, float vel, bool from_midi) {
  by_hand_ = !from_midi;
  play_on(track(t), note, vel);
  by_hand_ = false;
  for (auto& m : track(t).mods) if (m.type == Modulator::Adsr) m.gate = true;
}

void Engine::note_off(int t, int note, bool from_midi) {
  by_hand_ = !from_midi;
  play_off(track(t), note);
  capture_off(t, note);
  by_hand_ = false;
  for (auto& m : track(t).mods) if (m.type == Modulator::Adsr) m.gate = false;
}

void Engine::play_on(Track& tr, int note, float vel) {
  auto* s = tr.source();
  if (!s) return;
  if (playing_ && preroll_ <= 0) tr.heard.note(beat_ - top_);
  if (tr.arp.on && sequenced(s)) {
    if (!playing_ && !tr.arp.busy()) tr.arp.start_at(free_ + 0.02);  // now, give or take the moment it takes to put a chord down
    tr.arp.hold(note, vel);
    return;
  }
  src_on(tr, note, vel);
  if (std::find(tr.direct.begin(), tr.direct.end(), note) == tr.direct.end())
    if (auto free = std::find(tr.direct.begin(), tr.direct.end(), kNoNote); free != tr.direct.end()) *free = note;
  emit(static_cast<int>(&tr - tracks_.data()), note, vel, true, by_hand_);
}

void Engine::play_off(Track& tr, int note) {
  auto* s = tr.source();
  if (!s) return;
  if (playing_ && preroll_ <= 0 && tr.heard.note_first >= 0) tr.heard.note(beat_ - top_);
  for (auto& j : tr.joining) if (j.loose && j.note == note) j.on = j.loose = false;
  // It ends where it began. A scene can switch the arp on or off while a pad is down, and a release that only
  // reached the arp left the note itself sounding for ever.
  const auto began = std::find(tr.direct.begin(), tr.direct.end(), note);
  const bool direct = began != tr.direct.end();
  if (direct) *began = kNoNote;
  if (tr.arp.busy() || tr.arp.on) tr.arp.release(note);
  if (tr.arp.on && sequenced(s) && !direct) return;
  src_off(tr, note);
  emit(static_cast<int>(&tr - tracks_.data()), note, 0, false, by_hand_);
}

void Engine::run_pending(double from, double to) {
  for (auto& tr : tracks_) {
    auto* src = tr.source();
    if (!src) continue;
    for (size_t i = 0; i < tr.pending_off.size();) {
      if (tr.pending_off[i].at < to) {
        if (tr.pending_off[i].raw) { src_off(tr, tr.pending_off[i].note); emit(static_cast<int>(&tr - tracks_.data()), tr.pending_off[i].note, 0, false, false); } else play_off(tr, tr.pending_off[i].note);
        tr.pending_off[i] = tr.pending_off.back(); tr.pending_off.pop_back();
      } else ++i;
    }
    for (size_t i = 0; i < tr.pending_on.size();) {
      if (tr.pending_on[i].at < to) {
        if (tr.pending_on[i].raw) { src_on(tr, tr.pending_on[i].note, tr.pending_on[i].vel); emit(static_cast<int>(&tr - tracks_.data()), tr.pending_on[i].note, tr.pending_on[i].vel, true, false); } else play_on(tr, tr.pending_on[i].note, tr.pending_on[i].vel);
        tr.pending_on[i] = tr.pending_on.back(); tr.pending_on.pop_back();
      } else ++i;
    }
  }
  (void)from;
}

void Engine::run_arps(double from, double to) {
  for (auto& tr : tracks_) {
    auto* src = tr.source();
    if (!tr.arp.on || !sequenced(src) || !tr.arp.busy()) continue;
    const bool drums = src->id() == "strike";
    const int period = drums ? 0 : src->tuning() >= 0 ? dsp::degrees_per_period(src->tuning()) : 12;
    arp_events_.clear();
    tr.arp.run(from, to, period, drums, arp_events_);
    for (const auto& ev : arp_events_) {
      if (ev.at < to) { src_on(tr, ev.note, ev.vel); emit(static_cast<int>(&tr - tracks_.data()), ev.note, ev.vel, true, false); }
      else if (tr.pending_on.size() < tr.pending_on.capacity()) tr.pending_on.push_back({ev.note, ev.at, ev.vel, true});
      if (tr.pending_off.size() < tr.pending_off.capacity()) tr.pending_off.push_back({ev.note, drums ? ev.at + 0.02 : ev.off, 0, true});  // drums: taps, not holds
      for (auto& m : tr.mods) if (m.type == Modulator::Adsr) m.gate = true;
    }
  }
}

void Engine::pressure(int t, int note, float p) {
  if (track(t).finger[drum_of(note)]) track(t).finger_press[drum_of(note)] = p;
  lean_on(track(t), note, p);
  if (cap_.t == t && playing_ && cap_.press.size() < kCapPress)
    for (size_t i = cap_.notes.size(); i-- > 0;) if (cap_.notes[i].note == note && cap_.notes[i].off < 0) { cap_.press.push_back({i, beat_, p}); break; }
  for (auto& r : rec_open_) if (r.t == t && r.note == note) { hold_press(r); r.p = static_cast<uint8_t>(std::lround(std::clamp(p, 0.0f, 1.0f) * 255)); }
}

void Engine::finger_up(int t, int note) {
  auto& tr = track(t);
  for (auto& j : tr.joining) {
    if (!j.on || j.note != note) continue;
    if (j.in && tr.second()) tr.second()->note_off(j.as);
    j.on = j.loose = false;
  }
}

// The finger's pressure, up to now: readings only arrive when it changes.
void Engine::hold_press(RecNote& r) {
  const double sd = track(r.t).pattern.step_beats();
  const int to = std::clamp(static_cast<int>((beat_ - r.start) / sd * kLeanRes), 0, static_cast<int>(r.press.size()));
  while (r.n < to) r.press[static_cast<size_t>(r.n++)] = r.p;
}

void Engine::lean_on(Track& tr, int note, float p) {
  if (auto* s = tr.source()) s->pressure(note, p);
  p = std::clamp(p, 0.0f, 1.0f);
  bool known = false;
  const bool arped = tr.arp.on;  // the arp's notes come and go under a finger that stays: keep the finger by itself
  for (auto& j : tr.joining) {
    if (!j.on || j.note != note) continue;
    j.press = p;
    known |= j.loose || !arped;
    if (j.loose && p <= 0) j.on = j.loose = false;
  }
  if (known) return;
  // A finger on something that isn't sounding under its own number: a slice, or a key the arp
  // is playing. It leans on the track all the same.
  if (p > 0) for (auto& j : tr.joining) if (!j.on) { j = Track::Joining{true, false, true, note, 0, 0, p, 0}; return; }
}

// How hard a track is being leaned on: the hardest pressed note, or the longest held, and
// smoothed so a pad's steps can't be heard. It comes back a little slower than it goes.
void Engine::run_lean(Track& tr, int n) {
  const auto& m = tr.mods[kLeanMod];
  const float dt = static_cast<float>(n) / kSr;
  static constexpr float kTimes[] = {0.1f, 0.15f, 0.25f, 0.35f, 0.5f, 0.75f, 1, 1.5f, 2, 3, 4, 6, 8};
  const float time = kTimes[std::clamp(m.rate, 0, 12)];
  float want = 0;
  for (auto& j : tr.joining) {
    if (!j.on) continue;
    j.age += dt;
    float p = m.shape == kLeanHold ? 0.0f : j.press;
    p = m.curve == 0 ? std::sqrt(p) : m.curve == 2 ? p * p : p;
    if (m.shape != kLeanPress && !j.loose) p = std::max(p, dsp::smoothstep((j.age - 0.12f) / time));  // a tap isn't a hold
    want = std::max(want, p);
  }
  const float ms = (want > tr.lean_now ? 25.0f : 110.0f) * (1.0f + m.glide * 14.0f);
  tr.lean_now += (want - tr.lean_now) * (1.0f - std::exp(-dt * 1000.0f / ms));
  if (tr.lean_now < 1e-4f && want == 0) tr.lean_now = 0;
}

void Engine::lean(Track& tr, const Step& s, int note, double at, double len) {
  if (s.lean <= 0 || len <= 0) return;
  Leaning* free = &tr.leaning[0];
  for (auto& q : tr.leaning) { if (q.on && q.note == note) { free = &q; break; } if (!q.on) free = &q; }
  *free = Leaning{true, note, at, len, s};
}

void Engine::run_leans(double at) {
  for (auto& tr : tracks_)
    for (auto& q : tr.leaning) {
      if (!q.on) continue;
      const double x = (at - q.at) / q.len;
      if (x >= 1) { q.on = false; continue; }
      if (x >= 0 && !tr.finger[drum_of(q.note)]) lean_on(tr, q.note, q.s.pressure(static_cast<float>(x)));
    }
}
void Engine::pitch_bend(int t, float x) { if (auto* s = track(t).source()) s->bend = std::clamp(x, -1.0f, 1.0f); }

void Engine::settle() {
  for (int t = 0; t < kTracks; ++t) {
    auto& tr = track(t);
    if (tr.source()) for (const auto& p : tr.pending_off) { src_off(tr, p.note); emit(t, p.note, 0, false, false); }
    tr.pending_off.clear(); tr.pending_on.clear();
    for (auto& q : tr.leaning) q.on = false;
  }
}

// CLOCK: a start or continue byte. MTC: a full frame with the position, then quarter
// frames from render().
void Engine::sync_start(uint8_t transport) {
  mtc_s_ = beat_ * 60.0 / static_cast<double>(bpm_);
  if (midi.clock_out == kSyncClock) emit_raw(transport);
  if (midi.clock_out == kSyncMtc) {
    const auto f = static_cast<int64_t>(mtc_s_ * kMtcFps);
    const int64_t s = f / kMtcFps;
    const uint8_t full[10] = {0xF0, 0x7F, 0x7F, 0x01, 0x01, static_cast<uint8_t>(0x60 | (s / 3600 % 24)), static_cast<uint8_t>(s / 60 % 60),
                              static_cast<uint8_t>(s % 60), static_cast<uint8_t>(f % kMtcFps), 0xF7};  // 0x60: 30 fps
    emit_bytes(full, 10);
  }
}

void Engine::locate(double beat) {
  capture_forget();
  settle();
  for (int t = 0; t < kTracks; ++t) release_locks(t);
  beat_ = std::max(0.0, beat);
  preroll_ = 0;
  top_ = 0;
  for (auto& tr : tracks_) { tr.from = 0; tr.open = false; tr.skip.fill(-1); }
  if (song_on && !song.empty()) song_at(beat_);
  for (auto& tr : tracks_) tr.heard.forget();
  for (auto& tr : tracks_) tr.arp.resync();
  rec_k_.fill(-1);
  const int six = std::min(16383, static_cast<int>(beat_ * 4));  // song position counts sixteenths
  if (midi.clock_out == kSyncClock) emit_raw(0xF2, static_cast<uint8_t>(six & 127), static_cast<uint8_t>(six >> 7), 3);
  if (midi.clock_out == kSyncMtc) sync_start(0);
}

void Engine::resume() {
  if (playing_) return;
  playing_ = true;  // beat_ stays where STOP left it
  trim_ = 1;
  for (auto& tr : tracks_) tr.arp.resync();
  sync_start(0xFB);
}

void Engine::play(double count_in_beats) {
  if (playing_) return;
  playing_ = true; beat_ = 0; top_ = 0;
  capture_forget();
  for (int t = 0; t < kTracks; ++t) { end_take(t); track(t).from = 0; track(t).skip.fill(-1); }
  preroll_ = std::max(0.0, count_in_beats);
  trim_ = 1;
  settle();  // the clock jumps to the song's
  if (song_on && !song.empty()) song_start();
  if (main_armed) { main_armed = false; main_rec_ = true; }
  for (auto& tr : tracks_) tr.heard.forget();
  if (preroll_ <= 0) sync_start(0xFA);
  for (auto& tr : tracks_) tr.arp.resync();
  for (int t = 0; t < kTracks; ++t) release_locks(t);  // nothing left over from auditioning a lock
  for (auto& tr : tracks_) for (auto& m : tr.mods) m.seq_pos = 0;
  rec_k_.fill(-1);
}

void Engine::stop() {
  if (!playing_) {  // twice stops all audio, here and on what we play
    for (int t = 0; t < kTracks; ++t) { src_all_off(track(t)); out_off(t); }
  } else if (midi.clock_out == kSyncClock) emit_raw(0xFC);  // MTC has no stop: its quarter frames end
  for (auto& n : cap_.notes) if (n.off < 0) n.off = std::max(n.on, beat_);  // it can still be kept after STOP
  for (int t = 0; t < kTracks; ++t) end_take(t);
  playing_ = false;
  preroll_ = 0;
  trim_ = 1;
  settle();
  for (auto& tr : tracks_) {
    if (!tr.arp.latch) tr.arp.clear();  // the sequencer's notes leave the arp; a latched chord stays
    tr.arp.resync();
  }
  for (int t = 0; t < kTracks; ++t) release_locks(t);
  for (auto& r : rec_open_) r.t = -1;
}

void Engine::release_locks(int t) {
  auto& tr = track(t);
  if (tr.locked) for (auto& d : tr.lane) d->clear_locks();
  tr.locked = false;
  tr.lock_k = -1;
}

void Engine::tap_tempo(int64_t now_ms) {
  if (ntaps_ > 0 && now_ms - taps_[(ntaps_ - 1) % 4] > 2000) ntaps_ = 0;
  taps_[ntaps_ % 4] = now_ms;
  ++ntaps_;
  if (ntaps_ >= 2) {
    int k = std::min(ntaps_, 4);
    int64_t first = taps_[(ntaps_ - k) % 4], last = taps_[(ntaps_ - 1) % 4];
    if (last > first) set_bpm(60000.0f * static_cast<float>(k - 1) / static_cast<float>(last - first));
  }
}
int Engine::step_index() const { return playing_ ? static_cast<int>(std::floor(beat_ * 4.0)) : -1; }

int64_t Engine::track_k(int t) const {
  if (!playing_) return -1;
  return std::max<int64_t>(0, static_cast<int64_t>(std::floor((beat_ - track(t).from) / static_cast<double>(track(t).pattern.step_beats()))));
}

int Engine::track_step(int t) const {
  if (!playing_) return -1;
  return static_cast<int>(track_k(t) % std::clamp(track(t).pattern.length, 1, kSteps));
}

void Engine::apply_locks(Track& tr, int step) {
  if (tr.locked) for (auto& d : tr.lane) d->clear_locks();
  tr.locked = false;
  for (const auto& l : tr.pattern.locks[static_cast<size_t>(step)]) {
    if (l.pos < 0 || l.pos >= static_cast<int>(tr.lane.size())) continue;
    tr.lane[static_cast<size_t>(l.pos)]->set_lock(l.param, l.value, l.voice);
    tr.locked = true;
  }
}

// Steps fire inside [from, to) beats. Each track has its own length, speed
// and swing; a step plays when its row is on and it passes its probability
// and condition. Its locks are applied as it plays and stay until the track's
// next step that plays or carries locks. Ratchets and note-offs are queued
// as pending events in beats. Steps count from the track's `from`, where its scene or take began.
void Engine::run_sequencer(double song_from, double song_to) {
  for (int t = 0; t < kTracks; ++t) {
    auto& tr = tracks_[static_cast<size_t>(t)];
    const double org = tr.from, from = song_from - org, to = song_to - org;
    if (tr.open) grow_take(tr, static_cast<int64_t>(std::floor(to / static_cast<double>(tr.pattern.step_beats()))));
    auto* src = tr.source();
    if (!src) continue;
    if (!tr.mix.playing || tr.mix.mute || !sequenced(src)) continue;
    auto& pat = tr.pattern;
    const int len = std::clamp(pat.length, 1, kSteps);
    const double sd = pat.step_beats();
    auto* strike = dynamic_cast<dsp::Strike*>(src);
    const double swing = (strike ? static_cast<double>(strike->swing()) : static_cast<double>(pat.swing)) / 100.0;
    const int hats_ratchet = strike ? strike->ratchet() : 1;
    const bool fill_now = fill || (strike && strike->fill());
    const int rows = strike ? 8 : 1;
    const int gen_period = strike ? 8 : src->tuning() >= 0 ? dsp::degrees_per_period(src->tuning()) : 12;
    // one step either side, so micro-timing can pull a step into this period
    for (auto k = static_cast<int64_t>(std::floor(from / sd)) - 1; static_cast<double>(k) * sd < to + sd; ++k) {
      if (k < 0) continue;
      const int idx = static_cast<int>(k % len);
      const int64_t pass = k / len;
      double grid = static_cast<double>(k) * sd;
      if (k % 2 == 1) grid += (swing - 0.5) * 2.0 * sd;  // swing delays odd steps
      bool any_on = false, step_plays = false;  // step_plays: a step here passes its condition (for GEN's MODE)
      for (int row = 0; row < rows; ++row) {
        const auto& s = pat.rows[static_cast<size_t>(row)][static_cast<size_t>(idx)];
        any_on |= s.on;
        step_plays |= s.on && cond_passes(s.cond, pass, fill_now);
      }
      // GEN: its locks for this step only, then what it would play here
      const int mode = tr.gen.v[0];
      GenStep g;
      if (mode != kGenOff) {
        tr.gen.clear_locks();
        for (const auto& l : pat.locks[static_cast<size_t>(idx)]) if (l.pos == kGenPos) tr.gen.set_lock(l.param, l.value);
        g = tr.gen.at(k, gen_period, strike != nullptr);
        in_key(tr, g);
      }
      // MODE: whether the hand-placed steps may play here, and whether GEN's notes do
      const GenMix mix = gen_mix(mode, step_plays, g.hit);
      const bool steps_ok = mix.steps, gen_plays = strike && mode == kGenJoin ? beside(pat, idx, g) : mix.gen;
      if (gen_plays) {
        const double at = grid + static_cast<double>(g.delay) * sd;
        if (at >= from && at < to) {
          if (tr.lock_k != k) { apply_locks(tr, idx); tr.lock_k = k; }
          tr.gen.remember(k, g);
          const int base = strike || src->tuning() >= 0 ? 0 : 60;  // SAMPLER: around middle C
          double gap = sd * static_cast<double>(g.spacing), t_on = at;
          for (int r = 0; r <= g.repeats; ++r) {
            for (int j = 0; j < g.nnotes; ++j) {
              const float v = std::max(0.05f, g.vel * g.level[static_cast<size_t>(j)] * std::pow(0.85f, static_cast<float>(r)));
              const int note = base + g.notes[static_cast<size_t>(j)] + (strike ? 0 : r * g.offset);
              if (r == 0 && t_on < to) play_on(tr, note, v); else tr.pending_on.push_back({note, org + t_on, v});
              tr.pending_off.push_back({note, org + t_on + (strike && g.gate <= 1.0f ? 0.02 : 1.0) * std::max(0.02, static_cast<double>(g.gate) * sd * (g.repeats ? std::min(1.0, static_cast<double>(g.spacing)) : 1.0)), 0});
            }
            t_on += gap;
            gap *= static_cast<double>(g.pace);
          }
          for (auto& m : tr.mods) if (m.type == Modulator::Adsr) m.gate = true;
        }
      }
      // a trigless lock changes the sound on the grid without playing a note
      if (!any_on && pat.has_locks(idx) && grid >= from && grid < to && tr.lock_k != k) { apply_locks(tr, idx); tr.lock_k = k; }
      for (int row = 0; row < rows; ++row) {
        const auto& s = pat.rows[static_cast<size_t>(row)][static_cast<size_t>(idx)];
        bool fill_hat = strike && strike->fill() && row >= 4 && idx % 2 == 1;  // STRIKE FILL: extra hats
        if (!s.on && !fill_hat) continue;
        if (!steps_ok) continue;  // GEN's MODE keeps this step quiet
        if (s.on && tr.skip[static_cast<size_t>(row)] == k) continue;  // just recorded: the pad played it
        const double at = grid + static_cast<double>(s.micro) / 24.0 * sd;
        if (at < from || at >= to) continue;
        if (s.on && (!cond_passes(s.cond, pass, fill_now) || (s.prob < 100 && rng_.uni() * 100.0f >= static_cast<float>(s.prob)))) continue;
        if (tr.lock_k != k) { apply_locks(tr, idx); tr.lock_k = k; }
        const float vel = s.on ? std::min(1.0f, s.vel + (s.accent && !strike ? 0.2f : 0.0f)) : 0.4f;
        const int hits = std::max(s.on ? s.ratchet : 1, strike && row >= 4 ? hats_ratchet : 1);
        if (strike) {
          const int note = row + (s.accent ? 8 : 0);
          play_on(tr, note, vel);
          // A drum step is a tap, let go at once, unless its LENGTH runs past the step: then the pad is held.
          const double steps = s.on ? static_cast<double>(s.steps()) : 0;
          if (steps > 1) lean(tr, s, note, org + at, steps * sd);
          tr.pending_off.push_back({note, org + at + (steps > 1 ? steps * sd : tr.arp.on ? sd * 0.9 : 0.02), 0});
          for (int r = 1; r < hits; ++r) {
            const double hit = org + at + sd * r / hits;
            tr.pending_on.push_back({note, hit, vel * 0.85f});
            if (steps <= 1 && !tr.arp.on) tr.pending_off.push_back({note, hit + 0.02, 0});
          }
          continue;
        }
        const double gate = std::min(static_cast<double>(s.steps()) * sd, hits > 1 ? sd / hits * 0.9 : 1e9);
        int notes[kChord] = {s.note, s.chord[0], s.chord[1], s.chord[2]};
        for (int r = 0; r < hits; ++r) {
          const double on_at = org + at + sd * r / hits;
          for (int n : notes) {
            if (n == kNoNote) continue;
            if (r == 0) play_on(tr, n, vel); else tr.pending_on.push_back({n, on_at, vel * 0.85f});
            tr.pending_off.push_back({n, on_at + gate, 0});
            if (r == 0) lean(tr, s, n, on_at, gate);
          }
        }
        for (auto& m : tr.mods) if (m.type == Modulator::Adsr) m.gate = true;
      }
    }
  }
}

}  // namespace magpie::engine
