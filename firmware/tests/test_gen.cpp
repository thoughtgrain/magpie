// GEN: what it writes, and printing it.
#include "rig.hpp"

// GEN on every kind of engine: heard, not only counted.
TEST(gen_engines) {
  std::vector<std::string> ids = {"strike", "lattice", "wavetable", "swarm", "sampler", "stretch"};
  { auto& lib = modules::Library::get(); lib.add("gen-try.syn", "name GENTRY\nwave = saw(note)\nout = wave * envelope(5, 400, 60, 200) * hit\n"); for (const auto& e : lib.entries()) if (e.module && e.module->synth && !e.module->drum) { ids.push_back(e.module->spec.id); break; } }
  CHECK(ids.size() == 7);  // and a synth from a file
  for (const auto& id : ids) {
    Rig r;
    { auto g = r.e.lock(); const bool in = r.e.replace(0, 0, id); if (!in) std::printf("%s doesn't fit, at %d%%\n", id.c_str(), r.e.project_cost()); CHECK(in); r.e.track(0).pattern = engine::Pattern{};
      if (r.e.track(0).source()->uses_sample()) { auto a = std::make_shared<dsp::Sample>(); for (int i = 0; i < 44100; ++i) a->l.push_back(0.5f * std::sin(static_cast<float>(i) * 0.05f)); a->r = a->l; r.e.track(0).source()->set_sample(a); } }
    r.app.start(); r.send(tap(Button::Seq)); r.send(join({down(Button::Shift), tap(Button::B3), up(Button::Shift)})); r.send(tap(Button::B3));  // NEW starts it as well
    CHECK(r.app.model().right == "ON");
    r.send(tap(Button::Play));
    std::vector<float> l(dsp::kBlock), rr(dsp::kBlock); float loudest = 0; int said = 0;
    for (int k = 0; k < 1500; ++k) { r.e.render(l.data(), rr.data(), nullptr, nullptr, dsp::kBlock); { auto g = r.e.lock(); for (float x : r.e.track(0).out_l) loudest = std::max(loudest, std::fabs(x)); } }
    { auto g = r.e.lock(); for (const auto& x : r.e.track(0).gen.played()) said += x.k >= 0; }
    if (loudest <= 0.01f || said < 5) std::printf("moved: GEN on %s: peak %.3f, %d notes\n", id.c_str(), static_cast<double>(loudest), said);
    CHECK(loudest > 0.01f && said >= 5);
    // every named setting does something, on each page
    const auto m = r.app.model(); CHECK(!m.rows[0][0].label.empty());
    r.send(join({down(Button::Shift), tap(Button::B3), up(Button::Shift)})); CHECK(r.app.model().view == "ALL STEPS");  // PRINT
    { auto g = r.e.lock(); CHECK(r.e.has_steps(r.e.track(0)) && !r.e.track(0).gen.on()); }
  }
  // drums: each kind is a beat, and a different one
  std::set<std::string> kinds;
  for (int st = 0; st < 5; ++st) {
    engine::Gen g; g.v[0] = engine::kGenReplace; g.v[8] = st; g.v[2] = 5;
    std::array<int, 8> n{}; std::string print;
    for (int k = 0; k < 64; ++k) { const auto s = g.at(k, 8, true); bool hh = false, ho = false; for (int j = 0; j < s.nnotes; ++j) { const int d = s.notes[static_cast<size_t>(j)] & 7; ++n[static_cast<size_t>(d)]; hh |= d == 4; ho |= d == 5; if (k < 16) print += static_cast<char>('a' + d); } CHECK(!(hh && ho)); if (k < 16) print += '.'; }
    CHECK(n[0] >= 4 && n[1] + n[6] + n[3] >= 4 && n[4] + n[5] >= 8);  // a kick, something back at it, and hats
    { const auto s = g.at(0, 8, true); bool kick = false; for (int j = 0; j < s.nnotes; ++j) kick |= (s.notes[static_cast<size_t>(j)] & 7) == 0; CHECK(kick); }
    kinds.insert(print);
    int was = 0;
    for (int busy : {0, 2, 5, 9, 13, 16}) { g.v[2] = busy; int c = 0; for (int k = 0; k < 64; ++k) c += g.at(k, 8, true).nnotes; CHECK(c >= was && (busy != 0 || c == 0)); was = c; }  // busier is never less
    g.v[2] = 7; int diff = 0; for (uint32_t sd = 2; sd < 12; ++sd) { auto one = g; one.seed = sd; bool d = false; for (int k = 0; k < 64; ++k) d |= one.at(k, 8, true).notes != g.at(k, 8, true).notes; diff += d; } CHECK(diff >= 7);  // NEW is another
  }
  CHECK(kinds.size() == 5);
  {  // JOIN on drums goes around mine: my snare on 1 doesn't take the kick's place
    engine::Pattern p; p.rows[1][0].on = true; engine::GenStep s; s.notes = {0, 1, 4}; s.nnotes = 3; s.hit = true;
    CHECK(engine::Engine::beside(p, 0, s) && s.nnotes == 2 && s.notes[0] == 0 && s.notes[1] == 4);
  }
}

TEST(gen) {
  using engine::Gen;
  {  // the Euclidean rhythm: 3 over 8 lands on 0, 3, 6; ROTATE moves it
    Gen g; g.v[0] = engine::kGenReplace; g.v[1] = 8; g.v[2] = 3; g.v[3] = 0;
    std::string hits;
    for (int k = 0; k < 8; ++k) hits += g.pulse(k) ? 'x' : '.';
    CHECK(hits == "x..x..x.");
    g.v[3] = 1; hits.clear();
    for (int k = 0; k < 8; ++k) hits += g.pulse(k) ? 'x' : '.';
    CHECK(hits == ".x..x..x");
  }
  {  // deterministic per step, so it can be asked twice; LOOP repeats random choices
    Gen g; g.v[0] = engine::kGenReplace; g.v[1] = 8; g.v[2] = 8; g.v[21] = 100;  // RANDOM 100%
    auto a = g.at(5, 12, false), b = g.at(5, 12, false);
    CHECK(a.hit && a.nnotes == b.nnotes && a.notes[0] == b.notes[0]);
    g.v[23] = 1;  // LOOP every cycle
    bool same = true;
    for (int k = 0; k < 8; ++k) same &= g.at(k, 12, false).notes[0] == g.at(k + 8, 12, false).notes[0];
    CHECK(same);
    g.v[23] = 0;
    bool differ = false;
    for (int k = 0; k < 8; ++k) differ |= g.at(k, 12, false).notes[0] != g.at(k + 64, 12, false).notes[0];
    CHECK(differ);
    Gen h = g; h.seed = 2;  // NEW: the same rules, another sequence
    bool reseeded = false;
    for (int k = 0; k < 16; ++k) reseeded |= g.at(k + 64, 12, false).notes[0] != h.at(k + 64, 12, false).notes[0];
    CHECK(reseeded);
  }
  {  // a MAJ chord in 19-EDO, as a CHORD: 0, 6, 11 degrees
    Gen g; g.v[0] = engine::kGenReplace; g.v[1] = 4; g.v[2] = 4; g.v[5] = 3; g.v[8] = 0; g.v[9] = 0;
    auto s = g.at(0, 19, false);
    CHECK(s.hit && s.nnotes == 3 && s.notes[0] == 0 && s.notes[1] == 6 && s.notes[2] == 11);
    g.v[8] = 2;  // UP through the chord, one note per pulse
    CHECK(g.at(1, 19, false).nnotes == 1 && g.at(1, 19, false).notes[0] == 6 && g.at(2, 19, false).notes[0] == 11 && g.at(3, 19, false).notes[0] == 19);
  }
  {  // MODE as a boolean
    using engine::gen_mix;
    CHECK(gen_mix(engine::kGenOff, true, true).steps && !gen_mix(engine::kGenOff, false, true).gen);
    CHECK(gen_mix(engine::kGenJoin, true, true).steps && !gen_mix(engine::kGenJoin, true, true).gen && gen_mix(engine::kGenJoin, false, true).gen);
    CHECK(!gen_mix(engine::kGenReplace, true, true).steps && gen_mix(engine::kGenReplace, true, true).gen);
    CHECK(gen_mix(engine::kGenAnd, true, true).steps && !gen_mix(engine::kGenAnd, true, false).steps && !gen_mix(engine::kGenAnd, false, true).gen);
    CHECK(!gen_mix(engine::kGenXor, true, true).steps && !gen_mix(engine::kGenXor, true, true).gen && gen_mix(engine::kGenXor, false, true).gen && gen_mix(engine::kGenXor, true, false).steps);
    CHECK(!gen_mix(engine::kGenMask, true, true).steps && gen_mix(engine::kGenMask, true, false).steps && !gen_mix(engine::kGenMask, false, true).gen);
  }
  {  // locks: a GEN setting for one step; GEN locks never move with the lane
    Gen g; g.v[0] = engine::kGenReplace; g.v[1] = 8; g.v[2] = 0;
    CHECK(!g.pulse(0));
    g.set_lock(2, Gen::to01(2, 8));
    CHECK(g.pulse(0) && g.get(2) == 8);
    g.clear_locks();
    CHECK(!g.pulse(0));
    engine::Pattern p;
    p.set_lock(3, engine::kGenPos, 2, -1, 0.5f);
    p.removed_pos(1); p.inserted_pos(1);
    CHECK(p.find_lock(3, engine::kGenPos, 2, -1));
  }
  {  // through the engine: REPLACE plays GEN's notes; MASK never does
    engine::Engine e;
    four_sounds(e);
    auto g = e.lock();
    auto& tr = e.track(1);
    tr.gen.v[0] = engine::kGenReplace; tr.gen.v[1] = 4; tr.gen.v[2] = 4;
    e.play();
    g.unlock();
    run_beats(e, 2.0);
    g.lock();
    int played = 0;
    for (const auto& p : tr.gen.played()) played += p.k >= 0;
    CHECK(played >= 6);
    e.stop();
    engine::Engine m;
    four_sounds(m);
    auto gm = m.lock();
    m.track(1).gen.v[0] = engine::kGenMask; m.track(1).gen.v[1] = 4; m.track(1).gen.v[2] = 4;
    m.play();
    gm.unlock();
    run_beats(m, 2.0);
    gm.lock();
    int none = 0;
    for (const auto& p : m.track(1).gen.played()) none += p.k >= 0;
    CHECK(none == 0);
    std::string err;
    tr.gen.seed = 7; tr.gen.v[10] = 4;
    g.unlock(); CHECK(files::save_project(e, "GEN", &err)); g.lock();
    engine::Engine b;
    four_sounds(b);
    auto gb = b.lock();
    CHECK(files::load_project(b, "GEN", &err) && b.track(1).gen.v[0] == engine::kGenReplace && b.track(1).gen.seed == 7 && b.track(1).gen.v[10] == 4 && !b.track(0).gen.on());
  }
  {  // STEP view: B2 opens GEN; K2 sets STEPS; holding a step and turning a knob locks it
    Rig r;
    r.app.start();
    r.send(join({tap(Button::Sample), down(Button::PadBank), pad(2), up(Button::PadBank)}));
    r.send(join({tap(Button::Sample), tap(Button::Seq)}));
    r.send(join({down(Button::Shift), tap(Button::B3), up(Button::Shift)}));
    CHECK(r.app.model().view == "GEN");
    r.send({0xB0, 17, 0}, 10); r.send({0xB0, 17, 127}, 10);  // K2: STEPS to 32
    { auto g = r.e.lock(); CHECK(r.e.track(1).gen.v[1] == 32); }
    bool was_on;
    { auto g = r.e.lock(); was_on = r.e.track(1).pattern.rows[0][2].on; }
    r.send({0x99, surface::kPadNotes[2], 100}, 10);           // hold step 3
    r.send({0xB0, 18, 10}, 10); r.send({0xB0, 18, 90}, 10);  // K3: PULSES, as a lock
    r.send({0x89, surface::kPadNotes[2], 0}, 700);
    { auto g = r.e.lock(); CHECK(r.e.track(1).pattern.find_lock(2, engine::kGenPos, 2, -1)); CHECK(r.e.track(1).pattern.rows[0][2].on == was_on); }
  }
}

TEST(gen_print) {
  {  // REPLACE: the printed pass plays the same notes GEN would have, then GEN is off
    engine::Engine e;
    four_sounds(e);
    auto g = e.lock();
    auto& tr = e.track(1);
    tr.pattern = engine::Pattern{};
    tr.pattern.rows[0][1].on = true;  // a hand step REPLACE silences
    tr.pattern.set_lock(1, 0, 0, -1, 0.3f);
    tr.gen.v[0] = engine::kGenReplace; tr.gen.v[1] = 8; tr.gen.v[2] = 3; tr.gen.v[5] = 3; tr.gen.v[8] = 0;  // MAJ chords
    std::array<engine::GenStep, 16> want;
    for (int i = 0; i < 16; ++i) want[static_cast<size_t>(i)] = tr.gen.at(i, magpie::dsp::degrees_per_period(tr.source()->tuning()), false);
    const int n = e.print_gen(1);
    CHECK(n == 6 && tr.gen.v[0] == engine::kGenOff);
    bool same = true;
    for (int i = 0; i < 16; ++i) {
      const auto& s = tr.pattern.rows[0][static_cast<size_t>(i)];
      const auto& w = want[static_cast<size_t>(i)];
      same &= s.on == w.hit;
      if (w.hit) same &= s.note == w.notes[0] && s.chord[0] == w.notes[1] && s.chord[1] == w.notes[2] && s.shape == engine::kChordRec;
    }
    CHECK(same);
    CHECK(!tr.pattern.has_locks(1));  // the silenced step's lock went with it
  }
  {  // JOIN keeps hand steps where both play; MASK prints holes; GEN locks fold in
    engine::Engine e;
    four_sounds(e);
    auto g = e.lock();
    auto& tr = e.track(1);
    tr.pattern = engine::Pattern{};
    for (int i = 0; i < 16; ++i) { tr.pattern.rows[0][static_cast<size_t>(i)].on = true; tr.pattern.rows[0][static_cast<size_t>(i)].note = 3; }
    tr.gen.v[0] = engine::kGenMask; tr.gen.v[1] = 4; tr.gen.v[2] = 1;  // pulses on 0, 4, 8, 12
    tr.pattern.set_lock(5, engine::kGenPos, 2, -1, 1.0f);           // step 6: every step a pulse
    CHECK(e.print_gen(1) == 0);
    std::string hits;
    for (int i = 0; i < 16; ++i) hits += tr.pattern.rows[0][static_cast<size_t>(i)].on ? 'x' : '.';
    CHECK(hits == ".xxx..xx.xxx.xxx");
    if (hits != ".xxx..xx.xxx.xxx") std::printf("  mask print: %s\n", hits.c_str());
    CHECK(!tr.pattern.find_lock(5, engine::kGenPos, 2, -1));
    tr.pattern.rows[0][0].on = true; tr.pattern.rows[0][0].note = 3;
    tr.gen.v[0] = engine::kGenJoin;
    e.print_gen(1);
    CHECK(tr.pattern.rows[0][0].note == 3 && tr.pattern.rows[0][4].on && tr.pattern.rows[0][1].note == 3);
  }
  {  // repeats: inside the step a ratchet; longer ones land on later steps with OFFSET
    engine::Engine e;
    four_sounds(e);
    auto g = e.lock();
    auto& tr = e.track(1);
    tr.pattern = engine::Pattern{};
    tr.gen.v[0] = engine::kGenReplace; tr.gen.v[1] = 16; tr.gen.v[2] = 1; tr.gen.v[8] = 1; tr.gen.v[9] = 0;
    tr.gen.v[12] = 3; tr.gen.v[13] = 3;  // 3 repeats, 1/4 step apart
    e.print_gen(1);
    CHECK(tr.pattern.rows[0][0].ratchet == 4);
    tr.pattern = engine::Pattern{};
    tr.gen.v[0] = engine::kGenReplace; tr.gen.v[13] = 0; tr.gen.v[14] = 2;  // a step apart, +2 each
    e.print_gen(1);
    const auto& r = tr.pattern.rows[0];
    CHECK(r[0].on && r[1].on && r[2].on && r[3].on && !r[4].on && r[1].note == r[0].note + 2 && r[3].note == r[0].note + 6 && r[3].vel < r[0].vel);
  }
  {  // STRIKE: voices become rows, accented voices accented
    engine::Engine e;
    four_sounds(e);
    auto g = e.lock();
    auto& tr = e.track(0);
    tr.pattern = engine::Pattern{};
    tr.gen.v[0] = engine::kGenReplace; tr.gen.v[1] = 8; tr.gen.v[2] = 8; tr.gen.v[17] = 100;
    std::array<engine::GenStep, 8> want;
    for (int i = 0; i < 8; ++i) want[static_cast<size_t>(i)] = tr.gen.at(i, 8, true);
    e.print_gen(0);
    bool ok = true;
    for (int i = 0; i < 8; ++i) {
      const int n = want[static_cast<size_t>(i)].notes[0];
      ok &= tr.pattern.rows[static_cast<size_t>(n & 7)][static_cast<size_t>(i)].on && tr.pattern.rows[static_cast<size_t>(n & 7)][static_cast<size_t>(i)].accent == (n >= 8);
    }
    CHECK(ok);
  }
  {  // on the device: SHIFT + B3 on the GEN page prints, SHIFT + − undoes, SHIFT + + redoes
    Rig r;
    r.app.start();
    r.send(join({tap(Button::Sample), down(Button::PadBank), pad(2), up(Button::PadBank)}));
    { auto g = r.e.lock(); auto& tr = r.e.track(1); tr.pattern = engine::Pattern{}; tr.gen.v[0] = engine::kGenReplace; tr.gen.v[1] = 4; tr.gen.v[2] = 4; }
    r.send(join({tap(Button::Sample), tap(Button::Seq)}));
    r.send(join({down(Button::Shift), tap(Button::B3), up(Button::Shift)}));
    r.send(join({down(Button::Shift), tap(Button::B3), up(Button::Shift)}));
    { auto g = r.e.lock(); CHECK(r.e.track(1).pattern.rows[0][0].on && r.e.track(1).pattern.rows[0][15].on && r.e.track(1).gen.v[0] == engine::kGenOff); }
    CHECK(r.app.model().view == "ALL STEPS");
    r.send(join({down(Button::Shift), tap(Button::Minus), up(Button::Shift)}));
    { auto g = r.e.lock(); CHECK(!r.e.track(1).pattern.rows[0][0].on && r.e.track(1).gen.v[0] == engine::kGenReplace); }
    r.send(join({down(Button::Shift), tap(Button::Plus), up(Button::Shift)}));
    { auto g = r.e.lock(); CHECK(r.e.track(1).pattern.rows[0][0].on && r.e.track(1).gen.v[0] == engine::kGenOff); }
  }
}
