// The pads, on every screen, and the slots they are in EFFECTS.
#include <sys/stat.h>

#include <algorithm>
#include <cmath>

#include "dsp/scales.hpp"
#include "dsp/slicers.hpp"
#include "dsp/sources.hpp"
#include "engine/disk.hpp"
#include "engine/files.hpp"
#include "ui/app.hpp"

namespace magpie {
using surface::Button;
using surface::Event;

// EFFECTS: a slot pad selects that position (pad 1 is the engine). The pad after the
// last effect adds one; holding a slot and tapping another moves it there.
void App::effects_slot(int p) {
  auto& tr = e_.track(t_);
  const int n = static_cast<int>(tr.lane.size());
  mod_edit_ = false; mod_steps_ = false;
  if (p >= n) {
    if (p == n && e_.has_room(t_)) { add_at_ = std::clamp(pos_ + 1, tr.second() ? 2 : 1, n); open_list(ListState::Mode::Add); }  // straight after the selected slot
    else say(e_.has_room(t_) ? "EMPTY · THE NEXT PAD ADDS AN EFFECT" : "FOUR EFFECTS IS THE MOST · ERASE + ITS PAD TAKES ONE OUT");
    return;
  }
  if (erase_) { erase_lane(p); return; }
  pos_ = p;
  for (auto& k : knob_) k = Pickup{};
}

void App::erase_lane(int p) {
  auto& tr = e_.track(t_);
  pos_ = p;
  if (p == 0) { say("THE ENGINE STAYS · A PUSH SWAPS IT"); return; }
  auto* d = tr.lane[static_cast<size_t>(p)].get();
  std::string name = d->spec().name;
  e_.remove(t_, p);
  pos_ = p - 1;
  if (e_.fx_count(t_) == 0) land_on_effects();
  else if (pos_ == 0 || (pos_ == 1 && e_.track(t_).second())) ++pos_;  // the next one along, rather than the sound
  for (auto& k : knob_) k = Pickup{};
  say("REMOVED " + name);
}

/* ---------------------------------------------------------------- pads */

// PAD TOUCH: LIGHT gets a hard hit or a full lean out of less force, FIRM asks for more.
float App::touch_curve(int value) const {
  const float x = std::clamp(static_cast<float>(value) / 127.0f, 0.0f, 1.0f);
  return pad_touch_ == 0 ? std::pow(x, 0.55f) : pad_touch_ == 2 ? std::pow(x, 1.6f) : x;
}

void App::pad(int p, bool down, int value, int64_t now) {
  const float vel = full_level_ ? 1.0f : std::max(0.05f, touch_curve(value));
  if (!down && perform_on_[static_cast<size_t>(p - 1)]) { let_go_of_perform(p); return; }  // whatever screen I'm on by now
  if (!down && fx_pad_[static_cast<size_t>(p - 1)]) { fx_pad_[static_cast<size_t>(p - 1)] = false; effects_pad(p, false); return; }
  if (!down && shift_job_ == p) {  // SHIFT + pad does what's printed under it when the pad's let go: some of those jobs open screens
    shift_job_ = 0;
    if (whole(shift_job_at_, now) && turned_at_ < shift_job_at_) shift_pad(p);
    else ++phantoms_["SHIFT + pad, not a whole press"];
    return;
  }
  if (down && copying()) { copy_used_ = true; copy_to(p); lent_[static_cast<size_t>(p - 1)] = true; return; }
  if (!down && lent_[static_cast<size_t>(p - 1)]) { lent_[static_cast<size_t>(p - 1)] = false; return; }
  if (down && shift() && !(shift_turned_ && pads_play())) {
    if (guard_ && now < quiet_at_) { say("IGNORED SHIFT + PAD " + std::to_string(p) + " · A KNOB WAS TURNING", 1200); return; }
    shift_job_ = p; shift_job_at_ = now;
    return;
  }
  const bool ends = !down && held_notes_[static_cast<size_t>(p - 1)] != -9999;  // whatever screen it was played on, and whatever's open now
  if (help_ && !ends) { if (down) explain("P" + std::to_string(p), "PAD " + std::to_string(p)); return; }
  if (down && bank_held(now)) {  // PAD BANK + pad: jump to a track (or a scene bank)
    bank_used_ = true; bank_at_ = now;
    if (view_ == View::Scene && p <= 8) { scene_bank_ = p - 1; say(std::string("SCENE BANK ") + "ABCDEFGH"[scene_bank_]); }
    else if (view_ != View::Scene && p <= 4) { set_track(p - 1); bank_to_sound(); }
    else if (view_ != View::Scene && p <= 8) swap_sound(p - 5);
    return;
  }
  if (!down && view_ != View::Sound && held_notes_[static_cast<size_t>(p - 1)] != -9999) {
    sound_pad(p, false, 0);
    auto g = e_.lock();
    if (writing() && !e_.playing() && !any_note_held()) write_down();
    return;
  }  // played on another screen: it still ends here
  if (view_ == View::Browser && list_.mode == ListState::Mode::Browser) {  // choosing a file for a drum: its pad says which, and plays it
    auto* st = dynamic_cast<dsp::Strike*>(e_.track(t_).source());
    if (!st || !down) return;
    auto g = e_.lock();
    st->select((p - 1) % 8); strike_row_ = (p - 1) % 8;
    load_to_ = kSlot + strike_row_;
    st->note_on(p - 1, vel); st->note_off(p - 1);
    say("INTO " + load_name(load_to_), 900);
    return;
  }
  switch (view_) {
    case View::Sound:
      if (down && erase_ && e_.track(t_).source()->id() != "empty" && !runs_free_now()) { clear_note(p); break; }
      sound_pad(p, down, vel);
      break;
    case View::Effects:
      if (mod_steps_ && p <= 12) { mod_seq_pad(p, down, vel); break; }
      if (down && fx_down_ && !held_for_pads(false, fx_at_, now)) fx_down_ = false;
      if (down && fx_down_) { fx_at_ = now - 12; fx_used_ = fx_pad_[static_cast<size_t>(p - 1)] = true; effects_pad(p, true); break; }  // KNOB FX held: the chain and the modulators
      if (down && erase_) { clear_note(p); break; }
      sound_pad(p, down, vel);  // the pads play here too, so I can hear what I turn
      break;
    case View::Scene: scene_pad(p, down); break;
    case View::Perform: if (down) { perform_on_[static_cast<size_t>(p - 1)] = flex_page_ ? 2 : 1; perform_t_ = t_; perform_pad(p, true, vel); } break;  // the release is let_go_of_perform's
    case View::Mix: mix_pad(p, down); break;
    case View::Record: record_pad(p, down); break;
    case View::Step:
      if (down && borrowed(now)) {  // SAMPLE held: the pads are the sound's, for picking what the steps write
        taps_[static_cast<size_t>(Button::Sample)].at = now - 12;
        sound_pad(p, true, vel);
        auto g = e_.lock();
        if (auto* st = dynamic_cast<dsp::Strike*>(e_.track(t_).source())) strike_row_ = st->selected();
        break;
      }
      if (down && !erase_ && writing()) {
        auto g = e_.lock();
        auto* st = dynamic_cast<dsp::Strike*>(e_.track(t_).source());
        const int note = st ? ((keys_note(p) % 16) + 16) % 16 : 0;
        if (!any_note_held()) { write_hits_.fill(0); write_press_.clear(); press_now_.fill(0); }
        write_hits_[static_cast<size_t>(note)] = vel;
        if (e_.track(t_).source()->id() == "stretch") { g.unlock(); step_pad(p, down); break; }  // it has no notes: its steps are hits
        g.unlock();
        sound_pad(p, true, vel);
        g.lock();
        if (st) strike_row_ = st->selected();
        break;
      }
      step_pad(p, down);
      break;
    default: break;
  }
}

void App::let_go_of_perform(int p) {
  auto g = e_.lock();
  auto& what = perform_on_[static_cast<size_t>(p - 1)];
  if (what == 2) { if (e_.flex_mode() == p) e_.flex(engine::Engine::kFlexOff); }
  else if (p <= 12) { if (!latch_) e_.macros()[static_cast<size_t>(p - 1)].value = 0; }
  else if (auto* s = e_.track(perform_t_).source(); s && !(p == 16 && runs_free_now()) && std::string(s->action_label(p - 13)) != "—") s->action(p - 13, false, 0);
  what = 0;
}

void App::pad_pressure(int p, int value) {
  const float pr = touch_curve(value);
  auto g = e_.lock();
  press_now_[static_cast<size_t>(p - 1)] = static_cast<uint8_t>(std::lround(pr * 127));
  if ((view_ == View::Sound || view_ == View::Effects || view_ == View::Step) && held_notes_[static_cast<size_t>(p - 1)] != -9999) e_.pressure(t_, held_notes_[static_cast<size_t>(p - 1)], pr);
  if ((view_ == View::Perform && !flex_page_) || (view_ != View::Perform && perform_on_[static_cast<size_t>(p - 1)] == 1)) {
    if (p <= 12) e_.macros()[static_cast<size_t>(p - 1)].value = latch_ ? std::max(e_.macros()[static_cast<size_t>(p - 1)].value, pr) : pr;
    else if (auto* s = e_.track(t_).source()) s->pressure(0, pr);
  }
}

void App::looper_or_stream_rec(dsp::Device* s, std::unique_lock<std::mutex>& g) {
  if (auto* st = dynamic_cast<dsp::Stream*>(s); st && (st->card_recording() || st->memory_bytes() == 0 || st->disk())) {
    if (st->card_recording()) {  // stop: finish the file (without the lock), then play it like any loaded file
      auto rec = std::static_pointer_cast<files::DiskRecorder>(st->take_recorder());
      const size_t used = files::memory_in_use(e_);
      const size_t free_bytes = files::kMemoryBudget > used ? files::kMemoryBudget - used : 0;
      const double secs = rec->seconds();
      const bool full = rec->failed();
      g.unlock();
      std::string err;
      const bool ok = rec->finish(&err);
      files::Loaded got;
      if (ok) got = files::prepare_sample(rec->path(), true, free_bytes);
      g.lock();
      const std::string name = rec->path().substr(rec->path().rfind('/') + 1);
      if (!ok) { say("TAKE FAILED: " + err, 2500); return; }
      if (e_.track(t_).source() == st) {
        if (got.disk) st->set_disk(got.disk);
        else if (got.sample) st->set_sample(got.sample);
      }
      const int t = static_cast<int>(secs);
      char len[24]; std::snprintf(len, sizeof len, "%d:%02d", t / 60, t % 60);
      say(std::string(full ? "CARD FULL · " : "") + "TAKE " + len + " SAVED AS " + name, 2500);
      return;
    }
    // start: a new file in MAGPIE/samples, named for the track and numbered
    const std::string dir = files::sd_root() + "/MAGPIE/samples";
    std::string path;
    for (int n = 1; n < 10000; ++n) {
      char b[48]; std::snprintf(b, sizeof b, "/TAKE-T%d-%03d.wav", t_ + 1, n);
      struct stat sb {};
      if (::stat((dir + b).c_str(), &sb) != 0) { path = dir + b; break; }
    }
    g.unlock();
    ::mkdir((files::sd_root() + "/MAGPIE").c_str(), 0755); ::mkdir(dir.c_str(), 0755);
    std::string err;
    auto rec = path.empty() ? nullptr : files::DiskRecorder::open(path, &err);
    g.lock();
    if (!rec) { say("CAN'T RECORD TO THE CARD: " + (err.empty() ? std::string("NO FREE NAME") : err), 2500); return; }
    if (e_.track(t_).source() != st) return;
    st->set_recorder(rec);
    say("RECORDING TO THE CARD · " + path.substr(path.rfind('/') + 1), 1500);
    return;
  }
  auto* lp = dynamic_cast<dsp::Looper*>(s);
  if (lp && !s->recording() && s->memory_bytes() == 0) {
    const double secs = lp->planned_seconds(static_cast<double>(e_.bpm()));
    const auto need = static_cast<size_t>(secs * dsp::kSr) * 8;
    const size_t used = files::memory_in_use(e_);
    const size_t free_bytes = files::kMemoryBudget > used ? files::kMemoryBudget - used : 0;
    if (need > free_bytes) { say("TAPE NEEDS " + std::to_string(need >> 20) + " MB, " + std::to_string(free_bytes >> 20) + " MB FREE · SHORTEN TAPE", 2500); return; }
  }
  const bool was_free = lp && lp->free_length() && s->recording();
  s->action(3, true, 1);
  if (lp && lp->recording()) say(lp->free_length() ? "RECORDING · REC AGAIN SETS THE LOOP" : "RECORDING", 1500);
  else if (was_free) say("LOOP SET", 900);
  else say(s->recording() ? "RECORDING" : "RECORD STOPPED");
}

}  // namespace magpie
