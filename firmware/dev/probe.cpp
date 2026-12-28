// What the harness's page asks of the WebAssembly build: compile this file, tell me its knobs, and play one note of it.
// It goes with the browser version's own code (web/web_main.cpp), in a build of its own: build/dev/web.
//
//   dev_text()                             where to write the file, as in asked.hpp
//   dev_load(length)                       JSON: what's wrong, or its kind, knobs and DSP
//   dev_play(note, hit, held, seconds)     how many samples it made. note is from middle C's octave below: 0 is C3
//   dev_sound()                            those samples, the two sides mixed
#include <array>
#include <cmath>
#include <memory>

#include "asked.hpp"
#include "dsp/sources.hpp"
#include "engine/engine.hpp"
#include "modules/module.hpp"

namespace {
using namespace magpie;
constexpr size_t kMost = 80000;
std::array<char, kMost> typed{};
std::unique_ptr<dev::Asked> asked;
std::shared_ptr<modules::Module> made;
std::string answer;
std::vector<float> sound;

std::unique_ptr<dsp::Device> fresh() {
  auto& lib = modules::Library::get();
  if (!made->drum) { auto d = lib.make(made->spec.id); if (d) asked->turn(*d); return d; }
  auto d = dsp::make_device("strike");
  auto* st = dynamic_cast<dsp::Strike*>(d.get());
  st->put_slot(0, lib.drum(asked->file));
  st->fit(0);
  asked->turn(*d);
  return d;
}
std::string num(float v) { char b[32]; std::snprintf(b, sizeof b, "%.6g", static_cast<double>(std::isfinite(v) ? v : 0)); return b; }
}  // namespace

#define EXPORT(name) extern "C" __attribute__((export_name(#name)))

EXPORT(dev_text) char* dev_text() { return typed.data(); }

EXPORT(dev_load) const char* dev_load(int length) {
  asked = std::make_unique<dev::Asked>(std::string(typed.data(), static_cast<size_t>(std::clamp(length, 0, static_cast<int>(kMost)))));
  const auto en = modules::Library::get().add(asked->file, asked->text);
  made = en.module;
  if (!made) return (answer = "{\"line\":" + std::to_string(en.problem.line) + ",\"wrong\":" + dev::quoted(en.preset ? "THIS ONE ONLY SETS UP ANOTHER ENGINE" : en.problem.text) + "}").c_str();
  const auto d = fresh();
  const auto& sp = d->spec();
  answer = "{\"kind\":\"" + std::string(made->drum ? "drum" : made->synth ? "synth" : "effect") + "\",\"cost\":" + std::to_string(sp.cost) + ",\"knobs\":[";
  bool first = true;
  for (int i = 0; i < d->count(); ++i) {
    const auto& p = sp.params[i];
    const std::string label = d->label(i);
    if (made->drum && label != "TUNE" && label != "DECAY" && label != "TONE" && label != "SNAP") continue;
    const bool list = p.unit == params::Unit::Enum || p.unit == params::Unit::Div;
    answer += std::string(first ? "" : ",") + "{\"name\":" + dev::quoted(label) + ",\"lo\":" + num(list ? 0 : p.lo) + ",\"hi\":" + num(list ? static_cast<float>(p.count - 1) : p.hi) +
              ",\"value\":" + num(list ? static_cast<float>(params::to_index(p, d->get(i))) : params::to_real(p, d->get(i))) + ",\"text\":" + dev::quoted(d->text(i)) + ",\"steps\":" + std::to_string(params::steps(p));
    if (list) { answer += ",\"names\":["; for (int k = 0; k < p.count; ++k) answer += (k ? "," : "") + dev::quoted(p.names[k]); answer += "]"; }
    answer += "}";
    first = false;
  }
  return (answer += "]}").c_str();
}

EXPORT(dev_play) int dev_play(int note, float hit, float held, float seconds) {
  sound.clear();
  if (!made) return 0;
  const auto d = fresh();
  const int blocks = static_cast<int>(std::clamp(seconds, 0.05f, 12.0f) * dsp::kSr / dsp::kBlock), off = static_cast<int>(held * dsp::kSr / dsp::kBlock);
  dsp::Ctx c;
  c.frames = dsp::kBlock; c.bpm = 120; c.playing = true;
  std::array<float, dsp::kBlock> quiet{};
  c.in_l = c.in_r = quiet.data();
  const int key = made->drum ? 0 : note;
  const bool effect = !made->drum && !made->synth;
  if (!effect) d->note_on(key, hit);
  double turn = 0;
  sound.reserve(static_cast<size_t>(blocks) * dsp::kBlock);
  for (int k = 0; k < blocks; ++k) {
    std::array<float, dsp::kBlock> l{}, r{};
    if (effect && k < off)  // something to work on: a saw that fades
      for (auto& v : l) { v = static_cast<float>(1 - 2 * turn) * 0.5f * hit * std::exp(-static_cast<float>(k) * 0.01f); turn += 130.8128 * std::exp2(note / 12.0) / static_cast<double>(dsp::kSr); turn -= std::floor(turn); }
    if (effect) r = l;
    if (!effect && k == off) d->note_off(key);
    c.beat = static_cast<double>(k) * dsp::kBlock / static_cast<double>(dsp::kSr) * 2;
    d->process(l.data(), r.data(), dsp::kBlock, c);
    d->tone(l.data(), r.data(), dsp::kBlock);
    for (size_t s = 0; s < l.size(); ++s) sound.push_back((l[s] + r[s]) * 0.5f);
  }
  return static_cast<int>(sound.size());
}

EXPORT(dev_sound) const float* dev_sound() { return sound.data(); }
