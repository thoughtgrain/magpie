// MAGPIE in the browser: the real engine, UI and screen code, driven by a page that
// draws the MPC Sample's panel. The page sends panel events and asks for screen
// frames, light states and audio; nothing here is browser-specific beyond that.
//
//   magpie_init()                          the default project, as on the unit
//   magpie_event(type, a, value, now_ms)   a pad, button, knob, fader or encoder event
//   magpie_tick(now_ms)                    timers and lights; call every frame
//   magpie_frame()                         320 x 240 XRGB pixels of the screen
//   magpie_lights()                        24 button levels, 8 bank levels, 16 pads x RGB
//   magpie_audio(frames)                   interleaved stereo float, frames <= 4096
#include <array>
#include <cstdint>
#include <memory>
#include <vector>

#include "ui/splash.hpp"
#include "engine/engine.hpp"
#include "hal/display.hpp"
#include "hal/midi.hpp"
#include "hal/page.hpp"
#include "hal/surface.hpp"
#include "ui/app.hpp"
#include "ui/screen.hpp"

namespace {
using namespace magpie;

surface::Lights lights;

class WebPort final : public surface::Port {
 public:
  long read(uint8_t*, size_t) override { return 0; }
  bool write(std::span<const uint8_t> b) override { lights.saw(b); return true; }
};

std::unique_ptr<engine::Engine> eng;
std::unique_ptr<WebPort> port;
std::unique_ptr<App> app;
display::Canvas canvas;
std::array<float, 4096> buf_l{}, buf_r{};
std::array<float, 8192> out{};
// The start screen, as on the unit: until it's been up a moment, or something's pressed.
bool start_screen = true;
double started = -1;
}  // namespace

#define EXPORT(name) extern "C" __attribute__((export_name(#name)))

EXPORT(magpie_init) void magpie_init() {
  eng = std::make_unique<engine::Engine>();
  port = std::make_unique<WebPort>();
  app = std::make_unique<App>(*eng, *port);
  app->guard(false);  // a mouse doesn't shake the panel, and a screen reader's press takes no time at all
  app->start();
}

// type: 0 pad down, 1 pad up, 2 pad pressure, 3 button down, 4 button up,
//       5 knob/fader (a: 0-2 K1-K3, 3 main volume, 4 fader; value 0-127), 6 encoder (value = steps)
EXPORT(magpie_event) void magpie_event(int type, int a, int value, double now) {
  if (!app) return;
  start_screen = false;
  if (const auto ev = surface::from_page(type, a, value)) app->handle(*ev, static_cast<int64_t>(now));
}

EXPORT(magpie_tick) void magpie_tick(double now) {
  if (!app) return;
  if (started < 0) started = now;
  if (now - started > 1800) start_screen = false;
  app->tick(static_cast<int64_t>(now));
}
EXPORT(magpie_quit) int magpie_quit() { return app && app->quit_requested() ? 1 : 0; }

EXPORT(magpie_frame) const uint32_t* magpie_frame() {
  if (app && start_screen) screen::splash(canvas, "");
  else if (app) screen::render(canvas, app->model());
  return canvas.data();
}

EXPORT(magpie_lights) const uint8_t* magpie_lights() { return reinterpret_cast<const uint8_t*>(&lights); }

EXPORT(magpie_audio) const float* magpie_audio(int frames) {
  frames = std::min(frames, 4096);
  for (int at = 0; at < frames; at += dsp::kBlock) {
    const int n = std::min(dsp::kBlock, frames - at);
    eng->render(buf_l.data() + at, buf_r.data() + at, nullptr, nullptr, n);
  }
  for (int i = 0; i < frames; ++i) { out[static_cast<size_t>(2 * i)] = buf_l[static_cast<size_t>(i)]; out[static_cast<size_t>(2 * i + 1)] = buf_r[static_cast<size_t>(i)]; }
  return out.data();
}

// A synth or effect as text. The page writes "name.syn\n" and the file into this, then asks for it.
namespace { std::array<char, 40000> typed{}; std::string answer; }
EXPORT(magpie_typed) char* magpie_typed() { return typed.data(); }
EXPORT(magpie_module) const char* magpie_module(int length) {
  const std::string all(typed.data(), static_cast<size_t>(std::clamp(length, 0, static_cast<int>(typed.size()))));
  const auto nl = std::min(all.find('\n'), all.size());
  answer = app ? app->try_module(all.substr(0, nl), all.substr(std::min(nl + 1, all.size()))) : "";
  return answer.c_str();
}

// Reading the screen aloud. The count goes up each time there's something new to say.
EXPORT(magpie_speak) void magpie_speak(int on) { if (app) app->set_speak(on != 0); }
EXPORT(magpie_spoken_count) int magpie_spoken_count() { return app ? app->spoken_count() : 0; }
EXPORT(magpie_spoken) const char* magpie_spoken() { return app ? app->spoken().c_str() : ""; }
