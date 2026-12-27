// Modulators, macros, and the effects a PAD FX pad borrows while it's held.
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

/* ---------------------------------------------------------------- modulation */

void Engine::apply_modulation(int n) {
  const double spb = 60.0 / static_cast<double>(bpm_) * static_cast<double>(kSr);
  for (auto& tr : tracks_) {
    for (auto& d : tr.lane) { d->mod.fill(0.0f); d->feed = {1, 1}; }
    for (auto& d : tr.pad_fx) d->mod.fill(0.0f);
  }
  for (auto& tr : tracks_) {
    run_lean(tr, n);
    tr.mix_mod.fill(0);
    {  // LEAN's own six
      const float by = tr.lean_now * tr.mods[kLeanMod].depth;
      auto in = [&](int to) { return let_in(tr.lean[static_cast<size_t>(to)], by); };
      tr.lean_filter = held_back(tr.lean[kLeanFilter], by);
      for (auto& d : tr.lane) {
        if (d->id() == "echo") d->feed = {in(kLeanEcho), in(kLeanReverb)};
        const int wet = d->id() == "drive" || d->id() == "grains" ? params::param_index(d->spec(), "WET") : -1;
        if (wet >= 0) d->mod[static_cast<size_t>(wet)] -= d->get(wet) * (1 - in(d->id() == "drive" ? kLeanDrive : kLeanGrains));
      }
    }
    float follow = 0;
    for (int s = 0; s < n; ++s) follow = std::max(follow, std::fabs(tr.mono[static_cast<size_t>(s)]));
    for (auto& m : tr.mods) {
      static constexpr const char* divs[] = {"1/64", "1/32", "1/16T", "1/16", "1/8T", "1/8", "3/16", "1/4", "3/8", "1/2", "1/1", "2/1", "4/1"};
      float period = params::div_beats(divs[std::clamp(m.rate, 0, 12)]) * static_cast<float>(spb);
      m.phase += static_cast<float>(n) / std::max(1.0f, period);
      bool wrapped = m.phase >= 1.0f;
      m.phase -= std::floor(m.phase);
      float v = 0;
      switch (m.type) {
        case Modulator::Wave: {
          float p = m.phase;
          v = m.shape == 0 ? std::sin(dsp::kTwoPi * p) : m.shape == 1 ? 1 - 4 * std::fabs(p - 0.5f) : m.shape == 2 ? 2 * p - 1 : (p < 0.5f ? 1.0f : -1.0f);
          break;
        }
        case Modulator::Lean: v = tr.lean_now * 2 - 1; break;
        case Modulator::Fader: m.env += (tr.fader - m.env) * 0.25f; v = m.env * 2 - 1; break;  // 128 places on the fader: eased, or it would step
        case Modulator::Random:
          if (wrapped) m.held = rng_.bi();
          m.slew += (m.held - m.slew) * 0.2f;  // not m.out: that's after UNIPOLAR, and feeding it back stuck it at the top
          v = m.slew;
          break;
        case Modulator::Follow:
          m.env = std::max(follow, m.env * 0.9f);
          v = std::min(1.0f, m.env * 2.0f) * 2 - 1;
          break;
        case Modulator::Adsr:
          m.env = m.gate ? std::min(1.0f, m.env + 0.2f) : m.env * 0.9f;
          v = m.env * 2 - 1;
          break;
        case Modulator::Seq: {  // one value per step; synced to the bar while playing, free-running when stopped
          const int len = std::clamp(m.seq_len, 1, kSeqSteps);
          float frac;
          if (playing_) {
            const double div = static_cast<double>(std::max(1e-3f, params::div_beats(divs[std::clamp(m.rate, 0, 12)])));
            const double pos = std::max(0.0, beat_ - top_) / div;
            m.seq_pos = static_cast<int>(static_cast<int64_t>(std::floor(pos)) % len);
            frac = static_cast<float>(pos - std::floor(pos));
          } else {
            if (wrapped) m.seq_pos = (m.seq_pos + 1) % len;
            m.seq_pos %= len;
            frac = m.phase;
          }
          const float a = m.steps[static_cast<size_t>(m.seq_pos)], b = m.steps[static_cast<size_t>((m.seq_pos + 1) % len)];
          const float g = std::clamp(m.glide, 0.0f, 1.0f);
          const float t = g > 0 && frac > 1 - g ? (frac - (1 - g)) / g : 0.0f;  // glide over the last part of the step
          v = dsp::lerp(a, b, t * t * (3 - 2 * t)) * 2 - 1;
          break;
        }
      }
      if (!m.bipolar) v = v * 0.5f + 0.5f;
      m.out = v;
      for (const auto& tg : m.targets) {
        if (tg.pos == kMixPos && tg.param >= 0 && tg.param < static_cast<int>(tr.mix_mod.size())) tr.mix_mod[static_cast<size_t>(tg.param)] += v * tg.amount * m.depth;
        if (tg.pos < 0 || tg.pos >= static_cast<int>(tr.lane.size()) || tg.param < 0) continue;
        tr.lane[static_cast<size_t>(tg.pos)]->mod[static_cast<size_t>(tg.param)] += v * tg.amount * m.depth;
      }
    }
  }
  for (auto& tr : tracks_) for (auto& ln : tr.lent) ln.want = 0;
  for (auto& mc : macros_) {
    if (mc.value <= 0.0001f) { mc.on_track = -1; continue; }
    if (mc.on_track < 0) mc.on_track = std::clamp(focus, 0, kTracks - 1);  // where I was when it was pressed: a latched one stays there
    for (const auto& tg : mc.targets) {
      if (tg.param >= 0 && !tg.device.empty() && (tg.track < 0 || tg.track == mc.on_track)) lend(tracks_[static_cast<size_t>(mc.on_track)], tg.device, std::min(1.0f, mc.value * 2));
      if (tg.param < 0 || tg.device.empty()) continue;
      for (int t = 0; t < kTracks; ++t) {
        if (tg.track >= 0 && tg.track != t) continue;
        for (auto& d : tracks_[static_cast<size_t>(t)].lane)
          if (d->id() == tg.device) d->mod[static_cast<size_t>(tg.param)] += mc.value * tg.amount;
      }
      for (auto& d : tracks_[static_cast<size_t>(mc.on_track)].pad_fx)
        if (d->id() == tg.device) d->mod[static_cast<size_t>(tg.param)] += mc.value * tg.amount;
    }
  }
}

// PERFORM on an effect that's switched off, or not in the chain at all: it's there for as long as the pad is held. What
// goes in follows the pressure, and what's inside it (an echo) finishes by itself after I let go.
void Engine::lend(Track& tr, std::string_view id, float want) {
  for (size_t i = 1; i < tr.lane.size(); ++i) {
    if (tr.lane[i]->id() != id) continue;
    if (tr.bypass[i]) lend_this(tr, *tr.lane[i], want);
    return;
  }
  for (auto& d : tr.pad_fx) if (d->id() == id) { lend_this(tr, *d, want); return; }
}

bool Engine::lend_this(Track& tr, dsp::Device& d, float want) {
  Lent* at = nullptr;
  for (auto& ln : tr.lent) if (ln.d == &d) at = &ln;
  if (!at) {
    int cost = project_cost() + d.spec().cost;
    for (const auto& tk : tracks_) for (const auto& ln : tk.lent) if (ln.d) cost += ln.cost;
    if (cost > params::kBudget) return false;
    for (auto& ln : tr.lent) if (!ln.d) { at = &ln; break; }
    if (!at) return false;
    *at = Lent{&d, d.spec().cost, 0, 0, 0};
  }
  at->want = std::max(at->want, want);
  return true;
}

void Engine::run_lent(Track& tr, dsp::Device& d, float* l, float* r, int n, const dsp::Ctx& c) {
  Lent* at = nullptr;
  for (auto& ln : tr.lent) if (ln.d == &d) at = &ln;
  if (!at) return;
  std::array<float, kBlock> wl{}, wr{};
  const float from = at->send, to = from + std::clamp(at->want - from, -0.2f, 0.2f);  // 15 ms from nothing to all of it
  at->send = to;
  for (int s = 0; s < n; ++s) {
    const float x = dsp::lerp(from, to, static_cast<float>(s + 1) / static_cast<float>(n));
    wl[static_cast<size_t>(s)] = l[s] * x; wr[static_cast<size_t>(s)] = r[s] * x;
    l[s] *= 1 - x; r[s] *= 1 - x;
  }
  d.process(wl.data(), wr.data(), n, c);
  at->rung = to > 0 ? 0 : at->rung + n;
  constexpr int kLongest = 8 * kSr, kFade = kSr / 2;
  float peak = 0;
  for (int s = 0; s < n; ++s) {
    const float out = std::clamp(static_cast<float>(kLongest - at->rung) / static_cast<float>(kFade), 0.0f, 1.0f);
    const float a = wl[static_cast<size_t>(s)] * out, b = wr[static_cast<size_t>(s)] * out;
    l[s] += a; r[s] += b;
    peak = std::max(peak, std::max(std::fabs(a), std::fabs(b)));
  }
  at->quiet = to <= 0 && peak < 1e-4f ? at->quiet + n : 0;
  if (at->quiet > kSr / 2 || at->rung >= kLongest) { d.kill(); *at = Lent{}; }
}

int Engine::macro_works(int m) const {
  const auto& tg = macros_[static_cast<size_t>(m)].targets[0];
  const auto& tr = track(std::clamp(focus, 0, kTracks - 1));
  for (size_t i = 1; i < tr.lane.size(); ++i) if (tr.lane[i]->id() == tg.device && !tr.bypass[i]) return 2;
  const auto* spec = params::find(tg.device);
  if (!spec) return 0;
  for (const auto& ln : tr.lent) if (ln.d && ln.d->id() == tg.device) return 1;
  int cost = project_cost() + spec->cost;
  for (const auto& tk : tracks_) for (const auto& ln : tk.lent) if (ln.d) cost += ln.cost;
  return cost <= params::kBudget ? 1 : 0;
}

}  // namespace magpie::engine
