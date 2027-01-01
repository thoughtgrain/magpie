// STEPS: writing, recording and keeping what I played.
#include "rig.hpp"

// NOTE REPEAT and GEN, as someone meets them: press it, play, and hear it.
TEST(first_time) {
  const Classic four;
  auto on = [](int p) { return std::vector<uint8_t>{0x99, surface::kPadNotes[static_cast<size_t>(p - 1)], 100}; };
  auto off = [](int p) { return std::vector<uint8_t>{0x89, surface::kPadNotes[static_cast<size_t>(p - 1)], 0}; };
  auto go = [](Rig& r, double secs) { std::vector<float> l(dsp::kBlock), rr(dsp::kBlock); float pk = 0; for (int k = 0; k < static_cast<int>(secs * 44100 / dsp::kBlock); ++k) { r.e.render(l.data(), rr.data(), nullptr, nullptr, dsp::kBlock); for (float x : l) pk = std::max(pk, std::fabs(x)); if (k % 8 == 0) r.send({}, 23); } return pk; };
  for (const char* id : {"lattice", "wavetable", "swarm", "strike", "sampler"}) {
    {
      Rig r; { auto g = r.e.lock(); r.e.replace(0, 0, id); r.e.track(0).pattern = engine::Pattern{}; if (std::string(id) == "sampler") { auto a = std::make_shared<dsp::Sample>(); for (int i = 0; i < 44100; ++i) a->l.push_back(0.5f * std::sin(static_cast<float>(i) * 0.05f)); a->r = a->l; r.e.track(0).source()->set_sample(a); } } r.app.start();
      r.send(tap(Button::NoteRepeat));
      const bool drums = std::string(id) == "strike";
      CHECK(r.app.model().rows[0][0].value == (drums ? "CHORD" : "UP"));
      r.send(join({on(1), off(1)})); CHECK(go(r, 0.12) > 0.005f);           // a tap plays, straight away, stopped or not
      go(r, 6); CHECK(go(r, 0.5) < 0.02f);                                    // and once
      { auto g = r.e.lock(); CHECK(!r.e.track(0).arp.busy()); }
      r.send(join({on(1), on(3), on(5)})); go(r, 1.2);
      { auto g = r.e.lock(); std::set<int> notes; std::set<int64_t> steps; int n = 0; for (const auto& p : r.e.track(0).arp.played()) if (p.k >= 0) { notes.insert(p.note); steps.insert(p.k); ++n; } CHECK(notes.size() == 3 && n >= 6); if (!drums) CHECK(static_cast<int>(steps.size()) + 3 >= n); }  // one at a time, all three
      r.send(join({off(1), off(3), off(5)}), 20); go(r, 1); { auto g = r.e.lock(); CHECK(!r.e.track(0).arp.busy()); }
      r.send(tap(Button::Play)); r.send(join({on(2), off(2)})); CHECK(go(r, 0.5) > 0.005f); r.send(tap(Button::Stop));
      for (int v = 0; v <= 127; ++v) r.send({0xB0, 16, static_cast<uint8_t>(v)});  // MODE by hand stays as I set it
      const auto mode = r.app.model().rows[0][0].value; r.send(tap(Button::NoteRepeat)); r.send(tap(Button::NoteRepeat)); CHECK(r.app.model().rows[0][0].value == mode);
    }
    {
      Rig r; { auto g = r.e.lock(); r.e.replace(0, 0, id); r.e.track(0).pattern = engine::Pattern{}; } r.app.start();
      r.send(tap(Button::Seq)); r.send(join({down(Button::Shift), tap(Button::B3), up(Button::Shift)}));
      CHECK(r.app.model().view == "GEN" && r.app.model().right == "OFF" && r.app.model().acts_wide.find("TURN ANY KNOB") != std::string::npos);
      { auto g = r.e.lock(); CHECK(!r.e.track(0).gen.on()); }                    // opening it changes nothing
      for (int v = 60; v < 80; ++v) r.send({0xB0, 18, static_cast<uint8_t>(v)});  // touching it does
      CHECK(r.app.model().right == "ON"); r.send(tap(Button::Play));
      go(r, 2); { auto g = r.e.lock(); int n = 0; for (const auto& p : r.e.track(0).gen.played()) n += p.k >= 0; CHECK(n >= 3); }
      r.send(tap(Button::B1)); CHECK(r.app.model().page.rfind(std::string(id) == "strike" ? "1/" : "2/", 0) == 0);  /* drums have one page of NOTES */ r.send(tap(Button::B1)); CHECK(r.app.model().page.rfind("1/", 0) == 0);
      for (int v = 80; v >= 0; --v) r.send({0xB0, 16, static_cast<uint8_t>(v)});
      CHECK(r.app.model().right == "OFF");                                       // MODE turns it off, and it stays off
      r.send(tap(Button::Seq)); CHECK(r.app.model().view == "ALL STEPS");
    }
  }
}

// STEPS as one flow: shape a sound, sequence it, change one step, see what's there.
TEST(steps) {
  const Classic four;
  auto on = [](int p) { return std::vector<uint8_t>{0x99, surface::kPadNotes[static_cast<size_t>(p - 1)], 100}; };
  auto off = [](int p) { return std::vector<uint8_t>{0x89, surface::kPadNotes[static_cast<size_t>(p - 1)], 0}; };
  auto turn = [](int k, int a, int b) { std::vector<uint8_t> v; for (int i = 0; i <= 12; ++i) { v.push_back(0xB0); v.push_back(static_cast<uint8_t>(16 + k)); v.push_back(static_cast<uint8_t>(a + (b - a) * i / 12)); } return v; };
  auto sh = [](std::vector<uint8_t> v) { return join({down(Button::Shift), v, up(Button::Shift)}); };
  const std::vector<uint8_t> cw = {0xB0, 100, 1};
  auto start = [](Rig& r, const char* id) { { auto g = r.e.lock(); r.e.replace(0, 0, id); r.e.track(0).pattern = engine::Pattern{}; } r.app.start(); };
  auto step = [](Rig& r, int row, int i) { auto g = r.e.lock(); return r.e.track(0).pattern.rows[static_cast<size_t>(row)][static_cast<size_t>(i - 1)]; };
  {  // the knobs do what they did on SOUND; holding a step changes nothing about which knob is which
    for (const char* id : {"strike", "lattice", "sampler"}) {
      Rig r; start(r, id);
      r.send(tap(Button::B1));  // SOUND's second page
      const auto sound = r.app.model();
      r.send(tap(Button::Seq));
      const auto grid = r.app.model();
      for (size_t k = 0; k < 6; ++k) CHECK(grid.rows[k / 3][k % 3].label == sound.rows[k / 3][k % 3].label && grid.rows[k / 3][k % 3].value == sound.rows[k / 3][k % 3].value);
      r.send(pad(5)); r.send(on(5), 10);
      const auto held = r.app.model();
      CHECK(held.view == "STEP 5" && held.device != "EMPTY");
      for (size_t k = 0; k < 6; ++k) CHECK(held.rows[k / 3][k % 3].label == sound.rows[k / 3][k % 3].label);
      r.send(turn(0, 20, 100), 300);
      const auto now = r.app.model();
      CHECK(now.rows[0][0].label == sound.rows[0][0].label + "*");
      r.send(off(5), 10);
      CHECK(step(r, id == std::string("strike") ? r.app.model().grid_row_sel : 0, 5).on);  // held to change it: still there
      const auto after = r.app.model();
      CHECK(after.rows[0][0].value == sound.rows[0][0].value);  // the sound itself is as it was
      if (id == std::string("strike")) CHECK(after.grid_rows == 8 && after.grid_labels.size() == 8 && after.b[1] == after.device); else CHECK(after.lane.size() == 16 && after.lane[4] >= 0 && after.lane[3] == -2.0f && after.lane_label == sound.rows[0][0].label);
      r.send(turn(0, 100, 20)); r.send(turn(0, 20, 110)); CHECK(r.app.model().rows[0][0].value != sound.rows[0][0].value);  // nothing held: the sound
    }
  }
  {  // from an effect, the effect: SEQ, hold, and the same knob is that step's
    Rig r; start(r, "lattice");
    r.send(tap(Button::KnobFx)); const std::string fx = r.app.model().rows[0][0].label; const int pos = r.app.pos();
    r.send(tap(Button::Seq)); CHECK(r.app.model().rows[0][0].label == fx);
    r.send(pad(1)); r.send(on(1), 10); r.send(turn(0, 10, 90), 300); r.send(off(1), 10);
    { auto g = r.e.lock(); CHECK(r.e.track(0).pattern.locks[0][0].pos == pos); }
  }
  {  // hold where it starts, tap where it ends; the same end again takes it back; and it's saved
    Rig r; start(r, "lattice");
    r.send(join({on(1), on(3), on(5), off(1), off(3), off(5)})); r.send(tap(Button::Seq));
    r.send(on(2), 10); r.send(on(5), 400); r.send(off(5), 50); r.send(off(2), 50);
    auto s = step(r, 0, 2);
    CHECK(s.on && s.span == 4 && std::fabs(s.steps() - 4) < 0.01f);
    CHECK(s.note == 0 && s.chord[0] == 2 && s.chord[1] == 4);  // the chord I'd just played
    CHECK(!step(r, 0, 5).on);
    std::string err; setenv("MAGPIE_ROOT", "/tmp/magpie-steps", 1); std::filesystem::remove_all("/tmp/magpie-steps"); std::filesystem::create_directories(files::projects_dir());
    CHECK(files::save_project(r.e, "SPAN", &err)); { auto g = r.e.lock(); r.e.track(0).pattern = engine::Pattern{}; CHECK(files::load_project(r.e, "SPAN", &err)); }
    CHECK(step(r, 0, 2).span == 4); unsetenv("MAGPIE_ROOT");
    r.send(on(2), 1000); r.send(on(5), 400); r.send(off(5), 50); r.send(off(2), 50); CHECK(step(r, 0, 2).span == 0 && step(r, 0, 2).on);
    r.send(on(4), 1000); r.send(on(3), 400); r.send(join({off(3), off(4)}), 50); CHECK(!step(r, 0, 3).on && !step(r, 0, 4).on);  // the end isn't before the start
    // across the pages: hold, + for the next sixteen (made), tap
    r.send(tap(Button::Plus), 1000); CHECK(r.app.overlay().find("AGAIN") != std::string::npos); r.send(tap(Button::Plus), 300);
    { auto g = r.e.lock(); CHECK(r.e.track(0).pattern.length == 32); }
    r.send(tap(Button::Minus)); r.send(on(15), 1000); r.send(tap(Button::Plus), 400); r.send(on(2), 100); r.send(join({off(2), off(15)}), 50);
    CHECK(step(r, 0, 15).span == 4);
    r.send(join({down(Button::Erase), tap(Button::Minus), up(Button::Erase)}), 1000); { auto g = r.e.lock(); CHECK(r.e.track(0).pattern.length == 16); }
    r.send(sh(tap(Button::Minus))); { auto g = r.e.lock(); CHECK(r.e.track(0).pattern.length == 32); }
  }
  {  // a quick run over the pads writes every one of them
    Rig r; start(r, "strike"); r.send(tap(Button::Seq));
    r.send(on(1), 10); r.send(on(2), 60); r.send(off(1), 20); r.send(on(3), 40); r.send(off(2), 20); r.send(off(3), 40);
    for (int k = 1; k <= 3; ++k) CHECK(step(r, 0, k).on || step(r, 1, k).on || step(r, 2, k).on);
  }
  {  // SEQ RECORD, stopped: a chord goes in and I'm at the next step
    Rig r; start(r, "lattice"); r.send(tap(Button::Seq)); r.send(tap(Button::SeqRecord));
    r.send(join({on(1), on(3), on(5)}), 10); for (int k = 0; k < 3; ++k) r.send(cw, 50); r.send(join({off(1), off(3)}), 50); CHECK(!step(r, 0, 1).on); r.send(off(5), 50);  // the last pad up writes it
    r.send(join({on(2), on(4), on(6)}), 300); r.send(join({off(2), off(4), off(6)}), 200);
    r.send(cw, 100); r.send(pad(8), 200);  // a rest, then one note
    const auto a = step(r, 0, 1), b = step(r, 0, 5), c = step(r, 0, 10);
    CHECK(a.on && a.span == 4 && a.note == 0 && a.chord[0] == 2 && a.chord[1] == 4 && a.chord[2] == engine::kNoNote);
    CHECK(b.on && b.span == 4 && b.note == 1 && b.chord[0] == 3 && b.chord[1] == 5);
    CHECK(c.on && c.note == 7 && c.chord[0] == engine::kNoNote);
    // leaned on while it's written: the curve is kept
    r.send(on(1), 300); for (int k = 0; k <= 10; ++k) r.send({0xA9, surface::kPadNotes[0], static_cast<uint8_t>(k * 12)}, 30); r.send(off(1), 30);
    const auto d = step(r, 0, 14);
    CHECK(d.on && d.lean == 100 && d.lean_shape == 0 && d.curve[31] > d.curve[8] && d.curve[31] > 90);
    r.send(tap(Button::SeqRecord)); r.send(pad(2)); CHECK(step(r, 0, 2).on);  // off: the pads are steps again
  }
  {  // drums hit together land together
    Rig r; start(r, "strike"); r.send(tap(Button::Seq)); r.send(tap(Button::SeqRecord));
    r.send(join({on(1), on(6)}), 10); r.send(join({off(1), off(6)}), 60); r.send(pad(2), 60);
    CHECK(step(r, 0, 1).on && step(r, 5, 1).on && step(r, 1, 2).on && !step(r, 0, 2).on);
  }
  {  // SAMPLE held: the pads are the sound, and what they play is what a step writes
    Rig r; start(r, "strike"); r.send(tap(Button::Seq));
    r.send(down(Button::Sample), 100); r.send(pad(3), 60); r.send(up(Button::Sample), 60);
    CHECK(r.app.view() == View::Step); r.send(pad(9), 60); CHECK(step(r, 2, 9).on);
    r.send(down(Button::Sample), 100); r.send(cw, 60); r.send(up(Button::Sample), 60); r.send(pad(10), 60); CHECK(step(r, 3, 10).on);
  }
  {  // the lights: dark is empty, full plays, low is still sounding; white and low, another drum
    Rig r; start(r, "strike");
    { auto g = r.e.lock(); auto& p = r.e.track(0).pattern; p.rows[0][0].on = true; p.rows[0][4].on = true; p.rows[0][4].span = 3; p.rows[1][9].on = true; }
    r.send(pad(1)); r.send(tap(Button::Seq));
    auto g = r.e.lock(); const auto L = r.app.pad_lights(); g.unlock();
    CHECK(L[0].tier == 3 && L[4].tier == 3 && L[5].tier == 1 && L[6].tier == 1 && L[5].rgb == L[4].rgb && L[7].tier == 0 && L[1].tier == 0 && L[9].tier == 1 && L[9].rgb != L[0].rgb);
  }
  {  // VALUES: any setting, across the steps
    Rig r; start(r, "lattice"); r.send(tap(Button::B1)); r.send(turn(1, 30, 60)); const std::string last = r.app.model().rows[0][1].label;
    r.send(tap(Button::Seq)); r.send(turn(1, 60, 70)); r.send(tap(Button::B3));
    auto m = r.app.model(); CHECK(m.view == "STEP 1" && m.device == "EMPTY" && m.b_on == 2 && m.rows[0][1].value == "—" && m.rows[0][0].value == last && m.lane.size() == 16);
    r.send(pad(7)); CHECK(!step(r, 0, 7).on);  // picks, never adds
    r.send(turn(1, 20, 110)); m = r.app.model(); CHECK(m.rows[0][1].label == "STEP 7" && m.lane[6] >= 0 && m.lane[5] == -2.0f);
    r.send(turn(2, 90, 20)); const auto n = r.app.model(); CHECK(n.lane_base != m.lane_base && n.lane[6] == m.lane[6]);
    r.send(join({down(Button::Erase), pad(7), up(Button::Erase)})); CHECK(r.app.model().lane[6] == -2.0f);
    r.send(turn(0, 60, 127)); r.send(turn(0, 127, 0));
    CHECK(r.app.model().rows[0][0].value == "VEL");
    r.send(tap(Button::EncoderPush)); CHECK(step(r, 0, 7).on); r.send(turn(1, 0, 127)); CHECK(step(r, 0, 7).vel > 0.97f);
    for (int k = 0; k < 90; ++k) { r.send(tap(Button::B3)); CHECK(r.app.model().b_on == 2); }
    r.send(tap(Button::B2)); CHECK(r.app.model().view == "ALL STEPS");
  }
  {  // stopped, a held step sounds, with its own setting
    Rig r; start(r, "strike"); r.send(pad(1)); r.send(tap(Button::Seq)); r.send(pad(1));
    std::vector<float> l(dsp::kBlock), rr(dsp::kBlock); auto peak = [&](int n) { float p = 0; for (int k = 0; k < n; ++k) { r.e.render(l.data(), rr.data(), nullptr, nullptr, dsp::kBlock); for (float x : l) p = std::max(p, std::fabs(x)); } return p; };
    peak(4000); r.send(on(1), 1000); CHECK(peak(20) < 1e-3f); r.send({}, 300); CHECK(peak(40) > 0.02f); r.send(turn(0, 10, 90)); r.send(off(1), 100); CHECK(step(r, 0, 1).on);
  }
  {  // MAP on SOUND, and a mark on what's moved; EFFECTS shows the chain, and says when what I turn is off
    Rig r; start(r, "lattice"); r.send(sh(tap(Button::B2))); CHECK(r.app.model().view.rfind("MAP", 0) == 0);
    r.send(turn(0, 20, 90)); CHECK(r.app.model().rows[0][0].mods == 1);
    r.send(tap(Button::B2)); CHECK(r.app.model().view == "SOUND" && r.app.model().rows[0][0].mods == 1);
    r.send(tap(Button::KnobFx)); const auto m = r.app.model(); CHECK(m.chain.size() >= 4 && m.chain_sel == r.app.pos());
    while (r.app.model().b[2] != "TURN ON") { const int was = r.app.pos(); r.send(cw); if (r.app.pos() == was) break; }
    CHECK(r.app.model().b[2] == "TURN ON"); r.send(turn(0, 10, 90)); CHECK(r.app.overlay().find(" IS OFF") != std::string::npos);
  }
}

// SEQ RECORD, stopped, on drums: how long I hold and how I lean are the step's, so it rolls when it plays.
TEST(write_held_drum) {
  Rig r; r.app.start(); { auto g = r.e.lock(); r.e.track(0).pattern = engine::Pattern{}; }
  r.send(tap(Button::Seq)); r.send(tap(Button::SeqRecord));
  r.send({0x99, surface::kPadNotes[1], 80}); r.send({0xB0, 100, 1}); r.send({0xB0, 100, 1}); r.send({0xB0, 100, 1});
  for (int k = 0; k < 10; ++k) r.send({0xA9, surface::kPadNotes[1], static_cast<uint8_t>(k * 12)}, 30);
  r.send({0x89, surface::kPadNotes[1], 0});
  { auto g = r.e.lock(); int n = 0; for (int s = 0; s < 16; ++s) { const auto& st = r.e.track(0).pattern.rows[1][static_cast<size_t>(s)]; if (st.on) { ++n; CHECK(st.steps() == 4.0f && st.lean == 100); } } CHECK(n == 1); }
  r.send(tap(Button::SeqRecord));
  // the arp's SLOWER is slower
  { Rig a; a.app.start(); a.send(tap(Button::NoteRepeat)); auto rate = [&] { return a.app.model().rows[0][1].value; }; CHECK(rate() == "1/16"); a.send(tap(Button::B1)); a.send(tap(Button::B1)); CHECK(rate() == "1/8"); a.send(tap(Button::B2)); CHECK(rate() == "1/8T"); }
  // from TOUCH, STEPS has the drum's sound on the knobs, not the last page it happens to have
  r.send(tap(Button::Sample)); r.send(tap(Button::B2)); CHECK(r.app.model().view == "TOUCH"); r.send(tap(Button::Seq)); CHECK(r.app.model().rows[0][0].label == "DRUM");
}

// The fader's jobs, steps left empty while writing, every step at once, the other sound, and TUNE on drums and pieces.
TEST(playing_more) {
  auto sh = [](std::vector<uint8_t> v) { return join({down(Button::Shift), std::move(v), up(Button::Shift)}); };
  const std::vector<uint8_t> cw = {0xB0, 100, 1}, ccw = {0xB0, 100, 127};
  auto slide = [](Rig& r, int from, int to) { for (int v = from; v != to; v += to > from ? 1 : -1) r.send({0xB0, 20, static_cast<uint8_t>(v)}, 4); r.send({0xB0, 20, static_cast<uint8_t>(to)}, 4); };
  auto turn = [](Rig& r, int k, int from, int to) { for (int v = from; v != to; v += to > from ? 1 : -1) r.send({0xB0, static_cast<uint8_t>(16 + k), static_cast<uint8_t>(v)}, 4); r.send({0xB0, static_cast<uint8_t>(16 + k), static_cast<uint8_t>(to)}, 4); };
  std::vector<float> l(dsp::kBlock), rr(dsp::kBlock);
  {  // the fader: this screen's own job
    Rig r; { auto g = r.e.lock(); r.e.replace(0, 0, "lattice"); r.e.add(0, "reverb"); auto& p = r.e.track(0).pattern; p = engine::Pattern{}; p.rows[0][0].on = p.rows[0][4].on = true; p.rows[0][0].vel = 0.9f; p.rows[0][4].vel = 0.5f; }
    slide(r, 0, 127); slide(r, 127, 60); { auto g = r.e.lock(); CHECK(r.e.track(0).mix.level_db < -20); }  // SOUND: the level
    const float level = r.e.track(0).mix.level_db;
    r.send(tap(Button::KnobFx)); if (r.app.model().device.find("REVERB") == std::string::npos) r.send(cw); if (r.app.model().device == "+ ADD") r.send(ccw); CHECK(r.app.model().device.find("REVERB") != std::string::npos);
    slide(r, 0, 127); slide(r, 127, 100);
    auto* rv = r.e.track(0).lane[1].get(); const int wet = params::param_index(rv->spec(), "WET"); CHECK(std::fabs(rv->get(wet) - 100.0f / 127) < 0.02f && r.e.track(0).mix.level_db == level);
    r.send(tap(Button::B2)); slide(r, 0, 127); slide(r, 127, 30); CHECK(std::fabs(r.e.track(0).mods[0].depth - 30.0f / 127) < 0.02f);  // a modulator: its amount
    // a modulator that is the fader
    { auto g = r.e.lock(); auto& m = r.e.track(0).mods[0]; m.type = engine::Modulator::Fader; m.depth = 1; m.bipolar = false; m.targets[0] = engine::ModTarget{1, wet, -1.0f}; }
    CHECK(r.app.model().device.find("FADER") != std::string::npos);
    slide(r, 0, 127); slide(r, 127, 64); CHECK(std::fabs(r.e.track(0).mods[0].depth - 64.0f / 127) < 0.02f && r.e.track(0).fader == 0); { auto g = r.e.lock(); r.e.track(0).mods[0].depth = 1; }  // the fader alone: its amount, like any other
    r.send(down(Button::Shift)); slide(r, 0, 127); r.send(up(Button::Shift)); for (int k = 0; k < 60; ++k) r.e.render(l.data(), rr.data(), nullptr, nullptr, dsp::kBlock);
    CHECK(r.e.track(0).fader == 1 && rv->mod[static_cast<size_t>(wet)] < -0.95f);
    // anywhere else SHIFT + fader plays it, and the fader alone does what it does there
    for (const Button b : {Button::Sample, Button::Mute, Button::PadFx}) {
      r.send(tap(b)); const float lv = r.e.track(0).mix.level_db;
      r.send(down(Button::Shift)); slide(r, 0, 127); slide(r, 127, 40); r.send(up(Button::Shift)); CHECK(std::fabs(r.e.track(0).fader - 40.0f / 127) < 0.02f && r.e.track(0).mix.level_db == lv);
    }
    r.send(tap(Button::Mute)); slide(r, 0, 127); slide(r, 127, 80); CHECK(std::fabs(r.e.track(0).fader - 40.0f / 127) < 0.02f && r.e.track(0).mix.level_db != level);
    { auto g = r.e.lock(); r.e.track(0).mods[0].type = engine::Modulator::Wave; }
    // STEPS: the velocities, keeping how they differ
    r.send(tap(Button::Seq)); if (r.app.model().b_on != 0) r.send(tap(Button::B1)); slide(r, 127, 0); slide(r, 0, 38);
    { auto g = r.e.lock(); const auto& p = r.e.track(0).pattern; CHECK(std::fabs(p.rows[0][0].vel - p.rows[0][4].vel - 0.4f) < 0.02f || p.rows[0][4].vel == 0); }
    r.send(sh(pad(9))); { const auto m = r.app.model(); CHECK(m.view == "FADER" && m.items[static_cast<size_t>(m.index)] == "STEPS"); } r.send(sh(pad(9))); CHECK(r.app.model().view != "FADER");
    r.send(tap(Button::Seq)); { auto g = r.e.lock(); r.e.store_scene(0); r.e.store_scene(1); } r.send({0xB0, 20, 90}); CHECK(r.app.overlay().find("CATCH") != std::string::npos);  // MORPH doesn't start by being brushed
  }
  {  // no step held: all of them, by as much each
    Rig r; { auto g = r.e.lock(); r.e.replace(0, 0, "lattice"); auto& p = r.e.track(0).pattern; p = engine::Pattern{}; for (int i : {0, 3, 6}) p.rows[0][static_cast<size_t>(i)].on = true; p.rows[0][0].prob = 100; p.rows[0][3].prob = 60; p.rows[0][6].prob = 50; }
    r.send(tap(Button::Seq)); r.send(tap(Button::B1)); auto m = r.app.model(); CHECK(m.view == "ALL STEPS" && m.rows[1][0].value == "~70%");
    r.send(down(Button::Shift)); turn(r, 0, 89, 38); r.send(up(Button::Shift));
    auto chance = [&](int i) { auto g = r.e.lock(); return r.e.track(0).pattern.rows[0][static_cast<size_t>(i)].prob; };
    CHECK(chance(0) == 60 && chance(3) == 20 && chance(6) == 10);
    r.send(down(Button::Shift)); turn(r, 0, 38, 89); r.send(up(Button::Shift)); CHECK(chance(0) == 100 && chance(3) == 60 && chance(6) == 50);  // and back to where each one was
    r.send(sh(tap(Button::Minus)));
    r.send(sh(tap(Button::Seq))); CHECK(r.app.model().view == "STEP 1"); r.send(tap(Button::Sample)); r.send(tap(Button::Seq)); CHECK(r.app.model().view == "STEP 1");  // ONE STEP, and it stays
    if (r.app.model().b_on != 0) r.send(tap(Button::B1));
    r.send(pad(2)); { auto g = r.e.lock(); CHECK(r.e.track(0).pattern.rows[0][1].on); } CHECK(r.app.model().view == "STEP 2");  // an empty one: added, and picked
    r.send(pad(7)); { auto g = r.e.lock(); CHECK(r.e.track(0).pattern.rows[0][6].on); } CHECK(r.app.model().view == "STEP 7");  // one that's there: only picked
    turn(r, 1, 127, 20); turn(r, 1, 20, 40); { auto g = r.e.lock(); CHECK(std::fabs(r.e.track(0).pattern.rows[0][6].vel - 40.0f / 127) < 0.05f && r.e.track(0).pattern.rows[0][0].vel == 0.8f); }
    r.send(pad(2)); r.send(tap(Button::EncoderPush)); { auto g = r.e.lock(); CHECK(!r.e.track(0).pattern.rows[0][1].on); }  // a push takes it away
    r.send(sh(tap(Button::Seq))); CHECK(r.app.model().view == "ALL STEPS");
    { auto g = r.e.lock(); auto& w = r.e.track(0).pattern.rows[0]; w[0].note = 0; w[3].note = 3; w[6].note = 7; r.e.track(0).scale = 0; } turn(r, 0, 60, 90); { auto g = r.e.lock(); CHECK(r.e.track(0).pattern.rows[0][3].note == 3); }  // NOTE is one step's
    r.send(tap(Button::B1)); CHECK(r.app.model().rows[1][2].label == "TUNE ALL"); r.send(down(Button::Shift)); turn(r, 2, 20, 100); r.send(up(Button::Shift));
    { auto g = r.e.lock(); const auto& w = r.e.track(0).pattern.rows[0]; CHECK(w[0].note > 10 && w[3].note - w[0].note == 3 && w[6].note - w[0].note == 7); }
    r.send(tap(Button::B1)); r.send(tap(Button::B1));
    r.send({0x99, surface::kPadNotes[3], 100}); r.send(down(Button::Shift)); turn(r, 0, 76, 127); r.send(up(Button::Shift)); r.send({0x89, surface::kPadNotes[3], 0}); CHECK(chance(3) == 100 && chance(6) == 50);  // held: only it
  }
  {  // SHIFT + ENCODER: the steps earlier or later, going round, with their own values
    Rig r; { auto g = r.e.lock(); r.e.replace(0, 0, "lattice"); auto& p = r.e.track(0).pattern; p = engine::Pattern{}; p.length = 16; p.rows[0][0].on = p.rows[0][14].on = true; p.rows[0][14].note = 5; p.rows[0][14].vel = 0.3f; p.set_lock(14, 0, 1, -1, 0.9f); p.rows[0][20].on = true; }
    r.send(tap(Button::Seq)); r.send(sh(cw)); r.send(sh(cw)); r.send(sh(cw));
    const auto row = [&](int) -> engine::Pattern& { return r.e.track(0).pattern; };
    { auto g = r.e.lock(); auto& p = row(0); CHECK(p.rows[0][3].on && p.rows[0][1].on && p.rows[0][1].note == 5 && std::fabs(p.rows[0][1].vel - 0.3f) < 1e-4f && !p.rows[0][0].on && !p.rows[0][14].on && p.rows[0][20].on); const auto* lk = p.find_lock(1, 0, 1, -1); CHECK(lk && std::fabs(lk->value - 0.9f) < 1e-4f && !p.find_lock(14, 0, 1, -1)); }
    r.send(sh(tap(Button::Minus))); { auto g = r.e.lock(); auto& p = row(0); CHECK(p.rows[0][0].on && p.rows[0][14].on && !p.rows[0][3].on && p.find_lock(14, 0, 1, -1)); }  // one thing to undo
    r.send(sh(ccw)); { auto g = r.e.lock(); auto& p = row(0); CHECK(p.rows[0][15].on && p.rows[0][13].on); }
    r.send(sh(tap(Button::Seq))); for (int k = 0; k < 20; ++k) r.send(ccw); for (int k = 0; k < 13; ++k) r.send(cw); CHECK(r.app.model().view == "STEP 14"); r.send(sh(ccw));
    { auto g = r.e.lock(); auto& p = row(0); CHECK(p.rows[0][12].on && !p.rows[0][13].on && p.rows[0][15].on && p.find_lock(12, 0, 1, -1)); } CHECK(r.app.model().view == "STEP 13");  // ONE STEP: only it
  }
  {  // drums: the one I'm on, with its own values; from the MENU, all of them
    Rig r; const int tn = params::param_index(*params::find("strike"), "TUNE"); { auto g = r.e.lock(); r.e.replace(0, 0, "strike"); auto& p = r.e.track(0).pattern; p = engine::Pattern{}; p.length = 16; p.rows[0][0].on = p.rows[1][4].on = true; p.set_lock(0, 0, tn, 0, 0.2f); p.set_lock(0, 0, tn, 1, 0.7f); }
    r.send(pad(1)); r.send(tap(Button::Seq)); r.send(sh(cw));
    { auto g = r.e.lock(); auto& p = r.e.track(0).pattern; CHECK(p.rows[0][1].on && p.rows[1][4].on && p.find_lock(1, 0, tn, 0) && p.find_lock(0, 0, tn, 1)); }
    r.t += 3000; r.app.tick(r.t); r.send(sh(tap(Button::EncoderPush)));
    for (const char* want : {"STEPS", "MOVE STEPS LATER"}) { for (int k = 0; k < 20; ++k) { const auto m = r.app.model(); if (m.items[static_cast<size_t>(m.index)] == want) break; r.send(cw); } r.send(tap(Button::EncoderPush)); }
    { auto g = r.e.lock(); auto& p = r.e.track(0).pattern; CHECK(p.rows[0][2].on && p.rows[1][5].on && p.find_lock(1, 0, tn, 1)); }
  }
  {  // steps left empty between, and drums that find their places
    Rig r; { auto g = r.e.lock(); r.e.replace(0, 0, "lattice"); r.e.track(0).pattern = engine::Pattern{}; r.e.track(0).pattern.length = 16; }
    r.send(tap(Button::Seq)); r.send(tap(Button::SeqRecord)); r.send(tap(Button::B1)); r.send(tap(Button::B1)); if (r.app.model().view != "PATTERN") r.send(tap(Button::B1)); CHECK(r.app.model().view == "PATTERN" && r.app.model().rows[1][2].label == "SKIP");
    const auto skip = [&](int to) { r.send(down(Button::Shift)); turn(r, 2, 0, 127); turn(r, 2, 127, to); r.send(up(Button::Shift)); };
    skip(25); CHECK(r.app.model().rows[1][2].value == "1");
    for (int k = 0; k < 3; ++k) r.send(pad(1 + k));
    { auto g = r.e.lock(); const auto& row = r.e.track(0).pattern.rows[0]; CHECK(row[0].on && !row[1].on && row[2].on && !row[3].on && row[4].on); }
    skip(127); CHECK(r.app.model().rows[1][2].value == "TO SUIT");
    { auto g = r.e.lock(); r.e.replace(0, 0, "strike"); r.e.track(0).pattern = engine::Pattern{}; r.e.track(0).pattern.length = 16; }
    for (int d : {1, 5, 2, 5, 2}) r.send(pad(d));
    { auto g = r.e.lock(); const auto& p = r.e.track(0).pattern; int bd = -1; for (int i = 0; i < 16; ++i) if (p.rows[0][static_cast<size_t>(i)].on) bd = i; CHECK(bd == 0 || bd == 6 || bd == 8 || bd == 10);
      int hats = 0; for (int i = 0; i < 16; ++i) if (p.rows[4][static_cast<size_t>(i)].on) { ++hats; CHECK(i % 2 == 0); } CHECK(hats == 2 && p.rows[1][4].on && p.rows[1][12].on); }
    skip(0);
  }
  {  // the other sound: a copy first, then back and forth, with the steps' own values, kept in the project
    std::filesystem::remove_all(files::projects_dir());
    Rig r; { auto g = r.e.lock(); r.e.replace(1, 0, "lattice"); r.e.track(1).pattern = engine::Pattern{}; r.e.track(1).pattern.rows[0][2].on = true; r.e.track(1).source()->set(1, 0.31f); r.e.track(1).pattern.set_lock(2, 0, 1, -1, 0.7f); }
    const auto other = join({down(Button::PadBank), pad(6), up(Button::PadBank)});
    r.send(other); { auto g = r.e.lock(); CHECK(r.e.on_other(1) && r.e.has_other(1) && !r.e.has_other(0) && r.e.track(1).source()->id() == "lattice"); CHECK(r.e.replace(1, 0, "wavetable")); }
    r.send(other); { auto g = r.e.lock(); CHECK(!r.e.on_other(1) && r.e.track(1).source()->id() == "lattice" && std::fabs(r.e.track(1).source()->get(1) - 0.31f) < 1e-4f && r.e.track(1).pattern.rows[0][2].on); }
    r.send(other); { auto g = r.e.lock(); CHECK(r.e.track(1).source()->id() == "wavetable"); }
    r.send(other); { auto g = r.e.lock(); const auto* lk = r.e.track(1).pattern.find_lock(2, 0, 1, -1); CHECK(lk == nullptr || r.e.track(1).source()->id() == "lattice"); }
    std::string err; CHECK(files::save_project(r.e, "OTHER", &err));
    engine::Engine e2; { auto g = e2.lock(); CHECK(files::load_project(e2, "OTHER", &err) && e2.has_other(1) && !e2.has_other(0) && !e2.on_other(1) && e2.others().devices[1][0].id == "wavetable");
      CHECK(e2.swap_sound(1) == engine::Engine::Swap::Swapped && e2.track(1).source()->id() == "wavetable"); }
    { auto g = r.e.lock(); r.e.play(); } for (int k = 0; k < 40; ++k) { r.send(other); for (int b = 0; b < 20; ++b) { r.e.render(l.data(), rr.data(), nullptr, nullptr, dsp::kBlock); for (float x : l) CHECK(std::isfinite(x) && std::fabs(x) <= 1.0f); } }
  }
  {  // 16 LEVELS, TUNE: a drum and a piece of a loop at sixteen pitches, and a step keeps the one it was played at
    Rig r; { auto g = r.e.lock(); r.e.replace(0, 0, "strike"); r.e.track(0).pattern = engine::Pattern{}; }
    auto* st = r.e.track(0).source(); const int tn = params::param_index(st->spec(), "TUNE"); r.send(pad(3)); const float was = st->get(tn);
    r.send(sh(tap(Button::Levels16))); r.send(sh(tap(Button::Levels16))); CHECK(r.app.levels_type() == 2);
    r.send(pad(16)); CHECK(std::fabs(params::to_real(st->spec().params[tn], st->get(tn)) - params::to_real(st->spec().params[tn], was) - 7) < 0.1f); r.send(pad(9)); CHECK(std::fabs(st->get(tn) - was) < 1e-4f);
    r.send(tap(Button::SeqRecord)); r.send(tap(Button::Play)); r.send(pad(12)); { auto g = r.e.lock(); bool kept = false; for (const auto& step : r.e.track(0).pattern.locks) for (const auto& x : step) kept |= x.pos == 0 && x.param == tn; CHECK(kept); }
    r.send(tap(Button::Levels16)); CHECK(std::fabs(st->get(tn) - was) < 1e-4f);  // off: the drum is as it was
  }
  std::filesystem::remove(files::sd_root() + "/MAGPIE/settings.txt");  // the next test starts as MAGPIE comes
}

// A form that isn't 4, 8 or 16 bars: a blues is twelve.
TEST(twelve_bars) {
  Rig r;
  r.app.start();
  { auto g = r.e.lock(); r.e.replace(1, 0, "lattice"); for (int t : {0, 1}) { r.e.track(t).pattern = engine::Pattern{}; r.e.track(t).pattern.speed = 1; } CHECK(std::fabs(r.e.track(0).pattern.step_beats() - 0.5f) < 1e-6f);
    auto& p = r.e.track(0).pattern; p.length = 96; for (int s = 0; s < 96; s += 4) p.rows[0][static_cast<size_t>(s)].on = true; }
  r.send(join({down(Button::PadBank), pad(2), up(Button::PadBank)})); r.send(tap(Button::Sample));
  { auto g = r.e.lock(); r.e.play(); }
  std::vector<float> l(dsp::kBlock), rr(dsp::kBlock);
  auto to = [&](double beat) { while (r.e.beat() < beat) r.e.render(l.data(), rr.data(), nullptr, nullptr, dsp::kBlock); };
  auto note = [&](double at) { to(at); r.send({0x99, surface::kPadNotes[3], 100}, 0); to(at + 0.3); r.send({0x89, surface::kPadNotes[3], 0}, 0); };
  for (int bar = 0; bar < 11; ++bar) note(bar * 4 + 1.0);
  { auto g = r.e.lock(); CHECK(r.e.capture(1) == 11); CHECK(r.e.track(1).pattern.length == 96); }  // as long as the drums, and not 128
  // and SONG can ask for twelve
  r.send(tap(Button::Stop)); r.send(tap(Button::Seq)); while (r.app.view() != View::Scene) r.send(tap(Button::Seq));
  { auto g = r.e.lock(); r.e.store_scene(0); }
  r.send(tap(Button::B2));
  std::set<std::string> seen;
  for (int v = 0; v < 255; ++v) { r.send({0xB0, 16, static_cast<uint8_t>(v < 128 ? v : 254 - v)}, 20); seen.insert(r.app.model().rows[0][0].value); }
  CHECK(seen == (std::set<std::string>{"1", "2", "3", "4", "6", "8", "12", "16", "24", "32"}));
}

TEST(steps_and_capture) {
  auto on = [](int p, int v = 100) { return std::vector<uint8_t>{0x99, surface::kPadNotes[static_cast<size_t>(p - 1)], static_cast<uint8_t>(v)}; };
  auto off = [](int p) { return std::vector<uint8_t>{0x89, surface::kPadNotes[static_cast<size_t>(p - 1)], 0}; };
  const auto turn = [](int by) { std::vector<uint8_t> v; for (int k = 0; k < std::abs(by); ++k) for (int x : {0xB0, 100, by > 0 ? 1 : 127}) v.push_back(static_cast<uint8_t>(x)); return v; };
  {  // a synth: its notes, how long they are, and which steps hold one from before
    Rig r; r.app.start();
    { auto g = r.e.lock(); r.e.replace(0, 0, "lattice"); auto& p = r.e.track(0).pattern; p = engine::Pattern{}; p.rows[0][0].on = true; p.rows[0][4].on = true; p.rows[0][4].note = 3; p.rows[0][4].chord[0] = 5; p.rows[0][4].span = 3; }
    r.send(tap(Button::Seq)); r.send(tap(Button::B1)); CHECK(r.app.model().view == "ALL STEPS" && r.app.model().rows[0][0].value == "MIXED"); r.send(join({down(Button::Shift), tap(Button::Seq), up(Button::Shift)}));
    auto m = r.app.model(); CHECK(m.view == "STEP 1" && m.device == "C3" && m.grid_lo == "C3" && m.grid_notes.size() == 16 && m.grid_notes[0][0] == 0 && m.grid_notes[1][0] == -1);
    r.send(turn(4)); m = r.app.model(); CHECK(m.device == "D#3 F3" && m.right == "3 LONG" && m.grid_notes[4][1] == 100 && m.grid_notes[4][0] == m.grid_notes[6][0] && m.grid_notes[7][0] == -1);
    r.send(turn(1)); m = r.app.model(); CHECK(m.device == "D#3 F3 HELD" && m.acts_wide.find("HELD FROM STEP 5") == 0 && m.rows[0][1].value == "—");
    r.send(tap(Button::B3)); m = r.app.model(); CHECK(m.device == "D#3 F3 HELD" && (m.states[5] & 5) == 4 && (m.states[4] & 5) == 1 && (m.states[9] & 5) == 0);
    r.send(turn(4)); m = r.app.model(); CHECK(m.view == "STEP 10" && m.device == "EMPTY" && m.rows[0][1].value == "—" && m.acts_wide.find("NOTHING PLAYS HERE") == 0);
    r.send(tap(Button::EncoderPush)); m = r.app.model(); CHECK(m.device != "EMPTY" && m.rows[0][1].value != "—");
  }
  {  // longer than sixteen: every tab has the sixteen on the pads, in the same place, under a strip of the whole pattern
    Rig r; r.app.start();
    { auto g = r.e.lock(); r.e.replace(0, 0, "lattice"); auto& p = r.e.track(0).pattern; p = engine::Pattern{}; p.length = 40; p.rows[0][0].on = p.rows[0][20].on = true; p.rows[0][20].note = 7; }
    r.send(tap(Button::Seq)); r.send(tap(Button::Plus));
    for (const Button b : {Button::B1, Button::B2, Button::B3}) {
      r.send(tap(b)); const auto m = r.app.model();
      CHECK(m.strip.size() == 40 && m.strip_page == 1 && (m.strip[0] & 2) && (m.strip[20] & 2) && m.strip[1] == 0 && m.steps_left == 34 && m.right == "17-32");
      if (b == Button::B3) CHECK(m.lane.size() == 16 && m.lane[4] >= 0 && m.lane[0] < 0); else CHECK(m.grid_rows == 1 && m.grid.size() == 16 && (m.grid[4] & 15) == 2 && (m.grid[0] & 15) == 0);
    }
    r.send(join({down(Button::Shift), tap(Button::TapTempo), up(Button::Shift)})); { const auto m = r.app.model(); CHECK(m.view == "METRONOME" && m.strip.empty() && m.right.find('.') != std::string::npos); } r.send(tap(Button::B1)); CHECK(!r.app.model().strip.empty());  // a list over them has no strip
    { auto g = r.e.lock(); r.e.track(0).pattern.length = 16; } const auto m = r.app.model(); CHECK(m.strip.empty() && m.steps_left == 34 && m.view == "STEP 16");
  }
  {  // drums: every one on the step, the one I'm on first
    Rig r; r.app.start();
    r.send(join({down(Button::Shift), tap(Button::Seq), up(Button::Shift)})); r.send(tap(Button::B1)); r.send(turn(4));
    auto m = r.app.model(); CHECK(m.device == "BD SD" || m.device == "SD" || m.device.find("SD") != std::string::npos);
    CHECK(m.grid_labels.size() == 8 && m.grid_labels[1] == "SD" && m.b[1] == "BD" && m.rows[0][0].label == "DRUM" && m.rows[0][0].value == "BD");
  }
  // CAPTURE
  auto run = [](Rig& r, double beats) { std::array<float, 128> l{}, rr{}; const double each = 128 / 44100.0 * static_cast<double>(r.e.bpm()) / 60; for (double b = 0; b < beats; b += each) { r.e.render(l.data(), rr.data(), nullptr, nullptr, 128); r.t += 3; r.app.tick(r.t); } };
  auto keep = [&](Rig& r) { r.send(down(Button::Shift), 400); r.send(down(Button::SeqRecord), 120); r.send(up(Button::SeqRecord), 60); r.send(up(Button::Shift), 60); };
  auto steps = [](Rig& r, int t) { auto g = r.e.lock(); std::vector<int> v; for (int s = 0; s < r.e.track(t).pattern.length; ++s) if (r.e.track(t).pattern.rows[0][static_cast<size_t>(s)].on) v.push_back(s); return v; };
  auto fresh = [](Rig& r) { r.app.start(); auto g = r.e.lock(); r.e.replace(0, 0, "lattice"); r.e.track(0).pattern = engine::Pattern{}; r.e.set_bpm(120); };
  {  // four notes over two bars, on a track with no steps: it gets two bars
    Rig r; fresh(r); r.send(tap(Button::Play)); run(r, 0.02);
    for (int k = 0; k < 4; ++k) { r.send(on(1 + k), 5); run(r, 1); r.send(off(1 + k), 5); run(r, 1); }
    { auto g = r.e.lock(); CHECK(r.e.capture_count() == 4 && r.e.track(0).pattern.rows[0][0].on == false); }
    CHECK(r.app.model().acts_wide.find("SHIFT + SEQ RECORD: KEEP 4 NOTES") == 0);
    const double beat = r.e.beat();
    keep(r);
    CHECK(r.app.view() == View::Step && steps(r, 0) == std::vector<int>({0, 8, 16, 24}));
    { auto g = r.e.lock(); const auto& p = r.e.track(0).pattern; CHECK(p.length == 32 && std::fabs(p.rows[0][0].steps() - 4) < 0.6f && r.e.playing() && !r.e.seq_rec && r.e.beat() >= beat && r.e.capture_count() == 0); }
    r.send(join({down(Button::Shift), tap(Button::Minus), up(Button::Shift)}));
    CHECK(steps(r, 0).empty());
    keep(r); CHECK(steps(r, 0).empty() && r.app.model().overlay.find("PLAY SOMETHING FIRST") == 0);  // kept once: it's gone from there
  }
  {  // a track with steps takes the last time round, and keeps its length; a chord stays one step
    Rig r; fresh(r); { auto g = r.e.lock(); r.e.track(0).pattern.rows[0][2].on = true; }
    r.send(tap(Button::Play)); run(r, 1.02); r.send(on(3), 5); run(r, 0.3); r.send(off(3), 5); run(r, 3.68);  // the first time round, step 4
    run(r, 1); r.send(on(1), 1); r.send(on(3), 1); r.send(on(5), 1); run(r, 0.5); for (int p : {1, 3, 5}) r.send(off(p), 1); run(r, 1.4);
    r.send(tap(Button::Stop)); keep(r);  // and after STOP is soon enough
    { auto g = r.e.lock(); const auto& p = r.e.track(0).pattern; CHECK(p.length == 16 && p.rows[0][2].on && !p.rows[0][4].on && p.rows[0][8].on && p.rows[0][8].chord[1] != engine::kNoNote && !r.e.playing()); }
  }
  {  // forgotten: another track, half a minute, ERASE + SEQ RECORD, PLAY again, a new sound. Never while recording
    Rig r; fresh(r); r.send(tap(Button::Play));
    auto hit = [&] { r.send(on(1), 5); run(r, 0.2); r.send(off(1), 5); auto g = r.e.lock(); return r.e.capture_count(); };
    CHECK(hit() == 1); r.send(tap(Button::PadBank), 50); r.send({}, 20); { auto g = r.e.lock(); CHECK(r.e.capture_count() == 0); }
    r.send(join({down(Button::PadBank), pad(1), up(Button::PadBank)}), 50); r.send({}, 20); { auto g = r.e.lock(); CHECK(r.e.capture_count() == 0); }
    r.send(tap(Button::Sample), 50);
    CHECK(hit() == 1); r.send({}, 29000); { auto g = r.e.lock(); CHECK(r.e.capture_count() == 1); } r.send({}, 2000); { auto g = r.e.lock(); CHECK(r.e.capture_count() == 0); }
    CHECK(hit() == 1); r.send(join({down(Button::Erase), tap(Button::SeqRecord), up(Button::Erase)}), 50); { auto g = r.e.lock(); CHECK(r.e.capture_count() == 0); } CHECK(r.app.model().overlay.find("FORGOT") == 0);
    CHECK(hit() == 1); r.send(tap(Button::Stop), 50); { auto g = r.e.lock(); CHECK(r.e.capture_count() == 1); } r.send(tap(Button::Play), 50); { auto g = r.e.lock(); CHECK(r.e.capture_count() == 0); }
    CHECK(hit() == 1); { auto g = r.e.lock(); r.e.replace(0, 0, "swarm"); CHECK(r.e.capture_count() == 0); }
    { auto g = r.e.lock(); r.e.seq_rec = true; } CHECK(hit() == 0);
  }
  {  // hundreds of notes: the newest stay
    Rig r; fresh(r); r.send(tap(Button::Play));
    for (int k = 0; k < 700; ++k) { r.send(on(1 + k % 8), 1); r.send(off(1 + k % 8), 1); if (k % 8 == 0) run(r, 0.05); }
    { auto g = r.e.lock(); CHECK(r.e.capture_count() > 200 && r.e.capture_count() <= 512); }
    keep(r); CHECK(!steps(r, 0).empty());
  }
}
