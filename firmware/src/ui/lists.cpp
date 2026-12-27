// The lists that open over a screen: engines, effects, samples, projects, tunings. What's in them, and what choosing one does.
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

/* ---------------------------------------------------------------- where a sample goes */

std::vector<int> App::load_places() const {  // engine lock held
  std::vector<int> out;
  const auto& tr = e_.track(t_);
  const auto* s = tr.source();
  if (s && (s->uses_sample() || s->id() == "empty")) out.push_back(0);
  for (size_t p = 0; p < tr.lane.size(); ++p) {
    if (const auto* st = dynamic_cast<const dsp::Strike*>(tr.lane[p].get())) { out.push_back(kSlot + static_cast<int>(p) * 1000 + st->selected()); continue; }  // the pads pick which drum
    for (int k = 0; k < tr.lane[p]->slots(); ++k) out.push_back(kSlot + static_cast<int>(p) * 1000 + k);
  }
  out.push_back(1);
  out.push_back(2);
  if (tr.second() && tr.second()->uses_sample()) out.push_back(3);
  return out;
}

std::string App::load_name(int place) const {  // engine lock held
  if (place < kSlot) { static constexpr const char* kTo[] = {"ENGINE", "TAPE", "DISC", "2ND"}; return kTo[std::clamp(place, 0, 3)]; }
  const auto& tr = e_.track(t_);
  const auto p = static_cast<size_t>((place - kSlot) / 1000);
  const int k = (place - kSlot) % 1000;
  return p < tr.lane.size() && k < tr.lane[p]->slots() ? tr.lane[p]->slot_name(k) : "—";
}

bool App::fresh_slot(int place) const {
  const auto& tr = e_.track(t_);
  const auto p = static_cast<size_t>((place - kSlot) / 1000), k = static_cast<size_t>((place - kSlot) % 1000);
  if (p >= tr.lane.size()) return false;
  const auto b = tr.lane[p]->bundle();
  return !b || k >= b->size() || !(*b)[k] || (*b)[k]->path == "(init)";
}

int App::load_first() const {  // engine lock held
  const auto places = load_places();
  if (const auto* st = dynamic_cast<const dsp::Strike*>(e_.track(t_).source()); st && (view_ != View::Effects || pos_ == 0)) return kSlot + st->selected();  // the drum last played
  const int here = kSlot + (view_ == View::Sound ? 0 : pos_) * 1000;
  for (int p : places) if (p >= here && p < here + 1000 && fresh_slot(p)) return p;
  for (int p : places) if (p >= here && p < here + 1000) return p;
  for (int p : places) if (p >= kSlot && fresh_slot(p)) return p;
  return places.front();
}

void App::open_list(ListState::Mode mode) {  // engine lock held by the caller
  list_ = ListState{};
  list_.mode = mode;
  list_.pos = pos_;
  if (mode == ListState::Mode::ModType) {
    static constexpr const char* kNames[] = {"WAVE", "RANDOM", "FOLLOW", "ADSR", "SEQ", "LEAN", "FADER"};
    static constexpr const char* kSays[] = {"GOES ROUND", "JUMPS", "LOUDNESS", "EACH NOTE", "STEPS", "PRESSURE", "S+FADER"};
    const int now = e_.track(t_).mods[static_cast<size_t>(mod_sel_)].type;
    for (int i = 0; i < engine::Modulator::kTypes; ++i) {
      const int type = engine::Modulator::choice(i);
      list_.items.push_back(kNames[type]); list_.notes.push_back(kSays[type]); list_.ids.push_back(std::to_string(type)); list_.flags.push_back(type == now ? 1 : 0);
      if (type == now) list_.index = i;
    }
    return;
  }
  auto& tr = e_.track(t_);
  const int left = params::kBudget - e_.project_cost();
  auto cur = mode != ListState::Mode::Add && pos_ < static_cast<int>(tr.lane.size()) ? tr.lane[static_cast<size_t>(pos_)].get() : nullptr;
  const int freed = cur && !tr.bypass[static_cast<size_t>(pos_)] ? cur->spec().cost : 0;
  auto add_device = [&](const params::DeviceSpec& s, int budget) {
    list_.items.push_back(s.name);
    list_.ids.push_back(s.id);
    bool over = s.cost > budget;
    list_.notes.push_back(std::to_string(s.cost) + "%" + (over ? " OVER" : ""));
    list_.flags.push_back((cur && s.id == cur->id() ? 1 : 0) | (over ? 2 : 0));
  };
  auto from_files = [&](bool synths, int budget) {  // MAGPIE/modules: yours, after the built-in ones
    for (const auto& en : modules::Library::get().entries()) {
      if (en.file.ends_with(".drm") || en.file.ends_with(".syn") != synths) continue;
      if (en.module) {
        bool there = false;
        for (auto& d : tr.lane) there |= d->id() == en.module->spec.id && d.get() != cur;
        if (!there || synths) add_device(en.module->spec, budget);
        if (!there || synths) list_.notes.back() = "FILE " + list_.notes.back();
      } else if (en.preset) {
        const auto* s = params::find(en.preset->engine);
        list_.items.push_back(en.preset->name); list_.ids.push_back("=" + en.file);
        list_.notes.push_back("FILE " + std::to_string(s->cost) + "%"); list_.flags.push_back(s->cost > budget ? 2 : 0);
      } else {
        std::string name = en.file;
        for (char& c : name) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        list_.items.push_back(name); list_.ids.push_back("!" + en.file);
        list_.notes.push_back(en.problem.line ? "LINE " + std::to_string(en.problem.line) : "CAN'T LOAD"); list_.flags.push_back(0);
      }
    }
  };
  switch (mode) {
    case ListState::Mode::Source:
      list_.title = "ENGINES";
      if (pos_ == 1) list_.title = "SECOND SOUNDS";
      if (pos_ == 0) {  // by what it's for, first: I know I want a bass before I know which engine makes one
        list_.title = "SOUNDS AND ENGINES";
        for (const char* kind : {"FAVORITE", "YOURS", "KIT", "BASS", "LEAD", "PAD", "KEYS", "PLUCK", "MALLET", "BREAK", "TEXTURE"}) {
          const size_t n = of_kind(kind).size();
          if (!n) continue;
          const std::string k = kind;
          list_.items.push_back(k == "YOURS" || k == "KEYS" ? k : k == "BASS" ? "BASSES" : k + "S"); list_.ids.push_back("?" + k);
          list_.notes.push_back(std::to_string(n) + " SOUNDS"); list_.flags.push_back(0);
        }
      }
      for (int i = 0; i < params::kDeviceCount; ++i) if (params::kDevices[i].kind == params::DeviceKind::Source && (pos_ != 1 || engine::Engine::can_join(params::kDevices[i].id))) add_device(params::kDevices[i], left + freed);
      from_files(true, left + freed);
      if (pos_ == 0 && cur && cur->id() == "strike")  // and drums from files, for the one I played last
        for (const auto& en : modules::Library::get().entries()) {
          if (!en.file.ends_with(".drm")) continue;
          if (en.module) { list_.items.push_back(en.module->spec.name); list_.ids.push_back("#" + en.file); list_.notes.push_back("ONE DRUM"); }
          else { list_.items.push_back(shouted(en.file)); list_.ids.push_back("!" + en.file); list_.notes.push_back("LINE " + std::to_string(en.problem.line)); }
          list_.flags.push_back(0);
        }
      break;
    case ListState::Mode::Insert: case ListState::Mode::Add:
      list_.title = "EFFECTS";
      scan_chains();
      list_.items.push_back("CHAINS"); list_.ids.push_back("CHAINS"); list_.notes.push_back(std::to_string(engine::kChainCount + static_cast<int>(own_chains_.size())) + " READY"); list_.flags.push_back(0);
      for (int i = 0; i < params::kDeviceCount; ++i) {
        const auto& s = params::kDevices[i];
        if (s.kind == params::DeviceKind::Source) continue;
        bool in_lane = false;
        for (auto& d : tr.lane) if (d->id() == s.id && d.get() != cur) in_lane = true;
        if (!in_lane) add_device(s, left + (mode == ListState::Mode::Insert ? freed : 0));
      }
      from_files(false, left + (mode == ListState::Mode::Insert ? freed : 0));
      if (mode == ListState::Mode::Insert) { list_.items.push_back("REMOVE"); list_.ids.push_back("REMOVE"); list_.notes.push_back(""); list_.flags.push_back(0); }
      list_.items.push_back("AKAI'S KNOB FX PLUGINS"); list_.ids.push_back("STOCKFX"); list_.notes.push_back("STOCK"); list_.flags.push_back(0);
      break;
    case ListState::Mode::Browser: {
      list_.title = "SAMPLES";
      auto dir = files::samples_dir();
      for (auto& f : files::list_dir(dir)) {
        if (f.back() == '/') continue;
        list_.items.push_back(f); list_.ids.push_back(dir + "/" + f); list_.notes.push_back(""); list_.flags.push_back(0);
      }
      if (list_.items.empty()) { list_.items.push_back("NO .WAV FILES ON THE CARD"); list_.ids.push_back(""); list_.notes.push_back(""); list_.flags.push_back(2); }
      break;
    }
    case ListState::Mode::Tuning: case ListState::Mode::Table: {
      const bool scl = mode == ListState::Mode::Tuning;
      list_.title = scl ? "TUNINGS" : "WAVETABLES";
      const auto dir = scl ? files::tunings_dir() : files::wavetables_dir();
      const auto& now = scl ? files::user_tuning() : files::user_table();
      for (auto& f : files::list_dir(dir, scl ? ".scl" : ".wav")) {
        if (f.back() == '/') continue;
        list_.items.push_back(f); list_.ids.push_back(dir + "/" + f); list_.notes.push_back(""); list_.flags.push_back(f == now.name ? 1 : 0);
      }
      if (list_.items.empty()) { list_.items.push_back(scl ? "PUT .SCL IN MAGPIE/TUNINGS" : "PUT .WAV IN MAGPIE/WAVETABLES"); list_.ids.push_back(""); list_.notes.push_back(""); list_.flags.push_back(0); }
      break;
    }
    case ListState::Mode::Project: {
      list_.title = "PROJECT";
      if (!project_.empty()) { list_.items.push_back("SAVE " + project_); list_.ids.push_back("="); list_.notes.push_back(""); list_.flags.push_back(0); }
      list_.items.push_back("SAVE AS NEW"); list_.ids.push_back("+"); list_.notes.push_back(""); list_.flags.push_back(0);
      list_.items.push_back("NEW PROJECT"); list_.ids.push_back("*"); list_.notes.push_back("START AGAIN"); list_.flags.push_back(0);
      list_.items.push_back("SD CARD ACCESS"); list_.ids.push_back("SD"); list_.notes.push_back("STOCK"); list_.flags.push_back(0);
      for (auto& f : files::list_dir(files::projects_dir(), "\x01")) {
        if (f.back() != '/') continue;
        std::string n = f.substr(0, f.size() - 1);
        list_.items.push_back(n); list_.ids.push_back(n); list_.notes.push_back("LOAD"); list_.flags.push_back(0);
      }
      break;
    }
    case ListState::Mode::None: case ListState::Mode::Copy: case ListState::Mode::ModType: case ListState::Mode::Menu: case ListState::Mode::Settings: case ListState::Mode::Presets: case ListState::Mode::Main: case ListState::Mode::Recover: case ListState::Mode::Power: case ListState::Mode::Export: case ListState::Mode::Name: case ListState::Mode::Pads: case ListState::Mode::New: break;
  }
  if (mode == ListState::Mode::Add || mode == ListState::Mode::Insert) list_.index = 1;  // the first effect: CHAINS is one click up
  for (size_t i = 0; i < list_.flags.size(); ++i) if (list_.flags[i] & 1) list_.index = static_cast<int>(i);
  if (mode == ListState::Mode::Source && cur && cur->id() == "empty") list_.index = 0;  // an empty track: start at the first real sound
  if (mode == ListState::Mode::Source && cur && pos_ == 0)  // and any other at the kinds, or they're out of sight above the engines (the one in use is marked)
    for (size_t i = 0; i < list_.ids.size(); ++i) if (list_.ids[i] == (cur->id() == "strike" ? "?KIT" : cur->slices() ? "?BREAK" : "?BASS")) list_.index = static_cast<int>(i);
}

// A drum from a file, onto the one that was played last. Everything else about the drum stays STRIKE's.
bool App::put_drum(const std::string& file) {  // engine lock held
  auto* st = dynamic_cast<dsp::Strike*>(e_.track(t_).source());
  const auto drum = modules::Library::get().drum(file);
  if (!st || !drum) return false;
  keep_track("A DRUM FROM A FILE");
  const int k = st->selected();
  st->kill();
  st->put_slot(k, drum);
  st->fit(k);
  strike_row_ = k;
  if (view_ != View::Step) view_ = View::Sound;
  say(std::string(drum->drum->name()) + " IS " + st->slot_name(k) + " NOW · MODEL GOES BACK", 2200);
  return true;
}

void App::list_select() {
  touched_ = true;
  auto g = e_.lock();
  if (list_.items.empty()) return;
  const auto i = static_cast<size_t>(list_.index);
  const std::string id = list_.ids[i];
  if (list_.mode == ListState::Mode::Copy) { list_ = ListState{}; copy_pick(id); return; }
  if (list_.mode == ListState::Mode::ModType) {
    auto& m = e_.track(t_).mods[static_cast<size_t>(mod_sel_)];
    m.type = static_cast<engine::Modulator::Type>(std::atoi(id.c_str()));
    list_ = ListState{};
    for (auto& k : knob_) k = Pickup{};
    if (m.type != engine::Modulator::Seq) mod_steps_ = false;
    return;
  }
  if (list_.mode == ListState::Mode::Main) {
    if (i == 0) {
      const std::string file = files::free_name(files::presets_dir(), "MAIN-", ".main");
      end_main(true);
      open_name(Naming::What::SaveMain, file.substr(0, file.rfind('.')), "");
      return;
    }
    list_ = ListState{};
    end_main(true);
    say(e_.main_name + " · TURN A KNOB TO MAKE IT YOURS", 1800);
    return;
  }
  if (list_.mode == ListState::Mode::Presets) {
    if (id == "+" && chain_locks_) {
      std::string stem = files::free_name(files::presets_dir(), "CHAIN-", ".chain");
      preset_was_.reset();
      chain_locks_.reset();
      open_name(Naming::What::SaveChain, stem.substr(0, stem.rfind('.')), "");
      return;
    }
    if (id == "+") {
      std::string stem(e_.track(t_).lane[static_cast<size_t>(preset_pos_)]->id());
      for (char& ch : stem) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
      stem = files::free_name(files::presets_dir(), stem.substr(0, stem.find('.')) + "-", ".preset");
      preset_was_.reset();
      open_name(Naming::What::SavePreset, stem.substr(0, stem.rfind('.')), "");
      return;
    }
    const std::string name = list_.items[i];
    const bool first = preset_was_ && !preset_was_->devices.empty() && preset_was_->devices[0].id == "empty";
    if (chain_locks_) {
      list_ = ListState{};
      keep_preset();
      view_ = View::Effects;
      land_on_effects();
      say(i == 0 ? "NO EFFECTS" : name + " · IT'S YOURS TO CHANGE · SHIFT + − GOES BACK", 1800);
      return;
    }
    const bool whole = list_.title != "PRESETS";  // picked by kind (BASSES, KITS...): a sound of its own
    list_ = ListState{};
    keep_preset();
    if (first || (whole && preset_pos_ == 0)) sound_first();
    say(name + (first ? " · THE PADS PLAY IT · SEQ: STEPS" : " · SHIFT + − GOES BACK"), 1800);
    return;
  }
  if (id.size() > 1 && id[0] == '!') {  // a file that can't be loaded: say which line, and stay in the list
    for (const auto& en : modules::Library::get().entries())
      if (en.file == id.substr(1)) say((en.problem.line ? "LINE " + std::to_string(en.problem.line) + ": " : "") + en.problem.text, 6000);
    return;
  }
  if (list_.mode == ListState::Mode::Recover) { list_ = ListState{}; recover(id); return; }
  if (list_.mode == ListState::Mode::New) {
    list_ = ListState{};
    if (id == "no") { new_project(); return; }
    new_after_ = true;  // when it's saved
    if (project_.empty()) { open_name(Naming::What::SaveProject, files::free_name(files::projects_dir(), "PROJECT-", ""), ""); return; }
    g.unlock();
    save_project_as(project_);
    return;
  }
  if (list_.mode == ListState::Mode::Pads) { const std::string name = list_.items[i]; list_ = ListState{}; end_pads(true); say(name + " · AMOUNT IS K3, FOR ONE PAD AT A TIME", 1800); return; }
  if (id == "CHAINS") { open_chains(); return; }
  if (list_.mode == ListState::Mode::Export) { list_ = ListState{}; g.unlock(); if (id == "stop") export_stop_ = true; else if (!id.empty()) start_export(id); return; }
  if (list_.mode == ListState::Mode::Power) { list_ = ListState{}; if (!id.empty()) off_ = quit_ = true; return; }
  if (list_.mode == ListState::Mode::Menu) { list_ = ListState{}; g.unlock(); menu_select(static_cast<int>(i)); return; }
  if (id == "STOCKFX") { say("AKAI'S PLUGINS RUN ONLY IN THE STOCK APP · SHIFT+STOP 1 S QUITS TO IT", 2600); return; }
  if (id == "SD") { say("SD CARD ACCESS IS THE STOCK APP'S · QUIT WITH SHIFT+STOP 1 S, THEN MENU › SD CARD ACCESS", 3000); return; }
  if (list_.flags[i] & 2) { say("NOT ENOUGH DSP · " + std::to_string(params::kBudget - e_.project_cost()) + "% LEFT"); return; }
  auto& tr = e_.track(t_);
  auto mode = list_.mode;
  list_ = ListState{};
  switch (mode) {
    case ListState::Mode::Source: case ListState::Mode::Insert:
      if (id[0] == '?') { open_kind(id.substr(1)); return; }
      if (id == "REMOVE") { erase_lane(pos_); break; }
      if (id[0] == '#') { put_drum(id.substr(1)); break; }
      if (id.size() > 1 && id[0] == '=') {  // a .syn that begins FROM: the engine, with its settings
        for (const auto& en : modules::Library::get().entries()) if (en.preset && en.file == id.substr(1)) { apply_preset(*en.preset, pos_); if (pos_ == 0) sound_first(); say("LOADED " + en.preset->name); break; }
        break;
      }
      if (id == "empty" && pos_ == 0) { g.unlock(); clear_track(); return; }  // no sound is no track: its steps would only surprise whatever comes next
      page_.erase(std::to_string(t_) + " " + id);  // chosen anew: its first page
      if (pos_ == 0 && dsp::cuts_samples(id) && !tr.tape.empty()) {  // an engine that cuts samples, on a track with a loop on its tape: that's what it's for
        const auto loop = tr.tape.audio;
        keep_track("TAPE TO SLICES");
        let_go_of_step();
        if (!e_.replace(t_, 0, id)) { undo_.pop_back(); say("NOT ENOUGH DSP"); break; }
        tr.source()->set_sample(loop);
        e_.clear_tape(t_); undo_.back().tape = true;
        sound_first();
        say("THE LOOP ON THE TAPE IS IN " + std::string(params::find(id)->name) + " NOW · SHIFT + − UNDOES", 2800);
        break;
      }
      if (e_.replace(t_, pos_, id)) {
        if (auto* d = pos_ == 0 ? tr.source() : nullptr; d && e_.key_root >= 0)
          if (const int ri = params::param_index(d->spec(), "ROOT"); ri >= 0) d->set(ri, static_cast<float>(e_.key_root) / static_cast<float>(d->spec().params[ri].count - 1));
        if (pos_ == 0) sound_first();
        say("LOADED " + std::string(params::find(id)->name) + (pos_ != 0 || !step_sequenced() ? "" : e_.has_steps(tr) ? " · THE OLD STEPS PLAY IT · ERASE + SEQ CLEARS THEM" : " · THE PADS PLAY IT · SEQ: STEPS"), 2200);
      }
      break;
    case ListState::Mode::Add:
      fx_add_ = false;
      if (e_.add(t_, id, add_at_)) {
        const int n = static_cast<int>(tr.lane.size());
        pos_ = add_at_ >= 1 && add_at_ < n ? add_at_ : n - 1;
        const std::string before = pos_ > 0 ? std::string(tr.lane[static_cast<size_t>(pos_ - 1)]->spec().name) : "";
        say("ADDED " + std::string(params::find(id)->name) + " AFTER " + before + " · HOLD ITS PAD, TAP ANOTHER TO MOVE IT", 1800);
      }
      add_at_ = -1;
      break;
    case ListState::Mode::Browser: {
      view_ = prev_view_;
      const bool to_second = load_to_ == 3 && tr.second();
      auto* s = to_second ? tr.second() : tr.source();
      if (id.empty()) break;
      if (load_to_ >= kSlot) {
        const int where = (load_to_ - kSlot) / 1000, k = (load_to_ - kSlot) % 1000, t = t_;
        const std::string into = load_name(load_to_);
        const size_t used = files::memory_in_use(e_);
        g.unlock();
        auto got = files::prepare_sample(id, false, files::kMemoryBudget > used ? files::kMemoryBudget - used : 0, 0);
        g.lock();
        if (where >= static_cast<int>(e_.track(t).lane.size()) || k >= e_.track(t).lane[static_cast<size_t>(where)]->slots()) break;  // it changed while the file was read
        if (!got.sample) { say("LOAD FAILED: " + got.error, 2500); break; }
        auto* into_it = e_.track(t).lane[static_cast<size_t>(where)].get();
        auto* st = dynamic_cast<dsp::Strike*>(into_it);
        const bool was_one = st && st->sampled(k);
        into_it->put_slot(k, got.sample);
        if (st) {  // a drum: its knobs stay as they are if it was a sample already
          if (!was_one) st->fit(k);
          st->select(k); strike_row_ = k;
          say(id.substr(id.rfind('/') + 1) + " → " + into + (was_one ? "" : " · MODEL GOES BACK TO THE SYNTH"), 2200);
          break;
        }
        const int next = load_first();
        const bool more = next >= kSlot && next != load_to_ && fresh_slot(next);
        say(id.substr(id.rfind('/') + 1) + " → " + into + (more ? " · SAMPLE SELECT: " + load_name(next) + " NEXT" : ""), 2200);
        break;
      }
      if (load_to_ != 0 && !to_second) { g.unlock(); load_to(id); return; }
      const bool fresh = !to_second && s && s->id() == "empty";
      if (fresh) { if (!e_.replace(t_, 0, "sampler")) { say("NOT ENOUGH DSP FOR A SAMPLER"); break; } s = tr.source(); pos_ = 0; }
      if (!s || !s->uses_sample()) { say("THIS ENGINE TAKES NO SAMPLES"); break; }
      // the budget counts what's loaded now, minus what this load replaces
      const size_t used = files::memory_in_use(e_) - s->memory_bytes();
      const size_t free_bytes = files::kMemoryBudget > used ? files::kMemoryBudget - used : 0;
      const bool stream = s->id() == "stream";
      g.unlock();  // reading the card can take a while; don't hold the audio thread up
      auto* lp = dynamic_cast<dsp::Looper*>(s);
      const double max_s = lp ? lp->tape_seconds() : 0;  // LOOPER keeps its first TAPE seconds
      auto got = files::prepare_sample(id, stream, free_bytes, max_s);
      g.lock();
      s = to_second ? tr.second() : tr.source();  // the lane may have changed while the file was read
      if (!s || !s->uses_sample()) break;
      const std::string name = id.substr(id.rfind('/') + 1);
      if (got.disk && s->set_disk(got.disk)) { sound_first(); say("STREAMING " + name + " FROM THE CARD", 1800); break; }
      if (!got.sample) { say("LOAD FAILED: " + got.error, 2500); break; }
      s->set_sample(got.sample);
      sound_first();
      const size_t left = files::kMemoryBudget - std::min(files::kMemoryBudget, files::memory_in_use(e_));
      if (fresh) { say("LOADED " + name + " · THE PADS PLAY IT · SEQ: STEPS", 2200); break; }
      say(got.trimmed ? "LOADED THE FIRST " + params::format(lp->spec().params[params::param_index(lp->spec(), "TAPE")], params::to_norm(lp->spec().params[params::param_index(lp->spec(), "TAPE")], static_cast<float>(max_s))) + " OF " + name + " · TAPE" : "LOADED " + name + " · " + std::to_string(left >> 20) + " MB FREE", got.trimmed ? 2200 : 1500);
      break;
    }
    case ListState::Mode::Tuning: case ListState::Mode::Table: {
      if (id.empty()) break;
      const bool scl = mode == ListState::Mode::Tuning;
      const std::string name = id.substr(id.rfind('/') + 1);
      g.unlock();  // the card, and then a second or so of sums for a wavetable
      std::string err;
      if (working()) return;
      const bool ok = scl ? files::load_tuning(e_, id, &err) : files::load_table(e_, id, &err);
      g.lock();
      if (!ok) { say(name + ": " + err, 4000); break; }
      auto* d = e_.track(t_).source();  // the track I'm on plays it, if it can
      int pi = -1;
      for (const char* label : {scl ? "TUNING" : "TABLE A", scl ? "TUNING" : "TABLE"}) if (d && pi < 0) pi = params::param_index(d->spec(), label);
      if (pi >= 0) {
        const auto& ps = d->spec().params[pi];
        for (int k = 0; k < ps.count; ++k) if (std::string_view(ps.names[k]) == "USER") { begin_edit(d); d->set(pi, static_cast<float>(k) / static_cast<float>(ps.count - 1)); }
      }
      say((scl ? "TUNING · " : "WAVETABLE · ") + name + (pi >= 0 ? "" : scl ? " · IT'S USER ON LATTICE, WAVETABLE AND SWARM" : " · IT'S USER ON WAVETABLE AND SWARM"), 2500);
      break;
    }
    case ListState::Mode::Project: {
      view_ = prev_view_;
      std::string err;
      if (id == "*") { g.unlock(); ask_new(); return; }
      if (id == "+") { open_name(Naming::What::SaveProject, files::free_name(files::projects_dir(), "PROJECT-", ""), ""); }
      else if (id == "=") { g.unlock(); save_project_as(project_); }
      else {
        if (working()) return;
        bool ok = files::load_project(e_, id, &err);
        page_.clear(); pos_ = 0;
        undo_.clear(); redo_.clear(); edit_target_ = nullptr;
        if (ok) { project_ = id; while (!project_.empty() && project_.back() == '/') project_.pop_back(); }
        say(ok ? "LOADED " + id + (err.empty() ? "" : " · " + err) : "LOAD FAILED: " + err, err.empty() ? 2500 : 4500);
      }
      break;
    }
    case ListState::Mode::None: case ListState::Mode::Copy: case ListState::Mode::ModType: case ListState::Mode::Menu: case ListState::Mode::Settings: case ListState::Mode::Presets: case ListState::Mode::Main: case ListState::Mode::Recover: case ListState::Mode::Power: case ListState::Mode::Export: case ListState::Mode::Name: case ListState::Mode::Pads: case ListState::Mode::New: break;
  }
}

}  // namespace magpie
