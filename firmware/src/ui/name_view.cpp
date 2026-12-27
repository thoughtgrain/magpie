// Naming a project or a preset, on the unit. The ENCODER changes the letter, a push moves to the next, −/+ move
// without changing anything, B2 takes one out and B3 is done. The name it opens with is only a suggestion: the
// first turn starts over, and moving first keeps it to change.
#include <cctype>
#include <cstdio>
#include <sstream>
#include <utility>

#include <sys/stat.h>

#include "modules/module.hpp"
#include "ui/app.hpp"

namespace magpie {

namespace {
constexpr std::string_view kLetters = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789- ";
std::string tidy(std::string s) {
  while (!s.empty() && s.back() == ' ') s.pop_back();
  s.erase(0, std::min(s.find_first_not_of(' '), s.size()));
  return s;
}
// Two plain words for a project that hasn't got a name yet: nothing here can come out rude, whichever two meet, and
// the longest pair fits in the sixteen letters there are.
constexpr const char* kFirst[] = {"AMBER", "AUTUMN", "BLUE", "BRIGHT", "CALM", "CEDAR", "CLEAR", "COBALT", "COPPER", "CORAL", "DISTANT", "DUSTY", "EARLY", "EASY", "EVENING", "FOGGY", "GENTLE", "GOLDEN",
    "GREEN", "HIDDEN", "INDIGO", "IVORY", "LATE", "LITTLE", "LOST", "LUNAR", "MELLOW", "MORNING", "NORTH", "OLIVE", "OPEN", "PAPER", "QUIET", "RAINY", "RUSTY", "SILVER", "SLOW", "SOLAR", "SUNNY", "VELVET", "WARM", "WINTER"};
constexpr const char* kSecond[] = {"ARCADE", "ATLAS", "AVENUE", "BIRD", "BRIDGE", "CANYON", "CINEMA", "CLOUD", "COMET", "DRIVE", "ECHO", "FIELD", "FOREST", "GARDEN", "GLASS", "HARBOR", "ISLAND", "LAKE", "LANTERN",
    "LETTER", "MACHINE", "MAP", "MIRROR", "MOTEL", "OCEAN", "ORBIT", "PARADE", "PIANO", "PLANET", "RADIO", "RIVER", "ROCKET", "SIGNAL", "STATION", "STORM", "STREET", "SUMMER", "TRAIN", "VALLEY", "WINDOW"};
bool there(const std::string& path) { struct stat sb {}; return ::stat(path.c_str(), &sb) == 0; }
}  // namespace

void App::open_name(Naming::What what, std::string text, std::string from) {  // engine lock held
  list_ = ListState{};
  list_.mode = ListState::Mode::Name;
  name_ = Naming{what, std::move(text), std::move(from), 0, true};
  const bool main = what == Naming::What::SaveMain || what == Naming::What::RenameMain;
  name_.most = main ? 14 : 16;
  if (name_.text.size() > name_.most) name_.text.resize(name_.most);
  name_.at = name_.text.size();
  if (view_ == View::Project) view_ = prev_view_;  // PROJECT is only its list, and this isn't it: whatever's opened from here must come back to a real screen
}

void App::name_turn(int by) {  // engine lock held
  auto& n = name_;
  if (n.fresh) { n.text.clear(); n.at = 0; n.fresh = false; }
  const int all = static_cast<int>(kLetters.size());
  if (n.at >= n.text.size()) {
    if (n.text.size() >= n.most) { n.at = n.most - 1; return; }
    n.text += by > 0 ? kLetters.front() : kLetters.back();
    n.at = n.text.size() - 1;
    return;
  }
  const auto was = kLetters.find(n.text[n.at]);
  n.text[n.at] = kLetters[static_cast<size_t>((((was == std::string_view::npos ? 0 : static_cast<int>(was)) + by) % all + all) % all)];
}
void App::name_knob(float pos01) {  // K1 goes straight to a letter
  name_turn(1);
  if (name_.at < name_.text.size()) name_.text[name_.at] = kLetters[static_cast<size_t>(std::clamp(static_cast<int>(pos01 * static_cast<float>(kLetters.size())), 0, static_cast<int>(kLetters.size()) - 1))];
}
void App::name_move(int by) {  // engine lock held
  auto& n = name_;
  n.fresh = false;
  const int most = static_cast<int>(std::min(n.text.size(), n.most - 1));
  n.at = static_cast<size_t>(std::clamp(static_cast<int>(n.at) + by, 0, most));
}
// B2, for a project, before a letter's been touched: another name, for as often as it's pressed.
bool App::name_random() const { return (name_.what == Naming::What::SaveProject || name_.what == Naming::What::RenameProject) && !shift() && (name_.fresh || name_.text.empty()); }
void App::name_roll() {  // engine lock held
  auto& n = name_;
  for (int tries = 0; tries < 20; ++tries) {
    roll_ = roll_ * 1664525u + 1013904223u + static_cast<uint32_t>(now_);
    std::string next = std::string(kFirst[(roll_ >> 8) % std::size(kFirst)]) + " " + kSecond[(roll_ >> 18) % std::size(kSecond)];
    if (next.size() > n.most || next == n.text || there(files::projects_dir() + "/" + next)) continue;
    n.text = std::move(next);
    break;
  }
  n.at = n.text.size();
  n.fresh = true;  // a turn still starts over, and −/+ keeps it to change
}
void App::name_delete() {  // engine lock held
  auto& n = name_;
  if (name_random()) { name_roll(); return; }
  if (n.fresh || shift()) { n.text.clear(); n.at = 0; n.fresh = false; return; }
  if (n.at >= n.text.size() && n.at > 0) --n.at;
  if (n.at < n.text.size()) n.text.erase(n.at, 1);
}

void App::name_model(screen::Model& m) {
  using W = Naming::What;
  const auto& n = name_;
  const bool project = n.what == W::SaveProject || n.what == W::RenameProject, fresh = n.what == W::SaveProject || n.what == W::SavePreset || n.what == W::SaveMain || n.what == W::SaveChain;
  const bool chain = n.what == W::SaveChain || n.what == W::RenameChain;
  m.view = std::string(fresh ? "NAME THE NEW " : "RENAME THE ") + (project ? "PROJECT" : chain ? "CHAIN" : "PRESET");
  m.device.clear(); m.page.clear(); m.chain.clear(); m.right.clear();
  m.vis = screen::Model::Vis::Name;
  m.items = {n.text};
  m.index = static_cast<int>(n.at);
  m.flags = {n.fresh ? 1 : 0};
  const bool end = n.at >= n.text.size();
  m.notes = {end ? "end of the name" : n.text[n.at] == ' ' ? "space" : std::string(1, n.text[n.at])};
  const int all = static_cast<int>(kLetters.size()), at = end ? -1 : static_cast<int>(kLetters.find(n.text[n.at]));
  m.visual_big.clear();
  for (int k = -6; k <= 6; ++k) m.visual_big += at < 0 ? (k > 0 ? kLetters[static_cast<size_t>(k - 1)] : ' ') : kLetters[static_cast<size_t>(((at + k) % all + all) % all)];
  for (auto& row : m.rows) for (auto& c : row) c = screen::Cell{};
  m.rows[0][0] = {"LETTER", end ? "—" : n.text[n.at] == ' ' ? "SPACE" : std::string(1, n.text[n.at]), at < 0 ? -1 : static_cast<float>(at) / static_cast<float>(all - 1)};
  m.active_row = 0;
  m.b = {"BACK", name_random() ? "RANDOM" : shift() || n.fresh ? "CLEAR" : "DELETE", "DONE"}; m.b_on = -1;
  m.acts_wide = name_random() ? "B2: ANOTHER NAME · TURN TO WRITE ONE" : "TURN: LETTER · PUSH: NEXT · −/+ MOVE";
}

void App::name_done() {  // the lock isn't held
  using W = Naming::What;
  auto g = e_.lock();
  const auto what = name_.what;
  const std::string name = tidy(name_.text), from = name_.from;
  if (name.empty()) { say("IT NEEDS A NAME", 1200); return; }
  const std::string projects = files::projects_dir(), presets = files::presets_dir();
  auto taken = [&] { say("THERE'S A " + name + " ALREADY · CHANGE A LETTER", 1800); };
  // The file is called what the preset is, and the name is written inside it too.
  auto rename_file = [&](const std::string& ext) {
    if (from == name + ext) return true;
    if (there(presets + "/" + name + ext)) { taken(); return false; }
    std::istringstream in(files::load_text(presets + "/" + from));
    std::string out, line;
    bool named = false;
    while (std::getline(in, line)) {
      if (!named && line.rfind("name", 0) == 0) { line = "name " + name; named = true; }
      out += line + "\n";
    }
    if (!named) out = "name " + name + "\n" + out;
    if (!files::save_text(presets + "/" + name + ext, out)) { say("CAN'T WRITE TO THE CARD", 2200); return false; }
    std::remove((presets + "/" + from).c_str());
    return true;
  };
  switch (what) {
    case W::SaveProject: {
      if (there(projects + "/" + name)) { taken(); return; }
      list_ = ListState{};
      g.unlock();
      save_project_as(name);
      return;
    }
    case W::RenameProject: {
      if (name != from) {
        if (there(projects + "/" + name)) { taken(); return; }
        if (std::rename((projects + "/" + from).c_str(), (projects + "/" + name).c_str()) != 0) { say("CAN'T RENAME IT ON THE CARD", 2200); return; }
        if (project_ == from) project_ = name;
      }
      view_ = View::Project;
      open_list(ListState::Mode::Project);
      for (size_t i = 0; i < list_.ids.size(); ++i) if (list_.ids[i] == name) list_.index = static_cast<int>(i);
      break;
    }
    case W::SavePreset: if (there(presets + "/" + name + ".preset")) { taken(); return; } save_preset(name); return;
    case W::SaveMain: if (there(presets + "/" + name + ".main")) { taken(); return; } save_main(name); return;
    case W::SaveChain: if (there(presets + "/" + name + ".chain")) { taken(); return; } save_chain(name); return;
    case W::RenameChain:
      if (!rename_file(".chain")) return;
      open_chains();
      for (size_t i = 1; i < list_.items.size(); ++i) if (list_.items[i] == name) list_.index = static_cast<int>(i);
      hear_chain();
      break;
    case W::RenamePreset:
      if (!rename_file(".preset")) return;
      modules::Library::get().scan_presets(presets);
      open_presets();
      if (const std::string eng(dev()->id()); stars_.erase(eng + " " + name_.old)) { stars_.insert(eng + " " + name); save_stars(); fill_presets(); }  // still a favorite
      for (size_t i = 0; i < list_.ids.size(); ++i) if (list_.ids[i] == name) list_.index = static_cast<int>(i);
      hear_preset();
      break;
    case W::RenameMain:
      if (!rename_file(".main")) return;
      if (e_.main_name == name_.old) e_.main_name = name;
      open_main_presets();
      break;
  }
  say("IT'S " + name + " NOW", 1500);
}

// B2 on a list of projects or presets: the one under the cursor, if it's yours.
void App::rename_selected() {  // engine lock held
  using W = Naming::What;
  const auto i = static_cast<size_t>(std::max(0, list_.index));
  if (i >= list_.ids.size()) return;
  if (list_.mode == ListState::Mode::Project) {
    const std::string id = list_.ids[i] == "=" ? project_ : list_.ids[i];
    if (id == "+" || id == "*" || id == "SD" || id.empty()) return;
    open_name(W::RenameProject, id, id);
    name_.fresh = false;
  } else if (chain_locks_) {
    if (i == 0 || i > own_chains_.size()) { say(i ? "THIS ONE CAME WITH MAGPIE" : "PUSH TO SAVE IT AND NAME IT", 1400); return; }
    const auto c = own_chains_[i - 1];
    e_.restore(*preset_was_);
    e_.track(t_).pattern.locks = chain_locks_->locks;
    preset_was_.reset();
    chain_locks_.reset();
    open_name(W::RenameChain, c.name, c.file);
    name_.fresh = false;
  } else if (list_.mode == ListState::Mode::Presets) {
    if (i >= found_.size() || !found_[i] || !found_[i]->yours) { say("THIS ONE CAME WITH MAGPIE · SHIFT + B3 SAVES YOUR OWN", 1800); return; }
    const auto p = *found_[i];
    if (preset_was_) { e_.restore(*preset_was_); e_.track(t_).mix.send = preset_sends_; preset_was_.reset(); }  // the sound you came with, while you spell
    open_name(W::RenamePreset, p.name, p.file);
    name_.fresh = false;
  } else if (list_.mode == ListState::Mode::Main) {
    if (i == 0 || i > mains_.size() || mains_[i - 1].file.empty()) { say("THIS ONE CAME WITH MAGPIE", 1400); return; }
    const auto p = mains_[i - 1];
    end_main(false);
    overlay_.clear();
    open_name(W::RenameMain, p.name, p.file);
    name_.old = p.name;
    name_.fresh = false;
  }
}

void App::save_project_as(const std::string& name) {  // takes the lock a piece at a time, so the music carries on
  std::string err;
  const bool ok = files::save_project(e_, name, &err);
  auto g = e_.lock();
  if (ok) project_ = name;
  if (std::exchange(new_after_, false) && ok) { new_project(); say("SAVED " + name + " · THIS IS A NEW PROJECT", 2500); return; }
  say(ok ? "SAVED " + name : "SAVE FAILED: " + err, 2500);
}

/* ---------------------------------------------------------------- NEW PROJECT */

void App::ask_new() {
  if (working()) return;
  auto g = e_.lock();
  if (view_ == View::Project) view_ = prev_view_;
  if (!touched_) { new_project(); return; }  // nothing's been done that could be lost
  list_ = ListState{};
  list_.mode = ListState::Mode::New;
  list_.items = {project_.empty() ? "SAVE THIS ONE FIRST" : "SAVE " + project_ + " FIRST", "START WITHOUT SAVING"};
  list_.notes = {"", ""};
  list_.ids = {"yes", "no"};
  list_.flags = {0, 0};
}

void App::new_project() {  // engine lock held
  std::string err;
  e_.stop();
  if (!files::load_project(e_, "", &err, &blank_)) { say("COULDN'T START A NEW ONE: " + err, 3000); return; }
  if (engine::Engine::classic_tracks) e_.dress_tracks(true);
  project_.clear();
  page_.clear(); pos_ = 0; t_ = 0; step_sel_ = step_page_ = 0; wrote_ = -1; step_edit_ = false;
  undo_.clear(); redo_.clear(); edit_target_ = nullptr;
  view_ = View::Sound;
  touched_ = changed_ = false;
  for (auto& k : knob_) k = Pickup{};
  say("A NEW PROJECT", 1500);
}

}  // namespace magpie
