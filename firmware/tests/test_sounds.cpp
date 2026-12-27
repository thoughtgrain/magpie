// Presets, instruments from files, and what shapes a note.
#include "rig.hpp"

// TOUCH: how hard, how long and how it's leaned on each change the sound, on every engine
// that has it; at 0 nothing does.
TEST(touch) {
  struct Take { std::vector<float> l, r; };
  auto play = [](std::string_view id, int note, float vel, double hold_s, float press, double secs, const std::function<void(dsp::Device&)>& setup = {}) {
    auto d = dsp::make_device(id);
    if (setup) setup(*d);
    Take t;
    dsp::Ctx c;
    d->note_on(note, vel);
    bool down = true;
    for (int b = 0; b * dsp::kBlock < secs * dsp::kSr; ++b) {
      std::array<float, dsp::kBlock> l{}, r{};
      if (down) d->pressure(note, press);
      if (down && b * dsp::kBlock >= hold_s * dsp::kSr) { d->note_off(note); down = false; }
      d->process(l.data(), r.data(), dsp::kBlock, c);
      t.l.insert(t.l.end(), l.begin(), l.end()); t.r.insert(t.r.end(), r.begin(), r.end());
    }
    return t;
  };
  auto rms = [](const std::vector<float>& v, double a, double b) {
    double e = 0; size_t n = 0;
    for (size_t i = static_cast<size_t>(a * dsp::kSr); i < std::min(v.size(), static_cast<size_t>(b * dsp::kSr)); ++i, ++n) e += static_cast<double>(v[i]) * v[i];
    return n ? std::sqrt(e / static_cast<double>(n)) : 0.0;
  };
  auto rough = [&](const std::vector<float>& v, double a, double b) {  // how bright: change from sample to sample, over level
    std::vector<float> dv(v.size());
    for (size_t i = 1; i < v.size(); ++i) dv[i] = v[i] - v[i - 1];
    return rms(dv, a, b) / std::max(1e-9, rms(v, a, b));
  };
  auto sane = [](const Take& t) { float pk = 0; bool ok = true; for (size_t i = 0; i < t.l.size(); ++i) { ok &= std::isfinite(t.l[i]) && std::isfinite(t.r[i]); pk = std::max({pk, std::fabs(t.l[i]), std::fabs(t.r[i])}); } return ok && pk < 1.6f; };
  auto into = [](int k) { return [k](dsp::Device& d) { d.touch_set(dsp::kInto, dsp::pick_at(k, dsp::kIntoCount)); d.touch_set(dsp::kHold, 0.8f); d.touch_set(dsp::kTime, 0.35f); }; };
  for (const char* id : {"lattice", "wavetable", "swarm"}) {
    const auto tap = play(id, 0, 0.8f, 0.05, 0, 3, into(dsp::kIntoPad)), held = play(id, 0, 0.8f, 2.5, 0, 3, into(dsp::kIntoPad));
    CHECK(sane(tap) && sane(held));
    CHECK(rms(held.l, 1.8, 2.4) > 4 * rms(tap.l, 1.8, 2.4));   // held, it's still there and full
    std::vector<float> side(held.l.size());
    for (size_t i = 0; i < side.size(); ++i) side[i] = held.l[i] - held.r[i];
    CHECK(rms(side, 1.8, 2.4) > 0.1 * rms(held.l, 1.8, 2.4));  // and wide
    CHECK(rms(side, 0.0, 0.1) < 0.05 * rms(held.l, 0.0, 0.1)); // but not from the start
    // force: harder is brighter, beyond being louder
    CHECK(rough(play(id, 0, 1.0f, 0.4, 0, 0.5).l, 0.02, 0.2) > rough(play(id, 0, 0.25f, 0.4, 0, 0.5).l, 0.02, 0.2));
    // every destination does something of its own, and leaning gets there without waiting
    for (int k = 0; k < dsp::kIntoCount; ++k) {
      const auto a = play(id, 0, 0.8f, 2.5, 0, 2.6, into(k));
      const auto off = play(id, 0, 0.8f, 2.5, 0, 2.6, [&](dsp::Device& d) { into(k)(d); d.touch_set(dsp::kHold, 0); });
      CHECK(sane(a));
      double diff = 0;
      for (size_t i = 60000; i < 100000; ++i) diff += std::fabs(static_cast<double>(a.l[i] - off.l[i]));
      CHECK(diff / 40000 > 0.002);
      const auto p = play(id, 0, 0.8f, 0.5, 1, 0.6, [&](dsp::Device& d) { into(k)(d); d.touch_set(dsp::kTime, 1); d.touch_set(dsp::kPress, 1); });
      const auto np = play(id, 0, 0.8f, 0.5, 0, 0.6, [&](dsp::Device& d) { into(k)(d); d.touch_set(dsp::kTime, 1); d.touch_set(dsp::kPress, 1); });
      diff = 0;
      for (size_t i = 8000; i < 20000; ++i) diff += std::fabs(static_cast<double>(p.l[i] - np.l[i]));
      CHECK(diff / 12000 > 0.002);
    }
    CHECK(rough(play(id, 0, 0.8f, 2.5, 0, 2.6, into(dsp::kIntoBright)).l, 1.5, 2.4) > rough(play(id, 0, 0.8f, 2.5, 0, 2.6, into(dsp::kIntoDark)).l, 1.5, 2.4));
  }
  {  // drums: a held cowbell and kick are damped, a held snare rolls, a released one rings as before
    auto cow = [](dsp::Device& d) { auto& s = static_cast<dsp::Strike&>(d); s.select(7); d.set(1, 1.0f / 3.0f); d.set(params::param_index(d.spec(), "DECAY"), params::to_norm(d.spec().params[params::param_index(d.spec(), "DECAY")], 500)); };
    const auto rings = play("strike", 7, 0.8f, 0.03, 0, 1, cow), damped = play("strike", 7, 0.8f, 0.9, 0.3f, 1, cow);
    CHECK(rms(damped.l, 0.25, 0.5) < 0.15 * rms(rings.l, 0.25, 0.5));
    CHECK(rms(damped.l, 0, 0.05) > 0.8 * rms(rings.l, 0, 0.05));  // the hit itself is the same
    const auto hit = play("strike", 1, 0.8f, 0.03, 0, 1.5), roll = play("strike", 1, 0.8f, 1.4, 0.7f, 1.5);
    CHECK(rms(roll.l, 0.8, 1.3) > 5 * rms(hit.l, 0.8, 1.3));
    CHECK(sane(roll));
    for (int v = 0; v < 8; ++v)
      for (int k = 0; k < dsp::kDrumIntoCount; ++k) {
        const auto t = play("strike", v, 1.0f, 1.0, 1, 1.2, [&](dsp::Device& d) { static_cast<dsp::Strike&>(d).select(v); d.touch_set(dsp::kInto, dsp::pick_at(k, dsp::kDrumIntoCount)); });
        CHECK(sane(t));
      }
    CHECK(rough(play("strike", 2, 1, 0.03, 0, 0.4).l, 0, 0.1) > rough(play("strike", 2, 0.2f, 0.03, 0, 0.4).l, 0, 0.1));
    // INTO is each drum's own
    dsp::Strike s;
    s.select(0); s.touch_set(dsp::kInto, dsp::pick_at(dsp::kDrumRoll, dsp::kDrumIntoCount));
    CHECK(s.held_kind(0, 0) == dsp::Strike::Held::Roll && s.held_kind(7, 1) == dsp::Strike::Held::Damp);
  }
  {  // on the panel: B1 from SOUND's first page is TOUCH; its knobs, undo and saving
    Rig r;
    r.send(tap(Button::B2));
    auto m = r.app.model();
    CHECK(m.view == "TOUCH" && m.rows[0][0].label == "INTO" && m.rows[1][2].label == "AFTER");
    r.send({0xB0, 17, 0}); r.send({0xB0, 17, 127}); r.send({0xB0, 17, 20});
    { auto g = r.e.lock(); CHECK(std::fabs(r.e.track(0).source()->touch[dsp::kHold] - 20.0f / 127) < 0.01f); }
    r.send(join({down(Button::Shift), tap(Button::Minus), up(Button::Shift)}));
    { auto g = r.e.lock(); CHECK(std::fabs(r.e.track(0).source()->touch[dsp::kHold] - 0.75f) < 0.01f); }
    auto g = r.e.lock();
    r.e.track(0).source()->touch[dsp::kHold] = 0.31f;
    static_cast<dsp::Strike*>(r.e.track(0).source())->select(3);
    r.e.track(0).source()->touch_set(dsp::kInto, 0.9f);
    std::string err;
    g.unlock(); CHECK(files::save_project(r.e, "touch-test", &err)); g.lock();
    engine::Engine e2;
    CHECK(files::load_project(e2, "touch-test", &err));
    static_cast<dsp::Strike*>(e2.track(0).source())->select(3);
    CHECK(std::fabs(e2.track(0).source()->touch[dsp::kHold] - 0.31f) < 1e-4f && std::fabs(e2.track(0).source()->touch_get(dsp::kInto) - 0.9f) < 1e-4f);
  }
}

// A second sound that comes in when a note is held or leaned on, while the first stays.
TEST(second_sound) {
  const Classic four;
  std::vector<float> l(dsp::kBlock), r(dsp::kBlock);
  auto secs = [&](engine::Engine& e, double t) { float pk = 0; for (int k = 0; k < t * 44100 / dsp::kBlock; ++k) { e.render(l.data(), r.data(), nullptr, nullptr, dsp::kBlock); for (float x : l) pk = std::max(pk, std::fabs(x)); } return pk; };
  auto in = [](engine::Engine& e, int t) { int n = 0; for (auto& j : e.track(t).joining) n += j.on && j.in; return n; };
  std::string err;
  HeapEngine h; auto& e = *h;
  {
    auto g = e.lock();
    CHECK(!e.set_second(1, "swarm"));                    // nothing on the track yet
    e.replace(1, 0, "lattice"); two_left(e, 1); e.keep_scene();
    const size_t n = e.track(1).lane.size();
    e.track(1).mods[0].targets[0] = {2, 0, 0.5f};
    CHECK(!e.set_second(0, "swarm") && e.track(0).source()->id() == "strike" && !e.track(0).second());  // drums play alone
    CHECK(!e.set_second(1, "strike") && !e.set_second(1, "echo") && e.set_second(1, "swarm"));
    CHECK(e.track(1).lane.size() == n + 1 && e.track(1).second() && e.track(1).second()->id() == "swarm" && e.track(1).mods[0].targets[0].pos == 3);
    CHECK(!e.move(1, 1, 1) && !e.move(1, 2, -1));        // it stays beside the first
    CHECK(e.add(1, "chorus", 1) && e.track(1).lane[2]->id() == "chorus" && e.add(1, "flanger") && !e.has_room(1) && !e.add(1, "phaser") && e.remove(1, static_cast<int>(e.track(1).lane.size()) - 1));  // and takes no effect's place
    e.track(1).source()->set(params::param_index(e.track(1).source()->spec(), "TUNING"), 0.5f);
    e.track(1).second()->join = {dsp::pick_at(dsp::kByHold, 3), 0.3f, 0.8f, 1.0f, 0};
    e.track(0).pattern = engine::Pattern{};
    e.note_on(1, 4, 0.9f);
  }
  secs(e, 0.1);
  { auto g = e.lock(); CHECK(in(e, 1) == 0); e.note_off(1, 4); }
  secs(e, 1.0);
  { auto g = e.lock(); CHECK(in(e, 1) == 0 && e.track(1).join_gain == 0); e.note_on(1, 4, 0.9f); }  // a tap never brings it in
  secs(e, 1.0);
  { auto g = e.lock(); CHECK(in(e, 1) == 1 && e.track(1).join_gain > 0.8f && e.track(1).first_gain > 0.999f);
    CHECK(e.track(1).second()->tuning() == e.track(1).source()->tuning());
    e.track(1).second()->join[dsp::kJoinFirst] = 0.0f; }
  secs(e, 0.6);
  { auto g = e.lock(); CHECK(e.track(1).first_gain < 0.2f); e.note_off(1, 4); CHECK(in(e, 1) == 0); }
  secs(e, 0.6);
  { auto g = e.lock(); CHECK(e.track(1).first_gain > 0.95f);
    e.track(1).second()->join[dsp::kJoinFirst] = 1; e.track(1).second()->join[dsp::kJoinBy] = dsp::pick_at(dsp::kByLean, 3); e.note_on(1, 2, 0.9f); }
  secs(e, 1.0);
  { auto g = e.lock(); CHECK(in(e, 1) == 0); e.pressure(1, 2, 0.8f); }                             // only leaning does it now
  secs(e, 0.3);
  { auto g = e.lock(); CHECK(in(e, 1) == 1 && e.track(1).join_gain > 0.5f); e.note_off(1, 2);
    // steps do the same: a short one is a tap, a long one brings it in, and a drawn lean too
    e.track(1).second()->join[dsp::kJoinBy] = dsp::pick_at(dsp::kByEither, 3);
    auto& p = e.track(1).pattern;
    p = engine::Pattern{}; p.rows[0][0].on = true; p.rows[0][0].gate = 1; e.play(); }
  secs(e, 1.5);
  { auto g = e.lock(); bool any = false; for (auto& j : e.track(1).joining) any |= j.in && j.on; CHECK(!any);
    e.stop(); e.track(1).pattern.rows[0][0].gate = 10; e.play(); }
  secs(e, 0.9);
  { auto g = e.lock(); CHECK(in(e, 1) == 1); e.stop(); CHECK(in(e, 1) == 0);
    // saved, and each scene has its own, even twice the same engine
    e.store_scene(1);
    CHECK(e.set_second(1, "lattice") && e.track(1).second()->join[dsp::kJoinLevel] > 0.79f);
    e.track(1).source()->set(1, 0.1f); e.track(1).second()->set(1, 0.9f);
    e.cue_scene(0); CHECK(e.track(1).second()->id() == "swarm");
    e.cue_scene(1); CHECK(e.track(1).second()->id() == "lattice" && std::fabs(e.track(1).source()->get(1) - 0.1f) < 1e-4f && std::fabs(e.track(1).second()->get(1) - 0.9f) < 1e-4f);
    CHECK(e.made_late == 0); }
    CHECK(files::save_project(e, "second", &err));
  { HeapEngine hb; auto& b = *hb; auto g = b.lock();
    CHECK(files::load_project(b, "second", &err) && b.track(1).second() && b.track(1).second()->id() == "lattice");
    CHECK(std::fabs(b.track(1).second()->join[dsp::kJoinLevel] - 0.8f) < 1e-3f && std::fabs(b.track(1).second()->get(1) - 0.9f) < 1e-3f);
    b.cue_scene(0); CHECK(b.track(1).second() && b.track(1).second()->id() == "swarm" && b.made_late == 0);
    CHECK(b.set_second(1, "") && !b.track(1).second() && b.track(1).mods[0].targets[0].pos == 2 + 1);   // the chorus is still in front of it
    CHECK(b.set_second(1, "sampler") && b.replace(1, 0, "stream") && !b.track(1).second()); }
  // each kind makes a sound, and stays finite and under full scale
  Rig rg;
  { auto g = rg.e.lock(); rg.e.replace(1, 0, "lattice"); rg.e.track(0).pattern = engine::Pattern{}; }
  rg.send(tap(Button::PadBank));
  rg.send(tap(Button::B2)); rg.send(tap(Button::B2));
  CHECK(rg.app.model().view == "2ND" && rg.app.model().rows[0][0].value == "OFF");
  for (int kind = 1; kind < 6; ++kind) {
    rg.send({0xB0, 16, 0}); rg.send({0xB0, 16, 127}); rg.send({0xB0, 16, static_cast<uint8_t>(kind * 21 + 10)});
    const auto m = rg.app.model();
    CHECK(m.rows[0][0].value != "OFF" && m.rows[1][1].value == "STAYS");
    { auto g = rg.e.lock(); CHECK(rg.e.track(1).second() != nullptr); rg.e.note_on(1, 0, 0.8f); }
    secs(rg.e, 0.9);
    { auto g = rg.e.lock(); rg.e.pressure(1, 0, 0.9f); CHECK(in(rg.e, 1) == 1); rg.e.track(1).source()->kill(); }
    const float pk = secs(rg.e, 0.8);
    CHECK(pk > 0.01f && pk < 1.0f);
    { auto g = rg.e.lock(); rg.e.note_off(1, 0); }
  }
  rg.send(tap(Button::SampleSelect));
  CHECK(rg.app.model().b[1] == "TO: 2ND");
}

TEST(lean) {
  const Classic four;
  std::vector<float> l(dsp::kBlock), r(dsp::kBlock);
  float bright = 0;
  auto secs = [&](engine::Engine& e, double t) {  // loudness, and how bright it was
    double sum = 0, diff = 0; float prev = 0; int n = 0;
    for (int k = 0; k < t * 44100 / dsp::kBlock; ++k) { e.render(l.data(), r.data(), nullptr, nullptr, dsp::kBlock); for (float x : l) { sum += x * x; diff += (x - prev) * (x - prev); prev = x; ++n; } }
    bright = static_cast<float>(std::sqrt(diff / std::max(1e-12, sum)));
    return static_cast<float>(std::sqrt(sum / std::max(1, n)));
  };
  std::string err;
  auto fresh = [&](engine::Engine& e, const char* id) { e.replace(0, 0, id); e.track(0).pattern = engine::Pattern{}; e.main_comp = 0; e.track(0).source()->touch.fill(0); };
  {  // the filter: shut at rest, open under the finger, and shut again
    HeapEngine h; auto& e = *h;
    { auto g = e.lock(); fresh(e, "wavetable"); e.note_on(0, 12, 0.9f); }
    secs(e, 0.4); secs(e, 0.3); const float open = bright;
    { auto g = e.lock(); CHECK(e.set_lean(0, engine::kLeanFilter, 0.8f)); }
    secs(e, 0.4); secs(e, 0.3); const float shut = bright;
    { auto g = e.lock(); e.pressure(0, 12, 1); }
    secs(e, 0.4); secs(e, 0.3); const float leaned = bright;
    { auto g = e.lock(); e.pressure(0, 12, 0); }
    secs(e, 1.0); secs(e, 0.3);
    CHECK(shut < open * 0.6f && leaned > open * 0.9f && bright < open * 0.6f);
    { auto g = e.lock(); e.set_lean(0, engine::kLeanFilter, -0.8f); }
    secs(e, 0.4); secs(e, 0.3); CHECK(bright > open * 0.9f);
    { auto g = e.lock(); e.pressure(0, 12, 1); } secs(e, 0.4); secs(e, 0.3); CHECK(bright < open * 0.6f);
    { auto g = e.lock(); CHECK(e.track(0).lean_now > 0.95f); e.note_off(0, 12); } secs(e, 2); { auto g = e.lock(); CHECK(e.track(0).lean_now < 0.01f); }
  }
  {  // the echo: nothing in until I lean, and it rings on after I let go
    HeapEngine h; auto& e = *h;
    size_t p = 0;
    { auto g = e.lock(); fresh(e, "lattice"); for (size_t i = 0; i < e.track(0).lane.size(); ++i) if (e.track(0).lane[i]->id() == "echo") p = i;
      e.track(0).source()->set(6, 0.1f);
      CHECK(e.track(0).bypass[p] && e.set_lean(0, engine::kLeanEcho, 1.0f) && !e.track(0).bypass[p]);
      CHECK(e.track(0).lane[p]->get(0) > 0.5f && e.track(0).lane[p]->get(2) < 0.01f); }
    auto stab = [&](float press) { { auto g = e.lock(); e.note_on(0, 0, 0.9f); e.pressure(0, 0, press); } secs(e, 0.25); { auto g = e.lock(); e.note_off(0, 0); } secs(e, 0.35); return secs(e, 0.8); };
    const float dry = stab(0), wet = stab(1);
    CHECK(wet > 0.003f && dry < wet * 0.05f);
    { auto g = e.lock(); CHECK(e.set_lean(0, engine::kLeanReverb, 0.5f)); CHECK(e.track(0).lane[p]->get(2) > 0.5f);
      e.set_lean(0, engine::kLeanEcho, 0); CHECK(!e.track(0).bypass[p] && e.track(0).lane[p]->get(0) < 0.01f);
      e.set_lean(0, engine::kLeanReverb, 0.01f); CHECK(e.track(0).bypass[p] && e.track(0).lean[engine::kLeanReverb] == 0); }  // back as it was found
  }
  {  // drive, grains and the send
    HeapEngine h; auto& e = *h;
    auto g = e.lock(); fresh(e, "lattice");
    CHECK(e.set_lean(0, engine::kLeanDrive, 1) && e.set_lean(0, engine::kLeanGrains, 1) && e.set_lean(0, engine::kLeanSend, 0.5f));
    CHECK(e.track(0).mix.send[1] > 0.6f);
    e.note_on(0, 0, 0.9f);
    g.unlock(); secs(e, 0.2); g.lock();
    CHECK(e.track(0).send_was[1] < 1e-4f);
    for (auto& d : e.track(0).lane) if (d->id() == "drive") CHECK(d->value(params::param_index(d->spec(), "WET")) < 0.5f);
    e.pressure(0, 0, 1);
    g.unlock(); secs(e, 0.4); g.lock();
    CHECK(std::fabs(e.track(0).send_was[1] - 0.35f) < 0.03f);
    for (auto& d : e.track(0).lane) if (d->id() == "drive") CHECK(d->value(params::param_index(d->spec(), "WET")) > 90);
    e.set_lean(0, engine::kLeanSend, 0); CHECK(e.track(0).mix.send[1] == 0);
  }
  {  // any setting, the mixer strip, by holding instead, from steps; saved, and each scene its own
    HeapEngine h; auto& e = *h;
    { auto g = e.lock(); fresh(e, "lattice");
      auto& m = e.track(0).mods[engine::kLeanMod];
      CHECK(m.type == engine::Modulator::Lean && !m.bipolar);
      m.targets[0] = {engine::kMixPos, engine::kMixLevel, -0.5f}; m.targets[1] = {1, 2, 0.4f};
      two_left(e, 0); e.add(0, "chorus", 1); e.set_second(0, "swarm"); CHECK(m.targets[0].pos == engine::kMixPos && m.targets[1].pos == 3);
      e.set_second(0, ""); e.remove(0, 1); CHECK(m.targets[0].pos == engine::kMixPos && m.targets[1].pos == 1);
      m.shape = engine::kLeanHold; m.rate = 2; m.curve = 2;
      e.set_lean(0, engine::kLeanFilter, 0.6f);
      auto& st = e.track(0).pattern.rows[0][0]; st.on = true; st.gate = 10; st.lean = 100; st.lean_shape = 1;
      e.note_on(0, 0, 1); e.pressure(0, 0, 1); }
    secs(e, 0.1); { auto g = e.lock(); CHECK(e.track(0).lean_now < 0.05f); }     // held only now, and pressing doesn't count
    secs(e, 0.6); { auto g = e.lock(); CHECK(e.track(0).lean_now > 0.9f && std::fabs(e.track(0).mix_mod[engine::kMixLevel] + 0.5f) < 0.06f); e.note_off(0, 0); }
    secs(e, 1);
    { auto g = e.lock(); e.track(0).mods[engine::kLeanMod].shape = engine::kLeanPress; e.play(); }
    secs(e, 0.9); { auto g = e.lock(); CHECK(e.track(0).lean_now > 0.1f); e.stop(); }
    secs(e, 1); { auto g = e.lock(); CHECK(e.track(0).lean_now < 0.01f);
      e.store_scene(1); e.set_lean(0, engine::kLeanFilter, 0); e.track(0).mods[engine::kLeanMod].targets[0] = {};
      e.cue_scene(0); CHECK(std::fabs(e.track(0).lean[engine::kLeanFilter] - 0.6f) < 1e-4f && e.track(0).mods[engine::kLeanMod].targets[0].pos == engine::kMixPos);
      e.cue_scene(1); CHECK(e.track(0).lean[engine::kLeanFilter] == 0); }
      CHECK(files::save_project(e, "lean", &err));
    HeapEngine hb; auto& b = *hb; auto g = b.lock();
    b.track(0).lean[2] = 0.4f;
    CHECK(files::load_project(b, "lean", &err) && b.track(0).lean[2] == 0);
    b.cue_scene(0);
    const auto& m = b.track(0).mods[engine::kLeanMod];
    CHECK(std::fabs(b.track(0).lean[engine::kLeanFilter] - 0.6f) < 1e-3f && m.type == engine::Modulator::Lean && m.curve == 2 && m.rate == 2 && m.targets[0].pos == engine::kMixPos && std::fabs(m.targets[0].amount + 0.5f) < 1e-3f);
  }
  {  // a finger the arp plays for, and one on a slice, lean too, and let go
    HeapEngine h; auto& e = *h;
    { auto g = e.lock(); fresh(e, "lattice"); e.track(0).arp.on = true; e.track(0).arp.octaves = 3; e.track(0).arp.mode = 0; e.note_on(0, 0, 1); e.pressure(0, 0, 0.8f); }
    secs(e, 0.6); { auto g = e.lock(); CHECK(e.track(0).lean_now > 0.6f); e.note_off(0, 0); }
    secs(e, 1.2); { auto g = e.lock(); CHECK(e.track(0).lean_now < 0.02f); e.track(0).arp.on = false; e.replace(0, 0, "looper"); e.pressure(0, 3, 1); }
    secs(e, 0.3); { auto g = e.lock(); CHECK(e.track(0).lean_now > 0.8f); e.finger_up(0, 3); }
    secs(e, 1); { auto g = e.lock(); CHECK(e.track(0).lean_now < 0.02f); }
  }
  // on the panel
  Rig rg;
  auto knob = [&](int k, int v) { rg.send({0xB0, static_cast<uint8_t>(16 + k), 64}); rg.send({0xB0, static_cast<uint8_t>(16 + k), static_cast<uint8_t>(v)}); };
  { auto g = rg.e.lock(); rg.e.replace(0, 0, "lattice"); rg.e.track(0).pattern = engine::Pattern{}; }
  for (int i = 0; i < 3; ++i) rg.send(tap(Button::B2));
  CHECK(rg.app.model().view == "LEAN" && rg.app.model().rows[0][1].label == "ECHO" && rg.app.model().rows[1][2].label.rfind("TO ", 0) == 0);
  knob(1, 120);
  { auto g = rg.e.lock(); CHECK(rg.e.track(0).lean[engine::kLeanEcho] > 0.8f); }
  CHECK(rg.app.overlay() == "LEANING SENDS TO THE ECHO" && rg.app.model().items[0].rfind("ECHO +", 0) == 0);
  const auto undo = join({down(Button::Shift), tap(Button::Minus), up(Button::Shift)});
  rg.send(undo);
  { auto g = rg.e.lock(); CHECK(rg.e.track(0).lean[engine::kLeanEcho] == 0); for (size_t i = 0; i < rg.e.track(0).lane.size(); ++i) if (rg.e.track(0).lane[i]->id() == "echo") CHECK(rg.e.track(0).bypass[i]); }
  rg.send(tap(Button::KnobFx));
  rg.send(down(Button::B2));
  rg.send({0xB0, 100, 0x7F});                           // one back from △ is LEAN
  rg.send({0xB0, 16, 30}); rg.send({0xB0, 16, 70});
  rg.send(up(Button::B2));
  { auto g = rg.e.lock(); CHECK(rg.e.track(0).mods[engine::kLeanMod].targets[0].pos >= 1); }
  rg.send(tap(Button::B2));
  CHECK(rg.app.model().device == "MOD LEAN · PRESSURE" && rg.app.model().rows[0][0].value == "PRESS");
  rg.send(tap(Button::B2)); rg.send(tap(Button::Mute));
  rg.send(down(Button::B2)); rg.send({0xB0, 18, 60}); rg.send({0xB0, 18, 100}); rg.send(up(Button::B2));
  { auto g = rg.e.lock(); bool mixed = false; for (auto& tg : rg.e.track(0).mods[engine::kLeanMod].targets) mixed |= tg.pos == engine::kMixPos && tg.param == engine::kMixFilter; CHECK(mixed && !rg.e.track(0).mix.solo); }
  CHECK(rg.app.model().page == "1/5");  // letting go after mapping doesn't turn the page
  rg.send(tap(Button::B2)); CHECK(rg.app.model().page == "2/5");
}

// Presets: every factory one loads whole, sounds, and isn't another one again.
TEST(presets) {
  std::filesystem::remove_all(files::presets_dir());  // from the last time this ran
  auto& lib = magpie::modules::Library::get();
  lib.scan_presets(files::presets_dir());
  std::vector<float> l(dsp::kBlock), r(dsp::kBlock);
  for (const char* engine : {"strike", "lattice", "wavetable", "swarm", "sampler", "stretch", "stream", "looper", "phasebend.syn", "slicer", "shuffle", "mosaic", "crumbs"}) {
    const bool pieces = dsp::cuts_samples(engine);
    const auto all = lib.presets(engine);
    CHECK(all.size() >= 20);
    if (pieces || dsp::make_device(engine)->has_touch()) for (const auto* p : all) CHECK(!p->kind.empty());  // every instrument sound says what it's for
    std::vector<std::array<float, 6>> prints;
    std::vector<std::vector<float>> takes;
    for (size_t i = 0; i < all.size(); ++i) {
      Rig rg;
      { auto g = rg.e.lock(); rg.e.replace(0, 0, engine); rg.e.track(0).pattern = engine::Pattern{}; }
      rg.send(join({down(Button::Shift), tap(Button::B3), up(Button::Shift)}));
      CHECK(rg.app.model().b[2] == "SAVE");
      for (size_t k = 0; k <= i; ++k) rg.send({0xB0, 100, 0x01});
      CHECK(rg.app.model().b[2] == "KEEP");
      // every line of it says something this engine understands
      { auto g = rg.e.lock();
        auto* d = rg.e.track(0).source();
        for (const auto& x : all[i]->settings) if (x.part == 0) {
          const auto& ps = d->spec().params[params::param_index(d->spec(), x.label)];
          bool ok = !ps.names;
          for (int k = 0; k < ps.count; ++k) ok |= x.value == ps.names[k];
          if (!ok) std::printf("%s %s: %s %s\n", engine, all[i]->name.c_str(), x.label.c_str(), x.value.c_str());
          CHECK(ok);
        } else if (x.part >= 1 && x.part <= 8 && x.label == "MODEL") {
          bool ok = false;
          const auto& vm = params::kStrikeVoices[x.part - 1];
          for (int k = 0; k < vm.count; ++k) ok |= x.value == vm.models[k];
          std::string file = x.value;
          for (auto& ch : file) ch = (char)std::tolower((unsigned char)ch);
          ok |= file.ends_with(".drm") && modules::Library::get().drum(file) != nullptr;  // or a drum file that is really there
          if (!ok) std::printf("%s drum %d: %s\n", all[i]->name.c_str(), x.part, x.value.c_str());
          CHECK(ok);
        } }
      if (std::string_view(engine) == "looper") continue;
      // eight drums, or a low and a high note held a while
      std::array<float, 6> print{};
      std::vector<float> heard;
      float peak = 0;
      if (std::string_view(engine) == "stream") { auto g = rg.e.lock(); rg.e.play(); }
      for (int k = 0; k < (std::string_view(engine) == "stream" ? 1900 : 900); ++k) {
        if (k % 100 == 0) { auto g = rg.e.lock(); const bool dr = std::string_view(engine) == "strike"; const int base = std::string_view(engine) == "sampler" ? 60 : 0; if (std::string_view(engine) == "shuffle") { if (k == 0) rg.e.note_on(0, dsp::Shuffle::kTheLoop, 0.9f); } else if (pieces) { if (k < 800) { const int by = std::string_view(engine) == "mosaic" ? 2 : 1; rg.e.note_off(0, (k / 100 - 1) * by); rg.e.note_on(0, k / 100 * by, 0.9f); } else rg.e.note_off(0, 7 * (std::string_view(engine) == "mosaic" ? 2 : 1)); } else if (dr) { if (k < 800) rg.e.note_on(0, k / 100, 0.9f); } else if (k == 0) { rg.e.note_on(0, base, 0.9f); if (std::string_view(engine) == "stretch") rg.e.track(0).source()->action(3, true, 1); } else if (k == 300) rg.e.note_on(0, base + 7, 0.6f); else if (k == 600) { rg.e.note_off(0, base); rg.e.note_off(0, base + 7); } }
        rg.e.render(l.data(), r.data(), nullptr, nullptr, dsp::kBlock);
        float prev = 0;
        for (size_t q = 0; q < l.size(); q += 16) heard.push_back(l[q]);
        for (float x : l) { peak = std::max(peak, std::fabs(x)); const auto part = static_cast<size_t>(k / 300 % 3); print[part] += x * x; print[part + 3] += (x - prev) * (x - prev); prev = x; }
      }
      const bool sound = peak > 0.01f && peak < 1.0f;
      if (!sound) std::printf("%s %s: peak %.3f\n", engine, all[i]->name.c_str(), static_cast<double>(peak));
      CHECK(sound);
      bool twin = false;
      const std::string_view kind = engine;
      if (kind == "stream" || kind == "stretch" || pieces) {  // the same file every time: only the very same audio counts as a twin
        const bool recording_only = all[i]->name == "LAYER ON TOP" || all[i]->name == "FADING MEMORY" || all[i]->name == "TWO BAR LOOP" || all[i]->name == "FOUR BARS";  // SOS is about the next take, and the test file is two bars long
        for (const auto& h : takes) { double diff = 0, sum = 1e-9; for (size_t k = 0; k < h.size(); ++k) { diff += (h[k] - heard[k]) * (h[k] - heard[k]); sum += h[k] * h[k]; } twin |= diff < sum * 0.001 && !recording_only; }
        takes.push_back(heard);
      } else for (const auto& p : prints) { float d = 0; for (size_t k = 0; k < 6; ++k) d += std::fabs(std::log((print[k] + 1e-4f) / (p[k] + 1e-4f))); twin |= d < 0.08f; }
      if (twin) std::printf("%s %s sounds like another one\n", engine, all[i]->name.c_str());
      CHECK(!twin);
      prints.push_back(print);
    }
  }
  // back, keep, undo, and saving your own
  Rig rg;
  { auto g = rg.e.lock(); rg.e.replace(0, 0, "lattice"); rg.e.track(0).source()->set(8, 0.5f); rg.e.track(0).source()->set(1, 0.123f); }
  const auto presets = join({down(Button::Shift), tap(Button::B3), up(Button::Shift)});
  rg.send(presets); while (rg.app.model().items[static_cast<size_t>(rg.app.model().index)] != "KALIMBA + GLITCH") rg.send({0xB0, 100, 0x01});
  { auto g = rg.e.lock(); CHECK(rg.e.track(0).second() && std::fabs(rg.e.track(0).source()->get(8) - 0.5f) < 1e-4f); }  // KALIMBA + GLITCH, in my own tuning
  rg.send(tap(Button::B1));
  { auto g = rg.e.lock(); CHECK(!rg.e.track(0).second() && std::fabs(rg.e.track(0).source()->get(1) - 0.123f) < 1e-4f); }
  rg.send(presets); while (rg.app.model().items[static_cast<size_t>(rg.app.model().index)] != "KALIMBA + GLITCH") rg.send({0xB0, 100, 0x01}); rg.send(tap(Button::EncoderPush));
  { auto g = rg.e.lock(); CHECK(rg.e.track(0).second()); rg.e.set_lean(0, 1, 0.8f); rg.e.track(0).source()->set(5, 0.777f); }
  rg.send(presets); rg.send(tap(Button::EncoderPush)); rg.send(tap(Button::B3));  // it asks for a name, with one suggested
  CHECK(rg.app.overlay().rfind("SAVED LATTICE-", 0) == 0);
  rg.send(join({down(Button::Shift), tap(Button::Minus), up(Button::Shift)}));
  { auto g = rg.e.lock(); CHECK(!rg.e.track(0).second() && std::fabs(rg.e.track(0).source()->get(1) - 0.123f) < 1e-4f); }
  rg.send(presets);
  CHECK(rg.app.model().notes[1] == "YOURS");
  rg.send({0xB0, 100, 0x01});
  { auto g = rg.e.lock(); CHECK(rg.e.track(0).second() && std::fabs(rg.e.track(0).lean[1] - 0.8f) < 0.01f && std::fabs(rg.e.track(0).source()->get(5) - 0.777f) < 0.005f); }
}

TEST(envelopes) {
  dsp::Ctx c;
  auto put = [](dsp::Device& d, const char* label, float real) { const int i = params::param_index(d.spec(), label); CHECK(i >= 0); if (i >= 0) d.set(i, params::to_norm(d.spec().params[i], real)); };
  modules::Library::get().add("envown.syn", "name OWN\nknob PULL 0 to 100 start 50\nout = sine(note) * envelope(5, 100, 60, 100) * (1 + pull * 0)\n");
  modules::Library::get().add("envnone.syn", "name NONE\nout = sine(note)\n");
  for (const std::string id : {"lattice", "wavetable", "swarm", "envnone.syn", "envown.syn", "sampler"}) {
    auto fresh = [&](int kind) {
      auto d = dsp::make_device(id);
      CHECK(d != nullptr);
      if (id == "sampler") {
        auto smp = std::make_shared<dsp::Sample>();
        for (int i = 0; i < 44100 * 8; ++i) { smp->l.push_back(0.5f * std::sin(static_cast<float>(i) * 0.05f)); smp->r.push_back(smp->l.back()); }
        d->set_sample(smp);
      }
      d->touch = {};
      if (id != "envown.syn") { put(*d, "ATTACK", 5); put(*d, "DECAY", 100); put(*d, "SUSTAIN", 60); put(*d, "RELEASE", 100); }
      if (id == "lattice") put(*d, "APX", 0);  // no repeats to measure
      put(*d, "ENVELOPE", static_cast<float>(kind));
      d->note_on(id == "sampler" ? 60 : 12, 1.0f);
      return d;
    };
    const int note = id == "sampler" ? 60 : 12;
    dsp::Device::Shape s;
    CHECK(fresh(3)->envelope(&s)); CHECK(s.kind == 3);  // LOOP
    {  // ADSR stays while it's held, and goes when it isn't
      auto d = fresh(dsp::Env::Adsr); rms_of(*d, 340, c);
      const float held = rms_of(*d, 100, c); d->note_off(note); rms_of(*d, 500, c);
      CHECK(held > 0.01f); CHECK(rms_of(*d, 50, c) < held * 0.02f);
    }
    {  // PLUCK dies away though it's held
      auto d = fresh(dsp::Env::Pluck); const float start = rms_of(*d, 20, c); rms_of(*d, 600, c);
      const float left = rms_of(*d, 50, c); CHECK(left < start * 0.02f); if (left >= start * 0.02f) std::printf("%s: %f of %f\n", id.c_str(), static_cast<double>(left), static_cast<double>(start));
    }
    {  // 1 SHOT: let go at once or held, it plays the same
      auto a = fresh(dsp::Env::OneShot), b = fresh(dsp::Env::OneShot);
      a->process(std::vector<float>(128).data(), std::vector<float>(128).data(), 128, c); b->process(std::vector<float>(128).data(), std::vector<float>(128).data(), 128, c);
      a->note_off(note);
      const float tap = rms_of(*a, 60, c), hold = rms_of(*b, 60, c);
      CHECK(tap > 0.01f); CHECK(std::fabs(tap - hold) < 0.15f * hold);
      rms_of(*b, 900, c); CHECK(rms_of(*b, 50, c) < hold * 0.02f);  // and ends by itself
      auto k = fresh(dsp::Env::OneShot); rms_of(*k, 5, c); k->all_off(); rms_of(*k, 500, c); CHECK(rms_of(*k, 20, c) < hold * 0.02f);  // STOP twice still stops it
    }
    {  // ASR stays at full; DRUM and BELL end by themselves, and letting go changes nothing
      auto d = fresh(dsp::Env::Asr); rms_of(*d, 340, c); dsp::Device::Shape n; d->envelope(&n); CHECK(n.now > 0.99f);
      d->note_off(note); rms_of(*d, 500, c); CHECK(rms_of(*d, 20, c) < 0.002f);
      for (int k : {dsp::Env::Drum, dsp::Env::Bell}) {
        auto a = fresh(k), b = fresh(k);
        const float start = rms_of(*a, 5, c); rms_of(*b, 5, c); a->note_off(note);
        const float x = rms_of(*a, 60, c), y = rms_of(*b, 60, c);
        CHECK(x > 0.005f); CHECK(std::fabs(x - y) < 0.15f * y);
        rms_of(*b, 900, c); CHECK(rms_of(*b, 50, c) < start * 0.02f);
      }
    }
    {  // SWELL starts quieter than ADSR does with the same ATTACK
      if (id != "envown.syn") {
        auto a = fresh(dsp::Env::Adsr), b = fresh(dsp::Env::Swell);
        put(*a, "ATTACK", 400); put(*b, "ATTACK", 400);
        a->all_off(); b->all_off(); rms_of(*a, 700, c); rms_of(*b, 700, c);
        a->note_on(note, 1); b->note_on(note, 1);
        CHECK(rms_of(*b, 50, c) < rms_of(*a, 50, c) * 0.75f);
      }
    }
    {  // LOOP keeps rising again while it's held, and stops when it isn't
      auto d = fresh(dsp::Env::Loop);
      float lo = 1e9f, hi = 0;
      rms_of(*d, 340, c);
      for (int k = 0; k < 60; ++k) { rms_of(*d, 3, c); dsp::Device::Shape n; d->envelope(&n); lo = std::min(lo, n.now); hi = std::max(hi, n.now); }
      CHECK(hi > 0.9f); CHECK(lo < 0.75f);
      d->note_off(note); rms_of(*d, 700, c); CHECK(rms_of(*d, 20, c) < 0.002f);
    }
    for (int kind = 0; kind < dsp::Env::kKinds; ++kind) {  // the picture is a picture of it
      auto d = fresh(kind); dsp::Visual v; d->envelope_visual(v);
      CHECK(v.kind == dsp::Visual::Kind::Envelope);
      float top = 0; for (float x : v.a) { CHECK(std::isfinite(x) && x >= 0 && x <= 1.001f); top = std::max(top, x); }
      CHECK(top > 0.5f); CHECK(v.a[63] < 0.12f);
    }
  }
  {  // extremes stay finite
    for (int kind = 0; kind < dsp::Env::kKinds; ++kind) for (float a : {0.0f, 5000.0f}) for (float x : {1.0f, 10000.0f}) for (float su : {0.0f, 1.0f}) for (float cv : {-1.0f, 0.0f, 1.0f}) {
      float out[64], off = 0;
      const float secs = dsp::env_curve(kind, a, x, su, x, cv, out, 64, &off);
      CHECK(std::isfinite(secs) && secs > 0);
      for (float o : out) CHECK(std::isfinite(o) && o >= 0 && o <= 1.001f);
    }
  }
  {  // the page: same six places on every engine, four back from the first, in the MENU too
    Rig r;
    for (const char* id : {"lattice", "wavetable", "swarm"}) {
      { auto g = r.e.lock(); r.e.replace(0, 0, id); }
      r.send(tap(Button::Sample)); r.send(tap(Button::Sample));
      for (int i = 0; i < 4; ++i) r.send(tap(Button::B2));
      auto m = r.app.model();
      CHECK(m.view == "ENVELOPE"); CHECK(m.rows[0][0].label == "ENVELOPE"); CHECK(m.rows[0][1].label == "ATTACK"); CHECK(m.rows[0][2].label == "DECAY");
      float hi = 0, lo = 0; for (float x : m.dv.wave) hi = std::max(hi, x); for (float x : m.dv.under) lo = std::min(lo, x);
      CHECK(std::max(hi, -lo) > 0.99f && hi > 0.2f && lo < -0.2f);  // the sound is behind it
      CHECK(m.rows[1][0].label == "SUSTAIN"); CHECK(m.rows[1][1].label == "RELEASE");
      { auto g = r.e.lock(); auto* s = r.e.track(0).source(); s->set(params::param_index(s->spec(), "ENVELOPE"), 4.0f / 7); }
      CHECK(r.app.model().rows[1][0].value == "—");  // PLUCK has no sustain
      r.send(tap(Button::B2)); CHECK(r.app.model().view == "EQ"); r.send(tap(Button::B2)); CHECK(r.app.model().view == "TOUCH"); r.send(tap(Button::B1)); CHECK(r.app.model().page[0] == '1');
      { auto g = r.e.lock(); auto* s = r.e.track(0).source(); s->set(params::param_index(s->spec(), "ENVELOPE"), 0.0f); }
    }
  }
}

// An EQ on every sound, one for each drum: a page, and settings like any other.
TEST(sound_eq) {
  for (const auto& d : params::kDevices) {
    if (d.kind != params::DeviceKind::Source || std::string_view(d.id) == "empty") continue;
    auto dev = dsp::make_device(d.id);
    CHECK(dev->has_eq() && d.count <= params::kMaxParams);
  }
  auto dev = dsp::make_device("lattice");
  auto set = [&](const char* k, float x) { const int i = params::param_index(dev->spec(), k); dev->set(i, params::to_norm(dev->spec().params[i], x)); };
  auto at = [&](float hz) { return through(hz, [&](float* l, float* r) { dev->tone(l, r, dsp::kBlock); }); };
  {  // flat: not a bit is different
    std::array<float, dsp::kBlock> l{}, r{}; for (size_t s = 0; s < l.size(); ++s) l[s] = r[s] = 0.3f * std::sin(static_cast<float>(s) * 0.1f);
    const auto was = l; dev->tone(l.data(), r.data(), dsp::kBlock); CHECK(l == was);
  }
  set("EQ LOW", 9); CHECK(std::fabs(at(40) - 9) < 1.2f && std::fabs(at(3000)) < 0.5f);
  set("EQ LOW", 0); set("EQ MID", -8); set("MID HZ", 2000); CHECK(std::fabs(at(2000) + 8) < 0.7f && std::fabs(at(100)) < 0.6f);
  set("EQ MID", 0); set("EQ HIGH", 6); CHECK(std::fabs(at(14000) - 6) < 1.2f);
  set("EQ HIGH", 0); set("LOW CUT", 400); CHECK(at(60) < -25 && std::fabs(at(2000)) < 0.5f);
  set("LOW CUT", 20); set("HIGH CUT", 2000); CHECK(at(12000) < -25 && std::fabs(at(200)) < 0.5f);
  CHECK(dev->text(params::param_index(dev->spec(), "LOW CUT")) == "OFF");
  // STRIKE: cutting the lows out of the kick leaves the tom alone
  auto kit = [&](int drum, bool cut) {
    dsp::Strike st; const int i = params::param_index(st.spec(), "LOW CUT"); st.select(0); if (cut) st.set(i, 1);
    st.select(2); CHECK(st.get(i) == 0.0f);  // it's the kick's
    dsp::Ctx c; double e = 0; st.note_on(drum, 1); for (int b = 0; b < 80; ++b) { std::array<float, dsp::kBlock> l{}, r{}; st.process(l.data(), r.data(), dsp::kBlock, c); for (float x : l) e += static_cast<double>(x * x); } return e;
  };
  CHECK(kit(0, true) < kit(0, false) * 0.2); CHECK(std::fabs(kit(2, true) / kit(2, false) - 1) < 1e-6);
  // on the panel: the page, a step's own, and through a save, with each drum's kept apart
  Rig r; r.app.start(); for (int k = 0; k < 8 && r.app.model().view != "EQ"; ++k) r.send(tap(Button::B2)); auto m = r.app.model();
  CHECK(m.view == "EQ" && m.device == "STRIKE BD" && m.rows[0][0].label == "EQ LOW" && m.rows[1][0].value == "OFF" && m.dv.kind == dsp::Visual::Kind::Eq);
  for (int v = 64; v <= 110; v += 2) r.send({0xB0, 16, static_cast<uint8_t>(v)});
  CHECK(r.app.model().rows[0][0].value[0] == '+'); const std::string bd = r.app.model().rows[0][0].value;
  r.send(pad(2)); m = r.app.model(); CHECK(m.device == "STRIKE SD" && m.rows[0][0].value == "+0");
  { auto g = r.e.lock(); auto* st = dynamic_cast<dsp::Strike*>(r.e.track(0).source()); st->select(0); }
  std::string err; CHECK(files::save_project(r.e, "eq-try", &err));
  engine::Engine b; CHECK(files::load_project(b, "eq-try", &err));
  auto* st = dynamic_cast<dsp::Strike*>(b.track(0).source()); const int low = params::param_index(st->spec(), "EQ LOW");
  st->select(0); CHECK(st->text(low) == bd); st->select(1); CHECK(st->text(low) == "+0");
  // one from before there was an EQ comes back flat, scenes too
  const std::string path = files::projects_dir() + "/eq-try/project.txt"; std::string t = files::load_text(path); CHECK(!t.empty());
  std::istringstream in(t); std::ostringstream old; std::string ln;
  while (std::getline(in, ln)) {
    if (ln == "magpie 4") ln = "magpie 3";
    std::istringstream w(ln); std::vector<std::string> v; for (std::string x; w >> x;) v.push_back(x);
    if (v.empty() || v[0] == "tone") { if (v.empty()) old << "\n"; continue; }
    if (v[0] == "sdev") v.erase(v.begin() + 2 + 24, v.begin() + 2 + 30);
    if (v[0] == "drums") v.resize(1 + 64);
    if (v[0] == "device" && v[1] == "strike") v.resize(3 + 16);
    for (size_t k = 0; k < v.size(); ++k) old << (k ? " " : "") << v[k];
    old << "\n";
  }
  CHECK(files::save_text(path, old.str())); engine::Engine c; CHECK(files::load_project(c, "eq-try", &err));
  auto* s2 = dynamic_cast<dsp::Strike*>(c.track(0).source()); for (int d = 0; d < 8; ++d) { s2->select(d); CHECK(s2->text(low) == "+0" && s2->text(low + 5) == "OFF"); }
  for (int k = 0; k < engine::kScenes; ++k) if (c.scene(k).stored) for (const auto& sd : c.scene(k).devices[0]) if (sd.id == "strike") for (size_t q = 64; q < sd.s.drums.size(); q += 6) CHECK(std::fabs(sd.s.drums[q] - 0.5f) < 0.01f);
}

// Any BASS, on an empty track, without knowing which engine makes one.
TEST(kinds) {
  for (const char* kind : {"KITS", "BASSS", "LEADS", "PADS", "KEYS", "PLUCKS", "MALLETS", "BREAKS", "TEXTURES"}) {
    Rig r; { auto g = r.e.lock(); r.e.replace(1, 0, "empty"); r.e.track(1).pattern = engine::Pattern{}; } r.app.start(); r.send(tap(Button::PadBank)); r.send(pad(1));
    const auto m = r.app.model(); const std::string want = std::string(kind) == "BASSS" ? "BASSES" : kind;
    const auto it = std::find(m.items.begin(), m.items.end(), want); CHECK(it != m.items.end()); if (it == m.items.end()) continue;
    for (int n = 0; n < 200 && r.app.model().index != it - m.items.begin(); ++n) r.send({0xB0, 100, static_cast<uint8_t>(r.app.model().index < it - m.items.begin() ? 1 : 127)});
    r.send(tap(Button::EncoderPush)); const auto l = r.app.model(); CHECK(l.items.size() >= 8 && l.index == 0 && l.b[2] == "KEEP");
    auto id = [&] { auto g = r.e.lock(); return std::string(r.e.track(1).source()->id()); };
    CHECK(id() != "empty");  // heard already
    for (size_t k = 1; k < l.items.size(); ++k) { r.send({0xB0, 100, 1}, 60); const auto n = r.app.model(); const auto* sp = params::find(id()); CHECK(sp && n.notes[k] == sp->name); }
    r.send(tap(Button::B1)); CHECK(id() == "empty" && r.app.model().view == "SOUND");
    r.send(pad(1)); for (int n = 0; n < 200 && r.app.model().index != it - m.items.begin(); ++n) r.send({0xB0, 100, static_cast<uint8_t>(r.app.model().index < it - m.items.begin() ? 1 : 127)});
    r.send(tap(Button::EncoderPush)); r.send(tap(Button::EncoderPush)); CHECK(id() != "empty" && r.app.model().vis != screen::Model::Vis::List && r.app.overlay().find("SEQ: STEPS") != std::string::npos);
  }
}

// PHASE BEND's odd half: what a CZ does that a plain sweep doesn't. Its knobs came after people had saved songs with it.
TEST(phase_bend) {
  auto& lib = magpie::modules::Library::get();
  const auto play = [](dsp::Device& d, double secs, float bpm = 120) {
    std::vector<float> out, l(dsp::kBlock), r(dsp::kBlock); dsp::Ctx c; c.bpm = bpm;
    for (int k = 0; k < static_cast<int>(secs * dsp::kSr / dsp::kBlock); ++k) { std::fill(l.begin(), l.end(), 0.0f); r = l; d.process(l.data(), r.data(), dsp::kBlock, c); out.insert(out.end(), l.begin(), l.end()); }
    return out;
  };
  const auto set = [](dsp::Device& d, const char* label, float real) { const auto& sp = d.spec(); const int i = params::param_index(sp, label); CHECK(i >= 0); d.set(i, params::to_norm(sp.params[i], real)); };
  const auto tone = [](const std::vector<float>& x, float hz, size_t from, size_t n) { double a = 0, b = 0; for (size_t i = 0; i < n; ++i) { const double w = 6.283185307 * static_cast<double>(hz) * static_cast<double>(i) / 44100.0, h = 0.5 - 0.5 * std::cos(6.283185307 * static_cast<double>(i) / static_cast<double>(n)); a += static_cast<double>(x[from + i]) * h * std::cos(w); b += static_cast<double>(x[from + i]) * h * std::sin(w); } return std::hypot(a, b) / static_cast<double>(n); };

  {  // what LATER is for: everything an old song saved is where it was, and what it never heard of is off
    const auto d = lib.make("phasebend.syn"); const auto& sp = d->spec();
    CHECK(params::param_index(sp, "OCTAVE") == 10 && params::param_index(sp, "LEVEL") == 13 && params::param_index(sp, "ATTACK") == 14 && params::param_index(sp, "EQ LOW") == 19);
    CHECK(params::param_index(sp, "THEN") == 25 && sp.count == params::kMaxParams);
    for (const char* k : {"THEN", "WAVE 2", "MOD", "BOUNCE", "ZAP"}) { const int i = params::param_index(sp, k); CHECK(params::default_norm(sp.params[i]) == 0 && sp.params[i].slot >= params::kLaterPage); }
    Rig r; { auto g = r.e.lock(); r.e.replace(0, 0, "phasebend.syn"); } r.app.start();  // on a page of their own
    bool seen = false; for (int k = 0; k < 6 && !seen; ++k) { const auto m = r.app.model(); seen = m.rows[0][0].label == "THEN" && m.rows[1][1].label == "ZAP"; if (!seen) r.send(tap(Button::B1)); } CHECK(seen);
  }
  for (const char* k : {"THEN", "WAVE 2", "MOD", "BOUNCE"}) {  // every choice sounds, and none is too loud
    const auto n = params::find("phasebend.syn")->params[params::param_index(*params::find("phasebend.syn"), k)].count;
    for (int v = 0; v < n; ++v) for (int note : {-24, 0, 24}) { const auto d = lib.make("phasebend.syn"); set(*d, k, static_cast<float>(v)); set(*d, "BLEND", 100); d->note_on(note, 1); const auto x = play(*d, 0.5); float pk = 0; for (float y : x) pk = std::max(pk, std::fabs(y)); CHECK(pk > 0.05f && pk < 1.0f); }
  }
  {  // RING: two plain tones go in, 131 Hz and a fifth above, and their sum and difference come out instead
    const auto d = lib.make("phasebend.syn"); set(*d, "BEND", 0); set(*d, "BLEND", 100); set(*d, "OTHER", 7); set(*d, "DETUNE", 0);
    const float one = 130.8128f, two = one * std::exp2(7.0f / 12.0f);
    d->note_on(0, 1); const auto plain = play(*d, 1.2); d->kill(); set(*d, "MOD", 1); d->note_on(0, 1); const auto ring = play(*d, 1.2);
    CHECK(tone(plain, one, 8820, 35280) > 20 * tone(plain, two - one, 8820, 35280));
    CHECK(tone(ring, two - one, 8820, 35280) > 20 * tone(ring, one, 8820, 35280) && tone(ring, two + one, 8820, 35280) > 20 * tone(ring, two, 8820, 35280));
  }
  {  // BOUNCE: at 120 an eighth is a quarter of a second. It has closed just before each one, and opened just after
    const auto d = lib.make("phasebend.syn"); set(*d, "BOUNCE", 2); set(*d, "STAYS", 0); set(*d, "BLEND", 0); set(*d, "SWEEP", 3000); set(*d, "BEND", 90); d->note_on(12, 1);
    const auto x = play(*d, 1.2); const auto bright = [&](double at) { double hi = 0; for (int h = 5; h < 12; ++h) hi += tone(x, 261.6256f * static_cast<float>(h), static_cast<size_t>(at * 44100), 1764); return hi; };
    for (int k = 1; k < 4; ++k) CHECK(bright(0.25 * k + 0.025) > 4 * bright(0.25 * k - 0.05));
  }
  {  // what isn't chosen isn't worked out, and what is comes out as if nothing else were there
    const std::vector<std::string> only = {"out = saw(note)", "out = square(note, 30)", "a = ramp(note)\nout = sin(a * 6.28)"};
    for (size_t k = 0; k < only.size(); ++k) {
      CHECK(lib.add("some.syn", "choice W one, two, three\na = ramp(note)\nout = pick(w, saw(note), square(note, 30), sin(a * 6.28))").module && lib.add("just.syn", only[k]).module);
      const auto a = lib.make("some.syn"), b = lib.make("just.syn"); a->set(0, static_cast<float>(k) / 2); a->note_on(0, 1); b->note_on(0, 1);
      const auto x = play(*a, 0.3), y = play(*b, 0.3); float far = 0; for (size_t i = 0; i < x.size(); ++i) far = std::max(far, std::fabs(x[i] - y[i])); CHECK(far < 1e-4f);
    }
  }
  { const auto& e = lib.add("bad.syn", "knob A 0 to 1\nlater\nknob B 0 to 1\nlater\nout = a + b"); CHECK(!e.module && e.problem.line == 4); }
}

// Synths and effects from files: what they can say, what they sound like, and every mistake
// answered with the line it's on.
TEST(modules) {
  using magpie::modules::Library;
  auto& lib = Library::get();
  std::string err;
  std::vector<float> l(dsp::kBlock), r(dsp::kBlock);
  auto wrong = [&](const char* file, const char* text, int line, const char* says) {
    const auto& e = lib.add(file, text);
    const bool ok = !e.module && !e.preset && e.problem.line == line && e.problem.text.find(says) != std::string::npos;
    if (!ok) std::printf("  %s: line %d: %s (wanted %d: %s)\n", file, e.problem.line, e.problem.text.c_str(), line, says);
    CHECK(ok);
  };
  wrong("bad.syn", "out = sawtooth(note)", 1, "DID YOU MEAN SAW?");
  wrong("bad.syn", "# hello\n\nout = sine(note", 3, "HAS NO )");
  wrong("bad.syn", "wave = sine(note)", 0, "OUT =");
  wrong("bad.syn", "out = sine(nite)", 1, "DID YOU MEAN NOTE?");
  wrong("bad.syn", "knob TONE 0 100\nout = sine(note)", 1, "KNOB TONE 0 TO 100");
  wrong("bad.syn", "knob TONE 100 to 0\nout = sine(note)", 1, "BIGGER");
  wrong("bad.syn", "knob TONE 0 to 100\nknob TONE 0 to 5\nout = sine(note)", 2, "TWO KNOBS");
  wrong("bad.syn", "out = 2note", 1, "PUT A *");
  wrong("bad.syn", "out = lowpass(sine(note))", 1, "LOWPASS(SOUND, HZ, RESONANCE)");
  wrong("bad.syn", "out = sine(note) sine(note)", 1, "DIDN'T EXPECT");
  wrong("bad.syn", "out = in", 1, "A SYNTH HAS NO INPUT");
  wrong("bad.syn", "note = 5\nout = 1", 1, "GIVEN TO YOU");
  wrong("bad.syn", "voises 4\nout = sine(note)", 1, "DID YOU MEAN VOICES?");
  wrong("bad.syn", "out = 1 +", 1, "STOPS TOO SOON");
  wrong("bad.efx", "out = in * note", 1, "AN EFFECT HAS NO NOTES");
  wrong("bad.efx", "out = in * envelope(1,2,3,4)", 1, "ENVELOPE IS FOR SYNTHS");
  wrong("bad.efx", "left = in", 0, "NO RIGHT");
  wrong("averylongname1.syn", "out = sine(note)", 0, "TOO LONG");
  wrong("bad.syn", "from PIANO\nset X 1", 1, "NO ENGINE");
  wrong("bad.syn", "from LATTICE\nset WOBBLE 1", 2, "HAS NO WOBBLE");
  {  // nothing a file can say breaks the audio: rubbish, and extremes
    const char* pieces[] = {"note", "hit", "sine(", "saw(", ")", "+", "*", "/", "1e9", "0", "x", "(", ",", "delay(x,", "lowpass(", "=", "out", "\n", "-", "^", "if(", "press", "noise()", "envelope(0,0,0,0)", "glitch(x,99)", " ", "#", "knob A 0 to 1\n", "99999999999"};
    dsp::Rng rng(5);
    for (int k = 0; k < 4000; ++k) {
      std::string t = "out = ";
      for (int n = 0; n < 1 + static_cast<int>(rng.next() % 14); ++n) t += pieces[rng.next() % std::size(pieces)];
      magpie::modules::Problem p;
      auto m = magpie::modules::compile("fuzz.syn", t, &p);
      CHECK(m || !p.text.empty());
    }
    for (const char* t : {"out = 1 / 0", "x = x * 3 + 1\nout = x", "out = 1e30 * 1e30 * sine(note)", "out = delay(noise(), -5, 500)", "out = lowpass(noise(), 0/0 - 1e30, 9999)", "out = sine(1e38) ^ 99", "out = pick(1e30, 1, 2, 3) * hold(noise(), -9)", "out = fold(1e20 * noise()) + crush(noise(), -99)", "out = smooth(1e30*1e30, 0) + envelope(-1,-1,-1,-1)"}) {
      const auto& e = lib.add("wild.syn", t);
      CHECK(e.module);
      auto d = dsp::make_device("wild.syn");
      bool fine = d != nullptr;
      if (d) d->note_on(0, 1);
      for (int k = 0; d && k < 400; ++k) { l.assign(l.size(), 0); r = l; dsp::Ctx c; d->process(l.data(), r.data(), dsp::kBlock, c); for (float x : l) fine &= std::isfinite(x) && std::fabs(x) <= 12; }
      if (!fine) std::printf("  %s\n", t);
      CHECK(fine);
    }
  }
  auto tone = [&](dsp::Device& d, int blocks) {  // zero crossings a second, and loudness
    int cross = 0; float prev = 0; double sum = 0;
    for (int k = 0; k < blocks; ++k) { l.assign(l.size(), 0); r = l; dsp::Ctx c; d.process(l.data(), r.data(), dsp::kBlock, c); for (float x : l) { cross += prev <= 0 && x > 0; prev = x; sum += x * x; } }
    return std::pair{static_cast<double>(cross) * 44100 / (blocks * dsp::kBlock), std::sqrt(sum / (blocks * dsp::kBlock))};
  };
  {  // a synth: in tune, shaped, answering its knobs, and quiet when it's over
    const auto& e = lib.add("First.syn", "name MY FIRST\nabout a soft lead\nvoices 4\nknob TONE 200 to 8000 start 1000 hz\nchoice SHAPE saw, square\nwave = pick(shape, saw(note), square(note))\nshape_of_note = envelope(5, 200, 70, 100)\nout = lowpass(wave, tone * (1 + press)) * shape_of_note * hit\n");
    CHECK(e.module && e.file == "first.syn" && std::string(e.module->spec.name) == "MY FIRST");
    CHECK(params::find("first.syn") && engine::Engine::can_join("first.syn"));
    auto d = dsp::make_device("first.syn");
    CHECK(d && d->count() == 12 && d->label(5) == "ENVELOPE" && d->has_eq() && d->label(0) == "TONE" && d->text(1) == "SAW" && d->label(2) == "TUNING" && d->tuning() == 0);
    d->note_on(9, 1);                                    // A
    tone(*d, 20);
    const auto a = tone(*d, 300);
    CHECK(std::fabs(a.first - 220) < 2 && a.second > 0.02);
    d->set(0, 0); const auto dull = tone(*d, 200); CHECK(dull.second < a.second);
    d->note_off(9); tone(*d, 300); CHECK(tone(*d, 50).second < 1e-5);
    CHECK(d->id() == "first.syn");
  }
  {  // feedback a sample at a time: a one-pole filter written by hand is the same as one
    lib.add("byhand.efx", "knob MIX 0 to 100 start 100\nkeep = keep + (in - keep) * 0.1\nout = keep\n");
    auto d = dsp::make_device("byhand.efx");
    CHECK(d);
    dsp::Rng rng(3); float z = 0; bool same = true;
    for (int k = 0; k < 20; ++k) { for (size_t i = 0; i < l.size(); ++i) l[i] = r[i] = rng.bi() * 0.5f; auto in = l; dsp::Ctx c; d->process(l.data(), r.data(), dsp::kBlock, c); for (size_t i = 0; i < l.size(); ++i) { z += (in[i] - z) * 0.1f; same &= std::fabs(l[i] - z) < 1e-4f; } }
    CHECK(same);
  }
  {  // an effect: MIX at 0 is the sound as it was; an echo comes back when it should; left and right
    lib.add("echo1.efx", "knob TIME 0.05 to 1 start 0.1 seconds\nout = in + delay(in, time, 0)");
    auto e2 = lib.add("echo1.efx", "knob LATER 0.05 to 1 start 0.1 seconds\nout = in + delay(in, later, 0)");
    CHECK(e2.module);
    auto d = dsp::make_device("echo1.efx");
    int at = -1, n = 0;
    for (int k = 0; k < 60; ++k) { l.assign(l.size(), 0); r = l; if (k == 0) l[0] = r[0] = 1; dsp::Ctx c; d->process(l.data(), r.data(), dsp::kBlock, c); for (float x : l) { if (n > 10 && std::fabs(x) > 0.5f && at < 0) at = n; ++n; } }
    CHECK(std::abs(at - 4410) <= 2);
    d->set(1, 0);
    l.assign(l.size(), 0.3f); r = l; dsp::Ctx c; d->process(l.data(), r.data(), dsp::kBlock, c); CHECK(std::fabs(l[50] - 0.3f) < 1e-5f);
    CHECK(lib.add("swap.efx", "was = left\nleft = right\nright = was").module);
    auto s = dsp::make_device("swap.efx");
    l.assign(l.size(), 0.2f); r.assign(r.size(), -0.4f); s->process(l.data(), r.data(), dsp::kBlock, c); CHECK(std::fabs(l[5] + 0.4f) < 1e-5f && std::fabs(r[5] - 0.2f) < 1e-5f);
  }
  {  // on the panel, in scenes, with projects, and as a second sound
    std::filesystem::create_directories(files::modules_dir());
    { std::ofstream f(files::modules_dir() + "/Bubbles.SYN"); f << "knob POP 0 to 100 start 30\nout = sine(note * (1 + envelope(0, 20 + pop, 0, 50))) * envelope(0, 300, 0, 100)\n"; }
    { std::ofstream f(files::modules_dir() + "/shaky.efx"); f << "\xEF\xBB\xBFknob SPEED 0.1 to 20 start 5 hz\r\nout = in * (1 + sine(speed)) / 2\r\n"; }
    { std::ofstream f(files::modules_dir() + "/oops.syn"); f << "out = sine(note)\nout = out * hitt\n"; }
    { std::ofstream f(files::modules_dir() + "/kalim.syn"); f << "from LATTICE\nname MY KALIMBA\nset MODEL PLUCK\n"; }
    Rig rg;
    rg.app.start();
    auto to = [&](const char* item) { for (int k = 0; k < 60; ++k) { const auto m = rg.app.model(); if (m.index < static_cast<int>(m.items.size()) && m.items[static_cast<size_t>(m.index)] == item) return true; rg.send({0xB0, 100, 0x01}); } return false; };
    rg.send(tap(Button::B3));
    CHECK(to("OOPS.SYN"));
    rg.send(tap(Button::EncoderPush));
    CHECK(rg.app.overlay().find("LINE 2: I DON'T KNOW HITT") == 0 && rg.app.model().vis == magpie::screen::Model::Vis::List);
    rg.send(tap(Button::B1)); rg.send(tap(Button::B3));
    CHECK(to("MY KALIMBA")); rg.send(tap(Button::EncoderPush));
    { auto g = rg.e.lock(); CHECK(rg.e.track(0).source()->id() == "lattice" && rg.e.track(0).source()->text(0) == "PLUCK"); }
    rg.send(tap(Button::B3)); CHECK(to("BUBBLES")); rg.send(tap(Button::EncoderPush));
    { auto g = rg.e.lock(); CHECK(rg.e.track(0).source()->id() == "bubbles.syn" && engine::Engine::sequenced(rg.e.track(0).source())); }
    CHECK(rg.app.model().device == "BUBBLES" && rg.app.model().rows[0][0].label == "POP");
    rg.send(pad(5));
    { auto g = rg.e.lock();
      two_left(rg.e, 0); CHECK(rg.e.add(0, "shaky.efx") && !rg.e.add(0, "shaky.efx"));
      rg.e.store_scene(1); rg.e.replace(0, 0, "swarm"); CHECK(rg.e.set_second(0, "bubbles.syn"));
      rg.e.cue_scene(0); CHECK(rg.e.track(0).source()->id() == "bubbles.syn" && rg.e.made_late == 0);
      rg.e.track(0).source()->set(0, 0.9f); }
      CHECK(files::save_project(rg.e, "files", &err));
    CHECK(std::filesystem::exists(files::projects_dir() + "/files/modules/bubbles.syn"));
    std::filesystem::remove(files::modules_dir() + "/Bubbles.SYN");
    lib.scan(files::modules_dir());
    HeapEngine hb; auto& b = *hb; auto g = b.lock();
    err.clear();
    CHECK(files::load_project(b, "files", &err) && err.empty() && b.track(0).source()->id() == "bubbles.syn" && std::fabs(b.track(0).source()->get(0) - 0.9f) < 1e-3f);
    b.cue_scene(1); CHECK(b.track(0).second() && b.track(0).second()->id() == "bubbles.syn");
    // a project that uses one nobody has
    { std::ifstream f(files::projects_dir() + "/files/project.txt"); std::stringstream t; t << f.rdbuf(); std::string x = t.str(); for (size_t i; (i = x.find("bubbles.syn")) != std::string::npos;) x.replace(i, 11, "nowhere.syn"); std::filesystem::create_directories(files::projects_dir() + "/lost"); std::ofstream o(files::projects_dir() + "/lost/project.txt"); o << x; }
    HeapEngine hc; auto& c2 = *hc; auto g2 = c2.lock();
    CHECK(files::load_project(c2, "lost", &err) && err.find("nowhere.syn") != std::string::npos && c2.track(0).source()->id() == "empty");
    c2.cue_scene(1); CHECK(c2.track(0).source()->id() == "swarm" || c2.track(0).source()->id() == "empty");
    std::filesystem::remove_all(files::modules_dir());
    lib.scan(files::modules_dir());
  }
  {  // how fast they are beside a built-in one, so DSP costs mean the same thing
    lib.add("speed.syn", "voices 8\na = sine(note + sine(note * 2) * 200)\nout = lowpass(a + saw(note * 1.01), 1200 + 800 * sine(3), 30) * envelope(5, 500, 60, 300)");
    auto time = [&](const char* id) { auto d = dsp::make_device(id); for (int n = 0; n < 8; ++n) d->note_on(n, 1); dsp::Ctx c; const auto t0 = std::chrono::steady_clock::now(); for (int k = 0; k < 300; ++k) { l.assign(l.size(), 0); r = l; d->process(l.data(), r.data(), dsp::kBlock, c); } return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(); };
    const double a = time("lattice"), b = time("speed.syn");
    std::printf("modules: speed.syn takes %.2fx LATTICE's time, and says %d%% to its 10%%\n", b / a, params::find("speed.syn")->cost);
  }
}

// The organ and its speaker, both from files.
TEST(organ) {
  auto play = [](const char* bars, float press, bool speaker, float speed) {
    HeapEngine h; auto& e = *h;
    { auto g = e.lock(); e.replace(0, 0, "tonewheel.syn"); auto* d = e.track(0).source(); CHECK(d->id() == "tonewheel.syn");
      for (int i = 0; i < 9; ++i) { const std::string label = "BAR" + std::to_string(i + 1); const int k = params::param_index(d->spec(), label); CHECK(k >= 0); d->set(k, static_cast<float>(bars[i] - '0') / 8); }
      for (const char* off : {"PLUCK", "CLICK", "SCAN", "GROWL"}) d->set(params::param_index(d->spec(), off), 0);
      if (speaker) { CHECK(e.add(0, "rotary.efx")); e.track(0).lane[1]->set(0, speed); }
      e.note_on(0, 0, 0.8f); e.pressure(0, 0, press); }
    std::vector<float> l(dsp::kBlock), r(dsp::kBlock), out; int wrong = 0;
    for (int k = 0; k < 3 * 44100 / dsp::kBlock; ++k) { e.render(l.data(), r.data(), nullptr, nullptr, dsp::kBlock); for (size_t i = 0; i < l.size(); ++i) { if (!std::isfinite(l[i]) || std::fabs(l[i]) > 1) ++wrong; out.push_back(l[i]); } }
    CHECK(!wrong);
    return out;
  };
  auto at = [](const std::vector<float>& x, double hz) { double a = 0, b = 0; const size_t from = 44100; for (size_t i = from; i < from + 44100; ++i) { a += x[i] * std::cos(6.283185307 * hz * static_cast<double>(i) / 44100); b += x[i] * std::sin(6.283185307 * hz * static_cast<double>(i) / 44100); } return std::hypot(a, b) / 22050; };
  const double c3 = 130.8128;
  const auto sub = play("800000000", 0, false, 0), top = play("000000008", 0, false, 0);
  CHECK(at(sub, c3 / 2) > 0.02 && at(sub, c3 * 8) < 0.002);  // each bar is its own wheel
  CHECK(at(top, c3 * 8) > 0.02 && at(top, c3 / 2) < 0.002);
  auto rms = [](const std::vector<float>& x) { double s = 0; for (size_t i = 44100; i < x.size(); ++i) s += static_cast<double>(x[i]) * x[i]; return std::sqrt(s / static_cast<double>(x.size() - 44100)); };
  CHECK(rms(play("888000000", 1, false, 0)) > 1.25 * rms(play("888000000", 0, false, 0)));  // leaning is the pedal
  auto wobble = [](const std::vector<float>& x) { std::vector<double> e; for (size_t i = 66150; i + 2018 < x.size(); i += 2018) { double s = 0; for (size_t k = 0; k < 2018; ++k) s += std::fabs(x[i + k]); e.push_back(s); } int turns = 0; double mean = 0; for (double v : e) mean += v / static_cast<double>(e.size()); for (size_t i = 1; i < e.size(); ++i) turns += (e[i] > mean) != (e[i - 1] > mean); return turns; };
  {  // a chord is only the chord: next to nothing that no key asked for
    HeapEngine h; auto& e = *h;
    { auto g = e.lock(); e.replace(0, 0, "tonewheel.syn"); auto* d = e.track(0).source(); for (const char* off : {"CLICK", "SCAN"}) d->set(params::param_index(d->spec(), off), 0); for (int n : {4, 9, 10, 14}) e.note_on(0, n, 0.8f); }
    std::vector<float> l(dsp::kBlock), r(dsp::kBlock), x;
    for (int k = 0; k < 3 * 44100 / dsp::kBlock; ++k) { e.render(l.data(), r.data(), nullptr, nullptr, dsp::kBlock); x.insert(x.end(), l.begin(), l.end()); }
    const double e4 = c3 * std::exp2(4 / 12.0), d5 = c3 * std::exp2(14 / 12.0);
    CHECK(at(x, e4) > 0.01 && at(x, d5) > 0.01);
    for (size_t i = 0; i < 44100; ++i) x[44100 + i] *= static_cast<float>(1 - std::cos(6.283185307 * static_cast<double>(i) / 44100));  // so the loud ones don't leak into the count
    for (double hz : {d5 - e4, 2 * d5 - e4, 2 * e4 + d5}) CHECK(at(x, hz) < 0.0002);
  }
  {  // two keys that need the same wheel share it, however long it's been turning
    modules::Library::get().add("wheels.syn", "name WHEELS\nout = wheel(if(hit > 0.5, note * 2, note)) * envelope(1, 1, 100, 10)\n");
    auto d = dsp::make_device("wheels.syn"); std::vector<float> l(dsp::kBlock), r(dsp::kBlock); dsp::Ctx c;
    for (int k = 0; k < 4000; ++k) d->process(l.data(), r.data(), dsp::kBlock, c);
    auto peak = [&](int blocks) { float p = 0; for (int k = 0; k < blocks; ++k) { std::fill(l.begin(), l.end(), 0.0f); std::fill(r.begin(), r.end(), 0.0f); d->process(l.data(), r.data(), dsp::kBlock, c); for (float v : l) p = std::max(p, std::fabs(v)); } return p; };
    d->note_on(12, 0.2f); peak(20); const float one = peak(60); d->note_on(0, 0.9f); peak(20); const float both = peak(60);
    CHECK(one > 0.05f && std::fabs(both - 2 * one) < 0.05f * one);
  }
  CHECK(wobble(play("008888888", 0, true, 1)) > wobble(play("008888888", 0, true, 0)) + 4);  // and the speaker goes faster at 100
}

// One drum of STRIKE's from a text file.
TEST(file_drums) {
  modules::Problem p;
  auto wrong = [&](const char* text, const char* says) { p = {}; const auto m = modules::compile("x.drm", text, &p); if (m || p.text.find(says) == std::string::npos) std::printf("  %s\n", p.text.c_str()); CHECK(!m && p.text.find(says) != std::string::npos); };
  wrong("name X\nout = sine(note)\n", "NOTE");
  wrong("name X\nknob A 0 to 1 start 0\nout = sine(200)\n", "KNOB");
  wrong("name X\nout = reverb(noise(), 1)\n", "EFFECT");
  wrong("name X\nset DECAY\nout = noise()\n", "");
  CHECK(modules::compile("x.drm", "name X\nset DECAY 200\nout = sine(200 * tune) * 0.001 ^ (age / decay)\n", &p));
  {  // decay is in seconds, like age: a drum from the docs rings for as long as DECAY says, and so does the brush that's built in
    CHECK(modules::Library::get().add("tock.drm", "name TOCK\nset DECAY 90\nring = 0.001 ^ (age / decay)\nout = sine(900 * tune) * ring * 0.4\n").module);
    for (const char* file : {"tock.drm", "swish.drm"}) {
      engine::Engine e; { auto g = e.lock(); for (auto& row : e.track(0).pattern.rows) for (auto& st : row) st.on = false; CHECK(e.replace(0, 0, "strike")); auto* st = dynamic_cast<dsp::Strike*>(e.track(0).source()); st->put_slot(3, modules::Library::get().drum(file)); st->fit(3); st->note_on(3, 0.9f); st->note_off(3); }
      std::vector<float> l(dsp::kBlock), r(dsp::kBlock); float top = 0, late = 0; for (int k = 0; k < 200; ++k) { e.render(l.data(), r.data(), nullptr, nullptr, dsp::kBlock); for (float x : l) { top = std::max(top, std::fabs(x)); if (k * dsp::kBlock > 44100 * 4 / 100 && k * dsp::kBlock < 44100 * 5 / 100) late = std::max(late, std::fabs(x)); } }
      CHECK(late > top * 0.01f && late > 0.002f);  // still there after 40 ms
    }
  }
  const auto shaker = modules::Library::get().drum("shaker.drm");
  CHECK(shaker && shaker->drum && !modules::Library::get().find("shaker.drm"));
  auto on = [](engine::Engine& e) { return dynamic_cast<dsp::Strike*>(e.track(0).source()); };
  auto loud = [](engine::Engine& e, int drum, std::vector<float>* keep = nullptr) {
    std::vector<float> l(dsp::kBlock), r(dsp::kBlock); float top = 0;
    { auto g = e.lock(); e.note_on(0, drum, 0.8f); }
    for (int k = 0; k < 200; ++k) { e.render(l.data(), r.data(), nullptr, nullptr, dsp::kBlock); for (float x : l) { CHECK(std::isfinite(x)); top = std::max(top, std::fabs(x)); } if (keep) keep->insert(keep->end(), l.begin(), l.end()); }
    { auto g = e.lock(); e.note_off(0, drum); }
    return top;
  };
  Rig r; r.app.start();
  { auto g = r.e.lock(); r.e.replace(0, 0, "strike"); r.e.track(0).pattern = engine::Pattern{}; CHECK(!on(r.e)->scripted(7)); on(r.e)->select(7); }
  // picked from the engine list, for the drum last played
  r.send(pad(8)); r.send(tap(Button::B3));
  auto m = r.app.model(); const auto it = std::find(m.items.begin(), m.items.end(), "SHAKER"); CHECK(it != m.items.end());
  for (int k = 0, by = static_cast<int>(it - m.items.begin()) - m.index; k < std::abs(by); ++k) r.send({0xB0, 100, static_cast<uint8_t>(by > 0 ? 1 : 127)});
  r.send(tap(Button::EncoderPush)); m = r.app.model();
  CHECK(on(r.e)->scripted(7) && !on(r.e)->scripted(6) && m.rows[0][1].value == "SHAKER" && m.rows[1][0].value == "130");
  std::vector<float> a, b; CHECK(loud(r.e, 7, &a) > 0.02f); CHECK(loud(r.e, 7, &b) > 0.02f && a != b);  // it plays, and never twice the same
  std::string err; const std::string id = "DRUMS"; CHECK(files::save_project(r.e, id, &err) && err.empty());
  { engine::Engine e; CHECK(files::load_project(e, id, &err) && err.empty()); CHECK(on(e) && on(e)->scripted(7) && !on(e)->scripted(0)); CHECK(loud(e, 7) > 0.02f); }
}

// BROWSE plays a file before it's loaded, lists of presets have kinds and favorites, and 16 LEVELS has FILTER.
TEST(hear_and_find) {
  const Classic four;
  const auto turn = [](Rig& r, int by) { for (int k = 0; k < std::abs(by); ++k) r.send({0xB0, 100, static_cast<uint8_t>(by > 0 ? 1 : 127)}, 20); };
  const auto sh = [](std::vector<uint8_t> v) { return join({down(Button::Shift), std::move(v), up(Button::Shift)}); };
  const auto loud = [](Rig& r, int blocks) { float pk = 0; std::array<float, 128> l{}, rr{}; for (int k = 0; k < blocks; ++k) { r.e.render(l.data(), rr.data(), nullptr, nullptr, 128); for (float x : l) pk = std::max(pk, std::fabs(x)); } return pk; };
  const std::string dir = files::samples_dir(), stars = files::presets_dir() + "/favorites.txt";
  std::filesystem::create_directories(dir);
  std::vector<std::string> made;
  for (const char* n : {"/AAA1.wav", "/AAA2.wav"}) {
    std::vector<float> x(n[4] == '1' ? 22050 : 44100 * 20);
    for (size_t i = 0; i < x.size(); ++i) x[i] = 0.5f * std::sin(static_cast<float>(i) * 0.05f);
    std::string err; CHECK(files::save_wav(dir + n, x, x, &err)); made.push_back(dir + n);
  }
  {
    Rig r; r.app.start(); { auto g = r.e.lock(); r.e.replace(0, 0, "sampler"); r.e.preview_level = 0.7f; }
    const auto* was = [&] { auto g = r.e.lock(); return r.e.track(0).source()->sample().get(); }();
    r.send(tap(Button::SampleSelect), 50);
    auto at = [&](const char* name) { for (int k = 0; k < 400 && r.app.model().items[static_cast<size_t>(r.app.model().index)] != name; ++k) turn(r, r.app.model().items[static_cast<size_t>(r.app.model().index)] < name ? 1 : -1); return r.app.model().items[static_cast<size_t>(r.app.model().index)] == name; };
    turn(r, 1); CHECK(at("AAA1.wav"));
    loud(r, 30);
    r.send({}, 60); { auto g = r.e.lock(); CHECK(!r.e.previewing()); }  // still moving: nothing's read yet
    r.send({}, 200); { auto g = r.e.lock(); CHECK(r.e.previewing()); }
    CHECK(loud(r, 20) > 0.25f && r.app.model().rows[0][0].label == "HEAR" && r.app.model().rows[0][1].value == "0.5 S");
    { auto g = r.e.lock(); CHECK(r.e.track(0).source()->sample().get() == was); }  // and the track has what it had
    loud(r, 400); { auto g = r.e.lock(); CHECK(!r.e.previewing()); }  // it ends by itself
    CHECK(at("AAA2.wav")); r.send({}, 300); { auto g = r.e.lock(); CHECK(r.e.previewing()); } CHECK(r.app.model().rows[0][1].value == "20.0 S");
    r.send(tap(Button::B1), 30); { auto g = r.e.lock(); CHECK(!r.e.previewing()); }  // leaving stops it
    loud(r, 40); CHECK(loud(r, 10) < 0.01f);
    // on the next beat while the song plays, and never in a recording
    r.send(tap(Button::Play), 30); loud(r, 20); r.send(tap(Button::SampleSelect), 30); turn(r, 1); at("AAA1.wav"); r.send({}, 300); { auto g = r.e.lock(); CHECK(r.e.previewing()); }
    r.send(tap(Button::Stop), 30);
    r.send({0xB0, 16, 100}); r.send({0xB0, 16, 0}); { auto g = r.e.lock(); CHECK(r.e.preview_level == 0); } CHECK(r.app.model().rows[0][0].value == "OFF");
    turn(r, 1); r.send({}, 300); { auto g = r.e.lock(); CHECK(!r.e.previewing()); }  // off
  }
  {
    std::filesystem::remove(stars);
    Rig r; r.app.start(); { auto g = r.e.lock(); r.e.replace(0, 0, "lattice"); }
    r.send(sh(tap(Button::B3)), 50);
    auto m = r.app.model(); const size_t all = m.items.size(); CHECK(m.device == "PRESETS" && m.b[1] == "KIND" && all > 20);
    r.send(tap(Button::B2), 30); m = r.app.model(); CHECK(m.items.size() < all && m.items.size() > 1); for (size_t i = 2; i < m.notes.size(); ++i) CHECK(m.notes[i] == m.notes[1]);
    size_t sum = 0; int rounds = 0; std::set<std::string> seen; while (r.app.model().device != "PRESETS" && ++rounds < 20) { sum += r.app.model().items.size() - 1; CHECK(seen.insert(r.app.model().device).second); r.send(tap(Button::B2), 30); }
    CHECK(sum == all - 1);  // every one of them is some kind, and it comes back round to all
    turn(r, 5); const std::string pick = r.app.model().items[5];
    r.send(sh(tap(Button::EncoderPush)), 30); m = r.app.model(); CHECK(m.vis == screen::Model::Vis::List && m.index == 5 && (m.flags[5] & 4) && std::filesystem::exists(stars));
    r.send(tap(Button::B1), 30); r.send(sh(tap(Button::B3)), 50); m = r.app.model(); CHECK(m.items[1] == pick && (m.flags[1] & 4) && m.items.size() == all);  // first from now on
    r.send(tap(Button::B2), 30); CHECK(r.app.model().device == "FAVORITES" && r.app.model().items.size() == 2);
    r.send(tap(Button::B1), 30);
    { Rig again; again.app.start(); { auto g = again.e.lock(); again.e.replace(0, 0, "lattice"); } again.send(sh(tap(Button::B3)), 50); CHECK(again.app.model().items[1] == pick); }  // it's on the card
    r.send(tap(Button::B3), 30); while (r.app.model().index > 0) turn(r, -1); m = r.app.model(); CHECK(m.items[0] == "FAVORITES"); r.send(tap(Button::EncoderPush), 30); m = r.app.model(); CHECK(m.items.size() == 1 && m.items[0] == pick && m.notes[0] == "LATTICE" && m.b[1] == "KIND");
    r.send(tap(Button::B2), 30); if (r.app.model().device == "YOURS") r.send(tap(Button::B2), 30); CHECK(r.app.model().device == "KIT" && r.app.model().items.size() > 5); r.send(tap(Button::B1), 30);
    std::filesystem::remove(stars);
  }
  {  // FILTER: a drum and a synth, dark to bright; pad 16 is as it was, a recorded step keeps its own, and off puts it back
    for (const char* id : {"strike", "lattice"}) {
      Rig r; { auto g = r.e.lock(); r.e.replace(0, 0, id); r.e.track(0).pattern = engine::Pattern{}; }
      auto* s = r.e.track(0).source(); const int hc = params::param_index(s->spec(), "HIGH CUT"); r.send(pad(3)); const float was = s->get(hc);
      for (int k = 0; k < 3; ++k) r.send(sh(tap(Button::Levels16))); CHECK(r.app.levels_type() == 3 && r.app.model().view == "16 LEVELS · FILTER");
      float last = -1; for (int p = 1; p <= 16; ++p) { r.send(pad(p)); const float v = s->get(hc); CHECK(v > last); last = v; } CHECK(std::fabs(last - was) < 1e-5f);
      r.send(tap(Button::SeqRecord)); r.send(tap(Button::Play)); r.send(pad(4)); { auto g = r.e.lock(); bool kept = false; for (const auto& step : r.e.track(0).pattern.locks) for (const auto& x : step) kept |= x.pos == 0 && x.param == hc; CHECK(kept); }
      r.send(tap(Button::Levels16)); CHECK(std::fabs(s->get(hc) - was) < 1e-5f);
    }
    Rig r; { auto g = r.e.lock(); r.e.replace(0, 0, "looper"); } auto* s = r.e.track(0).source(); const int hc = params::param_index(s->spec(), "HIGH CUT"); const float was = s->get(hc);
    for (int k = 0; k < 3; ++k) r.send(sh(tap(Button::Levels16))); r.send(pad(2)); CHECK(s->get(hc) < was * 0.2f); r.send(pad(16)); CHECK(std::fabs(s->get(hc) - was) < 1e-5f); r.send(pad(2)); r.send(tap(Button::Levels16)); CHECK(std::fabs(s->get(hc) - was) < 1e-5f);
  }
  for (const auto& f : made) std::filesystem::remove(f);
  std::filesystem::remove(files::sd_root() + "/MAGPIE/settings.txt");
}
