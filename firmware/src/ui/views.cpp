// Every screen's pads, picture, lights and HELP text.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>

#include "dsp/sources.hpp"
#include "engine/files.hpp"
#include "dsp/scales.hpp"
#include "ui/app.hpp"
#include "ui/palette.hpp"

namespace magpie {

using surface::Button;
using surface::Level;

namespace {
constexpr const char* kGlyph[5] = {"1", "2", "3", "4", "LEAN"};  // tracks and modulators go by number
// What a meter shows: 60 dB, so a quiet track still moves it
float loudness(float peak) { return peak < 0.001f ? 0.0f : std::clamp(1.0f + std::log10(peak) / 3.0f, 0.0f, 1.0f); }
constexpr uint32_t kWhite = 0xF2F0EA;
constexpr const char* kDivs[] = {"1/64", "1/32", "1/16T", "1/16", "1/8T", "1/8", "3/16", "1/4", "3/8", "1/2", "1/1", "2/1", "4/1"};
constexpr const char* kLeanTimes[] = {"0.1S", "0.15S", "0.25S", "0.35S", "0.5S", "0.75S", "1S", "1.5S", "2S", "3S", "4S", "6S", "8S"};
constexpr const char* kModTypes[] = {"WAVE", "RANDOM", "FOLLOW", "ADSR", "SEQ", "LEAN", "FADER"};
constexpr const char* kShapes[] = {"SIN", "TRI", "SAW", "SQR"};
constexpr const char* kNotes[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};

screen::Cell cell(std::string label, std::string value, float bar = -1) { return {std::move(label), std::move(value), bar}; }
std::string db(float v) { char b[16]; if (v <= -59.5f) return "-INF"; std::snprintf(b, sizeof b, "%.1f", static_cast<double>(v)); return b; }
std::string pct(float v) { return std::to_string(static_cast<int>(std::lround(v * 100))); }
screen::Cell in_db(screen::Cell c) { c.unit = "dB"; return c; }
std::string bip(float v) { char b[16]; std::snprintf(b, sizeof b, "%+d", static_cast<int>(std::lround(v * 100))); return b; }
bool is_tuned(const dsp::Device* s) { return s && s->tuning() >= 0 && !s->counts_pieces(); }
bool runs_free(const dsp::Device* s) { return s && (s->id() == "stream" || s->id() == "looper"); }  // their pads are 16 slices
}  // namespace

/* ---------------------------------------------------------------- pads, per screen */

int App::keys_note(int p) const {
  const auto* s = e_.track(t_).source();
  if (!s) return 0;
  if (s->id() == "strike") return p <= 8 ? p - 1 : p - 9 + 8;
  if (s->slices()) return p - 1 + 16 * keys_oct_;  // the pieces in order, and OCTAVE is the next sixteen
  const int scale = e_.track(t_).scale_now();
  if (is_tuned(s)) return dsp::scale_note(scale, s->tuning(), p - 1) + keys_oct_ * dsp::degrees_per_period(s->tuning());
  return 60 + keys_oct_ * 12 + dsp::scale_note(scale, -1, p - 1);
}

std::string App::note_name(int note) const {
  const auto* s = e_.track(t_).source();
  if (!s) return "";
  if (const int n = s->slices()) return s->id() == "mosaic" ? "PAD " + std::to_string(((note % 16) + 16) % 16 + 1) : "PIECE " + std::to_string(((note % n) + n) % n + 1);
  int midi = note;
  if (is_tuned(s)) {
    if (dsp::degrees_per_period(s->tuning()) != 12 || s->tuning() == 11) return (note > 0 ? "+" : "") + std::to_string(note);
    const auto& sp = s->spec();
    const int ri = params::param_index(sp, "ROOT"), oi = params::param_index(sp, "OCTAVE");
    midi = 48 + note + (ri >= 0 ? params::to_index(sp.params[ri], s->get(ri)) : 0) + (oi >= 0 ? 12 * static_cast<int>(std::lround(params::to_real(sp.params[oi], s->get(oi)))) : 0);
  }
  return std::string(kNotes[((midi % 12) + 12) % 12]) + std::to_string((midi + 1200) / 12 - 101);
}

void App::set_scale(int i) {  // engine lock held
  auto& tr = e_.track(t_);
  i = std::clamp(i, 0, dsp::kScaleCount - 1);
  if (i == tr.scale) return;
  tr.scale = i;
  touched_ = true;
  say(std::string(dsp::scale(i).name) + " · " + dsp::scale_text(i), 1500);
}

// 16 LEVELS on LOOPER and STREAM. They play all the time, so a pad doesn't start a note: it
// moves the loop to that pitch (or that loudness), and it stays there until the next pad.
// Speed and pitch move together, as on tape. Pad 8 is as it was; turning 16 LEVELS off is too.
void App::loop_level(int p) {
  auto* s = e_.track(t_).source();
  auto& was = loop_was_[static_cast<size_t>(t_)];
  const int sp = params::param_index(s->spec(), "SPEED"), lv = params::param_index(s->spec(), "LEVEL"), hc = params::param_index(s->spec(), "HIGH CUT");
  if (sp < 0 || lv < 0 || hc < 0) return;
  if (was.d != s) was = LoopWas{s, s->get(sp), s->get(lv), s->get(hc), 0};
  was.pad = p;
  char b[32];
  if (levels_type_ == 1) {
    const float db = params::to_real(s->spec().params[lv], was.level) + 20.0f * std::log10(static_cast<float>(p) / 16.0f);
    s->set(lv, params::to_norm(s->spec().params[lv], db));
    std::snprintf(b, sizeof b, "LEVEL %d/16", p);
  } else if (levels_type_ == 3) {
    s->set(hc, was.cut * static_cast<float>(p - 1) / 15.0f);
    std::snprintf(b, sizeof b, "FILTER %d/16", p);
  } else {
    const int from = p - 8;
    const int semis = levels_type_ == 2 ? from : 12 * keys_oct_ + dsp::scale_note(e_.track(t_).scale_now(), -1, from);
    const float speed = params::to_real(s->spec().params[sp], was.speed) * std::exp2(static_cast<float>(semis) / 12.0f);
    s->set(sp, params::to_norm(s->spec().params[sp], speed));
    std::snprintf(b, sizeof b, semis ? "%+d SEMITONES" : "AS IT WAS", semis);
  }
  last_key_text_ = b;
}
void App::end_loop_levels() {  // engine lock held
  end_tuned();
  for (int t = 0; t < engine::kTracks; ++t) {
    auto& was = loop_was_[static_cast<size_t>(t)];
    auto* s = e_.track(t).source();
    if (was.d && was.d == s) {
      s->set(params::param_index(s->spec(), "SPEED"), was.speed);
      s->set(params::param_index(s->spec(), "LEVEL"), was.level);
      s->set(params::param_index(s->spec(), "HIGH CUT"), was.cut);
    }
    was = LoopWas{};
  }
}

// SOUND: the pads play the focused track. STRIKE: voices 1-8, accented on 9-16.
// Synths: degrees of their tuning. SAMPLER: a minor scale, or slices when CHOP is lit.
// STREAM and LOOPER: 16 slices, each a jump of the playhead.
void App::sound_pad(int p, bool down, float vel) {
  auto g = e_.lock();
  auto* s = e_.track(t_).source();
  if (!s) return;
  if (s->id() == "empty") { if (down) { pos_ = 0; open_list(ListState::Mode::Source); } return; }  // an empty track: a pad picks its sound
  const auto i = static_cast<size_t>(p - 1);
  const bool chopped = chop_ && (s->id() == "sampler" || s->id() == "stretch");
  if (!down && runs_free(s) && levels_) { held_notes_[i] = -9999; return; }
  const bool jumps = runs_free(s) || (chopped && (s->id() == "stretch" || !chop_gate_));  // nothing to release
  if (!down) {
    if (held_notes_[i] != -9999 && !jumps) { e_.note_off(t_, held_notes_[i]); e_.record_release(t_, held_notes_[i]); }
    if (held_notes_[i] != -9999 && jumps) e_.finger_up(t_, held_notes_[i]);
    held_notes_[i] = -9999;
    return;
  }
  if (held_notes_[i] != -9999 && !jumps) { e_.note_off(t_, held_notes_[i]); e_.record_release(t_, held_notes_[i]); held_notes_[i] = -9999; }  // down again and it never came up: the panel lost a release, and that note would go on for ever
  {
    bool solo = false;
    for (int k = 0; k < engine::kTracks; ++k) solo |= e_.track(k).mix.solo;
    const auto& mx = e_.track(t_).mix;
    if (mx.mute || (solo && !mx.solo)) say("TRACK " + std::to_string(t_ + 1) + (mx.mute ? " IS MUTED" + std::string(e_.scene_stored(e_.playing_scene()) ? " IN THIS SCENE" : "") + " · MUTE, THEN PAD " + std::to_string(t_ + 1) : " IS SILENT: ANOTHER TRACK IS SOLO"), 1600);
  }
  if (runs_free(s) && levels_) { loop_level(p); held_notes_[i] = p - 1; held_vel_[i] = vel; return; }
  if (runs_free(s) || chopped) {
    const int n = runs_free(s) ? 16 : chop_n_;
    if (p > n) return;
    const int si = params::param_index(s->spec(), "START");
    if (si >= 0) s->set(si, static_cast<float>(p - 1) / static_cast<float>(n));
    if (s->id() == "stretch") s->action(3, true, vel);
    int note = p - 1;
    if (s->id() == "sampler") { note = 60; e_.note_on(t_, note, vel); }
    last_key_text_ = "SLICE " + std::to_string(p) + "/" + std::to_string(n);
    held_notes_[i] = note; held_vel_[i] = vel;
    return;
  }
  int note = keys_note(p);
  if (levels_ && levels_type_ > 0 && s->id() != "strike") {  // 16 LEVELS VELOCITY, TUNE or FILTER: one note, sixteen ways
    const int base = last_key_note_ != -9999 && last_key_note_ != engine::kNoNote ? last_key_note_ : keys_note(1);
    if (levels_type_ == 3) { filter_hit(p, base, vel); held_notes_[i] = base; held_vel_[i] = vel; return; }
    if (levels_type_ == 1) end_tuned();  // FILTER's last pad doesn't stay for these
    if (levels_type_ == 2 && s->counts_pieces()) { tune_hit(p - 9, base, vel); held_notes_[i] = base; held_vel_[i] = vel; return; }  // note + 1 is the next piece
    if (levels_type_ == 1) { note = base; vel = static_cast<float>(p) / 16.0f; }
    else note = base + (p - 9);
    play_note(note, vel);
    held_notes_[i] = note; held_vel_[i] = vel;
    last_key_text_ = levels_type_ == 1 ? "VELOCITY " + std::to_string(static_cast<int>(vel * 127)) : "TUNE " + std::string(p - 9 >= 0 ? "+" : "") + std::to_string(p - 9);
    return;
  }
  if (levels_ && levels_type_ >= 2 && s->id() == "strike") {  // the last drum at sixteen pitches, or sixteen brightnesses
    const int drum = last_key_note_ != -9999 && last_key_note_ != engine::kNoNote ? ((last_key_note_ % 8) + 8) % 8 : 0;
    if (levels_type_ == 3) filter_hit(p, drum, vel); else tune_hit(p - 9, drum, vel);
    held_notes_[i] = drum; held_vel_[i] = vel;
    return;
  }
  end_tuned();
  if (levels_ && levels_type_ == 1 && s->id() == "strike") {  // STRIKE: the last voice at sixteen velocities
    const int voice = last_key_note_ != -9999 && last_key_note_ != engine::kNoNote ? ((last_key_note_ % 8) + 8) % 8 : 0;
    note = voice; vel = static_cast<float>(p) / 16.0f;
    play_note(note, vel);
    held_notes_[i] = note; held_vel_[i] = vel;
    last_key_text_ = std::string(params::kStrikeVoices[voice].name) + " · VELOCITY " + std::to_string(static_cast<int>(vel * 127));
    return;
  }
  play_note(note, vel);  // SEQ RECORD while playing: written to the nearest step
  remember_note(p - 1, note);
  held_notes_[i] = note; held_vel_[i] = vel;
  last_key_note_ = note;
  if (s->id() == "strike") last_key_text_ = std::to_string(note % 8 + 1) + " " + params::kStrikeVoices[note % 8].name + (note >= 8 ? " ACC" : "");
  else if (is_tuned(s)) {
    const int per = dsp::degrees_per_period(s->tuning()), deg = ((note % per) + per) % per;
    last_key_text_ = (per == 12 ? note_name(note) : "DEGREE " + std::to_string(deg)) + " · " + params::kTuningShort[s->tuning()];
  } else last_key_text_ = note_name(note);
}

// TUNE on a drum or a piece of a loop. Its notes count drums and pieces, so what moves is the setting: TUNE or PITCH.
// It goes back at the next hit that isn't one of these, and a step it's recorded on keeps it for itself.
void App::tune_hit(int semis, int note, float vel) {  // engine lock held
  auto* s = e_.track(t_).source();
  auto* st = dynamic_cast<dsp::Strike*>(s);
  if (st) st->select(note);
  const int k = params::param_index(s->spec(), st ? "TUNE" : "PITCH"), voice = st ? note : -1;
  if (k < 0) { play_note(note, vel); return; }
  const auto& p = s->spec().params[k];
  const float from = tuned_.d == s && tuned_.param == k && tuned_.voice == voice ? tuned_.was : s->get(k);
  level_hit(k, voice, semis ? params::to_norm(p, std::clamp(params::to_real(p, from) + static_cast<float>(semis), p.lo, p.hi)) : from, note, vel);
  last_key_text_ = (st ? std::string(params::kStrikeVoices[note].name) : "PIECE " + std::to_string(note + 1)) + " · TUNE " + (semis >= 0 ? "+" : "") + std::to_string(semis);
}
// FILTER: the same note at sixteen brightnesses. It's the sound's own HIGH CUT, which every engine has. Pad 16 is where
// it's set now, and each one down closes it further.
void App::filter_hit(int p, int note, float vel) {  // engine lock held
  auto* s = e_.track(t_).source();
  auto* st = dynamic_cast<dsp::Strike*>(s);
  if (st) st->select(note);
  const int k = params::param_index(s->spec(), "HIGH CUT"), voice = st ? note : -1;
  if (k < 0) { play_note(note, vel); last_key_text_ = "NO FILTER ON THIS SOUND"; return; }
  const float from = tuned_.d == s && tuned_.param == k && tuned_.voice == voice ? tuned_.was : s->get(k);
  level_hit(k, voice, from * static_cast<float>(p - 1) / 15.0f, note, vel);
  last_key_text_ = (st ? std::string(params::kStrikeVoices[note].name) + " · " : "") + "FILTER " + std::to_string(p) + "/16 · " + s->text(k);
}
void App::level_hit(int param, int voice, float to, int note, float vel) {  // engine lock held
  auto* s = e_.track(t_).source();
  auto* st = dynamic_cast<dsp::Strike*>(s);
  if (tuned_.d != s || tuned_.param != param || tuned_.voice != voice) { end_tuned(); if (st) st->select(voice); tuned_ = Tuned{s, param, voice, s->get(param), s->get(param)}; }
  tuned_.now = to;
  s->set(param, to);
  play_note(note, vel);
  if (const int at = e_.recorded_step(t_, note); at >= 0 && to != tuned_.was) e_.track(t_).pattern.set_lock(at, 0, param, voice, to);
}
void App::end_tuned() {  // engine lock held
  if (!tuned_.d) return;
  for (int t = 0; t < engine::kTracks; ++t)
    if (auto* s = e_.track(t).source(); s == tuned_.d) {  // it may have been swapped for another since
      auto* st = dynamic_cast<dsp::Strike*>(s);
      const int sel = st ? st->selected() : 0;
      if (st) st->select(tuned_.voice);
      s->set(tuned_.param, tuned_.was);
      if (st) st->select(sel);
    }
  tuned_ = Tuned{};
}

// EFFECTS with KNOB FX held: pads 1-12 are the chain (pad 1 is the engine), 13-16 the modulators.
void App::effects_pad(int p, bool down) {
  auto g = e_.lock();
  auto& tr = e_.track(t_);
  if (p >= 13) {  // a modulator: tap to edit it, hold it and turn a knob to map it
    const int m = p - 13;
    if (down) {
      mod_held_ = m; mod_sel_ = m; mod_edit_ = true;
      if (tr.mods[static_cast<size_t>(m)].type != engine::Modulator::Seq) mod_steps_ = false;
      for (auto& k : knob_) k = Pickup{};
      say(std::string("MOD ") + kGlyph[m] + " · HOLD IT AND TURN A KNOB TO MAP", 900);
    } else if (mod_held_ == m) {
      mod_held_ = -1;
      for (auto& k : knob_) k = Pickup{};
    }
    return;
  }
  const int pos = p - 1;
  if (!down) { if (slot_held_ == pos) slot_held_ = -1; return; }
  if (slot_held_ >= static_cast<int>(tr.lane.size())) slot_held_ = -1;  // an empty slot, or one that has gone since
  if (slot_held_ >= 0 && slot_held_ != pos && !erase_) {  // hold one slot, tap another: move it there
    const int from = slot_held_, n = static_cast<int>(tr.lane.size());
    if (from == 0 || pos == 0) { say("THE ENGINE STAYS FIRST"); return; }
    const int to = std::min(pos, n - 1);
    int cur = from;
    while (cur != to) { const int dir = to > cur ? 1 : -1; if (!e_.move(t_, cur, dir)) break; cur += dir; }
    pos_ = cur; slot_held_ = cur; slot_moved_ = true;
    say(std::string(tr.lane[static_cast<size_t>(cur)]->spec().name) + " → " + std::to_string(cur + 1), 900);
    return;
  }
  slot_held_ = pos < static_cast<int>(tr.lane.size()) ? pos : -1; slot_moved_ = false;
  effects_slot(pos);
}

void App::scene_pad(int p, bool down) {
  if (!down) return;
  auto g = e_.lock();
  int s = scene_bank_ * 16 + p - 1;
  if (erase_) { erase_scene(s); return; }
  if (chain_) { song_add(s); return; }
  scene_cur_ = s;
  if (e_.scene_stored(s)) go_to_scene(s);
  else if (!locked_[static_cast<size_t>(s)]) { back_scene_ = -1; e_.store_scene(s); say("STORED SCENE " + std::to_string(s + 1)); }
}

// PERFORM: pads 1-12 are macros (pressure sets them), 13-16 the engine's actions.
void App::perform_pad(int p, bool down, float vel) {
  auto g = e_.lock();
  if (flex_page_) {  // FLEX BEAT: pads 1-8 hold a mode on the main output while held
    if (p > 8) return;
    if (down) { flex_sel_ = p; e_.flex(p); say(std::string("FLEX ") + engine::kFlexNames[p], 600); }
    else if (e_.flex_mode() == p) e_.flex(engine::Engine::kFlexOff);
    return;
  }
  if (p >= 13) {
    auto* s = e_.track(t_).source();
    if (s && p == 16 && runs_free(s)) { if (down) looper_or_stream_rec(s, g); return; }
    if (s && std::string(s->action_label(p - 13)) != "—") s->action(p - 13, down, vel);
    return;
  }
  const int m = p - 1;
  macro_sel_ = m;
  auto& mc = e_.macros()[static_cast<size_t>(m)];
  if (down) mc.value = latch_ ? (mc.value > 0 ? 0.0f : vel) : vel;
  else if (!latch_) mc.value = 0;
}

// MIX: pads 1-4 mute, 5-8 solo, 9-12 monitor the input, one per track.
void App::mix_pad(int p, bool down) {
  if (!down || p > 12) return;
  auto g = e_.lock();
  const int t = (p - 1) % 4;
  auto& mx = e_.track(t).mix;
  if (p <= 4) { mx.mute = !mx.mute; say("TRACK " + std::to_string(t + 1) + (mx.mute ? " MUTED" : " ON"), 700); }
  else if (p <= 8) { mx.solo = !mx.solo; say("TRACK " + std::to_string(t + 1) + (mx.solo ? " SOLO" : " SOLO OFF"), 700); }
  else { mx.monitor = !mx.monitor; say("TRACK " + std::to_string(t + 1) + (mx.monitor ? " MONITORS THE INPUT" : " MONITOR OFF"), 700); }
}

// RECORD: tap a track's pad to record into it, tap again to stop. A track that
// isn't a LOOPER or STREAM becomes a LOOPER for the take.
void App::record_pad(int p, bool down) {
  if (!down || p > 4) return;
  auto g = e_.lock();
  const int t = p - 1;
  auto* s = e_.track(t).source();
  if (t_ != t) { last_key_note_ = engine::kNoNote; t_ = t; }
  if (s && s->recording()) { looper_or_stream_rec(s, g); return; }
  if (!runs_free(s) && s && s->id() != "empty" && !(replace_ask_ == t && now_ - replace_at_ < 4000)) {  // never swap a sound out without asking
    replace_ask_ = t; replace_at_ = now_;
    say("THIS SWAPS " + std::string(s->spec().name) + " FOR A LOOPER · AGAIN IF YOU MEAN IT", 3000);
    return;
  }
  replace_ask_ = -1;
  if (!runs_free(s)) {
    if (!e_.replace(t, 0, "looper")) { say("NOT ENOUGH DSP FOR A LOOPER"); return; }
    s = e_.track(t).source();
    say("TRACK " + std::to_string(t + 1) + " IS NOW A LOOPER", 1200);
  }
  if (rec_src_ == t + 1) { say("A TRACK CAN'T RECORD ITSELF"); return; }
  e_.track(t).rec_from = rec_src_;
  looper_or_stream_rec(s, g);
}

void App::shift_pad(int p) {
  auto g = e_.lock();
  auto* s = e_.track(t_).source();
  switch (p) {
    case 1: full_level_ = !full_level_; say(full_level_ ? "FULL LEVEL ON" : "FULL LEVEL OFF"); break;
    case 2: case 3: case 6: case 7: case 10: case 14: g.unlock(); sequence_job(p); break;
    case 4: count_in_ = !count_in_; say(count_in_ ? "COUNT-IN ON" : "COUNT-IN OFF"); break;
    case 5:  // the compressor is on the whole mix's first page
      g.unlock();
      if (view_ != View::Mix) set_view(View::Mix);
      mix_page_ = 1; list_ = ListState{};
      for (auto& k : knob_) k = Pickup{};
      say("COMPRESSOR · K2 TURNS IT UP", 1400);
      break;
    case 8: g.unlock(); open_settings(Page::Midi); break;
    case 9: {  // FADER: the list of its jobs, on this screen's line
      const int here = fader_place();
      g.unlock();
      if (list_.mode == ListState::Mode::Settings && page_open_ == Page::Fader) { auto g2 = e_.lock(); list_ = ListState{}; break; }
      open_settings(Page::Fader);
      auto g2 = e_.lock();
      list_.index = here;
      break;
    }
    case 11: g.unlock(); set_view(View::Record); rec_src_ = engine::kFromMain; say("RESAMPLE · SOURCE MAIN · TAP A TRACK PAD", 1400); break;
    case 12: { g.unlock(); if (view_ != View::Scene) set_view(View::Scene); auto g2 = e_.lock(); open_song(); break; }
    case 13: {  // TRIM: the sample's START and LENGTH, wherever that engine keeps them
      const int si = s ? params::param_index(s->spec(), "START") : -1;
      if (si < 0) { say("TRIM: ENGINES THAT PLAY ONE SAMPLE", 1400); break; }
      const auto list = plist(s);
      const auto at = std::find(list.begin(), list.end(), si);
      g.unlock();
      if (view_ != View::Sound) set_view(View::Sound);
      panel_ = Panel::None; list_ = ListState{};
      auto g2 = e_.lock();
      page_[page_key(s)] = at == list.end() ? 0 : static_cast<int>(at - list.begin()) / kPerPage;
      for (auto& k : knob_) k = Pickup{};
      say("TRIM · START AND LENGTH", 1000);
      break;
    }
    case 15:  // MODS, from anywhere. Akai prints WARP here: STREAM and STRETCH have that as TEMPO
      g.unlock();
      if (view_ == View::Effects && mod_edit_) { set_view(View::Sound); break; }
      if (view_ != View::Effects) set_view(View::Effects);
      list_ = ListState{};
      mod_edit_ = true; mod_steps_ = fx_add_ = false;
      for (auto& k : knob_) k = Pickup{};
      say("MODULATORS · ENCODER PICKS ONE", 1200);
      break;
    case 16: g.unlock(); if (view_ == View::Project) { set_view(View::Sound); break; } set_view(View::Project); g.lock(); open_list(ListState::Mode::Project); break;
    default: break;
  }
}

/* ---------------------------------------------------------------- screens */

screen::Model App::model() {
  auto g = e_.lock();
  screen::Model m = view_model();
  m.rec = e_.seq_rec || e_.main_recording() || e_.main_armed;
  for (int t = 0; t < engine::kTracks; ++t) if (auto* s = e_.track(t).source(); s && s->recording()) m.rec = true;
  if (!overlay_.empty() && !help_) { m.overlay = overlay_; m.overlay_low = slot_held_ >= 0 || writing() || list_.mode != ListState::Mode::None || (view_ == View::Sound && e_.track(t_).source() && e_.track(t_).source()->id() == "empty"); }
  if (exporting_.joinable()) {  // the bar while the hands are still; the corner while they're busy
    const float done = export_done_.load();
    if (input_at_ <= export_from_ || now_ - input_at_ > 4000) { m.progress = done; m.progress_text = done >= 1 ? "FINISHING " + export_name_ : "EXPORTING " + export_name_; }
    m.right = "EXPORT " + std::to_string(static_cast<int>(done * 100)) + "%";
  }
  if (mod_held_ >= 0 && view_ == View::Effects && list_.mode == ListState::Mode::None) {  // mapping changes what the knobs do: say so
    m.view = std::string("MAP ") + kGlyph[mod_held_];
    m.acts_wide = "TURN A KNOB TO MAP " + std::string(kGlyph[mod_held_]) + " · LET GO: DONE";
  }
  if (shift() && !help_) m.acts_wide = shift_turned_ && pads_play() ? "K1-K3 BOTTOM ROW · THE PADS PLAY" : view_ == View::Step && !gen_page_ && step_sequenced() && list_.mode == ListState::Mode::None ? (m.acts_wide.rfind("B3 · GEN", 0) == 0 ? "B3: GEN WRITES THE STEPS · PADS: JOBS" : step_edit_ ? "ENCODER: MOVE THIS STEP · K1-K3 NEXT THREE" : "ENCODER: MOVE THE STEPS · K1-K3 NEXT THREE") : "SHIFT: PRINTED PAD JOBS · K1-K3 NEXT THREE";
  if (copying()) m.acts_wide = "LET GO WITHOUT A PAD · THE LIST";
  if (stuck_[0].on) m.acts_wide = "SHIFT IS ON FOR THE NEXT ONE · SHIFT: OFF";
  // Catch: a hollow marker where each knob physically sits, until it reaches its value
  for (int col = 0; col < 3; ++col) {
    const auto& p = knob_[static_cast<size_t>(col)];
    if (p.target && !p.locked && knob_pos_[static_cast<size_t>(col)] >= 0 && m.active_row >= 0 && m.active_row < 2) {
      auto& c = m.rows[static_cast<size_t>(m.active_row)][static_cast<size_t>(col)];
      if (!c.label.empty()) { c.knob = knob_pos_[static_cast<size_t>(col)]; if (c.bar < 0) c.bar = p.cur; }
    }
  }
  if (help_) fill_help(m);  // HELP owns the screen: no messages over the drawing
  if (here_.on && !help_) { here_model(m); if (now_ >= overlay_until_) m.overlay.clear(); }
  return m;
}

constexpr const char* kPickNames[] = {"1", "2", "3", "4", "LEAN"};

void App::sound_model(screen::Model& m) {
  auto& tr = e_.track(t_);
  auto* d = dev();
  if (d->id() == "empty") {
    m.view = "SOUND";
    m.device = "EMPTY";
    m.b = {"—", "—", "ENGINE"};
    m.vis = screen::Model::Vis::Text;
    m.visual_big = "+ ADD A SOUND";
    m.visual_lines = {"Tap any pad, or push the ENCODER.", "Or load a loop: SAMPLE SELECT."};
    m.acts_wide = "PADS · TAP ONE TO PICK A SOUND";
    if (!tr.tape.empty()) {  // the tape plays on: this is the next layer's sound
      m.device = "TAPE x" + std::to_string(tr.tape.layers);
      m.visual_big = "+ NEXT LAYER";
      m.visual_lines = {"The tape is playing. Pick a sound to", "play over it, then press that too."};
    }
    return;
  }
  const int n = dev_pages(d), pg = std::min(page(d), n - 1);
  m.view = "SOUND";
  m.device = std::string(d->spec().name) + (e_.has_other(t_) ? e_.on_other(t_) ? " B" : " A" : "");
  m.page = std::to_string(pg + 1) + "/" + std::to_string(n);
  const int own = own_pages(d);
  m.b = {"SOUND", own < n ? "SHAPE" : "—", shift() ? "PRESETS" : "ENGINE"};
  m.b_on = pg < own ? 0 : 1;
  {  // the top line names the page, the same as the phone does. SHAPE's pages count from TOUCH, the way B2 goes
    static constexpr const char* kOwn[] = {"VOICE", "DETAIL", "MORE"};
    const std::string shape = on_touch(d) ? "TOUCH" : on_second(d) ? "SECOND" : on_lean(d) ? "LEAN" : on_envelope(d) ? "ENVELOPE" : on_eq(d) ? "EQ" : "";
    const std::string name = pg < own ? (pg < 3 ? kOwn[pg] : "MORE " + std::to_string(pg - 1)) : shape;
    m.title = std::string(pg < own ? "SOUND" : "SHAPE") + " · " + name + (e_.has_other(t_) ? e_.on_other(t_) ? " B" : " A" : "") + " " + (pg < own ? std::to_string(pg + 1) + "/" + std::to_string(own) : std::to_string(n - pg) + "/" + std::to_string(n - own));
  }
  const auto cells = device_cells(d);
  fill_six(m, cells, pg);
  if (shift()) m.b[1] = "MAP";
  if (map_latch_) {
    m.view = std::string("MAP ") + kPickNames[mod_sel_];
    m.title.clear();
    m.b = {n > 1 ? "PAGE" : "—", "DONE", "SET UP"};
  }
  m.vis = screen::Model::Vis::Device;
  if (auto it = zoom_.find(std::to_string(t_) + std::string(d->id())); it != zoom_.end()) m.dv.zoom = it->second;
  d->visual(m.dv);
  if (d->id() == "lattice" && pg == 0) m.dv.flags |= 1;
  if (m.dv.zoom > 1) m.right = "ZOOM x" + std::to_string(m.dv.zoom);
  if (on_envelope(d)) { m.view = "ENVELOPE"; envelope_picture(m); }
  if (on_eq(d)) {
    m.view = "EQ"; m.dv = dsp::Visual{}; d->eq_visual(m.dv); behind(m.dv, d->scope());
    if (const auto* st = dynamic_cast<const dsp::Strike*>(d)) m.device = std::string("STRIKE ") + params::kStrikeVoices[st->selected()].name;  // each drum has its own
  }
  if (on_touch(d)) { m.view = "TOUCH"; m.dv = dsp::Visual{}; d->touch_visual(m.dv); }
  if (on_lean(d)) { m.view = "LEAN"; m.dv = dsp::Visual{}; lean_picture(m); }
  if (on_second(d)) { m.view = "2ND"; m.dv = dsp::Visual{}; second_visual(m.dv); }
  if (runs_free(d)) m.dv.flags |= tr.rec_from << 16;  // the recording source, for the picture (bits 16+)
  std::string pads = runs_free(d) && levels_ ? (levels_type_ == 1 ? "16 LEVELS OF THE LOOP" : levels_type_ == 3 ? "THE LOOP, 16 BRIGHTNESSES" : "THE LOOP AT 16 PITCHES") : runs_free(d) ? "16 SLICES" : d->id() == "strike" ? "VOICES 1-8 · ACCENTED 9-16" : d->counts_pieces() ? (d->id() == "mosaic" ? "SORTED, 1 TO 16 · HOLD ONE" : d->id() == "shuffle" ? "HOLD A PIECE · LEAN: FASTER" : std::to_string(d->slices()) + " PIECES" + (d->slices() > 16 ? " · OCTAVE: THE NEXT 16" : "")) : "PLAY " + std::string(tr.scale > 0 && dsp::takes_scales(d->tuning()) ? dsp::scale(tr.scale).name : d->spec().name);
  if (chop_ && (d->id() == "sampler" || d->id() == "stretch")) pads = std::to_string(chop_n_) + " SLICES · CHOP";
  m.acts_wide = "PADS · " + pads + (tr.arp.on ? " · ARP" : "") + (tr.tape.empty() ? "" : " · TAPE x" + std::to_string(tr.tape.layers));
  if (const int kept = e_.capture_count(); kept && e_.capture_track() == t_) m.acts_wide = "SHIFT + SEQ RECORD: KEEP " + std::to_string(kept) + (kept == 1 ? " NOTE" : " NOTES") + " YOU PLAYED";
  if (map_latch_) m.acts_wide = "TURN WHAT IT SHOULD MOVE · ENCODER: WHICH";
}

void App::panel_model(screen::Model& m) {
  auto& tr = e_.track(t_);
  auto* s = tr.source();
  if (panel_ == Panel::Arp) { arp_model(m); return; }
  if (panel_ == Panel::Chop) {
    const int si = params::param_index(s->spec(), "START"), li = params::param_index(s->spec(), "LENGTH");
    m.view = "CHOP";
    m.device = s->spec().name;
    m.b = {"4", "8", "16"};
    m.b_on = chop_n_ == 4 ? 0 : chop_n_ == 8 ? 1 : 2;
    fill_six(m, {cell("SLICES", std::to_string(chop_n_), chop_n_ == 4 ? 0.0f : chop_n_ == 8 ? 0.5f : 1.0f),
                 si >= 0 ? cell("START", s->text(si), s->get(si)) : screen::Cell{}, li >= 0 ? cell("LENGTH", s->text(li), s->get(li)) : screen::Cell{}}, 0);
    m.vis = screen::Model::Vis::Device;
    s->visual(m.dv);
    m.acts_wide = "PADS · " + std::to_string(chop_n_) + " SLICES · CHOP AGAIN: OFF";
    return;
  }
  const int ri = s ? params::param_index(s->spec(), "ROOT") : -1, ai = s ? params::param_index(s->spec(), "APX") : -1;
  const int vi = s ? params::param_index(s->spec(), "LEVEL") : -1;
  static constexpr const char* kTypes[] = {"16 LEVELS", "16 LEVELS · VEL", "16 LEVELS · TUNE", "16 LEVELS · FILTER"};
  m.view = kTypes[levels_type_];
  m.device = s ? s->spec().name : "";
  const bool strike = s && s->id() == "strike", fits = s && !strike && !s->counts_pieces() && dsp::takes_scales(s->tuning());
  const int sc = tr.scale_now();
  m.b = {"OCT −", "OCT +", shift() && fits ? "ALL TRACKS" : is_tuned(s) ? "TUNING" : "—"};
  m.vis = screen::Model::Vis::Text;
  m.visual_big = last_key_text_.empty() ? "PLAY THE PADS" : last_key_text_;
  m.visual_lines = {runs_free(s) ? std::string(levels_type_ == 1 ? "Pad 16 is as loud as it was." : levels_type_ == 3 ? "Pad 16 is as bright as it was." : "Pad 8 is as it was. Speed and pitch move together.") : is_tuned(s) ? std::string("Tuning: ") + params::kTuningNames[s->tuning()] : s && s->id() == "strike" ? "Pads 1-8 voices, 9-16 accented." : "",
                    runs_free(s) ? "The loop stays where the last pad put it." : s && s->counts_pieces() ? "OCT + is the next sixteen pieces." : "Pressure adds APX."};
  if (levels_type_ == 3 && !runs_free(s)) m.visual_lines = {"The last note you played, sixteen ways.", "Pad 16 is as bright as it is now.", "Lower pads are darker."};
  if (fits && levels_type_ != 3 && !(runs_free(s) && levels_type_ == 1)) m.visual_lines.insert(m.visual_lines.begin(), std::string(dsp::scale(sc).name) + ": " + dsp::scale_text(sc));
  std::erase(m.visual_lines, std::string());
  if (s && !strike && !s->counts_pieces() && !runs_free(s) && (levels_type_ > 0 || (fits && dsp::degrees_per_period(s->tuning()) == 12 && dsp::kScaleCount > 0))) {
    // the keys the pads are on, or sixteen steps of the last one. The words stay, for speech
    m.vis = screen::Model::Vis::Levels;
    m.index = levels_type_;
    const int root = ri >= 0 ? params::to_index(s->spec().params[ri], s->get(ri)) : 0;
    if (levels_type_ == 0) {
      for (int k = 0; k < 12; ++k) m.items.push_back(kNotes[(root + k) % 12]);
      for (int k = 0; k < 24; ++k) if (const int deg = ((dsp::scale_note(sc, s->tuning(), k) % 12) + 12) % 12; true) m.states[static_cast<size_t>(deg)] |= 1;
      m.states[0] |= 2;
    } else {
      m.items = levels_type_ == 1 ? std::vector<std::string>{"SOFT", "HARD"} : levels_type_ == 2 ? std::vector<std::string>{"LOW", "HIGH"} : std::vector<std::string>{"DARK", "AS IT IS"};
      for (size_t k = 0; k < held_notes_.size(); ++k) if (held_notes_[k] != -9999) m.index_pad = static_cast<int>(k);
    }
  }
  fill_six(m, {ri >= 0 ? cell("ROOT", s->text(ri), s->get(ri)) : screen::Cell{},
               fits ? cell("SCALE", dsp::scale(sc).cell, static_cast<float>(sc) / (dsp::kScaleCount - 1)) : s && !strike && !s->counts_pieces() ? cell("SCALE", "OWN", -1) : screen::Cell{},
               cell("OCTAVE", (keys_oct_ >= 0 ? "+" : "") + std::to_string(keys_oct_), static_cast<float>(keys_oct_ + 2) / 6),
               cell("VELOCITY", full_level_ ? "FULL" : "PLAYED", full_level_ ? 1.0f : 0.0f), vi >= 0 ? in_db(cell("LEVEL", s->text(vi), s->get(vi))) : screen::Cell{},  // where they are on SOUND
               ai >= 0 ? cell("APX", s->text(ai), s->get(ai)) : screen::Cell{}}, 0);
  m.acts_wide = levels_type_ == 0 ? "PADS · THE SCALE · 16 LEVELS AGAIN: OFF" : levels_type_ == 1 ? "PADS · 16 VELOCITIES OF THE LAST NOTE" : levels_type_ == 3 ? "PADS · THE LAST NOTE, DARK TO BRIGHT" : "PADS · −8 TO +7 FROM THE LAST NOTE";
}

// The whole chain, left to right as the sound goes through it, with what's on filled in.
void App::chain_strip(screen::Model& m) {
  auto& tr = e_.track(t_);
  for (size_t i = 0; i < tr.lane.size(); ++i) {
    m.chain.push_back(tr.lane[i]->spec().name);
    m.chain_on.push_back(!tr.bypass[i]);
  }
  if (e_.has_room(t_)) { m.chain.push_back("+ ADD"); m.chain_on.push_back(true); }
  m.chain_sel = fx_add_ ? static_cast<int>(tr.lane.size()) : pos_;
}

void App::effects_model(screen::Model& m) {
  auto& tr = e_.track(t_);
  m.view = "EFFECTS";
  m.acts_wide = fx_down_ ? "PADS 1-12 CHAIN · 13-16 MODULATORS" : "ENCODER: WHICH EFFECT · THE PADS PLAY";
  if (mod_edit_) {
    auto& md = tr.mods[static_cast<size_t>(mod_sel_)];
    m.device = mod_sel_ == engine::kLeanMod ? std::string("MOD LEAN · PRESSURE") : std::string("MOD ") + kGlyph[mod_sel_] + " " + kModTypes[md.type];
    m.b = {"CHAIN", "MODS", shift() || erase_ ? "UNMAP" : md.bipolar ? "BIPOLAR" : "UNIPOLAR"};
    m.b_on = 1;
    if (md.type == engine::Modulator::Seq) m.page = mod_steps_ ? "2/2" : "1/2";
    m.vis = screen::Model::Vis::Mod;
    m.index = md.type;
    int n = 0;
    for (const auto& tg : md.targets) {
      const auto text = target_text(tg);
      if (text.empty()) continue;
      m.items.push_back(text);
      ++n;
    }
    if (n == 0) m.items = {"NOTHING YET.", "Hold B2 and turn", "what it should move,", "here or in MIX. On", "SOUND: SHIFT + B2."};
    m.acts_wide = "ENCODER: WHICH MODULATOR · B1: THE CHAIN";
    if (md.type == engine::Modulator::Seq) {
      for (int i = 0; i < engine::kSeqSteps; ++i) {
        m.vals[static_cast<size_t>(i)] = md.steps[static_cast<size_t>(i)];
        m.states[static_cast<size_t>(i)] = i >= md.seq_len ? 6 : (i == md.seq_pos ? 2 : 0) | (mod_steps_ && i == mod_step_sel_ ? 8 : 0);
      }
    }
    if (md.type == engine::Modulator::Fader) {  // where the fader is, on a straight line
      m.index = engine::Modulator::Lean;
      m.vals[0] = tr.fader;
      for (size_t i = 0; i < 64; ++i) m.dv.a[i] = static_cast<float>(i) / 63;
      fill_six(m, {cell("TYPE", "FADER", 1), cell("FADER", pct(tr.fader), tr.fader), cell("AMOUNT", pct(md.depth), md.depth), screen::Cell{}, cell("TARGETS", std::to_string(n), -1), screen::Cell{}}, 0);
      m.acts_wide = "SHIFT + FADER PLAYS IT · HOLD B2 TO MAP";
      return;
    }
    if (md.type == engine::Modulator::Lean) {
      lean_picture(m);
      fill_six(m, {cell("BY", engine::kLeanByNames[std::clamp(md.shape, 0, 2)], (static_cast<float>(md.shape) + 0.5f) / 3), cell("TIME", md.shape == engine::kLeanPress ? "—" : kLeanTimes[std::clamp(md.rate, 0, 12)], static_cast<float>(md.rate) / 12),
                   cell("AMOUNT", pct(md.depth), md.depth), cell("CURVE", engine::kLeanCurves[std::clamp(md.curve, 0, 2)], (static_cast<float>(md.curve) + 0.5f) / 3),
                   cell("TARGETS", std::to_string(m.items.size() == 3 && m.items[0] == "NOTHING YET." ? 0 : m.items.size()), -1), cell("SMOOTH", pct(md.glide), md.glide)}, 0);
      m.acts_wide = "HOLD B2 AND TURN A KNOB ON AN EFFECT, OR IN MIX";
      return;
    }
    if (mod_steps_) {
      const float sv = md.steps[static_cast<size_t>(mod_step_sel_)];
      fill_six(m, {cell("VALUE", md.bipolar ? bip(sv * 2 - 1) : pct(sv), sv), cell("LENGTH", std::to_string(md.seq_len), static_cast<float>(md.seq_len) / 16),
                   cell("GLIDE", pct(md.glide), md.glide)}, 0);
      m.acts_wide = "PADS 1-12 · HIT TO SET EACH STEP";
    } else {
      fill_six(m, {cell("TYPE", kModTypes[md.type], static_cast<float>(engine::Modulator::chosen(md.type)) / 5), cell("RATE", kDivs[md.rate], static_cast<float>(md.rate) / 12),
                   cell("AMOUNT", pct(md.depth), md.depth), cell("SHAPE", kShapes[md.shape], static_cast<float>(md.shape) / 3),
                   cell("TARGETS", std::to_string(n), -1), md.type == engine::Modulator::Seq ? cell("GLIDE", pct(md.glide), md.glide) : screen::Cell{}}, 0);
    }
    return;
  }
  auto* d = dev();
  const int n = dev_pages(d), pg = std::min(page(d), n - 1);
  const bool off = tr.bypass[static_cast<size_t>(pos_)];
  m.device = std::to_string(pos_ + 1) + " " + d->spec().name + (off ? " OFF" : "");
  m.page = std::to_string(pg + 1) + "/" + std::to_string(n);
  m.b = {"CHAIN", "MODS", shift() ? "PRESETS" : pos_ == 0 ? "CHAINS" : off ? "TURN ON" : "TURN OFF"};
  m.b_on = 0;
  if (fx_add_) {
    m.device = "+ ADD";
    m.page.clear();
    m.b = {"CHAIN", "MODS", shift() ? "CHAINS" : "ADD"};
    m.b_on = 0;
    m.vis = screen::Model::Vis::Text;
    m.visual_big = "+ ADD AN EFFECT";
    m.visual_lines = {e_.fx_count(t_) ? "Up to four on a track." : "Up to four. SHIFT + B3: a set at once."};
    m.acts_wide = e_.fx_count(t_) ? "PUSH · PICK AN EFFECT" : "PUSH · PICK ONE · PAD FX WORKS WITHOUT ANY";
    chain_strip(m);
    return;
  }
  const auto cells = device_cells(d);
  fill_six(m, cells, pg);
  chain_strip(m);
  if (slot_held_ >= 0) {
    m.chain.clear();  // holding a slot: the chain as boxes, so a move can be aimed
    m.vis = screen::Model::Vis::Lane;
    for (int i = 0; i < 8; ++i) {
      if (i < static_cast<int>(tr.lane.size())) {
        auto* ld = tr.lane[static_cast<size_t>(i)].get();
        bool b = tr.bypass[static_cast<size_t>(i)];
        m.items.push_back(ld->spec().name);
        m.notes.push_back("PAD " + std::to_string(i + 1) + " · " + (b ? "OFF" : std::to_string(ld->spec().cost) + "%"));
        m.flags.push_back((i == pos_ ? 1 : 0) | (b ? 2 : 0));
      } else {
        m.items.push_back(i == static_cast<int>(tr.lane.size()) && e_.has_room(t_) ? "+ ADD" : "—");
        m.notes.push_back(""); m.flags.push_back(4);
      }
    }
    m.acts_wide = "TAP A SLOT TO MOVE " + std::string(d->spec().name) + " THERE";
  } else {
    m.vis = screen::Model::Vis::Device;
    if (on_touch(d)) d->touch_visual(m.dv); else if (on_envelope(d)) envelope_picture(m); else d->visual(m.dv);
  }
}

screen::Model App::view_model() {  // engine lock held
  screen::Model m;
  m.track = t_;
  m.large = large_;
  char bpm[16];
  std::snprintf(bpm, sizeof bpm, "%.1f", static_cast<double>(e_.bpm()));
  m.right = bpm;
  m.meter = std::min(4, static_cast<int>(e_.main_meter() * 5.0f));
  m.acts = {"", "", "", ""};
  auto& tr = e_.track(t_);
  const auto lent = lending();  // MUTE or PAD FX held somewhere else: what the pads are, till it's let go
  const bool picking = picking_scene();
  switch (picking ? View::Scene : lent ? *lent : view_) {
    case View::Sound: if (panel_ != Panel::None) panel_model(m); else sound_model(m); break;
    case View::Effects: effects_model(m); break;
    case View::Scene: {
      m.view = "SCENES";
      m.device = std::string("BANK ") + "ABCDEFGH"[scene_bank_];
      const char* q[3] = {"LAUNCH 1 BAR", "LAUNCH BEAT", "LAUNCH NOW"};
      if (chain_ && !picking) { song_model(m); break; }
      m.b = {"SCENES", shift() ? "SOUND TO ALL" : e_.song_on ? "SONG ON" : "SONG", shift() ? "RANDOM" : q[e_.launch_quantize]};
      m.b_on = 0;
      m.vis = screen::Model::Vis::Scenes;
      m.index = scene_cur_ / 16 == scene_bank_ ? scene_cur_ % 16 : -1;  // the ENCODER's cell
      for (int i = 0; i < 16; ++i) {
        int s = scene_bank_ * 16 + i;
        m.states[static_cast<size_t>(i)] = s == e_.playing_scene() && e_.scene_stored(s) ? 2 : s == e_.cued_scene() ? 3 : e_.scene_stored(s) ? 1 : 0;
      }
      fill_six(m, {cell("LENGTH", std::to_string(tr.pattern.length), static_cast<float>(tr.pattern.length) / engine::kSteps),
                   cell("SPEED", engine::kSpeedNames[std::clamp(tr.pattern.speed, 0, engine::kSpeedCount - 1)], static_cast<float>(tr.pattern.speed) / (engine::kSpeedCount - 1)),
                   cell("SWING", std::to_string(static_cast<int>(tr.pattern.swing)), (tr.pattern.swing - 50) / 25),
                   cell("TEMPO", bpm, (e_.bpm() - 40) / 200)}, 0);
      m.acts_wide = scene_text();
      if (picking) {
        m.view = "GO TO A SCENE"; m.device.clear();
        m.b = {"—", "—", "—"}; m.b_on = -1; m.index = -1;
        for (auto& row : m.rows) for (auto& c : row) c = screen::Cell{};  // the knobs have nothing to do with it
        m.acts_wide = "PAD: SCENE · SAMPLE OR KNOB FX: STEPS";
      }
      break;
    }
    case View::Perform: {
      if (flex_page_) {
        m.view = "FLEX BEAT";
        m.device = engine::kFlexNames[flex_sel_];
        const bool on = e_.flex_mode() != engine::Engine::kFlexOff;
        m.b = {"PREV", "NEXT", on ? "HOLD ON" : "HOLD"};
        m.b_on = on ? 2 : -1;
        m.vis = screen::Model::Vis::Text;
        m.visual_big = on ? engine::kFlexNames[e_.flex_mode()] : "HOLD A PAD";
        m.visual_lines = {"1-4 repeat 1/4 to 1/32 · 5 reverse", "6 half speed · 7 tape stop · 8 gate", "On the main output, while held."};
        m.acts_wide = "PADS 1-8 · HOLD · ENCODER + PUSH";
        break;
      }
      const auto& set = engine::kPadSets[e_.pad_set()];
      m.view = "PERFORM";
      m.device = std::to_string(macro_sel_ + 1) + " " + set.pads[macro_sel_].name;
      m.right = set.name;
      m.b = {latch_ ? "LATCH ON" : "LATCH", temp_ ? "TEMP ON" : "TEMP", shift() ? "RESET" : "SETS"};
      m.b_on = latch_ ? 0 : temp_ ? 1 : -1;
      m.vis = screen::Model::Vis::Macros;
      for (int i = 0; i < 12; ++i) {
        m.vals[static_cast<size_t>(i)] = e_.macros()[static_cast<size_t>(i)].value; m.items.push_back(set.pads[i].tag); m.flags.push_back(e_.macro_works(i));
      }
      m.index = macro_sel_;
      const auto& mc = e_.macros()[static_cast<size_t>(macro_sel_)];
      const auto& tg = mc.targets[0];
      const auto* spec = params::find(tg.device);
      fill_six(m, {cell("VALUE", pct(mc.value), mc.value), cell("DEVICE", spec ? spec->name : "—", -1), cell("AMOUNT", bip(tg.amount), tg.amount * 0.5f + 0.5f),
                   cell("PARAM", spec && tg.param >= 0 ? spec->params[tg.param].label : "—", -1)}, 0);
      const int works = e_.macro_works(macro_sel_);
      const std::string what = spec ? std::string(spec->name) : "—";
      m.acts_wide = works == 0 ? "NOT ENOUGH DSP LEFT FOR " + what : works == 1 ? what + " COMES IN WHILE THE PAD IS HELD" : what + " IS ON · THE PAD PUSHES IT FURTHER";
      break;
    }
    case View::Mix: {
      m.view = "MIX";
      m.device = "TRACK " + std::to_string(t_ + 1);
      m.page = "1/5";
      m.b = {"TRACKS", "MAIN", shift() ? (tr.mix.solo ? "SOLO ON" : "SOLO") : tr.mix.mute ? "MUTED" : "MUTE"};
      m.b_on = 0;
      m.vis = screen::Model::Vis::Meters;
      for (int t = 0; t < 4; ++t) {
        const auto& mx = e_.track(t).mix;
        m.vals[static_cast<size_t>(t)] = (mx.level_db + 60) / 66;
        m.vals[static_cast<size_t>(t) + 8] = loudness(e_.track(t).meter);
        bool solo = false;
        for (int o = 0; o < engine::kTracks; ++o) solo |= e_.track(o).mix.solo;
        m.states[static_cast<size_t>(t)] = (mx.mute || (solo && !mx.solo) ? 1 : 0) | (e_.track(t).meter >= 1.0f ? 2 : 0);
        m.items.push_back(std::to_string(t + 1) + (mx.mute ? " MUTE" : mx.solo ? " SOLO" : ""));
      }
      m.vals[4] = (e_.main_db + 24) / 30;
      m.vals[12] = loudness(e_.main_meter());
      m.states[4] = e_.main_meter() >= 1.0f ? 2 : 0;
      m.items.push_back("MAIN");
      m.index = t_;
      if (mix_page_ > 0 && !lent) { main_model(m); break; }
      if (!lent) {
        std::vector<screen::Cell> c = {in_db(cell("LEVEL", db(tr.mix.level_db), (tr.mix.level_db + 60) / 66)), cell("PAN", bip(tr.mix.pan), tr.mix.pan * 0.5f + 0.5f),
                                       cell("FILTER", bip(tr.mix.filter), tr.mix.filter * 0.5f + 0.5f)};
        for (int k = 0; k < 3; ++k) {
          const int to = (t_ + 1 + k) % 4;
          const float sv = tr.mix.send[static_cast<size_t>(to)];
          c.push_back(cell("TO " + std::to_string(to + 1), pct(sv), sv));
        }
        fill_six(m, c, 0);
      }
      m.acts_wide = b2_held_ ? std::string("MAP ") + kGlyph[mod_sel_] + " · TURN A KNOB · ENCODER PICKS" : "ENCODER TRACK · PADS 1-4 MUTE 5-8 SOLO";
      break;
    }
    case View::Record: tape_model(m); break;
    case View::Step: step_model(m); break;
    case View::Project: case View::Browser:
      m.view = view_ == View::Project ? "PROJECT" : "BROWSE";
      m.b = {"BACK", "—", view_ == View::Project ? "DO IT" : "LOAD"};
      if (view_ == View::Browser) {
        char secs[16];
        if (file_secs_ >= 60) std::snprintf(secs, sizeof secs, "%d:%02d", static_cast<int>(file_secs_) / 60, static_cast<int>(file_secs_) % 60);
        else std::snprintf(secs, sizeof secs, "%.1f S", static_cast<double>(file_secs_));
        fill_six(m, {cell("HEAR", e_.preview_level > 0 ? pct(e_.preview_level) : "OFF", e_.preview_level), file_secs_ > 0 ? cell("LENGTH", secs, -1) : screen::Cell{}, cell("TEMPO", bpm, -1)}, 0);
        break;
      }
      fill_six(m, {cell("DSP", pct(e_.load()), e_.load()), cell("BUDGET", std::to_string(e_.project_cost()) + "%", static_cast<float>(e_.project_cost()) / 100), cell("TEMPO", bpm, -1)}, 0);
      break;
  }
  if (e_.song_on && e_.playing() && !e_.song.empty() && !chain_ && (picking || view_ == View::Sound || view_ == View::Effects || view_ == View::Perform || view_ == View::Scene || view_ == View::Mix || view_ == View::Record)) {  // how much of the song is left, wherever I am
    const int left = static_cast<int>(std::ceil(e_.song_seconds(true)));
    m.right = e_.song_loop ? "LOOP " + std::to_string(e_.song_pos() + 1) + "/" + std::to_string(e_.song.size()) : "−" + std::to_string(left / 60) + (left % 60 < 10 ? ":0" : ":") + std::to_string(left % 60);
  }
  if (lent && !picking) {
    m.view = *lent == View::Mix ? "MUTE" : "PAD FX";
    m.page.clear();
    m.b = {"—", "—", "—"}; m.b_on = -1;
    for (auto& row : m.rows) for (auto& c : row) c = screen::Cell{};
    m.acts_wide = *lent == View::Mix ? "PADS 1-4 MUTE 5-8 SOLO · LET GO: BACK" : "HOLD PADS 1-12 · LET GO: BACK";
  }
  if (view_ == View::Step && list_.mode != ListState::Mode::None && !picking) { m.strip.clear(); m.right = bpm; }  // a list over the steps: the pattern isn't what's on show
  if (list_.mode != ListState::Mode::None) m.title.clear();  // a list has its own name
  if (list_.mode == ListState::Mode::Name) name_model(m);
  else if (list_.mode != ListState::Mode::None && !picking) {
    m.vis = screen::Model::Vis::List;
    m.items = list_.items; m.notes = list_.notes; m.flags = list_.flags; m.index = list_.index;
    m.device = list_.title;
    if (list_.mode == ListState::Mode::Source && (m.view == "EQ" || m.view == "TOUCH" || m.view == "2ND")) m.view = "SOUND";  // the list is the sound's, whichever of its pages it opened from
    m.page = std::to_string(list_.index + 1) + "/" + std::to_string(list_.items.size());
    const auto li = static_cast<size_t>(std::max(0, list_.index));
    const bool mine = (list_.mode == ListState::Mode::Project && li < list_.ids.size() && list_.ids[li] != "+" && list_.ids[li] != "*" && list_.ids[li] != "SD") || (list_.mode == ListState::Mode::Presets && li < found_.size() && found_[li] && found_[li]->yours) ||
                      (chain_locks_ && li > 0 && li <= own_chains_.size()) || (list_.mode == ListState::Mode::Main && li > 0 && li <= mains_.size() && !mains_[li - 1].file.empty());
    m.b = {"BACK", mine ? "RENAME" : "—", list_.mode == ListState::Mode::Pads ? "KEEP" : list_.mode == ListState::Mode::Presets || list_.mode == ListState::Mode::Main ? (list_.index == 0 && !list_.ids.empty() && (list_.ids[0] == "+" || list_.mode == ListState::Mode::Main) ? "SAVE" : "KEEP") : list_.mode == ListState::Mode::Browser || list_.mode == ListState::Mode::Project || list_.mode == ListState::Mode::Menu ? "DO IT" : "LOAD"};
    if (list_.mode == ListState::Mode::Browser) { m.b = {"BACK", "TO: " + load_name(load_to_), "LOAD"}; }
    m.b_on = -1;
    if (chain_locks_ || list_.mode == ListState::Mode::Pads) for (auto& row : m.rows) for (auto& c : row) c = screen::Cell{};  // nothing here for a knob to turn
    m.acts_wide = chain_locks_ && list_.index == 0 && list_.ids[0] == "+" ? "PUSH · NAME IT AND KEEP IT" : chain_locks_ ? "TURN TO HEAR THEM · PUSH KEEPS" : list_.mode == ListState::Mode::Pads ? "TURN TO HEAR THEM · HOLD PADS 1-12" : "ENCODER OR −/+ · CHOOSE · PUSH OR B3 · LOAD";
    if (list_.mode == ListState::Mode::Browser && !list_.ids.empty() && !list_.ids[0].empty()) m.acts_wide = "TURN TO HEAR THEM · PUSH OR B3 · LOAD";
    if (list_.mode == ListState::Mode::Presets && !chain_locks_ && !found_.empty()) { m.b[1] = shift() ? (mine ? "RENAME" : "—") : kinds_differ() ? "KIND" : "—"; m.acts_wide = shift() ? "SHIFT + PUSH · KEEP AS A FAVORITE" : "TURN TO HEAR THEM · PUSH OR B3 · KEEP"; }
    if (list_.mode == ListState::Mode::Export) {
      m.view = "EXPORT"; m.device.clear(); m.page.clear();
      m.b = {"BACK", "—", "CHOOSE"};
      for (auto& row : m.rows) for (auto& c : row) c = screen::Cell{};
      m.acts_wide = "SILENT · CARRY ON PLAYING IF YOU LIKE";
    }
    if (list_.mode == ListState::Mode::Power) {
      m.view = "SWITCH OFF?"; m.device.clear(); m.page.clear();
      m.b = {"BACK", "—", "CHOOSE"};
      for (auto& row : m.rows) for (auto& c : row) c = screen::Cell{};
      m.acts_wide = "POWER AGAIN, OR PUSH · SWITCH OFF";
    }
    if (list_.mode == ListState::Mode::Browser && load_to_ >= kSlot && tr.source()->id() == "strike") m.acts_wide = "PADS · WHICH DRUM · PUSH OR B3 · LOAD";
    if (list_.mode == ListState::Mode::Recover) {
      m.view = "RECOVER"; m.device = "IT STOPPED EARLY"; m.page.clear();
      m.b = {"FRESH", "—", "CHOOSE"};
      for (auto& row : m.rows) for (auto& c : row) c = screen::Cell{};
      m.acts_wide = "ENCODER · CHOOSE · PUSH OR B3 · DO IT";
    }
    if (list_.mode == ListState::Mode::Copy || list_.mode == ListState::Mode::ModType) {
      const bool copy = list_.mode == ListState::Mode::Copy;
      m.view = copy ? "COPY" : "MODULATOR TYPE"; m.device.clear();
      m.b = {"BACK", "—", "CHOOSE"};
      for (auto& row : m.rows) for (auto& c : row) c = screen::Cell{};
      m.acts_wide = copy ? "OR HOLD SHIFT + ERASE AND TAP A PAD" : "ENCODER · CHOOSE · PUSH OR B3 · DO IT";
    }
    if (list_.mode == ListState::Mode::New) {
      m.view = "NEW PROJECT"; m.device.clear(); m.page.clear();
      m.b = {"BACK", "—", "CHOOSE"};
      for (auto& row : m.rows) for (auto& c : row) c = screen::Cell{};
      m.acts_wide = "ENCODER · CHOOSE · PUSH OR B3 · DO IT";
    }
    if (list_.mode == ListState::Mode::Menu) {
      m.view = "MENU";
      for (auto& row : m.rows) for (auto& c : row) c = screen::Cell{};
      m.acts_wide = menu_group_ < 0 ? "ENCODER · CHOOSE · PUSH · OPEN" : "ENCODER · CHOOSE · PUSH · DO IT";
      if (menu_group_ < 0) m.b[2] = "OPEN";
    }
    if (list_.mode == ListState::Mode::Settings) {
      m.view = list_.title;  // the page's name, then where the cursor is
      m.device.clear();
      for (auto& row : m.rows) for (auto& c : row) c = screen::Cell{};
      if (!list_.items.empty()) m.rows[0][0] = cell(list_.items[static_cast<size_t>(list_.index)], list_.notes[static_cast<size_t>(list_.index)], -1);  // K1 sets it
      m.active_row = 0;
      m.b = {"BACK", "−", "+"};
      m.acts_wide = "ENCODER PICKS · K1, PUSH OR −/+ B2 B3 CHANGE";
      if (midi_.learning()) m.acts_wide = "LEARN · TURN A KNOB, THEN A CONTROLLER";
    }
  }
  if (erase_ && overlay_.empty()) m.overlay = "ERASE · " + erase_text();
  if (copying() && overlay_.empty()) m.overlay = copy_text();
  return m;
}

/* ---------------------------------------------------------------- HELP */

std::string App::help_text(const std::string& id, const screen::Model& base) {
  static const std::map<std::string, std::string> kB = {
    {"PAGE −", "The previous page of settings."}, {"PAGE +", "The next page of settings."}, {"ENGINE", "Choose this track's engine, or a synth from a file of your own. SHIFT: PRESETS."}, {"PRESETS", "Sounds for this engine. Turn to hear each one, push keeps it, B1 goes back."}, {"KEEP", "Keep the sound that's playing."}, {"SAVE", "Save this sound as a preset, on the card."},
    {"TURN OFF", "This effect does nothing until you turn it on again. Its settings stay."}, {"TURN ON", "This effect is off. Turn it on."},
    {"NOTE", "The knobs change one step's note: which, how hard, how long, how often. Again for its next page, and then PATTERN."}, {"PATTERN", "The whole sequence: length, speed and swing, how tightly it sits on the grid, and how recording writes it."}, {"RECORD", "Record what you hear to the card. Stopped, it waits for PLAY."}, {"STOP REC", "Stop recording and save it."}, {"CANCEL", "Don't record after all."}, {"SOUND", "The knobs change the sound, on every step, or only on one that's held. Again: its next page, then the effects that are on."}, {"VALUES", "One setting across all the steps, to see and to edit. K1 or B3 picks which."}, {"NOTES", "GEN: which notes there are. Again for the next page."}, {"FEEL", "GEN: how they're played: repeats, timing and chance. Again for the next page."}, {"LOOP PART", "The part under the cursor goes round until this is pressed again."}, {"RENAME", "Give this one another name."}, {"FILL", "Plays the steps whose COND is FILL."}, {"MAP", "The knobs choose what a modulator moves. The ENCODER picks which modulator."}, {"SET UP", "This modulator's own settings: its shape, rate and amount."},
    {"BACK", "Close the list."}, {"LOAD", "Load the highlighted item."}, {"DO IT", "Do the highlighted item."},
    {"SONG", "Tap scenes in order to chain them. SHIFT: go round one part."}, {"RANDOM", "Cue a random stored scene."}, {"SOUND TO ALL", "This track's engine and effects, as they're set now, in every scene. Each scene otherwise has its own."},
    {"LATCH", "Macros keep their value after you let go."}, {"TEMP", "Tap: start temporary changes, tap again to go back. Hold it and turn the ENCODER to set how long going back takes."},
    {"RESET", "Every pad back to nothing."}, {"SETS", "What the twelve pads do: pick a set, and hear it as you turn."}, {"CHAINS", "Two or three effects at once, set up to work together. The first line saves your own."}, {"UNMAP", "Take away everything this modulator moves."}, {"STEPS", "Set the SEQ modulator's values on pads 1-12."},
    {"PRESS", "Press the last bars this track played onto its tape. The steps come off the engine, so it's free for another layer."},
    {"ADD", "Pick an effect to add at the end of the chain."}, {"DONE", "Finish what's open."}, {"LIFT", "Take the last layer off the tape, and put its steps back. ERASE + B2 wipes the tape."}, {"LIFT ALL", "These layers only come off together: a project keeps the loop, not how it was before each press. It asks first. ERASE + B2 wipes the tape."},
    {"TO: ENGINE", "Where the file goes: the engine, the tape or the disc."}, {"TO: 2ND", "Where the file goes: the second sound, which comes in when a note is held or leaned on."}, {"TO: TAPE", "Where the file goes. Tape: a loop fitted to whole bars."}, {"TO: DISC", "Where the file goes. Disc: played straight from the card, however long."},
    {"PAGE", "The next page of settings."}, {"MODS", "Tap: the modulators, picked with the ENCODER. Again: a SEQ's steps. Hold it and turn a knob to map the selected one."},
    {"CHAIN", "The track's effects. Again: the next page of the one you're on."}, {"SHAPE", "What goes round the engine's own settings: TOUCH, 2ND, LEAN, ENVELOPE and EQ. Each press is the next one."}, {"TRACKS", "Level, pan, filter and sends for each track."}, {"SCENES", "The scenes on the pads."}, {"LOOP PART", "Go round the part under the cursor."}, {"LOOP OFF", "Let the song go on."}, {"MUTE", "Mute the track the ENCODER picked."}, {"MUTED", "Unmute it."}, {"SOLO", "Solo the track the ENCODER picked."},
    {"TUNING", "The next tuning. SHIFT: this scale and root on every track."}, {"ALL TRACKS", "This scale and root on every track that takes one."}, {"PREV", "The previous Flex Beat."}, {"NEXT", "The next one."}, {"HOLD", "Turn the picked Flex Beat on until you press again."},
    {"−", "The setting's previous value."}, {"+", "The setting's next value."},
    {"BIPOLAR", "Moves both ways. Press for one way."}, {"UNIPOLAR", "Moves one way. Press for both ways."},
    {"OCT −", "Down an octave, or one tuning period."}, {"OCT +", "Up an octave, or one tuning period."}, {"TYPE", "The next tuning."},
    {"TRACK", "Level, pan, filter and sends for the track PAD BANK picked."}, {"MAIN", "The whole mix: level, compressor, EQ, bass, width and warmth."}, {"EQ", "Five bands on the whole mix."}, {"LEVELS", "Level, compressor, warmth, bass and width."}, {"PRESETS", "Settings to start from. Turning plays each one, and the first line saves yours."},
    {"MONITOR", "Hear the input through this track."}, {"GEN", "Open GEN, this track's algorithmic sequencer."}};
  static const std::map<std::string, std::string> kButtons = {
    {"SAMPLE", "In STEPS, hold it and the pads play the sound: what you play is what a step writes. SOUND: the pads play the focused track, the knobs shape its engine. B3 or a push on an empty track picks the engine. SHIFT: INPUT CONFIG."},
    {"SEQ RECORD", "Pads write notes and pressure, knobs write locks. A drum pattern goes round; anything else runs on until you press it again (REC LENGTH, in the MENU under RECORDING). SHIFT: RECALL, which keeps the notes you just played as steps, though nothing was recording."},
    {"SEQ", "STEPS: this track's pattern, a step to a pad, with its sound still on the knobs. Hold a step to change only that one. Again: SCENES. SHIFT: STEP EDIT, where the knobs are for one step and not for all of them. Again: all of them. SHIFT and the ENCODER: move the steps earlier or later. SHIFT and SEQ RECORD: what you just played becomes steps, though nothing was recording. ERASE + SEQ RECORD forgets it."},
    {"PAD FX", "PERFORM: twelve macros under pressure, and the engine's actions. Hold it on another screen to play them from there. SHIFT: FLEX BEAT."},
    {"KNOB FX", "EFFECTS: the ENCODER picks from the chain, and the pads still play. Hold it and tap a pad to pick a slot (1-12) or modulator (13-16). SHIFT: choose the effect for the selected slot."},
    {"MUTE", "MIX: the ENCODER picks the track, a push or B3 mutes it, SHIFT and B3 solos it. B1 is the tracks, B2 the whole mix, with RECORD on its last page. Hold it on another screen and tap pads 1-4 to mute, 5-8 to solo. SHIFT: unmute all."},
    {"16 LEVELS", "Lays the pads out as a scale, with root, scale and octave on the knobs. SHIFT: TYPE, scale, velocity, tune or filter."},
    {"KIND", "Only the basses, or the kits, or the ones you've starred: each press is the next kind. SHIFT and a push stars one."}, {"HEAR", "How loud a file plays before you load it. All the way down is off."},
    {"CHOP", "Puts slices of the sample on the pads (SAMPLER, STRETCH). SHIFT: NOTE ON, slices held or played out."},
    {"NOTE REPEAT", "The arp. Press to latch it, or hold it to play it while held. SHIFT: triplets."},
    {"PAD BANK", "Picks the track, A to D. Hold it and tap pad 1-4 to jump. In SCENES it picks the scene bank."},
    {"SAMPLE RECORD", "RECORD: the ENCODER picks the track, push records into it. SHIFT: RECALL, the last 25 seconds of input."},
    {"TAP TEMPO", "Tap the tempo; hold it and turn the ENCODER to set it. SHIFT: METRONOME and COUNT-IN."},
    {"PLAY", "Play from the top, with a bar of count-in when it's on and SEQ RECORD is armed. SHIFT: CONTINUE."},
    {"SAMPLE SELECT", "BROWSE the card's samples. SHIFT: save this track's sample."},
    {"ERASE", "Hold it and tap a pad or turn a knob to clear or reset it. SHIFT and ERASE: hold both and tap where a copy goes, or let go for a list."},
    {"SHIFT", "Hold it for what's printed under each control, and K1-K3's second set. A dark button or pad does nothing on this track. Tap it by itself for a menu of this screen's jobs. SHIFT + ENCODER PUSH: the whole MENU, or leave HELP."}};
  if (id.size() == 2 && id[0] == 'B' && id[1] >= '1' && id[1] <= '3') {
    const std::string& b = base.b[static_cast<size_t>(id[1] - '1')];
    std::string key = b.size() > 3 && b.substr(b.size() - 3) == " ON" ? b.substr(0, b.size() - 3) : b;
    if (key.rfind("LAUNCH", 0) == 0) return b + ": how a cued scene waits to start. Press to change.";
    auto it = kB.find(key);
    return b + ": " + (it != kB.end() ? it->second : (b == "—" ? "nothing here." : "picks that option."));
  }
  if (id == "K1" || id == "K2" || id == "K3") {
    const int col = id[1] - '1';
    const auto& c0 = base.rows[0][static_cast<size_t>(col)];
    const auto& c1 = base.rows[1][static_cast<size_t>(col)];
    if (c0.label.empty() && c1.label.empty()) return "Nothing on this knob here.";
    return "Turns " + (c0.label.empty() ? std::string("nothing") : c0.label) + (c1.label.empty() ? "" : "; with SHIFT, " + c1.label) + ". It catches: nothing changes until it reaches the value.";
  }
  if (id == "ENCODER") return "Steps through what this screen is a list of; push does it. Hold PAD BANK and turn: the track. SHIFT + push: the MENU.";
  if (id == "FADER") return "Each screen has its own job for it, picked there with SHIFT + pad 9: the level on SOUND and MIX, velocity in STEPS, an effect's WET, a modulator's amount. SHIFT + fader plays the FADER modulator, on any screen. It catches, like the knobs.";
  if (id == "-" || id == "+") return std::string(id == "-" ? "Back" : "On") + " one page, slot, scene or item. SHIFT: " + (id == "-" ? "undo." : "redo.");
  if (id[0] == 'P' && id.size() <= 3 && std::isdigit(static_cast<unsigned char>(id[1]))) {
    const int p = std::atoi(id.c_str() + 1);
    switch (view_) {
      case View::Sound: return "Plays the track. How hard, how long and how it's leaned on all shape the sound: see TOUCH, on B2.";
      case View::Effects: return "Plays the track's sound. With KNOB FX held: " + (p >= 13 ? std::string("Modulator ") + kGlyph[p - 13] + ": tap to edit it; hold it and turn a knob to map it." : p == 1 ? "The engine." : "Slot " + std::to_string(p) + " of the chain: tap to edit. Hold and tap another slot to move it. ERASE + pad removes it.");
      case View::Scene: return "Scene " + std::to_string(scene_bank_ * 16 + p) + ": tap to cue, or to store if empty. ERASE + pad clears.";
      case View::Perform: return p >= 13 ? "The engine's action, with pressure." : "Macro " + std::to_string(p) + ": pressure sets it.";
      case View::Mix: return p <= 4 ? "Mute this track." : p <= 8 ? "Solo this track." : p <= 12 ? "Monitor the input on this track." : "Nothing.";
      case View::Record: return p <= 4 ? "Record into track " + std::to_string(p) + "; tap again to stop." : "Nothing.";
      case View::Step: return "Step " + std::to_string(step_page_ * 16 + p) + (step_vals_ ? ": tap to pick it and hear it. The ENCODER's push turns it on or off." : step_edit_ ? ": tap to add it, or to pick it if it's there. The ENCODER's push takes it away." : ": tap to add or take away. Hold it and turn a knob to change only this step; hold it and tap a later one, and the note lasts until there. ERASE + pad clears it.");
      default: return "";
    }
  }
  if (auto it = kButtons.find(id); it != kButtons.end()) return it->second;
  for (const auto& l : params::kLabelHelp)
    if (id == l.label) return std::string(l.magpie) + (l.shift[0] ? std::string(". SHIFT: ") + l.shift : "") + ".";
  return id;
}

void App::fill_help(screen::Model& m) {
  m.vis = screen::Model::Vis::Help;
  m.view = "HELP · " + m.view;
  m.items = {help_title_.empty() ? "PRESS ANY CONTROL" : help_title_,
             help_body_.empty() ? "Each control explains itself instead of acting." : help_body_};
  m.help_hit = help_hit_;
  m.help_on = {"SAMPLE", "SEQ", "PAD FX", "KNOB FX", "MUTE", "16 LEVELS", "SHIFT", "ERASE", "FADER", "-", "+", "PLAY", "STOP", "TAP TEMPO",
               "SEQ RECORD", "SAMPLE SELECT", "SAMPLE RECORD", "LOOP", "CHOP", "PAD BANK", "NOTE REPEAT", "DISPLAY", "ENCODER"};
  for (int i = 0; i < 3; ++i) if (m.b[static_cast<size_t>(i)] != "—") m.help_on.push_back("B" + std::to_string(i + 1));
  for (int c = 0; c < 3; ++c) if (!m.rows[0][static_cast<size_t>(c)].label.empty() || !m.rows[1][static_cast<size_t>(c)].label.empty()) m.help_on.push_back("K" + std::to_string(c + 1));
  for (int p = 1; p <= 16; ++p) m.help_on.push_back("P" + std::to_string(p));
  m.acts_wide = "SHIFT + ENCODER PUSH LEAVES HELP";
  m.overlay.clear();
}

/* ---------------------------------------------------------------- lights */

std::array<App::PadLook, 16> App::pad_looks() {  // engine lock held
  std::array<PadLook, 16> L{};
  auto set = [&](int pad, uint32_t rgb, int tier) { L[static_cast<size_t>(pad - 1)] = {rgb, tier}; };
  const uint32_t tc = palette::kTrack[t_];
  if (copying() && view_ != View::Step && view_ != View::Scene) { for (int t = 0; t < 4; ++t) set(t + 1, palette::kTrack[t], t == t_ ? 1 : 3); return L; }  // where a copy can go
  if (shift() && !copying() && !(shift_turned_ && pads_play())) { for (int p = 1; p <= 16; ++p) { const int k = shift_pad_state(p); set(p, kWhite, k == 2 ? 3 : k); } return L; }  // bright: on. Dark: nothing to do on this track
  if (held_[static_cast<size_t>(Button::PadBank)]) { for (int t = 0; t < 4; ++t) { set(t + 1, palette::kTrack[t], t == t_ ? 3 : 1); if (view_ != View::Scene) set(t + 5, palette::kTrack[t], e_.on_other(t) ? 3 : e_.has_other(t) ? 2 : 1); } return L; }
  auto& tr = e_.track(t_);
  const auto lent = lending();
  switch (picking_scene() ? View::Scene : lent ? *lent : (view_ == View::Effects && !mod_steps_ && !fx_down_) || borrowed(now_) || writing() ? View::Sound : view_) {  // in EFFECTS the pads play, so they light the same
    case View::Sound: {
      auto* s = tr.source();
      const bool chopped = chop_ && s && (s->id() == "sampler" || s->id() == "stretch");
      if (s && s->id() == "empty") { for (int p = 1; p <= 16; ++p) set(p, kWhite, 1); break; }  // any pad adds a sound
      const int n = runs_free(s) ? 16 : chopped ? chop_n_ : 16;
      const int per = is_tuned(s) ? dsp::degrees_per_period(s->tuning()) : 7;
      for (int p = 1; p <= 16; ++p) {
        const bool held = held_notes_[static_cast<size_t>(p - 1)] != -9999;
        if (p > n) continue;
        bool root = false;
        if (!runs_free(s) && !chopped) {
          if (s && s->id() == "strike") root = p <= 8;
          else if (s && s->slices()) { if (s->id() != "mosaic" && keys_note(p) >= s->slices()) continue; root = (p - 1) % 4 == 0; }  // dark: no piece there
          else if (is_tuned(s)) { const int note = keys_note(p); root = ((note % per) + per) % per == 0; }
          else root = (p - 1) % 7 == 0;
        }
        if (runs_free(s) && levels_) { set(p, tc, p == loop_was_[static_cast<size_t>(t_)].pad ? 3 : p == (levels_type_ == 1 || levels_type_ == 3 ? 16 : 8) ? 2 : 1); continue; }
        set(p, held && e_.seq_rec && (e_.playing() || writing()) ? palette::kRecPad : tc, held ? 3 : root ? 2 : 1);  // red: being recorded
      }
      break;
    }
    case View::Effects: {
      if (mod_steps_) {
        auto& md = tr.mods[static_cast<size_t>(mod_sel_)];
        for (int i = 0; i < 12; ++i) set(i + 1, tc, i == mod_step_sel_ ? 3 : md.steps[static_cast<size_t>(i)] > 0.5f ? 2 : 1);
      } else {
        const int n = static_cast<int>(tr.lane.size());
        for (int i = 0; i < 12; ++i) {
          if (i < n) set(i + 1, i == 0 ? tc : kWhite, i == pos_ && !mod_edit_ ? 3 : tr.bypass[static_cast<size_t>(i)] ? 1 : 2);
          else if (i == n && e_.has_room(t_)) set(i + 1, kWhite, 1);  // the next pad adds an effect
        }
      }
      for (int i = 0; i < 4; ++i) {
        bool mapped = false;
        for (const auto& tg : tr.mods[static_cast<size_t>(i)].targets) mapped |= tg.pos >= 0;
        set(13 + i, tc, (mod_edit_ && i == mod_sel_) || i == mod_held_ ? 3 : mapped ? 2 : 1);
      }
      break;
    }
    case View::Scene:
      for (int i = 0; i < 16; ++i) {
        int s = scene_bank_ * 16 + i;
        int tier = s == e_.playing_scene() && e_.scene_stored(s) ? 3 : s == e_.cued_scene() ? 2 : e_.scene_stored(s) ? 1 : 0;
        set(i + 1, locked_[static_cast<size_t>(s)] ? palette::kTrack[3] : kWhite, tier);
      }
      break;
    case View::Perform:
      if (flex_page_) { for (int i = 1; i <= 8; ++i) set(i, kWhite, e_.flex_mode() == i ? 3 : i == flex_sel_ ? 2 : 1); break; }
      for (int i = 0; i < 12; ++i) { float v = e_.macros()[static_cast<size_t>(i)].value; set(1 + i, kWhite, v > 0.6f ? 3 : v > 0.05f ? 2 : e_.macro_works(i) ? 1 : 0); }  // dark: that effect isn't here
      if (auto* s = tr.source())
        for (int i = 0; i < 4; ++i) {
          if (std::string(s->action_label(i)) == "—") continue;
          set(13 + i, i == 3 && s->recording() ? palette::kRecPad : tc, s->action_on(i) ? 3 : 2);
        }
      break;
    case View::Mix:
      for (int t = 0; t < 4; ++t) {
        const auto& mx = e_.track(t).mix;
        set(1 + t, palette::kTrack[t], mx.mute ? 1 : 3);   // muted: dim in its own colour (red is for recording)
        set(5 + t, kWhite, mx.solo ? 3 : 1);
        set(9 + t, kWhite, mx.monitor ? 3 : 1);
      }
      break;
    case View::Record:
      for (int t = 0; t < 4; ++t) {
        auto* s = e_.track(t).source();
        set(1 + t, s && s->recording() ? palette::kRecPad : palette::kTrack[t], s && s->recording() ? 3 : t == t_ ? 2 : 1);
      }
      break;
    case View::Step: {
      auto* s = tr.source();
      if (!engine::Engine::sequenced(s)) break;
      // Dark is empty, full is a step that plays. In between: a note still sounding (its own colour,
      // low), and in white, low, a step where only another drum plays or only a setting changes.
      const bool strike = s && s->id() == "strike";
      const int r = strike ? strike_row_ : 0;
      const int ph = e_.track_step(t_), picked = (step_edit_ || step_vals_) && held_step_ < 0 ? step_sel_ : held_step_;
      const auto& pat = tr.pattern;
      for (int i = 0; i < 16; ++i) {
        const int k = step_page_ * engine::kPageSteps + i;
        if (k >= pat.length) continue;
        const auto& row = pat.rows[static_cast<size_t>(r)];
        const bool on = row[static_cast<size_t>(k)].on;
        bool rings = false, others = pat.has_locks(k);
        for (int from = k - 1; from >= 0 && !on; --from) if (row[static_cast<size_t>(from)].on) { rings = static_cast<float>(from) + row[static_cast<size_t>(from)].steps() > static_cast<float>(k); break; }
        if (strike) for (const auto& other : pat.rows) others |= other[static_cast<size_t>(k)].on;
        if (k == picked) set(i + 1, kWhite, 3);
        else if (k == ph) set(i + 1, e_.seq_rec ? palette::kRecPad : kWhite, e_.seq_rec || on ? 3 : 2);  // recording: the step being written is red
        else if (on) set(i + 1, tc, 3);
        else if (rings) set(i + 1, tc, 1);
        else if (others) set(i + 1, kWhite, 1);
      }
      break;
    }
    default: break;
  }
  return L;
}

void App::update_lights() {
  auto g = e_.lock();
  auto led = [&](Button b, Level l) {
    auto i = static_cast<size_t>(b);
    if (sent_led_[i] == l) return;
    sent_led_[i] = l;
    auto bytes = surface::button_light(b, l);
    if (!bytes.empty()) out_.write(bytes);
  };
  auto view_led = [&](Button b, bool on) { led(b, on ? Level::Full : Level::Dim); };
  auto* s = e_.track(t_).source();
  view_led(Button::Sample, view_ == View::Sound);
  view_led(Button::Seq, view_ == View::Scene || view_ == View::Step);
  view_led(Button::PadFx, view_ == View::Perform);
  view_led(Button::KnobFx, view_ == View::Effects);
  view_led(Button::Mute, view_ == View::Mix);
  view_led(Button::Levels16, levels_);
  view_led(Button::Chop, chop_);
  view_led(Button::Shift, help_ || shift());
  view_led(Button::Erase, erase_);
  view_led(Button::NoteRepeat, e_.track(t_).arp.on);
  view_led(Button::Play, e_.playing());
  view_led(Button::SeqRecord, e_.main_recording() || e_.main_armed || e_.seq_rec);
  view_led(Button::SampleRecord, view_ == View::Record || (s && s->recording()));
  view_led(Button::SampleSelect, view_ == View::Browser);
  auto on_beat = [&] {  // where the meter's beats fall: 7/8 is two, two and three
    const auto& mt = engine::kMeters[static_cast<size_t>(e_.meter())];
    const double in = std::fmod(e_.beat(), mt.beats) / mt.click;
    if (mt.click >= 1) return std::fmod(in, 1.0) < 0.25;
    double since = in;
    for (int gr : mt.groups) if (in >= gr) since = in - gr;
    return since < 0.5;
  };
  // TAP TEMPO blinks on the beat, but never more than 3 times a second (WCAG 2.3.1)
  bool beat = e_.playing() && e_.bpm() <= 180.0f && on_beat();
  view_led(Button::TapTempo, beat);
  led(Button::Loop, Level::Dim);
  for (Button b : {Button::PadBank, Button::Minus, Button::Plus, Button::Stop}) led(b, Level::Dim);
  if (shift() && !copying()) {  // SHIFT held: bright is on, dim is there to use, dark does nothing on this track
    for (const auto& b : surface::buttons()) {
      if (b.id == Button::Shift || ((b.id == Button::SeqRecord || b.id == Button::SampleRecord) && sent_led_[static_cast<size_t>(b.id)] == Level::Full)) continue;  // red is only ever recording
      const int k = shift_job_state(b.id);
      led(b.id, k == 2 ? Level::Full : k == 1 ? Level::Dim : Level::Off);
    }
  }
  const int bank = view_ == View::Scene ? scene_bank_ : t_;  // PAD BANK A-D: the track; in SCENES, the scene bank
  if (sent_bank_ != bank + (view_ == View::Scene ? 100 : 0)) {
    for (int k = 0; k < 8; ++k) out_.write(surface::bank_light(k, k == bank ? Level::Full : Level::Off));
    sent_bank_ = bank + (view_ == View::Scene ? 100 : 0);
  }
  auto looks = pad_looks();
  for (int p = 0; p < 16; ++p) {
    auto& now = looks[static_cast<size_t>(p)];
    auto& was = sent_pads_[static_cast<size_t>(p)];
    if (now.rgb == was.rgb && now.tier == was.tier) continue;
    was = now;
    static constexpr float kTier[4] = {0.0f, 0.15f, 0.45f, 1.0f};  // three brightness tiers, never hue alone
    float k = kTier[std::clamp(now.tier, 0, 3)];
    auto ch = [&](int sh) { return static_cast<uint8_t>(static_cast<float>((now.rgb >> sh) & 0xFF) * k); };
    out_.write(surface::pad_colour(p + 1, ch(16), ch(8), ch(0)));
  }
}

}  // namespace magpie
