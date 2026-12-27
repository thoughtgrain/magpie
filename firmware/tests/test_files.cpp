// The card: projects, samples, tunings and tables, and what survives switching off.
#include "rig.hpp"

TEST(files) {
  auto dir = std::filesystem::temp_directory_path() / "magpie-test";
  std::filesystem::create_directories(dir);
  setenv("MAGPIE_ROOT", dir.c_str(), 1);
  std::vector<float> l(1000), r(1000);
  for (size_t i = 0; i < l.size(); ++i) { l[i] = std::sin(static_cast<float>(i) * 0.05f) * 0.5f; r[i] = -l[i]; }
  std::string err;
  CHECK(files::save_wav((dir / "a.wav").string(), l, r, &err));
  auto s = files::load_wav((dir / "a.wav").string(), &err);
  CHECK(s && s->frames() == 1000 && std::fabs(s->l[100] - l[100]) < 0.001f && std::fabs(s->r[100] + l[100]) < 0.001f);
  CHECK(!files::load_wav((dir / "nope.wav").string(), &err));
  engine::Engine a;
  four_sounds(a);
  {
    auto g = a.lock();
    a.add(0, "plate");
    a.set_bpm(101);
    a.track(1).pattern.rows[0][3].on = true;
    a.track(1).pattern.rows[0][3].note = 7;
    a.track(2).mods[0].targets[0] = {1, 2, 0.5f};
    g.unlock(); CHECK(files::save_project(a, "T1", &err)); g.lock();
  }
  engine::Engine b;
  four_sounds(b);
  auto g = b.lock();
  CHECK(files::load_project(b, "T1", &err));
  CHECK(std::fabs(b.bpm() - 101) < 0.01f);
  CHECK(b.track(0).lane.back()->id() == "plate");
  CHECK(b.track(1).pattern.rows[0][3].on && b.track(1).pattern.rows[0][3].note == 7);
  CHECK(b.track(2).mods[0].targets[0].pos == 1 && std::fabs(b.track(2).mods[0].targets[0].amount - 0.5f) < 1e-4f);
  CHECK(!files::load_project(b, "missing", &err));
}

TEST(loading) {
  {  // copy on write: a loaded sample is played in place; the first write copies it, once
    engine::Engine e;
    four_sounds(e);
    auto g = e.lock();
    CHECK(e.replace(2, 0, "stream"));
    auto* d = e.track(2).source();
    auto smp = std::make_shared<dsp::Sample>();
    smp->l.assign(44100, 0.25f); smp->r.assign(44100, 0.25f);
    dsp::SamplePtr shared = smp;
    d->set_sample(shared);
    CHECK(d->memory_bytes() == 44100 * 8);   // one copy, not two
    CHECK(d->sample() == shared);            // the same sample, untouched
    d->action(3, true, 1);                   // RECORD: now it copies
    CHECK(d->recording() && d->memory_bytes() == 44100 * 16);
    dsp::Ctx c{};
    float in[dsp::kBlock], l[dsp::kBlock] = {}, r[dsp::kBlock] = {};
    for (float& x : in) x = 0.5f;
    c.frames = dsp::kBlock; c.in_l = in; c.in_r = in; c.bpm = 120;
    d->process(l, r, dsp::kBlock, c);
    CHECK(smp->l[10] == 0.25f);              // the shared sample never changed
  }
  {  // the memory budget: a load that won't fit says so, with how much is free
    auto got = files::prepare_sample(write_tone("one.wav", 2.0, 44100), false, 1000);
    CHECK(!got.sample && !got.disk && got.error.find("MB FREE") != std::string::npos);
    auto ok = files::prepare_sample(files::samples_dir() + "/one.wav", false, files::kMemoryBudget);
    CHECK(ok.sample && ok.sample->frames() == 88200);
  }
  {  // a long file on STREAM plays from the card: converted from 48 kHz, looped, never in memory
    const std::string path = write_tone("long.wav", files::kCardSeconds + 2.0, 48000);
    files::WavInfo info;
    CHECK(files::probe_wav(path, &info, nullptr) && info.rate == 48000 && info.seconds() > files::kCardSeconds);
    auto got = files::prepare_sample(path, true, files::kMemoryBudget);
    CHECK(got.disk && !got.sample && got.disk->frames() == info.frames_44k());
    auto on_other = files::prepare_sample(path, false, files::kMemoryBudget);
    CHECK(on_other.sample && !on_other.disk);  // other engines load it into memory, when it fits
    engine::Engine e;
    four_sounds(e);
    auto g = e.lock();
    CHECK(e.replace(2, 0, "stream"));
    auto* d = e.track(2).source();
    CHECK(d->set_disk(got.disk) && d->memory_bytes() == 0);
    for (int k = 0; k < 400 && !static_cast<files::DiskStream*>(got.disk.get())->ready(); ++k) std::this_thread::sleep_for(std::chrono::milliseconds(5));
    dsp::Ctx c{};
    c.frames = dsp::kBlock; c.bpm = 120;
    float l[dsp::kBlock] = {}, r[dsp::kBlock] = {};
    double energy = 0;
    for (int k = 0; k < 40; ++k) {
      std::fill(l, l + dsp::kBlock, 0.0f); std::fill(r, r + dsp::kBlock, 0.0f);
      d->process(l, r, dsp::kBlock, c);
      for (float x : l) energy += static_cast<double>(x) * x;
    }
    CHECK(energy > 1.0);                     // the tone came through
    d->action(3, true, 1);
    CHECK(!d->recording());                  // no recording from the card
    CHECK(d->sample() && d->sample()->path == path && d->sample()->frames() == 0);  // projects keep just the path
    std::string err;
    g.unlock(); CHECK(files::save_project(e, "CARD", &err)); g.lock();
    engine::Engine b;
    four_sounds(b);
    auto gb = b.lock();
    CHECK(files::load_project(b, "CARD", &err) && b.track(2).source()->disk() && b.track(2).source()->disk()->path() == path);
  }
}

TEST(autosave) {
  CardFor card("magpie-autosave");
  namespace fs = std::filesystem;
  const fs::path dir = card.root / "MAGPIE/projects";
  auto settle = [] { std::this_thread::sleep_for(std::chrono::milliseconds(300)); };
  {
    surface::LoopbackPort port;
    engine::Engine e;
    App app(e, port);
    app.autosave(true);
    app.start();
    int64_t now = 0;
    for (; now < 130000; now += 500) app.tick(now);
    CHECK(!fs::exists(dir / "AUTOSAVE"));  // nothing was touched, so nothing's written
    { auto g = e.lock(); e.track(0).source(); auto s = ring(300, 2.0f, 0); e.load_tape(2, s, 1); e.set_bpm(97); }
    surface::Event ev; ev.type = surface::Event::Type::PadDown; ev.pad = 1; ev.value = 90;
    app.handle(ev, now); ev.type = surface::Event::Type::PadUp; app.handle(ev, now + 80);
    app.tick(now + 500);
    settle();
    CHECK(!fs::exists(dir / "AUTOSAVE/project.txt"));  // the hand was there a moment ago
    for (int k = 0; k < 70; ++k) app.tick(now + 2000 + k * 1000);
    settle();
    CHECK(fs::exists(dir / "AUTOSAVE/project.txt"));
    int tapes = 0; for (auto& f : fs::directory_iterator(dir / "AUTOSAVE")) tapes += f.path().extension() == ".wav" && f.path().filename().string().starts_with("tape-");
    CHECK(tapes == 1);
    now += 100000;
    const auto when = fs::last_write_time(dir / "AUTOSAVE/tape-1.wav");
    ev.type = surface::Event::Type::PadDown; app.handle(ev, now);
    { auto g = e.lock(); e.set_bpm(98); }
    for (int k = 0; k < 70; ++k) app.tick(now + 2000 + k * 1000);
    settle();
    CHECK(files::load_text((dir / "AUTOSAVE/project.txt").string()).find("bpm 98") != std::string::npos);
    CHECK(fs::last_write_time(dir / "AUTOSAVE/tape-1.wav") == when);  // the tape went to the card once
  }  // and the power goes
  {
    surface::LoopbackPort port;
    engine::Engine e;
    App app(e, port);
    app.autosave(true);
    app.start();
    app.tick(10);
    CHECK(app.model().view == "RECOVER");
    CHECK(fs::exists(dir / "RECOVERED/project.txt") && !fs::exists(dir / "AUTOSAVE"));
    surface::Event ev; ev.type = surface::Event::Type::ButtonDown; ev.button = surface::Button::B3;
    app.handle(ev, 3000); ev.type = surface::Event::Type::ButtonUp; app.handle(ev, 3080);
    app.tick(3200);
    CHECK(static_cast<int>(std::lround(e.bpm())) == 98);
    CHECK(!e.track(2).tape.empty());
    app.shutdown();  // left properly: nothing to recover next time
    CHECK(!fs::exists(dir / "AUTOSAVE") && fs::exists(dir / "LAST-SESSION/project.txt"));
  }
  {
    surface::LoopbackPort port;
    engine::Engine e;
    App app(e, port);
    app.autosave(true);
    app.start();
    app.tick(10);
    CHECK(app.model().view != "RECOVER");
  }
}

// The song that comes on the card opens from any card, under any name, with its tapes and its parts.
TEST(whole_track) {
  namespace fs = std::filesystem;
  const std::string old_root = std::getenv("MAGPIE_ROOT") ? std::getenv("MAGPIE_ROOT") : "";
  const fs::path root = fs::temp_directory_path() / "magpie-whole-track";
  for (const char* name : {"DOWNTEMPO", "RENAMED", "BREAK TECHNO", "JAZZ BLUES"}) {
    const bool rave = std::string_view(name) == "BREAK TECHNO", blues = std::string_view(name) == "JAZZ BLUES";
    fs::remove_all(root);
    fs::create_directories(root / "MAGPIE/projects");
    fs::copy(rave ? "projects/BREAK TECHNO" : blues ? "projects/JAZZ BLUES" : "projects/DOWNTEMPO", root / "MAGPIE/projects" / name, fs::copy_options::recursive);
    setenv("MAGPIE_ROOT", root.c_str(), 1);
    engine::Engine e;
    std::string err;
    CHECK(files::load_project(e, name, &err));
    CHECK(err.empty());
    CHECK(e.song_on && e.song.size() == (rave ? 12u : blues ? 11u : 6u));
    int stored = 0, tapes = 0;
    for (int k = 0; k < engine::kScenes; ++k) stored += e.scene(k).stored;
    CHECK(stored == (rave ? 9 : blues ? 11 : 5));
    if (blues) {  // eleven scenes of four bars of twelve, an organ and a bass from files, and a shaker on the last drum
      CHECK(e.song[0].bars == 6 && e.song[0].scene == 4 && e.scene(3).steps[2]->length == 96 && e.scene(3).steps[1]->length == 48 && e.scene(3).devices[2].front().id == "tonewheel.syn" && e.scene(3).devices[1].front().id == "upright.syn" && e.scene(0).devices[3].size() == 5);
      const auto* st = dynamic_cast<const dsp::Strike*>(e.track(0).source()); CHECK(st && st->scripted(7) && st->scripted(1) && !st->scripted(0));
    }
    if (rave) { int cut = 0; for (int k = 0; k < engine::kScenes; ++k) if (e.scene(k).stored) { const auto& d = e.scene(k).devices[0].front(); cut += dsp::cuts_samples(d.id) && d.sample && d.sample->frames() > 100000; } CHECK(cut == 9); }  // its break is in every scene
    for (int k = 0; k < engine::kScenes; ++k) for (const auto& tp : e.scene(k).tape) tapes += !tp.empty();
    for (int k = 0; k < engine::kTracks; ++k) tapes += !e.track(k).tape.empty();
    CHECK(tapes >= (blues ? 0 : rave ? 1 : 2));
    e.play();
    float l[dsp::kBlock], r[dsp::kBlock], loud = 0;
    for (int k = 0; k < 44100 * 20 / dsp::kBlock; ++k) { e.render(l, r, nullptr, nullptr, dsp::kBlock); for (float x : l) { loud = std::max(loud, std::fabs(x)); } }
    CHECK(loud > 0.05f && loud <= 1.0f);
  }
  fs::remove_all(root);
  if (old_root.empty()) unsetenv("MAGPIE_ROOT"); else setenv("MAGPIE_ROOT", old_root.c_str(), 1);
}

// My own tunings and wavetables, loaded from the card and kept with the project.
TEST(user_files) {
  namespace fs = std::filesystem;
  const std::string old_root = std::getenv("MAGPIE_ROOT") ? std::getenv("MAGPIE_ROOT") : "";
  setenv("MAGPIE_ROOT", "/tmp/magpie-user", 1);
  fs::remove_all("/tmp/magpie-user"); fs::create_directories(files::tunings_dir()); fs::create_directories(files::wavetables_dir()); fs::create_directories(files::samples_dir());
  std::ofstream(files::tunings_dir() + "/five.scl") << "! five.scl\nFive equal\n 5\n!\n 240.\n 480.\n 720.\n 960.\n 2/1\n";
  std::ofstream(files::tunings_dir() + "/broken.scl") << "Broken\n3\n100.\nhello\n2/1\n";
  std::vector<float> w;  // two frames: a sine, then its third harmonic
  for (int f = 0; f < 2; ++f) for (int i = 0; i < 2048; ++i) w.push_back(0.8f * std::sin(6.2831853f * static_cast<float>(i * (f ? 3 : 1)) / 2048));
  std::string err;
  CHECK(files::save_wav(files::wavetables_dir() + "/two.wav", w, w, &err));
  std::vector<float> cents;
  for (const char* bad : {"", "x\n0\n", "x\n2\n1\n", "x\n1\n-1/2\n", "x\n1\n0\n", "x\n1\n.\n", "x\n1\n-100.\n", "x\n999\n1\n"}) { CHECK(!dsp::parse_scl(bad, &cents, &err)); CHECK(!err.empty()); }
  {
    Rig r; r.app.start();
    { auto g = r.e.lock(); r.e.replace(0, 0, "wavetable"); }
    auto open = [&](const char* item) {
      r.send(join({down(Button::Shift), tap(Button::EncoderPush), up(Button::Shift)}));
      for (const std::string& want : {std::string("SOUND"), std::string(item)}) {
        for (int k = 0; k < 60 && r.app.model().items[static_cast<size_t>(r.app.model().index)] != want; ++k) r.send({0xB0, 100, 0x01});
        CHECK(r.app.model().items[static_cast<size_t>(r.app.model().index)] == want);
        r.send(tap(Button::EncoderPush));
      }
    };
    open("YOUR TUNINGS");
    CHECK(r.app.model().items.size() == 2);
    r.send(tap(Button::EncoderPush));  // broken.scl is first
    CHECK(r.app.overlay().find("NOTE 2 ISN'T A NUMBER") != std::string::npos);
    open("YOUR TUNINGS"); r.send({0xB0, 100, 0x01}); r.send(tap(Button::EncoderPush));
    auto* s = r.e.track(0).source();
    CHECK(s->text(params::param_index(s->spec(), "TUNING")) == "USER"); CHECK(dsp::tuning(11).size() == 5);
    CHECK(std::fabs(dsp::tuning(11).hz(5, 60) / dsp::tuning(11).hz(0, 60) - 2) < 1e-4f);
    open("YOUR WAVETABLES"); r.send(tap(Button::EncoderPush));
    CHECK(s->text(params::param_index(s->spec(), "TABLE A")) == "USER"); CHECK(files::user_table().name == "two.wav");
    auto third = [&](float pos) {  // how much of it is the third harmonic
      auto d = dsp::make_device("wavetable"); d->touch = {};
      auto put = [&](const char* l, float x) { const int i = params::param_index(d->spec(), l); d->set(i, params::to_norm(d->spec().params[i], x)); };
      put("TABLE A", 8); put("POS A", pos); put("BLEND", 0); put("ANIMATE", 10); put("APX", 0); put("DETUNE", 0); put("ATTACK", 0); put("SUSTAIN", 100); put("TUNING", 0);
      for (int i = 0; i < d->count(); ++i) if (d->label(i) == "ANIMATE") d->set(i, 0);
      d->note_on(12, 1);
      double a[2] = {}, b[2] = {};
      dsp::Ctx c;
      for (int k = 0; k < 300; ++k) { float l[128] = {}, rr[128] = {}; d->process(l, rr, 128, c); if (k > 50) for (int i = 0; i < 128; ++i) for (int h = 0; h < 2; ++h) { const double x = 6.283185307 * 261.6256 * (h ? 3 : 1) * (k * 128 + i) / 44100; a[h] += static_cast<double>(l[i]) * std::cos(x); b[h] += static_cast<double>(l[i]) * std::sin(x); } }
      const double one = std::hypot(a[0], b[0]), three = std::hypot(a[1], b[1]);
      return three / (one + three);
    };
    const double at0 = third(0), at1 = third(100);
    CHECK(at0 < at1 - 0.2);
    CHECK(files::save_project(r.e, "mine", &err));
  }
  std::vector<float> plain; for (int i = 1; i <= 12; ++i) plain.push_back(100.0f * static_cast<float>(i));
  dsp::set_user_tuning(plain); dsp::set_user_table({});
  fs::remove_all(files::tunings_dir()); fs::remove_all(files::wavetables_dir());  // another card: the project brought its own
  engine::Engine e; err.clear();
  CHECK(files::load_project(e, "mine", &err)); CHECK(err.empty()); CHECK(dsp::tuning(11).size() == 5); CHECK(files::user_table().name == "two.wav");
  dsp::set_user_tuning(plain); dsp::set_user_table({});
  if (old_root.empty()) unsetenv("MAGPIE_ROOT"); else setenv("MAGPIE_ROOT", old_root.c_str(), 1);
}

// Leaving a scene doesn't cut its echoes off, and saving doesn't stop the music.
TEST(tails_and_saving) {
  const Classic four;
  std::array<float, 128> l{}, r{};
  auto level = [&](engine::Engine& e, int periods) { double s = 0; for (int k = 0; k < periods; ++k) { e.render(l.data(), r.data(), nullptr, nullptr, 128); for (float x : l) s += static_cast<double>(x) * static_cast<double>(x); } return std::sqrt(s / (128.0 * periods)); };
  for (int ringing = 0; ringing < 2; ++ringing) {
    engine::Engine e;
    { auto g = e.lock();
      e.replace(0, 0, "lattice"); two_left(e, 0); CHECK(e.add(0, "reverb", 1));
      auto* rv = e.track(0).lane[1].get();
      if (!ringing) e.toggle_bypass(0, 1);
      (void)rv;
      e.store_scene(0); e.store_scene(1); e.remove(0, 1); e.stock(); e.keep_scene();
      e.cue_scene(0);
      for (int k : {0, 4, 7}) e.note_on(0, k, 1); }
    level(e, 200);
    { auto g = e.lock(); e.track(0).source()->kill(); e.cue_scene(1); CHECK(e.track(0).lane.size() > 0 && e.track(0).lane[1]->id() != "reverb"); }
    level(e, 10);
    const double after = level(e, 100);
    if (ringing) CHECK(after > 1e-4); else CHECK(after < 1e-4);
    { auto g = e.lock(); e.stock(); CHECK((e.track(0).tails[0].d != nullptr) == (ringing == 1)); }
    level(e, 100);  // stock() while it rings mustn't take it away
    if (ringing) { auto g = e.lock(); e.cue_scene(0); CHECK(e.track(0).tails[0].d == nullptr && e.track(0).lane[1]->id() == "reverb"); e.cue_scene(1); }
    level(e, 3500);
    { auto g = e.lock(); CHECK(e.track(0).tails[0].d == nullptr); e.stock(); CHECK(e.made_late == 0); }
  }
  {  // a big project saved while it plays: not one period goes missing
    engine::Engine e; std::string err;
    { auto g = e.lock(); for (int s = 0; s < 24; ++s) e.store_scene(s);
      auto big = std::make_shared<dsp::Sample>(); big->l.assign(44100 * 20, 0.2f); big->r = big->l;
      e.replace(1, 0, "sampler"); e.track(1).source()->set_sample(big); e.metronome = true; e.play(); }
    std::atomic<bool> run{true};
    std::atomic<int> periods{0}, silent{0};
    std::thread audio([&] {
      std::array<float, 128> a{}, b{};
      while (run) { const double was = e.beat(); e.render(a.data(), b.data(), nullptr, nullptr, 128); ++periods; if (e.beat() == was) ++silent; std::this_thread::sleep_for(std::chrono::microseconds(500)); }
    });
    while (periods < 20) std::this_thread::yield();
    CHECK(files::save_project(e, "while-playing", &err));
    const int during = periods, missed = silent;
    run = false; audio.join();
    CHECK(during > 40); CHECK(missed <= during / 50);
    if (missed > during / 50) std::printf("saving: %d of %d periods silent\n", missed, during);
  }
}

// It was called CHISEL: a card from then comes across whole, once, and its projects open.
TEST(renamed) {
  namespace fs = std::filesystem;
  const fs::path sd = files::sd_root(), old = sd / "CHISEL", now = sd / "MAGPIE";
  fs::remove_all(old); fs::remove(now / "from-chisel.txt"); fs::remove_all(now / "projects/WAS-CHISEL"); fs::remove(now / "samples/was.wav");
  std::string err; { engine::Engine e; e.main_db = -3; CHECK(files::save_project(e, "WAS-CHISEL", &err)); }
  std::string t = files::load_text((now / "projects/WAS-CHISEL/project.txt").string()); CHECK(t.rfind("magpie 4", 0) == 0);
  // back to how CHISEL would have left it, playing a sample from its own folder
  std::vector<float> tone(4410); for (size_t k = 0; k < tone.size(); ++k) tone[k] = 0.3f * std::sin(static_cast<float>(k) * 0.05f);
  fs::create_directories(old / "samples"); fs::create_directories(old / "projects/WAS-CHISEL"); fs::create_directories(old / "presets");
  CHECK(files::save_wav((old / "samples/was.wav").string(), tone, tone, &err));
  t.replace(0, 6, "chisel"); const auto dev = t.find("\ndevice strike"); CHECK(dev != std::string::npos);
  CHECK(files::save_text((old / "projects/WAS-CHISEL/project.txt").string(), t)); fs::remove_all(now / "projects/WAS-CHISEL");
  CHECK(files::save_text((old / "presets/MINE.preset").string(), "old")); CHECK(files::save_text((now / "presets/MINE.preset").string(), "new"));
  int told = 0; const auto m = files::bring_from_chisel([&](int, int all) { ++told; CHECK(all == 2); });
  CHECK(m.ran && m.copied == 2 && m.failed == 0 && told == 2);
  CHECK(fs::exists(now / "samples/was.wav") && fs::exists(old / "samples/was.wav"));       // copied, not moved
  CHECK(files::load_text((now / "presets/MINE.preset").string()) == "new");                // nothing of MAGPIE's is replaced
  CHECK(!files::bring_from_chisel().ran);                                                  // once
  engine::Engine e; CHECK(files::load_project(e, "WAS-CHISEL", &err)); CHECK(std::fabs(e.main_db + 3) < 0.01f);
  // a sample it names in the old folder plays from the new one, so the old one can go
  std::string p; { engine::Engine s; s.replace(0, 0, "sampler"); auto got = files::load_wav((now / "samples/was.wav").string(), &err); CHECK(got != nullptr); s.track(0).source()->set_sample(got); CHECK(files::save_project(s, "WAS-SAMPLE", &err)); p = files::load_text((now / "projects/WAS-SAMPLE/project.txt").string()); }
  const std::string ref = (now / "samples/was.wav").string(), was = (old / "samples/was.wav").string(); CHECK(p.find(ref) != std::string::npos);
  for (size_t at; (at = p.find(ref)) != std::string::npos;) p.replace(at, ref.size(), was);
  CHECK(files::save_text((now / "projects/WAS-SAMPLE/project.txt").string(), p)); fs::remove_all(old);
  engine::Engine b; CHECK(files::load_project(b, "WAS-SAMPLE", &err)); CHECK(b.track(0).source()->held() && b.track(0).source()->held()->path == ref);
  fs::remove(now / "from-chisel.txt"); fs::remove(now / "presets/MINE.preset");
}

// SAMPLE in a file: any number, each with a name; picked, played, kept by scenes and saved.
TEST(file_samples) {
  auto& lib = magpie::modules::Library::get();
  auto wrong = [&](const char* t, const char* says) { const auto& e = lib.add("bad.syn", t); const bool ok = !e.module && e.problem.text.find(says) != std::string::npos; if (!ok) std::printf("  %s: %s\n", t, e.problem.text.c_str()); CHECK(ok); };
  wrong("out = play(body, note)", "SAMPLE BODY"); wrong("sample BODY\nout = play(bodi, note)", "DID YOU MEAN BODY"); wrong("sample BODY\nout = body", "IS A SAMPLE"); wrong("sample BODY\nout = play(body)", "IT GOES LIKE THIS");
  wrong("sample A\nsample A\nout = play(a, note)", "TWO SAMPLES"); wrong("sample A\nknob A 0 to 1\nout = play(a, note)", "PICK ANOTHER"); wrong("sample PLAY\nout = play(play, note)", "MEANS SOMETHING"); wrong("sample A\na = 1\nout = a", "IS A SAMPLE");
  {  // forty of them
    std::string t, sum = "out = 0"; for (int k = 0; k < 40; ++k) { t += "sample S" + std::to_string(k) + "\n"; sum += " + play(s" + std::to_string(k) + ", note)"; }
    const auto& e = lib.add("many.syn", t + sum); CHECK(e.module && e.module->samples.size() == 40 && dsp::make_device("many.syn")->slots() == 40);
  }
  CHECK(lib.add("natural.syn", "natural = 3\nout = sine(natural)").module);  // a name of my own still wins
  auto tone = [](float hz, float secs, const char* path) { auto s = std::make_shared<dsp::Sample>(); for (int i = 0; i < static_cast<int>(secs * 44100); ++i) { s->l.push_back(0.5f * std::sin(6.2831853f * hz * static_cast<float>(i) / 44100)); s->r.push_back(0); } s->path = path; return s; };
  CHECK(lib.add("pair.syn", "sample ONE\nsample TWO\nknob BLEND 0 to 100 start 0\nout = mix(play_left(one, note), play_left(two, note, 0, 1), blend)").module);
  std::vector<float> l(dsp::kBlock), r(dsp::kBlock);
  auto hears = [&](dsp::Device& d) { int cross = 0; float prev = 0, top = 0; d.kill(); d.note_on(0, 1); for (int k = 0; k < 172; ++k) { std::fill(l.begin(), l.end(), 0.0f); r = l; dsp::Ctx c; d.process(l.data(), r.data(), dsp::kBlock, c); for (float x : l) { cross += prev <= 0 && x > 0; prev = x; top = std::max(top, std::fabs(x)); } } return top < 1e-4f ? 0.0f : static_cast<float>(cross) * 44100 / (172 * dsp::kBlock); };
  engine::Engine e; e.replace(0, 0, "pair.syn");
  auto* d = e.track(0).source(); CHECK(d->bundle() && d->bundle()->size() == 2 && hears(*d) > 0);  // something to hear before anything's picked
  d->put_slot(0, tone(440, 2, "/a.wav")); d->put_slot(1, tone(200, 0.1f, "/b.wav"));
  CHECK(std::fabs(hears(*d) - 440) < 6); d->set(0, 1); CHECK(std::fabs(hears(*d) - 200) < 6);  // pad 1 is the speed it was recorded at, and TWO goes round
  d->kill(); d->note_on(12, 1); { int cross = 0; float prev = 0; for (int k = 0; k < 172; ++k) { std::fill(l.begin(), l.end(), 0.0f); r = l; dsp::Ctx c; d->process(l.data(), r.data(), dsp::kBlock, c); for (float x : l) { cross += prev <= 0 && x > 0; prev = x; } } CHECK(std::abs(cross - 200) < 8); }  // an octave up, in half a second
  // each scene has its own, and the project keeps them all
  e.store_scene(0); e.store_scene(1); d = e.track(0).source(); d->put_slot(1, tone(300, 0.1f, "")); e.store_scene(1);
  e.launch_quantize = 2; e.cue_scene(0); for (int k = 0; k < 8; ++k) e.render(l.data(), r.data(), nullptr, nullptr, dsp::kBlock);
  CHECK(std::fabs(hears(*e.track(0).source()) - 200) < 6);
  std::string err; { files::save_wav(files::samples_dir() + "/pairone.wav", tone(440, 1, "")->l, tone(440, 1, "")->l, &err); }
  e.track(0).source()->put_slot(0, files::load_wav(files::samples_dir() + "/pairone.wav", &err)); e.track(0).source()->put_slot(1, tone(250, 0.1f, "")); e.store_scene(0);
  CHECK(files::save_project(e, "PAIR", &err));
  engine::Engine b; CHECK(files::load_project(b, "PAIR", &err)); auto* n = b.track(0).source();
  CHECK(n->id() == "pair.syn" && n->slots() == 2 && (*n->bundle())[0]->path.ends_with("pairone.wav") && std::fabs(hears(*n) - 250) < 6);
  const auto& sc = b.scene(1).devices[0][0]; CHECK(sc.bundle && (*sc.bundle)[1] && std::abs(static_cast<int>((*sc.bundle)[1]->frames()) - 4410) < 3);
  // picking them on the panel: B2 goes through the names, and the next empty one is offered
  Rig rg; { auto g = rg.e.lock(); rg.e.replace(0, 0, "pair.syn"); } rg.app.start();
  rg.send(tap(Button::SampleSelect)); CHECK(rg.app.model().b[1] == "TO: ONE"); rg.send(tap(Button::B2)); CHECK(rg.app.model().b[1] == "TO: TWO"); rg.send(tap(Button::B2)); CHECK(rg.app.model().b[1] == "TO: TAPE"); rg.send(tap(Button::B2)); rg.send(tap(Button::B2)); CHECK(rg.app.model().b[1] == "TO: ONE");
  rg.send(tap(Button::B3)); CHECK(rg.app.overlay().find("→ ONE") != std::string::npos && rg.app.overlay().find("TWO NEXT") != std::string::npos); rg.send(tap(Button::SampleSelect)); CHECK(rg.app.model().b[1] == "TO: TWO");
  // an effect can have them too
  CHECK(lib.add("dust.efx", "sample DUST\nout = in + play(dust, natural, 0, 1)").module);
  { auto g = rg.e.lock(); two_left(rg.e, 0); const int at = static_cast<int>(rg.e.track(0).lane.size()); CHECK(rg.e.add(0, "dust.efx", at) && rg.e.track(0).lane[static_cast<size_t>(at)]->slots() == 1); }
  CHECK(lib.add("start.syn", "choice SHAPE soft, hard, wild start hard\nout = sine(note)").module && dsp::make_device("start.syn")->text(0) == "HARD"); wrong("choice SHAPE soft, hard start loud\nout = 1", "START ISN'T ONE");
  // the ones built in are there with no card, and a file of the same name takes their place
  CHECK(lib.find("phasebend.syn") && lib.find("duckecho.efx"));
}

// PICTURE lines: what a file draws of itself, and what they say when they can't.
TEST(file_pictures) {
  auto& lib = magpie::modules::Library::get();
  using L = dsp::Visual::Layer;
  auto wrong = [&](const char* t, int line, const char* says) { const auto& e = lib.add("bad.syn", t); const bool ok = !e.module && e.problem.line == line && e.problem.text.find(says) != std::string::npos; if (!ok) std::printf("  %s: %d %s\n", t, e.problem.line, e.problem.text.c_str()); CHECK(ok); };
  wrong("out = saw(note)\npicture", 2, "SOMETHING TO DRAW"); wrong("picture blub\nout = saw(note)", 1, "I DON'T KNOW BLUB"); wrong("out = saw(note)\npicture dot x", 2, "NEEDS TWO"); wrong("out = saw(note)\npicture line sine(x)", 2, "USE SIN(X)");
  wrong("a = ramp(note)\nb = lowpass(a, 500)\nout = b\npicture line b across a", 4, "LINE 2 REMEMBERS"); wrong("out = 1\npicture line out across zed", 2, "I DON'T KNOW ZED"); wrong("out = 1\npicture sample zed", 2, "NO SAMPLE CALLED"); wrong("out = 1\npicture out height 5 to 2", 2, "BIGGER");
  wrong("out = 1\npicture out over 90 seconds", 2, "30 SECONDS"); wrong("out = 1\npicture out, 5", 2, "JUST ONE"); wrong("out = 1\npicture line x, x", 2, "TOO MANY");
  { std::string t = "out = 1\n"; for (int k = 0; k < 9; ++k) t += "picture out\n"; wrong(t.c_str(), 10, "8 PICTURE"); }
  std::vector<float> l(dsp::kBlock), r(dsp::kBlock);
  auto run = [&](dsp::Device& d, int blocks) { for (int k = 0; k < blocks; ++k) { std::fill(l.begin(), l.end(), 0.0f); r = l; dsp::Ctx c; d.process(l.data(), r.data(), dsp::kBlock, c); } };
  auto drawn = [](const dsp::Device& d) { dsp::Visual v; d.visual(v); return v.layers; };
  {  // none: as before. A picture doesn't change the sound, or what it costs to make
    CHECK(lib.add("plain.syn", "a = ramp(note)\nout = sin(a * 2 * pi)").module && lib.add("drawn.syn", "picture left dim line x\npicture line sin(a * 2 * pi) across a\nknob BEND 0 to 100 start 30\npicture bar bend / 100\npicture right dot x, hit\na = ramp(note)\nout = sin(a * 2 * pi)").module);
    auto p = dsp::make_device("plain.syn"), q = dsp::make_device("drawn.syn"); CHECK(drawn(*p).empty()); p->note_on(3, 1); q->note_on(3, 1);
    bool same = true; for (int k = 0; k < 40; ++k) { run(*p, 1); auto a = l; run(*q, 1); (void)drawn(*q); for (size_t i = 0; i < a.size(); ++i) same &= std::fabs(a[i] - l[i]) < 1e-6f; } CHECK(same);
    const auto v = drawn(*q); CHECK(v.size() == 4 && v[0].half == 1 && v[0].dim && v[1].kind == L::Kind::Line && v[2].kind == L::Kind::Bar && v[3].kind == L::Kind::Dot && v[3].half == 2);
    CHECK(std::fabs(v[0].a[0] - 0.5f) < 0.01f && std::fabs(v[0].a[127] - 1) < 0.01f && std::fabs(v[1].a[32] - 1) < 0.02f && std::fabs(v[1].a[95] - 0) < 0.02f && std::fabs(v[2].a[0] - 0.3f) < 0.01f && std::fabs(v[3].b[0] - 1) < 0.01f);
  }
  {  // with nothing playing it still follows the knobs; ACROSS goes over anything, and only what comes from it moves
    CHECK(lib.add("idle.syn", "knob FALL 100 to 2000 start 1000 ms\nms = age * 1000\nshape = limit(1 - ms / fall, 0, 1)\nout = saw(note) * shape\npicture line shape across ms 0 to 2000 height 0 to 1").module);
    auto d = dsp::make_device("idle.syn"); auto a = drawn(*d)[0].a; CHECK(std::fabs(a[0] - 1) < 0.01f && std::fabs(a[32] - 0.5f) < 0.02f && a[70] < 0.01f);
    d->set(0, 1); a = drawn(*d)[0].a; CHECK(std::fabs(a[64] - 0.5f) < 0.02f);
  }
  {  // a stack: nine, the far one first, and the lit one is where it is now
    CHECK(lib.add("stack.syn", "ms = age * 1000\na = ramp(note)\nfade = limit(1 - ms / 1000, 0, 1)\nout = sin(a * 2 * pi) * fade\npicture stack a * fade across a through ms 0 to 1000 height 0 to 1").module);
    auto d = dsp::make_device("stack.syn"); auto v = drawn(*d); CHECK(v.size() == 9 && v[0].back == 1 && v[8].back == 0 && !v[8].dim && v[0].dim && std::fabs(v[8].a[127] - 1) < 0.01f && std::fabs(v[4].a[127] - 0.5f) < 0.01f && v[0].a[127] < 0.01f);
    d->note_on(0, 1); run(*d, 172); v = drawn(*d); int lit = -1, n = 0; for (int k = 0; k < 9; ++k) if (!v[static_cast<size_t>(k)].dim) { lit = k; ++n; } CHECK(n == 1 && lit == 4);  // half a second in
    wrong("out = 1\npicture stack out across x", 2, "A STACK LOOKS LIKE"); wrong("a = ramp(note)\nout = a\npicture stack a across a through b", 3, "I DON'T KNOW B");
  }
  {  // a trace is what happened: names of your own that are also words here still work
    CHECK(lib.add("trace.efx", "over = smooth(abs(in), 5)\nout = in\npicture over over 1 second height 0 to 1").module);
    auto d = dsp::make_device("trace.efx"); dsp::Ctx c;
    for (int k = 0; k < 172; ++k) { std::fill(l.begin(), l.end(), 0.5f); r = l; d->process(l.data(), r.data(), dsp::kBlock, c); }
    for (int k = 0; k < 172; ++k) { std::fill(l.begin(), l.end(), 0.0f); r = l; d->process(l.data(), r.data(), dsp::kBlock, c); }
    const auto a = drawn(*d)[0].a; CHECK(a[20] > 0.45f && a[110] < 0.05f);
  }
  {  // a sample's outline
    CHECK(lib.add("look.syn", "sample ONE\nout = play(one, note)\npicture sample one").module); engine::Engine e; e.replace(0, 0, "look.syn");
    auto s = std::make_shared<dsp::Sample>(); for (int i = 0; i < 44100; ++i) { s->l.push_back(i < 22050 ? 0.8f * std::sin(static_cast<float>(i) * 0.1f) : 0); } s->r = s->l; e.track(0).source()->put_slot(0, s);
    const auto v = drawn(*e.track(0).source()); CHECK(v.size() == 1 && v[0].kind == L::Kind::Outline && v[0].a[30] > 0.85f && v[0].b[30] < 0.15f && std::fabs(v[0].a[100] - 0.5f) < 0.01f);
  }
  {  // rubbish never breaks it
    const char* pieces[] = {"left", "right", "dim", "line", "dot", "bar", "sample", "trace", "stack", "through", "x", "a", ",", "across", "over", "height", "0", "1", "to", "seconds", "sin(x)", "saw(a)", "-", "*", "(", ")", "out", "note", "ms"};
    dsp::Rng rng(9); int made = 0;
    for (int k = 0; k < 6000; ++k) { std::string t = "a = ramp(note)\nout = lowpass(a, 900)\npicture"; for (int n = 0; n < 1 + static_cast<int>(rng.next() % 7); ++n) t += std::string(" ") + pieces[rng.next() % std::size(pieces)]; magpie::modules::Problem p; auto m = magpie::modules::compile("fuzz.syn", t, &p); CHECK(m || !p.text.empty()); if (m && k % 7 == 0) { const auto& e = lib.add("fuzz.syn", t); if (e.module) { ++made; auto d = dsp::make_device("fuzz.syn"); (void)drawn(*d); d->note_on(0, 1); run(*d, 3); for (const auto& y : drawn(*d)) for (float z : y.a) CHECK(z >= 0 && z <= 1); } } }
    CHECK(made > 10);
  }
}

// NEW PROJECT, names picked for me, the knobs while I write step after step, and KNOB FX with SHIFT.
TEST(new_project) {
  const std::vector<uint8_t> cw = {0xB0, 100, 0x01};
  auto sh = [](Button b) { return join({down(Button::Shift), tap(b), up(Button::Shift)}); };
  auto item = [](Rig& r) { const auto m = r.app.model(); return m.items.empty() ? std::string() : m.items[static_cast<size_t>(m.index)]; };
  auto pick = [&](Rig& r, const std::string& what) { for (int k = 0; k < 60 && item(r) != what; ++k) r.send(cw); CHECK(item(r) == what); r.send(tap(Button::EncoderPush)); };
  std::filesystem::remove_all(files::projects_dir());
  Rig r; { auto g = r.e.lock(); for (int t = 1; t < 4; ++t) r.e.replace(t, 0, "empty"); }
  r.app.start();
  { auto g = r.e.lock(); r.e.replace(1, 0, "lattice"); r.e.set_bpm(93); r.e.track(0).pattern = engine::Pattern{}; r.e.track(1).pattern.rows[0][3].on = true; r.e.track(0).mix.pan = 0.5f; r.e.store_scene(2); r.e.recall_scene(2); }
  r.send(sh(Button::EncoderPush)); pick(r, "PROJECT"); pick(r, "NEW PROJECT");
  CHECK(r.app.model().view == "NEW PROJECT" && item(r) == "SAVE THIS ONE FIRST");
  r.send(tap(Button::B1)); { auto g = r.e.lock(); CHECK(r.e.track(1).source()->id() == "lattice"); }  // BACK: nothing happened
  r.send(sh(Button::EncoderPush)); pick(r, "PROJECT"); pick(r, "NEW PROJECT"); pick(r, "SAVE THIS ONE FIRST");
  CHECK(r.app.model().b[1] == "RANDOM");
  std::set<std::string> names;
  for (int k = 0; k < 40; ++k) { r.send(tap(Button::B2)); const auto n = r.app.model().items[0]; CHECK(n.size() <= 16 && n.find(' ') != std::string::npos && r.app.model().b[1] == "RANDOM"); names.insert(n); }
  CHECK(names.size() > 25);
  const std::string name = r.app.model().items[0];
  r.send(tap(Button::B3));
  CHECK(std::filesystem::exists(files::projects_dir() + "/" + name + "/project.txt"));
  { engine::Engine fresh; auto g = r.e.lock();
    CHECK(r.e.track(1).source()->id() == "empty" && r.e.track(0).pattern.rows[0][0].on && !r.e.track(1).pattern.rows[0][3].on && r.e.track(0).mix.pan == fresh.track(0).mix.pan && r.e.bpm() == fresh.bpm());
    for (int k = 1; k < engine::kScenes; ++k) CHECK(r.e.scene_stored(k) == fresh.scene_stored(k)); }
  CHECK(r.app.view() == View::Sound);
  // a letter changed: B2 takes letters out again, and with none left it offers names once more
  r.send(join({down(Button::Shift), pad(16), up(Button::Shift)})); pick(r, "SAVE AS NEW"); r.send(tap(Button::B2)); r.send(tap(Button::Minus)); CHECK(r.app.model().b[1] == "DELETE");
  r.send(sh(Button::B2)); CHECK(r.app.model().items[0].empty() && r.app.model().b[1] == "RANDOM"); r.send(tap(Button::B1)); r.send(tap(Button::B1));
  // the one I saved is still all there
  { std::string err; auto g = r.e.lock(); CHECK(files::load_project(r.e, name, &err) && r.e.track(1).source()->id() == "lattice" && std::fabs(r.e.bpm() - 93) < 0.1f); }
  {  // writing step after step, stopped: what NOTE shows is the step just written, and no message covers it
    Rig q; { auto g = q.e.lock(); q.e.replace(0, 0, "lattice"); q.e.track(0).pattern = engine::Pattern{}; q.e.track(0).pattern.rows[0][6].on = true; }
    q.send(tap(Button::Seq)); q.send(tap(Button::SeqRecord));
    std::set<std::string> dashes;
    for (int k = 0; k < 4; ++k) { q.send(pad(3 + k)); const auto m = q.app.model(); for (const auto& c : m.rows[0]) if (c.value == "—") dashes.insert(c.label); }
    CHECK(dashes.empty());
    { auto g = q.e.lock(); for (int k = 0; k < 4; ++k) CHECK(q.e.track(0).pattern.rows[0][static_cast<size_t>(k)].on); }
  }
  {  // and on drums: a new drum going down doesn't blank the numbers of the step before it
    Rig q; { auto g = q.e.lock(); q.e.replace(0, 0, "strike"); q.e.track(0).pattern = engine::Pattern{}; }
    q.send(tap(Button::Seq)); q.send(tap(Button::SeqRecord)); if (q.app.model().rows[0][1].label != "VEL") q.send(tap(Button::B1));
    CHECK(q.app.model().rows[0][1].label == "VEL"); q.send(pad(1));
    for (int d : {3, 5, 2}) {
      const auto was = q.app.model().rows[0][1].value; CHECK(was != "—");
      q.send({0x99, surface::kPadNotes[static_cast<size_t>(d - 1)], 60}); CHECK(q.app.model().rows[0][1].value == was);
      q.send({0x89, surface::kPadNotes[static_cast<size_t>(d - 1)], 0}); CHECK(q.app.model().rows[0][1].value == "47" && q.app.model().rows[0][0].value == params::kStrikeVoices[d - 1].name);
    }
  }
  {  // the same three buttons everywhere: tabs, the lit one again is its next page, and modulators too
    Rig q; { auto g = q.e.lock(); q.e.replace(0, 0, "lattice"); q.e.add(0, "reverb"); }
    CHECK(q.app.model().b[0] == "SOUND" && q.app.model().b_on == 0); q.send(tap(Button::B1)); CHECK(q.app.model().page == "2/7"); q.send(tap(Button::B1)); CHECK(q.app.model().page == "1/7");
    for (const char* want : {"TOUCH", "2ND", "LEAN", "ENVELOPE", "EQ", "TOUCH"}) { q.send(tap(Button::B2)); CHECK(q.app.model().view == want && q.app.model().b_on == 1); }
    q.send(tap(Button::B1)); CHECK(q.app.model().page == "1/7");
    q.send(tap(Button::KnobFx)); q.send(cw); if (q.app.model().device == "+ ADD") q.send({0xB0, 100, 127});
    auto m = q.app.model(); CHECK(m.b[0] == "CHAIN" && m.b_on == 0 && m.device.find("REVERB") != std::string::npos); q.send(tap(Button::B1)); CHECK(q.app.model().page == "2/2");
    q.send(tap(Button::B2)); m = q.app.model(); CHECK(m.b[1] == "MODS" && m.b_on == 1 && m.device.rfind("MOD ", 0) == 0);
    { auto g = q.e.lock(); auto& md = q.e.track(0).mods[0]; md.type = engine::Modulator::Seq; md.targets[0] = engine::ModTarget{1, 0}; }
    q.send(tap(Button::B2)); m = q.app.model(); CHECK(m.page == "2/2" && m.rows[0][0].label == "VALUE"); q.send(tap(Button::B2)); CHECK(q.app.model().page == "1/2");
    { const bool was = q.e.track(0).mods[0].bipolar; q.send(tap(Button::B3)); CHECK(q.e.track(0).mods[0].bipolar != was); }
    q.send(sh(Button::B3)); CHECK(q.e.track(0).mods[0].targets[0].pos != 1);
    q.send(tap(Button::B1)); CHECK(q.app.model().device.find("REVERB") != std::string::npos);
    q.send(tap(Button::Mute)); for (const char* want : {"MAIN", "EQ", "OTT · LIMIT", "RECORD", "MAIN"}) { q.send(tap(Button::B2)); CHECK(q.app.model().device == want && q.app.model().b_on == 1); }
    q.send(tap(Button::B1)); CHECK(q.app.model().device == "TRACK 1" && q.app.model().b_on == 0);
    q.send(tap(Button::Seq)); q.send(tap(Button::Seq)); CHECK(q.app.model().b[0] == "SCENES"); q.send(tap(Button::B2)); CHECK(q.app.model().view == "SONG" && q.app.model().b_on == 1); q.send(tap(Button::B1)); CHECK(q.app.model().view == "SCENES");
  }
  {  // SHIFT + KNOB FX is for effects, wherever the cursor was
    Rig q; { auto g = q.e.lock(); q.e.replace(0, 0, "lattice"); }
    q.send(sh(Button::KnobFx));
    const auto m = q.app.model(); bool fx = false; for (const auto& n : m.items) { fx |= n == "REVERB"; CHECK(n != "WAVETABLE"); } CHECK(fx);
  }
}

TEST(default_project) {
  engine::Engine e;
  auto g = e.lock();
  CHECK(e.track(0).source()->id() == "strike" && e.track(0).pattern.rows[0][0].on);  // a sound and a beat on track 1
  for (int t = 1; t < 4; ++t) CHECK(e.track(t).source()->id() == "empty" && !engine::Engine::sequenced(e.track(t).source()));
  CHECK(e.replace(1, 0, "lattice") && engine::Engine::sequenced(e.track(1).source()));  // adding a sound
  CHECK(e.replace(1, 0, "empty"));                                                     // and taking it away
  g.unlock();
  Rig r;  // SOUND on an empty track: any pad opens the engine list, and B3 loads one
  { auto gg = r.e.lock(); r.e.replace(1, 0, "empty"); }
  r.send(join({down(Button::PadBank), pad(2), up(Button::PadBank)}));
  CHECK(r.app.model().visual_big == "+ ADD A SOUND");
  r.send(pad(7));
  CHECK(r.app.model().vis == magpie::screen::Model::Vis::List);
  r.send(tap(Button::B3));
  { auto gg = r.e.lock(); CHECK(r.e.track(1).source()->id() != "empty"); }
}
