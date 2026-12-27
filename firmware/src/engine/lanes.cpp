// A track's chain: adding, swapping, moving and removing, what it costs, and the second sound.
#include <chrono>
#include <cmath>
#include <cstring>

#include "dsp/scales.hpp"
#include "dsp/slicers.hpp"
#include "dsp/sources.hpp"
#include "engine/engine.hpp"
#include "engine/inside.hpp"
#include "modules/module.hpp"

namespace magpie::engine {
using dsp::kBlock;
using dsp::kSr;

std::string rec_from_name(int from) {
  if (from == kFromMain) return "MAIN";
  if (from >= 1 && from <= kTracks) return "TRACK " + std::to_string(from);
  return "INPUT";
}

void Engine::cycle_rec_from(int t) {
  auto& tr = track(t);
  do tr.rec_from = (tr.rec_from + 1) % (kFromMain + 1);
  while (tr.rec_from == t + 1);  // never itself
}
bool Engine::takes_second(const dsp::Device* src) { return sequenced(src) && src->id() != "strike"; }
bool Engine::sequenced(const dsp::Device* src) { return src && src->id() != "stream" && src->id() != "looper" && src->id() != "empty"; }

/* ---------------------------------------------------------------- lanes and budget */

int Engine::lane_cost(int t) const {
  const auto& tr = track(t);
  int c = 0;
  for (size_t i = 0; i < tr.lane.size(); ++i)
    if (!tr.bypass[i]) c += tr.lane[i]->spec().cost;
  return c;
}

int Engine::project_cost() const {
  int c = 0;
  for (int t = 0; t < kTracks; ++t) c += lane_cost(t);
  return c;
}
int Engine::fx_count(int t) const { return static_cast<int>(track(t).lane.size()) - (track(t).second() ? 2 : 1); }

// Three is the most for adding one. A project from before that keeps all it had.
bool Engine::has_room(int t) const { return fx_count(t) < params::kFxMax; }

bool Engine::add(int t, std::string_view id, int at) {
  const auto* spec = params::find(id);
  if (!spec || !is_effect(*spec) || !has_room(t) || !can_afford(spec->cost)) return false;
  for (const auto& d : track(t).lane) if (d->id() == id) return false;  // one of each per lane
  auto& tr = track(t);
  const int n = static_cast<int>(tr.lane.size());
  if (at < 1 || at > n) at = n;
  if (tr.second()) at = std::max(at, 2);  // the second sound stays beside the first
  tr.lane.insert(tr.lane.begin() + at, dsp::make_device(id));
  fill_slots(*tr.lane[static_cast<size_t>(at)]);
  tr.bypass.insert(tr.bypass.begin() + at, false);
  if (at < n) {  // devices after it moved up one: their mappings and locks go with them
    for (auto& m : tr.mods) for (auto& tg : m.targets) if (tg.pos >= at && tg.pos != kMixPos) ++tg.pos;
    tr.pattern.inserted_pos(at);
  }
  stock();
  return true;
}

bool Engine::replace(int t, int pos, std::string_view id) {
  auto& tr = track(t);
  if (pos < 0 || pos >= static_cast<int>(tr.lane.size())) return false;
  const auto* spec = params::find(id);
  if (!spec) return false;
  auto& cur = tr.lane[static_cast<size_t>(pos)];
  const bool source_slot = pos == 0 || cur->spec().kind == params::DeviceKind::Source;
  if (pos > 0 && source_slot && !can_join(id)) return false;
  if (source_slot != (spec->kind == params::DeviceKind::Source)) return false;
  if (!source_slot) for (size_t i = 1; i < tr.lane.size(); ++i) if (static_cast<int>(i) != pos && tr.lane[i]->id() == id) return false;  // one of each per lane
  int freed = tr.bypass[static_cast<size_t>(pos)] ? 0 : cur->spec().cost;
  if (project_cost() - freed + spec->cost > params::kBudget) return false;
  auto old_sample = cur->sample();
  cur->all_off();
  const auto join = cur->join;
  if (pos == 0 && cap_.t == t) capture_forget();
  if (pos == 0) out_off(t);  // the new engine maps notes its own way: let go under the old one
  tr.spare.push_back({std::move(cur), true});  // another scene may use it; stock() decides
  cur = dsp::make_device(id);
  fill_slots(*cur, tr.spare.back().d.get());
  if (pos > 0) cur->join = join;
  for (auto& j : tr.joining) j.on = false;
  if (cur->uses_sample()) cur->set_sample(old_sample && !(dsp::cuts_samples(cur->id()) && old_sample->path == "(init)") ? old_sample : start_sample(cur->id()));
  tr.bypass[static_cast<size_t>(pos)] = false;
  for (auto& m : tr.mods) for (auto& tg : m.targets) if (tg.pos == pos) tg = ModTarget{};
  tr.pattern.replaced_pos(pos);
  if (pos == 0 && tr.second() && !takes_second(tr.source())) remove(t, 1);  // no notes, or drums: nothing to join
  stock();
  return true;
}

bool Engine::remove(int t, int pos) {
  auto& tr = track(t);
  if (pos <= 0 || pos >= static_cast<int>(tr.lane.size())) return false;
  tr.lane[static_cast<size_t>(pos)]->all_off();
  tr.spare.push_back({std::move(tr.lane[static_cast<size_t>(pos)]), true});
  tr.lane.erase(tr.lane.begin() + pos);
  tr.bypass.erase(tr.bypass.begin() + pos);
  for (auto& m : tr.mods)
    for (auto& tg : m.targets) {
      if (tg.pos == pos) tg = ModTarget{};
      else if (tg.pos > pos && tg.pos != kMixPos) --tg.pos;
    }
  tr.pattern.removed_pos(pos);
  stock();
  return true;
}

bool Engine::move(int t, int pos, int dir) {
  auto& tr = track(t);
  int to = pos + dir;
  if (pos <= 0 || to <= 0 || to >= static_cast<int>(tr.lane.size())) return false;
  if (tr.second() && (pos == 1 || to == 1)) return false;
  std::swap(tr.lane[static_cast<size_t>(pos)], tr.lane[static_cast<size_t>(to)]);
  bool b = tr.bypass[static_cast<size_t>(pos)];
  tr.bypass[static_cast<size_t>(pos)] = tr.bypass[static_cast<size_t>(to)];
  tr.bypass[static_cast<size_t>(to)] = b;
  for (auto& m : tr.mods)  // a device keeps its modulation when it moves
    for (auto& tg : m.targets) {
      if (tg.pos == pos) tg.pos = to;
      else if (tg.pos == to) tg.pos = pos;
    }
  tr.pattern.swapped_pos(pos, to);
  return true;
}

void Engine::toggle_bypass(int t, int pos) {
  auto& tr = track(t);
  if (pos <= 0 || pos >= static_cast<int>(tr.lane.size())) return;
  size_t p = static_cast<size_t>(pos);
  if (tr.bypass[p] && !can_afford(tr.lane[p]->spec().cost)) return;
  tr.bypass[p] = !tr.bypass[p];
}

/* ---------------------------------------------------------------- the second sound */

bool Engine::set_second(int t, std::string_view id) {
  auto& tr = track(t);
  if (id.empty()) return tr.second() && remove(t, 1);
  if (!can_join(id) || !takes_second(tr.source())) return false;
  if (tr.second()) return replace(t, 1, id);
  const auto* spec = params::find(id);
  if (!spec || !can_afford(spec->cost)) return false;
  tr.lane.insert(tr.lane.begin() + 1, dsp::make_device(id));
  fill_slots(*tr.lane[1]);
  tr.bypass.insert(tr.bypass.begin() + 1, false);
  if (tr.lane[1]->uses_sample()) tr.lane[1]->set_sample(make_init_sample());
  for (auto& m : tr.mods) for (auto& tg : m.targets) if (tg.pos >= 1 && tg.pos != kMixPos) ++tg.pos;
  tr.pattern.inserted_pos(1);
  tr.join_gain = 0; tr.first_gain = 1;
  for (auto& j : tr.joining) j.on = false;
  stock();
  return true;
}

namespace {
// The same key on the second engine. Between tuned engines the tuning is shared, so a degree is
// a degree; a drum holds the root; SAMPLER counts semitones from middle C.
int joined_note(const dsp::Device& a, const dsp::Device& b, int note) {
  const double octaves = a.id() == "strike" || a.counts_pieces() ? 0.0 : a.tuning() >= 0 ? static_cast<double>(note) / dsp::degrees_per_period(a.tuning()) : (note - 60) / 12.0;
  return b.tuning() >= 0 ? static_cast<int>(std::lround(octaves * dsp::degrees_per_period(b.tuning()))) : 60 + static_cast<int>(std::lround(octaves * 12));
}

}  // namespace

// The pitch of a track's note as a MIDI note, whatever its engine counts in.
static float key_of(const dsp::Device& s, int note) {
  auto real = [&](const char* label) { const int i = params::param_index(s.spec(), label); return i < 0 ? 0.0f : params::to_real(s.spec().params[i], s.get(i)); };
  if (s.counts_pieces()) return 60.0f;
  if (s.tuning() >= 0) return 69.0f + 12.0f * std::log2(dsp::tuning(s.tuning()).hz(note, 48.0f + std::round(real("ROOT"))) / 440.0f) + 12.0f * std::round(real("OCTAVE"));
  return s.id() == "sampler" ? static_cast<float>(note) : 60.0f;
}

void Engine::src_on(Track& tr, int note, float vel) {
  if (const auto* s = tr.source()) tr.key = key_of(*s, note);
  auto* s = tr.source();
  if (!s) return;
  s->note_on(note, vel);
  if (s->id() == "strike") {
    const size_t d = drum_of(note);
    if (by_hand_) { tr.finger[d] = true; tr.finger_press[d] = 0; }
    else if (tr.finger[d]) s->pressure(note, tr.finger_press[d]);  // struck again under my finger: it goes on being held
  }
  Track::Joining* to = &tr.joining[0];
  for (auto& j : tr.joining) { if (j.on && !j.loose && j.note == note) { to = &j; break; } if (!j.on) to = &j; }
  if (to->on && to->in && tr.second()) tr.second()->note_off(to->as);
  *to = Track::Joining{true, false, false, note, 0, vel, 0, 0};
}

void Engine::src_off(Track& tr, int note) {
  if (auto* s = tr.source(); s && s->id() == "strike") {
    if (by_hand_) tr.finger[drum_of(note)] = false;
    else if (tr.finger[drum_of(note)]) return;
  }
  if (auto* s = tr.source()) s->note_off(note);
  for (auto& j : tr.joining) {
    if (!j.on || j.loose || j.note != note) continue;
    if (j.in && tr.second()) tr.second()->note_off(j.as);
    j.on = false;
  }
}

void Engine::src_all_off(Track& tr) {
  tr.direct.fill(kNoNote);
  tr.finger.fill(false);
  if (auto* s = tr.source()) s->all_off();
  if (auto* s = tr.second()) s->all_off();
  for (auto& j : tr.joining) j.on = false;
}

float Engine::join_age(int t, float* press) const {
  float best = -1;
  for (const auto& j : track(t).joining) if (j.on && (best < 0 || j.age < best)) { best = j.age; if (press) *press = j.press; }
  return best;
}

// Bring the second sound in under the notes that have earned it, once a period.
void Engine::run_second(Track& tr, int n) {
  auto& s = *tr.second();
  const auto& a = *tr.source();
  const float dt = static_cast<float>(n) / kSr, after = dsp::join_seconds(s.join[dsp::kJoinAfter]);
  const int by = dsp::pick(s.join[dsp::kJoinBy], dsp::kByCount);
  float want = -1;
  for (auto& j : tr.joining) {
    if (!j.on || j.loose) continue;
    const bool held = by != dsp::kByLean && j.age >= after, leaned = by != dsp::kByHold && j.press > 0.12f;
    if (!j.in && (held || leaned)) {
      if (a.tuning() >= 0 && s.tuning() >= 0)  // one tuning and root for both
        for (const char* p : {"TUNING", "ROOT"}) s.set(params::param_index(s.spec(), p), a.get(params::param_index(a.spec(), p)));
      j.as = joined_note(a, s, j.note);
      s.note_on(j.as, std::max(j.vel, j.press));
      j.in = true;
    }
    if (!j.in) continue;
    s.pressure(j.as, j.press);
    want = std::max(want, held ? 1.0f : std::min(1.0f, j.press * 1.25f));
  }
  // let go: it stays as loud as it was while it dies away, and the first comes back up
  if (want >= 0) tr.join_gain += (want - tr.join_gain) * std::min(1.0f, dt * 12.0f);
  const float first = want >= 0 ? 1.0f - (1.0f - s.join[dsp::kJoinFirst]) * tr.join_gain : 1.0f;
  tr.first_gain += (first - tr.first_gain) * std::min(1.0f, dt * 12.0f);
}

}  // namespace magpie::engine
