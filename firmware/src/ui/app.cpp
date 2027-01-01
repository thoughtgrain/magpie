// The middle of the UI: what comes in from the panel is handed on, and the clock ticks. Also which screen and track I'm on.
//   buttons.cpp  what each button, the ENCODER and − + do      knobs.cpp  K1-K3 and the fader
//   lists.cpp    lists: engines, effects, samples, projects    pads.cpp   the pads, and EFFECTS' slots
//   edits.cpp    undo, and the edits it can take back          views.cpp  what the screen and the lights show
#include <filesystem>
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

App::App(engine::Engine& e, surface::Port& out) : e_(e), out_(out), midi_(e) {
  held_notes_.fill(-9999);
  for (auto& l : sent_led_) l = surface::Level::Off;
  for (auto& p : sent_pads_) p.tier = -1;
}
void App::say(std::string s, int64_t ms) { overlay_ = std::move(s); overlay_until_ = now_ + ms; }

void App::explain(const std::string& id, const std::string& title) {
  auto g = e_.lock();
  help_hit_ = id;
  help_title_ = title;
  screen::Model base = view_model();
  help_body_ = help_text(id, base);
}

void App::start() {
  if (blank_.empty()) blank_ = files::pack(e_, "").text;  // before anything is opened: what NEW PROJECT goes back to
  scan_modules(); load_settings(); e_.set_cores(three_cores_ ? 3 : 1); if (engine::Engine::classic_tracks && !touched_) { auto g = e_.lock(); e_.dress_tracks(true); } offer_recovery(); update_lights(); }

void App::shutdown() {
  if (trace_) for (const auto& [what, n] : phantoms_) std::fprintf(stderr, "magpie: nobody did these, %d times: %s\n", n, what.c_str());
  for (const auto& b : surface::buttons()) { auto bytes = surface::button_light(b.id, surface::Level::Off); if (!bytes.empty()) out_.write(bytes); }
  for (int p = 1; p <= 16; ++p) out_.write(surface::pad_colour(p, 0, 0, 0));
  for (int k = 0; k < 8; ++k) out_.write(surface::bank_light(k, surface::Level::Off));
  auto g = e_.lock();
  e_.stop();
  g.unlock();
  std::string err;  // leaving mustn't lose anything: it's in PROJECT next time, and so is the one before
#if !defined(__wasm__)  // the browser has no card
  if (touched_) {
    std::error_code ec;
    const std::filesystem::path dir = files::projects_dir();
    if (std::filesystem::exists(dir / "LAST-SESSION", ec)) {
      std::filesystem::remove_all(dir / "LAST-SESSION-2", ec);
      std::filesystem::rename(dir / "LAST-SESSION", dir / "LAST-SESSION-2", ec);
    }
  }
#endif
  bounce_stop_ = export_stop_ = true;
  if (exporting_.joinable()) exporting_.join();
  if (bouncing_.joinable()) bouncing_.join();
  if (touched_ && !files::save_project(e_, "LAST-SESSION", &err)) std::fprintf(stderr, "magpie: last session not saved: %s\n", err.c_str());
  else autosave_done();  // if that didn't work, AUTOSAVE stays, and the next start offers it
  if (saving_.joinable()) saving_.join();
  g.lock();
  for (int t = 0; t < engine::kTracks; ++t) {
    auto* s = e_.track(t).source();
    if (!s) continue;
    s->all_off();
    if (auto rec = s->take_recorder()) {  // a take still going: finish the file so its header is right
      g.unlock();
      std::static_pointer_cast<files::DiskRecorder>(rec)->finish(nullptr);
      g.lock();
    }
  }
}

/* ---------------------------------------------------------------- dispatch */

// While K1-K3 are really turning, nothing else may turn the page or change the screen: a hand on
// a knob is easily on a button too, and the panel may send things nobody pressed.
bool App::stray(const Event& ev, int64_t now) {
  using T = Event::Type;
  if (ev.type == T::Absolute) {
    const int c = ev.control == surface::Control::K1 ? 0 : ev.control == surface::Control::K2 ? 1 : ev.control == surface::Control::K3 ? 2 : -1;
    if (c < 0) return false;
    // A value this knob hasn't just had is a turn, however small. A resting pot flickers between two
    // values, and those it has just had.
    auto& v = turn_from_[static_cast<size_t>(c)];
    if (v[0] < 0) { v = {ev.value, ev.value}; return false; }  // where it was when MAGPIE started
    if (ev.value != v[0] && ev.value != v[1]) {
      v = {v[1], ev.value};
      const int64_t gap = now - turned_at_;
      turned_ = true;
      turned_at_ = now;
      quiet_at_ = now + (gap < 1200 ? std::clamp<int64_t>(gap * 5 / 2, 300, 1500) : 1000);  // a slow turn is still a turn between its clicks. After the first one I can't know how slow it is, so I wait longest; quick clicks shorten it
    }
    return false;
  }
  if (!guard_) return false;
  if (ev.type == T::ButtonUp) { bool& s = stray_[static_cast<size_t>(ev.button)]; const bool was = s; s = false; return was; }
  if (ev.type == T::PadDown) pad_at_ = now;
  if (ev.type == T::ButtonDown) stray_[static_cast<size_t>(ev.button)] = false;  // a new press: whatever came of the last one is over, or its release would be lost and the button stuck down
  // the ENCODER and −/+ are right beside the pads: a hard hit brushes them
  // A brush is one click, or comes with the hit. Holding a pad to hear a sound while I turn through its effects
  // is on purpose, and shows as a second click the same way: from there on it turns as usual. A pad that says
  // nothing any more (no hit, no pressure) isn't a hand, so it holds nothing back.
  if (ev.type == T::PadPressure && ev.value > 0) leaned_at_ = now;
  const bool free = view_ == View::Step || taps_[static_cast<size_t>(Button::Seq)].down || list_.mode != ListState::Mode::None || fx_down_ || bank_held(now);
  const bool just_hit = !free && now - pad_at_ < 250, playing_pads = just_hit || (!free && any_note_held() && now - std::max(pad_at_, leaned_at_) < 600);
  if (ev.type == T::Encoder && playing_pads) {
    if (held_[static_cast<size_t>(Button::TapTempo)]) return false;
    const int way = ev.delta > 0 ? 1 : -1;
    const bool again = !just_hit && way == nudge_ && now - nudge_at_ < 700;
    nudge_ = just_hit ? 0 : way; nudge_at_ = now;
    if (!again) return true;
  }
  if (playing_pads && ev.type == T::ButtonDown && (ev.button == Button::EncoderPush || ev.button == Button::Minus || ev.button == Button::Plus)) return stray_[static_cast<size_t>(ev.button)] = true;
  if (now >= quiet_at_) return false;
  if (ev.type == T::Encoder) return !held_[static_cast<size_t>(Button::TapTempo)];
  if (ev.type != T::ButtonDown) return false;
  if (ev.button == Button::TapTempo && shift()) return stray_[static_cast<size_t>(ev.button)] = true;  // tapping is fine; SHIFT + TAP opens METRONOME
  switch (ev.button) {
    case Button::B1: case Button::B2: case Button::B3: case Button::EncoderPush: case Button::Minus: case Button::Plus: case Button::PadBank:
    case Button::Sample: case Button::Seq: case Button::PadFx: case Button::KnobFx: case Button::Mute: case Button::SampleSelect: case Button::SampleRecord:
    case Button::Levels16: case Button::Chop: case Button::NoteRepeat: case Button::Loop:
      stray_[static_cast<size_t>(ev.button)] = true;
      return true;
    default: return false;  // SHIFT, ERASE, PLAY, STOP, TAP and SEQ RECORD belong with a turning knob
  }
}

bool App::phantom(const Event& ev, int64_t now) {
  if (!guard_) return false;
  using T = Event::Type;
  auto out = [&](const char* what) { ++phantoms_[what]; return true; };
  if (ev.type == T::Absolute) {
    const int c = ev.control == surface::Control::K1 ? 0 : ev.control == surface::Control::K2 ? 1 : ev.control == surface::Control::K3 ? 2 : ev.control == surface::Control::Fader ? 3 : -1;
    if (c < 0) return false;
    auto& r = readings_[static_cast<size_t>(c)];
    const int by = ev.value - r.last, dir = by > 0 ? 1 : by < 0 ? -1 : 0;
    const bool near = r.last < 0 || std::abs(by) <= 16, going = dir == r.dir && now - r.at < 150;  // a real turn passes through what's between
    const bool agreed = r.held >= 0 && (std::abs(ev.value - r.held) <= 16 || (r.held - r.last) * (ev.value - r.held) > 0);
    if (!near && !going && !agreed) { r.held = ev.value; return out("knob readings far from the last, alone"); }
    r = Reading{ev.value, -1, dir ? dir : r.dir, now};
    return false;
  }
  if (ev.type == T::ButtonDown || ev.type == T::ButtonUp) {
    bool& in = pressed_[static_cast<size_t>(ev.button)];
    const bool was = in;
    in = ev.type == T::ButtonDown;
    return !in && !was && out("buttons let go that were never pressed");
  }
  if (ev.type != T::PadDown && ev.type != T::PadUp && ev.type != T::PadPressure) return false;
  if (ev.type != T::PadPressure) shook_at_ = now;  // even one too light to count
  bool& gone = pad_out_[static_cast<size_t>(ev.pad - 1)];
  if (ev.type == T::PadDown) {
    const bool light_hands = pad_touch_ == 0;  // TEXT AND TOUCH: LIGHT. Then a light hit is meant
    const bool turning = now - turned_at_ < 400;
    const bool picks = view_ == View::Record || list_.mode != ListState::Mode::None || bank_held(now);  // it would record over something, or change track. That takes a hit nobody could doubt
    const bool light = ev.value < (light_hands ? 5 : 10) || (turning && ev.value < (picks ? light_hands ? 25 : 50 : light_hands ? 20 : 30));
    gone = light && held_notes_[static_cast<size_t>(ev.pad - 1)] == -9999;  // one that's already down keeps its release, or its note would never end
    if (gone) light_[static_cast<size_t>(ev.pad - 1)] = {ev.value, now};
    return light && out(turning ? "light pad hits while a knob turned" : "pad hits too light to be one");
  }
  if (gone && ev.type == T::PadPressure && ev.value >= 12 && now - light_[static_cast<size_t>(ev.pad - 1)].at >= 8) {  // a shaken pad isn't pressed: there's a finger on it after all, so it plays
    gone = false;
    now_ = now;
    ++phantoms_["light hits that turned out to be a finger"];
    if (!help_) pad(ev.pad, true, std::max(light_[static_cast<size_t>(ev.pad - 1)].vel, ev.value), now);
    return false;
  }
  const bool was = gone;
  if (ev.type == T::PadUp) gone = false;
  return was;
}

bool App::deferred(const Event& ev, int64_t now) {
  using T = Event::Type;
  if (guard_ && b2_held_ && !b2_used_ && !map_latch_ && now - b2_down_ > 4000 && (turned_ || ev.type == T::Encoder)) b2_held_ = false;  // held this long and never used: nobody's holding it
  const bool is_button = ev.type == T::ButtonDown || ev.type == T::ButtonUp;
  bool taps = false;  // the buttons that take me somewhere
  if (is_button) switch (ev.button) {
    case Button::B1: case Button::B2: case Button::B3: case Button::Sample: case Button::Seq: case Button::PadFx: case Button::KnobFx:
    case Button::Mute: case Button::SampleSelect: case Button::SampleRecord: case Button::Levels16: case Button::Chop: case Button::Loop: taps = true; break;
    default: break;
  }
  auto press = [&](Button b) {  // as things were when it went down
    auto& t = taps_[static_cast<size_t>(b)];
    auto& sh = held_[static_cast<size_t>(Button::Shift)];
    const bool was_shift = sh, was_erase = erase_;
    sh = t.shift; erase_ = t.erase;
    now_ = now;
    button(b, true, now);
    sh = was_shift; erase_ = was_erase;
  };
  if (!taps && (pick_scene(ev, now) || lend_pads(ev, now))) return true;
  if (!taps) {
    auto& fx = taps_[static_cast<size_t>(Button::KnobFx)];
    // Only in EFFECTS: from anywhere else, one KNOB FX nobody pressed would make the next pad I hit open this screen
    if (fx.down && !fx.spoiled && !fx_down_ && view_ == View::Effects && held_for_pads(fx.doubt, fx.at, now) && (ev.type == T::PadDown || ev.type == T::Encoder)) { press(Button::KnobFx); fx_used_ = true; }  // held for a pad or a turn: that's its other use, so it opens now
    if (ev.type == T::PadDown || ev.type == T::Encoder || turned_ || (ev.type == T::ButtonDown && ev.button != Button::Shift && ev.button != Button::Erase))
      for (auto& t : taps_) t.spoiled = true;
    if (turned_ && push_held_ && view_ == View::Effects) push_used_ = true;
    return false;
  }
  auto& t = taps_[static_cast<size_t>(ev.button)];
  if (auto& seq = taps_[static_cast<size_t>(Button::Seq)]; ev.type == T::ButtonDown && (ev.button == Button::Sample || ev.button == Button::KnobFx) && seq.down && !seq.shift && !seq.erase && !help_ && held_for_pads(seq.doubt, seq.at, now)) {
    quick_used_ = seq_steps_ = seq.spoiled = true;  // SEQ + the button of what the steps should show
    seq.at = now - 250;
    now_ = now;
    steps_of(ev.button == Button::KnobFx);
    return true;
  }
  if (ev.type == T::ButtonDown) {
    for (auto& o : taps_) o.spoiled = true;  // two at once: neither, except the last
    // B2 has a use while it's held on these three: mapping, and TEMP's fade
    // (but not one that came along with a pad: a hit may have done it, and the next knob I turn would map a modulator)
    if (ev.button == Button::B2 && !(guard_ && now - shook_at_ < 100) && !help_ && list_.mode == ListState::Mode::None && (view_ == View::Effects || view_ == View::Mix || view_ == View::Perform)) { t = Tap{}; return false; }
    t = Tap{true, false, shift(), erase_, now - shook_at_ < 100, now};
    if (ev.button == Button::Seq) quick_used_ = seq_steps_ = false;
    return true;
  }
  if (!t.down) return false;
  t.down = false;
  if (ev.button == Button::KnobFx && fx_down_) return false;  // it opened already: letting go is its own business
  if (t.spoiled) return true;
  if (ev.button == Button::Seq && !t.shift && !t.erase && !help_ && now - t.at > 700) return true;  // held to look at the scenes, and let go without picking one
  if (!whole(t.at, now)) { ++phantoms_[std::string(surface::info(ev.button).name) + ", not a whole press"]; return true; }
  press(ev.button);
  button(ev.button, false, now);
  return true;
}

std::string App::place() const {
  const auto& tr = e_.track(t_);
  const auto& d = *tr.lane[static_cast<size_t>(std::clamp(view_ == View::Sound ? 0 : pos_, 0, static_cast<int>(tr.lane.size()) - 1))];
  return std::to_string(static_cast<int>(view_)) + "/" + std::to_string(t_) + "/" + std::string(d.id()) + "/" + std::to_string(page(&d)) + "/" + std::to_string(static_cast<int>(panel_)) + std::to_string(static_cast<int>(list_.mode)) +
         std::to_string(mod_edit_ ? 1 + mod_sel_ : 0) + "/" + std::to_string(view_ == View::Step ? (gen_page_ ? 1000 + gen_page_n_ : step_vals_ ? 3000 : step_note_ ? 2000 + step_more_ : 0) + 10000 * (lock_step() + 1) : view_ == View::Mix ? mix_page_ : view_ == View::Sound ? arp_page_ : 0);
}

void App::handle(const Event& ev, int64_t now) {
  turned_ = false;
  if (phantom(ev, now)) return;
  if (stray(ev, now)) {
    ++moves_;  // so the log shows what the panel sent
    if (ev.type == Event::Type::ButtonDown) { held_[static_cast<size_t>(ev.button)] = false; taps_[static_cast<size_t>(ev.button)].down = false; }  // pressed again, so whatever held it before is over
    if (ev.type != Event::Type::ButtonUp) {  // said out loud, so that a press nobody made can be seen
      now_ = now;
      if (ev.type != Event::Type::Encoder || now < quiet_at_ || now - pad_at_ < 250) say("IGNORED " + (ev.type == Event::Type::Encoder ? std::string("THE ENCODER") : std::string(surface::info(ev.button).name)) + (now < quiet_at_ ? " · A KNOB WAS TURNING" : " · A PAD WAS HELD"), 1200);
    }
    if (trace_) std::fprintf(stderr, "magpie: left alone, %d ms after a knob turned: %s\n", static_cast<int>(now - turned_at_), ev.type == Event::Type::Encoder ? "ENCODER" : std::string(surface::info(ev.button).name).c_str());
    return;
  }
  now_ = now;
  using T = Event::Type;
  input_at_ = now;
  if (ev.type != T::ButtonUp && ev.type != T::PadUp) changed_ = true;
  if (ev.type == T::PadDown || ev.type == T::Absolute) touched_ = true;  // something worth keeping when MAGPIE closes
  const View was = view_;
  const auto was_list = list_.mode;
  const int was_track = t_, was_page = shown_page();
  if (ev.type != T::ButtonUp && ev.type != T::PadUp && (ev.type != T::Absolute || turned_)) {  // used together with something: letting go does nothing more
    if (fx_down_ && !(ev.type == T::ButtonDown && ev.button == Button::KnobFx)) fx_used_ = true;
    if (held_[static_cast<size_t>(Button::PadBank)] && !(ev.type == T::ButtonDown && (ev.button == Button::PadBank || ev.button == Button::Shift))) bank_used_ = true;
  }
  if (ev.type != T::ButtonUp && ev.type != T::PadUp && ev.type != T::PadPressure && (ev.type != T::Absolute || turned_) && !(ev.type == T::ButtonDown && ev.button == Button::Plus)) longer_ask_ = false;
  if (ev.type != T::ButtonUp && ev.type != T::PadUp && ev.type != T::PadPressure && (ev.type != T::Absolute || turned_) && !(ev.type == T::ButtonDown && ev.button == Button::B2)) lift_ask_ = false;
  watch_shift(ev, now);
  if (tap_shift_ && sticky(ev, now)) { if (shift_tap_.open) { shift_tap_.open = false; open_here(now); } tick(now); return; }
  if (here_.on && ev.type == T::Absolute && turned_) here_ = Here{};
  if (!deferred(ev, now)) switch (ev.type) {
    case T::ButtonDown: case T::ButtonUp: button(ev.button, ev.type == T::ButtonDown, now); break;
    case T::PadDown: pad(ev.pad, true, ev.value, now); break;
    case T::PadUp: pad(ev.pad, false, 0, now); break;
    case T::PadPressure: pad_pressure(ev.pad, ev.value); break;
    case T::Absolute:
      if (ev.control == surface::Control::MainVolume) { auto g = e_.lock(); e_.main_volume = static_cast<float>(ev.value) / 127.0f; break; }
      if (ev.control == surface::Control::Fader) { fader(ev.value); break; }
      absolute(ev.control, ev.value);
      break;
    case T::Encoder: encoder(ev.delta); break;
  }
  if (latched()) sticky_done(ev, now);
  if (shift_tap_.open) { shift_tap_.open = false; open_here(now); }
  const int is_page = shown_page();
  const bool moved = view_ != was || list_.mode != was_list || t_ != was_track || is_page != was_page;
  if (moved) ++moves_;
  if (trace_ && moved) {
    static constexpr const char* kViews[] = {"SOUND", "EFFECTS", "PERFORM", "SCENES", "STEPS", "MIX", "RECORD", "PROJECT", "BROWSE"};
    std::string by = ev.type == T::PadDown || ev.type == T::PadUp ? "pad " + std::to_string(ev.pad) : ev.type == T::ButtonDown || ev.type == T::ButtonUp ? std::string(surface::info(ev.button).name) : ev.type == T::Encoder ? "ENCODER" : "a knob";
    if (ev.type == T::PadUp || ev.type == T::ButtonUp) by += " let go";
    for (const auto& b : surface::buttons()) if (held_[static_cast<size_t>(b.id)] && b.id != ev.button) by += " with " + std::string(b.name);
    std::fprintf(stderr, "magpie: %s track %d page %d%s -> %s track %d page %d%s, by %s\n", kViews[static_cast<int>(was)], was_track + 1, was_page + 1, was_list != ListState::Mode::None ? " list" : "", kViews[static_cast<int>(view_)], t_ + 1,
                 is_page + 1, list_.mode != ListState::Mode::None ? " list" : "", by.c_str());
  }
  tick(now);
}

void App::tick(int64_t now) {
  now_ = now;
  if (overlay_until_ && now >= overlay_until_) { overlay_.clear(); overlay_until_ = 0; }
  if (latched() && stuck_turn_ && now - stuck_turn_ > 1200) let_go_of_sticky(now);  // on for a knob: until it's been still for a while
  const bool quit_combo = held_[static_cast<size_t>(Button::Shift)] && held_[static_cast<size_t>(Button::Stop)];
  if (quit_combo) {
    if (quit_since_ < 0) { quit_since_ = now; say("KEEP HOLDING FOR AKAI'S OS · THIS IS KEPT AS LAST-SESSION", 1500); }
    if (now - quit_since_ >= kQuitHoldMs) quit_ = true;
  } else quit_since_ = -1;
  {
    std::array<dsp::SamplePtr, 32> old;  // freed here, not while the audio thread waits
    {
      auto g = e_.lock();
      old = e_.sweep();
      if (e_.main_full()) {  // eight minutes: as long as it gets, and it's saved while the song plays on
        main_stop_ = -1;
        finish_main_record(g);
        say("8 MINUTES IS THE MOST · " + overlay_ + " · MENU, EXPORT THE SONG HAS NO LIMIT", 4000);
      } else if (e_.main_recording() && !e_.playing()) {  // a recording ends two seconds after the music, so echoes finish
        if (main_stop_ < 0) main_stop_ = now;
        if (now - main_stop_ > 2000) { main_stop_ = -1; finish_main_record(g); }
      } else main_stop_ = -1;
    }
  }
  if (view_ == View::Step && e_.seq_rec && any_note_held() && write_press_.size() < 4000) write_press_.push_back(*std::max_element(press_now_.begin(), press_now_.end()));
  if (heard_note_ != -9999 && heard_next_ && now >= heard_next_ && now < heard_until_) {  // an engine with pieces: a few of them, one after another
    auto g = e_.lock(); e_.note_off(heard_track_, heard_note_); heard_note_ += heard_by_; e_.note_on(heard_track_, heard_note_, 0.75f); heard_next_ += heard_every_;
  }
  if (heard_note_ != -9999 && now >= heard_until_) { auto g = e_.lock(); e_.note_off(heard_track_, heard_note_); heard_note_ = -9999; }
  if (view_ == View::Step && held_step_ >= 0 && hearing_.empty() && now - held_at_ >= 250) {
    auto g = e_.lock();
    if (!e_.playing() && step_sequenced() && !gen_page_ && e_.track(t_).pattern.rows[static_cast<size_t>(step_row())][static_cast<size_t>(held_step_)].on) hear_step(true);
  }
  hear_file(now);
  draw_wave();
  run_pads();
  {
    auto g = e_.lock();
    e_.focus = t_;
    watch_capture();
    follow_steps();
    midi_.focus = t_; midi_.macro = macro_sel_; midi_.chop = chop_; midi_.chop_n = chop_n_;
    if (midi_.last_learned != learned_shown_) {
      learned_shown_ = midi_.last_learned;
      if (!learned_shown_.empty()) { say("LEARNED " + learned_shown_, 1800); if (list_.mode == ListState::Mode::Settings) refresh_settings(); }
      save_settings();
    }
  }
  housekeeping();
  bring_samples();
  bounce_tick();
  export_tick();
  autosave_tick();
  measure_next();
  compare_next();
  speak_next();
  update_lights();
}

// What the audio thread leaves for this one, so it never copies audio or makes a device itself.
void App::housekeeping() {
  dsp::SampleSource* rec;
  { auto g = e_.lock(); rec = e_.to_settle(); }
  if (rec) {  // a finished recording becomes a sample scenes can hold. Only this thread starts recordings or
    auto s = rec->sample();  // deletes devices, so its buffer stays put while it's copied without the lock
    std::pair<dsp::AudioBuf, dsp::AudioBuf> old;
    auto g = e_.lock();
    if (rec->can_settle()) old = rec->settle(std::move(s));
    g.unlock();
  }
  int t = 0;
  std::string id;
  bool stale;
  { auto g = e_.lock(); stale = e_.stale_spare(&t, &id); }
  if (stale) {  // an effect a scene put away with its echo still inside: a clean one takes its place
    auto fresh = dsp::make_device(id);
    { auto g = e_.lock(); fresh = e_.freshen(t, std::move(fresh)); }
  }
  auto g = e_.lock();
  if (main_was_ && list_.mode != ListState::Mode::Main) end_main(true);
  if (pads_was_ && list_.mode != ListState::Mode::Pads) end_pads(true);
  if (preset_was_ && list_.mode != ListState::Mode::Presets) keep_preset();  // the list was left some other way: what's playing stays
  const bool open = e_.track(t_).open;
  if (take_open_ && !open) say_take(t_);
  take_open_ = open;
}

void App::say_take(int t) {  // engine lock held
  const auto& pat = e_.track(t).pattern;
  const int bars = static_cast<int>(std::lround(static_cast<double>(pat.length) * static_cast<double>(pat.step_beats()) / e_.bar()));
  say("TAKE · " + std::to_string(bars) + (bars == 1 ? " BAR" : " BARS") + (e_.playing() ? ", GOING ROUND" : "") + " · SHIFT + − UNDOES", 1800);
}

void App::set_view(View v) {
  if (v == view_ && v != View::Sound) v = View::Sound;  // the lit button again comes home
  if (held_step_ >= 0) { auto g = e_.lock(); let_go_of_step(); }
  if (view_ != View::Project && view_ != View::Browser) prev_view_ = view_;
  view_ = v;
  mix_page_ = 0;  // MIX opens on the tracks
  list_ = ListState{};
  slot_held_ = mod_held_ = -1;
  mod_edit_ = mod_steps_ = false;  // KNOB FX always opens on the chain, never on a modulator I had open last time
  if (map_latch_) map_latch_ = b2_held_ = false;
  fx_add_ = false;
  if (v != View::Perform) flex_page_ = false;
  if (v != View::Scene) chain_ = false;  // coming back is coming back to the scenes
  if (v != View::Sound) panel_ = Panel::None;  // coming back to SOUND is coming back to the sound: 16 LEVELS and CHOP stay lit, and their button shows their page
  b2_held_ = false;
  if (v == View::Sound) pos_ = 0;
  if (v == View::Effects) { auto g = e_.lock(); if (pos_ == 0) land_on_effects(); }
  for (auto& k : knob_) k = Pickup{};  // new targets: the knobs catch again
}

// EFFECTS shows the first one, or where one can be added when there are none.
void App::land_on_effects() {  // engine lock held
  pos_ = e_.track(t_).lane.size() > 1 ? 1 : 0;
  fx_add_ = e_.fx_count(t_) == 0;
  if (fx_add_) pos_ = static_cast<int>(e_.track(t_).lane.size()) - 1;
}

// A new sound is what I'm about to work on, whatever screen I started it from.
void App::sound_first() {  // engine lock held
  view_ = View::Sound;
  panel_ = Panel::None;
  pos_ = 0;
  gen_page_ = mod_edit_ = mod_steps_ = fx_add_ = false;
  for (auto& k : knob_) k = Pickup{};
}

// PAD BANK onto an empty track: there are no steps, effects or levels to see yet, so its sound comes first.
// RECORD and the list of samples stay, because an empty track is what they fill.
void App::bank_to_sound() {
  const auto* s = e_.track(t_).source();
  if (!s || s->id() != "empty" || view_ == View::Sound || view_ == View::Record || view_ == View::Browser || view_ == View::Project) return;
  set_view(View::Sound);
  say("TRACK " + std::to_string(t_ + 1) + " IS EMPTY · PICK A SOUND", 1600);
}

void App::set_track(int t) {
  const int was = t_;
  if (held_step_ >= 0) { auto g0 = e_.lock(); let_go_of_step(); }
  if ((((t % engine::kTracks) + engine::kTracks) % engine::kTracks) != was) {  // notes still held end on the track they were played on
    auto g0 = e_.lock();
    for (int& n : held_notes_) if (n != -9999) { e_.note_off(was, n); e_.record_release(was, n); n = -9999; }
  }
  { auto g0 = e_.lock(); if (preset_was_) keep_preset(); }
  take_open_ = false;
  t_ = ((t % engine::kTracks) + engine::kTracks) % engine::kTracks;
  if (t_ != was) { step_sel_ = step_page_ = 0; write_len_ = 1; }  // another pattern: from its first step, not from where I was in the last one
  if (t_ != was) { last_key_note_ = engine::kNoNote; last_key_text_.clear(); }  // a note played on another track means nothing here
  fx_add_ = false;
  slot_held_ = -1;
  auto g = e_.lock();
  pos_ = 0;
  if (view_ == View::Effects) land_on_effects();
  const auto was_list = list_;
  list_ = ListState{};
  mod_steps_ = false;
  for (auto& k : knob_) k = Pickup{};
  auto* s = e_.track(t_).source();
  if (auto* st = dynamic_cast<dsp::Strike*>(s)) strike_row_ = st->selected();
  if (view_ == View::Browser) {  // the same files, for this track now
    if (load_to_ != 1 && load_to_ != 2) load_to_ = load_first();
    open_list(ListState::Mode::Browser);
    list_.index = std::min(was_list.index, std::max(0, static_cast<int>(list_.items.size()) - 1));
  } else if (view_ == View::Project) list_ = was_list;  // a project is all four tracks
  say("TRACK " + std::to_string(t_ + 1) + " · " + (s ? s->spec().name : ""), 900);
}

}  // namespace magpie
