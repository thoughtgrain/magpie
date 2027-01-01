// UNDO and REDO, and the edits they take back.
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

void App::begin_edit(dsp::Device* d) {
  edit_target_ = d;
  Edit e;
  e.t = t_; e.pos = pos_; e.id = std::string(d->id());
  d->read(e.before);
  undo_.push_back(e);
  if (undo_.size() > 64) undo_.erase(undo_.begin());
  redo_.clear();
}

void App::keep_steps(const char* what) {  // engine lock held
  Edit u;
  u.t = t_;
  u.pattern = std::make_shared<engine::Pattern>(e_.track(t_).pattern);
  u.gen_mode = e_.track(t_).gen.v[0];
  u.what = what;
  undo_.push_back(std::move(u));
  if (undo_.size() > 64) undo_.erase(undo_.begin());
  redo_.clear();
  edit_target_ = nullptr;
}

void App::clear_steps() {  // ERASE + SEQ
  auto g = e_.lock();
  auto& pat = e_.track(t_).pattern;
  bool any = false;
  for (const auto& row : pat.rows) for (const auto& s : row) any |= s.on;
  if (!any) { say("TRACK " + std::to_string(t_ + 1) + " HAS NO STEPS"); return; }
  keep_steps("CLEAR");
  engine::Pattern empty;
  empty.length = pat.length; empty.speed = pat.speed; empty.swing = pat.swing;
  e_.release_locks(t_);
  pat = empty;
  say("CLEARED TRACK " + std::to_string(t_ + 1) + "'S STEPS · SHIFT + − UNDOES", 1500);
}

// Scenes have engines and effects of their own. This is for the sound the whole song shares:
// the focused track's, with everything it's set to, into every scene there is.
void App::sound_everywhere() {  // engine lock held
  auto was = std::make_shared<std::vector<engine::SceneSound>>();
  int over = 0;
  const int n = e_.everywhere(t_, was.get(), &over);
  if (n == 0) { say(over ? "NO DSP LEFT FOR IT IN THE OTHER SCENES" : "THERE'S ONLY THIS SCENE SO FAR", 1500); return; }
  Edit u;
  u.t = t_; u.sounds = was;
  undo_.push_back(std::move(u));
  if (undo_.size() > 64) undo_.erase(undo_.begin());
  redo_.clear();
  edit_target_ = nullptr;
  say("TRACK " + std::to_string(t_ + 1) + "'S SOUND IS IN " + std::to_string(n) + " MORE SCENE" + (n == 1 ? "" : "S") + (over ? " · " + std::to_string(over) + " HAD NO DSP LEFT" : "") + " · SHIFT + − UNDOES", 2200);
}

void App::play_note(int note, float vel) {  // engine lock held
  auto* st = dynamic_cast<dsp::Strike*>(e_.track(t_).source());
  e_.note_on(t_, note, vel);
  if (st) st->select(((note % 8) + 8) % 8);  // the drum I hit is the one the knobs edit
  if (e_.seq_rec && e_.playing() && engine::Engine::sequenced(e_.track(t_).source())) {
    if (rec_last_ < 0 || now_ - rec_last_ > 4000) keep_steps("TAKE");  // a pause of four seconds starts another take
    rec_last_ = now_;
  }
  e_.record_note(t_, note, vel);
}

void App::undo(bool redo) {
  auto g = e_.lock();
  auto& from = redo ? redo_ : undo_;
  auto& to = redo ? undo_ : redo_;
  if (from.empty()) { say(redo ? "NOTHING TO REDO" : "NOTHING TO UNDO"); return; }
  Edit e = from.back();
  from.pop_back();
  auto& tr = e_.track(e.t);
  if (e.lift) {  // a press to tape: LIFT it, wherever I am now
    if (e_.lifts_all(e.t)) { say("THAT LAYER CAN'T COME OFF BY ITSELF NOW · LIFT, ON THE TAPE, TAKES THEM ALL", 2600); return; }  // never the others too
    bool steps = false;
    say(e_.lift(e.t, &steps) ? "LIFTED TRACK " + std::to_string(e.t + 1) + (steps ? " · ITS STEPS ARE BACK" : "") : "NOTHING TO UNDO");
    return;
  }
  if (e.scene) {  // a scene erased, or copied over
    Edit now_state = e;
    now_state.scene = std::make_shared<engine::Scene>(std::move(e_.scene(e.scene_i)));
    e_.scene(e.scene_i) = std::move(*e.scene);
    e_.stock();
    to.push_back(std::move(now_state));
    say(std::string(redo ? "REDO " : "UNDO ") + e.what + " · SCENE " + std::to_string(e.scene_i + 1));
    return;
  }
  if (e.song) {
    Edit now_state = e;
    now_state.song = std::make_shared<std::vector<engine::SongPart>>(e_.song);
    e_.song = *e.song;
    e_.song_edit(engine::kSongMax, true);  // only that where it's up to is still a part
    if (!e_.playing()) e_.song_on = !e_.song.empty();
    song_sel_ = std::clamp(song_sel_, 0, static_cast<int>(e_.song.size()));
    to.push_back(std::move(now_state));
    say(std::string(redo ? "REDO " : "UNDO ") + e.what + " · THE SONG HAS " + std::to_string(e_.song.size()) + (e_.song.size() == 1 ? " PART" : " PARTS"));
    return;
  }
  if (e.sound && e.mix) {  // ERASE: the track, or a part of it
    Edit now_state = e;
    now_state.sound = std::make_shared<engine::SceneSound>(e_.sound_of(e.t));
    now_state.pattern = std::make_shared<engine::Pattern>(tr.pattern);
    now_state.gen = std::make_shared<engine::Gen>(tr.gen);
    now_state.mix = std::make_shared<engine::Mix>(tr.mix);
    if (e.t == t_) let_go_of_step();
    e_.restore(*e.sound);
    tr.pattern = *e.pattern; tr.gen = *e.gen;
    const bool playing = tr.mix.playing;
    tr.mix = *e.mix; tr.mix.playing = playing;
    if (e.tape && redo) e_.clear_tape(e.t);
    else if (e.tape && tr.tape.empty() && tr.tape.was) { tr.tape.bring_back(); }
    to.push_back(std::move(now_state));
    edit_target_ = nullptr;
    if (e.t == t_) pos_ = std::min(pos_, static_cast<int>(tr.lane.size()) - 1);
    for (auto& k : knob_) k = Pickup{};
    say(std::string(redo ? "REDO " : "UNDO ") + e.what + " · TRACK " + std::to_string(e.t + 1));
    return;
  }
  if (e.sound) {  // LEAN: the sound and its sends as they were
    Edit now_state = e;
    now_state.sound = std::make_shared<engine::SceneSound>(e_.sound_of(e.t));
    now_state.sends = tr.mix.send;
    e_.restore(*e.sound);
    tr.mix.send = e.sends;
    to.push_back(std::move(now_state));
    edit_target_ = nullptr;
    say(std::string(redo ? "REDO" : "UNDO") + " LEAN · TRACK " + std::to_string(e.t + 1));
    return;
  }
  if (e.sounds) {  // EVERYWHERE: each scene gets its own sound back
    e_.put_back(*e.sounds);
    say("THE OTHER SCENES HAVE THEIR OWN SOUNDS BACK", 1400);
    return;
  }
  if (e.pattern) {  // a PRINT: swap the pattern and GEN's MODE back
    Edit now_state = e;
    now_state.pattern = std::make_shared<engine::Pattern>(tr.pattern);
    now_state.gen_mode = tr.gen.v[0];
    e_.release_locks(e.t);
    tr.open = false;
    if (e.t == t_) take_open_ = false;
    tr.pattern = *e.pattern;
    tr.gen.v[0] = e.gen_mode;
    to.push_back(now_state);
    say(std::string(redo ? "REDO " : "UNDO ") + e.what + " · TRACK " + std::to_string(e.t + 1));
    return;
  }
  if (e.pos >= static_cast<int>(tr.lane.size()) || tr.lane[static_cast<size_t>(e.pos)]->id() != e.id) { say("CAN'T UNDO: LANE CHANGED"); return; }
  auto* d = tr.lane[static_cast<size_t>(e.pos)].get();
  Edit now_state = e;
  d->read(now_state.before);
  d->write(e.before);
  to.push_back(now_state);
  edit_target_ = nullptr;
  say(redo ? "REDO" : "UNDO");
}

}  // namespace magpie
