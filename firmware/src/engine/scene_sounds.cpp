// What a scene keeps of a track's sound, and bringing it back without a gap: spare devices, and tails that ring on.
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

/* ---------------------------------------------------------------- a scene's sounds */

// The engine and effects a scene wants on a track. Everything it needs is already made (stock),
// so on the audio thread this moves pointers and copies settings. A device both scenes use stays
// where it is and keeps sounding: only its settings change.
void Engine::set_lane(Track& tr, const std::vector<SceneDevice>& want) {
  if (want.empty()) return;
  bool same = want.size() == tr.lane.size();
  for (size_t i = 0; same && i < want.size(); ++i) same = want[i].id == tr.lane[i]->id();
  if (!same) {
    const size_t before = tr.spare.size();
    std::array<dsp::Device*, 16> leaving{};  // in chain order, the ones that were switched on
    size_t n_leaving = 0;
    for (size_t i = tr.second() ? 2 : 1; i < tr.lane.size(); ++i) if (!tr.bypass[i] && n_leaving < leaving.size()) leaving[n_leaving++] = tr.lane[i].get();
    for (auto& d : tr.lane) tr.spare.push_back({std::move(d), true});
    tr.lane.clear(); tr.bypass.clear();
    for (const auto& w : want) {
      std::unique_ptr<dsp::Device> d;
      for (size_t i = tr.spare.size(); i-- > 0 && !d;)
        if (tr.spare[i].d && tr.spare[i].d->id() == w.id) d = std::move(tr.spare[i].d);
      if (d) end_tail(tr, d.get());
      if (!d) { d = dsp::make_device(w.id); ++made_late; }
      tr.lane.push_back(std::move(d));
      tr.bypass.push_back(w.bypass);
    }
    for (size_t i = before; i < tr.spare.size(); ++i) if (tr.spare[i].d) tr.spare[i].d->kill();
    for (size_t k = 0; k < n_leaving; ++k)
      for (const auto& s : tr.spare) if (s.d.get() == leaving[k]) ring_out(tr, leaving[k]);
    for (size_t i = 0; i < tr.spare.size();) { if (tr.spare[i].d) { ++i; continue; } if (i + 1 < tr.spare.size()) tr.spare[i] = std::move(tr.spare.back()); tr.spare.pop_back(); }
    for (auto& j : tr.joining) j.on = false;
    tr.join_gain = 0; tr.first_gain = 1;
    tr.joined = true;
  }
  for (size_t i = 0; i < want.size(); ++i) {
    auto& d = *tr.lane[i];
    d.write(want[i].s);
    tr.bypass[i] = want[i].bypass;
    if (d.slots() && d.bundle() != want[i].bundle) { d.kill(); d.set_bundle(want[i].bundle); tr.joined = true; }
    if (!d.uses_sample() || d.unsettled()) continue;
    if (want[i].disk) { if (d.disk() != want[i].disk) { d.set_disk(want[i].disk); tr.joined = true; } }
    else if (d.disk() || d.held() != want[i].sample) { d.kill(); d.set_sample(want[i].sample); tr.joined = true; }
  }
}

// Effects that go on sounding after the music stops. The rest would only add their own noise.
static bool rings(std::string_view id) {
  for (const char* x : {"echo", "resonator", "delay", "tapedly", "analog", "spring", "room", "plate", "reverb", "ambient", "comb"}) if (id == x) return true;
  if (const auto* m = modules::Library::get().find(id)) return !m->synth && (m->delays > 0 || m->halls > 0);
  return false;
}

void Engine::ring_out(Track& tr, dsp::Device* d) {
  if (!rings(d->id())) return;
  int cost = project_cost() + d->spec().cost;
  for (const auto& t : tracks_) for (const auto& x : t.tails) if (x.d) cost += x.d->spec().cost;
  if (cost > params::kBudget + 10) return;  // no room to spare: it stops with its scene
  for (auto& x : tr.tails) if (!x.d) { x = {d, 0}; tr.tail_quiet = 0; return; }
}

void Engine::end_tail(Track& tr, const dsp::Device* d) {
  size_t k = 0;
  for (auto& x : tr.tails) if (x.d && x.d != d) { const auto keep = x; x = {}; tr.tails[k++] = keep; } else x = {};
}

// Nothing goes in; what's in there comes out, through the ones after it, until it's gone. Eight seconds at most.
void Engine::run_tails(Track& tr, float* l, float* r, int n, const dsp::Ctx& c) {
  constexpr int kMost = static_cast<int>(kSr) * 8, kFade = static_cast<int>(kSr) * 2;
  std::array<float, kBlock> a{}, b{};
  float peak = 0;
  for (auto& x : tr.tails) {
    if (!x.d) break;
    x.d->mod.fill(0);
    x.d->process(a.data(), b.data(), n, c);
    const float g = std::clamp(static_cast<float>(kMost - x.age) / static_cast<float>(kFade), 0.0f, 1.0f);
    for (int s = 0; s < n; ++s) { a[static_cast<size_t>(s)] *= g; b[static_cast<size_t>(s)] *= g; }
    x.age += n;
  }
  for (int s = 0; s < n; ++s) {
    const float x = a[static_cast<size_t>(s)], y = b[static_cast<size_t>(s)];
    if (dsp::finite(x) && dsp::finite(y)) { l[s] += x; r[s] += y; peak = std::max(peak, std::max(std::fabs(x), std::fabs(y))); }
  }
  tr.tail_quiet = peak < 1e-4f ? tr.tail_quiet + n : 0;
  bool done = tr.tail_quiet > static_cast<int>(kSr);  // a second of nothing: longer than any gap between echoes that matters
  for (const auto& x : tr.tails) if (x.d && x.age >= kMost) done = true;
  if (done) tr.tails.fill({});
}

void Engine::stock() {
  for (int t = 0; t < kTracks; ++t) {
    auto& tr = track(t);
    // counted, because a track can have the same engine twice
    auto in_lane = [&](std::string_view id) { int n = 0; for (const auto& d : tr.lane) n += d->id() == id; return n; };
    std::vector<std::string_view> need;
    for (const auto& sc : scenes_) {
      if (!sc.stored) continue;
      const auto& ds = sc.devices[static_cast<size_t>(t)];
      for (const auto& d : ds) {
        const auto wants = std::count_if(ds.begin(), ds.end(), [&](const SceneDevice& x) { return x.id == d.id; });
        while (std::count(need.begin(), need.end(), std::string_view(d.id)) + in_lane(d.id) < wants) need.push_back(d.id);
      }
    }
    std::vector<Spare> keep;
    std::vector<Spare> ringing;  // still sounding: kept until it's finished, whether or not a scene wants it
    for (auto& s : tr.spare) for (const auto& x : tr.tails) if (s.d && s.d.get() == x.d) { ringing.push_back(std::move(s)); break; }
    std::erase_if(tr.spare, [](const Spare& s) { return !s.d; });
    for (auto& s : ringing) { auto it = std::find(need.begin(), need.end(), s.d->id()); if (it != need.end()) need.erase(it); }
    for (auto& s : tr.spare) {
      auto it = std::find(need.begin(), need.end(), s.d->id());
      if (it == need.end()) continue;
      need.erase(it);
      keep.push_back(std::move(s));
    }
    for (const auto id : need) if (auto d = dsp::make_device(id)) keep.push_back({std::move(d), false});
    tr.spare.clear();
    for (auto& s : ringing) keep.push_back(std::move(s));
    for (auto& s : keep) tr.spare.push_back(std::move(s));  // into the space it has: the audio thread must never grow it
  }
}

int Engine::everywhere(int t, std::vector<SceneSound>* before, int* over) {
  auto& tr = track(t);
  const auto k = static_cast<size_t>(t);
  int n = 0;
  if (over) *over = 0;
  settle_all();
  for (int i = 0; i < kScenes; ++i) {
    auto& sc = scenes_[static_cast<size_t>(i)];
    if (!sc.stored || i == playing_scene_) continue;
    int cost = lane_cost(t);
    for (size_t o = 0; o < kTracks; ++o)
      if (o != k) for (const auto& d : sc.devices[o]) if (const auto* sp = params::find(d.id); sp && !d.bypass) cost += sp->cost;
    if (cost > params::kBudget) { if (over) ++*over; continue; }
    if (before) before->push_back({i, t, sc.devices[k], sc.mods[k], sc.lean[k], sc.arp[k], sc.steps[k] ? std::make_shared<Pattern>(*sc.steps[k]) : nullptr});
    // locks hold on to a place in the chain: follow each device to its new one
    if (sc.steps[k])
      for (auto& ls : sc.steps[k]->locks)
        for (auto& l : ls) {
          if (l.pos < 0 || l.pos == kGenPos) continue;
          int to = -1;
          if (l.pos < static_cast<int>(sc.devices[k].size()))
            for (size_t d = 0; d < tr.lane.size(); ++d) if (tr.lane[d]->id() == sc.devices[k][static_cast<size_t>(l.pos)].id && (l.pos == 0) == (d == 0)) to = static_cast<int>(d);
          if (to < 0) l = Lock{}; else l.pos = to;
        }
    sc.devices[k].clear();
    for (size_t d = 0; d < tr.lane.size(); ++d) {
      SceneDevice sd;
      sd.id = tr.lane[d]->id(); sd.bypass = tr.bypass[d];
      tr.lane[d]->read(sd.s);
      sd.sample = tr.lane[d]->held(); sd.disk = tr.lane[d]->disk(); sd.bundle = tr.lane[d]->bundle();
      sc.devices[k].push_back(std::move(sd));
    }
    sc.mods[k] = tr.mods;
    sc.lean[k] = tr.lean;
    sc.arp[k] = tr.arp;
    ++n;
  }
  stock();
  return n;
}

void Engine::put_back(const std::vector<SceneSound>& was) {
  for (const auto& w : was) {
    auto& sc = scenes_[static_cast<size_t>(w.scene)];
    const auto k = static_cast<size_t>(w.track);
    if (!sc.stored || w.scene == playing_scene_) continue;  // I'm in it now: it has moved on
    sc.devices[k].assign(w.devices.begin(), w.devices.end());
    sc.mods[k] = w.mods; sc.lean[k] = w.lean; sc.arp[k] = w.arp;
    if (w.steps && sc.steps[k]) *sc.steps[k] = *w.steps;
  }
  stock();
}

SceneSound Engine::sound_of(int t) {
  auto& tr = track(t);
  SceneSound s;
  s.scene = playing_scene_; s.track = t;
  for (size_t d = 0; d < tr.lane.size(); ++d) {
    SceneDevice sd;
    sd.id = tr.lane[d]->id(); sd.bypass = tr.bypass[d];
    tr.lane[d]->read(sd.s);
    sd.sample = tr.lane[d]->held(); sd.disk = tr.lane[d]->disk(); sd.bundle = tr.lane[d]->bundle();
    s.devices.push_back(std::move(sd));
  }
  s.mods = tr.mods; s.lean = tr.lean;
  return s;
}

void Engine::restore(const SceneSound& s) {
  auto& tr = track(s.track);
  release_locks(s.track);
  set_lane(tr, s.devices);
  tr.mods = s.mods; tr.lean = s.lean;
  tr.lean_put.fill(0); tr.lean_added.fill(false);
  stock();
}

Engine::Swap Engine::swap_sound(int t) {
  const auto k = static_cast<size_t>(t);
  auto& tr = track(t);
  SceneSound now = sound_of(t);
  const ArpSettings arp = tr.arp;
  auto put = [&](const SceneSound& s) { others_.devices[k] = s.devices; others_.mods[k] = s.mods; others_.lean[k] = s.lean; others_.arp[k] = arp; };
  if (others_.devices[k].empty()) { put(now); on_other_[k] = !on_other_[k]; return Swap::Copied; }
  SceneSound to = now;
  to.devices = others_.devices[k]; to.mods = others_.mods[k]; to.lean = others_.lean[k];
  int cost = project_cost() - lane_cost(t);
  for (const auto& d : to.devices) if (const auto* sp = params::find(d.id); sp && !d.bypass) cost += sp->cost;
  if (cost > params::kBudget) return Swap::NoRoom;
  const ArpSettings arp_to = others_.arp[k];
  // A step's own values are for the device they were made on. The ones that don't fit wait here till it's back.
  Dropped wait; wait.scene = playing_scene_;
  for (int s = 0; s < kSteps; ++s)
    for (auto& l : tr.pattern.locks[static_cast<size_t>(s)]) {
      if (l.pos < 0 || l.pos == kGenPos) continue;
      const auto at = static_cast<size_t>(l.pos);
      if (at < to.devices.size() && at < now.devices.size() && to.devices[at].id == now.devices[at].id) continue;
      wait.locks.push_back({s, l});
      l = Lock{};
    }
  put(now);
  restore(to);
  static_cast<ArpSettings&>(tr.arp) = arp_to;
  std::swap(wait, dropped_[k]);
  if (wait.scene == playing_scene_) for (const auto& [s, l] : wait.locks) if (l.pos < static_cast<int>(tr.lane.size())) tr.pattern.set_lock(s, l.pos, l.param, l.voice, l.value);
  on_other_[k] = !on_other_[k];
  return Swap::Swapped;
}

int Engine::recorded_step(int t, int note) const {
  for (const auto& r : rec_open_) if (r.t == t && r.note == note) return r.step;
  return -1;
}

bool Engine::set_lean(int t, int to, float amount) {
  auto& tr = track(t);
  if (to < 0 || to >= kLeanTargets) return false;
  amount = std::clamp(amount, -1.0f, 1.0f);
  if (std::fabs(amount) < 0.03f) amount = 0;
  auto& put = tr.lean_put[static_cast<size_t>(to)];
  if (to == kLeanSend) {
    auto& send = tr.mix.send[static_cast<size_t>((t + 1) % kTracks)];
    if (amount != 0 && send <= 0.02f) send = put = 0.7f;
    if (amount == 0 && put > 0) { if (std::fabs(send - put) < 0.01f) send = 0; put = 0; }
  }
  const char* id = to == kLeanEcho || to == kLeanReverb ? "echo" : to == kLeanDrive ? "drive" : to == kLeanGrains ? "grains" : "";
  const char* label = to == kLeanEcho ? "DELAY" : to == kLeanReverb ? "REVERB" : "WET";
  if (*id && amount != 0) {  // an effect that isn't in the chain joins the end of it, off, and is switched on below
    bool there = false;
    for (const auto& d : tr.lane) there |= d->id() == id;
    if (!there) {
      if (!add(t, id)) return false;
      tr.bypass.back() = true;
      tr.lean_added[static_cast<size_t>(to)] = true;
    }
  }
  for (size_t p = 1; p < tr.lane.size() && *id; ++p) {
    auto& d = *tr.lane[p];
    if (d.id() != id) continue;
    const bool echo = to == kLeanEcho || to == kLeanReverb;
    const int k = params::param_index(d.spec(), label), other = echo ? params::param_index(d.spec(), to == kLeanEcho ? "REVERB" : "DELAY") : -1;
    if (amount != 0) {
      if (tr.bypass[p]) {
        if (!can_afford(d.spec().cost)) return false;
        tr.bypass[p] = false;
        if (echo) { d.set(k, 0); d.set(other, 0); }  // only the one I asked for
        put = std::max(put, d.get(k));               // there already, but it was off: goes off again
      }
      if (d.get(k) < 0.05f) { put = to == kLeanDrive ? 1.0f : 0.6f; d.set(k, put); }
    } else if (put > 0) {  // it was only there for this
      if (echo && std::fabs(d.get(k) - put) < 0.01f) d.set(k, 0);
      if (!echo || (d.get(k) < 0.01f && d.get(other) < 0.01f)) tr.bypass[p] = true;
      put = 0;
      auto& added = tr.lean_added;
      const bool came = added[static_cast<size_t>(to)] || (echo && (added[kLeanEcho] || added[kLeanReverb]));
      if (tr.bypass[p] && came) { added[static_cast<size_t>(to)] = false; if (echo) added[kLeanEcho] = added[kLeanReverb] = false; remove(t, static_cast<int>(p)); break; }
    }
  }
  tr.lean[static_cast<size_t>(to)] = amount;
  return true;
}

dsp::SampleSource* Engine::to_settle() {
  for (auto& tr : tracks_) {
    for (auto& d : tr.lane) if (auto* s = dynamic_cast<dsp::SampleSource*>(d.get()); s && s->can_settle()) return s;
    for (auto& d : tr.spare) if (auto* s = dynamic_cast<dsp::SampleSource*>(d.d.get()); s && s->can_settle()) return s;
  }
  return nullptr;
}
void Engine::settle_all() { while (auto* s = to_settle()) s->settle(s->sample()); }

static bool ringing(const Track& tr, const dsp::Device* d) {
  for (const auto& x : tr.tails) if (x.d == d) return true;
  return false;
}

bool Engine::stale_spare(int* t, std::string* id) const {
  for (int k = 0; k < kTracks; ++k)
    for (const auto& s : track(k).spare) if (s.stale && !s.d->unsettled() && !ringing(track(k), s.d.get())) { *t = k; *id = s.d->id(); return true; }
  return false;
}

std::unique_ptr<dsp::Device> Engine::freshen(int t, std::unique_ptr<dsp::Device> d) {
  for (auto& s : track(t).spare) if (s.stale && s.d->id() == d->id() && !ringing(track(t), s.d.get())) { std::swap(s.d, d); s.stale = false; break; }
  return d;  // the old one, or the new one if it's been called for since: freed without the lock
}

}  // namespace magpie::engine
