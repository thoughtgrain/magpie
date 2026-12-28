// What the harness's page asks of the WebAssembly build: compile this file, tell me its knobs, and play one note of it.
// It goes with the browser version's own code (web/web_main.cpp), in a build of its own: build/dev/web.
//
//   dev_text()                             where to write the file, as in asked.hpp
//   dev_load(length)                       JSON: what's wrong, or its kind, knobs and DSP
//   dev_play(note, hit, held, seconds)     how many samples it made. note is from middle C's octave below: 0 is C3
//   dev_dry(samples)                       where to write what goes into an effect
//   dev_sound()                            those samples, the two sides mixed
//   dev_numbers(), dev_number_count()      the numbers inside the C++ engines (dev/tweak.py), to read and to change
//
// A file's name with no .syn, .efx or .drm on it is one of the C++ engines: lattice, echo and so on.
#include <array>
#include <cmath>
#include <memory>

#include "asked.hpp"
#include "dsp/slicers.hpp"
#include "dsp/sources.hpp"
#include "engine/engine.hpp"
#include "modules/module.hpp"
#include "number.hpp"

float magpie::dev::number[] = {
#include "values.inc"
};

namespace {
using namespace magpie;
constexpr size_t kMost = 80000;
std::array<char, kMost> typed{};
std::unique_ptr<dev::Asked> asked;
std::shared_ptr<modules::Module> made;
bool built_in = false;  // one of the C++ ones
std::string answer;
std::vector<float> sound, dry;
std::string trouble;

std::unique_ptr<dsp::Device> fresh() {
  auto& lib = modules::Library::get();
  if (built_in || !made->drum) {
    auto d = built_in ? dsp::make_device(asked->file) : lib.make(made->spec.id);
    if (!d) return d;
    if (d->uses_sample() && !dry.empty()) {  // the engines that play a sample: what would go into an effect is theirs to play
      static dsp::SamplePtr last;
      if (!last || last->l != dry) {
        auto smp = std::make_shared<dsp::Sample>();
        smp->l = smp->r = dry;
        smp->cuts.put(dsp::find_cuts(*smp));
        last = smp;
      }
      d->set_sample(last);
    }
    trouble = asked->turn(*d);
    return d;
  }
  auto d = dsp::make_device("strike");
  auto* st = dynamic_cast<dsp::Strike*>(d.get());
  st->put_slot(0, lib.drum(asked->file));
  st->fit(0);
  asked->turn(*d);
  return d;
}
const char* describe(const char* kind, bool one_drum);
std::string num(float v) { char b[32]; std::snprintf(b, sizeof b, "%.6g", static_cast<double>(std::isfinite(v) ? v : 0)); return b; }
}  // namespace

#define EXPORT(name) extern "C" __attribute__((export_name(#name)))

EXPORT(dev_text) char* dev_text() { return typed.data(); }

EXPORT(dev_load) const char* dev_load(int length) {
  asked = std::make_unique<dev::Asked>(std::string(typed.data(), static_cast<size_t>(std::clamp(length, 0, static_cast<int>(kMost)))));
  built_in = asked->file.find('.') == std::string::npos;
  if (built_in) {
    made = nullptr;
    const auto* s = params::find(asked->file);
    if (!s) { built_in = false; return (answer = "{\"line\":0,\"wrong\":\"THERE'S NO ENGINE CALLED THAT\"}").c_str(); }
    return describe(asked->file == "strike" ? "drums" : s->kind == params::DeviceKind::Source ? "synth" : "effect", false);
  }
  const auto en = modules::Library::get().add(asked->file, asked->text);
  made = en.module;
  if (!made) return (answer = "{\"line\":" + std::to_string(en.problem.line) + ",\"wrong\":" + dev::quoted(en.preset ? "THIS ONE ONLY SETS UP ANOTHER ENGINE" : en.problem.text) + "}").c_str();
  return describe(made->drum ? "drum" : made->synth ? "synth" : "effect", made->drum);
}

EXPORT(dev_numbers) float* dev_numbers() { return dev::number; }
EXPORT(dev_number_count) int dev_number_count() { return static_cast<int>(std::size(dev::number)); }

namespace {
const char* describe(const char* kind, bool one_drum) {
  const auto d = fresh();
  const auto& sp = d->spec();
  if (!trouble.empty()) return (answer = "{\"line\":0,\"wrong\":" + dev::quoted(trouble) + "}").c_str();
  const auto* st = dynamic_cast<const dsp::Strike*>(d.get());
  answer = "{\"kind\":\"" + std::string(kind) + "\",\"cost\":" + std::to_string(sp.cost) + ",\"knobs\":[";
  bool first = true;
  for (int i = 0; i < d->count(); ++i) {
    const auto& p = sp.params[i];
    const std::string label = d->label(i);
    if (one_drum && label != "TUNE" && label != "DECAY" && label != "TONE" && label != "SNAP") continue;
    const bool list = p.unit == params::Unit::Enum || p.unit == params::Unit::Div;
    answer += std::string(first ? "" : ",") + "{\"name\":" + dev::quoted(label) + ",\"lo\":" + num(list ? 0 : p.lo) + ",\"hi\":" + num(list ? static_cast<float>(p.count - 1) : p.hi) +
              ",\"value\":" + num(list ? static_cast<float>(params::to_index(p, d->get(i))) : params::to_real(p, d->get(i))) + ",\"text\":" + dev::quoted(d->text(i)) + ",\"steps\":" + std::to_string(params::steps(p));
    const int slot = p.slot;
    answer += ",\"page\":" + std::to_string(slot >= params::kEnvelopePage ? 100 : slot >= params::kEqPage ? 90 : slot >= params::kLaterPage ? 80 : slot / 8) + ",\"start\":" + num(list ? static_cast<float>(params::to_index(p, params::default_norm(p))) : p.def);
    if (st && !one_drum && d->per_drum(i)) answer += ",\"own\":true";
    if (st && !one_drum && label == "MODEL") {  // each drum has its own list
      const auto& vm = params::kStrikeVoices[st->selected()];
      answer += ",\"names\":["; for (int k = 0; k < vm.count; ++k) answer += (k ? "," : "") + dev::quoted(vm.models[k]); answer += "]";
    } else if (list) { answer += ",\"names\":["; for (int k = 0; k < p.count; ++k) answer += (k ? "," : "") + dev::quoted(p.names[k]); answer += "]"; }
    answer += "}";
    first = false;
  }
  answer += "],\"touch\":[";
  if (d->has_touch() && !one_drum) for (int i = 0; i < dsp::kTouchParams; ++i) answer += std::string(i ? "," : "") + "{\"value\":" + num(d->touch_get(i) * 100) + ",\"text\":" + dev::quoted(d->touch_text(i)) + "}";
  answer += "],\"into\":[";
  if (d->has_touch() && !st) for (int i = 0; i < dsp::kIntoCount; ++i) answer += (i ? "," : "") + dev::quoted(dsp::kIntoNames[i]);
  return (answer += "]}").c_str();
}
}  // namespace

EXPORT(dev_play) int dev_play(int note, float hit, float held, float seconds) {
  sound.clear();
  if (!made && !built_in) return 0;
  const auto d = fresh();
  const int blocks = static_cast<int>(std::clamp(seconds, 0.05f, 12.0f) * dsp::kSr / dsp::kBlock), off = static_cast<int>(held * dsp::kSr / dsp::kBlock);
  dsp::Ctx c;
  c.frames = dsp::kBlock; c.bpm = 120; c.playing = true;
  std::array<float, dsp::kBlock> quiet{};
  c.in_l = c.in_r = quiet.data();
  const bool kit = built_in && asked->file == "strike" && note < 0;  // all eight, one after another
  const int key = made && made->drum ? 0 : asked->file == "sampler" ? note + 60 : asked->file == "shuffle" ? dsp::Shuffle::kTheLoop : note;
  const bool effect = made ? !made->drum && !made->synth : d->spec().kind != params::DeviceKind::Source;
  if (!effect && !kit) d->note_on(key, hit);
  size_t heard = 0;
  sound.reserve(static_cast<size_t>(blocks) * dsp::kBlock);
  for (int k = 0; k < blocks; ++k) {
    std::array<float, dsp::kBlock> l{}, r{};
    if (effect) for (auto& v : l) { v = heard < dry.size() ? dry[heard] : 0; ++heard; }
    if (effect) r = l;
    if (kit) { const int each = std::max(1, blocks / 8); if (k % each == 0 && k / each < 8) d->note_on(k / each, hit); if (k % each == each / 2) d->note_off(k / each); }
    else if (!effect && k == off) d->note_off(key);
    c.beat = static_cast<double>(k) * dsp::kBlock / static_cast<double>(dsp::kSr) * 2;
    d->process(l.data(), r.data(), dsp::kBlock, c);
    d->tone(l.data(), r.data(), dsp::kBlock);
    for (size_t s = 0; s < l.size(); ++s) sound.push_back((l[s] + r[s]) * 0.5f);
  }
  return static_cast<int>(sound.size());
}

// What goes into an effect, one side: ask for room, then write it there.
EXPORT(dev_dry) float* dev_dry(int samples) { dry.assign(static_cast<size_t>(std::clamp(samples, 0, 1 << 20)), 0.0f); return dry.data(); }

EXPORT(dev_sound) const float* dev_sound() { return sound.data(); }
