// The dev harness's way in: MAGPIE's screen, lights and numbers out, and presses and synth files in.
//
// It's only in builds made with MAGPIE_DEV (`make dev-device`), never in a release. It listens on a Unix socket, so
// nothing is open on the network: you have to be on the unit already, and the harness gets there over SSH by running
// `magpie --link SOCKET`, which joins its own input and output to the socket.
//
// Each message is a letter, its length (32 bits, low byte first) and that many bytes.
//   from MAGPIE   h what it is, as JSON     s a piece of the screen: x y w h (16 bits each), then runs: how many, R, G, B
//                 l which lights are on     t numbers, as JSON, twice a second      r how sending a file went
//   to MAGPIE     e a press: type, which, value (16 bits), as in hal/page.hpp       m a synth, effect or drum: asked.hpp
#pragma once
#include <atomic>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "engine/engine.hpp"
#include "hal/display.hpp"
#include "hal/page.hpp"
#include "ui/app.hpp"

namespace magpie::dev {

struct Message { char what = 0; std::string body; };

// The socket, on a thread of its own, so a slow computer never holds up the screen or the pads.
class Link {
 public:
  ~Link() { close(); }
  bool open(const std::string& path, std::function<void()> on_message, std::string* error);
  void close();
  bool joined() const { return joined_; }          // the harness is there
  bool just_joined() { return fresh_.exchange(false); }
  std::vector<Message> take();                     // what's come in
  void say(char what, const std::string& body);
  void show(const display::Canvas& c);             // only what's changed is sent

 private:
  void run();
  bool send(const std::string& bytes);
  std::string path_;
  std::function<void()> poke_;
  int listen_ = -1, wake_[2] = {-1, -1}, client_ = -1;
  std::thread thread_;
  std::atomic<bool> stop_{false}, joined_{false}, fresh_{false};
  std::mutex m_;
  std::vector<Message> in_;
  std::string out_;
  display::Canvas next_, sent_;
  bool new_screen_ = false, whole_ = true;
};

// The panel's port, with someone looking over its shoulder at the lights.
class Watched final : public surface::Port {
 public:
  explicit Watched(surface::Port& p) : p_(p) {}
  long read(uint8_t* b, size_t n) override { return p_.read(b, n); }
  bool write(std::span<const uint8_t> b) override { lights.saw(b); return p_.write(b); }
  int fd() const override { return p_.fd(); }
  surface::Lights lights;

 private:
  surface::Port& p_;
};

// What the harness asks for, done on the screen's thread like any press.
class Desk {
 public:
  Desk(App& a, engine::Engine& e, Watched& w, std::string about) : app_(a), e_(e), w_(w), about_(std::move(about)) {}
  Link link;
  std::function<int()> late = [] { return 0; };  // times the output ran dry
  void tick(int64_t now);

 private:
  std::string load(const std::string& body);
  App& app_;
  engine::Engine& e_;
  Watched& w_;
  std::string about_, lights_;
  int64_t next_ = 0;
};

int join(const char* path);  // `magpie --link SOCKET`

}  // namespace magpie::dev
