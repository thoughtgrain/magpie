// Effects, chains, pad sets, and the mix they all go into.
#include "dsp/minty.hpp"
#include "rig.hpp"

TEST(add_after) {
  const Classic four;
  // + ADD places the effect straight after the selected device; mappings and locks after it move up
  engine::Engine e;
  four_sounds(e);
  auto g = e.lock();
  auto& tr = e.track(1);  // LATTICE, GRAINS, RESONATOR
  two_left(e, 1);
  tr.mods[0].targets[0] = {1, 0, 0.5f};
  tr.pattern.set_lock(3, 2, 1, -1, 0.4f);
  CHECK(e.add(1, "comb", 1));
  CHECK(tr.lane[1]->id() == "comb" && tr.lane[2]->id() == "grains");
  CHECK(tr.mods[0].targets[0].pos == 2 && tr.pattern.find_lock(3, 3, 1, -1));
  CHECK(e.add(1, "plate") && !e.add(1, "eq") && e.remove(1, 3) && e.remove(1, 3) && e.add(1, "eq") && tr.lane.back()->id() == "eq");  // no position: the end, as before
  g.unlock();
  Rig r;
  r.app.start();
  r.send(join({tap(Button::Sample), down(Button::PadBank), pad(2), up(Button::PadBank)}));
  { auto gg = r.e.lock(); two_left(r.e, 1); }
  r.send(tap(Button::KnobFx), 10);
  r.send(slot_pad(1), 10);   // LATTICE selected
  r.send(slot_pad(4), 10);   // the pad after the chain: add
  r.send(tap(Button::B3), 10);
  { auto gg = r.e.lock(); CHECK(r.e.track(1).lane.size() == 4 && engine::Engine::sequenced(r.e.track(1).lane[0].get()) && r.e.track(1).lane[2]->id() == "grains"); }
  CHECK(r.app.pos() == 1);
}

// MAIN: EQ, bass, width and warmth on the whole mix, with presets to hear, change and save.
TEST(main_tone) {
  dsp::MainEq q; dsp::MainTone t;
  auto at = [&](float hz) { return through(hz, [&](float* l, float* r) { q.aim(t); q.run(l, r, dsp::kBlock); }); };
  CHECK(at(500) == 0.0f);
  t.eq[2] = 6; CHECK(std::fabs(at(1000) - 6) < 0.6f && std::fabs(at(60)) < 0.7f); t.amount = 0.5f; CHECK(std::fabs(at(1000) - 3) < 0.6f);
  t = {}; t.bass = 1; CHECK(at(60) > 6 && std::fabs(at(2000)) < 0.5f);
  {  // WIDTH 0 is mono, and more than 100 leaves the middle alone
    t = {}; t.width = 0; float worst = 0;
    for (int b = 0; b < 100; ++b) { std::array<float, dsp::kBlock> l{}, r{}; for (size_t s = 0; s < l.size(); ++s) { l[s] = std::sin(static_cast<float>(b * 128) * 0.3f + static_cast<float>(s) * 0.3f); r[s] = 0; } q.aim(t); q.run(l.data(), r.data(), dsp::kBlock); if (b > 60) for (size_t s = 0; s < l.size(); ++s) worst = std::max(worst, std::fabs(l[s] - r[s])); }
    CHECK(worst < 0.02f); t.width = 2; CHECK(std::fabs(at(1000)) < 0.05f);
  }
  std::filesystem::remove_all(files::presets_dir());
  Rig r; r.app.start(); r.send(tap(Button::Mute)); auto m = r.app.model(); CHECK(m.device == "TRACK 1" && m.page == "1/5" && m.b[1] == "MAIN" && m.b_on == 0 && m.b[2] == "MUTE"); r.send(tap(Button::B2)); m = r.app.model(); CHECK(m.device == "MAIN" && m.page == "2/5" && m.right == "FLAT" && m.b[2] == "PRESETS");
  r.send(tap(Button::B2)); CHECK(r.app.model().device == "EQ" && r.app.model().rows[0][0].label == "100 HZ");
  r.send(tap(Button::B3)); m = r.app.model(); CHECK(m.vis == screen::Model::Vis::List && m.b[2] == "KEEP" && m.items[static_cast<size_t>(m.index)] == "FLAT");
  r.send({0xB0, 100, 1}); CHECK(r.e.main_name == "WARM" && r.e.main_tone.warmth > 0);  // heard as it's passed
  r.send(tap(Button::B1)); CHECK(r.e.main_name == "FLAT" && r.e.main_tone == dsp::MainTone{});  // and put back
  r.send(tap(Button::B3)); r.send({0xB0, 100, 1}); r.send(tap(Button::EncoderPush)); m = r.app.model(); CHECK(m.right == "WARM" && m.device == "EQ");
  for (int v = 20; v <= 100; v += 2) r.send({0xB0, 16, static_cast<uint8_t>(v)});
  CHECK(r.app.model().right == "WARM*"); const auto mine = r.e.main_tone;
  r.send(tap(Button::B3)); for (int k = 0; k < 30; ++k) r.send({0xB0, 100, 127}); r.e.main_tone = mine; r.send(tap(Button::EncoderPush)); CHECK(r.app.model().view == "NAME THE NEW PRESET"); r.send(tap(Button::B3)); CHECK(r.e.main_name == "MAIN-1" && r.app.model().right == "MAIN-1");
  { auto g = r.e.lock(); r.e.main_tone = {}; } r.send(tap(Button::B3)); m = r.app.model(); CHECK(m.items[1] == "MAIN-1"); r.send({0xB0, 100, 1}); r.send({0xB0, 100, 127}); CHECK(std::fabs(r.e.main_tone.eq[0] - mine.eq[0]) < 0.06f); r.send(tap(Button::EncoderPush));
  std::string err; CHECK(files::save_project(r.e, "main-try", &err)); engine::Engine b; CHECK(files::load_project(b, "main-try", &err)); CHECK(b.main_name == "MAIN-1" && std::fabs(b.main_tone.eq[0] - mine.eq[0]) < 0.06f);
  r.send(tap(Button::B1)); r.send(tap(Button::B1)); CHECK(r.app.model().device == "TRACK 1");
}

// OTT: quiet comes up, loud comes down, and off is untouched. And the sound behind each EQ.
TEST(ott) {
  auto level = [](float amp, float ott, float color = 0, float hz = 600) {
    dsp::Ott o; dsp::MainTone t; t.ott = ott; t.ott_color = color; double e = 0, d = 0;
    for (int b = 0; b < 500; ++b) { std::array<float, dsp::kBlock> l{}, r{}; for (int s = 0; s < dsp::kBlock; ++s) l[static_cast<size_t>(s)] = r[static_cast<size_t>(s)] = amp * std::sin(dsp::kTwoPi * hz * static_cast<float>(b * dsp::kBlock + s) / dsp::kSr);
      const auto was = l; o.aim(t); o.run(l.data(), r.data(), dsp::kBlock); if (ott == 0.0f) CHECK(l == was);
      if (b > 300) for (size_t s = 0; s < l.size(); ++s) { e += static_cast<double>(l[s] * l[s]); d += static_cast<double>(was[s] * was[s]); } }
    return 10 * std::log10(e / d);
  };
  CHECK(level(0.3f, 0) == 0.0);
  CHECK(level(0.005f, 1) > 5); CHECK(level(0.8f, 1) < -8); CHECK(level(0.00001f, 1) < 4);  // quiet up, loud down, and hiss left where it is
  CHECK(level(0.05f, 0.2f) > 1 && level(0.05f, 0.2f) < 7);  // a little is a little
  CHECK(level(0.03f, 1, 1, 9000) > level(0.03f, 1, -1, 9000) + 6); CHECK(level(0.03f, 1, 1, 50) < level(0.03f, 1, -1, 50) - 3);
  {  // turning it on and off is quick but not a click
    dsp::Ott o; dsp::MainTone t; float last = 0, jump = 0;
    for (int b = 0; b < 300; ++b) { std::array<float, dsp::kBlock> l{}, r{}; for (int s = 0; s < dsp::kBlock; ++s) l[static_cast<size_t>(s)] = r[static_cast<size_t>(s)] = 0.3f * std::sin(dsp::kTwoPi * 110 * static_cast<float>(b * dsp::kBlock + s) / dsp::kSr); t.ott = b / 50 % 2 ? 0.5f : 0.0f; o.aim(t); o.run(l.data(), r.data(), dsp::kBlock); for (float x : l) { jump = std::max(jump, std::fabs(x - last)); last = x; } }
    CHECK(jump < 0.05f);
  }
  // the panel, a save, and the picture
  Rig r; r.app.start(); r.send(tap(Button::Mute)); for (int k = 0; k < 3; ++k) r.send(tap(Button::B2)); auto m = r.app.model();  // MAIN, EQ, OTT
  CHECK(m.device == "OTT · LIMIT" && m.page == "4/5" && m.rows[0][0].label == "OTT" && m.rows[0][1].value == "100%" && m.rows[0][2].value == "0");
  CHECK(m.rows[1][0].label == "LIMIT" && m.rows[1][0].value == "0%");
  {  // LIMIT: at 0 a sound on its way out isn't touched until it's nearly full, and it never passes 1
    for (float x = -0.7f; x <= 0.7f; x += 0.01f) CHECK(dsp::ceiling(x) == x);
    float was = -2; for (float x = -6; x <= 6; x += 0.01f) { const float y = dsp::ceiling(x); CHECK(y >= was && std::fabs(y) <= 1); was = y; CHECK(std::fabs(dsp::ceiling(x, 0) - dsp::softclip(x)) < 1e-6f); }
    r.e.main_limit = 0.4f; std::string err; CHECK(files::save_project(r.e, "LIMITS", &err)); r.e.main_limit = 0; CHECK(files::load_project(r.e, "LIMITS", &err) && std::fabs(r.e.main_limit - 0.4f) < 0.001f); r.e.main_limit = 0;
    const std::string file = files::projects_dir() + "/LIMITS/project.txt"; std::string text = files::load_text(file); const auto at = text.find("\nmain "), end = text.find('\n', at + 1); CHECK(at != std::string::npos);
    CHECK(files::save_text(file, text.substr(0, at) + "\nmain 0 0.2" + text.substr(end))); CHECK(files::load_project(r.e, "LIMITS", &err) && r.e.main_limit == 1); r.e.main_limit = 0;  // saved before there was one: as it sounded then
  }
  for (int v = 0; v <= 60; v += 2) r.send({0xB0, 16, static_cast<uint8_t>(v)});
  CHECK(r.e.main_tone.ott > 0.4f && r.e.main_tone.ott < 0.55f);
  { auto g = r.e.lock(); r.e.main_tone.ott_time = 2; r.e.main_tone.ott_color = -0.5f; }
  std::string err; CHECK(files::save_project(r.e, "ott-try", &err)); engine::Engine b; CHECK(files::load_project(b, "ott-try", &err)); CHECK(std::fabs(b.main_tone.ott - r.e.main_tone.ott) < 0.01f && b.main_tone.ott_time == 2 && b.main_tone.ott_color == -0.5f);
  auto peak = [](const dsp::Visual& v) { return static_cast<int>(std::max_element(v.b.begin(), v.b.end()) - v.b.begin()); };
  dsp::Scope sc; for (int s = 0; s < 4096; ++s) sc.add(0.5f * std::sin(dsp::kTwoPi * 1000 * static_cast<float>(s) / dsp::kSr));
  const auto sp = sc.spectrum(); const auto top = std::max_element(sp.begin(), sp.end()) - sp.begin(); CHECK(std::abs(static_cast<int>(top) - 36) <= 1 && sp[static_cast<size_t>(top)] > 0.85f && sp[10] < 0.2f);  // 1 kHz is 57% of the way along
  Rig k; k.app.start(); for (int q = 0; q < 8 && k.app.model().view != "EQ"; ++q) k.send(tap(Button::B2));
  auto play = [&](int d) { std::vector<float> l(dsp::kBlock), rr(dsp::kBlock); { auto g = k.e.lock(); dynamic_cast<dsp::Strike*>(k.e.track(0).source())->select(d); } k.e.note_on(0, d, 1); for (int q = 0; q < 14; ++q) k.e.render(l.data(), rr.data(), nullptr, nullptr, dsp::kBlock); return k.app.model().dv; };
  CHECK(k.app.model().dv.nb == 64); const auto hat = play(4); const int hat_at = peak(hat); const auto kick = play(0); CHECK(peak(kick) < 25); CHECK(hat_at > 35);
}

// Presets for every effect: heard on the way past, on when they were off, and none of them silent or a jump scare.
TEST(fx_presets) {
  const Classic four;
  std::filesystem::remove_all(files::presets_dir()); auto& lib = magpie::modules::Library::get(); lib.scan_presets(files::presets_dir());
  std::vector<float> dl, dr;
  {  // a bar of drums with a chord in it
    engine::Engine e; e.replace(0, 0, "strike"); e.replace(1, 0, "swarm"); e.main_comp = 0; std::vector<float> l(dsp::kBlock), r(dsp::kBlock);
    for (int b = 0; b < 1000; ++b) { if (b % 170 == 0) { e.note_on(0, 0, 1); for (int n : {0, 4, 7}) e.note_on(1, n, 0.7f); } if (b % 170 == 85) { e.note_on(0, 1, 1); for (int n : {0, 4, 7}) e.note_off(1, n); } e.render(l.data(), r.data(), nullptr, nullptr, dsp::kBlock); dl.insert(dl.end(), l.begin(), l.end()); dr.insert(dr.end(), r.begin(), r.end()); }
  }
  double dry = 0; for (float x : dl) dry += static_cast<double>(x * x);
  int effects = 0;
  std::vector<const params::DeviceSpec*> specs; for (const auto& d : params::kDevices) specs.push_back(&d);
  specs.push_back(params::find("duckecho.efx")); CHECK(specs.back());
  for (const auto* one : specs) {
    const auto& d = *one;
    if (d.kind == params::DeviceKind::Source) continue;
    ++effects; const auto all = lib.presets(d.id); CHECK(all.size() >= 5);
    for (const auto* p : all) {
      auto dev = dsp::make_device(d.id);
      for (const auto& x : p->settings) {
        const int i = params::param_index(d, x.label); const auto& ps = d.params[i]; bool ok = !ps.names; float n = 0;
        if (ps.names) { for (int k = 0; k < ps.count; ++k) if (x.value == ps.names[k]) { ok = true; n = static_cast<float>(k) / static_cast<float>(ps.count - 1); } }
        else { const float v = std::strtof(x.value.c_str(), nullptr); ok = v >= ps.lo - 1e-3f && v <= ps.hi + 1e-3f; n = params::to_norm(ps, v); }
        if (!ok) std::printf("%s %s: %s %s\n", d.id, p->name.c_str(), x.label.c_str(), x.value.c_str());
        CHECK(ok); dev->set(i, n);
      }
      dsp::Ctx c; c.playing = true; std::vector<float> side(dsp::kBlock); for (auto& s : c.side) s = side.data();
      double wet = 0, diff = 0; float top = 0; auto l = dl, r = dr;
      for (size_t at = 0; at + dsp::kBlock <= l.size(); at += dsp::kBlock) { c.beat = static_cast<double>(at) / static_cast<double>(c.samples_per_beat()); std::copy_n(dl.begin() + static_cast<long>(at), dsp::kBlock, side.begin()); dev->process(l.data() + at, r.data() + at, dsp::kBlock, c); }
      for (size_t s = 0; s < l.size(); ++s) { wet += static_cast<double>(l[s] * l[s]); diff += static_cast<double>((l[s] - dl[s]) * (l[s] - dl[s])); top = std::max(top, std::fabs(l[s])); }
      const double db = 10 * std::log10(wet / dry); bool ducks = false; for (const auto& x : p->settings) ducks |= x.label == "SIDECH";
      const bool ok = std::isfinite(wet) && db > (ducks ? -36 : -14) && db < 5 && top < 2.5f && diff > dry * 1e-5;
      if (!ok) std::printf("%s %s: %.1f dB, peak %.2f, %.6f different\n", d.id, p->name.c_str(), db, static_cast<double>(top), diff / dry);
      CHECK(ok);
    }
  }
  CHECK(effects == 31);
  Rig r; r.app.start(); r.send(tap(Button::KnobFx)); r.send({0xB0, 100, 1}, 100); auto m = r.app.model(); const int at = r.app.pos(); CHECK(at > 0 && m.b[2] == "TURN ON");
  const auto s3 = join({down(Button::Shift), tap(Button::B3), up(Button::Shift)});
  r.send(s3); m = r.app.model(); CHECK(m.vis == screen::Model::Vis::List && m.items[0] == "SAVE THIS EFFECT" && m.items.size() > 5);
  r.send({0xB0, 100, 1}); CHECK(!r.e.track(0).bypass[static_cast<size_t>(at)]); r.send(tap(Button::B1)); CHECK(r.e.track(0).bypass[static_cast<size_t>(at)]);  // heard, and off again
  r.send(s3); r.send({0xB0, 100, 1}); r.send(tap(Button::EncoderPush)); CHECK(!r.e.track(0).bypass[static_cast<size_t>(at)] && r.app.model().b[2] == "TURN OFF");
}

// MINTY does what it did on the pedal: the slopes are the ones measured there (minty/README.md in thoughtgrain/endless).
TEST(minty) {
  using dsp::Minty;
  struct Heard { double level = 0, left = 0; float top = 0; bool fine = true; };
  // A tone at HZ and DB through it, and how loud it is once it has settled.
  const auto tone = [](Minty& m, const Minty::Set& s, float hz, float db, float seconds, float from) {
    Heard h; const float a = std::pow(10.0f, db / 20); int count = 0, at = 0;
    std::array<float, dsp::kBlock> l{}, r{};
    while (static_cast<float>(at) < seconds * dsp::kSr) {
      for (size_t i = 0; i < l.size(); ++i) l[i] = r[i] = a * std::sin(dsp::kTwoPi * std::fmod(static_cast<float>(at + static_cast<int>(i)) * hz / dsp::kSr, 1.0f));
      m.process(l.data(), r.data(), dsp::kBlock, s); at += dsp::kBlock;
      for (float x : l) { h.fine &= std::isfinite(x); h.top = std::max(h.top, std::fabs(x)); if (static_cast<float>(at) > from * dsp::kSr) { h.level += static_cast<double>(x * x); ++count; } }
    }
    h.level = 10 * std::log10(std::max(1e-12, h.level / std::max(1, count)) * 2);
    return h;
  };
  Minty::Set flat{0.5f, 0, 0, Minty::kStable, false, false, 1, 1};
  { Minty m; const auto h = tone(m, flat, 1000, -12, 1, 0.5f); CHECK(std::fabs(h.level + 12) < 0.2); }  // DYNAMICS at 0 and EQ at 0: nothing
  const auto slope = [&](float dynamics) { auto s = flat; s.dynamics = dynamics; Minty a, b; return (tone(b, s, 1000, -10, 4, 3).level - tone(a, s, 1000, -16, 4, 3).level) / 6; };
  const double half = slope(0.25f), noon = slope(0.5f), sag = slope(0.95f);
  std::printf("minty: slope %.2f at 25, %.2f at 50, %.2f at 95\n", half, noon, sag);
  CHECK(std::fabs(half - 0.5) < 0.05 && noon > 0 && noon < 0.12 && sag < -0.3);
  { auto s = flat; s.eq = -0.8f; Minty q, d; const double quiet = tone(q, s, 4000, -50, 2, 1).level + 50, hard = tone(d, s, 4000, -10, 2, 1).level + 10; CHECK(quiet < -15 && hard > quiet + 10); }  // dark, and a loud note opens it
  { auto s = flat; s.eq = 0.8f; Minty q; CHECK(tone(q, s, 80, -50, 2, 1).level + 50 < -20); }  // thin
  { auto s = flat; s.swell = true; Minty m; tone(m, s, 1000, -80, 1.5f, 1); const auto early = tone(m, s, 1000, -10, 0.1f, 0.05f), late = tone(m, s, 1000, -10, 1, 0.8f); CHECK(early.level < late.level - 12 && late.level > -11); }
  { auto s = flat; s.dynamics = 1; s.mix = 0; Minty m; CHECK(std::fabs(tone(m, s, 9000, -12, 1, 0.5f).level + 12) < 0.05); }  // MIX at 0 is the sound as it came
  { auto s = flat; s.mix = 0.5f; Minty m; CHECK(std::fabs(tone(m, s, 9000, -12, 1, 0.5f).level + 12) < 0.3); }              // and halfway the two are in step
  for (int mode = 0; mode < 4; ++mode) for (float dynamics : {0.0f, 0.5f, 1.0f}) for (bool guitar : {false, true}) {  // far too loud, then nothing
    auto s = flat; s.mode = mode; s.dynamics = dynamics; s.sense = 1; s.guitar = guitar; s.swell = mode == 2; Minty m;
    const auto h = tone(m, s, 41, 12, 1, 0.5f), after = tone(m, s, 41, -200, 3, 2.5f); CHECK(h.fine && h.top <= 0.981f && after.fine && after.level < -80);
  }
  Minty m; std::array<float, dsp::kBlock> l{}, r{}; l[3] = NAN; r[9] = INFINITY; m.process(l.data(), r.data(), dsp::kBlock, flat); CHECK(std::isfinite(l[100]) && tone(m, flat, 1000, -12, 1, 0.5f).fine);
}

// Effects as they are since 0.6.2: none to begin with, three at most, and the PAD FX pads bring their own.
TEST(effects_rework) {
  engine::Engine::classic_tracks = false;
  CardFor card("magpie-fx-test");
  const auto on_card = card.root;
  const auto turn = [](int by) { std::vector<uint8_t> v; for (int k = 0; k < std::abs(by); ++k) for (int x : {0xB0, 100, by > 0 ? 1 : 127}) v.push_back(static_cast<uint8_t>(x)); return v; };
  auto loud = [](engine::Engine& e, int blocks) { std::array<float, 128> l{}, r{}; double x = 0; for (int i = 0; i < blocks; ++i) { e.render(l.data(), r.data(), nullptr, nullptr, 128); for (float s : l) x += static_cast<double>(s * s); } return x; };
  {  // EFFECTS on a track with none: where one can be added, and CHAINS
    Rig r;
    r.app.start();
    r.send(tap(Button::KnobFx));
    CHECK(r.app.view() == View::Effects && r.app.model().device == "+ ADD" && r.app.model().b[0] == "CHAIN");
    r.send(tap(Button::B3));  // ADD
    CHECK(r.app.model().device == "EFFECTS" && r.app.model().items[0] == "CHAINS" && r.app.model().index == 1);
    r.send(tap(Button::EncoderPush));
    CHECK(r.e.fx_count(0) == 1 && r.app.model().device.find("GRAINS") != std::string::npos);
    { auto g = r.e.lock(); CHECK(r.e.add(0, "eq") && r.e.add(0, "comb") && r.e.add(0, "echo")); }
    for (int i = 0; i < 6; ++i) r.send(turn(1));
    CHECK(r.app.model().device.find("ECHO") != std::string::npos);  // four: no + ADD after them
    r.send(slot_pad(6));
    CHECK(r.app.model().overlay.find("FOUR EFFECTS") != std::string::npos);
    r.send(join({down(Button::KnobFx), down(Button::Erase), pad(2), up(Button::Erase), up(Button::KnobFx)}));
    CHECK(r.e.fx_count(0) == 3 && r.e.track(0).lane[1]->id() == "eq");
  }
  {  // CHAINS: heard as I turn, back with B1, kept with a push, undone after
    Rig r;
    r.app.start();
    { auto g = r.e.lock(); r.e.add(0, "comb"); r.e.track(0).lane[1]->set(0, 0.77f); r.e.track(0).pattern.set_lock(4, 1, 0, -1, 0.5f); }
    r.send(tap(Button::KnobFx));
    r.send(turn(-1)); CHECK(r.app.model().b[2] == "CHAINS");  // on the sound itself, B3 has nothing to switch off
    r.send(tap(Button::B3));
    CHECK(r.app.model().device == "CHAINS");
    r.send(turn(1));
    CHECK(r.e.fx_count(0) == 2 && r.e.track(0).lane[1]->id() == "drive" && r.e.track(0).lane[2]->id() == "echo" && !r.e.track(0).pattern.has_locks(4));
    r.send(turn(1));
    CHECK(r.e.fx_count(0) == 3);
    r.send(tap(Button::B1));
    CHECK(r.e.fx_count(0) == 1 && r.e.track(0).lane[1]->id() == "comb" && std::fabs(r.e.track(0).lane[1]->get(0) - 0.77f) < 1e-4f && r.e.track(0).pattern.has_locks(4));
    r.send(turn(-1)); r.send(tap(Button::B3)); r.send(turn(1)); r.send(tap(Button::EncoderPush));
    CHECK(r.app.view() == View::Effects && r.e.track(0).lane[1]->id() == "drive" && r.app.model().device.find("DRIVE") != std::string::npos);
    r.send(join({down(Button::Shift), tap(Button::Minus), up(Button::Shift)}));
    CHECK(r.e.fx_count(0) == 1 && r.e.track(0).lane[1]->id() == "comb" && r.e.track(0).pattern.has_locks(4));
    for (int i = 0; i < engine::kChainCount; ++i) {
      int n = 0;
      for (const auto& fx : engine::kChains[i].fx) if (fx.id) { ++n; CHECK(params::find(fx.id) && params::find(fx.id)->kind != params::DeviceKind::Source); }
      CHECK(n >= 2 && n < params::kFxMax);  // and room for one of your own
    }
  }
  {  // a chain of my own: saved, named, heard on another track, renamed; and one that needs what isn't here
    const CardFor own("chains");
    Rig r;
    r.app.start();
    { auto g = r.e.lock(); r.e.replace(1, 0, "lattice"); CHECK(r.e.add(0, "wow") && r.e.add(0, "echo") && r.e.add(0, "room") && r.e.add(0, "eq")); r.e.track(0).lane[1]->set(0, 0.77f); r.e.track(0).lane[2]->set(2, 0.31f); r.e.toggle_bypass(0, 3); }
    auto choose = [&](const std::string& name) { for (int i = 0; i < 40 && r.app.model().items[static_cast<size_t>(r.app.model().index)] != name; ++i) r.send(turn(1)); CHECK(r.app.model().items[static_cast<size_t>(r.app.model().index)] == name); };
    r.send(tap(Button::KnobFx)); r.send(turn(-1)); r.send(turn(-1)); r.send(tap(Button::B3));
    auto m = r.app.model();
    CHECK(m.device == "CHAINS" && m.items[0] == "SAVE THIS CHAIN" && m.b[2] == "SAVE" && m.b[1] == "—");
    r.send(tap(Button::EncoderPush));
    CHECK(r.app.model().view == "NAME THE NEW CHAIN" && r.app.model().items[0] == "CHAIN-1");
    r.send(tap(Button::B3));
    CHECK(r.app.overlay().find("SAVED CHAIN-1") != std::string::npos && r.app.view() == View::Effects && r.e.fx_count(0) == 4);
    r.send(join({down(Button::PadBank), pad(2), up(Button::PadBank)})); if (r.app.view() != View::Effects) r.send(tap(Button::KnobFx)); if (r.app.model().device != "+ ADD") r.send(turn(1)); r.send(join({down(Button::Shift), tap(Button::B3), up(Button::Shift)}));
    m = r.app.model();
    CHECK(m.device == "CHAINS" && m.items[0] == "NO EFFECTS" && m.items[1] == "CHAIN-1" && m.notes[1] == "YOURS");
    choose("CHAIN-1");
    auto same = [&] { auto g = r.e.lock(); auto &a = r.e.track(0), &b = r.e.track(1); if (a.lane.size() != b.lane.size()) return false; bool ok = true; for (size_t i = 1; i < a.lane.size(); ++i) { ok &= a.lane[i]->id() == b.lane[i]->id() && a.bypass[i] == b.bypass[i]; for (int k = 0; k < a.lane[i]->spec().count; ++k) ok &= std::fabs(a.lane[i]->get(k) - b.lane[i]->get(k)) < 0.012f; } return ok; };
    CHECK(same() && r.app.model().b[1] == "RENAME");
    r.send(tap(Button::B2));
    CHECK(r.app.model().view == "RENAME THE CHAIN" && r.e.fx_count(1) == 0);
    r.send(tap(Button::Minus)); r.send(turn(1)); r.send(tap(Button::B3));
    m = r.app.model();
    CHECK(m.device == "CHAINS" && m.items[static_cast<size_t>(m.index)] == "CHAIN-2" && same());
    r.send(tap(Button::EncoderPush)); CHECK(same() && r.app.view() == View::Effects);
    r.send(join({down(Button::Shift), tap(Button::Minus), up(Button::Shift)})); CHECK(r.e.fx_count(1) == 0);
    std::ofstream(files::presets_dir() + "/LOST.chain") << "name LOST\neffect echo\neffect nothere.efx\n";
    std::ofstream(files::presets_dir() + "/ODD.chain") << "name ODD\r\nset DRIVE 5\neffect drive\nset NOPE 3\nset DRIVE 9999\neffect drive\n effect strike\n";
    if (r.app.model().device != "+ ADD") r.send(turn(1));
    r.send(join({down(Button::Shift), tap(Button::B3), up(Button::Shift)})); choose("LOST");
    CHECK(r.e.fx_count(1) == 0 && r.app.model().notes[static_cast<size_t>(r.app.model().index)] == "NEEDS NOTHERE.EFX");
    r.send(tap(Button::B1)); CHECK(r.e.fx_count(1) == 0);
  }
  {  // PAD FX on a track with no effects: every pad of every set does something, and none of it shows in the chain
    for (int s = 0; s < engine::kPadSetCount; ++s)
      for (int p = 0; p < engine::kPadCount; ++p) {
        engine::Engine a, b;
        for (auto* e : {&a, &b}) { auto g = e->lock(); auto pads = engine::Engine::make_pads(s); e->swap_pads(pads); e->play(); }
        { auto g = b.lock(); CHECK(b.macro_works(p) == 1); b.macros()[static_cast<size_t>(p)].value = 1; }
        double diff = 0; bool fine = true;
        std::array<float, 128> l{}, r{}, l2{}, r2{};
        for (int i = 0; i < 500; ++i) {
          a.render(l.data(), r.data(), nullptr, nullptr, 128); b.render(l2.data(), r2.data(), nullptr, nullptr, 128);
          for (size_t k = 0; k < 128; ++k) { diff += std::fabs(l[k] - l2[k]); fine = fine && std::isfinite(l2[k]) && std::fabs(l2[k]) < 1.5f; }
        }
        if (diff < 1 || !fine) std::printf("pad %s %s: %f\n", engine::kPadSets[s].name, engine::kPadSets[s].pads[p].name, diff);
        CHECK(diff > 1 && fine);
        CHECK(b.fx_count(0) == 0);
        { auto g = b.lock(); b.macros()[static_cast<size_t>(p)].value = 0; b.stop(); }
        { auto g = a.lock(); a.stop(); }
        (void)loud(b, 344 * 9);
        CHECK(loud(b, 100) < 1e-3);  // and it dies away after
      }
  }
  {  // SETS: the list, heard as I turn; B1 puts back the one I had, with its amounts
    Rig r;
    r.app.start();
    r.send(tap(Button::PadFx));
    CHECK(r.app.model().b[2] == "SETS" && r.app.model().items[0] == "GRN" && r.app.model().right == "CLASSIC");
    { auto g = r.e.lock(); r.e.macros()[2].targets[0].amount = 0.11f; }
    r.send(tap(Button::B3));
    CHECK(r.app.model().device == "PAD FX SETS");
    r.send(turn(1));
    CHECK(r.e.pad_set() == 1 && r.e.macros()[0].targets[0].device == "tapedly" && r.e.macros()[0].value > 0.5f);  // pressed for me
    r.send({}, 800);
    CHECK(r.e.macros()[0].value == 0);
    r.send(tap(Button::B1));
    r.send({}, 10);
    CHECK(r.e.pad_set() == 0 && std::fabs(r.e.macros()[2].targets[0].amount - 0.11f) < 1e-5f);
    r.send(tap(Button::B3)); r.send(turn(2)); r.send({}, 800); r.send(tap(Button::EncoderPush));
    CHECK(r.e.pad_set() == 2 && r.app.view() == View::Perform && r.app.model().items[0] == "GTE");
    { auto g = r.e.lock(); r.e.macros()[5].targets[0].amount = 0.33f; }
    std::string err;
    CHECK(files::save_project(r.e, "PADS", &err));
    engine::Engine e2;
    CHECK(files::load_project(e2, "PADS", &err) && e2.pad_set() == 2 && std::fabs(e2.macros()[5].targets[0].amount - 0.33f) < 1e-4f && e2.macros()[1].targets[1].param >= 0);
    // a project from before there were sets, over one that has another
    std::string text; { std::ifstream f(on_card / "MAGPIE/projects/PADS/project.txt"); std::stringstream ss; ss << f.rdbuf(); text = ss.str(); }
    const auto at = text.find("pads "); CHECK(at != std::string::npos);
    text.erase(at, text.find('\n', at) - at + 1);
    { std::ofstream f(on_card / "MAGPIE/projects/PADS/project.txt"); f << text; }
    CHECK(files::load_project(e2, "PADS", &err) && e2.pad_set() == 0 && e2.macros()[0].targets[0].device == "grains");
  }
  {  // a project with six effects on a track loads with six, and can't have a seventh until three have gone
    engine::Engine e, back;
    { auto g = e.lock(); auto s = e.sound_of(0); for (const char* id : {"grains", "resonator", "drive", "echo", "eq", "comb"}) { engine::SceneDevice d; d.id = id; d.bypass = std::string(id) != "echo"; dsp::make_device(id)->read(d.s); s.devices.push_back(d); } e.restore(s); e.store_scene(0); }
    std::string err;
    CHECK(files::save_project(e, "SIX", &err) && files::load_project(back, "SIX", &err));
    auto g = back.lock();
    CHECK(back.fx_count(0) == 6 && !back.track(0).bypass[4] && back.track(0).bypass[1] && !back.has_room(0));
    for (int i = 0; i < 2; ++i) CHECK(!back.has_room(0) && back.remove(0, 1));
    CHECK(!back.has_room(0) && back.remove(0, 1) && back.has_room(0));
  }
  {  // NEW TRACKS: the setting changes what nothing has been done with, and what comes next
    Rig r;
    r.app.start();
    { auto g = r.e.lock(); r.e.replace(1, 0, "empty"); engine::Engine::classic_tracks = true; r.e.dress_tracks(); }
    CHECK(r.e.fx_count(1) == 4 && r.e.track(1).bypass[1] && r.e.fx_count(2) == 0);
    { auto g = r.e.lock(); engine::Engine::classic_tracks = false; r.e.dress_tracks(); }
    CHECK(r.e.fx_count(1) == 0);
    engine::Engine::classic_tracks = true;
    { engine::Engine e; CHECK(e.fx_count(0) == 4 && e.track(0).bypass[1] && !e.has_room(0)); }
    engine::Engine::classic_tracks = false;
  }
  {  // LEAN on an echo that isn't there brings one, and takes it away again
    engine::Engine e;
    auto g = e.lock();
    CHECK(e.set_lean(0, engine::kLeanEcho, 0.5f) && e.fx_count(0) == 1 && !e.track(0).bypass[1]);
    CHECK(e.set_lean(0, engine::kLeanEcho, 0.0f) && e.fx_count(0) == 0);
    CHECK(e.add(0, "eq") && e.add(0, "comb") && e.add(0, "room") && e.add(0, "plate"));
    CHECK(!e.set_lean(0, engine::kLeanEcho, 0.5f) && e.track(0).lean[engine::kLeanEcho] == 0);
  }
}
