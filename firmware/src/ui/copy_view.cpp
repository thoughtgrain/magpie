// Copying, in the same shape as ERASE: hold SHIFT and ERASE, and tap where it goes.
//
//   STEPS      the step I'm on, onto other steps
//   SCENES     the scene I'm on, onto other scenes
//   EFFECTS    the effect I'm on, onto tracks 1 to 4
//   elsewhere  this track's sound, onto tracks 1 to 4
//
// Let go without a pad and there's a list: copy a sound, an effect, the steps or a scene, and paste what was copied.
// So nothing here needs the pads, or two things held at once.
#include <algorithm>

#include "core/params.hpp"
#include "dsp/sources.hpp"
#include "ui/app.hpp"

namespace magpie {

namespace {
bool a_source(const std::string& id) { const auto* s = params::find(id); return !s || s->kind == params::DeviceKind::Source; }
std::string name_of(const std::string& id) { const auto* s = params::find(id); return s ? s->name : "?"; }
// Steps are shared by whoever holds the scene, so a copy needs its own.
engine::Scene own_copy(const engine::Scene& s) {
  engine::Scene out = s;
  for (auto& p : out.steps) if (p) p = std::make_shared<engine::Pattern>(*p);
  return out;
}
}  // namespace

// What a pad would get, while both are held.
std::string App::copy_text() const {
  const auto& tr = e_.track(t_);
  if (view_ == View::Step && !gen_page_) return "COPY STEP " + std::to_string(step_sel_ + 1) + " · TAP WHERE IT GOES";
  if (view_ == View::Scene && !chain_) return "COPY SCENE " + std::to_string((e_.scene_stored(scene_cur_) ? scene_cur_ : e_.playing_scene()) + 1) + " · TAP WHERE IT GOES";
  const auto p = static_cast<size_t>(pos_);
  if (view_ == View::Effects && !mod_edit_ && !fx_add_ && p > 0 && p < tr.lane.size() && !a_source(std::string(tr.lane[p]->id()))) return "COPY " + std::string(tr.lane[p]->spec().name) + " · PADS 1-4: ONTO A TRACK";
  return "COPY THIS SOUND · PADS 1-4: ONTO A TRACK";
}

void App::copy_to(int p) {
  auto g = e_.lock();
  if (view_ == View::Step && !gen_page_) {
    if (!step_sequenced()) { say("NO STEPS ON THIS TRACK", 900); return; }
    copy_step(step_page_ * engine::kPageSteps + p - 1);
    return;
  }
  if (view_ == View::Scene && !chain_) {
    const int from = e_.scene_stored(scene_cur_) ? scene_cur_ : e_.playing_scene();
    copy_scene(from, scene_bank_ * 16 + p - 1);
    return;
  }
  if (p > 4) { say("PADS 1-4 ARE THE TRACKS", 900); return; }
  if (p - 1 == t_) { say("THAT'S THE ONE YOU'RE COPYING", 1000); return; }
  auto& tr = e_.track(t_);
  if (tr.source()->id() == "empty") { say("NO SOUND HERE TO COPY", 1000); return; }
  if (view_ == View::Effects && !mod_edit_ && !fx_add_ && pos_ > 0 && !a_source(std::string(dev()->id()))) {
    dsp::Settings s;
    dev()->read(s);
    put_effect(std::string(dev()->id()), s, p - 1);
    return;
  }
  put_sound(e_.sound_of(t_), p - 1, "COPY");
}

bool App::copy_step(int to) {  // engine lock held
  auto& pat = e_.track(t_).pattern;
  const int from = step_sel_;
  if (to >= pat.length) { say("PAST THE END · THE PATTERN IS " + std::to_string(pat.length) + " STEPS"); return false; }
  if (to == from) { say("THAT'S THE ONE YOU'RE COPYING", 1000); return false; }
  const bool drums = e_.track(t_).source()->id() == "strike";
  const auto row = static_cast<size_t>(step_row()), a = static_cast<size_t>(from), b = static_cast<size_t>(to);
  const auto mine = [&](const engine::Lock& l) { return l.pos >= 0 && (!drums || (l.pos == 0 && l.voice == static_cast<int>(row))); };  // a drum takes only its own values along
  if (!pat.rows[row][a].on && std::none_of(pat.locks[a].begin(), pat.locks[a].end(), mine)) { say("STEP " + std::to_string(from + 1) + " IS EMPTY · NOTHING TO COPY", 1200); return false; }
  if (!copy_kept_) keep_steps("COPY");  // however many pads, it's one thing to undo
  copy_kept_ = true;
  pat.rows[row][b] = pat.rows[row][a];
  for (auto& l : pat.locks[b]) if (mine(l)) l = engine::Lock{};
  bool fits = true;
  for (const auto& l : pat.locks[a]) if (mine(l)) fits &= pat.set_lock(to, l.pos, l.param, l.voice, l.value);
  e_.release_locks(t_);
  say("STEP " + std::to_string(from + 1) + " → " + std::to_string(to + 1) + (fits ? "" : " · NOT ALL ITS VALUES FIT"), 900);
  return true;
}

bool App::copy_scene(int from, int to) {  // engine lock held
  if (!e_.scene_stored(from)) { say("NO SCENE HERE TO COPY", 1000); return false; }
  if (from == to) { say("THAT'S THE ONE YOU'RE COPYING", 1000); return false; }
  if (locked_[static_cast<size_t>(to)]) { say("SCENE IS LOCKED"); return false; }
  if (to == e_.playing_scene()) { say("THAT'S THE SCENE YOU'RE IN · GO TO ANOTHER FIRST", 1600); return false; }
  if (from == e_.playing_scene()) e_.keep_scene();  // with what I've changed since
  Edit u;
  u.t = t_; u.scene_i = to; u.what = "COPY";
  u.scene = std::make_shared<engine::Scene>(std::move(e_.scene(to)));
  undo_.push_back(std::move(u));
  if (undo_.size() > 64) undo_.erase(undo_.begin());
  redo_.clear();
  edit_target_ = nullptr;
  e_.scene(to) = own_copy(e_.scene(from));
  e_.stock();
  say("SCENE " + std::to_string(from + 1) + " → " + std::to_string(to + 1) + " · SHIFT + − UNDOES", 1200);
  return true;
}

// A whole sound: the engine, the second one, the effects, and what moves them. The track keeps its own steps and mix.
bool App::put_sound(const engine::SceneSound& from, int t, const char* what) {  // engine lock held
  auto& tr = e_.track(t);
  if (auto* s = tr.source(); s && s->recording()) { say("STOP THE TAKE ON TRACK " + std::to_string(t + 1) + " FIRST", 1400); return false; }
  if (t == t_) { let_go_of_step(); for (int& n : held_notes_) if (n != -9999) { e_.note_off(t_, n); n = -9999; } }
  keep_track(what, t);
  const auto locks = tr.pattern.locks;
  for (size_t p = 0; p < std::max(tr.lane.size(), from.devices.size()); ++p) tr.pattern.replaced_pos(static_cast<int>(p));  // the steps' own values were for the sound that was there
  engine::SceneSound s = from;
  s.track = t; s.scene = e_.playing_scene();
  const auto was = e_.sound_of(t);
  e_.restore(s);
  if (e_.project_cost() > params::kBudget) {
    e_.restore(was);
    tr.pattern.locks = locks;
    undo_.pop_back();
    say("NOT ENOUGH DSP FOR ANOTHER ONE", 1400);
    return false;
  }
  if (t == t_) { pos_ = 0; for (auto& k : knob_) k = Pickup{}; }
  say(name_of(s.devices.empty() ? "" : s.devices[0].id) + " → TRACK " + std::to_string(t + 1) + " · SHIFT + − UNDOES", 1400);
  return true;
}

bool App::put_effect(const std::string& id, const dsp::Settings& s, int t) {  // engine lock held
  auto& tr = e_.track(t);
  if (tr.source()->id() == "empty") { say("TRACK " + std::to_string(t + 1) + " HAS NO SOUND YET", 1200); return false; }
  const std::string to = name_of(id) + " → TRACK " + std::to_string(t + 1) + " · SHIFT + − UNDOES";
  for (auto& d : tr.lane) if (d->id() == id) {  // there already: it takes the settings
    keep_track("COPY", t);
    d->write(s);
    say(to, 1400);
    return true;
  }
  keep_track("COPY", t);
  if (!e_.add(t, id)) {
    undo_.pop_back();
    say(e_.has_room(t) ? "NOT ENOUGH DSP FOR " + name_of(id) : "TRACK " + std::to_string(t + 1) + " HAS NO ROOM FOR ANOTHER", 1400);
    return false;
  }
  tr.lane.back()->write(s);
  if (t == t_) { pos_ = static_cast<int>(tr.lane.size()) - 1; fx_add_ = false; for (auto& k : knob_) k = Pickup{}; }
  say(to, 1400);
  return true;
}

/* ---------------------------------------------------------------- the list */

void App::open_copy() {
  auto g = e_.lock();
  auto& tr = e_.track(t_);
  const auto p = static_cast<size_t>(pos_);
  const bool sound = tr.source() && tr.source()->id() != "empty";
  const bool effect = view_ == View::Effects && !mod_edit_ && !fx_add_ && p > 0 && p < tr.lane.size() && !a_source(std::string(tr.lane[p]->id()));
  list_ = ListState{};
  list_.mode = ListState::Mode::Copy;
  auto line = [&](const std::string& what, const std::string& note, const char* id) { list_.items.push_back(what); list_.notes.push_back(note); list_.ids.push_back(id); list_.flags.push_back(0); };
  if (clip_.what != Clip::What::None) line("PASTE", clip_.name, "paste");
  if (effect) line("COPY THIS EFFECT", tr.lane[p]->spec().name, "effect");
  if (sound) line("COPY THIS SOUND", tr.source()->spec().name, "sound");
  if (step_sequenced()) line("COPY THE STEPS", std::to_string(tr.pattern.length) + " STEPS", "steps");
  const int s = view_ == View::Scene && e_.scene_stored(scene_cur_) ? scene_cur_ : e_.playing_scene();
  if (e_.scene_stored(s)) line("COPY THE SCENE", "SCENE " + std::to_string(s + 1), "scene");
  if (list_.items.empty()) { list_ = ListState{}; say("NOTHING HERE TO COPY YET", 1000); }
}

void App::copy_pick(const std::string& id) {  // engine lock held
  auto& tr = e_.track(t_);
  using What = Clip::What;
  if (id != "paste") {
    Clip c;
    if (id == "sound") { c.what = What::Sound; c.sound = e_.sound_of(t_); c.name = tr.source()->spec().name; }
    if (id == "effect") { c.what = What::Effect; c.id = std::string(dev()->id()); dev()->read(c.s); c.name = dev()->spec().name; }
    if (id == "steps") { c.what = What::Steps; c.pattern = std::make_shared<engine::Pattern>(tr.pattern); c.name = std::to_string(tr.pattern.length) + " STEPS"; }
    if (id == "scene") {
      const int s = view_ == View::Scene && e_.scene_stored(scene_cur_) ? scene_cur_ : e_.playing_scene();
      if (s == e_.playing_scene()) e_.keep_scene();
      c.what = What::Scene; c.scene = std::make_shared<engine::Scene>(own_copy(e_.scene(s))); c.name = "SCENE " + std::to_string(s + 1);
    }
    clip_ = std::move(c);
    say("COPIED " + clip_.name + " · SHIFT + ERASE AGAIN HAS PASTE", 1800);
    return;
  }
  switch (clip_.what) {
    case What::Sound: put_sound(clip_.sound, t_, "PASTE"); break;
    case What::Effect: put_effect(clip_.id, clip_.s, t_); break;
    case What::Steps:
      if (!step_sequenced()) { say("NO STEPS ON THIS TRACK", 900); break; }
      let_go_of_step();
      keep_steps("PASTE");
      e_.release_locks(t_);
      tr.pattern = *clip_.pattern;
      step_sel_ = std::min(step_sel_, tr.pattern.length - 1); step_page_ = step_sel_ / engine::kPageSteps;
      say("PASTED " + clip_.name + " · SHIFT + − UNDOES", 1400);
      break;
    case What::Scene: {
      int to = view_ == View::Scene ? scene_cur_ : -1;
      for (int s = 0; s < engine::kScenes && to < 0; ++s) if (!e_.scene_stored(s) && !locked_[static_cast<size_t>(s)]) to = s;  // from another screen: the next empty one
      if (to < 0) { say("EVERY SCENE IS IN USE", 1200); break; }
      if (locked_[static_cast<size_t>(to)]) { say("SCENE IS LOCKED"); break; }
      if (to == e_.playing_scene()) { say("PICK ANOTHER SCENE FIRST · YOU'RE IN THIS ONE", 1600); break; }
      Edit u;
      u.t = t_; u.scene_i = to; u.what = "PASTE";
      u.scene = std::make_shared<engine::Scene>(std::move(e_.scene(to)));
      undo_.push_back(std::move(u));
      if (undo_.size() > 64) undo_.erase(undo_.begin());
      redo_.clear();
      edit_target_ = nullptr;
      e_.scene(to) = own_copy(*clip_.scene);
      e_.stock();
      say("PASTED " + clip_.name + " → SCENE " + std::to_string(to + 1) + " · SHIFT + − UNDOES", 1600);
      break;
    }
    case What::None: break;
  }
}

}  // namespace magpie
