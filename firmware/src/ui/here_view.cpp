// HERE: SHIFT, tapped by itself, lists what can be done on this screen, over the picture so I don't lose my place.
//
//   turn, or −/+     choose             push, or B3      do it
//   SHIFT again, B1  close it           anything else    closes it, and does its own job
//
// What's in it is mostly what SHIFT, or three presses of B2, would reach. Each line says its shortcut, so using the
// menu teaches the quicker way. With SHIFT AND ERASE on TAP one tap already means "stay on", so there it takes two.
#include <algorithm>

#include "core/params.hpp"
#include "engine/racks.hpp"
#include "ui/app.hpp"

namespace magpie {
using surface::Button;
using Event = surface::Event;

namespace {
constexpr int64_t kTap = 300, kTwice = 500;  // milliseconds: a tap, and two of them
}

// Watches SHIFT go by. A tap is a short press with nothing else in it.
void App::watch_shift(const Event& ev, int64_t now) {
  using T = Event::Type;
  auto& s = shift_tap_;
  if (ev.type == T::ButtonDown && ev.button == Button::Shift) {
    bool busy = false;
    for (size_t i = 0; i < held_.size(); ++i) busy |= held_[i] && i != static_cast<size_t>(Button::Shift);  // it's still on from the first of two taps
    busy = busy || help_ || erase_ || std::any_of(taps_.begin(), taps_.end(), [](const Tap& t) { return t.down; });
    s.down = !busy; s.at = now;
    if (busy) s.last = -100000;
    return;
  }
  if (ev.type == T::ButtonUp && ev.button == Button::Shift) {
    const bool tap = s.down && now - s.at <= kTap && whole(s.at, now);
    s.down = false;
    if (!tap) { s.last = -100000; return; }
    if (tap_shift_ && !here_.on && now - s.last > kTwice) { s.last = now; return; }
    s.last = -100000;
    s.open = true;  // once SHIFT itself is over
    return;
  }
  if (ev.type != T::ButtonUp && ev.type != T::PadUp && ev.type != T::PadPressure && (ev.type != T::Absolute || turned_)) { s.down = false; s.last = -100000; }
}

void App::open_here(int64_t now) {
  if (here_.on) { here_ = Here{}; return; }
  if (tap_shift_) let_go_of_sticky(now);
  auto g = e_.lock();
  auto items = here_items();
  if (items.empty()) return;
  items.push_back({"ALL OF THE MENU", "S+PUSH", [this] { open_menu(); }});
  overlay_.clear(); overlay_until_ = 0;
  here_.items = std::move(items);
  here_.at = 0; here_.on = true;
}

// True: it was for the menu. Anything it has no use for closes it, and carries on.
bool App::here_button(Button b) {
  if (!here_.on || b == Button::Shift) return false;
  const int n = static_cast<int>(here_.items.size());
  if (b == Button::Minus || b == Button::Plus) { here_.at = std::clamp(here_.at + (b == Button::Plus ? 1 : -1), 0, n - 1); return true; }
  if (b == Button::B2) return true;
  const auto job = here_.items[static_cast<size_t>(here_.at)].go;
  here_ = Here{};
  if (b == Button::B1) return true;
  if (b != Button::EncoderPush && b != Button::B3) return false;
  touched_ = true;
  job();
  return true;
}
void App::here_turn(int delta) { here_.at = std::clamp(here_.at + delta, 0, static_cast<int>(here_.items.size()) - 1); }

void App::here_model(screen::Model& m) const {
  for (const auto& i : here_.items) { m.pop.push_back(i.label); m.pop_notes.push_back(i.how); }
  m.pop_at = here_.at;
  m.b = {"CLOSE", "—", "DO IT"};
  m.b_on = -1;
  m.acts_wide = "TURN · PUSH DOES IT · SHIFT: CLOSE";
}

// Six or so for each screen, the ones that are hardest to get to first. What can't be done now isn't there.
std::vector<App::HereItem> App::here_items() {  // engine lock held. The jobs run without it
  std::vector<HereItem> out;
  auto menu_job = [&](const char* label, const char* how, int code) { out.push_back({label, how, [this, code] { menu_do(code); }}); };
  auto job = [&](std::string label, const char* how, std::function<void()> go) { out.push_back({std::move(label), how, std::move(go)}); };
  auto& tr = e_.track(t_);
  auto* s = tr.source();
  const bool sound = s && s->id() != "empty", steps = sound && engine::Engine::sequenced(s);
  const auto pos = static_cast<size_t>(std::clamp(pos_, 0, static_cast<int>(tr.lane.size()) - 1));
  using M = ListState::Mode;
  if (list_.mode != M::None) {
    if (list_.mode == M::Presets && !chain_locks_) {
      const auto i = static_cast<size_t>(std::max(0, list_.index));
      if (i < found_.size() && found_[i]) {
        job(starred(*found_[i]) ? "NOT A FAVORITE" : "FAVORITE", "S+PUSH", [this] { auto g = e_.lock(); star_preset(); });
        if (found_[i]->yours) job("RENAME", "S+B2", [this] { auto g = e_.lock(); rename_selected(); });
      }
      const auto kinds = kinds_here();
      if (kinds.size() > 1) for (const auto& k : kinds) if (k != kind_) job(k == "ALL" ? "ALL OF THEM" : "ONLY " + (k == "FAVORITE" ? std::string("FAVORITES") : k), "B2", [this, k] { auto g = e_.lock(); while (kind_ != k) next_kind(); });
    }
    if (list_.mode == M::Browser)
      for (int p : load_places()) if (p != load_to_) job("LOAD TO " + load_name(p), "B2", [this, p] { auto g = e_.lock(); load_to_ = p; });
    if (list_.mode == M::Project) {
      const auto i = static_cast<size_t>(std::max(0, list_.index));
      if (i < list_.ids.size() && list_.ids[i] != "+" && list_.ids[i] != "*" && list_.ids[i] != "SD") job("RENAME", "B2", [this] { auto g = e_.lock(); rename_selected(); });
      menu_job("NEW PROJECT", "", 140);
      menu_job("EXPORT THE SONG", "", 136);
    }
    return out;
  }
  switch (view_) {
    case View::Sound:
      if (!sound) { job("PICK A SOUND", "PUSH", [this] { auto g = e_.lock(); pos_ = 0; open_list(M::Source); }); menu_job("RECALL WHAT CAME IN", "S+SMP REC", 105); menu_job("COPY OR PASTE", "S+ERASE", 155); break; }
      menu_job("PRESETS", "S+B3", 114);
      job("SAVE THIS SOUND", "PRESETS,1ST", [this] { { auto g = e_.lock(); pos_ = 0; open_presets(); list_.index = 0; } list_select(); });
      if (params::param_index(s->spec(), "START") >= 0) menu_job("START AND LENGTH", "S+PAD 13", 13);
      if (reverse_action() >= 0) menu_job("REVERSE", "S+LOOP", 159);
      menu_job("ENVELOPE", "B2x4", 117);
      menu_job("EQ", "B2x5", 127);
      menu_job("SECOND SOUND", "B2x2", 112);
      menu_job("SOUND TO ALL SCENES", "SEQ,S+B2", 111);
      if (s->sample()) menu_job("SAVE THE SAMPLE", "S+SMP SEL", 160);
      menu_job("COPY OR PASTE", "S+ERASE", 155);
      break;
    case View::Step:
      if (!steps) { menu_job("SCENES", "SEQ AGAIN", 122); break; }
      if (e_.capture_count()) menu_job("KEEP WHAT I PLAYED", "S+SEQ REC", 154);
      menu_job("COPY OR PASTE", "S+ERASE", 155);
      menu_job("PATTERN PAGE", "B1x3", 153);
      menu_job("GEN: WRITES STEPS", "S+B3", 152);
      menu_job("MOVE STEPS LATER", "S+ENCODER", 144);
      menu_job("MOVE STEPS EARLIER", "S+ENCODER", 145);
      menu_job("PATTERN x2", "S+PAD 3", 3);
      menu_job("CLEAR STEPS", "ERASE+SEQ", 125);
      break;
    case View::Effects: {
      const bool effect = pos > 0 && tr.lane[pos]->spec().kind != params::DeviceKind::Source;
      const int first = tr.second() ? 2 : 1;
      if (effect) {
        job("PRESETS: " + std::string(tr.lane[pos]->spec().name), "S+B3", [this] { auto g = e_.lock(); open_presets(); });
        auto move = [&](const char* label, int dir) { job(label, "HOLD PAD", [this, dir] { auto g = e_.lock(); if (e_.move(t_, pos_, dir)) { pos_ += dir; say(std::string(dev()->spec().name) + " IS NUMBER " + std::to_string(pos_ - (e_.track(t_).second() ? 1 : 0)) + " NOW", 1200); } }); };
        if (static_cast<int>(pos) > first) move("MOVE IT EARLIER", -1);
        if (pos + 1 < tr.lane.size()) move("MOVE IT LATER", 1);
        job("SWAP IT FOR ANOTHER", "PUSH", [this] { auto g = e_.lock(); open_slot_list(); });
        job("REMOVE IT", "ERASE+PAD", [this] { auto g = e_.lock(); erase_lane(pos_); });
      }
      job("CHAINS", "1ST, B3", [this] { auto g = e_.lock(); open_chains(); });
      if (e_.fx_count(t_) > 1) {
        bool any = false;
        for (size_t i = 1; i < tr.lane.size(); ++i) any |= tr.lane[i]->spec().kind != params::DeviceKind::Source && !tr.bypass[i];
        job(any ? "TURN THEM ALL OFF" : "TURN THEM ALL ON", "", [this, any] {
          auto g = e_.lock();
          auto& now = e_.track(t_);
          for (size_t i = 1; i < now.lane.size(); ++i) if (now.lane[i]->spec().kind != params::DeviceKind::Source && static_cast<bool>(now.bypass[i]) != any) e_.toggle_bypass(t_, static_cast<int>(i));
          say(any ? "EVERY EFFECT IS OFF" : "EVERY EFFECT IS ON", 1000);
        });
      }
      menu_job("MODULATORS", "B2", 15);
      break;
    }
    case View::Scene:
      if (chain_) { menu_job("RECORD THE SONG", "S+B3", 133); menu_job("EXPORT THE SONG", "", 136); menu_job("SCENES", "B1", 122); break; }
      menu_job("COPY OR PASTE", "S+ERASE", 155);
      menu_job("SOUND TO ALL SCENES", "S+B2", 111);
      if (e_.scene_stored(scene_cur_)) job("CLEAR SCENE " + std::to_string(scene_cur_ + 1), "ERASE+PUSH", [this] { auto g = e_.lock(); erase_scene(scene_cur_); });
      menu_job("SONG", "S+PAD 12", 12);
      menu_job("EXPORT THE SONG", "", 136);
      break;
    case View::Mix:
      job(tr.mix.solo ? "SOLO OFF" : "SOLO THIS TRACK", "S+B3", [this] { auto g = e_.lock(); auto& mx = e_.track(t_).mix; mx.solo = !mx.solo; say("TRACK " + std::to_string(t_ + 1) + (mx.solo ? " SOLO" : " SOLO OFF"), 900); });
      menu_job("UNMUTE ALL", "S+MUTE", 107);
      menu_job("PRESETS FOR THE MIX", "B2, B3", 129);
      menu_job("EQ: THE WHOLE MIX", "B2x2", 128);
      menu_job("OTT AND LIMIT", "B2x3", 130);
      menu_job("RECORD THE SONG", "S+B3", 133);
      break;
    case View::Record:
      if (tr.tape.empty()) menu_job("PRESS TO TAPE", "B3", 109);
      else { menu_job("TAPE TO KIT", "S+B3", 132); menu_job("LIFT FROM TAPE", "B2", 110); }
      menu_job("RESAMPLE", "S+PAD 11", 11);
      menu_job("RECALL WHAT CAME IN", "S+SMP REC", 105);
      if (s && s->sample()) menu_job("SAVE THE SAMPLE", "S+SMP SEL", 160);
      menu_job("INPUT CONFIG", "S+SAMPLE", 102);
      break;
    case View::Perform:
      menu_job("FLEX BEAT", "S+PAD FX", 104);
      menu_job("MODULATORS", "S+PAD 15", 15);
      menu_job("FADER ON THIS SCREEN", "S+PAD 9", 9);
      break;
    case View::Project: case View::Browser: break;
  }
  return out;
}

}  // namespace magpie
