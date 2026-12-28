#include "link.hpp"

#include <poll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/un.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <csignal>
#include <cstring>

#include "asked.hpp"
#include "modules/module.hpp"

namespace magpie::dev {
namespace {
constexpr size_t kMost = 1 << 20;  // a message longer than this is a mistake

void put(std::string& o, unsigned v, int bytes) { for (int i = 0; i < bytes; ++i) o += static_cast<char>(v >> (8 * i) & 255); }
unsigned get(const std::string& s, size_t at, int bytes) { unsigned v = 0; for (int i = 0; i < bytes; ++i) v |= static_cast<unsigned>(static_cast<unsigned char>(s[at + static_cast<size_t>(i)])) << (8 * i); return v; }
std::string framed(char what, const std::string& body) { std::string o(1, what); put(o, static_cast<unsigned>(body.size()), 4); return o + body; }

bool address(const std::string& path, sockaddr_un* a) {
  *a = {};
  a->sun_family = AF_UNIX;
  if (path.size() >= sizeof a->sun_path) return false;
  std::memcpy(a->sun_path, path.c_str(), path.size() + 1);
  return true;
}
bool write_all(int fd, const char* b, size_t n) {
  while (n > 0) {
    const ssize_t k = ::write(fd, b, n);
    if (k < 0 && errno == EINTR) continue;
    if (k <= 0) return false;
    b += k; n -= static_cast<size_t>(k);
  }
  return true;
}
}  // namespace

bool Link::open(const std::string& path, std::function<void()> on_message, std::string* error) {
  std::signal(SIGPIPE, SIG_IGN);  // the harness going away isn't a reason to stop
  auto fail = [&](const char* what) { *error = std::string(what) + ": " + std::strerror(errno); close(); return false; };
  sockaddr_un a;
  if (!address(path, &a)) { *error = "that path is too long for a socket: " + path; return false; }
  path_ = path; poke_ = std::move(on_message);
  ::unlink(path.c_str());
  if ((listen_ = ::socket(AF_UNIX, SOCK_STREAM, 0)) < 0) return fail("socket");
  const mode_t was = ::umask(0177);  // only whoever started MAGPIE may open it
  const int bound = ::bind(listen_, reinterpret_cast<sockaddr*>(&a), sizeof a);
  ::umask(was);
  if (bound < 0 || ::listen(listen_, 1) < 0) return fail(path.c_str());
  if (::pipe(wake_) < 0) return fail("pipe");
  thread_ = std::thread([this] { run(); });
  return true;
}

void Link::close() {
  stop_ = true;
  if (wake_[1] >= 0) (void)!::write(wake_[1], "x", 1);
  if (thread_.joinable()) thread_.join();
  for (int* fd : {&listen_, &wake_[0], &wake_[1], &client_}) { if (*fd >= 0) ::close(*fd); *fd = -1; }
  if (!path_.empty()) ::unlink(path_.c_str());
  path_.clear();
}

std::vector<Message> Link::take() { std::lock_guard g(m_); return std::exchange(in_, {}); }

void Link::say(char what, const std::string& body) {
  if (!joined_) return;
  { std::lock_guard g(m_); if (out_.size() < kMost) out_ += framed(what, body); }
  (void)!::write(wake_[1], "x", 1);
}

void Link::show(const display::Canvas& c) {
  if (!joined_) return;
  { std::lock_guard g(m_); next_ = c; new_screen_ = true; }
  (void)!::write(wake_[1], "x", 1);
}

bool Link::send(const std::string& bytes) { return bytes.empty() || write_all(client_, bytes.data(), bytes.size()); }

void Link::run() {
  std::string got;
  auto leave = [&] { ::close(client_); client_ = -1; joined_ = false; got.clear(); std::lock_guard g(m_); in_.clear(); out_.clear(); };
  while (!stop_) {
    std::array<pollfd, 3> p{{{wake_[0], POLLIN, 0}, {listen_, POLLIN, 0}, {client_, POLLIN, 0}}};
    if (::poll(p.data(), client_ >= 0 ? 3 : 2, 1000) < 0 && errno != EINTR) return;
    char b[8192];
    if (p[0].revents & POLLIN) (void)!::read(wake_[0], b, 256);
    if (client_ >= 0 && p[2].revents) {
      const ssize_t n = ::read(client_, b, sizeof b);
      if (n <= 0) { leave(); continue; }
      got.append(b, static_cast<size_t>(n));
      bool any = false;
      while (got.size() >= 5) {
        const size_t len = get(got, 1, 4);
        if (len > kMost) { leave(); break; }
        if (got.size() < 5 + len) break;
        { std::lock_guard g(m_); in_.push_back({got[0], got.substr(5, len)}); }
        got.erase(0, 5 + len);
        any = true;
      }
      if (any && poke_) poke_();
    }
    if (p[1].revents & POLLIN) {
      const int c = ::accept(listen_, nullptr, nullptr);
      if (c >= 0) {  // one at a time, and the newest wins: the last one may have been cut off without saying so
        if (client_ >= 0) leave();
        client_ = c;
        const timeval most{3, 0};
        ::setsockopt(c, SOL_SOCKET, SO_SNDTIMEO, &most, sizeof most);
        whole_ = true; fresh_ = true; joined_ = true;
        if (poke_) poke_();
      }
    }
    if (client_ < 0) continue;
    std::string out;
    bool screen = false;
    display::Canvas now;
    { std::lock_guard g(m_); out.swap(out_); if (new_screen_) { std::swap(now, next_); new_screen_ = false; screen = true; } }
    if (screen) {
      const display::Rect r = whole_ ? display::Rect{0, 0, display::kWidth, display::kHeight} : display::diff(now, sent_);
      if (!r.empty()) {
        std::string s;
        for (int v : {r.x, r.y, r.w, r.h}) put(s, static_cast<unsigned>(v), 2);
        uint32_t px = now.at(r.x, r.y) & 0xFFFFFF;
        unsigned run = 0;
        auto end = [&] { put(s, run, 1); put(s, px >> 16, 1); put(s, px >> 8, 1); put(s, px, 1); };
        for (int y = r.y; y < r.y + r.h; ++y)
          for (int x = r.x; x < r.x + r.w; ++x) {
            const uint32_t v = now.at(x, y) & 0xFFFFFF;
            if (run > 0 && (v != px || run == 255)) { end(); run = 0; }
            px = v; ++run;
          }
        end();
        out += framed('s', s);
        std::swap(sent_, now); whole_ = false;
      }
    }
    if (!send(out)) leave();
  }
}

std::string Desk::load(const std::string& body) {
  const Asked a(body);
  if (a.file.find('.') == std::string::npos) {  // one of the C++ engines, onto the track you're on
    const auto* s = params::find(a.file);
    if (!s) return "0 · THERE'S NO ENGINE CALLED THAT";
    auto g = e_.lock();
    const int t = app_.track();
    auto& tr = e_.track(t);
    int at = s->kind == params::DeviceKind::Source ? 0 : -1;
    for (size_t i = 1; at < 0 && i < tr.lane.size(); ++i) if (tr.lane[i]->id() == a.file) at = static_cast<int>(i);
    if (at < 0) { if (!e_.add(t, a.file)) return "0 · THERE'S NO ROOM FOR IT ON THIS TRACK"; at = static_cast<int>(tr.lane.size()) - 1; }
    else if (tr.lane[static_cast<size_t>(at)]->id() != a.file && !e_.replace(t, at, a.file)) return "0 · NOT ENOUGH DSP LEFT";
    a.turn(*tr.lane[static_cast<size_t>(at)]);
    return "";
  }
  if (const std::string wrong = app_.try_module(a.file, a.text); !wrong.empty()) return wrong;
  auto g = e_.lock();
  auto& tr = e_.track(app_.track());
  for (const auto& en : modules::Library::get().entries()) {
    if (en.file != a.file || !en.module) continue;
    if (en.module->drum) { if (tr.source()) a.turn(*tr.source()); }
    else for (auto& d : tr.lane) if (d->id() == en.module->spec.id) a.turn(*d);
  }
  return "";
}

void Desk::tick(int64_t now) {
  if (link.just_joined()) { link.say('h', about_); lights_.clear(); next_ = 0; }
  for (const auto& m : link.take()) {
    if (m.what == 'e' && m.body.size() == 4) {
      if (const auto ev = surface::from_page(static_cast<int>(get(m.body, 0, 1)), static_cast<int>(get(m.body, 1, 1)), static_cast<int16_t>(get(m.body, 2, 2)))) app_.handle(*ev, now);
    } else if (m.what == 'm') link.say('r', load(m.body));
  }
  if (!link.joined()) return;
  const auto* l = reinterpret_cast<const char*>(&w_.lights);
  if (std::string lit(l, sizeof w_.lights); lit != lights_) { lights_ = lit; link.say('l', lit); }
  if (now < next_) return;
  next_ = now + 500;
  std::string sound;
  int cost = 0;
  { auto g = e_.lock(); cost = e_.project_cost(); if (auto* s = e_.track(app_.track()).source()) sound = s->spec().name; }
  link.say('t', "{\"load\":" + std::to_string(static_cast<int>(e_.load() * 100)) + ",\"budget\":" + std::to_string(cost) + ",\"cores\":" + std::to_string(e_.cores()) +
                ",\"held\":" + std::to_string(e_.late()) + ",\"late\":" + std::to_string(late()) + ",\"track\":" + std::to_string(app_.track() + 1) + ",\"sound\":" + quoted(sound) + "}");
}

int join(const char* path) {
  std::signal(SIGPIPE, SIG_IGN);
  sockaddr_un a;
  const int s = ::socket(AF_UNIX, SOCK_STREAM, 0);
  if (s < 0 || !address(path, &a) || ::connect(s, reinterpret_cast<sockaddr*>(&a), sizeof a) < 0) { std::fprintf(stderr, "MAGPIE isn't listening at %s\n", path); return 1; }
  std::array<pollfd, 2> p{{{STDIN_FILENO, POLLIN, 0}, {s, POLLIN, 0}}};
  std::array<char, 65536> b;
  while (::poll(p.data(), p.size(), -1) >= 0 || errno == EINTR)
    for (int k = 0; k < 2; ++k) {
      if (!p[static_cast<size_t>(k)].revents) continue;
      const ssize_t n = ::read(p[static_cast<size_t>(k)].fd, b.data(), b.size());
      if (n <= 0 || !write_all(k ? STDOUT_FILENO : s, b.data(), static_cast<size_t>(n))) return 0;
    }
  return 0;
}

}  // namespace magpie::dev
