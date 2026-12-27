// What's held: SHIFT and ERASE that stay on for one press, the pads lent by MUTE and PAD FX, and what SHIFT would do.
#include <algorithm>

#include "core/params.hpp"
#include "ui/app.hpp"

namespace magpie {
using surface::Button;
using Event = surface::Event;

/* ---------------------------------------------------------------- SHIFT AND ERASE: TAP */

// One press and it stays on for the next control: a press, a pad, or a knob until it's been still for a second.
// Pressed again, it's off. Held and used like before, it works like before.
bool App::sticky(const Event& ev, int64_t now) {
  using T = Event::Type;
  const bool button = ev.type == T::ButtonDown || ev.type == T::ButtonUp;
  const int which = button && ev.button == Button::Shift ? 0 : button && ev.button == Button::Erase && !(shift() || (ev.type == T::ButtonUp && copy_held_)) ? 1 : -1;  // SHIFT + ERASE is COPY
  if (which < 0) {
    if (ev.type != T::ButtonUp && ev.type != T::PadUp && ev.type != T::PadPressure && (ev.type != T::Absolute || turned_)) for (auto& s : stuck_) s.used = true;
    return false;
  }
  auto& s = stuck_[static_cast<size_t>(which)];
  if (ev.type == T::ButtonDown) {
    if (s.on) { let_go_of_sticky(now); s.off = true; return true; }
    if (stuck_[static_cast<size_t>(1 - which)].on) let_go_of_sticky(now);  // one at a time
    s = Stuck{false, false, false, now};
    return false;
  }
  if (s.off) { s.off = false; return true; }
  if (s.used || !whole(s.at, now) || now - s.at > 1000 || help_) return false;  // it was held for something, or for long enough to think better of it
  s.on = true;
  stuck_turn_ = 0;
  return true;  // the letting go is what's left out
}

void App::sticky_done(const Event& ev, int64_t now) {
  using T = Event::Type;
  if (ev.type == T::ButtonUp && (ev.button == Button::Shift || (ev.button == Button::Erase && stuck_[1].on))) return;
  if (ev.type == T::ButtonUp || ev.type == T::PadUp) { if (stuck_[0].used || stuck_[1].used) let_go_of_sticky(now); }
  else if (ev.type == T::Encoder || (ev.type == T::Absolute && turned_)) stuck_turn_ = now;
}

void App::let_go_of_sticky(int64_t now) {
  const std::array<Stuck, 2> was = stuck_;
  stuck_[0].on = stuck_[1].on = false;
  stuck_turn_ = 0;
  if (was[0].on) button(Button::Shift, false, now);
  if (was[1].on) button(Button::Erase, false, now);
}

/* ---------------------------------------------------------------- MUTE and PAD FX, held */

// Held on another screen, the pads are MIX's or PERFORM's until it's let go, and I'm still where I was.
bool App::lend_pads(const Event& ev, int64_t now) {
  using T = Event::Type;
  if (ev.type == T::PadUp || ev.type == T::PadPressure) {
    const auto i = static_cast<size_t>(ev.pad - 1);
    if (perform_on_[i] || !lent_[i]) return false;  // an effect's pad: its own release and pressure see to it
    if (ev.type == T::PadUp) lent_[i] = false;
    return true;
  }
  if (ev.type != T::PadDown || help_ || list_.mode != ListState::Mode::None) return false;
  for (const Button b : {Button::Mute, Button::PadFx}) {
    auto& t = taps_[static_cast<size_t>(b)];
    if (!t.down || t.shift || t.erase || !held_for_pads(t.doubt, t.at, now) || view_ == (b == Button::Mute ? View::Mix : View::Perform)) continue;
    t.spoiled = true;
    t.at = now - 250;  // in use, so still held
    const float vel = full_level_ ? 1.0f : std::max(0.05f, touch_curve(ev.value));
    if (b == Button::Mute) { lent_[static_cast<size_t>(ev.pad - 1)] = true; mix_pad(ev.pad, true); }
    else { flex_page_ = false; perform_on_[static_cast<size_t>(ev.pad - 1)] = 1; perform_t_ = t_; perform_pad(ev.pad, true, vel); }
    return true;
  }
  return false;
}

std::optional<View> App::lending() const {
  if (help_ || list_.mode != ListState::Mode::None) return std::nullopt;
  for (const Button b : {Button::Mute, Button::PadFx}) {
    const auto& t = taps_[static_cast<size_t>(b)];
    const View v = b == Button::Mute ? View::Mix : View::Perform;
    if (t.down && !t.shift && !t.erase && view_ != v && now_ - t.at >= 250 && held_for_pads(t.doubt, t.at, now_)) return v;
  }
  return std::nullopt;
}

/* ---------------------------------------------------------------- what SHIFT would do here */

// Which of the engine's four actions turns it round: it isn't in the same place on all of them.
int App::reverse_action() {
  auto* s = e_.track(t_).source();
  for (int i = 0; s && i < 4; ++i) if (s->action_label(i) == "REVERSE") return i;
  return -1;
}

int App::shift_job_state(Button b) {  // engine lock held. 0: nothing on this track, 1: there to use, 2: on
  auto& tr = e_.track(t_);
  auto* s = tr.source();
  const bool sound = s && s->id() != "empty", steps = engine::Engine::sequenced(s), chops = sound && (s->id() == "sampler" || s->id() == "stretch");
  switch (b) {
    case Button::Seq: return !steps ? 0 : step_edit_ && view_ == View::Step ? 2 : 1;
    case Button::PadFx: return flex_page_ ? 2 : 1;
    case Button::KnobFx: return sound ? 1 : 0;
    case Button::Mute: { bool any = false; for (int t = 0; t < engine::kTracks; ++t) any |= e_.track(t).mix.mute || e_.track(t).mix.solo; return any ? 1 : 0; }
    case Button::Levels16: return sound ? 1 : 0;
    case Button::Chop: return !chops ? 0 : chop_gate_ ? 2 : 1;
    case Button::NoteRepeat: return steps ? 1 : 0;
    case Button::Loop: return reverse_action() >= 0 ? 1 : 0;
    case Button::SampleSelect: return sound && s->sample() ? 1 : 0;
    case Button::TapTempo: return e_.metronome ? 2 : 1;
    case Button::Minus: return undo_.empty() ? 0 : 1;
    case Button::Plus: return redo_.empty() ? 0 : 1;
    case Button::SeqRecord: return steps && e_.capture_count() ? 1 : 0;
    default: return 1;
  }
}

int App::shift_pad_state(int p) {  // engine lock held
  auto* s = e_.track(t_).source();
  const bool steps = engine::Engine::sequenced(s);
  switch (p) {
    case 1: return full_level_ ? 2 : 1;
    case 2: case 3: case 14: return steps ? 1 : 0;
    case 4: return count_in_ ? 2 : 1;
    case 6: case 7: return steps || (s && params::param_index(s->spec(), "SPEED") >= 0) ? 1 : 0;
    case 10: return e_.rec_quantize ? 2 : 1;
    case 13: return s && params::param_index(s->spec(), "START") >= 0 ? 1 : 0;
    default: return 1;
  }
}

// The MENU does SHIFT's jobs by pressing the button for me.
void App::shift_button(Button b) {
  auto& sh = held_[static_cast<size_t>(Button::Shift)];
  const bool was = sh;
  sh = true;
  button(b, true, now_);
  held_[static_cast<size_t>(b)] = false;
  sh = was;
}

}  // namespace magpie
