// Scenes: storing, going to one on the bar, TEMP and morphing. And the song, which is scenes in order.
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

/* ---------------------------------------------------------------- scenes */

void Engine::keep_scene() {
  const bool settings = !morphed_ && !temp_.stored && !temp_fading_;
  for (size_t t = 0; t < kTracks; ++t) {
    auto& tr = tracks_[t];
    auto& sc = scenes_[static_cast<size_t>(tr.home >= 0 ? tr.home : playing_scene_)];
    if (!sc.stored) continue;
    if (sc.steps[t]) *sc.steps[t] = tr.pattern;
    sc.gen[t] = tr.gen;
    drop(sc.tape[t].audio);
    sc.tape[t].audio = tr.tape.audio; sc.tape[t].beats = tr.tape.beats; sc.tape[t].layers = tr.tape.layers;
    sc.tape[t].level = tr.tape.level; sc.tape[t].on = tr.tape.on;
    if (!settings) continue;
    if (sc.devices[t].capacity() >= tr.lane.size()) {
      while (sc.devices[t].size() > tr.lane.size()) { drop(sc.devices[t].back().sample); drop(sc.devices[t].back().bundle); sc.devices[t].pop_back(); }
      sc.devices[t].resize(tr.lane.size());
      for (size_t d = 0; d < tr.lane.size(); ++d) {
        auto& to = sc.devices[t][d];
        to.id.assign(tr.lane[d]->id());
        to.bypass = tr.bypass[d];
        tr.lane[d]->read(to.s);
        drop(to.sample);
        to.sample = tr.lane[d]->held();
        to.disk = tr.lane[d]->disk();
        drop(to.bundle);
        to.bundle = tr.lane[d]->bundle();
      }
    }
    sc.mods[t] = tr.mods;
    sc.lean[t] = tr.lean;
    sc.arp[t] = tr.arp;
    sc.mix[t] = tr.mix;
  }
}

void Engine::drop(dsp::SamplePtr& s) {
  if (s) for (auto& slot : trash_) if (!slot) { slot = std::move(s); break; }
  s.reset();
}

void Engine::drop(dsp::BundlePtr& b) {  // the same bin: held by a pointer that keeps the whole set alive
  static const dsp::Sample kNothing;
  if (b) { dsp::SamplePtr s(std::move(b), &kNothing); drop(s); }
  b.reset();
}

std::array<dsp::SamplePtr, 32> Engine::sweep() {
  std::array<dsp::SamplePtr, 32> out;
  out.swap(trash_);
  return out;
}

void Engine::store_scene(int i) {
  if (i != playing_scene_) { for (int t = 0; t < kTracks; ++t) end_take(t); keep_scene(); }
  morphed_ = false;
  auto& sc = scenes_[static_cast<size_t>(i)];
  for (size_t t = 0; t < kTracks; ++t) {
    sc.steps[t] = std::make_shared<Pattern>(tracks_[t].pattern);
    sc.gen[t] = tracks_[t].gen;
    sc.tape[t] = Tape{};
    sc.tape[t].audio = tracks_[t].tape.audio; sc.tape[t].beats = tracks_[t].tape.beats; sc.tape[t].layers = tracks_[t].tape.layers;
    sc.tape[t].level = tracks_[t].tape.level; sc.tape[t].on = tracks_[t].tape.on;
    sc.devices[t].reserve(static_cast<size_t>(params::kLaneMax) + 1);
  }
  sc.stored = true;
  for (int t = 0; t < kTracks; ++t) {
    auto& tr = tracks_[static_cast<size_t>(t)];
    sc.devices[static_cast<size_t>(t)].clear();
    for (size_t k = 0; k < tr.lane.size(); ++k) {
      auto& d = *tr.lane[k];
      SceneDevice sd;
      sd.id = d.id(); sd.bypass = tr.bypass[k];
      d.read(sd.s);
      sd.sample = d.held(); sd.disk = d.disk(); sd.bundle = d.bundle();
      sc.devices[static_cast<size_t>(t)].push_back(std::move(sd));
    }
    sc.mods[static_cast<size_t>(t)] = tr.mods;
    sc.lean[static_cast<size_t>(t)] = tr.lean;
    sc.arp[static_cast<size_t>(t)] = tr.arp;
    sc.mix[static_cast<size_t>(t)] = tr.mix;
    tr.home = -1;
  }
  playing_scene_ = i;
}

void Engine::apply_scene(const Scene& a, const Scene* b, float t) {
  for (int tr_i = 0; tr_i < kTracks; ++tr_i) {
    auto& tr = tracks_[static_cast<size_t>(tr_i)];
    if (tr.home != -1) continue;
    for (auto& d : tr.lane) {
      const dsp::Settings* va = nullptr;
      const dsp::Settings* vb = nullptr;
      auto find = [&](const std::vector<SceneDevice>& ds) -> const dsp::Settings* {
        const bool first = d.get() == tr.source(), engine = d->spec().kind == params::DeviceKind::Source;
        for (size_t i = 0; i < ds.size(); ++i) if (ds[i].id == d->id() && (!engine || (i == 0) == first)) return &ds[i].s;
        return nullptr;
      };
      va = find(a.devices[static_cast<size_t>(tr_i)]);
      if (b) vb = find(b->devices[static_cast<size_t>(tr_i)]);
      if (va) d->write(*va, vb, t);
    }
    Mix m = a.mix[static_cast<size_t>(tr_i)];
    if (b) {
      const Mix& mb = b->mix[static_cast<size_t>(tr_i)];
      m.level_db = dsp::lerp(m.level_db, mb.level_db, t);
      m.filter = dsp::lerp(m.filter, mb.filter, t);
      m.pan = dsp::lerp(m.pan, mb.pan, t);
    }
    tr.mix.level_db = m.level_db; tr.mix.filter = m.filter; tr.mix.pan = m.pan; tr.mix.send = m.send;
  }
}
void Engine::recall_scene(int i) { change_scene(i, beat_); }

void Engine::song_scene(int i, double at) {
  if (i == playing_scene_) keep_scene();
  change_scene(i, at);
}

// Only what change_scene would put back: knobs and the mix. Steps and engines stay as they are.
bool Engine::scene_changed() {
  const auto& sc = scenes_[static_cast<size_t>(playing_scene_)];
  if (!sc.stored || morphed_ || temp_.stored || temp_fading_) return false;
  auto off = [](float a, float b) { return std::fabs(a - b) > 1e-4f; };
  dsp::Settings now;
  for (size_t t = 0; t < kTracks; ++t) {
    auto& tr = tracks_[t];
    if (tr.home != -1) continue;
    const Mix &a = tr.mix, &b = sc.mix[t];
    if (off(a.level_db, b.level_db) || off(a.filter, b.filter) || off(a.pan, b.pan) || a.mute != b.mute) return true;
    for (size_t k = 0; k < a.send.size(); ++k) if (off(a.send[k], b.send[k])) return true;
    for (auto& d : tr.lane) {
      const bool first = d.get() == tr.source(), engine = d->spec().kind == params::DeviceKind::Source;
      const auto& ds = sc.devices[t];
      for (size_t i = 0; i < ds.size(); ++i) {
        if (ds[i].id != d->id() || (engine && (i == 0) != first)) continue;
        now = dsp::Settings{};
        d->read(now);
        const auto& was = ds[i].s;
        for (int k = 0; k < d->count(); ++k) if (!d->per_drum(k) && off(now.v[static_cast<size_t>(k)], was.v[static_cast<size_t>(k)])) return true;
        auto differ = [&](const auto& x, const auto& y) { for (size_t k = 0; k < x.size(); ++k) if (off(x[k], y[k])) return true; return false; };
        if (differ(now.touch, was.touch) || differ(now.into, was.into) || differ(now.drums, was.drums) || differ(now.join, was.join)) return true;
        break;
      }
    }
  }
  return false;
}

// at: the beat it happens on. Going to another scene starts it from the top of that bar.
void Engine::change_scene(int i, double at) {
  capture_forget();  // what I played belongs to the scene I played it on
  const auto& sc = scenes_[static_cast<size_t>(i)];
  if (!sc.stored) return;
  const bool move = i != playing_scene_;
  const double was_top = top_;
  if (move) {
    for (int t = 0; t < kTracks; ++t) end_take(t);
    keep_scene();
    top_ = playing_ ? std::floor((at + 1e-9) / bar()) * bar() : 0.0;
    for (auto& tr : tracks_) {
      const bool busy = tr.source() && (tr.source()->recording() || tr.source()->unsettled());
      if (!busy) tr.home = -1;
      else if (tr.home < 0) tr.home = playing_scene_;
      else if (tr.home == i) tr.home = -2;  // back where it belongs, with nothing to change
    }
  }
  morphed_ = false;
  if (move)
    for (int t = 0; t < kTracks; ++t) if (track(t).home == -1) { release_locks(t); set_lane(track(t), sc.devices[static_cast<size_t>(t)]); }
  apply_scene(sc, nullptr, 0);
  for (size_t t = 0; t < kTracks; ++t) if (tracks_[t].home == -1) tracks_[t].mix.mute = sc.mix[t].mute;
  if (move)
    for (int t = 0; t < kTracks; ++t) {
      auto& tr = track(t);
      const auto k = static_cast<size_t>(t);
      tr.from = top_;
      tr.skip.fill(-1);
      rec_k_[k] = -1;
      if (tr.home != -1) { if (tr.home == -2) tr.home = -1; continue; }
      for (auto& q : tr.leaning) q.on = false;
      for (size_t m = 0; m < kMods; ++m) {  // what it does, not where it had got to
        auto& now = tr.mods[m];
        const auto run = now;
        now = sc.mods[k][m];
        now.seq_pos = run.seq_pos; now.phase = run.phase; now.out = run.out; now.held = run.held; now.env = run.env; now.gate = run.gate;
      }
      tr.lean = sc.lean[k];
      tr.lean_put.fill(0); tr.lean_added.fill(false);
      const bool arp_was = tr.arp.on;
      static_cast<ArpSettings&>(tr.arp) = sc.arp[k];
      if (arp_was && !tr.arp.on) tr.arp.clear();
      tr.heard.forget();
      for (const auto& p : tr.pending_off) { src_off(tr, p.note); emit(t, p.note, 0, false, false); }
      tr.pending_off.clear(); tr.pending_on.clear();
      release_locks(t);
      if (sc.steps[k]) tr.pattern = *sc.steps[k];
      tr.gen = sc.gen[k];
      if (tr.tape.audio != sc.tape[k].audio) {
        drop(tr.tape.audio); drop(tr.tape.was);
        tr.tape.audio = sc.tape[k].audio;
        tr.tape.fade = 0; tr.tape_gain = 0;  // comes up over a few milliseconds
        tr.lift.engine.clear();
      }
      else if (tr.tape.beats > 0 && std::fabs(std::remainder(top_ - was_top, tr.tape.beats)) > 1e-6) tr.tape_gain = 0;  // from its beginning, not from wherever it was
      tr.tape.beats = sc.tape[k].beats; tr.tape.layers = sc.tape[k].layers; tr.tape.level = sc.tape[k].level; tr.tape.on = sc.tape[k].on;
    }
  playing_scene_ = i;
}

/* ---------------------------------------------------------------- SONG */

void Engine::song_start() {
  song_pos_ = std::clamp(song_begin, 0, std::max(0, static_cast<int>(song.size()) - 1));
  if (!song_loop) song_begin = 0;  // the next PLAY is from the top again
  song_jump_ = -1;
  song_left_ = song.empty() ? 0 : song[static_cast<size_t>(song_pos_)].bars;
  cued_scene_ = -1;
  if (!song.empty()) song_scene(song[static_cast<size_t>(song_pos_)].scene, beat_);
}

void Engine::song_bar(double at) {  // a bar has gone by
  if (--song_left_ > 0 && song_jump_ < 0) return;
  if (song_jump_ >= 0 && song_jump_ < static_cast<int>(song.size())) song_pos_ = song_jump_;
  else if (!song_loop) ++song_pos_;
  song_jump_ = -1;
  if (song_pos_ >= static_cast<int>(song.size())) { song_pos_ = 0; stop(); return; }  // the end
  song_left_ = song[static_cast<size_t>(song_pos_)].bars;
  song_scene(song[static_cast<size_t>(song_pos_)].scene, at);
  top_ = std::floor((at + 1e-9) / bar()) * bar();
  for (auto& tr : tracks_) if (tr.from < top_) { tr.from = top_; tr.lock_k = -1; tr.heard.forget(); }  // the same scene twice still starts again
}

void Engine::song_jump(int part) {
  if (part < 0 || part >= static_cast<int>(song.size())) return;
  if (!playing_) { song_on = true; song_begin = part; return; }
  if (!song_on) { song_on = true; song_left_ = 1; song_pos_ = part; }
  cued_scene_ = -1;
  song_jump_ = part;
}

void Engine::song_edit(int at, bool gone) {
  if (song_pos_ > at || (gone && song_pos_ == at && song_pos_ >= static_cast<int>(song.size()))) song_pos_ = std::max(0, song_pos_ + (gone ? -1 : 1));
  if (song_jump_ >= static_cast<int>(song.size())) song_jump_ = -1;
  if (song.empty()) { song_on = song_loop = false; song_left_ = 0; }
}

float Engine::song_seconds(bool left) const {
  double beats = 0;
  for (size_t i = 0; i < song.size(); ++i) if (!left || static_cast<int>(i) > song_pos_) beats += song[i].bars * bar();
  if (left) beats += std::max(0.0, song_left_ * bar() - (beat_ - std::floor(beat_ / bar()) * bar()));
  return static_cast<float>(beats * 60.0 / static_cast<double>(bpm_));
}

void Engine::song_at(double beat) {  // told where to be by an outside clock: the part that's playing there
  int now = static_cast<int>(beat / bar()), start = 0;
  for (size_t i = 0; i < song.size(); ++i) {
    if (now < song[i].bars || i + 1 == song.size()) {
      song_pos_ = static_cast<int>(i);
      song_left_ = std::max(1, song[i].bars - now);
      song_scene(song[i].scene, start * bar());
      top_ = start * bar();
      for (auto& tr : tracks_) tr.from = top_;
      return;
    }
    now -= song[i].bars; start += song[i].bars;
  }
}

void Engine::cue_scene(int i) {
  if (!scenes_[static_cast<size_t>(i)].stored) return;
  song_on = false;  // I asked for this one, so it goes round; the song waits until I go back to it
  if (!playing_) { recall_scene(i); return; }
  cued_scene_ = i;
}

void Engine::morph(float t) {
  if (arrived_) { arrived_ = t > 0.02f; return; }
  int target = cued_scene_;
  if (target < 0) {  // no cue: morph toward the next stored scene
    for (int k = 1; k <= kScenes; ++k) {
      int c = (playing_scene_ + k) % kScenes;
      if (scenes_[static_cast<size_t>(c)].stored) { target = c; break; }
    }
  }
  if (target < 0 || target == playing_scene_ || !scenes_[static_cast<size_t>(playing_scene_)].stored) return;
  if (!morphed_) keep_scene();  // from here as it is now
  morphed_ = true;
  apply_scene(scenes_[static_cast<size_t>(playing_scene_)], &scenes_[static_cast<size_t>(target)], dsp::clampf(t, 0, 1));
  if (t >= 0.999f) { cued_scene_ = -1; recall_scene(target); arrived_ = true; }  // arrived: its engines, steps and tape too
  else if (t <= 0.001f) morphed_ = false;                        // back where it started
}

Scene Engine::capture() {  // the current state, without touching the stored scenes
  int keep = playing_scene_;
  Scene saved = scenes_[0];
  const bool m = morphed_;
  std::array<int, kTracks> home{};
  for (size_t t = 0; t < kTracks; ++t) home[t] = tracks_[t].home;
  playing_scene_ = 0;  // so storing keeps nothing over another scene
  store_scene(0);
  Scene now = scenes_[0];
  scenes_[0] = saved;
  playing_scene_ = keep; morphed_ = m;
  for (size_t t = 0; t < kTracks; ++t) tracks_[t].home = home[t];
  return now;
}

void Engine::store_temp() {
  temp_fading_ = false;  // starting TEMP again mid-fade keeps where the fade had got to
  temp_ = capture();
}

void Engine::recall_temp() {
  if (!temp_.stored) return;
  const float beats = kTempFades[std::clamp(temp_fade, 0, kTempFadeCount - 1)];
  if (beats <= 0) { apply_scene(temp_, nullptr, 0); temp_ = Scene{}; return; }
  temp_from_ = capture();  // glide from here back to the snapshot (render() advances it)
  temp_t_ = 0;
  temp_fading_ = true;
}

}  // namespace magpie::engine
