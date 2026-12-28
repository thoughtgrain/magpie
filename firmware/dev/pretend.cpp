// A pretend MPC Sample: MAGPIE with the harness's link, and no panel, screen or sound of its own. It's for trying the
// harness, and for working on it, without a unit. `python3 dev/harness.py --pretend` runs it.
#include <chrono>
#include <condition_variable>
#include <csignal>
#include <cstdio>
#include <mutex>

#include "link.hpp"
#include "ui/screen.hpp"

namespace {
volatile std::sig_atomic_t g_stop = 0;
int64_t now_ms() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
}  // namespace

int main(int argc, char** argv) {
  using namespace magpie;
  if (argc == 3 && std::string(argv[1]) == "--link") return dev::join(argv[2]);
  std::signal(SIGTERM, [](int) { g_stop = 1; });
  std::signal(SIGINT, [](int) { g_stop = 1; });
  engine::Engine engine;
  surface::LoopbackPort nobody;
  dev::Watched panel(nobody);
  App app(engine, panel);
  app.share_cores(true);
  app.start();
  std::atomic<bool> run{true};
  std::thread audio([&] {  // nobody's listening, but it has to take as long as it would
    float l[dsp::kBlock], r[dsp::kBlock];
    auto next = std::chrono::steady_clock::now();
    while (run) {
      engine.render(l, r, nullptr, nullptr, dsp::kBlock);
      next += std::chrono::microseconds(1000000LL * dsp::kBlock / 44100);
      std::this_thread::sleep_until(next);
    }
  });
  dev::Desk desk(app, engine, panel, "{\"unit\":false}");
  std::mutex m;
  std::condition_variable cv;
  bool asked = false;
  std::string err;
  const char* at = std::getenv("MAGPIE_LINK");
  if (!at || !desk.link.open(at, [&] { { std::lock_guard g(m); asked = true; } cv.notify_one(); }, &err)) { std::fprintf(stderr, "no link: %s\n", err.c_str()); g_stop = 1; }
  std::fprintf(stderr, "magpie: pretending to be an MPC Sample\n");
  display::Canvas canvas;
  int64_t frame = 0;
  while (!g_stop && !app.quit_requested()) {
    { std::unique_lock g(m); cv.wait_for(g, std::chrono::milliseconds(20), [&] { return asked; }); asked = false; }
    const int64_t t = now_ms();
    desk.tick(t);
    app.tick(t);
    if (t >= frame) { frame = t + 50; screen::render(canvas, app.model()); desk.link.show(canvas); }
    nobody.clear_written();
  }
  run = false;
  audio.join();
  return 0;
}
