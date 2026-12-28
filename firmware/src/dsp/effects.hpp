// Effects: the four core stages and the insert library. Effects process in place.
// The 26 inserts share seven implementations by family; each reads only the
// parameters its map page has.
#pragma once
#include <cstring>
#include <array>

#include "dsp/device.hpp"
#include "dsp/minty.hpp"

namespace magpie::dsp {

class Grains final : public Device {
 public:
  static constexpr int kMaxGrains = 32;  // docs/11-building.md: 32 by default on this CPU
  Grains();
  void process(float* l, float* r, int n, const Ctx& c) override;
  void action(int i, bool down, float p) override { if (i == 0 && down) lock_ = !lock_; (void)p; }
  bool action_on(int i) const override { return i == 0 && lock_; }
  void visual(Visual& v) const override;

 private:
  struct Grain { bool on = false; double pos = 0; float rate = 1, amp = 1, pan = 0; int len = 0, age = 0; };
  int pitch_, rate_, size_, contour_, scan_, spray_, pattern_, wet_, rpitch_, rrate_, rsize_, ramp_, rrev_, feedback_;
  std::vector<float> bl_, br_;   // 4 s capture buffer
  size_t w_ = 0;
  double scan_pos_ = 0, next_ = 0;
  std::array<Grain, kMaxGrains> g_{};
  bool lock_ = false;
  float fb_l_ = 0, fb_r_ = 0;
  uint32_t step_ = 0;
  Rng rng_{91}, lock_rng_{91};
};

class Resonator final : public Device {
 public:
  static constexpr int kBands = 16;
  Resonator();
  void process(float* l, float* r, int n, const Ctx& c) override;
  void visual(Visual& v) const override;

 private:
  int cutoff_, reso_, decay_, pitch_, slope_, tone_, scale_, wet_, waves_, noise_, tilt_, detune_, waves_r_, noise_r_;
  std::array<Svf, kBands> bl_{}, br_{};
  std::array<float, kBands> level_{};
  float wave_ph_ = 0, noise_ph_ = 0;
  Rng rng_{3};
};

class Drive final : public Device {
 public:
  Drive();
  void process(float* l, float* r, int n, const Ctx& c) override;
  void visual(Visual& v) const override;

 private:
  int drive_, compress_, crush_, tilt_, noise_, ndecay_, ntone_, wet_, match_;
  Follower env_, trans_;
  OnePole low_l_, low_r_, nlp_;
  float noise_env_ = 0, hold_l_ = 0, hold_r_ = 0, crush_ph_ = 0;
  Rng rng_{17};
};

class Echo final : public Device {
 public:
  Echo();
  void process(float* l, float* r, int n, const Ctx& c) override;
  void action(int i, bool down, float p) override;
  bool action_on(int i) const override { return i == 3 && freeze_; }
  void visual(Visual& v) const override;

 private:
  int delay_, time_, reverb_, size_, feedback_, spread_, tone_, decay_;
  Delay dl_, dr_;
  OnePole tl_, tr_;
  Fdn fdn_;
  std::array<float, 2> fed_{1, 1};  // feed, smoothed
  bool freeze_ = false;
};

// ANALOG's chain of buckets, for one side. A real one squeezes the sound on the way in and opens it
// up again on the way out, so its own hiss stays under the music: one follower for each.
struct Bucket {
  Follower in, out;
  Svf dark[2];
};

// Two springs of different lengths, at half the sample rate: they have nothing to say above 5 kHz. Each of the
// 60 stages holds low notes back less than high ones, so a click comes out as a chirp, and more so every
// time it goes round. The stages run in four groups at once, a sample apart, which is eight sums side by
// side: a sixth of the work of one after another.
struct Springs {
  static constexpr size_t kDeep = 15, kWide = 8;  // four groups for each spring
  typedef float Four __attribute__((vector_size(16)));
  struct Eight {  // two of the chip's own fours
    Four lo, hi;
    friend Eight operator*(float a, const Eight& b) { return {a * b.lo, a * b.hi}; }
    friend Eight operator+(const Eight& a, const Eight& b) { return {a.lo + b.lo, a.hi + b.hi}; }
    friend Eight operator-(const Eight& a, const Eight& b) { return {a.lo - b.lo, a.hi - b.hi}; }
  };
  std::array<std::array<Eight, kDeep>, 2> held{};  // two samples back, for each stage
  std::array<float, kWide> x{};
  std::array<Delay, 2> line;
  std::array<OnePole, 2> damp;
  std::array<Wander, 2> sway;
  std::array<float, 2> back{};
  size_t at = 0;
  void tick(float in, float a, const float* samples, const float* gain, Rng& rng) {
    for (size_t k = 0; k < 2; ++k) x[k * 4] = softclip(in - back[k] * gain[k]);
    Eight v;
    std::memcpy(&v, x.data(), sizeof v);
    for (auto& w : held[at ^= 1]) { const Eight n = v - a * w; v = a * n + w; w = n; }
    std::memcpy(x.data(), &v, sizeof v);
    for (size_t k = 0; k < 2; ++k) {
      line[k].push(damp[k].lp(x[k * 4 + 3]));
      back[k] = line[k].read(samples[k] + 1.5f * sway[k].tick(rng));
    }
    for (size_t i = kWide - 1; i > 0; --i) x[i] = x[i - 1];  // each group hands on to the next
  }
};

// Insert families.
class InsertFx final : public Device {
 public:
  explicit InsertFx(const params::DeviceSpec& s);
  void process(float* l, float* r, int n, const Ctx& c) override;
  void visual(Visual& v) const override;

 private:
  enum class Family { Filter, Eq, Mod, Dyn, Dirt, Delay, Reverb } fam_;
  int p(std::string_view label) const { return params::param_index(spec_, label); }
  float val(int i, float fallback) const { return i < 0 ? fallback : v(i); }
  void filter(float* l, float* r, int n, const Ctx& c);
  void eq(float* l, float* r, int n);
  void mod(float* l, float* r, int n, const Ctx& c);
  void dyn(float* l, float* r, int n, const Ctx& c);
  void dirt(float* l, float* r, int n);
  void delay(float* l, float* r, int n, const Ctx& c);
  void reverb(float* l, float* r, int n);
  void analog(float* l, float* r, int n, const Ctx& c);
  void spring(float* l, float* r, int n);
  void minty(float* l, float* r, int n);
  std::array<Svf, 8> svf_{};
  float key_ = 60;  // KEYTRK: the note the filter is following
  std::array<Delay, 2> dl_{};
  std::array<OnePole, 6> op_{};
  std::array<float, 16> st_{};  // per-family state
  std::array<float, 24> ap_{};  // phaser allpass states, 12 per channel
  Follower fol_, fol2_;
  Fdn fdn_;
  std::array<Bucket, 2> buckets_{};
  std::unique_ptr<Springs> springs_;  // only SPRING has them
  std::unique_ptr<Minty> minty_;      // and only MINTY this
  Rng rng_{55};
  double phase_ = 0;
  // For the picture: peak in and out over the last ~0.75 s (4 periods per slot),
  // the clock, and one live value per family (filter Hz, gate level, gain change).
  std::array<float, 64> hist_in_{}, hist_out_{};
  int hist_pos_ = 0, hist_sub_ = 0, shift_pos_ = 0;
  std::array<float, 16> shift_hist_{};
  float peak_in_ = 0, peak_out_ = 0, live_ = 0;
  double beat_ = 0;
  float spb_ = 22050;
};

}  // namespace magpie::dsp
