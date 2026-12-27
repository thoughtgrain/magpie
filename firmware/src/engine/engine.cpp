// The engine itself: starting up, one period of sound from all four tracks, and what's added at the very end.
//   lanes.cpp         a track's chain, its budget, the second sound      scenes.cpp        scenes, TEMP, morphing and the song
//   sequencer.cpp     notes, transport and the steps                     scene_sounds.cpp  what each scene keeps of a track's sound
//   takes.cpp         recording steps, keeping what was played           midi_out.cpp      notes and clock to the outside
//   modulation.cpp    modulators, macros and effects lent to a pad       pattern.cpp       the steps themselves
#if defined(__linux__)
#include <pthread.h>
#include <time.h>
#endif

#include <chrono>
#include <cmath>
#include <cstring>
#include <thread>

#include "dsp/scales.hpp"
#include "dsp/slicers.hpp"
#include "dsp/sources.hpp"
#include "engine/engine.hpp"
#include "engine/inside.hpp"
#include "modules/module.hpp"

namespace magpie::engine {
using dsp::kBlock;
using dsp::kSr;

dsp::SamplePtr make_init_sample() {
  // Two bars at 92 BPM: a soft chord stab every half bar over a muted pulse.
  auto s = std::make_shared<dsp::Sample>();
  const auto frames = static_cast<size_t>(8 * 60.0 / 92.0 * kSr);
  s->l.assign(frames, 0); s->r.assign(frames, 0);
  s->path = "(init)";
  const float chord[4] = {57, 60, 64, 67};
  const float bar = 4 * 60.0f / 92.0f;
  for (size_t i = 0; i < frames; ++i) {
    float t = static_cast<float>(i) / kSr;
    float tb = std::fmod(t, bar / 2), tp = std::fmod(t, bar / 8);
    float x = 0;
    for (int k = 0; k < 4; ++k) x += std::sin(dsp::kTwoPi * dsp::midi_hz(chord[k]) * t + 0.3f * std::sin(dsp::kTwoPi * 2 * t)) * 0.12f;
    x *= std::exp(-tb * 2.5f);
    x += std::sin(dsp::kTwoPi * 55.0f * t) * std::exp(-tp * 18.0f) * 0.3f;
    s->l[i] = x; s->r[i] = x * 0.92f + 0.08f * std::sin(dsp::kTwoPi * dsp::midi_hz(72) * t) * std::exp(-tb * 4.0f);
  }
  return s;
}
dsp::SamplePtr start_sample(std::string_view id) { return dsp::cuts_samples(id) ? dsp::make_init_loop() : make_init_sample(); }

void fill_slots(dsp::Device& d, const dsp::Device* was) {
  if (!d.slots()) return;
  static const dsp::SamplePtr start = make_init_sample();
  if (d.id() == "strike") { if (was && was->id() == "strike") d.set_bundle(was->bundle()); return; }  // its drums are synths until a sample is chosen
  auto b = std::make_shared<dsp::Bundle>(static_cast<size_t>(d.slots()), start);
  if (const auto had = was ? was->bundle() : nullptr)
    for (int k = 0; k < d.slots(); ++k)
      for (int j = 0; j < was->slots() && j < static_cast<int>(had->size()); ++j)
        if (was->slot_name(j) == d.slot_name(k) && (*had)[static_cast<size_t>(j)]) (*b)[static_cast<size_t>(k)] = (*had)[static_cast<size_t>(j)];
  d.set_bundle(std::move(b));
}

Engine::Engine() {
#if defined(__linux__)
  // Whoever holds the lock while the audio waits for it runs at the audio's priority until it lets go. Without
  // this, Linux may pause the screen halfway through something to write to the card, and the audio waits for both.
  pthread_mutexattr_t a;
  pthread_mutexattr_init(&a);
  if (pthread_mutexattr_setprotocol(&a, PTHREAD_PRIO_INHERIT) == 0) {
    pthread_mutex_destroy(m_.native_handle());
    if (pthread_mutex_init(m_.native_handle(), &a) != 0) pthread_mutex_init(m_.native_handle(), nullptr);
  }
  pthread_mutexattr_destroy(&a);
#endif
  modules::Library::get();  // devices from files answer to their names from here on
  main_env_.set(10, 200);
  arp_events_.reserve(256);
  cap_.notes.reserve(kCapNotes); cap_.press.reserve(kCapPress);
  recall_l_.assign(static_cast<size_t>(kRecallSeconds * kSr), 0.0f);
  recall_r_.assign(static_cast<size_t>(kRecallSeconds * kSr), 0.0f);
  flex_l_.assign(static_cast<size_t>(4 * kSr), 0.0f);
  flex_r_.assign(static_cast<size_t>(4 * kSr), 0.0f);
  init_default_project();
}

void Engine::init_default_project() {
  auto init = make_init_sample();
  for (int t = 0; t < kTracks; ++t) {
    auto& tr = tracks_[static_cast<size_t>(t)];
    tr.lane.clear(); tr.bypass.clear();
    tr.lane.push_back(dsp::make_device(params::kDefaultSources[t]));
    tr.bypass.push_back(false);
    if (classic_tracks) for (const char* id : params::kClassicEffects) { tr.lane.push_back(dsp::make_device(id)); tr.bypass.push_back(true); }
    if (tr.source() && tr.source()->uses_sample()) tr.source()->set_sample(init);
    for (auto& m : tr.mods) if (m.type != Modulator::Lean) { m.depth = 0.5f; m.rate = 7; }
    tr.pending_on.reserve(512); tr.pending_off.reserve(512);  // the audio thread only appends within this
    tr.lane.reserve(static_cast<size_t>(params::kLaneMax) + 1); tr.bypass.reserve(static_cast<size_t>(params::kLaneMax) + 1); tr.spare.reserve(64);
  }
  // A starting beat on track 1, so PLAY does something straight away.
  auto& kick = tracks_[0].pattern.rows;
  for (int s : {0, 4, 8, 12}) kick[0][static_cast<size_t>(s)].on = true;
  for (int s : {4, 12}) kick[1][static_cast<size_t>(s)].on = true;
  for (int s = 2; s < 16; s += 4) kick[4][static_cast<size_t>(s)].on = true;
  kick[5][14].on = true;
  kick[0][10].on = true; kick[0][10].vel = 0.5f;
  // Tracks 2-4 start with a sound on their pads and no steps: PLAY is one clear beat.
  auto pads = make_pads(0);
  swap_pads(pads);
  store_scene(0);
}

void Engine::dress_tracks(bool all) {
  const int late = made_late;  // nobody's waiting for these
  for (int t = 0; t < kTracks; ++t) {
    auto s = sound_of(t);
    if (s.devices.empty() || (s.devices[0].id != "empty" && !(all && s.devices.size() == 1))) continue;
    bool untouched = s.devices.size() == 1 || s.devices.size() == 1 + std::size(params::kClassicEffects);
    for (size_t i = 1; i < s.devices.size() && untouched; ++i) untouched = s.devices[i].bypass && s.devices[i].id == params::kClassicEffects[i - 1];
    if (!untouched) continue;
    s.devices.resize(1);
    if (classic_tracks)
      for (const char* id : params::kClassicEffects) { SceneDevice d; d.id = id; d.bypass = true; dsp::make_device(id)->read(d.s); s.devices.push_back(std::move(d)); }
    restore(s);
  }
  made_late = late;
  keep_scene();
}

/* ---------------------------------------------------------------- what the PAD FX pads play */

Engine::PadRack Engine::make_pads(int set) {
  PadRack r;
  r.set = std::clamp(set, 0, kPadSetCount - 1);
  for (auto& fx : r.fx) for (const auto& f : kPadSets[r.set].fx) if (f.id) fx.push_back(make_rack_fx(f));
  return r;
}

void Engine::swap_pads(PadRack& r) {
  const auto& set = kPadSets[r.set];
  for (size_t t = 0; t < tracks_.size(); ++t) {
    auto& tr = tracks_[t];
    for (auto& ln : tr.lent) for (const auto& d : tr.pad_fx) if (ln.d == d.get()) { ln = Lent{}; tr.joined = true; break; }
    std::swap(tr.pad_fx, r.fx[t]);
  }
  std::swap(pad_set_, r.set);
  for (size_t m = 0; m < macros_.size(); ++m)  // how hard each is pressed stays as it is: a held pad changes under my finger
    for (size_t k = 0; k < macros_[m].targets.size(); ++k) {
      const auto& mv = set.pads[m].moves[k];
      const auto* spec = params::find(mv.device);
      macros_[m].targets[k] = spec ? MacroTarget{mv.device, params::param_index(*spec, mv.param), mv.amount, -1} : MacroTarget{};
    }
}

/* ---------------------------------------------------------------- render */

/* ---------------------------------------------------------------- one track, or four at once */

void Engine::pin(bool one) {
#if defined(__linux__)
  one ? stay_on(1, 1) : stay_on(1, 3);  // the helpers have 2 and 3
#else
  (void)one;
#endif
}

void Engine::set_cores(int n) {
  std::unique_ptr<Cores> fresh = n > 1 ? std::make_unique<Cores>() : nullptr;  // starting threads takes longer than a period
  auto g = lock();
  if ((n > 1) == (cores_ != nullptr)) { g.unlock(); return; }
  cores_.swap(fresh);
  g.unlock();
}

// Everything a track does in a period, from its engine to its fader. With several cores two of these run at once, so
// nothing in here may write to another track or to the engine.
void Engine::render_track(int t, const Turn& u) {
  dsp::Ctx c = u.c;
  c.self = t;
  for (int k = 0; k < kTracks; ++k) c.side[k] = u.shared && k >= t ? was_[static_cast<size_t>(k)].mono.data() : tracks_[static_cast<size_t>(k)].mono.data();
  const float *in_l = u.in_l, *in_r = u.in_r;
  const int n = u.n;
  const double beats = u.beats;
  const bool counting = u.counting, any_solo = u.any_solo;
  auto& tr = tracks_[static_cast<size_t>(t)];
  float* l = tr.out_l.data();
  float* r = tr.out_r.data();
  std::fill_n(l, n, 0.0f); std::fill_n(r, n, 0.0f);
  if (!tr.lane.empty()) {
    // RESAMPLE: the source hears another track or the main mix instead of the input. Tracks
    // before this one are this period's audio, the rest (and MAIN) the previous period's: 2.9 ms.
    if (tr.rec_from >= 1 && tr.rec_from <= kTracks && tr.rec_from != t + 1) {
      const int f = tr.rec_from - 1;
      if (f < t && c.wait_for) c.wait_for(c.cores, f);
      const bool then = u.shared && f > t;  // it may have started already, so what it was
      c.in_l = then ? was_[static_cast<size_t>(f)].tap_l.data() : tracks_[static_cast<size_t>(f)].tap_l.data();
      c.in_r = then ? was_[static_cast<size_t>(f)].tap_r.data() : tracks_[static_cast<size_t>(f)].tap_r.data();
    } else if (tr.rec_from == kFromMain) {
      c.in_l = main_prev_l_.data(); c.in_r = main_prev_r_.data();
    }
    tr.lane[0]->process(l, r, n, c);
    tr.lane[0]->tone(l, r, n);  // before the tape, so a press keeps it
    if (auto* two = tr.second(); two && !tr.bypass[1]) {
      const float was = tr.join_gain * two->join[dsp::kJoinLevel], f0 = tr.first_gain;
      run_second(tr, n);
      const float now = tr.join_gain * two->join[dsp::kJoinLevel], f1 = tr.first_gain;
      std::array<float, kBlock> l2{}, r2{};
      two->process(l2.data(), r2.data(), n, c);
      two->tone(l2.data(), r2.data(), n);
      for (int s = 0; s < n; ++s) {
        const float x = static_cast<float>(s) / static_cast<float>(n), up = dsp::lerp(was, now, x), f = dsp::lerp(f0, f1, x);
        l[s] = l[s] * f + l2[static_cast<size_t>(s)] * up; r[s] = r[s] * f + r2[static_cast<size_t>(s)] * up;
      }
    }
    c.in_l = in_l ? in_l : zeros_.data(); c.in_r = in_r ? in_r : zeros_.data();
  }
  if (tr.hush > 0) {  // just pressed: the tape has it now
    for (int s = 0; s < n; ++s) { const float h = static_cast<float>(std::max(0, tr.hush--)) / kTapeFade; l[s] *= h; r[s] *= h; }
    if (tr.hush <= 0) { tr.hush = 0; tr.lane[0]->kill(); if (auto* two = tr.second()) two->kill(); for (auto& j : tr.joining) j.on = false; }
  }
  if (playing_ && !counting) {
    if (n == kBlock) tr.heard.add(l, r, beat_ - top_, beats);
    play_tape(tr, l, r, n, beat_ - top_, beats);
  }
  for (int s = 0; s < n; ++s) { l[s] += tr.route_l[static_cast<size_t>(s)]; r[s] += tr.route_r[static_cast<size_t>(s)]; }
  if (tr.mix.monitor && in_l) for (int s = 0; s < n; ++s) { l[s] += in_l[s]; r[s] += in_r[s]; }
  c.key = tr.key;
  for (size_t i = tr.second() ? 2 : 1; i < tr.lane.size(); ++i)
    if (!tr.bypass[i]) tr.lane[i]->process(l, r, n, c);
    else run_lent(tr, *tr.lane[i], l, r, n, c);
  for (auto& d : tr.pad_fx) run_lent(tr, *d, l, r, n, c);
  if (tr.tails[0].d) run_tails(tr, l, r, n, c);
  if (tr.joined && n > 0) { tr.seam_l = tr.last_l - l[0]; tr.seam_r = tr.last_r - r[0]; tr.joined = false; }  // carry on from the last sound's final sample, and let the difference die away in 3 ms
  if (std::fabs(tr.seam_l) + std::fabs(tr.seam_r) > 1e-5f)
    for (int s = 0; s < n; ++s) { l[s] += tr.seam_l; r[s] += tr.seam_r; tr.seam_l *= 0.98f; tr.seam_r *= 0.98f; }
  if (n > 0) { tr.last_l = l[n - 1]; tr.last_r = r[n - 1]; }
  std::copy_n(l, n, tr.tap_l.data()); std::copy_n(r, n, tr.tap_r.data());  // before the fader: a muted track can still be resampled
  // mixer: DJ filter, pan, level, mute
  // LEAN closes the lowpass at rest and opens it to where FILTER is
  const bool moving = tr.lean[kLeanFilter] != 0 || tr.mix_mod[kMixFilter] != 0;  // then it stays in line even fully open, so it can't click in and out
  float f = std::clamp(tr.mix.filter * (1 - tr.lean_filter) - tr.lean_filter * 0.72f + tr.mix_mod[kMixFilter], -1.0f, 1.0f);
  if (std::fabs(f) <= 0.02f && moving) f = -0.001f;
  if (std::fabs(f) > 0.02f || moving) {
    float hz = f < 0 ? 18000.0f * std::exp2(f * 9.0f) : 20.0f * std::exp2(f * 9.0f);
    tr.dj_l.set(hz, 0.9f); tr.dj_r.set(hz, 0.9f);
    for (int s = 0; s < n; ++s) {
      tr.dj_l.tick(l[s]); tr.dj_r.tick(r[s]);
      l[s] = f < 0 ? tr.dj_l.lp : tr.dj_l.hp; r[s] = f < 0 ? tr.dj_r.lp : tr.dj_r.hp;
    }
  }
  const float gain = tr.mix.mute || (any_solo && !tr.mix.solo) ? 0.0f : params::db_to_gain(std::min(6.0f, tr.mix.level_db + 30.0f * tr.mix_mod[kMixLevel]));
  const float gain_from = tr.gain_was;
  tr.gain_was = gain;
  const float pan = std::clamp(tr.mix.pan + tr.mix_mod[kMixPan], -1.0f, 1.0f);
  const float pl = std::sqrt(0.5f * (1 - pan)) * 1.414f, pr = std::sqrt(0.5f * (1 + pan)) * 1.414f;
  float peak = 0;
  for (int s = 0; s < n; ++s) {
    const float gs = dsp::lerp(gain_from, gain, static_cast<float>(s + 1) / static_cast<float>(n));
    l[s] *= gs * std::min(1.0f, pl); r[s] *= gs * std::min(1.0f, pr);
    if (!dsp::finite(l[s]) || !dsp::finite(r[s])) { l[s] = r[s] = 0; }
    tr.mono[static_cast<size_t>(s)] = (l[s] + r[s]) * 0.5f;
    peak = std::max(peak, std::fabs(tr.mono[static_cast<size_t>(s)]));
  }
  tr.meter = std::max(peak, tr.meter * 0.9f);
}

void Engine::render(float* out_l, float* out_r, const float* in_l, const float* in_r, int n) {
  std::unique_lock<std::mutex> g(m_, std::try_to_lock);
#if defined(__linux__)
  // The screen is in the middle of something, usually for a few microseconds. The sound card has two periods
  // (5.8 ms) in hand, so there's time to wait for it.
  if (!g.owns_lock()) {
    timespec until{};
    clock_gettime(CLOCK_REALTIME, &until);
    until.tv_nsec += 3000000;
    if (until.tv_nsec >= 1000000000) { until.tv_nsec -= 1000000000; ++until.tv_sec; }
    if (pthread_mutex_timedlock(m_.native_handle(), &until) == 0) g = std::unique_lock<std::mutex>(m_, std::adopt_lock);
  }
#endif
  if (!g.owns_lock()) {  // still going: one silent period rather than a half-built lane, down from the last sample so it isn't a click
    for (int k = 0; k < n; ++k) {
      const float x = std::max(0.0f, 1.0f - static_cast<float>(k + 1) / 48.0f);
      out_l[k] = end_l_ * x; out_r[k] = end_r_ * x;
    }
    end_l_ = end_r_ = 0;
    back_in_ = true;
    late_.fetch_add(1, std::memory_order_relaxed);
    return;
  }
  auto t_start = std::chrono::steady_clock::now();  // the work, not the wait
  const int scene_was = playing_scene_;
  notes_now_ = 0;
  n = std::min(n, kBlock);
  const double beats = static_cast<double>(n) / (60.0 / static_cast<double>(bpm_) * static_cast<double>(kSr)) * (playing_ ? trim_ : 1.0);
  // INPUT CONFIG: gain and which channels, then RECALL keeps the last 25 s of it
  std::array<float, kBlock> inl{}, inr{};
  if (in_l && in_r) {
    const float gin = params::db_to_gain(input_gain_db);
    for (int s = 0; s < n; ++s) {
      float a = in_l[s] * gin, b = in_r[s] * gin;
      if (input_mode == 1) b = a;
      else if (input_mode == 2) a = b;
      else if (input_mode == 3) a = b = (a + b) * 0.5f;
      inl[static_cast<size_t>(s)] = a; inr[static_cast<size_t>(s)] = b;
      recall_l_[recall_w_] = a; recall_r_[recall_w_] = b;
      if (++recall_w_ == recall_l_.size()) { recall_w_ = 0; recall_full_ = true; }
    }
    in_l = inl.data(); in_r = inr.data();
  }
  // COUNT-IN: the metronome counts, nothing else moves; then the song starts at beat 0
  const double click_from = preroll_ > 0 ? -preroll_ : beat_;
  const bool counting = playing_ && preroll_ > 0;
  if (counting) {
    preroll_ -= beats;
    if (preroll_ <= 0) { preroll_ = 0; sync_start(0xFA); }
  }
  if (temp_fading_) {  // TEMP off with a fade: on the beat clock, playing or not
    temp_t_ += static_cast<float>(beats) / kTempFades[std::clamp(temp_fade, 1, kTempFadeCount - 1)];
    apply_scene(temp_from_, &temp_, std::min(1.0f, temp_t_));
    if (temp_t_ >= 1.0f) { temp_fading_ = false; temp_ = Scene{}; }
  }
  // A scene changes before the steps that land on its first beat are played, so they're its own.
  if (playing_ && cued_scene_ >= 0 && !(song_on && !song.empty())) {  // launch quantize: a bar, a beat, or at once
    double q = launch_quantize == 0 ? bar() : 1.0;
    if (launch_quantize == 2 || std::floor((beat_ + beats) / q) > std::floor(beat_ / q) || beat_ == 0) {
      const int to = cued_scene_;
      cued_scene_ = -1;
      change_scene(to, beat_ + beats);
    }
  }
  if (song_on && !song.empty() && playing_ && !counting && song_left_ > 0 && beat_ > 0 && std::floor((beat_ + beats) / bar()) > std::floor(beat_ / bar())) song_bar(beat_ + beats);
  if (playing_ && !counting) run_leans(beat_);
  {  // one clock for pending notes and the arp: the song's while playing, a free one when stopped
    const double from = playing_ && !counting ? beat_ : free_;
    run_pending(from, from + beats);
    if (playing_ && !counting) run_sequencer(beat_, beat_ + beats);
    if (playing_ && !counting && midi.clock_out == kSyncMtc) {  // MTC: four quarter frames a frame, eight to a whole time
      const double to = mtc_s_ + static_cast<double>(n) / static_cast<double>(kSr);
      for (auto k = static_cast<int64_t>(std::ceil(mtc_s_ * kMtcFps * 4)); static_cast<double>(k) < to * kMtcFps * 4; ++k) {
        const int64_t f = (k - k % 8) / 4, s = f / kMtcFps;  // the time when this group of eight began
        const int piece = static_cast<int>(k % 8);
        const auto part = static_cast<int>(piece < 2 ? f % kMtcFps : piece < 4 ? s % 60 : piece < 6 ? s / 60 % 60 : (s / 3600 % 24) | 0x60);
        emit_raw(0xF1, static_cast<uint8_t>(piece << 4 | (piece & 1 ? part >> 4 : part & 15)), 0, 2);
      }
      mtc_s_ = to;
    }
    if (playing_ && !counting && midi.clock_out == kSyncClock)  // MIDI clock: 24 per beat, the first one on beat 0
      for (auto k = static_cast<int64_t>(std::ceil(beat_ * 24)); static_cast<double>(k) < (beat_ + beats) * 24; ++k) emit_raw(0xF8);
    run_arps(from, from + beats);
    free_ += beats;
  }
  apply_modulation(n);

  std::array<float, kBlock> ml{}, mr{};
  Turn u;
  u.c.frames = n; u.c.bpm = bpm_; u.c.playing = playing_; u.c.beat = beat_; u.c.bar = static_cast<float>(bar());
  u.in_l = in_l; u.in_r = in_r; u.beats = beats; u.n = n; u.counting = counting;
  u.c.in_l = in_l ? in_l : zeros_.data();
  u.c.in_r = in_r ? in_r : zeros_.data();
  for (const auto& tk : tracks_) u.any_solo |= tk.mix.solo;
  if (cores_) {  // the same sound to the sample as one after another (test_cores), only sooner
    if (!pinned_) { pin(true); pinned_ = true; }
    u.shared = true;
    for (size_t t = 0; t < kTracks; ++t) { was_[t].mono = tracks_[t].mono; was_[t].tap_l = tracks_[t].tap_l; was_[t].tap_r = tracks_[t].tap_r; }
    u.c.cores = cores_.get();
    u.c.wait_for = [](const void* p, int t) { static_cast<const Cores*>(p)->wait_for(t); };
    std::pair<Engine*, const Turn*> with{this, &u};
    cores_->run([](void* p, int t) { auto& w = *static_cast<std::pair<Engine*, const Turn*>*>(p); w.first->render_track(t, *w.second); }, &with);
  } else {
    if (pinned_) { pin(false); pinned_ = false; }
    for (int t = 0; t < kTracks; ++t) render_track(t, u);
  }
  for (const auto& tr : tracks_)
    for (size_t s = 0; s < static_cast<size_t>(n); ++s) { ml[s] += tr.out_l[s]; mr[s] += tr.out_r[s]; }
  // ROUTE: sends arrive in the other lanes next period
  for (auto& tr : tracks_) { tr.route_l.fill(0); tr.route_r.fill(0); }
  for (int a = 0; a < kTracks; ++a)
    for (int b = 0; b < kTracks; ++b) {
      if (a == b) continue;
      auto& from = tracks_[static_cast<size_t>(a)];
      float to = from.mix.send[static_cast<size_t>(b)];
      if (b == (a + 1) % kTracks) to *= let_in(from.lean[kLeanSend], from.lean_now * from.mods[kLeanMod].depth);
      to = std::clamp(to + from.mix_mod[static_cast<size_t>(kMixSend + b)], 0.0f, 1.0f);
      const float was = from.send_was[static_cast<size_t>(b)];
      from.send_was[static_cast<size_t>(b)] = to;
      if (was <= 0 && to <= 0) continue;
      for (int s = 0; s < n; ++s) {
        const float amt = dsp::lerp(was, to, static_cast<float>(s + 1) / static_cast<float>(n));
        tracks_[static_cast<size_t>(b)].route_l[static_cast<size_t>(s)] += tracks_[static_cast<size_t>(a)].out_l[static_cast<size_t>(s)] * amt;
        tracks_[static_cast<size_t>(b)].route_r[static_cast<size_t>(s)] += tracks_[static_cast<size_t>(a)].out_r[static_cast<size_t>(s)] * amt;
      }
    }
  // main: OTT, EQ, bass, width and warmth, bus compressor (MIX, MAIN), level, MAIN VOLUME, a soft limiter
  const bool stemming = make_stems || (main_rec_ && std::any_of(stems.begin(), stems.end(), [](const auto& s) { return s != nullptr; }));
  dsp::MixTrace* tr_mix = stemming && stems_mixed ? &trace_ : nullptr;
  ott_.aim(main_tone);
  ott_.run(ml.data(), mr.data(), n, tr_mix);
  main_eq_.aim(main_tone);
  main_eq_.run(ml.data(), mr.data(), n, tr_mix);
  const float mg = params::db_to_gain(main_db) * main_volume * main_volume;
  limit_now_ += (main_limit - limit_now_) * 0.1f;
  const float from = 0.7f * (1 - std::clamp(limit_now_, 0.0f, 1.0f));  // LIMIT: where it starts to round
  float peak = 0;
  for (int s = 0; s < n; ++s) {
    float e = main_env_.tick((ml[static_cast<size_t>(s)] + mr[static_cast<size_t>(s)]) * 0.5f);
    float g2 = e > 0.3f ? 1.0f / (1.0f + main_comp * 4.0f * (e - 0.3f)) : 1.0f;
    out_l[s] = dsp::ceiling(ml[static_cast<size_t>(s)] * g2 * mg, from);
    out_r[s] = dsp::ceiling(mr[static_cast<size_t>(s)] * g2 * mg, from);
    if (tr_mix) trace_.last[static_cast<size_t>(s)] = {dsp::MixTrace::times(out_l[s], ml[static_cast<size_t>(s)], g2 * mg), dsp::MixTrace::times(out_r[s], mr[static_cast<size_t>(s)], g2 * mg)};
    peak = std::max(peak, std::fabs(out_l[s]));
    main_scope_.add((out_l[s] + out_r[s]) * 0.5f);
  }
  main_meter_ = std::max(peak, main_meter_ * 0.9f);
  if (stemming)
    for (size_t t = 0; t < kTracks; ++t) {
      auto &a = stem_l[t], &b = stem_r[t];
      a = tracks_[t].out_l; b = tracks_[t].out_r;
      if (stems_mixed) {
        stem_ott_[t].follow(ott_, trace_, a.data(), b.data(), n);
        stem_eq_[t].follow(main_eq_, trace_, a.data(), b.data(), n);
        for (size_t s = 0; s < static_cast<size_t>(n); ++s) { a[s] *= trace_.last[s][0]; b[s] *= trace_.last[s][1]; }
      }
      float pk = 0;
      for (size_t s = 0; s < static_cast<size_t>(n); ++s) pk = std::max(pk, std::max(std::fabs(a[s]), std::fabs(b[s])));
      stem_peak[t] = std::max(stem_peak[t], pk);
      if (main_rec_ && stems[t]) stems[t]->push(a.data(), b.data(), static_cast<size_t>(n));
    }
  // FLEX BEAT: the main output, repeated, reversed, slowed, stopped or gated while held
  for (int s = 0; s < n; ++s) {
    flex_l_[flex_w_] = out_l[s]; flex_r_[flex_w_] = out_r[s];
    flex_w_ = (flex_w_ + 1) % flex_l_.size();
  }
  if (flex_ != kFlexOff) {
    const double spb = 60.0 / static_cast<double>(bpm_) * kSr;  // samples per beat
    const auto sz = static_cast<double>(flex_l_.size());
    auto at = [&](double pos) { double p = std::fmod(pos, sz); if (p < 0) p += sz; return static_cast<size_t>(p); };
    for (int s = 0; s < n; ++s) {
      float a = out_l[s], b = out_r[s];
      switch (flex_) {
        case kFlexRepeat4: case kFlexRepeat8: case kFlexRepeat16: case kFlexRepeat32: {
          const double len = spb / static_cast<double>(1 << (flex_ - kFlexRepeat4));
          const size_t i = at(flex_at_ - len + std::fmod(flex_read_, len));
          a = flex_l_[i]; b = flex_r_[i];
          flex_read_ += 1;
          break;
        }
        case kFlexReverse: { const size_t i = at(flex_at_ - flex_read_); a = flex_l_[i]; b = flex_r_[i]; flex_read_ += 1; break; }
        case kFlexHalf: { const size_t i = at(flex_at_ - spb + std::fmod(flex_read_, 2 * spb) * 0.5); a = flex_l_[i]; b = flex_r_[i]; flex_read_ += 1; break; }
        case kFlexStop: {  // tape stop: slows to a halt over a beat
          flex_speed_ = std::max(0.0, flex_speed_ - 1.0 / spb);
          const size_t i = at(flex_at_ - spb + flex_read_); a = flex_l_[i] * static_cast<float>(flex_speed_); b = flex_r_[i] * static_cast<float>(flex_speed_);
          flex_read_ += flex_speed_;
          break;
        }
        case kFlexGate: { const bool open = std::fmod(beat_ * 4 + flex_read_ / spb * 4, 1.0) < 0.5; if (!open) a = b = 0; flex_read_ += 1; break; }
        default: break;
      }
      out_l[s] = a; out_r[s] = b;
    }
  }
  // What's recorded or resampled from here has no click in it
  std::copy_n(out_l, n, main_prev_l_.data()); std::copy_n(out_r, n, main_prev_r_.data());
  if (main_rec_) {
    size_t room = rec_l_.capacity() - rec_l_.size();
    size_t k = std::min(room, static_cast<size_t>(n));
    rec_l_.insert(rec_l_.end(), out_l, out_l + k);
    rec_r_.insert(rec_r_.end(), out_r, out_r + k);
    if (k < static_cast<size_t>(n)) { main_rec_ = false; main_full_ = true; }  // full: stop rather than reallocate on the audio thread
  }
  if (playing_ && !counting) beat_ += beats;
  for (auto& tr : tracks_) for (auto& d : tr.lane) d->meter = tr.meter;
  if (back_in_) { back_in_ = false; for (int k = 0; k < std::min(n, 48); ++k) { const float x = static_cast<float>(k) / 48.0f; out_l[k] *= x; out_r[k] *= x; } }
  if (n > 0) { end_l_ = out_l[n - 1]; end_r_ = out_r[n - 1]; }
  // METRONOME: last of all, when everything about the music is finished. Nothing that records, measures, holds or
  // changes the music ever sees it, and where the two together would be over full it's the click that gives way.
  if (metronome && playing_) {
    click_.run(click_from, 60.0 / static_cast<double>(bpm_) * kSr, metro_level, kMeters[static_cast<size_t>(meter_)], n);
    for (int s = 0; s < n; ++s) {
      const float v = click_.out[static_cast<size_t>(s)];
      out_l[s] += std::clamp(v, -1.0f - out_l[s], 1.0f - out_l[s]);
      out_r[s] += std::clamp(v, -1.0f - out_r[s], 1.0f - out_r[s]);
    }
  } else click_.left = 0;
  if (preview_.s || preview_.last_l != 0 || preview_.last_r != 0) {  // BROWSE, the same way
    auto& p = preview_;
    p.level += (preview_level - p.level) * 0.2f;
    const size_t frames = p.s ? p.s->frames() : 0, fade = std::min<size_t>(static_cast<size_t>(dsp::kSr * 0.1f), frames / 4 + 1);
    for (int s = 0; s < n; ++s) {
      if (p.waiting && std::floor(click_from + static_cast<double>(s + 1) * beats / n) > std::floor(click_from + static_cast<double>(s) * beats / n)) p.waiting = false;
      float l = p.last_l *= 0.97f, r = p.last_r *= 0.97f;
      if (!p.waiting && p.at < frames) {
        const float vol = p.level * std::min(1.0f, static_cast<float>(frames - p.at) / static_cast<float>(fade));
        l += p.s->l[p.at] * vol; r += p.s->r[p.at] * vol; ++p.at;
      }
      if (std::fabs(p.last_l) + std::fabs(p.last_r) < 1e-4f) p.last_l = p.last_r = 0;
      out_l[s] += std::clamp(l, -1.0f - out_l[s], 1.0f - out_l[s]);
      out_r[s] += std::clamp(r, -1.0f - out_r[s], 1.0f - out_r[s]);
    }
  }
  float used = std::chrono::duration<float>(std::chrono::steady_clock::now() - t_start).count();
  float period = static_cast<float>(n) / kSr;
  if (used / period > slowest.share) {
    int lent = 0;
    for (const auto& tr : tracks_) for (const auto& ln : tr.lent) lent += ln.d != nullptr;
    slowest = {used / period, beat_, playing_scene_ + 1, notes_now_.load(), lent, scene_was != playing_scene_};
  }
  load_.store(load_.load() * 0.95f + 0.05f * used / period);
  const float share = used / period;
  tally.sum += static_cast<double>(share); ++tally.periods; tally.worst = std::max(tally.worst, share); tally.over += share > 1.0f;
}

dsp::SamplePtr Engine::preview(dsp::SamplePtr s) {
  auto& p = preview_;
  if (p.s && p.at > 0 && p.at < p.s->frames()) { p.last_l += p.s->l[p.at - 1] * p.level; p.last_r += p.s->r[p.at - 1] * p.level; }
  std::swap(p.s, s);
  p.at = 0;
  p.level = preview_level;
  p.waiting = p.s && playing_;
  return s;
}
Pattern Engine::fresh_pattern() const { Pattern p; p.length = static_cast<int>(std::lround(bar() / static_cast<double>(p.step_beats()))); return p; }

void Engine::set_meter(int m) {
  m = std::clamp(m, 0, static_cast<int>(kMeters.size()) - 1);
  if (m == meter_) return;
  const double was = bar();
  meter_ = m;
  for (auto& tr : tracks_) {
    auto& p = tr.pattern;
    if (tr.open || has_steps(tr) || std::fabs(static_cast<double>(p.length) * static_cast<double>(p.step_beats()) - was) > 1e-6) continue;
    p.length = std::clamp(static_cast<int>(std::lround(bar() / static_cast<double>(p.step_beats()))), 1, kSteps);
  }
  if (playing_) top_ = std::floor((beat_ + 1e-9) / bar()) * bar();
}

// A click on each beat, higher on the bar, into a buffer of its own.
void Click::run(double beat, double samples_per_beat, float level, const Meter& meter, int n) {
  const auto per = static_cast<int64_t>(std::lround(meter.beats / meter.click));
  beat /= meter.click; samples_per_beat *= meter.click;
  for (int s = 0; s < n; ++s) {
    const double b0 = beat + static_cast<double>(s) / samples_per_beat, b1 = beat + static_cast<double>(s + 1) / samples_per_beat;
    if (std::floor(b1) > std::floor(b0) || (s == 0 && b0 == 0.0)) {
      const auto k = static_cast<int64_t>(std::floor(b1));
      left = kLength;
      const auto in = static_cast<int>(((k % per) + per) % per);
      hz = in == 0 ? 1500.0f : in == meter.groups[1] || in == meter.groups[2] ? 1200.0f : 1000.0f;
      phase = 0;
    }
    float v = 0;
    if (left > 0) {
      const float env = static_cast<float>(left) / static_cast<float>(kLength);
      v = std::sin(phase) * env * env * level * 0.6f;
      phase += dsp::kTwoPi * hz / kSr;
      --left;
    }
    out[static_cast<size_t>(s)] = v;
  }
}

void Engine::flex(int mode) {
  mode = std::clamp(mode, 0, kFlexCount - 1);
  if (mode == flex_) return;
  flex_ = mode;
  flex_at_ = static_cast<double>(flex_w_);  // where it took hold, in the main output's history
  flex_read_ = 0;
  flex_speed_ = 1;
}

}  // namespace magpie::engine
