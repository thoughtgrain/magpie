// MINTY: my compressor for the Polyend Endless (github.com/thoughtgrain/endless, minty/), brought over
// with its numbers as they were. They were worked out at 48 kHz, so here they're all in seconds.
//
//   in ─┬─► 1.5 ms ──► × gain × swell ──► EQ ──► limiter, or DUSTY's clipping ──► out
//       └─► how loud ──► compressor ──► swell, and how far the EQ opens
//
// It hears the sound 1.5 ms before it plays it, so the gain is already down when a hit arrives.
// The dry side of MIX waits just as long, or the two would cancel part of the top.
#pragma once
#include <array>

#include "dsp/common.hpp"

namespace magpie::dsp {

struct Minty {
  enum Mode { kStable = 0, kWobble, kTwitchy, kDusty };
  struct Set { float sense, dynamics, eq; int mode; bool swell, guitar; float mix, out; };  // sense, dynamics and mix 0-1, eq -1 to 1, out a gain

  // What's playing through it. A synth is loud, steady and goes a long way down; a guitar is quiet, spiky and doesn't.
  struct Input {
    float th_lo, th_hi;    // the threshold at either end of SENSE, dB
    float usual;           // how loud it usually is: what the gain is made up for
    float low_cut;         // what it hears starts here, Hz
    float rms, fall;       // how slowly it listens, seconds
    float gate;            // below this it closes, dB
    float drive_lo, drive_hi, level;  // DUSTY
    bool again;            // SWELL starts over for each note
  };
  static constexpr Input kSynth{-3, -45, -9, 30, 0.012f, 0.045f, -74, 0, 20, 0.98f, false};
  static constexpr Input kGuitar{-6, -54, -16, 90, 0.008f, 0.015f, -68, 3, 27, 0.62f, true};

  void process(float* l, float* r, int n, const Set& s) {
    const Input& in = s.guitar ? kGuitar : kSynth;
    if (!ready_) { sense_ = s.sense; dyn_ = s.dynamics; eq_ = s.eq; mix_ = s.mix; out_ = s.out; }
    if (!ready_ || heard_as_ != &in) {
      heard_as_ = &in; ready_ = true;
      hear_a_ = gone(in.low_cut); rms_a_ = in_time(in.rms); fall_ = 1 - in_time(in.fall);
    }
    for (int i = 0; i < n; ++i) {
      if (--until_ <= 0) { until_ = 16; settle(s, in); }
      sense_ += kTurn * (s.sense - sense_); dyn_ += kTurn * (s.dynamics - dyn_); eq_ += kTurn * (s.eq - eq_);
      mix_ += kTurn * (s.mix - mix_); out_ += kTurn * (s.out - out_);
      const float xl = finite(l[i]) ? l[i] : 0.0f, xr = finite(r[i]) ? r[i] : 0.0f;
      const float gain = compress(xl, xr, s.mode, in) * fade(s.swell, in);
      const float want = step(threshold_ - 6, threshold_ + 6, level);
      open += (want > open ? per(0.03f) : per(0.35f)) * (want - open);  // how far a loud note has pushed the EQ back

      const float dl = wait_[0][at_], dr = wait_[1][at_];
      wait_[0][at_] = xl; wait_[1][at_] = xr;
      at_ = at_ + 1 < kAhead ? at_ + 1 : 0;
      float y[2] = {dl * gain, dr * gain};
      for (size_t ch = 0; ch < 2; ++ch) {
        lp_[ch].tick(y[ch]); hp_[ch].tick(lp_[ch].lp); y[ch] = hp_[ch].hp;
        if (s.mode == kDusty) y[ch] = fizz_[ch].lp(dc_[ch].hp(crumble(y[ch] * drive_))) * trim_ * in.level;
      }
      const float top = std::max(std::fabs(y[0]), std::fabs(y[1])), hold = top > kCeiling ? kCeiling / top : 1.0f;
      limit_ = hold < limit_ ? hold : limit_ + per(0.06f) * (hold - limit_);
      l[i] = lerp(dl, safe(y[0] * limit_), mix_) * out_;
      r[i] = lerp(dr, safe(y[1] * limit_), mix_) * out_;
      if (!finite(gain) || !finite(l[i]) || !finite(r[i])) { *this = Minty{}; l[i] = r[i] = 0; return; }
    }
  }

  // For the picture.
  float open = 0;        // 0 the EQ is where the knob is, 1 a loud note has opened it
  float level = -180;    // how loud it is on the way in, dB
  float down = 0;        // how far it's turned down, dB
  static float cut_top(float eq, float open) { return 20000.0f * std::pow(550.0f / 20000.0f, std::max(0.0f, -noon(eq)) * (1 - 0.85f * open)); }
  static float cut_low(float eq, float open) { return 12.0f * std::pow(1400.0f / 12.0f, std::max(0.0f, noon(eq)) * (1 - 0.85f * open)); }
  static float threshold(float sense, bool guitar) { const Input& in = guitar ? kGuitar : kSynth; return lerp(in.th_lo, in.th_hi, sense); }
  // DYNAMICS on a sound that isn't changing: how many dB it's turned down.
  static float steady(float over, float dynamics) {
    const float s = clampf(dynamics * 2, 0, 0.976f), ff = step(0.5f, 0.8f, dynamics), sag = clampf((dynamics - 0.8f) * 5, 0, 1);
    return lerp(s, 1 + 0.6f * sag, ff) * past(over);
  }

 private:
  static constexpr int kAhead = static_cast<int>(0.0015f * kSr);
  static constexpr float kMostBack = 40, kCeiling = 0.89f;  // the ceiling is -1 dB
  static constexpr float per(float seconds) { return 1.0f / (seconds * kSr); }
  static constexpr float kTurn = 1.0f / (0.02f * kSr);
  static float in_time(float seconds) { return 1 - std::exp(-per(seconds)); }
  static float gone(float hz) { return std::exp(-kTwoPi * hz / kSr); }
  static float step(float a, float b, float x) { const float t = clampf((x - a) / (b - a), 0, 1); return t * t * (3 - 2 * t); }
  static float to_db(float g) { return 8.68588964f * std::log(std::max(g, 1e-9f)); }
  static float to_gain(float db) { return std::exp(db * 0.11512925f); }
  static float past(float over) { return over <= -3 ? 0 : over >= 3 ? over : (over + 3) * (over + 3) / 12; }  // dB over, round a 6 dB corner
  static float noon(float eq) { return std::fabs(eq) < 0.05f ? 0 : (eq - std::copysign(0.05f, eq)) / 0.95f; }  // the middle is easy to find
  static float crumble(float x) { if (x >= 0) return x / (1 + x); const float y = 1.35f * x; return y / (1 - y) * 0.82f; }  // one side folds in harder
  static float safe(float x) {
    const float a = std::fabs(x);
    if (a <= 0.9f) return x;
    const float t = clampf((a - 0.9f) * 10, 0, 1);
    return std::copysign(0.9f + 0.08f * t * (1.5f - 0.5f * t * t), x);
  }

  // Everything that comes from the knobs, every 16 samples.
  void settle(const Set& s, const Input& in) {
    threshold_ = lerp(in.th_lo, in.th_hi, sense_);
    limiting_ = step(0.5f, 0.8f, dyn_); sag_ = clampf((dyn_ - 0.8f) * 5, 0, 1);
    rise_ = in_time(lerp(0.004f, 0.0008f, limiting_));
    let_go_ = in_time(lerp(0.07f, 1.2f, std::sqrt(tired_)));  // the longer and harder it's been working, the more slowly it lets go
    // The first half of DYNAMICS listens to what it has already turned down, which is what makes it gentle.
    // How hard it can listen is held in, or it would start to ring.
    const float half = clampf(dyn_ * 2, 0, 1);
    back_ = clampf(half >= 0.999f ? kMostBack : half / (1 - half), 0, std::min(0.5f / rise_ - 1, kMostBack));
    slope_ = 1 + 0.6f * sag_;  // SAG: past level, so louder comes out quieter
    makeup_ = clampf(0.8f * lerp(back_ / (1 + back_), slope_, limiting_) * past(in.usual - threshold_) + 10 * sag_, 0, 32);
    const float top = cut_top(eq_, open), low = cut_low(eq_, open);
    for (auto& f : lp_) f.set(top, 0.8f);
    for (auto& f : hp_) f.set(low, 0.8f);
    if (s.mode == kDusty) {
      drive_ = to_gain(lerp(in.drive_lo, in.drive_hi, sense_));
      trim_ = 0.7f / (0.55f + 0.45f * std::sqrt(drive_));
      for (auto& f : dc_) f.set_hz(12);
      for (auto& f : fizz_) f.set_hz(6500);
    }
  }

  float noise() { return static_cast<float>(static_cast<int32_t>(seed_ = seed_ * 1664525u + 1013904223u)) * (1.0f / 2147483648.0f); }

  float compress(float xl, float xr, int mode, const Input& in) {
    ear_[0] = xl + (ear_[0] - xl) * hear_a_; ear_[1] = xr + (ear_[1] - xr) * hear_a_;
    const float x = std::max(std::fabs(xl - ear_[0]), std::fabs(xr - ear_[1]));
    peak_ = x > peak_ ? x : peak_ * fall_;
    level = to_db(peak_);
    power_[0] += rms_a_ * (x * x - power_[0]); power_[1] += rms_a_ * (power_[0] - power_[1]);  // twice, so low notes don't shake the gain
    const float rms = 4.34294482f * std::log(std::max(power_[1], 1e-18f)) + 3.0103f;
    const float loud = lerp(std::max(rms, level - 8), level, limiting_);  // a hit far above the rest still gets caught

    const float want = clampf(lerp(back_ * past(loud - held_ - threshold_), slope_ * past(loud - threshold_), limiting_), 0, 48);
    const float tired = clampf(held_ / 15, 0, 1);
    tired_ += (tired > tired_ ? per(1.5f) : per(3)) * (tired - tired_);
    held_ += (want > held_ ? rise_ : let_go_) * (want - held_);

    float turned = held_;
    if (mode == kWobble || mode == kTwitchy) {  // a weight on a spring that follows the gain. It's never heard by the part above, or it would never settle
      const bool twitchy = mode == kTwitchy;
      const float w = kTwoPi * (twitchy ? 12.0f : 4.5f), damp = twitchy ? 0.05f : 0.14f;
      float push = w * w * (held_ - spring_) - 2 * damp * w * speed_;
      if (twitchy) push += noise() * held_ * 4000 * kRough;
      speed_ += push / kSr;
      spring_ = clampf(spring_ + speed_ / kSr, -12, 60);
      turned = std::max(held_ + (twitchy ? 1.3f : 1.0f) * (spring_ - held_), held_ - 4);
    } else { spring_ = held_; speed_ = 0; }

    float sag = 0;
    if (sag_ > 0) {  // a power supply that droops when it's leaned on, and splutters as it does
      supply_ = clampf(supply_ - sag_ * clampf((level - threshold_) / 24, 0, 1) * per(0.13f) * supply_ + (1 - supply_) * per(0.25f), 0.25f, 1);
      splutter_ += kSplutter * (noise() - splutter_);
      sag = -to_db(supply_) * (1 + sag_) + sag_ * (1 - supply_) * 66 * kRough * splutter_;
    } else { supply_ = 1; }

    const float shut = clampf((level - in.gate) * 2, -40, 0);  // turning quiet things up brings up the hiss, so the gaps are closed again
    gate_ += (shut > gate_ ? kGateOpen : per(0.12f)) * (shut - gate_);
    down = clampf(turned + sag, -3, 60);
    return to_gain(makeup_ + gate_ - down);
  }

  // SWELL: past the threshold it fades in, and when that stops it fades out.
  float fade(bool on, const Input& in) {
    usual_ += per(0.06f) * (peak_ - usual_);
    since_ = std::min(since_ + 1, kAgain);
    if (!on) { swell_ += per(0.02f) * (1 - swell_); playing_ = duck_ = false; return swell_; }
    if (level > threshold_ - 4) { if (!playing_) { playing_ = true; since_ = 0; } quiet_ = 0; }
    else if (level < threshold_ - 14 && ++quiet_ > static_cast<int>(0.03f * kSr)) playing_ = false;
    if (in.again && playing_ && !duck_ && since_ >= kAgain && swell_ > 0.35f && peak_ > usual_ * 3.2f) { duck_ = true; since_ = 0; }
    if (duck_) { if ((swell_ -= per(0.0012f)) <= 0) { swell_ = 0; duck_ = false; } }  // shut before the hit gets here
    else swell_ = playing_ ? std::min(1.0f, swell_ + per(0.45f)) : std::max(0.0f, swell_ - per(0.6f));
    return swell_ * swell_;
  }

  static constexpr int kAgain = static_cast<int>(0.15f * kSr);
  static constexpr float kGateOpen = 0.02242f;     // 1 ms
  static constexpr float kSplutter = 0.0031296f;   // 22 Hz
  static constexpr float kRough = 0.958514f;       // the square root of 44.1/48: fewer random pushes a second, so each counts for more on its way through
  const Input* heard_as_ = nullptr;
  bool ready_ = false, playing_ = false, duck_ = false;
  int until_ = 0, at_ = 0, quiet_ = 0, since_ = kAgain;
  uint32_t seed_ = 0x9E3779B9u;
  float sense_ = 0, dyn_ = 0, eq_ = 0, mix_ = 1, out_ = 1;
  float threshold_ = -24, limiting_ = 0, sag_ = 0, rise_ = 0, let_go_ = 0, back_ = 0, slope_ = 1, makeup_ = 0, drive_ = 1, trim_ = 1;
  float hear_a_ = 0, rms_a_ = 0, fall_ = 0;
  float peak_ = 0, held_ = 0, tired_ = 0, spring_ = 0, speed_ = 0, supply_ = 1, splutter_ = 0, gate_ = 0, usual_ = 0, swell_ = 1, limit_ = 1;
  std::array<float, 2> ear_{}, power_{};
  std::array<std::array<float, kAhead>, 2> wait_{};
  std::array<Svf, 2> lp_{}, hp_{};
  std::array<OnePole, 2> dc_{}, fizz_{};
};

}  // namespace magpie::dsp
