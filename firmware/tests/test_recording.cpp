// Everything that turns playing into audio: tape, kits, bouncing, export, stems, and cutting it up again.
#include "rig.hpp"

// TAPE: pressing takes what was heard, in time, and frees the engine; layers, LIFT,
// loading and saving.
TEST(tape) {
  std::vector<float> l(dsp::kBlock), r(dsp::kBlock);
  auto run = [&](engine::Engine& e, double beats, std::vector<float>* out = nullptr) {
    double end;
    { auto g = e.lock(); end = e.beat() + beats; }
    for (;;) {
      { auto g = e.lock(); if (e.beat() >= end) break; }
      e.render(l.data(), r.data(), nullptr, nullptr, dsp::kBlock);
      if (out) out->insert(out->end(), l.begin(), l.end());
    }
  };
  auto level = [](const std::vector<float>& v) { double s = 0; for (float x : v) s += static_cast<double>(x) * x; return std::sqrt(s / static_cast<double>(std::max<size_t>(1, v.size()))); };
  engine::Engine e;
  { auto g = e.lock(); CHECK(!e.press(0)); e.play(); }
  run(e, 9.3);  // pressed in the middle of a bar, as a hand would
  std::vector<float> before, after;
  {
    auto g = e.lock();
    engine::Pattern steps = e.track(0).pattern;
    CHECK(e.press(0));
    const auto& tp = e.track(0).tape;
    CHECK(tp.layers == 1 && std::fabs(std::fmod(tp.beats, 4.0)) < 1e-9);
    CHECK(std::abs(static_cast<double>(tp.audio->frames()) - tp.beats * 60.0 / e.bpm() * dsp::kSr) < 2);
    bool any = false;
    for (auto& row : e.track(0).pattern.rows) for (auto& s : row) any |= s.on;
    CHECK(!any);  // the steps are off the engine
    // in time to the sample: line the loop's first bar up against the same bar played straight
    engine::Engine ref;
    { auto g2 = ref.lock(); ref.play(); }
    run(ref, 4);
    std::vector<float> bar;
    double from;
    { auto g2 = ref.lock(); from = ref.beat(); }
    run(ref, 4.2, &bar);
    const int skip = static_cast<int>(std::lround((from - 4.0) * 60.0 / static_cast<double>(e.bpm()) * dsp::kSr));
    double best = -1; int lag = 999;
    for (int d = -300; d <= 300; ++d) {
      double c = 0;
      for (int i = 42000; i < 100000; i += 3) c +=  // the part of the loop played in this same bar: its start is from the next one
          static_cast<double>(tp.audio->l[static_cast<size_t>(i + d)]) * bar[static_cast<size_t>(std::max(0, i - skip))];
      if (c > best) { best = c; lag = d; }
    }
    if (std::abs(lag) > 2) std::printf("tape lag %d\n", lag);
    CHECK(std::abs(lag) <= 2);
    bool back = false;
    CHECK(e.lift(0, &back) && back && e.track(0).tape.empty());
    CHECK(e.track(0).pattern.rows[0][0].on == steps.rows[0][0].on);
    CHECK(!e.lift(0));
  }
  run(e, 8);
  run(e, 4, &before);
  { auto g = e.lock(); CHECK(e.press(0)); }
  run(e, 0.1);
  { auto g = e.lock(); e.locate(0); }
  run(e, 4, &after);
  CHECK(level(after) > 0.7 * level(before) && level(after) < 1.4 * level(before));  // it sounds as it did, once
  {  // another sound on the same track, a layer on top; the engine silent, the tape alone
    { auto g = e.lock(); CHECK(e.replace(0, 0, "lattice")); }
    for (int k = 0; k < 4; ++k) { { auto g = e.lock(); e.note_on(0, k * 3, 0.9f); } run(e, 0.6); { auto g = e.lock(); e.note_off(0, k * 3); } run(e, 0.4); }
    auto g = e.lock();
    const auto one = e.track(0).tape.audio;
    CHECK(e.press_beats(0) == 4 || e.press_beats(0) == 8);  // four beats played, wherever in the bar they began
    CHECK(e.press(0));
    CHECK(e.track(0).tape.layers == 2 && e.track(0).tape.audio->frames() >= one->frames());
    CHECK(level(e.track(0).tape.audio->l) > level(one->l));
    CHECK(e.press_bars == 0);
  }
  {  // AUTO by hand: two bars played over a one-bar loop, then a rest, are two bars, from the bar they began
    engine::Engine h;
    { auto g = h.lock(); h.play(); }
    run(h, 8.02);
    { auto g = h.lock(); CHECK(h.press(0) && h.track(0).tape.beats == 4); h.replace(0, 0, "lattice"); }
    run(h, 3.98);
    for (int k = 0; k < 8; ++k) { { auto g = h.lock(); h.note_on(0, k, 0.9f); } run(h, 0.5); { auto g = h.lock(); h.note_off(0, k); } run(h, 0.5); }
    run(h, 5);
    auto g = h.lock();
    double end = 0;
    CHECK(h.press_beats(0, &end) == 8 && std::fabs(end - 20) < 1e-6);
    CHECK(h.press(0) && h.track(0).tape.beats == 8);
  }
  {  // saved with the project, and back
    auto g = e.lock();
    std::string err;
    g.unlock(); CHECK(files::save_project(e, "tape-test", &err)); g.lock();
    engine::Engine e2;
    CHECK(files::load_project(e2, "tape-test", &err));
    const auto &a = e.track(0).tape, &b = e2.track(0).tape;
    CHECK(!b.empty() && b.beats == a.beats && b.layers == 2 && b.audio->frames() == a.audio->frames());
    CHECK(std::fabs(level(a.audio->l) - level(b.audio->l)) < 0.01);
    CHECK(e2.track(1).tape.empty());
  }
  {  // a tempo change keeps it in time: the loop still ends with its bars
    { auto g = e.lock(); e.set_bpm(140); e.locate(0); }
    run(e, 4);
    auto g = e.lock();
    CHECK(e.track(0).tape.at < 0.02 || e.track(0).tape.at > 0.98 || e.track(0).tape.beats > 4);
    CHECK(engine::bars_for(4) == 1 && engine::bars_for(3) == 8 && engine::bars_for(16) == 4 && engine::bars_for_file(4.0, 120) == 2 && engine::bars_for_file(5.2, 92) == 2);
  }
  {  // on the panel: PLAY, LOOP presses, LOOP on RECORD's B2 lifts, BROWSE to TAPE and DISC
    Rig rg;
    rg.send(tap(Button::Loop)); CHECK(rg.app.view() == View::Record);  // LOOP shows where it happens first
    { auto g = rg.e.lock(); CHECK(rg.e.track(0).tape.empty()); }
    rg.send(tap(Button::Play));
    run(rg.e, 6);
    rg.send(tap(Button::Loop));
    { auto g = rg.e.lock(); CHECK(!rg.e.track(0).tape.empty()); }
    CHECK(rg.app.view() == View::Sound && rg.app.model().acts_wide.find("TAPE x1") != std::string::npos);  // back at the pads, and it says there's a tape
    run(rg.e, 1);
    rg.send(pad(1)); { auto g = rg.e.lock(); CHECK(rg.e.track(0).tape.layers == 1); }  // a pad plays: it doesn't start a take
    run(rg.e, 4);
    rg.send(tap(Button::Loop)); CHECK(rg.app.view() == View::Record);  // LOOP shows it
    CHECK(rg.app.model().vis == magpie::screen::Model::Vis::Tape && rg.app.model().b[2] == "PRESS");
    rg.send(tap(Button::Loop)); CHECK(rg.app.view() == View::Sound); { auto g = rg.e.lock(); CHECK(rg.e.track(0).tape.layers == 2); }  // and again adds a layer
    rg.send(tap(Button::SampleRecord)); CHECK(rg.app.view() == View::Record);
    rg.send(tap(Button::B2)); CHECK(rg.app.view() == View::Record); { auto g = rg.e.lock(); CHECK(rg.e.track(0).tape.layers == 1); }
    rg.send(tap(Button::B3)); CHECK(rg.app.view() == View::Record);  // B3 stays, whether or not there was anything to press
    // LIFT goes on a layer at a time, down to nothing, and the first layer's steps come back with it
    for (int k = 0; k < 9; ++k) { int n; { auto g = rg.e.lock(); n = rg.e.track(0).tape.layers; } if (!n) break; rg.send(tap(Button::B2)); auto g = rg.e.lock(); CHECK(rg.e.track(0).tape.layers == n - 1); }
    { auto g = rg.e.lock(); CHECK(rg.e.track(0).tape.empty() && rg.e.track(0).pattern.rows[0][0].on); }
    {  // layers with nothing kept from before them, as in a project just opened: LIFT asks before it takes them all
      { auto g = rg.e.lock(); auto& tr = rg.e.track(0); auto loop = std::make_shared<dsp::Sample>(); loop->l.assign(44100, 0.1f); loop->r = loop->l; rg.e.clear_tape(0); tr.under.clear(); tr.tape.audio = loop; tr.tape.beats = 4; tr.tape.layers = 3; }
      auto left = [&] { auto g = rg.e.lock(); return rg.e.track(0).tape.layers; };
      CHECK(rg.app.model().b[1] == "LIFT ALL");
      rg.send(tap(Button::B2)); CHECK(left() == 3 && rg.app.overlay().find("3 LAYERS") != std::string::npos && rg.app.model().acts_wide == "B2 AGAIN EMPTIES THE TAPE");
      rg.send(tap(Button::Play)); rg.send(tap(Button::B2)); CHECK(left() == 3);  // something else in between: it asks again
      rg.send(tap(Button::B2)); CHECK(left() == 0);
      rg.send(tap(Button::B2)); CHECK(left() == 3 && rg.app.model().b[1] == "LIFT ALL");  // back, and still three
      rg.send(tap(Button::Stop)); rg.send(tap(Button::Play)); run(rg.e, 1); rg.send(pad(1)); run(rg.e, 4); rg.send(tap(Button::B3)); CHECK(left() == 4 && rg.app.model().b[1] == "LIFT");  // a new one comes off by itself
      rg.send(tap(Button::B2)); CHECK(left() == 3 && rg.app.model().b[1] == "LIFT ALL");
      rg.send(tap(Button::Stop)); auto g = rg.e.lock(); rg.e.clear_tape(0);
    }
    ::mkdir((files::sd_root() + "/MAGPIE").c_str(), 0755); ::mkdir(files::samples_dir().c_str(), 0755);
    std::vector<float> tone(static_cast<size_t>(dsp::kSr * 5.2f), 0.2f);
    std::string err;
    const std::string wav = files::samples_dir() + "/0-loop.wav";
    CHECK(files::save_wav(wav, tone, tone, &err));
    rg.send(tap(Button::SampleSelect));
    CHECK(rg.app.model().b[1] == "TO: BD");  // the drum last played; its pad picks another
    rg.send(pad(5)); CHECK(rg.app.model().b[1] == "TO: HH C");
    rg.send(tap(Button::B2)); CHECK(rg.app.model().b[1] == "TO: TAPE");
    rg.send(tap(Button::EncoderPush));
    { auto g = rg.e.lock(); CHECK(!rg.e.track(0).tape.empty() && rg.e.track(0).tape.beats == 8); }
    rg.send(join({down(Button::PadBank), pad(2), up(Button::PadBank), tap(Button::SampleSelect)}));
    while (rg.app.model().b[1] != "TO: DISC") rg.send(tap(Button::B2));
    rg.send(tap(Button::EncoderPush));
    { auto g = rg.e.lock(); CHECK(rg.e.track(1).source()->id() == "stream" && rg.e.track(1).source()->disk()); }
    std::filesystem::remove(wav);
  }
}

TEST(kit) {
  dsp::Strike k;
  auto play = [&](float secs, float hold, float lean = 0) {
    std::vector<float> l, r;
    k.kill();
    k.note_on(0, 1.0f);
    dsp::Ctx c;
    for (int n = 0; n < static_cast<int>(secs * dsp::kSr); n += dsp::kBlock) {
      if (static_cast<float>(n) / dsp::kSr >= hold) k.note_off(0); else k.pressure(0, lean);
      std::array<float, dsp::kBlock> a{}, b{};
      k.process(a.data(), b.data(), dsp::kBlock, c);
      l.insert(l.end(), a.begin(), a.end()); r.insert(r.end(), b.begin(), b.end());
    }
    return std::pair(l, r);
  };
  auto loud = [](const std::vector<float>& v, float from, float to) { double e = 0; int n = 0; for (auto i = static_cast<size_t>(from * dsp::kSr); i < std::min(v.size(), static_cast<size_t>(to * dsp::kSr)); ++i, ++n) e += static_cast<double>(v[i] * v[i]); return std::sqrt(e / std::max(1, n)); };
  CHECK(k.slots() == 8 && k.slot_name(1) == "SD");
  CHECK(k.text(1) == "ANALOG");
  const auto smp = ring(200, 1.0f, 0.3f);
  k.put_slot(0, smp); k.fit(0);
  CHECK(k.text(1) == "SAMPLE" && k.sampled(0) && !k.sampled(1));
  for (const char* p : {"DRIVE", "COMP"}) k.set(params::param_index(k.spec(), p), 0);
  const auto [l, r] = play(1.0f, 0.05f);
  double xy = 0, xx = 0, yy = 0;  // it's the recording, and both its sides
  for (size_t i = 0; i < 40000; ++i) { xy += static_cast<double>(l[i] * smp->l[i]); xx += static_cast<double>(l[i] * l[i]); yy += static_cast<double>(smp->l[i] * smp->l[i]); }
  CHECK(xy / std::sqrt(xx * yy) > 0.99);
  CHECK(loud(l, 0, 0.5f) > loud(r, 0, 0.5f) * 1.5);
  CHECK(loud(l, 0.5f, 0.8f) > 0.05);
  const auto held = play(1.0f, 1.0f, 1.0f).first;  // a hand on it, as on the synth's drum
  CHECK(loud(held, 0.6f, 0.9f) < loud(l, 0.6f, 0.9f) * 0.1);
  k.touch_set(dsp::kInto, dsp::pick_at(dsp::kDrumRoll, dsp::kDrumIntoCount));
  const auto rolled = play(1.5f, 1.4f, 0.8f).first;
  CHECK(loud(rolled, 1.1f, 1.4f) > loud(l, 0.7f, 0.9f));
  float jump = 0;
  for (size_t i = 1; i < rolled.size(); ++i) jump = std::max(jump, std::fabs(rolled[i] - rolled[i - 1]));
  CHECK(jump < 0.12f);  // a roll starts the sample again without a click
  k.touch_set(dsp::kInto, dsp::pick_at(dsp::kDrumFreeze, dsp::kDrumIntoCount));
  const auto frozen = play(3.0f, 2.9f).first;
  CHECK(loud(frozen, 2.5f, 2.8f) > 0.02);
  k.set(2, params::to_norm(k.spec().params[2], 12));
  CHECK(k.text(1) == "SAMPLE");
  k.set(1, 0);
  CHECK(k.text(1) == "ANALOG" && !k.sampled(0));

  CardFor card("magpie-kit");  // saved, opened, and in another scene
  engine::Engine e;
  std::string err;
  {
    auto g = e.lock();
    CHECK(e.replace(0, 0, "strike"));
    auto* st = static_cast<dsp::Strike*>(e.track(0).source());
    CHECK(!st->bundle());
    st->put_slot(3, ring(900, 0.2f, 0)); st->fit(3);
    e.store_scene(2);
  }
  CHECK(files::save_project(e, "KIT", &err));
  engine::Engine e2;
  CHECK(files::load_project(e2, "KIT", &err));
  auto* st = static_cast<dsp::Strike*>(e2.track(0).source());
  CHECK(st->sampled(3) && !st->sampled(0));
  CHECK(e2.scene(2).devices[0][0].bundle && (*e2.scene(2).devices[0][0].bundle)[3]);

  // a beat I know the steps of, rendered, cut, and written down again
  engine::Engine e3;
  std::vector<float> l3(dsp::kBlock), r3(dsp::kBlock);
  auto loop = std::make_shared<dsp::Sample>();
  std::set<std::pair<int, int>> want;
  {
    auto g = e3.lock();
    CHECK(e3.replace(0, 0, "strike"));
    auto* d = static_cast<dsp::Strike*>(e3.track(0).source());
    for (int v = 0; v < 8; ++v) { d->select(v); d->set(7, 0); }
    for (size_t x = 1; x < e3.track(0).bypass.size(); ++x) e3.track(0).bypass[x] = true;
    for (int x = 1; x < 4; ++x) e3.track(x).mix.send.fill(0);
    e3.set_bpm(120);
    auto& pt = e3.track(0).pattern;
    pt = engine::Pattern{};
    auto put = [&](int row, int step) { auto& s = pt.rows[static_cast<size_t>(row)][static_cast<size_t>(step)]; s = engine::Step{}; s.on = true; s.note = row; want.insert({row, step}); };
    for (int q : {0, 6, 8}) put(0, q);
    for (int q : {4, 12}) put(1, q);
    for (int q : {2, 5, 10, 13, 14}) put(4, q);
    e3.play();
  }
  while (loop->l.size() < 88200) { e3.render(l3.data(), r3.data(), nullptr, nullptr, dsp::kBlock); auto& tr = e3.track(0); loop->l.insert(loop->l.end(), tr.tap_l.begin(), tr.tap_l.end()); loop->r.insert(loop->r.end(), tr.tap_r.begin(), tr.tap_r.end()); }
  loop->l.resize(88200); loop->r.resize(88200);
  const auto cut = engine::cut_loop(*loop);
  if (std::getenv("KEEP")) files::save_wav(std::getenv("KEEP"), loop->l, loop->r, &err);
  engine::Pattern p;
  engine::write_hits(cut, 4, &p);
  std::set<int> steps, meant;
  for (int row = 0; row < 8; ++row) for (int q = 0; q < 16; ++q) if (p.rows[static_cast<size_t>(row)][static_cast<size_t>(q)].on) steps.insert(q);
  for (auto& w : want) meant.insert(w.second);
  std::printf("  (%d hits, %d pieces)\n", static_cast<int>(cut.hits.size()), cut.pieces);
  CHECK(p.length == 16 && steps == meant);
  CHECK(cut.pieces >= 3 && cut.pieces <= 6);
  auto same = [&](std::initializer_list<int> ks) { std::set<int> rows; for (int q : ks) for (int row = 0; row < 8; ++row) if (p.rows[static_cast<size_t>(row)][static_cast<size_t>(q)].on) rows.insert(row); return rows; };
  CHECK(same({4, 12}).size() == 1 && same({0, 8}).size() == 1);  // the snares are one drum, and the kicks
  CHECK(same({0}) == std::set<int>{0} && same({2}).count(0) == 0);  // the kick is on BD
  engine::Cut none = engine::cut_loop(*std::make_shared<dsp::Sample>());
  CHECK(none.pieces == 0);
}

TEST(bounce) {
  CardFor card("magpie-bounce");
  engine::Engine e;
  engine::SceneSound s;
  {
    auto g = e.lock();
    CHECK(e.replace(1, 0, "lattice"));
    auto* d = e.track(1).source();
    d->set(params::param_index(d->spec(), "ROOT"), 0.6f);  // whatever key it's in, the recording is in C
    d->set(params::param_index(d->spec(), "DRIFT"), 0); d->set(params::param_index(d->spec(), "APX"), 0); d->set(params::param_index(d->spec(), "DETUNE"), 0);
    s = e.sound_of(1);
  }
  engine::Bounced b;
  std::atomic<int> done{0};
  CHECK(engine::bounce(s, 120, &b, &done));
  CHECK(done == engine::kBounceNotes && b.seconds > 0.3 && b.seconds < 6.5);
  std::string err;
  std::filesystem::create_directories(files::samples_dir() + "/SOUNDS");
  CHECK(files::save_wav(files::samples_dir() + "/SOUNDS/L-1.wav", b.audio.l, b.audio.r, &err));
  const std::string text = engine::bounced_file("L-1", "LATTICE", "SOUNDS/L-1.wav", b.seconds);
  modules::Problem p;
  const auto m = modules::compile("l-1.syn", text, &p);
  if (!m) std::printf("  line %d: %s\n", p.line, p.text.c_str());
  CHECK(m != nullptr);
  if (!m) return;
  std::printf("  (LATTICE recorded: %.1f s a note, %d%% DSP)\n", b.seconds, m->spec.cost);
  CHECK(m->samples_from[0] == "SOUNDS/L-1.wav");
  modules::Library::get().add("l-1.syn", text);
  auto pitch = [](const std::vector<float>& v) {  // by autocorrelation, 0.1 s in
    double best = 0; int at = 0;
    for (int lag = 40; lag < 900; ++lag) { double c = 0, z = 0; for (size_t i = 6000; i < 12000; ++i) { c += static_cast<double>(v[i] * v[i + static_cast<size_t>(lag)]); z += static_cast<double>(v[i + static_cast<size_t>(lag)] * v[i + static_cast<size_t>(lag)]); } c /= std::sqrt(z + 1e-9); if (c > best * 1.03) { best = c; at = lag; } }
    return dsp::kSr / static_cast<float>(at);
  };
  surface::LoopbackPort port;
  engine::Engine e2;
  App app(e2, port);
  { auto g = e2.lock(); CHECK(e2.replace(0, 0, "l-1.syn")); }
  app.tick(100); app.tick(200);  // it brings its own sample
  { auto g = e2.lock(); const auto bu = e2.track(0).source()->bundle(); CHECK(bu && (*bu)[0] && (*bu)[0]->path.ends_with("L-1.wav")); }
  for (int note : {0, 7, 14, -13}) {
    std::vector<float> a, r(dsp::kBlock), l(dsp::kBlock);
    { auto g = e2.lock(); e2.note_on(0, note, 0.8f); }
    for (int k = 0; k < 120; ++k) { e2.render(l.data(), r.data(), nullptr, nullptr, dsp::kBlock); a.insert(a.end(), e2.track(0).tap_l.begin(), e2.track(0).tap_l.end()); }
    { auto g = e2.lock(); e2.note_off(0, note); e2.track(0).source()->kill(); }
    const float want = 130.8128f * dsp::semis(static_cast<float>(note)), got = pitch(a), off = 12 * std::log2(got / want);
    const float oct = off - 12 * std::round(off / 12);
    if (std::fabs(oct) > 0.35f) std::printf("  note %d: %.1f hz, not %.1f\n", note, static_cast<double>(got), static_cast<double>(want));
    CHECK(std::fabs(oct) < 0.35f);
  }
}

// EXPORT: the song to files without playing it, and its stems.
// The four that cut samples up: hits found, pads in order, SHUFFLE in time and repeatable, MOSAIC sorted.
TEST(slicers) {
  constexpr int kB = dsp::kBlock;
  auto loop = dsp::make_init_loop();
  CHECK(loop->cuts.ready() && loop->frames() == 88200 && dsp::loop_bars(loop->frames(), 120) == 1 && dsp::loop_bars(loop->frames() * 4, 120) == 4);
  const int real[] = {0, 2, 4, 6, 7, 8, 10, 11, 12, 14, 15};
  auto run = [&](dsp::Device& d, dsp::Ctx& c, int blocks) {
    std::vector<float> out;
    for (int b = 0; b < blocks; ++b) {
      std::array<float, kB> l{}, r{};
      d.process(l.data(), r.data(), kB, c);
      for (float x : l) out.push_back(x);
      if (c.playing) c.beat += kB / static_cast<double>(c.samples_per_beat());
    }
    return out;
  };
  auto real_set = [](dsp::Device& d, const char* name, float v) { const int i = params::param_index(d.spec(), name); d.set(i, params::to_norm(d.spec().params[i], v)); };
  auto peak = [](const std::vector<float>& v, size_t a, size_t b) { float p = 0; for (size_t i = a; i < std::min(b, v.size()); ++i) p = std::max(p, std::fabs(v[i])); return p; };
  auto jump = [](const std::vector<float>& v) { float p = 0; for (size_t i = 1; i < v.size(); ++i) p = std::max(p, std::fabs(v[i] - v[i - 1])); return p; };

  dsp::Slicer s;
  s.set_sample(loop); s.look();
  std::printf("  (%d pieces in a loop with 11 hits:", s.slices());
  int near = 0;
  for (int k = 0; k < s.slices(); ++k) {
    const double step = s.piece(k).from / 5512.5;
    std::printf(" %.2f", step);
    for (int q : real) if (std::fabs(step - q) < 0.12) { ++near; break; }
  }
  std::printf(")\n");
  CHECK(s.slices() == 11 && near == 11);
  real_set(s, "SENSE", 0); s.look(); const int few = s.slices();
  real_set(s, "SENSE", 100); s.look();
  CHECK(few <= 11 && s.slices() >= 11);
  real_set(s, "SENSE", 70);
  dsp::Ctx c; c.bpm = 120;
  s.note_on(2, 1);  // the snare: the same as the loop there
  auto a = run(s, c, 80);
  const auto from = static_cast<size_t>(s.piece(2).from);
  float same = 0, tone = 0;
  for (size_t i = 600; i < 5000; ++i) { same += std::fabs(a[i] - loop->l[from + i]); tone += std::fabs(loop->l[from + i]); }
  CHECK(tone > 1 && same < tone * 0.02f);
  run(s, c, 600);
  auto quiet = run(s, c, 10);
  CHECK(peak(quiet, 0, quiet.size()) < 1e-4f);  // it stops at its end
  s.set(params::param_index(s.spec(), "PLAY"), 0.5f);  // HELD
  s.note_on(0, 1); run(s, c, 20); s.note_off(0); run(s, c, 60);
  quiet = run(s, c, 10);
  CHECK(peak(quiet, 0, quiet.size()) < 1e-3f);
  s.set(params::param_index(s.spec(), "PLAY"), 0); s.set(params::param_index(s.spec(), "SLICES"), 0.4f); s.look();
  CHECK(s.slices() == 8 && std::fabs(s.piece(4).from - 44100) < 1);
  s.set(params::param_index(s.spec(), "FILL"), 0.5f);  // RING: still something after the piece, and it dies away
  s.note_on(2, 1);
  auto f = run(s, c, 700);
  CHECK(peak(f, 11400, 13000) > 0.0005f && peak(f, f.size() - 640, f.size()) < peak(f, 11400, 13000));
  s.set(params::param_index(s.spec(), "FILL"), 0); real_set(s, "REVERSE", 100); s.kill(); s.note_on(2, 1);
  auto rev = run(s, c, 200); CHECK(peak(rev, 0, 12000) > 0.1f && peak(rev, 0, 400) < peak(rev, 8000, 12000)); real_set(s, "REVERSE", 0);  // the hit comes at the end
  dsp::Slicer pad;  // nothing struck in it
  pad.set_sample([] { auto p = std::make_shared<dsp::Sample>(); for (int i = 0; i < 88200; ++i) p->l.push_back(0.3f * std::sin(static_cast<float>(i) * 0.03f)); p->r = p->l; p->cuts.put(dsp::find_cuts(*p)); return p; }());
  pad.look();
  CHECK(pad.slices() == 16);

  dsp::Shuffle sh;
  sh.set_sample(loop);
  c = dsp::Ctx{}; c.bpm = 120; c.playing = true;
  for (const char* n : {"SWAP", "REPEAT", "REVERSE", "SKIP"}) real_set(sh, n, 0);
  auto plain = run(sh, c, static_cast<int>(88200 / kB));
  float e1 = 0, e2 = 0;
  for (size_t i = 0; i < plain.size(); ++i) { e1 += std::fabs(plain[i] - loop->l[i]); e2 += std::fabs(loop->l[i]); }
  std::printf("  (SHUFFLE with everything at 0 against the loop: %.1f%% apart)\n", static_cast<double>(100 * e1 / e2));
  CHECK(e1 < e2 * 0.15f);
  for (const char* n : {"SWAP", "REPEAT", "REVERSE", "SKIP"}) real_set(sh, n, 50);
  int moved = 0, skipped = 0, again = 0, kept = 0;
  for (int k = 0; k < 64; ++k) {
    const auto m = sh.move_at(k), n = sh.move_at(k + 64);
    moved += m.piece != k % 16; skipped += m.skip; again += m.times > 1;
    CHECK(m.piece == n.piece && m.skip == n.skip && m.times == n.times && m.back == n.back);  // EVERY 4: round again after four
    if (k % 16 == 0) kept += m.piece == 0 && !m.skip && m.times == 1;
  }
  CHECK(moved > 8 && skipped > 8 && again > 5 && kept == 4);
  c.beat = 0; sh.kill(); auto x1 = run(sh, c, 1000);
  c.beat = 0; sh.kill(); auto x2 = run(sh, c, 1000);
  CHECK(x1 == x2);  // the same seed is the same shuffle
  sh.action(1, true, 1); c.beat = 0; sh.kill(); auto x3 = run(sh, c, 1000);
  CHECK(x1 != x3);
  const float worst = jump(x1), was = jump(loop->l);
  std::printf("  (steepest step in SHUFFLE %.3f, in the loop %.3f)\n", static_cast<double>(worst), static_cast<double>(was));
  CHECK(worst < was * 1.6f + 0.02f);
  c.beat = 0; c.bpm = 90; sh.kill(); real_set(sh, "SKIP", 0); auto slow = run(sh, c, static_cast<int>(2 * 88200 / kB));  // slower, still going to the end
  CHECK(peak(slow, slow.size() - 40000, slow.size()) > 0.05f);
  c.playing = false; run(sh, c, 400); quiet = run(sh, c, 10);
  CHECK(peak(quiet, 0, quiet.size()) < 1e-3f);
  sh.note_on(4, 1); sh.pressure(4, 1); auto roll = run(sh, c, 300); sh.note_off(4);  // a pad held while it's stopped
  CHECK(peak(roll, 15000, roll.size()) > 0.05f);

  for (int seed = 1; seed < 40; ++seed) {  // whatever it does to a loop, it's never much louder than the loop
    dsp::Shuffle any;
    any.set_sample(loop);
    for (const char* q : {"SWAP", "REPEAT", "REVERSE", "DROP"}) real_set(any, q, 60);
    real_set(any, "SEED", static_cast<float>(seed)); any.set(params::param_index(any.spec(), "FILL"), static_cast<float>(seed % 3) / 2);
    c = dsp::Ctx{}; c.bpm = seed % 2 ? 120.0f : 93.0f; c.playing = true;
    const auto o = run(any, c, 3000);
    CHECK(peak(o, 0, o.size()) < 2 * peak(loop->l, 0, loop->l.size()));
  }
  c = dsp::Ctx{};
  dsp::Mosaic m;
  m.set_sample(loop);
  for (int by = 0; by < 4; ++by) {
    m.set(params::param_index(m.spec(), "SORT"), static_cast<float>(by) / 3); m.look();
    for (int k = 1; k < m.slices(); ++k) {
      const auto &p = m.piece(k - 1), &q = m.piece(k);
      CHECK(by == 0 ? p.bright <= q.bright : by == 1 ? p.loud <= q.loud : by == 2 ? p.to - p.from <= q.to - q.from : p.from < q.from);
    }
  }
  m.set(params::param_index(m.spec(), "SORT"), 0); real_set(m, "SPREAD", 0);
  auto bright = [&](int note) { m.kill(); m.note_on(note, 1); auto v = run(m, c, 400); m.note_off(note); float hi = 0, all = 1e-9f; for (size_t i = 1; i < v.size(); ++i) { hi += std::fabs(v[i] - v[i - 1]); all += std::fabs(v[i]); } return hi / all; };
  const float dark = bright(0), lit = bright(15);
  std::printf("  (MOSAIC pad 1 %.3f, pad 16 %.3f)\n", static_cast<double>(dark), static_cast<double>(lit));
  CHECK(lit > dark * 2);
  m.note_on(5, 1); run(m, c, 3000); auto on = run(m, c, 400); CHECK(peak(on, 0, on.size()) > 0.02f);  // it goes on while it's held
  m.note_off(5); run(m, c, 1500); quiet = run(m, c, 10); CHECK(peak(quiet, 0, quiet.size()) < 1e-3f);

  dsp::Crumbs gr8;
  gr8.set_sample(loop); gr8.look();
  CHECK(gr8.slices() == 11);
  real_set(gr8, "SPRAY", 0); real_set(gr8, "SPEED", 100); real_set(gr8, "WIDTH", 0);
  c = dsp::Ctx{}; gr8.note_on(2, 1); gr8.note_off(99);
  auto gr = run(gr8, c, 90);
  { const auto at = static_cast<size_t>(gr8.piece(2).from); float d = 0, all = 0; for (size_t i = 3600; i < std::min<size_t>(gr.size(), static_cast<size_t>(gr8.piece(2).to - gr8.piece(2).from) - 4000); ++i) { d += std::fabs(gr[i] - dsp::softclip(loop->l[at + i])); all += std::fabs(loop->l[at + i]); }
    std::printf("  (CRUMBS at SPEED 100 against the sample: %.2f%% apart)\n", static_cast<double>(100 * d / all)); CHECK(all > 1 && d < all * 0.03f); }
  gr8.note_off(2); run(gr8, c, 600); quiet = run(gr8, c, 10); CHECK(peak(quiet, 0, quiet.size()) < 1e-3f);
  real_set(gr8, "SPEED", 0); gr8.note_on(2, 1); run(gr8, c, 2000); auto ice = run(gr8, c, 200); CHECK(peak(ice, 0, ice.size()) > 0.01f);  // frozen, it never ends
  gr8.pressure(2, 1); auto swarm = run(gr8, c, 1000); CHECK(peak(swarm, 0, swarm.size()) < 1.01f && jump(swarm) < 0.8f);
  gr8.note_off(2); run(gr8, c, 600); quiet = run(gr8, c, 10); CHECK(peak(quiet, 0, quiet.size()) < 1e-3f);
  gr8.set(params::param_index(gr8.spec(), "PLAY"), 0); real_set(gr8, "SPEED", -50); gr8.note_on(3, 1); gr8.note_off(3); CHECK(peak(run(gr8, c, 100), 0, 3000) > 0.001f); run(gr8, c, 3000); quiet = run(gr8, c, 10); CHECK(peak(quiet, 0, quiet.size()) < 1e-3f);  // SLICE plays to its end by itself

  {  // SMOOTH: a steady note, slowed down, should stay steady. Without it the grains cancel each other
    dsp::Crumbs hum;
    hum.set_sample([] { auto q = std::make_shared<dsp::Sample>(); for (int i = 0; i < 88200; ++i) q->l.push_back(0.4f * std::sin(static_cast<float>(i) * 0.0313f) + 0.2f * std::sin(static_cast<float>(i) * 0.0626f)); q->r = q->l; q->cuts.put(dsp::find_cuts(*q)); return q; }());
    float wobble[2]{};
    for (int k = 0; k < 2; ++k) {
      hum.kill(); real_set(hum, "SMOOTH", k ? 60 : 0); real_set(hum, "SPEED", 37); real_set(hum, "SPRAY", 5); real_set(hum, "WIDTH", 0);
      hum.note_on(3, 1); run(hum, c, 100); const auto o = run(hum, c, 400);
      float lo = 1e9f, hi = 0;
      for (size_t i = 0; i + 882 < o.size(); i += 882) { float e = 0; for (size_t q = i; q < i + 882; ++q) e += o[q] * o[q]; lo = std::min(lo, e); hi = std::max(hi, e); }
      wobble[k] = 10 * std::log10(hi / (lo + 1e-9f));
    }
    std::printf("  (a steady note in CRUMBS wobbles %.1f dB, with SMOOTH %.1f)\n", static_cast<double>(wobble[0]), static_cast<double>(wobble[1]));
    CHECK(wobble[0] > 3 && wobble[1] < 1.6f);
  }

  for (const char* id : {"wavetable", "swarm", "lattice"}) {  // DRIFT wanders. It isn't a noise: a held note hardly changes from one period to the next
    auto w = dsp::make_device(id);
    const bool lat = std::string_view(id) == "lattice";
    for (const char* q : {"APX", "DETUNE", "NOISE", "PHASE M", "SWARM", "TUNING"}) if (params::param_index(w->spec(), q) >= 0) real_set(*w, q, std::string_view(q) == "SWARM" ? 1 : 0);
    if (lat) { real_set(*w, "MODEL", 0); real_set(*w, "MORPH", 0); real_set(*w, "DRIFT", 100); }
    else { const int i = params::param_index(w->spec(), "ANIMATE"); w->set(i, params::to_norm(w->spec().params[i], 3)); CHECK(w->text(i) == "DRIFT"); }
    w->note_on(0, 1); run(*w, c, 200); const auto o = run(*w, c, 60);
    float best = 1e9f, all = 0;
    for (size_t i = 0; i < 1500; ++i) all += o[i] * o[i];
    for (size_t lag = 100; lag < 2000; ++lag) { float d = 0; for (size_t i = 0; i < 1500; ++i) d += (o[i] - o[i + lag]) * (o[i] - o[i + lag]); best = std::min(best, d); }
    std::printf("  (%s with DRIFT: %.1f%% changes from one period to the next)\n", id, static_cast<double>(100 * best / all));
    CHECK(all > 0.1f && best < all * 0.03f);
  }
  {  // LATTICE's FM is a note wherever MORPH and COLOR are, and never noise: one period is much like the next
    for (float morph : {0.0f, 50.0f, 100.0f}) for (float color : {40.0f, 100.0f}) {
      auto fm = dsp::make_device("lattice");
      real_set(*fm, "MODEL", 0); real_set(*fm, "TIMBRE", 1); real_set(*fm, "COLOR", color); real_set(*fm, "MORPH", morph); real_set(*fm, "APX", 0); real_set(*fm, "DRIFT", 0); real_set(*fm, "TUNING", 0);
      fm->note_on(0, 1); run(*fm, c, 60); const auto o = run(*fm, c, 60);
      float best = 1e9f, all = 0;
      for (size_t i = 0; i < 2000; ++i) all += o[i] * o[i];
      for (size_t lag = 100; lag < 1500; ++lag) { float d = 0; for (size_t i = 0; i < 2000; ++i) d += (o[i] - o[i + lag]) * (o[i] - o[i + lag]); best = std::min(best, d); }
      if (best > all * 0.15f) std::printf("  (MORPH %.0f COLOR %.0f: %.2f of it changes from one period to the next)\n", static_cast<double>(morph), static_cast<double>(color), static_cast<double>(best / all));
      CHECK(all > 0.1f && best < all * 0.15f);
    }
  }

  // In the app: chosen, listened to in the background, played, written as steps, saved and loaded
  CardFor card("magpie-slicers");
  std::string err;
  files::save_wav(files::samples_dir() + "/LOOP.wav", loop->l, loop->r, &err);
  engine::Engine e;
  { auto g = e.lock(); CHECK(e.replace(0, 0, "slicer")); }
  CHECK(e.track(0).source()->sample() && e.track(0).source()->sample()->path == "(loop)");
  auto fresh = files::load_wav(files::samples_dir() + "/LOOP.wav", &err);
  { auto g = e.lock(); e.track(0).source()->set_sample(fresh); e.track(0).scale = 2; CHECK(e.track(0).source()->wants_cuts() != nullptr); }
  surface::LoopbackPort port;
  App app(e, port);
  app.start();
  for (uint32_t t = 100; t < 400; t += 20) app.tick(t);
  CHECK(fresh->cuts.ready());
  app.slices_to_steps_for_test();
  auto& row = e.track(0).pattern.rows;
  int on_steps = 0;
  for (int k = 0; k < 16; ++k) if (row[0][static_cast<size_t>(k)].on) { CHECK(row[0][static_cast<size_t>(k)].note == on_steps); ++on_steps; }
  CHECK(on_steps == 11 && e.track(0).pattern.length == 16);
  CHECK(files::save_project(e, "CUTS", &err));
  engine::Engine back;
  CHECK(files::load_project(back, "CUTS", &err));
  CHECK(back.track(0).source()->id() == "slicer" && back.track(0).source()->sample() && back.track(0).pattern.rows[0][4].note == row[0][4].note);
  { auto g = e.lock(); CHECK(e.replace(0, 0, "mosaic")); }
  CHECK(e.track(0).source()->sample() == fresh);  // the sample stays when the engine changes
  CHECK(e.midi_note(0, 3) == 39);
}

TEST(export) {
  CardFor card("magpie-export");
  std::filesystem::copy("projects/DOWNTEMPO", card.root / "MAGPIE/projects/DOWNTEMPO", std::filesystem::copy_options::recursive);
  engine::Engine e;
  std::string err;
  CHECK(files::load_project(e, "DOWNTEMPO", &err));
  { auto g = e.lock(); e.main_volume = 0; e.main_tone.ott = 0.4f; e.main_tone.warmth = 0.5f; e.main_tone.width = 1.3f; e.main_tone.eq[0] = 3; e.song = {{e.song[0].scene, 2}, {e.song[1].scene, 2}, {e.song[4].scene, 2}}; }
  const std::string base = files::samples_dir() + "/OUT";
  const auto t0 = std::chrono::steady_clock::now();
  std::atomic<float> done{0};
  auto song = files::copy_song(e);
  CHECK(song.beats == 24 && !song.one_scene);
  const auto before = files::load_text(files::projects_dir() + "/DOWNTEMPO/project.txt");
  const int n = files::export_song(std::move(song), base, files::Stems::Mixed, &done, nullptr, &err);
  const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
  CHECK(n >= 2 && done == 1.0f);
  CHECK(!e.playing());  // the engine that's on the pads never moved
  auto mix = files::load_wav(base + ".wav", &err);
  CHECK(mix != nullptr);
  if (!mix) return;
  const double secs = static_cast<double>(mix->frames()) / 44100, want = 24 * 60.0 / 78;
  std::printf("  (%.1f s of song in %.1f s, %d stems)\n", secs, took, n);
  CHECK(secs > want && secs < want + 11);
  float loud = 0, worst = 0;
  std::vector<float> suml(mix->frames()), sumr(mix->frames());
  for (int k = 1; k <= 4; ++k) if (auto s = std::filesystem::exists(base + "-TRACK" + std::to_string(k) + ".wav") ? files::load_wav(base + "-TRACK" + std::to_string(k) + ".wav", &err) : nullptr) { CHECK(s->frames() == mix->frames()); for (size_t i = 0; i < std::min(suml.size(), s->frames()); ++i) { suml[i] += s->l[i]; sumr[i] += s->r[i]; } }
  for (size_t i = 0; i < suml.size(); ++i) { loud = std::max(loud, std::fabs(mix->l[i])); worst = std::max({worst, std::fabs(suml[i] - mix->l[i]), std::fabs(sumr[i] - mix->r[i])}); }
  std::printf("  (finished stems against the mix: %.6f apart at most, peak %.2f)\n", static_cast<double>(worst), static_cast<double>(loud));
  CHECK(loud > 0.1f && worst < 0.001f);  // even with OTT, warmth and the compressor on

  std::atomic<bool> stop{true};  // stopped: nothing left behind
  CHECK(files::export_song(files::copy_song(e), files::samples_dir() + "/NO", files::Stems::Plain, &done, &stop, &err) == -1 && err == "STOPPED");
  CHECK(!std::filesystem::exists(files::samples_dir() + "/NO.wav") && !std::filesystem::exists(files::samples_dir() + "/NO-TRACK1.wav"));

  { auto g = e.lock(); e.song.clear(); e.song_on = false; }  // no song: the scene, once
  auto one = files::copy_song(e);
  CHECK(one.one_scene && one.beats >= 4 && one.beats <= 32);

  // From the MENU, with the bar; and it can be played on meanwhile
  surface::LoopbackPort port;
  App app(e, port);
  app.start(); app.tick(100);
  app.open_export_for_test();
  CHECK(app.model().view == "EXPORT");
  surface::Event ev; ev.type = surface::Event::Type::ButtonDown; ev.button = surface::Button::EncoderPush;
  app.handle(ev, 200); ev.type = surface::Event::Type::ButtonUp; app.handle(ev, 280);
  app.tick(6000);
  const auto m = app.model();
  CHECK(m.progress >= 0 && m.progress <= 1 && m.right.rfind("EXPORT ", 0) == 0);
  for (int k = 0; k < 3000 && app.overlay().find("SAVED SONG-1") == std::string::npos; ++k) { std::this_thread::sleep_for(std::chrono::milliseconds(10)); app.tick(6100 + k); }
  CHECK(app.overlay().find("SAVED SONG-1.wav AND") == 0);
  CHECK(app.model().progress < 0);

  // A recording that runs out of room is saved, not lost
  { auto g = e.lock(); e.start_main_record(4410); e.play(); }
  std::vector<float> l(dsp::kBlock), r(dsp::kBlock);
  for (int k = 0; k < 60; ++k) e.render(l.data(), r.data(), nullptr, nullptr, dsp::kBlock);
  CHECK(e.main_full() && !e.main_recording());
  app.tick(20000);
  CHECK(!e.main_full() && std::filesystem::exists(files::samples_dir() + "/SONG-2.wav"));
  CHECK(e.playing());
}

TEST(stems) {
  CardFor card("magpie-stems");
  engine::Engine e;
  std::string err;
  std::array<std::shared_ptr<files::DiskRecorder>, engine::kTracks> rec;
  { auto g = e.lock(); e.load_tape(0, ring(200, 2.0f, 0), 1); e.load_tape(1, ring(500, 2.0f, 0), 1); }
  for (size_t t = 0; t < rec.size(); ++t) rec[t] = files::DiskRecorder::open(files::samples_dir() + "/T" + std::to_string(t) + ".wav", &err, true);
  { auto g = e.lock(); e.stems_mixed = false; for (size_t t = 0; t < rec.size(); ++t) e.stems[t] = rec[t]; e.start_main_record(44100 * 10); e.play(); }
  std::vector<float> l(dsp::kBlock), r(dsp::kBlock), mixed;
  for (int k = 0; k < 700; ++k) { e.render(l.data(), r.data(), nullptr, nullptr, dsp::kBlock); for (int s = 0; s < dsp::kBlock; ++s) { float x = 0; for (int t = 0; t < engine::kTracks; ++t) x += e.track(t).out_l[static_cast<size_t>(s)]; mixed.push_back(x); } }
  { auto g = e.lock(); e.stems = {}; }
  std::vector<float> sum(mixed.size());
  for (auto& x : rec) { CHECK(x->finish(&err)); CHECK(x->dropped() == 0); const auto s = files::load_wav(x->path(), &err); CHECK(s && s->frames() == mixed.size()); if (s) for (size_t i = 0; i < std::min(sum.size(), s->frames()); ++i) sum[i] += s->l[i]; }
  float worst = 0;
  for (size_t i = 0; i < sum.size(); ++i) worst = std::max(worst, std::fabs(sum[i] - mixed[i]));
  CHECK(worst < 0.0001f);  // put together, they're the mix
  engine::Engine quiet;  // the click is for the player, not for the file
  { auto g = quiet.lock(); quiet.metronome = true; quiet.metro_level = 1; quiet.track(0).pattern = engine::Pattern{}; quiet.start_main_record(44100 * 4); quiet.play(); }
  float heard = 0;
  for (int k = 0; k < 400; ++k) { quiet.render(l.data(), r.data(), nullptr, nullptr, dsp::kBlock); for (float x : l) heard = std::max(heard, std::fabs(x)); }
  std::vector<float> fl, fr;
  { auto g = quiet.lock(); quiet.stop_main_record(fl, fr); }
  float kept = 0; for (float x : fl) kept = std::max(kept, std::fabs(x));
  CHECK(heard > 0.2f && kept < 0.001f);
}
