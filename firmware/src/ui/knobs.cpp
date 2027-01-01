// K1-K3 and the fader: which setting each one reaches on this screen, and turning it without a jump.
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

/* ---------------------------------------------------------------- knobs */

// A device's settings in reading order (the slots of its pages), shown six at a time.
std::vector<int> App::plist(const dsp::Device* d) const {
  std::vector<std::pair<int, int>> by_slot;
  for (int i = 0; i < d->count(); ++i) if (d->spec().params[i].slot >= 0) by_slot.push_back({d->spec().params[i].slot, i});
  std::sort(by_slot.begin(), by_slot.end());
  std::vector<int> out;
  for (auto& p : by_slot) {
    if (p.first == params::kEnvelopePage || p.first == params::kEqPage || p.first == params::kLaterPage) while (out.size() % kPerPage) out.push_back(-1);  // EQ and ENVELOPE start on a fresh one
    out.push_back(p.second);
  }
  return out;
}

int App::own_pages(const dsp::Device* d) const {
  int n = dev_pages(d) - (d->has_touch() ? 1 : 0) - (has_second_page(d) ? 1 : 0) - (has_lean_page(d) ? 1 : 0);
  while (n > 1 && (n - 1 == envelope_page(d) || n - 1 == eq_page(d))) --n;
  return n;
}

int App::dev_pages(const dsp::Device* d) const {
  const int n = std::max(1, (static_cast<int>(plist(d).size()) + kPerPage - 1) / kPerPage);
  return n + (d->has_touch() && (view_ == View::Sound || view_ == View::Effects) ? 1 : 0) + (has_second_page(d) ? 1 : 0) + (has_lean_page(d) ? 1 : 0);
}

bool App::on_touch(const dsp::Device* d) const {
  return d && d->has_touch() && (view_ == View::Sound || view_ == View::Effects) && std::min(page(d), dev_pages(d) - 1) == dev_pages(d) - 1;
}

std::vector<screen::Cell> App::device_cells(const dsp::Device* d) const {
  std::vector<screen::Cell> cells;
  dsp::Device::Shape shape;
  // the times each kind has no use for: bits for ATTACK, DECAY, SUSTAIN, RELEASE
  static constexpr int kUnused[dsp::Env::kKinds] = {0, 0b0110, 0, 0, 0b0100, 0b1100, 0, 0};
  const int unused = d->envelope(&shape) ? kUnused[std::clamp(shape.kind, 0, dsp::Env::kKinds - 1)] : 0;
  for (int idx : plist(d)) {
    if (idx < 0) { cells.push_back(screen::Cell{}); continue; }
    cells.push_back(screen::Cell{d->label(idx), d->text(idx), d->get(idx)});
    if (d->spec().params[idx].unit == params::Unit::Db) cells.back().unit = "dB";
    const int which = d->spec().params[idx].slot - params::kEnvelopePage - 1;
    if (which >= 0 && which < 4 && (unused >> which & 1)) cells.back().value = "—";
    int pos = -1;
    for (size_t k = 0; k < e_.track(t_).lane.size(); ++k) if (e_.track(t_).lane[k].get() == d) pos = static_cast<int>(k);
    for (int k = 0; k < engine::kMods; ++k)  // which modulators move it
      for (const auto& tg : e_.track(t_).mods[static_cast<size_t>(k)].targets) if (tg.pos == pos && tg.param == idx && std::fabs(tg.amount) > 0.004f) {
        cells.back().mods |= 1 << k;
        if (map_latch_ && k == mod_sel_) cells.back().value = (tg.amount > 0 ? "+" : "") + std::to_string(static_cast<int>(std::lround(tg.amount * 100)));
      }
  }
  const bool touch = d->has_touch() && (view_ == View::Sound || view_ == View::Effects), second = has_second_page(d), lean = has_lean_page(d);
  if (touch || second || lean) cells.resize(static_cast<size_t>((dev_pages(d) - touch - second - lean) * kPerPage));  // those pages start on a fresh one
  if (lean) { for (auto& c : lean_cells()) cells.push_back(c); }
  if (second) { for (auto& c : second_cells()) cells.push_back(c); }
  if (touch) for (int i = 0; i < dsp::kTouchParams; ++i) cells.push_back(screen::Cell{d->touch_label(i), d->touch_text(i), d->touch_get(i)});
  return cells;
}

int App::dev_param(const dsp::Device* d, int col) const {
  const auto l = plist(d);
  const size_t i = static_cast<size_t>(std::min(page(d), dev_pages(d) - 1) * kPerPage + slot(col));
  return i < l.size() ? l[i] : -1;
}

void App::fill_six(screen::Model& m, const std::vector<screen::Cell>& cells, int pg) {
  for (int r = 0; r < 2; ++r)
    for (int c = 0; c < 3; ++c) {
      const size_t i = static_cast<size_t>(pg * kPerPage + r * 3 + c);
      m.rows[static_cast<size_t>(r)][static_cast<size_t>(c)] = i < cells.size() ? cells[i] : screen::Cell{};
    }
  m.active_row = shift() ? 1 : 0;
}

void App::turn_param(dsp::Device* d, int idx, float pos01) {
  if (!d || idx < 0) return;
  if (edit_target_ != d) begin_edit(d);
  const std::string was_text = d->text(idx);
  d->set(idx, pos01);
  if (d->text(idx) == "USER" && was_text != "USER") {  // whose?
    const bool scl = d->label(idx) == "TUNING";
    const auto& f = scl ? files::user_tuning() : files::user_table();
    say(f.name.empty() ? std::string("USER · LOAD ONE FROM THE MENU: ") + (scl ? "YOUR TUNINGS" : "YOUR WAVETABLES") : "USER · " + f.name, 1500);
  }
  if (loop_was_[static_cast<size_t>(t_)].d == d) loop_was_[static_cast<size_t>(t_)] = LoopWas{};  // set by hand: that's where it starts from now
  if (midi_.learning()) {  // MIDI LEARN: this is the setting the next controller moves
    midi_.learn_target(t_, pos_, idx);
    say("LEARN " + d->label(idx) + " · NOW MOVE A CONTROLLER", 1500);
  }
}

void App::map_turn(int col, float delta) {
  auto* d = dev();
  const int idx = dev_param(d, col);
  if (idx < 0) { say("A MODULATOR CAN'T MOVE THIS ONE", 900); return; }
  auto& m = e_.track(t_).mods[static_cast<size_t>(mod_held_)];
  engine::ModTarget* slot = nullptr;
  for (auto& tg : m.targets) if (tg.pos == pos_ && tg.param == idx) slot = &tg;
  if (!slot) for (auto& tg : m.targets) if (tg.pos < 0) { slot = &tg; tg.pos = pos_; tg.param = idx; tg.amount = 0; break; }
  if (!slot) { say("8 TARGETS ALREADY"); return; }
  slot->amount = dsp::clampf(slot->amount + delta * 2.0f, -1, 1);
  static constexpr const char* kSym[] = {"1", "2", "3", "4", "LEAN"};
  say(std::string(mod_held_ == engine::kLeanMod ? "" : "MOD ") + kSym[std::clamp(mod_held_, 0, 4)] + " → " + d->label(idx) + " " + std::to_string(static_cast<int>(slot->amount * 100)) + (e_.track(t_).bypass[static_cast<size_t>(pos_)] ? " · IT'S OFF: B3" : ""), 900);
}

// Takeover, as on stock: CATCH waits for the knob to reach the value; SCALED moves the
// value toward the knob in proportion until they meet; INSTANT jumps.
bool App::catches(Pickup& p, const KnobTarget& k, float& pos01, Takeover how) {
  constexpr float kNear = 0.02f;
  if (how == Takeover::Instant) { p = Pickup{k.key, k.idx, pos01, true, k.cur}; return true; }
  if (p.target != k.key || p.idx != k.idx) {
    p = Pickup{k.key, k.idx, pos01, std::fabs(pos01 - k.cur) < kNear, k.cur, k.cur};
    return p.locked;
  }
  p.cur = k.cur;
  const float knob = pos01;
  if (!p.locked) {
    const float cur = how == Takeover::Scaled ? p.val : k.cur;  // a setting with four choices would round small turns away
    const float a = p.last - cur, b = knob - cur;
    if (std::fabs(b) < kNear || (a < 0) != (b < 0)) p.locked = true;  // reached or crossed it
    else if (how == Takeover::Scaled && knob != p.last) {
      // the value covers the room left on its side in the same proportion as the knob
      const float room_k = knob > p.last ? 1.0f - p.last : p.last, room_v = knob > p.last ? 1.0f - cur : cur;
      const float v = room_k > 1e-4f ? cur + (knob - p.last) * room_v / room_k : knob;
      p.last = knob;
      pos01 = p.val = std::clamp(v, 0.0f, 1.0f);
      if (std::fabs(pos01 - knob) < kNear) p.locked = true;
      return true;
    }
  }
  p.last = knob;
  return p.locked;
}

std::optional<App::KnobTarget> App::knob_target(int col) {
  auto norm = [](int v, int lo, int hi) { return hi > lo ? static_cast<float>(v - lo) / static_cast<float>(hi - lo) : 0.0f; };
  auto bin = [](int v, int n) { return (static_cast<float>(v) + 0.5f) / static_cast<float>(n); };  // for floor(pos * n) setters
  auto device = [&]() -> std::optional<KnobTarget> {
    auto* d = dev();
    if (on_lean(d)) return KnobTarget{&e_.track(t_).lean, slot(col), e_.track(t_).lean[static_cast<size_t>(slot(col))] * 0.5f + 0.5f};
    if (on_second(d)) return second_target(slot(col));
    if (on_touch(d)) {
      const int sel = d->id() == "strike" ? static_cast<dsp::Strike*>(d)->selected() : 0;  // INTO is per drum
      return KnobTarget{&d->touch, slot(col) + 10 * (slot(col) == dsp::kInto ? sel : 0), d->touch_get(slot(col))};
    }
    const int idx = dev_param(d, col);
    if (idx < 0) return std::nullopt;
    if (auto* st = dynamic_cast<dsp::Strike*>(d); st && st->own(idx)) return KnobTarget{d, idx + 1000 * (st->selected() + 1), d->get(idx)};  // another drum: catch again
    return KnobTarget{d, idx, d->get(idx)};
  };
  auto& tr = e_.track(t_);
  auto* s = tr.source();
  const int k = slot(col);
  switch (view_) {
    case View::Browser: return k == 0 ? std::optional<KnobTarget>(KnobTarget{&e_.preview_level, 0, e_.preview_level}) : std::nullopt;
    case View::Sound:
      if (panel_ == Panel::Arp) return arp_knob_target(col);
      if (panel_ == Panel::Levels) {
        const int ri = s ? params::param_index(s->spec(), "ROOT") : -1, ai = s ? params::param_index(s->spec(), "APX") : -1;
        if (k == 0 && ri >= 0) return KnobTarget{s, ri, s->get(ri)};
        if (k == 1) return s && s->id() != "strike" && !s->counts_pieces() && dsp::takes_scales(s->tuning()) ? std::optional<KnobTarget>(KnobTarget{&tr.scale, 0, bin(tr.scale_now(), dsp::kScaleCount)}) : std::nullopt;
        if (k == 2) return KnobTarget{&keys_oct_, 0, bin(keys_oct_ + 2, 7)};
        if (k == 3) return KnobTarget{&full_level_, 0, full_level_ ? 1.0f : 0.0f};
        const int vi = s ? params::param_index(s->spec(), "LEVEL") : -1;
        if (k == 4 && vi >= 0) return KnobTarget{s, vi, s->get(vi)};
        if (k == 5 && ai >= 0) return KnobTarget{s, ai, s->get(ai)};
        return std::nullopt;
      }
      if (panel_ == Panel::Chop) {
        const int si = s ? params::param_index(s->spec(), "START") : -1, li = s ? params::param_index(s->spec(), "LENGTH") : -1;
        if (k == 0) return KnobTarget{&chop_n_, 0, chop_n_ == 4 ? 0.0f : chop_n_ == 8 ? 0.5f : 1.0f};
        if (k == 1 && si >= 0) return KnobTarget{s, si, s->get(si)};
        if (k == 2 && li >= 0) return KnobTarget{s, li, s->get(li)};
        return std::nullopt;
      }
      return device();
    case View::Effects: {
      if (mod_held_ >= 0) return std::nullopt;  // mapping turns are relative
      if (!mod_edit_) return device();
      auto& m = tr.mods[static_cast<size_t>(mod_sel_)];
      if (m.type == engine::Modulator::Seq && mod_steps_) {
        if (k == 0) return KnobTarget{&m.steps[static_cast<size_t>(mod_step_sel_)], 0, m.steps[static_cast<size_t>(mod_step_sel_)]};
        if (k == 1) return KnobTarget{&m.seq_len, 0, norm(m.seq_len, 1, engine::kSeqSteps)};
        if (k == 2) return KnobTarget{&m.glide, 0, m.glide};
        return std::nullopt;
      }
      if (m.type == engine::Modulator::Lean) {
        if (k == 0) return KnobTarget{&m.shape, 0, bin(m.shape, engine::kLeanByCount)};
        if (k == 3) return KnobTarget{&m.curve, 0, bin(m.curve, 3)};
      }
      if (k == 0) return KnobTarget{&m.type, 0, bin(engine::Modulator::chosen(m.type), engine::Modulator::kTypes)};
      if (k == 1) return KnobTarget{&m.rate, 0, bin(m.rate, 13)};
      if (k == 2) return KnobTarget{&m.depth, 0, m.depth};
      if (k == 3) return KnobTarget{&m.shape, 0, bin(m.shape, 4)};
      if (k == 5) return KnobTarget{&m.glide, 0, m.glide};
      return std::nullopt;
    }
    case View::Mix: {
      if (mix_page_ > 0) {
        return main_target(k);
      }
      if (k == 0) return KnobTarget{&tr.mix.level_db, 0, (tr.mix.level_db + 60.0f) / 66.0f};
      if (k == 1) return KnobTarget{&tr.mix.pan, 0, (tr.mix.pan + 1.0f) / 2.0f};
      if (k == 2) return KnobTarget{&tr.mix.filter, 0, (tr.mix.filter + 1.0f) / 2.0f};
      auto& snd = tr.mix.send[static_cast<size_t>((t_ + 1 + (k - 3)) % 4)];
      return KnobTarget{&snd, 0, snd};
    }
    case View::Perform: {
      auto& m = e_.macros()[static_cast<size_t>(macro_sel_)];
      if (k == 0) return KnobTarget{&m.value, 0, m.value};
      if (k == 2) return KnobTarget{&m.targets[0].amount, 0, (m.targets[0].amount + 1.0f) / 2.0f};
      return std::nullopt;
    }
    case View::Scene: {
      auto& pat = tr.pattern;
      if (chain_) return song_target(k);
      if (k == 0) return KnobTarget{&pat.length, 0, norm(pat.length, 1, engine::kSteps)};
      if (k == 1) return KnobTarget{&pat.speed, 0, norm(pat.speed, 0, engine::kSpeedCount - 1)};
      if (k == 2) return KnobTarget{&pat.swing, 0, (pat.swing - 50.0f) / 25.0f};
      static const int kBpmKey = 0;  // the tempo lives in the engine; any fixed address will do
      if (k == 3) return KnobTarget{&kBpmKey, 0, (e_.bpm() - 40.0f) / 200.0f};
      return std::nullopt;
    }
    case View::Step: return step_knob_target(col);
    case View::Record:
      if (k == 0) return KnobTarget{&rec_src_, 0, bin(rec_src_, 6)};
      if (k == 1) return KnobTarget{&e_.press_bars, 0, bin(e_.press_bars == 0 ? 0 : e_.press_bars == 1 ? 1 : e_.press_bars == 2 ? 2 : e_.press_bars == 4 ? 3 : 4, 5)};
      if (k == 2) return KnobTarget{&tr.tape.level, 0, tr.tape.level};
      return std::nullopt;
    default: return std::nullopt;
  }
}

void App::absolute(surface::Control c, int value) {
  const int col = c == surface::Control::K1 ? 0 : c == surface::Control::K2 ? 1 : 2;
  float pos01 = static_cast<float>(value) / 127.0f;
  const float delta = knob_pos_[static_cast<size_t>(col)] < 0 ? 0.0f : pos01 - knob_pos_[static_cast<size_t>(col)];
  knob_pos_[static_cast<size_t>(col)] = pos01;
  if (help_) { std::string k = col == 0 ? "K1" : col == 1 ? "K2" : "K3"; explain(k, k); return; }
  auto g = e_.lock();
  if (guard_) {  // a turn stays with the setting it began on: if the page has changed under it, the knob waits for me to stop
    const auto c1 = static_cast<size_t>(col);
    const std::string here = place();
    const bool same_turn = now_ - turning_at_[c1] < 400;
    turning_at_[c1] = now_;
    if (!same_turn) turning_[c1] = here;
    else if (turning_[c1] != here) { say("THE PAGE CHANGED · STOP, THEN TURN AGAIN", 900); return; }
  }
  if (list_.mode == ListState::Mode::Settings) { if (col == 0) settings_knob(pos01); return; }
  if (list_.mode == ListState::Mode::Name) { if (col == 0 && std::fabs(delta) > 0) name_knob(pos01); return; }
  const bool files = view_ == View::Browser && list_.mode == ListState::Mode::Browser;
  if (files && slot(col) != 0) return;
  if (list_.mode != ListState::Mode::None && !files && (list_.mode != ListState::Mode::Presets || chain_locks_)) return;  // the screen is a list: what the knobs would change is hidden behind it
  if (shift() && pads_play() && std::fabs(delta) > 0) shift_turned_ = true;  // reaching the bottom row: the pads play, so I can hear it
  if (view_ == View::Effects && b2_held_) { b2_used_ = true; mod_held_ = mod_sel_; map_turn(col, delta); return; }  // B2 held: map the selected modulator
  if (view_ == View::Mix && b2_held_) { b2_used_ = true; map_mix(slot(col), delta); return; }
  if (view_ == View::Effects && mod_held_ >= 0) { map_turn(col, delta); return; }
  if (view_ == View::Sound && map_latch_) { mod_held_ = mod_sel_; map_turn(col, delta); return; }  // MAP, as in EFFECTS
  const bool device_knobs = (view_ == View::Sound && panel_ == Panel::None) || (view_ == View::Effects && !mod_edit_);
  if (erase_ && device_knobs) {  // ERASE + knob: back to the default
    auto* d = dev();
    int idx = dev_param(d, col);
    if (on_lean(d)) { lean_knob(slot(col), 0.5f); say(lean_cells()[static_cast<size_t>(slot(col))].label + ": LEANING LEAVES IT ALONE"); return; }
    if (on_second(d)) {
      auto* two = e_.track(t_).second();
      if (!two) return;
      if (slot(col) == 0) { e_.set_second(t_, ""); say("THE SECOND SOUND IS GONE"); return; }
      second_knob(slot(col), slot(col) == 1 ? 0.83f : slot(col) == 2 ? 0.3f : slot(col) == 3 ? 0.7f : slot(col) == 4 ? 1.0f : 0.0f);
      return;
    }
    if (on_touch(d)) {
      begin_edit(d);
      d->touch_set(slot(col), dsp::make_device(d->id())->touch_get(slot(col)));
      say(d->touch_label(slot(col)) + " DEFAULT");
      return;
    }
    if (idx >= 0) { begin_edit(d); d->set(idx, params::default_norm(d->spec().params[idx])); say(d->label(idx) + " DEFAULT"); }
    return;
  }
  if (!erase_) {  // Catch: wait until the knob reaches the value
    if (auto k = knob_target(col); k && k->key) {
      k->cur = std::clamp(k->cur, 0.0f, 1.0f);  // a value from outside this knob's range (another engine's note) is caught at the end
      auto& p = knob_[static_cast<size_t>(col)];
      if (take_knobs_ == Takeover::Scaled && (p.target != k->key || p.idx != k->idx) && std::fabs(delta) > 0) p = Pickup{k->key, k->idx, pos01 - delta, false, k->cur, k->cur};  // where the knob was is known, so the first click counts too
      if (!catches(p, *k, pos01, take_knobs_)) {
        if (take_knobs_ == Takeover::Scaled) return;  // the first word from this knob since MAGPIE started: from the next click it moves the value
        const std::string kn = col == 0 ? "K1" : col == 1 ? "K2" : "K3";
        say(kn + (k->cur > pos01 ? " · TURN UP TO CATCH" : " · TURN DOWN TO CATCH"), 700);
        return;
      }
    }
  }
  auto& tr = e_.track(t_);
  auto* s = tr.source();
  const int k = slot(col);
  auto at = [&](int lo, int hi) { return lo + static_cast<int>(std::lround(pos01 * static_cast<float>(hi - lo))); };
  switch (view_) {
    case View::Browser: if (k == 0) { e_.preview_level = pos01 < 0.02f ? 0.0f : pos01; if (e_.preview_level > 0 && !file_on_) file_due_ = now_ + 150; } break;
    case View::Sound: {
      if (panel_ == Panel::Arp) { arp_knob(col, pos01); break; }
      if (panel_ == Panel::Levels) {
        const int ri = s ? params::param_index(s->spec(), "ROOT") : -1, ai = s ? params::param_index(s->spec(), "APX") : -1;
        if (k == 0 && ri >= 0) s->set(ri, pos01);
        if (k == 1 && s && s->id() != "strike" && !s->counts_pieces()) {
          if (dsp::takes_scales(s->tuning())) set_scale(static_cast<int>(pos01 * (static_cast<float>(dsp::kScaleCount) - 0.01f)));
          else say(std::string(params::kTuningNames[s->tuning()]) + " IS A SCALE ALREADY", 1200);
        }
        if (k == 2) keys_oct_ = std::clamp(static_cast<int>(pos01 * 6.99f) - 2, -2, 4);
        if (k == 3) full_level_ = pos01 > 0.5f;
        if (k == 4 && s && params::param_index(s->spec(), "LEVEL") >= 0) s->set(params::param_index(s->spec(), "LEVEL"), pos01);
        if (k == 5 && ai >= 0) s->set(ai, pos01);
        break;
      }
      if (panel_ == Panel::Chop) {
        const int si = s ? params::param_index(s->spec(), "START") : -1, li = s ? params::param_index(s->spec(), "LENGTH") : -1;
        if (k == 0) chop_n_ = pos01 < 0.34f ? 4 : pos01 < 0.67f ? 8 : 16;
        if (k == 1 && si >= 0) s->set(si, pos01);
        if (k == 2 && li >= 0) s->set(li, pos01);
        break;
      }
      [[fallthrough]];
    }
    case View::Effects: {
      if (view_ == View::Effects && mod_edit_) {
        auto& m = tr.mods[static_cast<size_t>(mod_sel_)];
        if (m.type == engine::Modulator::Seq && mod_steps_) {
          if (k == 0) m.steps[static_cast<size_t>(mod_step_sel_)] = pos01;
          if (k == 1) m.seq_len = at(1, engine::kSeqSteps);
          if (k == 2) m.glide = pos01;
          break;
        }
        if (m.type == engine::Modulator::Lean && (k == 0 || k == 3)) { (k == 0 ? m.shape : m.curve) = std::clamp(static_cast<int>(pos01 * 2.99f), 0, 2); break; }
        if (k == 0) { m.type = engine::Modulator::choice(std::clamp(static_cast<int>(pos01 * (engine::Modulator::kTypes - 0.01f)), 0, engine::Modulator::kTypes - 1)); if (m.type != engine::Modulator::Seq) mod_steps_ = false; }
        if (m.type == engine::Modulator::Fader && (k == 1 || k == 3)) { say("THE FADER MOVES IT", 700); break; }
        if (k == 1) m.rate = std::clamp(static_cast<int>(pos01 * 12.99f), 0, 12);
        if (k == 2) m.depth = pos01;
        if (k == 3) m.shape = std::clamp(static_cast<int>(pos01 * 3.99f), 0, 3);
        if (k == 4) say("HOW MANY SETTINGS IT MOVES · HOLD B2 AND TURN ONE TO ADD IT", 1200);
        if (k == 5) m.glide = pos01;
        break;
      }
      auto* d = dev();
      if (on_lean(d)) { lean_knob(slot(col), pos01); break; }
      if (on_second(d)) { second_knob(slot(col), pos01); break; }
      if (on_touch(d)) {
        if (edit_target_ != d) begin_edit(d);
        d->touch_set(slot(col), pos01);
        break;
      }
      const int idx = dev_param(d, col);
      turn_param(d, idx, pos01);
      if (view_ == View::Effects && idx >= 0 && tr.bypass[static_cast<size_t>(pos_)]) say(std::string(d->spec().name) + " IS OFF · B3 TURNS IT ON", 900);
      if (e_.seq_rec && e_.playing() && idx >= 0 && engine::Engine::sequenced(s)) {  // motion recording
        const int voice = lock_voice(d, idx);
        e_.record_lock(t_, pos_, idx, voice, d->get(idx));
        d->set_lock(idx, d->get(idx), voice);
        tr.locked = true;
      }
      break;
    }
    case View::Mix:
      if (mix_page_ > 0) { main_knob(k, pos01); break; }
      if (k == 0 && tr.mix.level_db > -61) tr.mix.level_db = dsp::lerp(-60.0f, 6.0f, pos01);
      if (k == 1) tr.mix.pan = pos01 * 2 - 1;
      if (k == 2) tr.mix.filter = pos01 * 2 - 1;
      if (k >= 3) tr.mix.send[static_cast<size_t>((t_ + 1 + (k - 3)) % 4)] = pos01;
      break;
    case View::Perform: {
      auto& m = e_.macros()[static_cast<size_t>(macro_sel_)];
      if (k == 0) m.value = pos01;
      if (k == 1 || k == 3) say("WHAT THIS MACRO MOVES: NOTHING TO SET", 900);
      if (k == 2) m.targets[0].amount = pos01 * 2 - 1;
      break;
    }
    case View::Scene:
      if (chain_) { song_knob(k, pos01); break; }
      if (k == 0) { tr.pattern.length = at(1, engine::kSteps); step_page_ = std::min(step_page_, (tr.pattern.length - 1) / engine::kPageSteps); }
      if (k == 1) tr.pattern.speed = at(0, engine::kSpeedCount - 1);
      if (k == 2) tr.pattern.swing = 50.0f + std::round(pos01 * 25.0f);
      if (k == 3) e_.set_bpm(dsp::lerp(40.0f, 240.0f, pos01));
      break;
    case View::Step: step_knob(col, pos01, delta); break;
    case View::Record: {
      static constexpr int kBars[] = {0, 1, 2, 4, 8};
      if (k == 0) rec_src_ = std::clamp(static_cast<int>(pos01 * 5.99f), 0, 5);
      if (k == 1) e_.press_bars = kBars[std::clamp(static_cast<int>(pos01 * 4.99f), 0, 4)];
      if (k == 2) tr.tape.level = pos01;
      break;
    }
    default: break;
  }
}

/* ---------------------------------------------------------------- the fader */

int App::fader_place() const {
  switch (view_) {
    case View::Step: return 1;
    case View::Perform: return 2;
    case View::Effects: return mod_edit_ ? 4 : 3;
    case View::Mix: return 5;
    case View::Scene: return 6;
    case View::Record: return 7;
    default: return 0;
  }
}

// The screen's own, unless what it moves isn't here: then it's the track's level, which always is.
App::FaderJob App::fader_job() const {
  if (shift()) return FaderJob::Modulator;
  const auto job = fader_jobs_[static_cast<size_t>(fader_place())];
  const auto& tr = e_.track(t_);
  if (job == FaderJob::Velocity && (view_ != View::Step || !engine::Engine::sequenced(tr.source()))) return FaderJob::Level;
  if (job == FaderJob::Effect) {
    if (view_ != View::Effects || fx_add_ || pos_ < (tr.second() ? 2 : 1) || pos_ >= static_cast<int>(tr.lane.size()) || params::param_index(tr.lane[static_cast<size_t>(pos_)]->spec(), "WET") < 0) return FaderJob::Level;
  }
  return job;
}

std::optional<App::KnobTarget> App::fader_target() {
  auto& tr = e_.track(t_);
  auto& md = tr.mods[static_cast<size_t>(mod_sel_)];
  switch (fader_job()) {
    case FaderJob::Level: return KnobTarget{&tr.mix.level_db, 0, (tr.mix.level_db + 60.0f) / 66.0f};
    case FaderJob::Macro: { auto& m = e_.macros()[static_cast<size_t>(macro_sel_)]; return KnobTarget{&m.value, 0, m.value}; }
    case FaderJob::Main: return KnobTarget{&e_.main_db, 0, (e_.main_db + 24.0f) / 30.0f};
    case FaderJob::Apx: {
      auto* s = tr.source();
      const int ai = s ? params::param_index(s->spec(), "APX") : -1;
      if (ai >= 0) return KnobTarget{s, ai, s->get(ai)};
      return std::nullopt;
    }
    case FaderJob::Morph: return KnobTarget{&morph_at_, 0, morph_at_};  // from the bottom, or brushing it would start one
    case FaderJob::Velocity: {
      if (held_step_ >= 0 || step_edit_ || (writing() && !e_.playing())) { auto& st = sel_step(); return KnobTarget{&st.vel, 7, st.vel}; }
      return KnobTarget{&gang_, 7, all_as_one().vel};
    }
    case FaderJob::Effect: { auto* d = dev(); const int w = params::param_index(d->spec(), "WET"); return KnobTarget{d, w, d->get(w)}; }
    case FaderJob::ModAmount: return KnobTarget{&md.depth, 0, md.depth};
    case FaderJob::ModRate: return KnobTarget{&md.rate, 0, (static_cast<float>(md.rate) + 0.5f) / 13};
    case FaderJob::Modulator: return KnobTarget{&tr.fader, 0, tr.fader};
    case FaderJob::Tape: return KnobTarget{&tr.tape.level, 0, tr.tape.level};
  }
  return std::nullopt;
}

void App::fader(int value) {
  float pos01 = static_cast<float>(value) / 127.0f;
  if (help_) { explain("FADER", "FADER"); return; }
  auto g = e_.lock();
  if (list_.mode != ListState::Mode::None && (view_ == View::Project || view_ == View::Browser) && !list_.items.empty()) {  // lists scroll
    const int was = list_.index;
    list_.index = std::clamp(static_cast<int>(std::lround(pos01 * static_cast<float>(list_.items.size() - 1))), 0, static_cast<int>(list_.items.size()) - 1);
    if (list_.index != was) hear_list();
    return;
  }
  if (auto k = fader_target(); k && k->key && !catches(fader_pick_, *k, pos01, take_fader_)) {
    say(k->cur > pos01 ? "FADER · PUSH UP TO CATCH" : "FADER · PULL DOWN TO CATCH", 700);
    return;
  }
  const auto percent = std::to_string(static_cast<int>(pos01 * 100 + 0.5f)) + "%";
  auto& md = e_.track(t_).mods[static_cast<size_t>(mod_sel_)];
  switch (fader_job()) {
    case FaderJob::Level: { auto& tr = e_.track(t_); tr.mix.level_db = dsp::lerp(-60.0f, 6.0f, pos01); say("FADER · LEVEL " + std::to_string(t_ + 1), 600); break; }
    case FaderJob::Morph: e_.morph(pos01); morph_at_ = pos01 >= 0.999f ? 0 : pos01; say("MORPH " + percent, 600); break;
    case FaderJob::Macro: e_.macros()[static_cast<size_t>(macro_sel_)].value = pos01; say("FADER · MACRO " + std::to_string(macro_sel_ + 1), 600); break;
    case FaderJob::Main: e_.main_db = dsp::lerp(-24.0f, 6.0f, pos01); say("FADER · MAIN", 600); break;
    case FaderJob::Velocity: {
      if (held_step_ >= 0 || step_edit_ || (writing() && !e_.playing())) {
        auto& st = sel_step();
        if (!st.on) { say("NOTHING PLAYS ON THIS STEP", 700); break; }
        if (held_step_ >= 0) held_edited_ = true;
        st.vel = pos01;
        say("FADER · VELOCITY " + percent, 600);
      } else say(set_all(0, pos01) ? "FADER · VELOCITY, EVERY STEP" : "NO STEPS TO CHANGE YET", 600);
      break;
    }
    case FaderJob::Effect: { auto* d = dev(); turn_param(d, params::param_index(d->spec(), "WET"), pos01); say("FADER · " + std::string(d->spec().name) + " " + percent, 600); break; }
    case FaderJob::ModAmount: md.depth = pos01; say("FADER · MOD AMOUNT " + percent, 600); break;
    case FaderJob::ModRate: md.rate = std::clamp(static_cast<int>(pos01 * 12.99f), 0, 12); say("FADER · MOD RATE", 600); break;
    case FaderJob::Modulator: {
      auto& tr = e_.track(t_);
      tr.fader = pos01;
      bool any = false;
      for (const auto& m : tr.mods) any |= m.type == engine::Modulator::Fader;
      say(any ? "FADER MODULATOR " + percent : "NO FADER MODULATOR ON THIS TRACK · KNOB FX, MODS, TYPE: FADER", any ? 600 : 1500);
      break;
    }
    case FaderJob::Tape: e_.track(t_).tape.level = pos01; say("FADER · TAPE " + percent, 600); break;
    case FaderJob::Apx: {
      auto* s = e_.track(t_).source();
      int ai = s ? params::param_index(s->spec(), "APX") : -1;
      if (ai >= 0) { s->set(ai, pos01); say("FADER · APX " + std::to_string(static_cast<int>(pos01 * 100)), 600); }
      break;
    }
  }
}

/* ---------------------------------------------------------------- the focused device */

dsp::Device* App::dev() {
  auto& tr = e_.track(t_);
  if (view_ == View::Sound) pos_ = 0;
  pos_ = std::clamp(pos_, 0, static_cast<int>(tr.lane.size()) - 1);
  return tr.lane[static_cast<size_t>(pos_)].get();
}
int App::page(const dsp::Device* d) const { auto it = page_.find(page_key(d)); return it == page_.end() ? 0 : it->second; }

// By track and name, never by address: a scene brings another copy of the same engine, and I'm still on the same page of it.
std::string App::page_key(const dsp::Device* d) const { return std::to_string(t_) + " " + std::string(d->id()); }

}  // namespace magpie
