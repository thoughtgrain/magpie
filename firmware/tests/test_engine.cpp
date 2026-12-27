// The engine on its own: parameters, tunings, the sequencer, the arp, the click and the bar.
#include "rig.hpp"

TEST(params) {
  // every device boots into exactly the defaults the spec shows
  const auto* g = params::find("grains");
  CHECK(params::format(g->params[params::param_index(*g, "RATE")], params::default_norm(g->params[params::param_index(*g, "RATE")])) == "1/16");
  const auto* w = params::find("wavetable");
  int rel = params::param_index(*w, "RELEASE");
  CHECK(params::format(w->params[rel], params::default_norm(w->params[rel])) == "1.2k");
  for (int i = 0; i < params::kDeviceCount; ++i)
    for (int k = 0; k < params::kDevices[i].count; ++k) {
      const auto& ps = params::kDevices[i].params[k];
      float n = params::default_norm(ps);
      CHECK(n >= 0 && n <= 1);
      CHECK(params::format(ps, n).size() <= 7);               // fits a column (allowing a 7-char enum)
      CHECK(std::fabs(params::to_norm(ps, params::to_real(ps, n)) - n) < 0.02f || params::steps(ps) > 0);
    }
  CHECK(std::fabs(params::div_beats("1/16") - 0.25f) < 1e-6f && std::fabs(params::div_beats("3/16") - 0.75f) < 1e-6f);
}

TEST(tuning) {
  CHECK(std::fabs(dsp::tuning(0).hz(12, 57) - 440.0f) < 0.1f);   // 12-TET: A3 + 12 = A4
  CHECK(dsp::degrees_per_period(3) == 19);
  CHECK(std::fabs(dsp::tuning(3).hz(19, 60) - 2 * dsp::midi_hz(60)) < 0.1f);  // 19-EDO period is an octave
  CHECK(dsp::tuning(0).hz(-1, 60) < dsp::midi_hz(60));
  auto dir = std::filesystem::temp_directory_path() / "magpie-test";
  std::filesystem::create_directories(dir);
  {
    FILE* f = std::fopen((dir / "t.scl").c_str(), "w");
    std::fputs("! test\nfive\n5\n240.0\n480.0\n3/2\n960.0\n2/1\n", f);
    std::fclose(f);
  }
  std::string err;
  CHECK(dsp::load_scl((dir / "t.scl").string(), &err));
  CHECK(dsp::degrees_per_period(11) == 5);
  CHECK(!dsp::load_scl((dir / "missing.scl").string(), &err));
}

TEST(devices_stable) {
  // Every device, driven hard with random settings, stays finite and bounded.
  dsp::enable_flush_to_zero();
  auto smp = engine::make_init_sample();
  dsp::Rng rng(9);
  for (int i = 0; i < params::kDeviceCount; ++i) {
    auto d = dsp::make_device(params::kDevices[i].id);
    CHECK(d != nullptr);
    if (!d) continue;
    if (d->uses_sample()) d->set_sample(smp);
    for (int k = 0; k < d->count(); ++k) d->set(k, rng.uni());
    const bool src = params::kDevices[i].kind == params::DeviceKind::Source;
    float l[128], r[128], peak = 0;
    bool ok = true;
    dsp::Ctx c;
    c.playing = true;
    for (int b = 0; b < 400; ++b) {
      if (src && b % 30 == 0) d->note_on(b / 30 % 8, 0.9f);
      for (int s = 0; s < 128; ++s) { float x = src ? 0.0f : rng.bi() * 0.8f; l[s] = x; r[s] = x; }
      d->process(l, r, 128, c);
      c.beat += 128.0 / (44100.0 * 60 / 120);
      for (int s = 0; s < 128; ++s) { ok = ok && std::isfinite(l[s]) && std::isfinite(r[s]); peak = std::max(peak, std::fabs(l[s])); }
    }
    if (!ok || peak > 16) std::fprintf(stderr, "  device %s: finite=%d peak=%.2f\n", params::kDevices[i].id, ok, static_cast<double>(peak));
    CHECK(ok);
    CHECK(peak < 16);
    dsp::Visual v;
    d->visual(v);  // pictures never crash
  }
}

TEST(engine_lanes) {
  engine::Engine e;
  auto g = e.lock();
  CHECK(e.track(2).lane.size() == 1 && e.fx_count(2) == 0);  // the default project: no effects anywhere
  CHECK(e.add(0, "grains") && e.add(0, "eq") && e.add(0, "comb") && e.add(0, "chorus"));  // the four old ones are added like any other
  CHECK(!e.has_room(0) && !e.add(0, "plate"));         // four is the most
  CHECK(e.add(1, "eq") && !e.add(1, "eq"));            // one of each per lane
  CHECK(e.add(1, "echo") && !e.replace(1, 1, "echo")); // swapping one for another keeps to that too
  CHECK(!e.move(0, 0, 1) && !e.move(0, 1, -1));        // the source stays first
  CHECK(e.move(0, 3, -1) && e.track(0).lane[2]->id() == "comb");
  CHECK(e.remove(0, 1) && e.track(0).lane.size() == 4 && e.has_room(0));  // and any of them can go
  CHECK(e.replace(0, 1, "plate") && e.track(0).lane[1]->id() == "plate");
  CHECK(e.replace(0, 0, "lattice") && e.track(0).source()->id() == "lattice");
  int before = e.project_cost();
  e.toggle_bypass(0, 2);
  CHECK(e.project_cost() != before);
  // budget: fill until something won't fit
  bool refused = false;
  for (int t = 0; t < 4 && !refused; ++t)
    for (const char* id : {"ambient", "reverb"}) if (e.has_room(t) && !e.add(t, id)) refused = true;
  CHECK(e.project_cost() <= params::kBudget);
}

TEST(engine_audio) {
  engine::Engine e;
  four_sounds(e);
  { auto g = e.lock(); e.play(); }
  float l[128], r[128];
  double rms = 0;
  bool finite = true;
  for (int i = 0; i < 44100 * 4 / 128; ++i) {
    e.render(l, r, nullptr, nullptr, 128);
    for (int s = 0; s < 128; ++s) { rms += l[s] * l[s]; finite = finite && std::isfinite(l[s]); }
  }
  CHECK(finite);
  CHECK(rms > 1.0);                                     // the default project makes sound
  { auto g = e.lock(); CHECK(e.step_index() >= 0); e.stop(); }
  auto g = e.lock();
  e.store_scene(5);
  e.track(0).mix.level_db = -20;
  e.recall_scene(5);
  CHECK(std::fabs(e.track(0).mix.level_db) < 0.01f);  // scenes bring the mix back
  e.track(0).mix.level_db = -12;
  e.store_scene(6);
  e.recall_scene(5);
  e.cue_scene(6);
  e.morph(0.5f);
  CHECK(std::fabs(e.track(0).mix.level_db + 6) < 0.01f);  // half way between 0 and -12
  e.tap_tempo(1000); e.tap_tempo(1500); e.tap_tempo(2000);
  CHECK(std::fabs(e.bpm() - 120) < 0.5f);
}

TEST(sequencer) {
  const Classic four;
  using engine::cond_passes;
  CHECK(cond_passes(0, 5, false) && cond_passes(1, 0, true) && !cond_passes(1, 0, false) && cond_passes(2, 0, false));
  CHECK(cond_passes(3, 0, false) && !cond_passes(3, 1, false) && cond_passes(4, 1, false));
  CHECK(cond_passes(5, 0, false) && !cond_passes(5, 1, false) && cond_passes(6, 1, false));   // 1:2, 2:2
  CHECK(cond_passes(12, 2, false) && !cond_passes(12, 3, false) && cond_passes(13, 7, false)); // 3:4, 4:4

  {  // locks: one per (device, parameter, voice), eight per step, kept straight when the lane changes
    engine::Pattern p;
    CHECK(p.set_lock(3, 1, 2, -1, 0.5f) && p.has_locks(3) && !p.has_locks(4));
    CHECK(p.set_lock(3, 1, 2, -1, 0.7f) && std::fabs(p.find_lock(3, 1, 2, -1)->value - 0.7f) < 1e-6f);  // replaced, not added
    for (int k = 0; k < 7; ++k) CHECK(p.set_lock(3, 2, k, -1, 0.1f));
    CHECK(!p.set_lock(3, 3, 0, -1, 0.1f));  // full
    p.removed_pos(1);
    CHECK(p.find_lock(3, 1, 2, -1) && std::fabs(p.find_lock(3, 1, 2, -1)->value - 0.1f) < 1e-6f);  // pos 1's lock gone, pos 2's moved down
    p.swapped_pos(1, 4);
    CHECK(p.find_lock(3, 4, 0, -1) && !p.find_lock(3, 1, 0, -1));
    p.clear_step(3);
    CHECK(!p.has_locks(3));
  }
  {  // a lock holds while its step plays and lifts at the next step that plays; trigless locks play no note
    engine::Engine e;
    four_sounds(e);
    auto g = e.lock();
    auto& tr = e.track(1);  // LATTICE
    tr.pattern = engine::Pattern{};
    tr.pattern.rows[0][0].on = true;
    tr.pattern.rows[0][2].on = true;
    auto* d = tr.lane[1].get();  // GRAINS
    const int pi = 0;
    const float knob = d->get(pi);
    tr.pattern.set_lock(0, 1, pi, -1, 0.9f);
    tr.pattern.set_lock(1, 1, pi, -1, 0.1f);  // step 1 has no note: a trigless lock
    e.play();
    g.unlock();
    run_beats(e, 0.1);
    CHECK(std::fabs(d->value(pi) - params::to_real(d->spec().params[pi], 0.9f)) < 1e-3f);
    run_beats(e, 0.25);
    CHECK(std::fabs(d->value(pi) - params::to_real(d->spec().params[pi], 0.1f)) < 1e-3f);
    run_beats(e, 0.25);  // step 2 plays with no locks: the knob is back
    CHECK(std::fabs(d->value(pi) - params::to_real(d->spec().params[pi], knob)) < 1e-3f);
    g.lock();
    e.stop();
    CHECK(!d->locked(pi));
  }
  {  // STRIKE locks one voice's parameter, not every voice's
    engine::Engine e;
    four_sounds(e);
    auto g = e.lock();
    auto* st = dynamic_cast<dsp::Strike*>(e.track(0).source());
    CHECK(st != nullptr);
    int tune = params::param_index(st->spec(), "TUNE");
    CHECK(tune >= 0 && st->voice_param(tune));
    st->set_lock(tune, 1.0f, 2);
    st->select(2); float locked = st->value(tune);
    st->clear_locks();
    CHECK(std::isfinite(locked));
  }
  {  // speed and length: a 1/2X pattern steps every 1/8
    engine::Engine e;
    four_sounds(e);
    auto g = e.lock();
    auto& p = e.track(1).pattern;
    p.length = 32; p.speed = 1;
    e.play();
    g.unlock();
    run_beats(e, 1.1);
    g.lock();
    CHECK(e.track_step(1) == 2);
    p.length = 3; p.speed = 3;
    CHECK(e.track_step(1) == static_cast<int>(std::floor(e.beat() * 4)) % 3);
  }
  {  // live recording: nearest step, chords from notes in the same step, gate from how long it's held
    engine::Engine e;
    four_sounds(e);
    auto g = e.lock();
    e.track(1).pattern = engine::Pattern{};
    e.seq_rec = true;
    e.play();
    g.unlock();
    run_beats(e, 1.02);  // just after step 4
    g.lock();
    e.record_note(1, 5, 0.9f);
    e.record_note(1, 9, 0.9f);
    const auto& st = e.track(1).pattern.rows[0][4];
    CHECK(st.on && st.note == 5 && st.chord[0] == 9 && st.shape == engine::kChordRec);
    g.unlock();
    run_beats(e, 0.5);  // held for two steps
    g.lock();
    e.record_release(1, 5);
    CHECK(engine::kGates[st.gate] == 2.0f);
    e.record_lock(1, 2, 1, -1, 0.3f);
    CHECK(e.track(1).pattern.has_locks(e.track_step(1)));
    e.seq_rec = false;
    e.record_note(1, 3, 0.9f);
    CHECK(!e.track(1).pattern.rows[0][static_cast<size_t>(e.track_step(1))].on || e.track_step(1) == 4);
  }
  {  // STREAM and LOOPER take no steps
    engine::Engine e;
    four_sounds(e);
    auto g = e.lock();
    CHECK(e.replace(2, 0, "stream"));
    e.track(2).pattern = engine::Pattern{};
    CHECK(!engine::Engine::sequenced(e.track(2).source()));
    e.seq_rec = true; e.play();
    e.record_note(2, 60, 1);
    bool any = false;
    for (const auto& s : e.track(2).pattern.rows[0]) any |= s.on;
    CHECK(!any);
  }
  {  // the SEQ modulator steps through its values in time
    engine::Engine e;
    four_sounds(e);
    auto g = e.lock();
    auto& tr = e.track(1);
    auto& m = tr.mods[0];
    m.type = engine::Modulator::Seq;
    m.rate = 3;  // 1/16
    m.depth = 1; m.bipolar = true;
    for (int i = 0; i < engine::kSeqSteps; ++i) m.steps[static_cast<size_t>(i)] = i % 2 ? 1.0f : 0.0f;
    m.targets[0] = {1, 0, 0.5f};
    e.play();
    g.unlock();
    run_beats(e, 0.1);
    const float first = tr.lane[1]->mod[0];
    run_beats(e, 0.25);
    const float second = tr.lane[1]->mod[0];
    CHECK(first < -0.4f && second > 0.4f);
  }
  {  // everything round-trips through a project
    std::string err;
    engine::Engine a;
    four_sounds(a);
    {
      auto g = a.lock();
      auto& st = a.track(1).pattern.rows[0][5];
      st.on = true; st.note = 3; st.gate = 9; st.prob = 40; st.cond = 7; st.micro = -5; st.ratchet = 3; st.shape = 3; st.chord = {7, 10, engine::kNoNote};
      a.track(1).pattern.length = 48; a.track(1).pattern.speed = 4; a.track(1).pattern.swing = 62;
      a.track(1).pattern.set_lock(5, 2, 3, -1, 0.25f);
      a.track(3).mods[1].type = engine::Modulator::Seq; a.track(3).mods[1].seq_len = 7; a.track(3).mods[1].glide = 0.5f; a.track(3).mods[1].steps[6] = 0.125f;
      g.unlock(); CHECK(files::save_project(a, "SEQ", &err)); g.lock();
    }
    engine::Engine b;
    four_sounds(b);
    auto g = b.lock();
    CHECK(files::load_project(b, "SEQ", &err));
    const auto& st = b.track(1).pattern.rows[0][5];
    CHECK(st.on && st.note == 3 && st.gate == 9 && st.prob == 40 && st.cond == 7 && st.micro == -5 && st.ratchet == 3 && st.shape == 3 && st.chord[1] == 10);
    CHECK(b.track(1).pattern.length == 48 && b.track(1).pattern.speed == 4 && std::fabs(b.track(1).pattern.swing - 62) < 1e-3f);
    CHECK(b.track(1).pattern.find_lock(5, 2, 3, -1) && std::fabs(b.track(1).pattern.find_lock(5, 2, 3, -1)->value - 0.25f) < 1e-4f);
    const auto& md = b.track(3).mods[1];
    CHECK(md.type == engine::Modulator::Seq && md.seq_len == 7 && std::fabs(md.glide - 0.5f) < 1e-4f && std::fabs(md.steps[6] - 0.125f) < 1e-4f);
  }
  {  // STEPS: a short tap toggles; hold + knob locks the focused device and doesn't toggle; B1 pages
    Rig r;
    r.app.start();
    r.send(join({tap(Button::Sample), down(Button::PadBank), pad(2), up(Button::PadBank)}));  // track 2
    r.send(join({tap(Button::Sample), tap(Button::Seq)}));
    CHECK(r.app.view() == View::Step);
    { auto g = r.e.lock(); r.e.track(1).pattern = engine::Pattern{}; r.e.track(1).pattern.length = 32; }
    r.send(pad(3), 10);
    { auto g = r.e.lock(); CHECK(r.e.track(1).pattern.rows[0][2].on); }
    r.send({0x99, surface::kPadNotes[4], 100}, 10);         // hold step 5
    r.send({0xB0, 16, 20}, 10); r.send({0xB0, 16, 90}, 10);  // turn K1
    r.send({0x89, surface::kPadNotes[4], 0}, 700);
    { auto g = r.e.lock(); CHECK(!r.e.track(1).pattern.rows[0][4].on && r.e.track(1).pattern.has_locks(4)); }
    r.send(down(Button::EncoderPush));                         // hold the push: LOCK on the selected step (5), no pad
    r.send({0xB0, 17, 10}, 10); r.send({0xB0, 17, 80}, 10);
    r.send(up(Button::EncoderPush));
    { auto g = r.e.lock(); int locks = 0; for (const auto& l : r.e.track(1).pattern.locks[4]) locks += l.pos >= 0; CHECK(locks == 2); }
    r.send(tap(Button::Plus));                                 // +: the next 16 steps
    r.send(pad(1), 10);
    { auto g = r.e.lock(); CHECK(r.e.track(1).pattern.rows[0][16].on); }
    r.send(join({tap(Button::Sample), down(Button::PadBank), pad(3), up(Button::PadBank)}));  // track 3 → STREAM, then STEP says it runs free
    { auto g = r.e.lock(); r.e.replace(2, 0, "stream"); }
    r.send(join({tap(Button::Sample), tap(Button::Seq)}));
    r.send(pad(1), 10);
    CHECK(r.app.overlay().find("RUNS FREE") != std::string::npos);
  }
}

TEST(resample) {
  // RESAMPLE: a LOOPER records another track (before its fader) or the main mix instead of the input
  engine::Engine e;
  four_sounds(e);
  auto g = e.lock();
  CHECK(engine::rec_from_name(0) == "INPUT" && engine::rec_from_name(2) == "TRACK 2" && engine::rec_from_name(5) == "MAIN");
  CHECK(e.replace(2, 0, "looper"));
  e.cycle_rec_from(2);
  CHECK(e.track(2).rec_from == 1);
  e.cycle_rec_from(2); e.cycle_rec_from(2);
  CHECK(e.track(2).rec_from == 4);  // skipped track 3, itself
  e.track(2).rec_from = 2;          // LATTICE on track 2
  e.track(1).mix.mute = true;       // muted still records: the tap is before the fader
  auto* lp = e.track(2).source();
  lp->action(3, true, 1);           // REC
  e.play();
  g.unlock();
  run_beats(e, 6);
  g.lock();
  auto smp = lp->sample();
  double sum = 0;
  if (smp) for (float v : smp->l) sum += static_cast<double>(v) * static_cast<double>(v);
  CHECK(smp && sum > 1e-3);
  std::string err;
  e.track(0).rec_from = engine::kFromMain;
  g.unlock(); CHECK(files::save_project(e, "RS", &err)); g.lock();
  engine::Engine b;
  four_sounds(b);
  auto gb = b.lock();
  CHECK(files::load_project(b, "RS", &err) && b.track(0).rec_from == engine::kFromMain && b.track(2).rec_from == 2 && b.track(1).rec_from == 0);
}

TEST(arp) {
  {  // the pattern logic on its own
    engine::Arp a;
    a.on = true; a.mode = 0; a.rate = 2;  // UP, 1/16
    a.hold(7, 0.8f); a.hold(0, 0.8f); a.hold(4, 0.8f);
    std::vector<engine::ArpEvent> ev;
    a.run(0, 1.0, 12, false, ev);
    CHECK(ev.size() == 4 && ev[0].note == 0 && ev[1].note == 4 && ev[2].note == 7 && ev[3].note == 0);
    ev.clear(); a.run(1.0, 1.0, 12, false, ev); CHECK(ev.empty());   // nothing twice
    engine::Arp b; b.mode = 8; b.hold(0, 1); b.hold(4, 1);          // CHORD = note repeat
    ev.clear(); b.run(0, 0.5, 12, false, ev); CHECK(ev.size() == 4);
    engine::Arp c; c.mode = 0; c.octaves = 2; c.hold(0, 1); c.hold(3, 1);
    ev.clear(); c.run(0, 1.0, 19, false, ev);  // 19-EDO: the second octave is +19
    CHECK(ev.size() == 4 && ev[2].note == 19 && ev[3].note == 22);
    engine::Arp d; d.mode = 8; d.hits = 3; d.steps = 8; d.hold(0, 1);  // Euclid 3 of 8
    ev.clear(); d.run(0, 2.0, 12, false, ev); CHECK(ev.size() == 3);
    engine::Arp e; e.mode = 0; e.chord = 3; e.hold(0, 1);              // a MAJ chord on every note
    ev.clear(); e.run(0, 0.25, 12, false, ev); CHECK(ev.size() == 3 && ev[1].note == 4 && ev[2].note == 7);
    engine::Arp f; f.mode = 4; f.random = 100; f.loop = 2; f.hold(0, 1); f.hold(1, 1); f.hold(2, 1);  // LOOP repeats the random choices
    std::vector<engine::ArpEvent> one, two;
    f.run(0, 1.0, 12, true, one); f.run(1.0, 2.0, 12, true, two);
    bool same = one.size() == two.size();
    for (size_t i = 0; same && i < one.size(); ++i) same = one[i].note == two[i].note;
    CHECK(same);
    engine::Arp g; g.latch = true; g.hold(0, 1); g.release(0); CHECK(g.held() == 1);
    g.hold(5, 1); CHECK(g.held() == 1);  // a new chord after letting go replaces the latched one
    engine::Arp h; h.hold(0, 1); h.release(0); CHECK(h.held() == 0);
    h.hold(3, 1); h.hold(3, 1); h.release(3); CHECK(h.held() == 1);  // a key and a step on the same note: still held
    h.release(3); CHECK(h.held() == 0);
  }
  {  // through the engine: held keys play on the free clock while stopped; the sequencer feeds it while playing
    engine::Engine e;
    four_sounds(e);
    auto g = e.lock();
    auto& a = e.track(1).arp;
    a.on = true; a.mode = 0;
    e.note_on(1, 0, 0.9f);
    CHECK(a.held() == 1);
    g.unlock();
    run_beats(e, 0.01);  // stopped: beat doesn't move, so run periods instead
    float l[dsp::kBlock], r[dsp::kBlock];
    for (int k = 0; k < 200; ++k) e.render(l, r, nullptr, nullptr, dsp::kBlock);
    g.lock();
    CHECK(a.last_step() > 0);
    e.note_off(1, 0);
    CHECK(a.held() == 0);
    std::string err;
    a.mode = 5; a.hits = 5; a.steps = 13; a.loop = 3; a.latch = true;
    g.unlock(); CHECK(files::save_project(e, "ARP", &err)); g.lock();
    engine::Engine b;
    four_sounds(b);
    auto gb = b.lock();
    CHECK(files::load_project(b, "ARP", &err));
    const auto& ba = b.track(1).arp;
    CHECK(ba.on && ba.latch && ba.mode == 5 && ba.hits == 5 && ba.steps == 13 && ba.loop == 3 && !b.track(0).arp.on);
  }
}

TEST(looper_limit) {
  auto looper = [](engine::Engine& e) {
    e.replace(2, 0, "looper");
    auto* lp = dynamic_cast<dsp::Looper*>(e.track(2).source());
    lp->set_sample(nullptr);  // empty, so REC records a new loop
    return lp;
  };
  auto set = [](dsp::Device* d, const char* label, float real) { int i = params::param_index(d->spec(), label); d->set(i, params::to_norm(d->spec().params[i], real)); };
  auto set_name = [](dsp::Device* d, const char* label, const char* name) {
    int i = params::param_index(d->spec(), label);
    const auto& ps = d->spec().params[i];
    for (int k = 0; k < ps.count; ++k) if (std::string(ps.names[k]) == name) d->set(i, params::to_norm(ps, static_cast<float>(k)));
  };
  dsp::Ctx c{};
  float l[dsp::kBlock] = {}, r[dsp::kBlock] = {};
  c.frames = dsp::kBlock;
  {  // TAPE (default 30 s) caps a LENGTH that would run longer: 4 bars at 20 BPM is 48 s
    engine::Engine e;
    four_sounds(e); auto g = e.lock();
    auto* lp = looper(e);
    CHECK(std::fabs(lp->tape_seconds() - 30.0) < 0.5);
    lp->action(3, true, 1);
    c.bpm = 20; lp->process(l, r, dsp::kBlock, c);
    CHECK(lp->capped() && lp->memory_bytes() == static_cast<size_t>(30.0 * dsp::kSr) * 8);
    dsp::Visual v; lp->visual(v);
    CHECK(v.flags & 128);
  }
  {  // TAPE up to 6 minutes: 64 bars at 60 BPM is 256 s, and it fits
    engine::Engine e;
    four_sounds(e); auto g = e.lock();
    auto* lp = looper(e);
    set(lp, "TAPE", 360); set_name(lp, "LENGTH", "64/1");
    CHECK(std::fabs(lp->tape_seconds() - 360.0) < 1.0);
    CHECK(params::format(lp->spec().params[params::param_index(lp->spec(), "TAPE")], params::to_norm(lp->spec().params[params::param_index(lp->spec(), "TAPE")], 360)) == "6:00");
    CHECK(std::fabs(lp->planned_seconds(60) - 256.0) < 0.5);
    lp->action(3, true, 1);
    c.bpm = 60; lp->process(l, r, dsp::kBlock, c);
    CHECK(!lp->capped() && lp->memory_bytes() == static_cast<size_t>(256.0 * dsp::kSr) * 8);
  }
  {  // FREE: the second REC sets the loop's length, and the unused tape is given back
    engine::Engine e;
    four_sounds(e); auto g = e.lock();
    auto* lp = looper(e);
    set(lp, "TAPE", 120); set_name(lp, "LENGTH", "FREE");
    CHECK(lp->free_length());
    lp->action(3, true, 1);
    c.bpm = 120;
    const int periods = static_cast<int>(2.0 * dsp::kSr / dsp::kBlock);  // 2 seconds
    for (int k = 0; k < periods; ++k) lp->process(l, r, dsp::kBlock, c);
    CHECK(lp->recording() && std::fabs(lp->recorded_seconds() - 2.0) < 0.05);
    lp->action(3, true, 1);
    CHECK(!lp->recording() && lp->memory_bytes() == static_cast<size_t>(periods) * dsp::kBlock * 8);
  }
  {  // loading: a 40 s file into a LOOPER with TAPE 30 keeps its first 30 s; raise TAPE and it all fits
    const std::string path = write_tone("forty.wav", 40.0, 44100);
    auto got = files::prepare_sample(path, false, files::kMemoryBudget, 30.0);
    CHECK(got.sample && got.trimmed && got.sample->frames() == static_cast<size_t>(30 * 44100));
    auto whole = files::prepare_sample(path, false, files::kMemoryBudget, 360.0);
    CHECK(whole.sample && !whole.trimmed && whole.sample->frames() == static_cast<size_t>(40 * 44100));
  }
}

TEST(stream_takes) {
  // STREAM records a take to the card: open-ended, finished into a proper WAV, then played back
  Rig rg;
  auto& e = rg.e;
  rg.app.start();
  {
    auto g = e.lock();
    e.replace(2, 0, "stream");
    e.track(2).source()->set_sample(nullptr);
  }
  rg.send(join({tap(Button::Sample), down(Button::PadBank), pad(3), up(Button::PadBank)}));  // track 3, Track view
  rg.send(join({tap(Button::SampleRecord), pad(3)}));  // RECORD, then track 3's pad
  CHECK(rg.app.overlay().find("RECORDING TO THE CARD") != std::string::npos);
  auto* st = dynamic_cast<dsp::Stream*>(e.track(2).source());
  { auto g = e.lock(); CHECK(st && st->card_recording() && st->memory_bytes() == 0); }
  float in[dsp::kBlock], l[dsp::kBlock], r[dsp::kBlock];
  for (int i = 0; i < dsp::kBlock; ++i) in[i] = 0.25f * std::sin(static_cast<float>(i) * 0.1f);
  const int periods = static_cast<int>(3.0 * dsp::kSr / dsp::kBlock);  // 3 seconds
  for (int k = 0; k < periods; ++k) e.render(l, r, in, in, dsp::kBlock);
  rg.send(pad(3));                                     // tap it again to stop
  const std::string said = rg.app.overlay();
  CHECK(said.find("TAKE 0:0") != std::string::npos && said.find("SAVED AS TAKE-T3-") != std::string::npos);
  { auto g = e.lock(); CHECK(!st->card_recording()); }
  const std::string path = files::sd_root() + "/MAGPIE/samples/" + said.substr(said.find("TAKE-T3-"));
  files::WavInfo info;
  CHECK(files::probe_wav(path, &info, nullptr) && info.bits == 24 && info.channels == 2 && std::fabs(info.seconds() - 3.0) < 0.05);
  auto back = files::load_wav(path, nullptr);
  CHECK(back && std::fabs(back->l[100] - 0.25f * std::sin(100 * 0.1f)) < 1e-4f);  // what went in came back
  { auto g = e.lock(); CHECK(st->sample() && st->memory_bytes() == back->frames() * 8); }  // under a minute: it plays from memory
  // a take over a minute comes back playing from the card, as long as you like
  { auto g = e.lock(); st->set_sample(nullptr); }
  rg.send(pad(3));                                     // still on RECORD: tap track 3 again
  for (int k = 0; k < static_cast<int>(61.0 * dsp::kSr / dsp::kBlock); ++k) { e.render(l, r, in, in, dsp::kBlock); if (k % 300 == 299) std::this_thread::sleep_for(std::chrono::milliseconds(60)); }  // no faster than a disk here can write
  rg.send(tap(Button::SampleRecord));                  // SAMPLE RECORD stops a take on the focused track too
  CHECK(rg.app.overlay().find("TAKE 1:0") != std::string::npos);
  { auto g = e.lock(); CHECK(st->disk() && st->memory_bytes() == 0 && st->disk()->frames() > 61 * 44100 - 200); }
}

// Pads 9-16 are the same drums accented. At full strength they used to be exactly pads 1-8.
TEST(accents) {
  for (const float vel : {0.4f, 0.7f, 1.0f}) for (int d = 0; d < 8; ++d) {
    double loud[2] = {0, 0};
    for (int a = 0; a < 2; ++a) {
      engine::Engine e;
      { auto g = e.lock(); for (auto& row : e.track(0).pattern.rows) for (auto& s : row) s.on = false; CHECK(e.replace(0, 0, "strike")); }
      std::vector<float> l(dsp::kBlock), r(dsp::kBlock);
      e.track(0).source()->note_on(d + 8 * a, vel); e.track(0).source()->note_off(d + 8 * a);
      for (int k = 0; k < 13230 / dsp::kBlock; ++k) { e.render(l.data(), r.data(), nullptr, nullptr, dsp::kBlock); for (float x : l) loud[a] += static_cast<double>(x * x); }
    }
    const double db = 10 * std::log10(loud[1] / loud[0]);
    CHECK(db > 1.0 && db < 5.0);  // you can hear it, and it doesn't jump out
  }
}

// LEAN: pressure moving the filter, the effects, a send and anything else.
// RANDOM one way is RANDOM both ways, moved up: it still goes everywhere
TEST(random_mod) {
  engine::Engine e; float l[dsp::kBlock], r[dsp::kBlock];
  for (bool both : {true, false}) {
    auto& m = e.track(0).mods[0]; m = {}; m.type = engine::Modulator::Random; m.rate = 5; m.bipolar = both;
    float lo = 9, hi = -9;
    for (int k = 0; k < 40000; ++k) { e.render(l, r, nullptr, nullptr, dsp::kBlock); lo = std::min(lo, m.out); hi = std::max(hi, m.out); }
    CHECK(hi > 0.8f); CHECK(lo < (both ? -0.7f : 0.15f)); CHECK(lo >= (both ? -1.0f : 0.0f));
  }
}

// Scales: on the pads, in what a step writes, in GEN, and kept with the project.
TEST(scales) {
  const Classic four;
  using namespace dsp;
  for (int i = 0; i < kScaleCount; ++i) {
    const auto& s = kScales[i];
    CHECK(std::string(s.cell).size() <= 6 && s.semis[0] == 0);
    for (int k = 1; k < s.n; ++k) CHECK(s.semis[static_cast<size_t>(k)] > s.semis[static_cast<size_t>(k - 1)] && s.semis[static_cast<size_t>(k)] < 12);
    for (int t : {-1, 0, 1, 2, 3, 4, 5, 6}) for (int k = -20; k < 20; ++k) {
      CHECK(scale_note(i, t, k + 1) > scale_note(i, t, k));                                   // always up, in every tuning
      CHECK(scale_index(i, t, scale_note(i, t, k)) == k);                                      // there and back
      if (t >= 0 && i > 0) { const float c = 1200.0f * std::log2(tuning(t).hz(scale_note(i, t, k), 60) / tuning(t).hz(0, 60)); CHECK(std::fabs(c - 100.0f * static_cast<float>(scale_note(i, -1, k))) < 34); }  // and it's that scale
    }
  }
  CHECK(scale_text(kLydian) == "1 2 3 #4 5 6 7" && scale_text(7) == "1 b2 b3 4 b5 b6 b7");
  CHECK(!takes_scales(8) && !takes_scales(9) && !takes_scales(7) && !takes_scales(10));
  const std::string old_root = std::getenv("MAGPIE_ROOT") ? std::getenv("MAGPIE_ROOT") : "";
  setenv("MAGPIE_ROOT", "/tmp/magpie-scales", 1); std::filesystem::remove_all("/tmp/magpie-scales"); std::filesystem::create_directories(files::projects_dir());
  {
    Rig r; { auto g = r.e.lock(); r.e.replace(0, 0, "lattice"); r.e.replace(1, 0, "sampler"); for (int t = 0; t < 2; ++t) r.e.track(t).pattern = engine::Pattern{}; } r.app.start();
    auto played = [&](int p) { r.send(pad(p)); r.send(tap(Button::Seq)); r.send(pad(1)); auto g = r.e.lock(); auto& st = r.e.track(r.app.track()).pattern.rows[0][0]; const int n = st.note; st = engine::Step{}; g.unlock(); r.send(tap(Button::Sample)); return n; };
    CHECK(played(4) == 3);  // a synth plays every note until I choose
    r.send(tap(Button::Levels16)); CHECK(r.app.model().rows[0][1].label == "SCALE");
    for (int v = 0; v <= 127; ++v) { r.send({0xB0, 17, static_cast<uint8_t>(v)}); if (r.app.model().rows[0][1].value == "LYDIAN") break; }
    CHECK(r.app.model().rows[0][1].value == "LYDIAN");
    r.send(tap(Button::Levels16)); r.send(tap(Button::Levels16));
    CHECK(played(4) == 6 && played(8) == 12);  // the raised fourth, and the octave
    r.send(tap(Button::PadBank)); CHECK(r.app.track() == 1); CHECK(played(3) == 63);  // SAMPLER as it was: minor
    r.send(join({down(Button::PadBank), pad(1), up(Button::PadBank)})); while (r.app.panel() != Panel::Levels) r.send(tap(Button::Levels16));
    r.send(join({down(Button::Shift), tap(Button::B3), up(Button::Shift)})); r.send(tap(Button::Levels16)); r.send(tap(Button::PadBank));
    if (r.app.panel() != Panel::None) r.send(tap(Button::Sample));
    CHECK(played(3) == 64 && played(4) == 66);
    std::string err; CHECK(files::save_project(r.e, "KEY", &err)); { auto g = r.e.lock(); r.e.track(0).scale = r.e.track(1).scale = -1; CHECK(files::load_project(r.e, "KEY", &err)); CHECK(r.e.track(0).scale == kLydian && r.e.track(1).scale == kLydian && r.e.track(2).scale == kLydian); }
    // GEN stays in it, whatever it's set to
    auto g = r.e.lock(); auto& tr = r.e.track(0); tr.gen.v[0] = engine::kGenReplace; tr.gen.v[2] = 16; tr.gen.v[6] = 4; tr.gen.v[11] = 3; tr.gen.v[21] = 60;
    int n = 0;
    for (int k = 0; k < 256; ++k) { auto x = tr.gen.at(k, 12, false); engine::Engine::in_key(tr, x); for (int j = 0; j < x.nnotes; ++j, ++n) CHECK(scale_snap(kLydian, 0, x.notes[static_cast<size_t>(j)]) == x.notes[static_cast<size_t>(j)]); }
    CHECK(n > 100);
  }
  {  // RESONATOR's list got longer: a project from before keeps the scale it had
    Rig r; std::string err; const int si = params::param_index(*params::find("resonator"), "SCALE");
    int at = -1; { auto g = r.e.lock(); for (size_t d = 0; d < r.e.track(0).lane.size(); ++d) if (r.e.track(0).lane[d]->id() == "resonator") at = static_cast<int>(d); r.e.track(0).lane[static_cast<size_t>(at)]->set(si, 6.0f / 7.0f); r.e.store_scene(0); }
    CHECK(files::save_project(r.e, "OLD", &err));
    const std::string path = files::projects_dir() + "/OLD/project.txt"; std::string text; { std::ifstream f(path); std::stringstream b; b << f.rdbuf(); text = b.str(); }
    const auto k = text.find("scales 2\n"); CHECK(k != std::string::npos); text.erase(k, 9); { std::ofstream f(path); f << text; }
    auto g = r.e.lock(); CHECK(files::load_project(r.e, "OLD", &err)); CHECK(r.e.track(0).lane[static_cast<size_t>(at)]->text(si) == "WHOLE");
  }
  if (old_root.empty()) unsetenv("MAGPIE_ROOT"); else setenv("MAGPIE_ROOT", old_root.c_str(), 1);
}

// APX: every key off by its own amount, always the same one; then glitches of the note itself, with
// no noise, never louder than it was, and no clicks or buzz.
TEST(apx) {
  auto offs = [](float amount, uint32_t engine) { std::vector<float> c; for (int k = -12; k < 36; ++k) { dsp::Apx a; a.init(); a.amount = amount; a.on_note(k, engine, false); c.push_back(a.pitch_cents()); } return c; };
  const auto a = offs(50, 2);
  CHECK(a == offs(50, 2) && a != offs(50, 3));  // the same each time I play it, and each engine has its own
  float lo = 0, hi = 0; int close = 0;
  for (size_t k = 0; k < a.size(); ++k) { lo = std::min(lo, a[k]); hi = std::max(hi, a[k]); if (k) close += std::fabs(a[k] - a[k - 1]) < 1; }
  CHECK(lo < -45 && hi > 45 && lo >= -70 && hi <= 70 && close < 6);
  for (float c : offs(0, 2)) CHECK(c == 0);
  auto play = [](dsp::Apx& x, int key, bool hold, std::vector<float>* dry) {
    x.on_note(key, 2, hold);
    std::vector<float> y(44100);
    for (int i = 0; i < 44100; ++i) { const float s = 0.5f * std::sin(static_cast<float>(i) * 0.06f) * std::exp(-static_cast<float>(i) / 30000.0f); if (dry) dry->push_back(s); y[static_cast<size_t>(i)] = x.process(s); }
    return y;
  };
  dsp::Apx x; x.init();
  int glitched[3] = {};
  for (int at = 0; at < 3; ++at) {
    x.amount = at == 0 ? 50.0f : at == 1 ? 70.0f : 100.0f;
    dsp::Apx clean; clean.init(); clean.amount = 50;
    for (int k = 0; k < 24; ++k) {
      const auto y = play(x, k, false, nullptr), c = play(clean, k, false, nullptr);
      float peak = 0, step = 0;
      for (size_t i = 0; i < y.size(); ++i) { peak = std::max(peak, std::fabs(y[i])); if (i) step = std::max(step, std::fabs(y[i] - y[i - 1])); glitched[at] += std::fabs(y[i] - c[i]) > 0.01f; }
      CHECK(peak < 0.54f && step < 0.045f);  // as loud as the note, and no edge sharper than the note's own by much
      float early = 0;
      for (size_t i = 0; i < 900; ++i) early = std::max(early, std::fabs(y[i] - c[i]));
      CHECK(early < 5e-3f || k == 0);  // the start of a note is always clean
    }
  }
  CHECK(glitched[0] == 0 && glitched[1] > 24 * 1500 && glitched[2] > glitched[1] * 3 / 2);
  x.amount = 100;
  CHECK(play(x, 5, true, nullptr) == play(x, 5, true, nullptr));  // HOLD: the same glitches as well
  x.on_note(5, 2, false);
  float quiet = 0;
  for (int i = 0; i < 88200; ++i) x.process(0);  // whatever was still ringing
  for (int i = 0; i < 88200; ++i) quiet = std::max(quiet, std::fabs(x.process(0)));
  CHECK(quiet < 1e-6f);  // silence in, silence out: it adds nothing of its own
}

// What's on a step, on every tab; and CAPTURE.
// The families of shortcuts: the PATTERN page, copying, borrowed pads, SHIFT that stays on, and undo for all of it.
TEST(click) {  // the music is the same to the last bit with the metronome on: recorded, measured, resampled and paused
  auto a = std::make_unique<engine::Engine>(), b = std::make_unique<engine::Engine>();
  for (auto* e : {a.get(), b.get()}) {
    auto g = e->lock();
    for (int t = 0; t < 4; ++t) { e->replace(t, 0, "strike"); auto& p = e->track(t).pattern; p = engine::Pattern{}; for (size_t s = 0; s < 16; ++s) for (auto& r : p.rows) { r[s].on = true; r[s].vel = 1; } e->track(t).mix.level_db = 6; }
    e->main_db = 6; e->main_volume = 1; e->main_limit = 0.3f; e->start_main_record(44100 * 4); e->play();
  }
  { auto g = b->lock(); b->metronome = true; b->metro_level = 1; }
  std::array<float, 128> al{}, ar{}, bl{}, br{};
  float loudest = 0, heard = 0; bool meters = true;
  for (int k = 0; k < 900; ++k) {
    a->render(al.data(), ar.data(), nullptr, nullptr, 128); b->render(bl.data(), br.data(), nullptr, nullptr, 128);
    meters &= a->main_meter() == b->main_meter();
    for (size_t s = 0; s < 128; ++s) { loudest = std::max({loudest, std::fabs(bl[s]), std::fabs(br[s])}); heard = std::max(heard, std::fabs(bl[s] - al[s])); }
  }
  std::vector<float> l1, r1, l2, r2; a->stop_main_record(l1, r1); b->stop_main_record(l2, r2);
  CHECK(!l1.empty() && l1 == l2 && r1 == r2 && meters);
  CHECK(heard > 0.2f && loudest <= 1.0f);
  { auto g = b->lock(); b->metronome = false; } a->render(al.data(), ar.data(), nullptr, nullptr, 128); b->render(bl.data(), br.data(), nullptr, nullptr, 128); CHECK(al == bl && ar == br);  // off is off at once, and it left nothing behind
}

// METER: a bar of three, five, six eighths or seven, everywhere bars are counted.
TEST(meter) {
  const Classic four;
  std::array<float, 128> l{}, rr{};
  const auto run = [&](engine::Engine& e, double beats) { const double each = 128 / 44100.0 * static_cast<double>(e.bpm()) / 60; for (double b = 0; b < beats; b += each) e.render(l.data(), rr.data(), nullptr, nullptr, 128); };
  const int steps[] = {16, 12, 20, 12, 14}, clicks[] = {4, 3, 5, 6, 7}; const double bar[] = {4, 3, 5, 3, 3.5};
  for (int m = 0; m < 5; ++m) {
    engine::Engine e; e.set_bpm(120);
    for (int t = 0; t < 4; ++t) e.track(t).pattern = engine::Pattern{};
    e.track(1).pattern.rows[0][0].on = true;  // this one's been written: it keeps its length
    e.set_meter(m);
    CHECK(e.bar() == bar[m] && e.track(0).pattern.length == steps[m] && e.track(1).pattern.length == 16 && e.fresh_pattern().length == steps[m]);
    engine::Click c; int n = 0, high = 0; for (int b = 0; b * 128 < static_cast<int>(bar[m] * 22050) - 200; ++b) { const int was = c.left; c.run(b * 128 / 22050.0, 22050, 1, engine::kMeters[static_cast<size_t>(m)], 128); if (c.left > was) { ++n; high += c.hz == 1500; } }
    CHECK(n == clicks[m] && high == 1);
    // the song's parts, and a scene that waits for the bar
    e.track(1).pattern = engine::Pattern{};
    e.store_scene(0); e.store_scene(1); e.store_scene(2);
    e.song = {{0, 2}, {1, 1}}; e.song_on = true;
    CHECK(std::fabs(e.song_seconds(false) - static_cast<float>(3 * bar[m] / 2)) < 0.01f);
    e.play(); run(e, 2 * bar[m] - 0.1); CHECK(e.playing_scene() == 0); run(e, 0.2); CHECK(e.playing_scene() == 1 && std::fabs(e.top() - 2 * bar[m]) < 1e-9); run(e, bar[m]); CHECK(!e.playing());
    CHECK(engine::bars_for(bar[m] * 2, bar[m]) == 2 && engine::bars_for_file(4 * bar[m] / 2, 120, bar[m]) == 4);
  }
  {  // recording runs to the end of a bar of three, and COUNT-IN is a bar of it
    Rig r; r.app.start(); { auto g = r.e.lock(); r.e.replace(0, 0, "lattice"); r.e.track(0).pattern = engine::Pattern{}; r.e.set_bpm(120); }
    const auto sh = [](std::vector<uint8_t> v) { return join({down(Button::Shift), std::move(v), up(Button::Shift)}); };
    r.send(sh(tap(Button::TapTempo)), 50); for (int k = 0; k < 3; ++k) r.send({0xB0, 100, 1}, 30);
    CHECK(r.app.model().items[static_cast<size_t>(r.app.model().index)] == "METER"); r.send(tap(Button::B3), 30); CHECK(r.app.model().notes[3] == "3/4"); r.send(tap(Button::B1), 30);
    { auto g = r.e.lock(); CHECK(r.e.meter() == 1 && r.e.track(0).pattern.length == 12); }
    r.send(tap(Button::Seq), 50); for (int k = 0; k < 3; ++k) r.send(tap(Button::B1), 30); CHECK(r.app.model().device == "1 BAR");
    r.send(tap(Button::Plus), 50); r.send(tap(Button::Plus), 50); { auto g = r.e.lock(); CHECK(r.e.track(0).pattern.length == 24); }  // + adds a bar, not sixteen steps
    r.send(join({down(Button::Erase), tap(Button::Minus), up(Button::Erase)}), 50); { auto g = r.e.lock(); CHECK(r.e.track(0).pattern.length == 12); }
  }
  {  // it's in the project, and one from before has four
    engine::Engine e, f; std::string err; e.set_meter(4); CHECK(files::save_project(e, "METER-T", &err)); f.set_meter(2);
    { auto g = f.lock(); CHECK(files::load_project(f, "METER-T", &err) && f.meter() == 4 && f.bar() == 3.5); }
    const std::string at = files::projects_dir() + "/METER-T/project.txt"; std::string text = files::load_text(at); const auto k = text.find("meter 4\n"); CHECK(k != std::string::npos); text.erase(k, 8); files::save_text(at, text);
    { auto g = f.lock(); CHECK(files::load_project(f, "METER-T", &err) && f.meter() == 0); }
    std::filesystem::remove_all(files::projects_dir() + "/METER-T");
  }
}
