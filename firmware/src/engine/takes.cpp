// Recording: notes and knobs into steps, keeping what was only played, RECALL, and the whole mix to a file.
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

/* ---------------------------------------------------------------- live recording */

bool Engine::has_steps(const Track& tr) const {
  for (const auto& row : tr.pattern.rows) for (const auto& s : row) if (s.on) return true;
  return false;
}

// AUTO: a drum pattern goes round so hits can be piled up on it; anything else runs on until
// it's stopped. A length I set myself is always kept to.
bool Engine::runs_on(int t) const {
  const auto& tr = track(t);
  if (!sequenced(tr.source()) || has_steps(tr) || rec_length == kRecLoop) return false;
  return rec_length == kRecPlayed || (tr.source()->id() != "strike" && tr.pattern.length == kPageSteps);
}

void Engine::grow_take(Track& tr, int64_t k) {  // long enough to hold step k, in whole bars
  const auto per = static_cast<int64_t>(std::lround(bar() / static_cast<double>(tr.pattern.step_beats())));
  const int64_t need = (std::max<int64_t>(k, 0) / per + 1) * per;
  if (need > kSteps) { tr.pattern.length = static_cast<int>(kSteps / per * per); tr.open = false; return; }  // full: it goes round from here
  tr.pattern.length = std::max(tr.pattern.length, static_cast<int>(need));
}

void Engine::end_take(int t) {
  auto& tr = track(t);
  for (auto& r : rec_open_) if (r.t == t) record_release(t, r.note);
  if (!tr.open) return;
  tr.open = false;
  auto& pat = tr.pattern;
  if (!has_steps(tr)) { pat.length = tr.take_was; return; }
  const int per = static_cast<int>(std::lround(bar() / static_cast<double>(pat.step_beats())));
  const double played = std::max(1.0, std::ceil((tr.take_last - 0.5) / bar()));  // let go just after the bar line doesn't make another bar
  int bars = 1, last = 0;
  while (bars < played) bars *= 2;
  for (const auto& row : pat.rows) for (int s = 0; s < kSteps; ++s) if (row[static_cast<size_t>(s)].on) last = std::max(last, s);
  while (bars * per <= last) bars *= 2;
  // Over a form that isn't 4, 8 or 16 bars, a blues for one, the take is as long as the form
  double form = 0;
  for (int o = 0; o < kTracks; ++o) if (o != t && has_steps(tracks_[static_cast<size_t>(o)])) { const auto& p = tracks_[static_cast<size_t>(o)].pattern; form = std::max(form, static_cast<double>(p.length) * static_cast<double>(p.step_beats())); }
  const double form_bars = form / bar();
  if (form_bars < bars && form_bars > bars / 2 && form_bars >= played && form_bars * per > last && std::fabs(form_bars - std::round(form_bars)) < 1e-6) bars = static_cast<int>(std::lround(form_bars));
  pat.length = std::min(bars * per, kSteps / per * per);
}

/* ---------------------------------------------------------------- capture */

void Engine::capture_forget() { cap_.notes.clear(); cap_.press.clear(); cap_.t = -1; ++cap_.changes; }

void Engine::capture_note(int t, int note, float vel) {
  if (!playing_ || preroll_ > 0 || !sequenced(track(t).source()) || t != focus) return;
  if (cap_.t != t) capture_forget();
  if (!cap_.notes.empty()) {  // two bars of nothing: this is another idea
    const auto& last = cap_.notes.back();
    if (!capture_held() && beat_ - std::max(last.on, last.off) > 2 * bar()) capture_forget();
  }
  if (cap_.notes.size() >= kCapNotes) {  // the oldest half goes
    const size_t gone = kCapNotes / 2;
    cap_.notes.erase(cap_.notes.begin(), cap_.notes.begin() + static_cast<std::ptrdiff_t>(gone));
    std::erase_if(cap_.press, [&](const CapPress& x) { return x.which < gone; });
    for (auto& x : cap_.press) x.which -= gone;
  }
  cap_.t = t;
  cap_.notes.push_back({note, vel, beat_, -1});
  ++cap_.changes;
}

void Engine::capture_off(int t, int note) {
  if (cap_.t != t) return;
  for (auto& n : cap_.notes) if (n.note == note && n.off < 0) { n.off = std::max(beat_, n.on); ++cap_.changes; }
}

int Engine::capture(int t) {
  if (cap_.t != t || cap_.notes.empty()) return 0;
  auto& tr = track(t);
  if (tr.open) end_take(t);
  const double beat = beat_, pre = preroll_;
  const bool was_playing = playing_, was_rec = seq_rec;
  for (auto& n : cap_.notes) if (n.off < 0) n.off = std::max(n.on, beat);  // still held: until now
  // A track with steps takes the last time round. One without takes all of it, and gets as long as it needs.
  const bool all = runs_on(t);
  const double sd = static_cast<double>(tr.pattern.step_beats());
  const double from = cap_.notes.back().on - (all ? kSteps : std::clamp(tr.pattern.length, 1, kSteps)) * sd + sd * 0.5;
  struct Event { double at; int kind; size_t which; float p; };  // 0 released, 1 played, 2 pressed harder or softer
  std::vector<Event> events;
  int count = 0;
  for (size_t i = 0; i < cap_.notes.size(); ++i) {
    const auto& n = cap_.notes[i];
    if (n.on <= from) continue;
    events.push_back({n.on, 1, i, n.vel}); events.push_back({std::max(n.off, n.on + 1e-6), 0, i, 0});
    ++count;
  }
  for (const auto& x : cap_.press) if (cap_.notes[x.which].on > from) events.push_back({x.at, 2, x.which, x.p});
  std::stable_sort(events.begin(), events.end(), [](const Event& a, const Event& b) { return a.at < b.at; });
  playing_ = seq_rec = true; preroll_ = 0;
  rec_k_[static_cast<size_t>(t)] = -1;
  for (const auto& e : events) {  // played again into the recorder, each at its own time
    beat_ = e.at;
    const auto& n = cap_.notes[e.which];
    if (e.kind == 1) record_note(t, n.note, n.vel);
    else if (e.kind == 0) record_release(t, n.note);
    else for (auto& r : rec_open_) if (r.t == t && r.note == n.note) { hold_press(r); r.p = static_cast<uint8_t>(std::lround(std::clamp(e.p, 0.0f, 1.0f) * 255)); }
  }
  end_take(t);
  beat_ = beat; preroll_ = pre; playing_ = was_playing; seq_rec = was_rec;
  rec_k_[static_cast<size_t>(t)] = -1;
  tr.skip.fill(-1);
  capture_forget();
  return count;
}

void Engine::record_note(int t, int note, float vel) {
  if (!seq_rec) capture_note(t, note, vel);
  if (!seq_rec || !playing_ || preroll_ > 0.5) return;
  auto& tr = track(t);
  auto* src = tr.source();
  if (!sequenced(src)) return;
  auto& pat = tr.pattern;
  if (!tr.open && runs_on(t)) {
    // It begins at the bar this note is in, or further back so that it lines up with the
    // longest loop already going: PLAY starts them all together.
    double longest = tr.tape.empty() ? bar() : tr.tape.beats;
    for (const auto& o : tracks_) {
      if (&o == &tr) continue;
      if (sequenced(o.source()) && (has_steps(o) || o.gen.on())) longest = std::max(longest, static_cast<double>(o.pattern.length * o.pattern.step_beats()));
      if (!o.tape.empty() && o.tape.on) longest = std::max(longest, o.tape.beats);
    }
    longest = bars_for(longest, bar()) * bar();
    tr.from = top_ + std::floor((beat_ - top_ + 0.5) / longest) * longest;
    tr.take_was = pat.length;
    tr.open = true; tr.take_last = 0;
    tr.lock_k = -1; tr.skip.fill(-1);
    rec_k_[static_cast<size_t>(t)] = -1;
    pat.length = 1;
    grow_take(tr, 0);
  }
  const double pos = (beat_ - tr.from) / static_cast<double>(pat.step_beats());
  const auto k = std::max<int64_t>(0, std::llround(pos));  // nearest step
  if (tr.open) { grow_take(tr, k); tr.take_last = std::max(tr.take_last, beat_ - tr.from); }
  const int len = std::clamp(pat.length, 1, kSteps);
  const int nudge = rec_quantize ? 0 : std::clamp(static_cast<int>(std::lround((pos - static_cast<double>(k)) * 24.0)), -12, 12);  // REC QUANTIZE off: keep the timing
  const int idx = static_cast<int>(k % len);
  const bool strike = src->id() == "strike";
  const int row = strike ? (note % 8) : 0;
  auto& st = pat.rows[static_cast<size_t>(row)][static_cast<size_t>(idx)];
  const bool same_step = rec_k_[static_cast<size_t>(t)] == k && st.on && !strike;
  if (same_step) {  // more notes on the step this pass: build a chord
    bool have = st.note == note;
    for (int c : st.chord) have |= c == note;
    if (!have) for (auto& c : st.chord) if (c == kNoNote) { c = note; st.shape = kChordRec; break; }
  } else {
    st = Step{};
    st.on = true;
    st.note = strike ? 0 : note;
    st.accent = strike && note >= 8;
    st.vel = vel;
    st.micro = nudge;
  }
  rec_k_[static_cast<size_t>(t)] = k;
  tr.skip[static_cast<size_t>(row)] = k;  // the sequencer hasn't got there yet when I play early: don't sound it twice
  for (auto& r : rec_open_) if (r.t < 0) { r.t = t; r.note = note; r.row = row; r.step = idx; r.start = beat_; r.n = 0; r.p = 0; break; }
}

void Engine::record_release(int t, int note) {
  for (auto& r : rec_open_) {
    if (r.t != t || r.note != note) continue;
    auto& tr = track(t);
    auto& pat = tr.pattern;
    hold_press(r);
    if (tr.open) tr.take_last = std::max(tr.take_last, beat_ - tr.from);
    const double held = (beat_ - r.start) / static_cast<double>(pat.step_beats());  // in steps
    auto& st = pat.rows[static_cast<size_t>(r.row)][static_cast<size_t>(r.step)];
    int best = 0;
    for (int g = 0; g < kGateCount; ++g) if (std::fabs(static_cast<double>(kGates[g]) - held) < std::fabs(static_cast<double>(kGates[best]) - held)) best = g;
    if (st.on) {
      st.gate = best; st.span = 0;
      // how it was leaned on, across the length the step will play
      uint8_t most = 0;
      for (int i = 0; i < r.n; ++i) most = std::max(most, r.press[static_cast<size_t>(i)]);
      if (most >= 8 && st.lean == 0) {
        for (int i = 0; i < kLeanPoints; ++i) {
          const int at = static_cast<int>(static_cast<float>(i) / (kLeanPoints - 1) * kGates[best] * kLeanRes);
          st.curve[static_cast<size_t>(i)] = r.press[static_cast<size_t>(std::clamp(at, 0, r.n - 1))];
        }
        st.lean = 100; st.lean_shape = 0;
      }
    }
    r.t = -1;
  }
}

void Engine::record_lock(int t, int pos, int param, int voice, float value) {
  if (!seq_rec || !playing_) return;
  auto& tr = track(t);
  if (!sequenced(tr.source())) return;
  int idx = track_step(t);
  if (idx < 0) return;
  tr.pattern.set_lock(idx, pos, param, voice, value);
}

bool Engine::take_recall(std::vector<float>& l, std::vector<float>& r) const {
  const size_t len = recall_full_ ? recall_l_.size() : recall_w_;
  const size_t start = recall_full_ ? recall_w_ : 0;
  size_t first = len;
  for (size_t i = 0; i < len; ++i) {  // trim the silence before the first sound
    const size_t k = (start + i) % recall_l_.size();
    if (std::fabs(recall_l_[k]) > 0.001f || std::fabs(recall_r_[k]) > 0.001f) { first = i; break; }
  }
  if (first >= len) return false;
  l.clear(); r.clear();
  l.reserve(len - first); r.reserve(len - first);
  for (size_t i = first; i < len; ++i) { const size_t k = (start + i) % recall_l_.size(); l.push_back(recall_l_[k]); r.push_back(recall_r_[k]); }
  return true;
}

void Engine::start_main_record(size_t max_frames) {
  rec_l_.clear(); rec_r_.clear();
  rec_l_.reserve(max_frames); rec_r_.reserve(max_frames);
  main_full_ = false;
  main_rec_ = true;
}

void Engine::stop_main_record(std::vector<float>& l, std::vector<float>& r) {
  main_rec_ = main_full_ = false;
  l.swap(rec_l_); r.swap(rec_r_);
  rec_l_ = {}; rec_r_ = {};
}

}  // namespace magpie::engine
