// The PATTERN page: STEPS, NOTE's third. Everything that changes a whole sequence is here, and SHIFT with the pads that
// have such a job printed under them (2, 3, 6, 7, 10 and 14) does the job and then shows it, so it can be seen and set.
#include <algorithm>
#include <cmath>

#include "ui/app.hpp"

namespace magpie {

void App::show_pattern() {
  if (view_ != View::Step) open_steps(step_edit_);
  auto g = e_.lock();
  list_ = ListState{};
  gen_page_ = step_vals_ = false;
  step_note_ = true; step_more_ = 2;
  step_page_ = std::min(step_page_, (e_.track(t_).pattern.length - 1) / engine::kPageSteps);
  step_sel_ = std::min(step_sel_, e_.track(t_).pattern.length - 1);
  for (auto& k : knob_) k = Pickup{};
}

// HALF and DOUBLE SPEED: the next speed that is half or twice this one. False: there isn't one.
bool App::plain_speed(int dir) {  // engine lock held
  auto& pat = e_.track(t_).pattern;
  const float want = engine::kSpeeds[std::clamp(pat.speed, 0, engine::kSpeedCount - 1)] * (dir > 0 ? 2.0f : 0.5f);
  for (int i = 0; i < engine::kSpeedCount; ++i)
    if (std::fabs(engine::kSpeeds[i] - want) < 0.01f) { keep_steps(dir > 0 ? "DOUBLE SPEED" : "HALF SPEED"); pat.speed = i; return true; }
  return false;
}

void App::sequence_job(int p) {
  {
    auto g = e_.lock();
    auto& tr = e_.track(t_);
    auto& pat = tr.pattern;
    if (!step_sequenced()) {
      auto* s = tr.source();
      const int si = s ? params::param_index(s->spec(), "SPEED") : -1;
      if (si >= 0 && (p == 6 || p == 7)) {  // a loop: its own speed is the one there is
        const int was = pos_;
        pos_ = 0; begin_edit(s); pos_ = was;
        const auto& ps = s->spec().params[si];
        s->set(si, params::to_norm(ps, params::to_real(ps, s->get(si)) * (p == 6 ? 0.5f : 2.0f)));
        say(p == 6 ? "HALF SPEED" : "DOUBLE SPEED");
        return;
      }
      if (p == 10) { e_.rec_quantize = !e_.rec_quantize; save_settings(); say(e_.rec_quantize ? "REC QUANTIZE ON" : "REC QUANTIZE OFF"); return; }
      say("NO STEPS ON THIS TRACK", 900);
      return;
    }
    switch (p) {
      case 2:
        if (pat.length < 2) { say("ONE STEP IS THE SHORTEST"); break; }
        keep_steps("HALF");
        pat.length = std::max(1, pat.length / 2);
        say("HALF · " + std::to_string(pat.length) + " STEPS");
        break;
      case 3: {
        if (pat.length >= engine::kSteps) { say(std::to_string(engine::kSteps) + " STEPS IS THE LONGEST"); break; }
        keep_steps("DOUBLE");
        const int was = pat.length, now = std::min(engine::kSteps, was * 2);
        for (int s = was; s < now; ++s) {  // what's there goes round again, with each step's own values
          for (auto& row : pat.rows) row[static_cast<size_t>(s)] = row[static_cast<size_t>(s - was)];
          pat.locks[static_cast<size_t>(s)] = pat.locks[static_cast<size_t>(s - was)];
        }
        pat.length = now;
        say("DOUBLE · " + std::to_string(now) + " STEPS, NOTES AND ALL");
        break;
      }
      case 6: case 7: {
        const int dir = p == 7 ? 1 : -1;
        if (plain_speed(dir)) say(std::string(dir > 0 ? "DOUBLE SPEED · " : "HALF SPEED · ") + engine::kSpeedNames[pat.speed]);
        else say(dir > 0 ? "2X IS THE FASTEST" : "1/4X IS THE SLOWEST");
        break;
      }
      case 10: e_.rec_quantize = !e_.rec_quantize; save_settings(); say(e_.rec_quantize ? "REC QUANTIZE ON · NOTES LAND ON STEPS" : "REC QUANTIZE OFF · NOTES KEEP THEIR TIMING"); break;
      case 14: say(tighten(1.0f) ? "EVERY NOTE ON THE GRID · TIGHTEN EASES IT BACK" : "EVERY NOTE IS ON THE GRID ALREADY", 1600); break;
      default: break;
    }
  }
  show_pattern();
}

/* ---------------------------------------------------------------- TIGHTEN */

// It remembers how far off the grid each note was played, for as long as nobody else has moved one since.
bool App::tight_holds() const {
  if (tight_.t != t_) return false;
  const auto& pat = e_.track(t_).pattern;
  for (size_t r = 0; r < pat.rows.size(); ++r)
    for (size_t s = 0; s < pat.rows[r].size(); ++s)
      if (pat.rows[r][s].micro != static_cast<int>(std::lround(static_cast<float>(tight_.was[r][s]) * (1 - tight_.by)))) return false;
  return true;
}
bool App::loose() const {
  for (const auto& row : e_.track(t_).pattern.rows) for (const auto& s : row) if (s.micro != 0) return true;
  return false;
}
bool App::tighten(float by) {  // engine lock held. False: there's nothing to move
  auto& pat = e_.track(t_).pattern;
  if (!tight_holds()) {
    if (!loose()) return false;
    tight_.t = t_; tight_.by = 0;
    for (size_t r = 0; r < pat.rows.size(); ++r) for (size_t s = 0; s < pat.rows[r].size(); ++s) tight_.was[r][s] = static_cast<int8_t>(pat.rows[r][s].micro);
    tight_at_ = -100000;
  }
  bool any = false;
  for (const auto& row : tight_.was) for (const int8_t m : row) any |= m != 0;
  if (!any) return false;
  if (now_ - tight_at_ > 1500) keep_steps("TIGHTEN");  // one turn is one thing to undo
  tight_at_ = now_;
  tight_.by = std::clamp(by, 0.0f, 1.0f);
  for (size_t r = 0; r < pat.rows.size(); ++r) for (size_t s = 0; s < pat.rows[r].size(); ++s) pat.rows[r][s].micro = static_cast<int>(std::lround(static_cast<float>(tight_.was[r][s]) * (1 - tight_.by)));
  return true;
}

}  // namespace magpie
