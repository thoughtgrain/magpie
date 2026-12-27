// What every test file shares: CHECK, a pretend unit to press buttons on, and TEST.
//
//   TEST(erase) {                 it's in the list just by being written, and `magpie-tests erase` runs it
//     Rig r;                      an engine, a screen and the buttons, with a sound on each track
//     r.send(tap(Button::Seq));   press something
//     CHECK(r.app.view() == View::Step);
//   }
//
// No framework: each CHECK that fails prints its line, and the process ends with an error if any did.
#pragma once
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <sys/stat.h>
#include <thread>
#include <vector>

#include "core/params.hpp"
#include "dsp/device.hpp"
#include "dsp/scales.hpp"
#include "dsp/slicers.hpp"
#include "dsp/sources.hpp"
#include "dsp/tuning.hpp"
#include "engine/bounce.hpp"
#include "engine/disk.hpp"
#include "engine/engine.hpp"
#include "engine/export.hpp"
#include "engine/files.hpp"
#include "engine/midi_router.hpp"
#include "hal/display.hpp"
#include "hal/midi.hpp"
#include "hal/midi_ports.hpp"
#include "hal/surface.hpp"
#include "modules/module.hpp"
#include "ui/app.hpp"
#include "ui/palette.hpp"
#include "ui/screen.hpp"
#include "ui/text.hpp"

// The tests, by name. One adds itself, so there's no list to keep: two branches that each add a test never clash.
struct Test {
  static std::map<std::string, void (*)()>& all() { static std::map<std::string, void (*)()> tests; return tests; }
  Test(const char* name, void (*go)()) { all()[name] = go; }
};
#define TEST(name) \
  static void test_##name(); \
  static const Test in_the_list_##name{#name, test_##name}; \
  static void test_##name()

inline int g_fail = 0, g_pass = 0;
#define CHECK(cond)                                                                            \
  do {                                                                                         \
    if (cond) ++g_pass;                                                                        \
    else { ++g_fail; std::fprintf(stderr, "FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); }   \
  } while (0)

using namespace magpie;

using namespace magpie;
using surface::Button;
using surface::Event;

inline std::vector<Event> events(std::vector<uint8_t> bytes) {
  std::vector<Event> out;
  midi::Parser p([&](const midi::Message& m) { if (auto e = surface::decode(m)) out.push_back(*e); });
  p.feed(bytes);
  return out;
}

// Tests were written against four sounding tracks. A new project now has a sound on
// track 1 only; this gives tracks 2-4 the sounds they used to start with.
inline void four_sounds(engine::Engine& e) {
  auto g = e.lock();
  e.replace(1, 0, "lattice");
  e.replace(2, 0, "sampler");
  e.replace(3, 0, "swarm");
  e.track(2).source()->set_sample(engine::make_init_sample());
}

// Tracks as they were before 0.6.2, and as NEW TRACKS: CLASSIC still makes them: four effects, all off.
struct Classic { bool was = engine::Engine::classic_tracks; Classic() { engine::Engine::classic_tracks = true; } ~Classic() { engine::Engine::classic_tracks = was; std::remove((files::sd_root() + "/MAGPIE/settings.txt").c_str()); } };

// GRAINS and RESONATOR only, so there's room for one more.
inline void two_left(engine::Engine& e, int t) { while (e.fx_count(t) > 2) e.remove(t, static_cast<int>(e.track(t).lane.size()) - 1); }

struct Rig {
  engine::Engine e;
  surface::LoopbackPort port;
  App app{e, port};
  int64_t t = 0;
  Rig() { four_sounds(e); app.guard(false); }
  void send(std::vector<uint8_t> bytes, int64_t advance = 0) {
    t += advance;
    for (auto& ev : events(std::move(bytes))) app.handle(ev, t);
    app.tick(t);
  }
};
inline std::vector<uint8_t> down(Button b) { return {0x90, surface::info(b).note, 0x7F}; }
inline std::vector<uint8_t> up(Button b) { return {0x80, surface::info(b).note, 0}; }
inline std::vector<uint8_t> tap(Button b) { auto v = down(b); auto u = up(b); v.insert(v.end(), u.begin(), u.end()); return v; }
inline std::vector<uint8_t> pad(int p) { return {0x99, surface::kPadNotes[static_cast<size_t>(p - 1)], 100, 0x89, surface::kPadNotes[static_cast<size_t>(p - 1)], 0}; }
inline std::vector<uint8_t> join(std::vector<std::vector<uint8_t>> parts) { std::vector<uint8_t> v; for (auto& p : parts) v.insert(v.end(), p.begin(), p.end()); return v; }
inline std::vector<uint8_t> slot_pad(int p) { return join({down(Button::KnobFx), pad(p), up(Button::KnobFx)}); }  // EFFECTS: KNOB FX held, a pad picks a slot
inline std::vector<uint8_t> scenes() { return join({tap(Button::Sample), tap(Button::Seq), tap(Button::Seq)}); }  // SEQ is STEPS; again, SCENES

// Render until the engine's clock has moved on by `beats`.
inline void run_beats(engine::Engine& e, double beats) {
  float l[dsp::kBlock], r[dsp::kBlock];
  const double until = e.beat() + beats;
  for (int guard = 0; e.beat() < until && guard < 100000; ++guard) e.render(l, r, nullptr, nullptr, dsp::kBlock);
}

// A sine WAV on the (simulated) card, seconds long, at a given rate.
inline std::string write_tone(const std::string& name, double seconds, int rate) {
  std::filesystem::create_directories(files::samples_dir());
  const std::string path = files::samples_dir() + "/" + name;
  const auto n = static_cast<size_t>(seconds * rate);
  std::vector<float> l(n), r(n);
  for (size_t i = 0; i < n; ++i) l[i] = r[i] = 0.5f * std::sin(6.2831853f * 220.0f * static_cast<float>(i) / static_cast<float>(rate));
  std::string err;
  files::save_wav(path, l, r, &err);
  if (rate != 44100) {  // patch the header's rate so it reads as a different-rate file
    std::FILE* f = std::fopen(path.c_str(), "r+b");
    uint8_t b[4] = {static_cast<uint8_t>(rate), static_cast<uint8_t>(rate >> 8), static_cast<uint8_t>(rate >> 16), 0};
    std::fseek(f, 24, SEEK_SET); std::fwrite(b, 1, 4, f);
    uint32_t bpsec = static_cast<uint32_t>(rate) * 4; uint8_t c[4] = {static_cast<uint8_t>(bpsec), static_cast<uint8_t>(bpsec >> 8), static_cast<uint8_t>(bpsec >> 16), static_cast<uint8_t>(bpsec >> 24)};
    std::fwrite(c, 1, 4, f);
    std::fclose(f);
  }
  return path;
}

// Making a song: scenes that hold what they play, a song that plays and ends, everything
// saved, and mistakes that can be taken back.
// STRIKE's drums as samples, a tape cut onto them, a sound turned into a file, stems and autosave.
struct CardFor {  // a card of its own, gone afterwards
  std::string old; std::filesystem::path root;
  explicit CardFor(const char* name) : old(std::getenv("MAGPIE_ROOT") ? std::getenv("MAGPIE_ROOT") : ""), root(std::filesystem::temp_directory_path() / name) {
    std::filesystem::remove_all(root); std::filesystem::create_directories(root / "MAGPIE/samples"); std::filesystem::create_directories(root / "MAGPIE/projects"); std::filesystem::create_directories(root / "MAGPIE/modules");
    setenv("MAGPIE_ROOT", root.c_str(), 1);
  }
  ~CardFor() { std::filesystem::remove_all(root); if (old.empty()) unsetenv("MAGPIE_ROOT"); else setenv("MAGPIE_ROOT", old.c_str(), 1); }
};

inline std::shared_ptr<dsp::Sample> ring(float hz, float secs, float side) {
  auto s = std::make_shared<dsp::Sample>();
  for (int i = 0; i < static_cast<int>(secs * dsp::kSr); ++i) { const float t = static_cast<float>(i) / dsp::kSr, x = 0.4f * std::sin(dsp::kTwoPi * hz * t) * std::exp(-t * 2); s->l.push_back(x * (1 + side)); s->r.push_back(x * (1 - side)); }
  return s;
}
struct HeapEngine { std::unique_ptr<engine::Engine> p = std::make_unique<engine::Engine>(); engine::Engine& operator*() { return *p; } };  // many to a test: too big for one stack

// The settings that used to do nothing, and what each is for.
inline double energy(const std::vector<float>& x, size_t a, size_t b) { double e = 0; for (size_t i = a; i < std::min(b, x.size()); ++i) e += static_cast<double>(x[i]) * static_cast<double>(x[i]); return e; }

// The envelope every engine that plays notes has: a kind to pick, then its own times.
inline float rms_of(dsp::Device& d, int periods, const dsp::Ctx& c) {
  double sum = 0;
  std::vector<float> l(128), r(128);
  for (int k = 0; k < periods; ++k) {
    std::fill(l.begin(), l.end(), 0.0f); std::fill(r.begin(), r.end(), 0.0f);
    d.process(l.data(), r.data(), 128, c);
    for (float x : l) sum += static_cast<double>(x) * static_cast<double>(x);
  }
  return static_cast<float>(std::sqrt(sum / (128.0 * periods)));
}

// By screen, because it's the slow part: "screens" is all of them, "screens:steps" one.
inline constexpr const char* kScreenEngines[] = {"strike", "lattice", "wavetable", "swarm", "sampler", "stretch", "looper", "stream"};
inline std::set<std::string> g_screens, g_screen_engines;

// How loud a frequency comes through a block-by-block process, in dB.
template <class F> float through(float hz, F&& run) {
  double in = 0, out = 0;
  for (int b = 0; b < 120; ++b) {
    std::array<float, dsp::kBlock> l{}, r{};
    for (int s = 0; s < dsp::kBlock; ++s) l[static_cast<size_t>(s)] = r[static_cast<size_t>(s)] = 0.1f * std::sin(dsp::kTwoPi * hz * static_cast<float>(b * dsp::kBlock + s) / dsp::kSr);
    const auto was = l;
    run(l.data(), r.data());
    if (b >= 60) for (int s = 0; s < dsp::kBlock; ++s) { in += static_cast<double>(was[static_cast<size_t>(s)] * was[static_cast<size_t>(s)]); out += static_cast<double>(l[static_cast<size_t>(s)] * l[static_cast<size_t>(s)]); }
  }
  return static_cast<float>(10 * std::log10(out / in));
}
