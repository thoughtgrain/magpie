// ERASE: hold it and press the thing that should go. SHIFT + - brings any of it back.
//
//   PAD BANK           the track: its sound, steps, effects, mix and tape
//   SAMPLE             its sound, with the effects
//   SEQ                its steps
//   KNOB FX            its effects, out of the chain
//   MUTE               its mix, back to normal
//   SAMPLE RECORD      its tape
//   SEQ RECORD         what I played that SHIFT + SEQ RECORD would keep
//   a pad on SOUND     every step that plays that drum or note; in STEPS, that step
//   a knob             that setting, back to where it started
#include "core/params.hpp"
#include "dsp/sources.hpp"
#include "ui/app.hpp"

namespace magpie {

void App::keep_track(const char* what, int t) {  // engine lock held
  if (t < 0) t = t_;
  auto& tr = e_.track(t);
  Edit u;
  u.t = t;
  u.sound = std::make_shared<engine::SceneSound>(e_.sound_of(t));
  u.sends = tr.mix.send;
  u.pattern = std::make_shared<engine::Pattern>(tr.pattern);
  u.gen = std::make_shared<engine::Gen>(tr.gen);
  u.mix = std::make_shared<engine::Mix>(tr.mix);
  u.what = what;
  undo_.push_back(std::move(u));
  if (undo_.size() > 64) undo_.erase(undo_.begin());
  redo_.clear();
  edit_target_ = nullptr;
}

namespace {
engine::SceneSound with_fresh_effects(engine::SceneSound s, bool empty) {
  if (empty) { s.devices.clear(); s.devices.push_back({}); s.devices[0].id = "empty"; dsp::make_device("empty")->read(s.devices[0].s); }
  else s.devices.resize(s.devices.size() > 1 && params::find(s.devices[1].id) && params::find(s.devices[1].id)->kind == params::DeviceKind::Source ? 2 : 1);
  if (engine::Engine::classic_tracks) for (const char* id : params::kClassicEffects) {
    engine::SceneDevice d;
    d.id = id; d.bypass = true;
    dsp::make_device(id)->read(d.s);
    s.devices.push_back(std::move(d));
  }
  if (empty) { s.mods = engine::fresh_mods(); }
  for (auto& m : s.mods) for (auto& tg : m.targets) if (tg.pos > 0 && tg.pos != engine::kMixPos) tg = engine::ModTarget{};
  s.lean = {};
  return s;
}
}  // namespace

void App::clear_track() {
  auto g = e_.lock();
  auto& tr = e_.track(t_);
  if (auto* s = tr.source(); s && s->recording()) { say("STOP THE TAKE FIRST"); return; }
  let_go_of_step();
  keep_track("CLEAR TRACK");
  for (int& n : held_notes_) if (n != -9999) { e_.note_off(t_, n); n = -9999; }
  if (!tr.tape.empty()) { e_.clear_tape(t_); undo_.back().tape = true; }
  e_.restore(with_fresh_effects(e_.sound_of(t_), true));
  tr.pattern = e_.fresh_pattern();
  tr.gen = engine::Gen{};
  tr.scale = -1;
  const bool playing = tr.mix.playing;
  tr.mix = engine::Mix{}; tr.mix.playing = playing;
  tr.arp.on = false; tr.arp.clear();
  pos_ = 0; hand_n_ = 0; step_sel_ = step_page_ = 0; gen_page_ = false; chop_ = levels_ = false; panel_ = Panel::None;
  last_key_note_ = engine::kNoNote; last_key_text_.clear();
  for (auto& k : knob_) k = Pickup{};
  say("TRACK " + std::to_string(t_ + 1) + " IS CLEAR · SHIFT + − BRINGS IT BACK", 2200);
}

// ERASE + SAMPLE: only what SAMPLE shows. The steps, the mix and the tape wait for the next sound.
void App::clear_sound() {
  auto g = e_.lock();
  auto& tr = e_.track(t_);
  auto* s = tr.source();
  if (s && s->recording()) { say("STOP THE TAKE FIRST"); return; }
  if (!s || s->id() == "empty") { say("TRACK " + std::to_string(t_ + 1) + " HAS NO SOUND · PAD BANK CLEARS THE REST", 1600); return; }
  let_go_of_step();
  keep_track("CLEAR SOUND");
  for (int& n : held_notes_) if (n != -9999) { e_.note_off(t_, n); n = -9999; }
  for (size_t p = 0; p < tr.lane.size(); ++p) tr.pattern.replaced_pos(static_cast<int>(p));  // steps' own values were for that sound
  e_.restore(with_fresh_effects(e_.sound_of(t_), true));
  pos_ = 0; hand_n_ = 0; chop_ = levels_ = false; panel_ = Panel::None;
  tr.arp.on = false; tr.arp.clear();
  last_key_note_ = engine::kNoNote; last_key_text_.clear();
  for (auto& k : knob_) k = Pickup{};
  say("TRACK " + std::to_string(t_ + 1) + "'S SOUND IS GONE, ITS STEPS STAY · SHIFT + − UNDOES", 2200);
}

void App::erase_scene(int s) {  // engine lock held
  const std::string name = "SCENE " + std::to_string(s + 1);
  if (locked_[static_cast<size_t>(s)]) { say("SCENE IS LOCKED"); return; }
  if (!e_.scene_stored(s)) { say(name + " IS EMPTY", 900); return; }
  Edit u;
  u.t = t_; u.scene_i = s; u.what = "ERASE";
  u.scene = std::make_shared<engine::Scene>(std::move(e_.scene(s)));
  undo_.push_back(std::move(u));
  if (undo_.size() > 64) undo_.erase(undo_.begin());
  redo_.clear();
  edit_target_ = nullptr;
  e_.clear_scene(s);
  say("CLEARED " + name + " · SHIFT + − BRINGS IT BACK", 1500);
}

void App::keep_song(const char* what) {  // engine lock held
  Edit u;
  u.t = t_; u.what = what;
  u.song = std::make_shared<std::vector<engine::SongPart>>(e_.song);
  undo_.push_back(std::move(u));
  if (undo_.size() > 64) undo_.erase(undo_.begin());
  redo_.clear();
  edit_target_ = nullptr;
}

void App::clear_effects() {
  auto g = e_.lock();
  keep_track("CLEAR EFFECTS");
  auto& tr = e_.track(t_);
  for (size_t p = 1; p < tr.lane.size(); ++p) tr.pattern.replaced_pos(static_cast<int>(p));
  e_.restore(with_fresh_effects(e_.sound_of(t_), false));
  pos_ = 0;
  if (view_ == View::Effects) land_on_effects();
  for (auto& k : knob_) k = Pickup{};
  say("EFFECTS CLEARED ON TRACK " + std::to_string(t_ + 1) + " · SHIFT + − UNDOES", 1800);
}

void App::clear_mix() {
  auto g = e_.lock();
  keep_track("CLEAR MIX");
  auto& mx = e_.track(t_).mix;
  const bool playing = mx.playing;
  mx = engine::Mix{}; mx.playing = playing;
  for (auto& k : knob_) k = Pickup{};
  say("MIX BACK TO NORMAL ON TRACK " + std::to_string(t_ + 1) + " · SHIFT + − UNDOES", 1800);
}

void App::clear_tape_here() {
  auto g = e_.lock();
  if (e_.track(t_).tape.empty()) { say("TRACK " + std::to_string(t_ + 1) + "'S TAPE IS EMPTY"); return; }
  keep_track("CLEAR TAPE");
  undo_.back().tape = true;
  e_.clear_tape(t_);
  say("TAPE CLEARED ON TRACK " + std::to_string(t_ + 1) + " · SHIFT + − UNDOES", 1800);
}

// ERASE + a pad where the pads play: what that pad plays comes out of the pattern.
void App::clear_note(int p) {
  auto g = e_.lock();
  auto& tr = e_.track(t_);
  if (!step_sequenced()) { say("NO STEPS ON THIS TRACK"); return; }
  const bool strike = tr.source()->id() == "strike";
  const int note = keys_note(p);
  auto before = std::make_shared<engine::Pattern>(tr.pattern);
  int n = 0;
  if (strike) { for (auto& st : tr.pattern.rows[static_cast<size_t>(note % 8)]) if (st.on) { st = engine::Step{}; ++n; } }
  else for (auto& st : tr.pattern.rows[0]) {
    if (!st.on) continue;
    std::vector<int> stay;
    bool had = st.note == note;
    if (!had) stay.push_back(st.note);
    for (int c : st.chord) { if (c == engine::kNoNote) continue; if (c == note) had = true; else stay.push_back(c); }
    if (!had) continue;
    ++n;
    if (stay.empty()) { st = engine::Step{}; continue; }
    st.note = stay[0];
    st.chord.fill(engine::kNoNote);
    for (size_t k = 1; k < stay.size() && k <= st.chord.size(); ++k) st.chord[k - 1] = stay[k];
    st.shape = stay.size() > 1 ? engine::kChordRec : 0;
  }
  const std::string what = strike ? params::kStrikeVoices[note % 8].name : "THAT NOTE";
  if (n == 0) { say(what + " ISN'T IN THE STEPS"); return; }
  std::swap(*before, tr.pattern); keep_steps("ERASE"); std::swap(*before, tr.pattern);  // undo keeps it as it was
  say(what + ": " + std::to_string(n) + (n == 1 ? " STEP" : " STEPS") + " CLEARED · SHIFT + − UNDOES", 1800);
}

// What's on offer, while ERASE is held.
std::string App::erase_text() const {
  std::string here;
  switch (view_) {
    case View::Sound: here = "PAD: ITS STEPS · KNOB: BACK TO NORMAL"; break;
    case View::Effects: here = "PUSH: THIS EFFECT · KNOB: BACK TO NORMAL"; break;
    case View::Step: here = step_vals_ ? "PAD: THAT STEP'S VALUE · K2: ALL OF THEM" : "PAD: THAT STEP · KNOB: ITS OWN VALUES"; break;
    case View::Scene: here = "PAD: THAT SCENE"; break;
    default: here = "PRESS WHAT SHOULD GO"; break;
  }
  return here + " · SAMPLE: THE SOUND · SEQ: ALL STEPS · KNOB FX: EFFECTS · PAD BANK: THE WHOLE TRACK";
}

}  // namespace magpie
