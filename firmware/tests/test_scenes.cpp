// Scenes and the song.
#include "rig.hpp"

TEST(song) {
  std::vector<float> l(dsp::kBlock), r(dsp::kBlock);
  auto run = [&](engine::Engine& e, double beats) {
    double end;
    { auto g = e.lock(); end = e.beat() + beats; }
    for (int guard = 0; guard < 200000; ++guard) {
      { auto g = e.lock(); if (e.beat() >= end || !e.playing()) break; }
      e.render(l.data(), r.data(), nullptr, nullptr, dsp::kBlock);
    }
  };
  auto count = [](const engine::Pattern& p) { int n = 0; for (auto& row : p.rows) for (auto& s : row) n += s.on; return n; };
  {  // a scene keeps its steps, tape, mutes and sounds; another scene has its own
    engine::Engine e;
    int verse;
    { auto g = e.lock(); verse = count(e.track(0).pattern); CHECK(verse > 0); e.play(); }
    run(e, 8.1);
    auto g = e.lock();
    e.store_scene(1);                                   // the chorus begins as the verse
    CHECK(e.press(0) && count(e.track(0).pattern) == 0);
    e.track(1).mix.mute = true;
    e.track(0).source()->set(3, 0.9f);
    e.stop();
    e.cue_scene(0);
    CHECK(e.playing_scene() == 0 && count(e.track(0).pattern) == verse && e.track(0).tape.empty() && !e.track(1).mix.mute);
    CHECK(std::fabs(e.track(0).source()->get(3) - 0.9f) > 0.01f);
    e.track(0).pattern.rows[7][5].on = true;            // a change to the verse stays in the verse
    e.cue_scene(1);
    CHECK(count(e.track(0).pattern) == 0 && !e.track(0).tape.empty() && e.track(1).mix.mute && std::fabs(e.track(0).source()->get(3) - 0.9f) < 0.01f);
    e.cue_scene(0);
    CHECK(count(e.track(0).pattern) == verse + 1);
    // saved and loaded, all of it, with the tape stored once
    e.song = {{0, 2}, {1, 1}}; e.song_on = true;
    std::string err;
    g.unlock(); CHECK(files::save_project(e, "song-test", &err)); g.lock();
    engine::Engine b;
    CHECK(files::load_project(b, "song-test", &err));
    CHECK(b.scene_stored(0) && b.scene_stored(1) && !b.scene_stored(2) && b.playing_scene() == 0 && b.song.size() == 2 && b.song[0].bars == 2 && b.song_on);
    CHECK(count(b.track(0).pattern) == verse + 1);
    b.cue_scene(1);
    CHECK(count(b.track(0).pattern) == 0 && !b.track(0).tape.empty() && b.track(1).mix.mute && std::fabs(b.track(0).source()->get(3) - 0.9f) < 0.01f);
    CHECK(std::filesystem::exists(files::projects_dir() + "/song-test/tape1.wav") && !std::filesystem::exists(files::projects_dir() + "/song-test/tape2.wav"));
    g.unlock(); CHECK(files::save_project(b, "song-test", &err)); g.lock();  // over itself: the tape is written again, not lost
    engine::Engine c;
    CHECK(files::load_project(c, "song-test", &err));
    c.cue_scene(1);
    CHECK(!c.track(0).tape.empty() && c.track(0).tape.audio->frames() == b.track(0).tape.audio->frames());
    // morphing on the way somewhere isn't kept
    b.cue_scene(0);
    const float was = b.track(0).source()->get(3);
    b.morph(1.0f);
    b.cue_scene(1); b.cue_scene(0);
    CHECK(std::fabs(b.track(0).source()->get(3) - was) < 1e-4f);
  }
  {  // a long message wraps: its last word is on the screen, not lost off the edge
    magpie::screen::Model m;
    magpie::display::Canvas a, b;
    m.overlay = "NOTHING TO PRESS YET · PRESS PLAY AND PLAY SOMETHING"; magpie::screen::render(a, m);
    m.overlay = "NOTHING TO PRESS YET · PRESS PLAY AND PLAY SOMETHINK"; magpie::screen::render(b, m);
    CHECK(!magpie::display::diff(a, b).empty());
  }
  {  // the song: from the top, each part its bars, and it ends
    engine::Engine e;
    { auto g = e.lock(); e.store_scene(1); e.song = {{0, 2}, {1, 1}}; e.song_on = true; e.play(); CHECK(e.playing_scene() == 0); }
    run(e, 7.9); { auto g = e.lock(); CHECK(e.playing_scene() == 0); }
    run(e, 0.3); { auto g = e.lock(); CHECK(e.playing_scene() == 1 && e.playing()); }
    run(e, 8); { auto g = e.lock(); CHECK(!e.playing()); }
  }
  {  // on the panel: undo a take, clear, SONG, + ADD's B3, and the recording that waits for PLAY
    Rig rg;
    int n0;
    { auto g = rg.e.lock(); n0 = count(rg.e.track(0).pattern); }
    rg.send(join({tap(Button::SeqRecord), tap(Button::Play)}));
    for (int k = 0; k < 4; ++k) { run(rg.e, 0.31); rg.send(pad(8)); }
    { auto g = rg.e.lock(); CHECK(count(rg.e.track(0).pattern) > n0); }
    const auto undo = join({down(Button::Shift), tap(Button::Minus), up(Button::Shift)});
    rg.send(undo);
    { auto g = rg.e.lock(); CHECK(count(rg.e.track(0).pattern) == n0); }
    rg.send(tap(Button::SeqRecord));
    rg.send(join({down(Button::Erase), tap(Button::Seq), up(Button::Erase)}));
    { auto g = rg.e.lock(); CHECK(count(rg.e.track(0).pattern) == 0); }
    CHECK(rg.app.view() == View::Sound);
    rg.send(undo);
    { auto g = rg.e.lock(); CHECK(count(rg.e.track(0).pattern) == n0); }
    run(rg.e, 5);
    rg.send(tap(Button::Loop)); rg.send(tap(Button::Loop));
    rg.send(undo);  // undo takes a press back too
    { auto g = rg.e.lock(); CHECK(rg.e.track(0).tape.empty() && count(rg.e.track(0).pattern) == n0); }
    rg.send(tap(Button::Stop));
    rg.send(tap(Button::KnobFx));
    for (int i = 0; i < 12; ++i) rg.send({0xB0, 100, 0x01});
    CHECK(rg.app.model().b[2] == "ADD");
    rg.send(tap(Button::B3));
    CHECK(rg.app.model().vis == magpie::screen::Model::Vis::List);
    rg.send(tap(Button::B1));
    rg.send(scenes());
    rg.send(pad(2));                                    // store scene 2
    rg.send(tap(Button::B2));
    rg.send({0xB0, 16, 0}); rg.send({0xB0, 16, 127}); rg.send({0xB0, 16, 0});  // K1: one bar each
    rg.send(pad(1)); rg.send(pad(2)); rg.send(pad(3));  // 3 is empty: not part of it
    rg.send(tap(Button::B1));
    { auto g = rg.e.lock(); CHECK(rg.e.song_on && rg.e.song.size() == 2 && rg.e.song[0].bars == 1); }
    rg.send(join({tap(Button::Mute), tap(Button::B2), down(Button::Shift), tap(Button::B3), up(Button::Shift)}));
    CHECK(rg.app.model().device == "RECORD" && rg.app.model().b[2] == "CANCEL");
    { auto g = rg.e.lock(); CHECK(rg.e.main_armed && !rg.e.main_recording()); }
    rg.send(tap(Button::Play));
    { auto g = rg.e.lock(); CHECK(rg.e.main_recording() && rg.e.playing()); }
    run(rg.e, 9);
    { auto g = rg.e.lock(); CHECK(!rg.e.playing()); }
    const auto before = files::list_dir(files::samples_dir()).size();
    rg.app.tick(1000000); rg.app.tick(1003000);         // two seconds on, it's on the card
    { auto g = rg.e.lock(); CHECK(!rg.e.main_recording()); }
    CHECK(files::list_dir(files::samples_dir()).size() == before + 1);
  }
}

// Each scene has engines and effects of its own; takes run as long as they're played; steps
// lean on their notes. And the faults found on the way there.
TEST(scene_sounds) {
  const Classic four;
  std::vector<float> l(dsp::kBlock), r(dsp::kBlock);
  auto until = [&](engine::Engine& e, double beat, const std::function<void()>& each = {}) {
    for (int guard = 0; guard < 400000; ++guard) {
      { auto g = e.lock(); if (e.beat() >= beat || !e.playing()) break; }
      e.render(l.data(), r.data(), nullptr, nullptr, dsp::kBlock);
      if (each) each();
    }
  };
  auto notes = [](engine::Engine& e) { int n = 0; engine::Engine::MidiOut m; while (e.pop_midi(m)) n += (m.b[0] & 0xF0) == 0x90; return n; };
  auto count = [](const engine::Pattern& p) { int n = 0; for (auto& row : p.rows) for (auto& x : row) n += x.on; return n; };
  auto id = [](engine::Engine& e, int t, size_t p) { return p < e.track(t).lane.size() ? std::string(e.track(t).lane[p]->id()) : std::string("-"); };
  std::string err;
  {  // an engine, an effect, a bypass, a modulator and the arp, each scene its own
    HeapEngine he; auto& e = *he;
    { auto g = e.lock();
      CHECK(e.replace(1, 0, "lattice"));
      two_left(e, 1); e.keep_scene();
      e.track(1).source()->set(3, 0.2f);
      e.store_scene(1);
      CHECK(e.replace(1, 0, "swarm") && e.add(1, "chorus"));
      e.toggle_bypass(1, 1);
      const bool by = e.track(1).bypass[1];
      e.track(1).mods[0].rate = 3; e.track(1).arp.on = true; e.track(1).arp.rate = 5;
      e.track(1).source()->touch_set(1, 0.33f);
      const size_t n1 = e.track(1).lane.size();
      e.cue_scene(0);
      CHECK(id(e, 1, 0) == "lattice" && e.track(1).lane.size() == n1 - 1 && e.track(1).bypass[1] != by);
      CHECK(std::fabs(e.track(1).source()->get(3) - 0.2f) < 1e-4f && e.track(1).mods[0].rate == 7 && !e.track(1).arp.on);
      e.cue_scene(1);
      CHECK(id(e, 1, 0) == "swarm" && id(e, 1, n1 - 1) == "chorus" && e.track(1).bypass[1] == by);
      CHECK(e.track(1).mods[0].rate == 3 && e.track(1).arp.on && e.track(1).arp.rate == 5 && std::fabs(e.track(1).source()->touch_get(1) - 0.33f) < 1e-4f);
      CHECK(e.made_late == 0);
      e.track(1).arp.on = false;
      g.unlock(); CHECK(files::save_project(e, "sounds", &err)); g.lock();
    }
    // and back from the card
    HeapEngine hb; auto& b = *hb;
    { auto g = b.lock();
      CHECK(files::load_project(b, "sounds", &err) && b.playing_scene() == 1 && id(b, 1, 0) == "swarm");
      b.cue_scene(0);
      CHECK(id(b, 1, 0) == "lattice" && std::fabs(b.track(1).source()->get(3) - 0.2f) < 1e-4f && b.made_late == 0);
      b.cue_scene(1);
      CHECK(id(b, 1, 0) == "swarm" && b.track(1).mods[0].rate == 3 && std::fabs(b.track(1).source()->touch_get(1) - 0.33f) < 1e-3f);
    }
    // changing while a note rings: the join is no bigger a jump than the sound itself makes, and nothing is made late
    { auto g = b.lock(); b.track(0).pattern = engine::Pattern{}; b.scene(0).steps[0]->rows = {}; b.launch_quantize = 2; b.main_comp = 0; b.play(); }
    float prev = 0, own = 0, join = 0;
    for (int k = 0; k < 4000; ++k) {
      const int ph = k % 100;
      if (ph == 0) { auto g = b.lock(); b.note_on(1, k / 100 % 5, 1); }
      if (ph == 60) { auto g = b.lock(); b.cue_scene(1 - b.playing_scene()); }
      b.render(l.data(), r.data(), nullptr, nullptr, dsp::kBlock);
      for (float x : l) { const float d = std::fabs(x - prev); prev = x; if (ph >= 60 && ph < 64) join = std::max(join, d); else if (ph > 30) own = std::max(own, d); }
    }
    CHECK(own > 0.001f && join <= own * 1.5f && b.made_late == 0);
    if (join > own * 1.5f) std::printf("join %.4f own %.4f\n", static_cast<double>(join), static_cast<double>(own));
  }
  {  // one sound everywhere, locks following their device, and back again
    HeapEngine he; auto& e = *he;
    auto g = e.lock();
    e.replace(1, 0, "lattice"); two_left(e, 1);
    e.store_scene(1); e.store_scene(2);
    e.cue_scene(0); two_left(e, 1);
    CHECK(e.add(1, "chorus"));
    e.scene(1).steps[1]->set_lock(3, 2, 1, -1, 0.7f);   // on the device in place 2
    const std::string held = e.scene(1).devices[1][2].id;
    e.replace(1, 0, "swarm");
    std::vector<engine::SceneSound> was;
    int over = -1;
    CHECK(e.everywhere(1, &was, &over) == 2 && over == 0 && was.size() == 2);
    e.cue_scene(1);
    CHECK(id(e, 1, 0) == "swarm" && id(e, 1, e.track(1).lane.size() - 1) == "chorus");
    { bool found = false; for (auto& x : e.track(1).pattern.locks[3]) if (x.pos >= 0) found = id(e, 1, static_cast<size_t>(x.pos)) == held; CHECK(found); }
    e.cue_scene(0);
    e.put_back(was);
    e.cue_scene(2);
    CHECK(id(e, 1, 0) == "lattice" && e.made_late == 0);
    // no DSP for it in a scene that's full
    e.cue_scene(1);
    for (int i = 0; i < params::kDeviceCount; ++i) if (params::kDevices[i].kind == params::DeviceKind::Insert) for (int t = 0; t < 4; ++t) if (t != 1) e.add(t, params::kDevices[i].id);
    e.cue_scene(0);
    for (int i = 0; i < params::kDeviceCount; ++i) if (params::kDevices[i].kind == params::DeviceKind::Insert) e.add(1, params::kDevices[i].id);
    e.everywhere(1, nullptr, &over);
    for (int i = 0; i < 3; ++i) { e.cue_scene(i); CHECK(e.project_cost() <= params::kBudget); }
  }
  {  // a loop recorded in one scene is that scene's; overdubs are saved, not the file they began as
    HeapEngine he; auto& e = *he;
    dsp::SamplePtr loop;
    { auto g = e.lock();
      e.replace(1, 0, "looper");
      auto s = std::make_shared<dsp::Sample>(); s->l.assign(44100, 0.1f); s->r = s->l; s->path = files::samples_dir() + "/untouched.wav";
      files::save_wav(s->path, s->l, s->r, &err);
      e.track(1).source()->set_sample(s);
      e.store_scene(1);
      e.track(1).source()->action(3, true, 0);          // overdub
      CHECK(e.track(1).source()->recording());
      e.cue_scene(0);                                   // changing scene mid-take leaves this track alone
      CHECK(e.track(1).source()->recording() && e.track(1).home == 1);
      e.cue_scene(1);
    }
    std::vector<float> in(dsp::kBlock, 0.25f);
    for (int k = 0; k < 300; ++k) e.render(l.data(), r.data(), in.data(), in.data(), dsp::kBlock);
    { auto g = e.lock();
      e.track(1).source()->action(3, true, 0);
      CHECK(e.track(1).source()->unsettled() && e.to_settle());
      e.settle_all();
      CHECK(!e.track(1).source()->unsettled() && e.track(1).source()->held());
      loop = e.track(1).source()->held();
      CHECK(loop->path.empty() && std::fabs(loop->l[1000] - 0.35f) < 0.02f);
      e.cue_scene(0);
      CHECK(std::fabs(e.track(1).source()->held()->l[1000] - 0.1f) < 1e-3f);
      e.cue_scene(1);
      CHECK(e.track(1).source()->held() == loop);
      g.unlock(); CHECK(files::save_project(e, "loops", &err)); g.lock();
      g.unlock(); CHECK(files::save_project(e, "loops", &err)); g.lock();
    }
    HeapEngine hb; auto& b = *hb;
    auto g = b.lock();
    CHECK(files::load_project(b, "loops", &err));
    CHECK(std::fabs(b.track(1).source()->held()->l[1000] - 0.35f) < 0.02f);
    b.cue_scene(0);
    CHECK(std::fabs(b.track(1).source()->held()->l[1000] - 0.1f) < 1e-3f);
  }
  {  // all eight drums are saved, not only the one on the screen; undo brings any of them back
    HeapEngine he, hb; auto& e = *he; auto& b = *hb;
    auto g = e.lock();
    auto* s = e.track(0).source();
    for (int d = 0; d < 8; ++d) { s->set(0, static_cast<float>(d) / 7); s->set(3, 0.1f + 0.1f * static_cast<float>(d)); }
    s->set(0, 0);
    g.unlock(); CHECK(files::save_project(e, "drums", &err)); g.lock();
    auto g2 = b.lock();
    CHECK(files::load_project(b, "drums", &err));
    for (int d = 0; d < 8; ++d) { b.track(0).source()->set(0, static_cast<float>(d) / 7); CHECK(std::fabs(b.track(0).source()->get(3) - (0.1f + 0.1f * static_cast<float>(d))) < 1e-3f); }
    // a project from before scenes had their own engines: every scene gets the track's
    b.store_scene(1);
    g2.unlock(); CHECK(files::save_project(b, "older", &err)); g2.lock();
    std::string text;
    { std::ifstream f(files::projects_dir() + "/older/project.txt"); std::string ln; bool in_scene = false;
      while (std::getline(f, ln)) {
        if (ln == "magpie 4") ln = "magpie 1";
        if (ln.rfind("scene ", 0) == 0) in_scene = true;
        if (in_scene && (ln.rfind("touch", 0) == 0 || ln.rfind("drums", 0) == 0 || ln.rfind("sample", 0) == 0 || ln.rfind("mod ", 0) == 0 || ln.rfind("arp ", 0) == 0)) continue;
        text += ln + "\n";
      } }
    { std::ofstream f(files::projects_dir() + "/older/project.txt"); f << text; }
    HeapEngine hc; auto& c = *hc;
    auto g3 = c.lock();
    CHECK(files::load_project(c, "older", &err));
    c.cue_scene(0);
    c.track(0).source()->set(0, 5.0f / 7);
    CHECK(std::fabs(c.track(0).source()->get(3) - 0.6f) < 1e-3f && c.made_late == 0);
  }
  {  // a scene's first beat is its own, and its patterns start from their first step
    HeapEngine he; auto& e = *he;
    { auto g = e.lock();
      e.midi.notes_out = 2;
      e.store_scene(1);
      e.track(0).pattern = engine::Pattern{};
      e.track(0).pattern.length = 64;
      e.track(0).pattern.rows[2][0].on = true;          // the top of a four-bar pattern
      e.cue_scene(0);
      e.track(0).pattern = engine::Pattern{};           // silence
      e.play(); }
    until(e, 5);
    CHECK(notes(e) == 0);
    { auto g = e.lock(); e.cue_scene(1); }
    int first = -1; double at = 0;
    until(e, 9, [&] { engine::Engine::MidiOut m; auto g = e.lock(); while (e.pop_midi(m)) if ((m.b[0] & 0xF0) == 0x90 && first < 0) { first = m.b[1]; at = e.beat(); } });
    CHECK(first == 38 && std::fabs(at - 8) < 0.02);     // bar 3, but step 1 of its own four
    { auto g = e.lock(); CHECK(e.track_step(0) == 4 && e.top() == 8); }
    // the other way: into silence, and the old scene's downbeat isn't heard
    { auto g = e.lock(); e.track(0).pattern = engine::Pattern{}; e.track(0).pattern.rows[0][0].on = true; e.cue_scene(0); }
    until(e, 11.9); notes(e);
    until(e, 14); CHECK(notes(e) == 0);
    // and a loop pressed after that lines up from there
    { auto g = e.lock(); for (int k = 0; k < 16; k += 4) e.track(0).pattern.rows[0][static_cast<size_t>(k)].on = true; }
    until(e, 22);
    { auto g = e.lock(); CHECK(e.press(0) && e.track(0).tape.beats == 4); const auto& a = *e.track(0).tape.audio; float pk = 0; for (size_t k = 0; k < 2000; ++k) pk = std::max(pk, std::fabs(a.l[k])); CHECK(pk > 0.05f); }
  }
  {  // the song: an eight-beat part and then the same scene again, each from the top; a clock can drop into the middle
    HeapEngine he; auto& e = *he;
    auto g = e.lock();
    e.store_scene(1);
    e.song = {{0, 2}, {1, 3}, {0, 1}}; e.song_on = true;
    e.locate(4 * 4.0);
    CHECK(e.playing_scene() == 1 && e.song_pos() == 1 && e.song_left() == 1 && e.top() == 8);
    e.locate(0);
    CHECK(e.playing_scene() == 0 && e.song_left() == 2);
  }
  {  // a note played early is heard once, and lands on its step
    HeapEngine he; auto& e = *he;
    { auto g = e.lock(); e.midi.notes_out = 2; e.track(0).pattern = engine::Pattern{}; e.seq_rec = true; e.play(); }
    until(e, 0.93); notes(e);
    { auto g = e.lock(); e.note_on(0, 0, 1); e.record_note(0, 0, 1); }
    until(e, 1.5);
    CHECK(notes(e) == 1);
    { auto g = e.lock(); CHECK(e.track(0).pattern.rows[0][4].on && e.track(0).pattern.length == 16); }  // drums go round
    until(e, 5.5);
    CHECK(notes(e) == 1);                               // next time round the sequencer plays it
  }
  {  // a take on a synth runs as long as it's played, lined up with what's already going
    HeapEngine he; auto& e = *he;
    { auto g = e.lock(); e.replace(1, 0, "lattice"); e.track(0).pattern.length = 32; e.seq_rec = true; CHECK(e.runs_on(1) && !e.runs_on(0)); e.play(); }
    auto play = [&](double from, double to, int n) { until(e, from); { auto g = e.lock(); e.note_on(1, n, 0.8f); e.record_note(1, n, 0.8f); } until(e, to); { auto g = e.lock(); e.note_off(1, n); e.record_release(1, n); } };
    play(12.0, 13, 1);                                  // bar 4: the drums' second bar
    { auto g = e.lock(); CHECK(e.track(1).open && e.track(1).from == 8 && e.track(1).pattern.length == 32); }
    play(17.5, 25.5, 2);
    { auto g = e.lock(); CHECK(e.track(1).pattern.length == 80 && count(e.track(1).pattern) == 2); e.end_take(1);
      const auto& p = e.track(1).pattern;
      CHECK(!e.track(1).open && p.length == 128 && p.rows[0][16].on && p.rows[0][38].on && engine::kGates[p.rows[0][38].gate] == 32); }
    // ends at four bars when that's what was played, and takes no more than there's room for
    HeapEngine hb; auto& b = *hb;
    { auto g = b.lock(); b.replace(1, 0, "lattice"); b.seq_rec = true; b.play(); b.note_on(1, 0, 1); b.record_note(1, 0, 1); b.record_release(1, 0); }
    until(b, 10); { auto g = b.lock(); b.record_note(1, 3, 1); b.record_release(1, 3); }
    { auto g = b.lock(); CHECK(b.track(1).pattern.length == 48); b.stop(); CHECK(b.track(1).pattern.length == 64 && !b.track(1).open); }
    { auto g = b.lock(); b.track(1).pattern = engine::Pattern{}; b.play(); b.record_note(1, 0, 1); }
    until(b, 40); { auto g = b.lock(); CHECK(!b.track(1).open && b.track(1).pattern.length == 128); b.rec_length = engine::Engine::kRecLoop; b.track(1).pattern = engine::Pattern{}; CHECK(!b.runs_on(1)); }
  }
  {  // pressure is recorded with the note, plays back, saves, and can be drawn without a pad
    HeapEngine he; auto& e = *he;
    { auto g = e.lock(); e.replace(1, 0, "lattice"); e.seq_rec = true; e.track(0).pattern = engine::Pattern{}; e.play(); e.note_on(1, 0, 0.8f); e.record_note(1, 0, 0.8f); }
    for (int k = 1; k <= 16; ++k) { until(e, k * 0.125); auto g = e.lock(); e.pressure(1, 0, static_cast<float>(k) / 16); }
    auto g = e.lock();
    e.note_off(1, 0); e.record_release(1, 0); e.end_take(1);
    const auto& st = e.track(1).pattern.rows[0][0];
    CHECK(st.lean == 100 && st.lean_shape == 0 && engine::kGates[st.gate] == 8);
    CHECK(st.pressure(0) < 0.05f && std::fabs(st.pressure(0.5f) - 0.5f) < 0.08f && st.pressure(1) > 0.9f);
    e.seq_rec = false;
    float press = -1;
    double b0 = e.beat();
    g.unlock();
    until(e, 4 + 1.5); { auto g2 = e.lock(); CHECK(e.track(1).source()->touch_live(&press) > 0 && std::fabs(press - 0.75f) < 0.12f); (void)b0; }
    { auto g2 = e.lock(); e.stop();
      g2.unlock(); CHECK(files::save_project(e, "press", &err)); g2.lock();
      HeapEngine hb; auto& b = *hb; auto g3 = b.lock();
      CHECK(files::load_project(b, "press", &err));
      const auto& x = b.track(1).pattern.rows[0][0];
      CHECK(x.lean == 100 && x.curve == e.track(1).pattern.rows[0][0].curve); }
    engine::Step d; d.lean = 50; d.lean_shape = 1;
    CHECK(std::fabs(d.pressure(1) - 0.5f) < 1e-4f && d.pressure(0) == 0);
    d.lean_shape = 3; CHECK(std::fabs(d.pressure(0.5f) - 0.5f) < 1e-3f);
    d.lean = 0; CHECK(d.pressure(0.5f) == 0);
  }
  {  // MORPH arrives with the whole scene, and doesn't run on to the one after
    HeapEngine he; auto& e = *he;
    auto g = e.lock();
    e.replace(1, 0, "lattice"); e.store_scene(1); e.store_scene(2); e.replace(1, 0, "swarm"); e.track(0).pattern = engine::Pattern{};
    e.cue_scene(1);
    const int had = count(e.track(0).pattern);
    e.morph(0.5f); CHECK(id(e, 1, 0) == "lattice");
    e.morph(1.0f); CHECK(e.playing_scene() == 2 && id(e, 1, 0) == "swarm" && count(e.track(0).pattern) == 0);
    e.morph(1.0f); CHECK(e.playing_scene() == 2);
    e.cue_scene(1); CHECK(count(e.track(0).pattern) == had && had > 0);
  }
  {  // on the panel: the take that runs on, undo, pressure's page, and one sound in every scene
    Rig rg;
    { auto g = rg.e.lock(); rg.e.replace(1, 0, "lattice"); }
    rg.send(tap(Button::PadBank));
    rg.send(tap(Button::SeqRecord));
    CHECK(rg.app.overlay().find("RUNS ON") != std::string::npos);
    rg.send(tap(Button::Play));
    until(rg.e, 0.5);
    rg.send(pad(3)); until(rg.e, 6); rg.send(pad(5)); until(rg.e, 6.5);
    rg.app.tick(5000);
    rg.send(tap(Button::SeqRecord));
    CHECK(rg.app.overlay().rfind("TAKE · 2 BARS", 0) == 0);
    { auto g = rg.e.lock(); CHECK(rg.e.track(1).pattern.length == 32); }
    rg.send(join({tap(Button::Sample), tap(Button::Seq)}));
    for (int k = 0; k < 2; ++k) rg.send(tap(Button::B1));  // NOTE, and its second page: the bottom row is pressure
    rg.send(down(Button::Shift));
    CHECK(rg.app.model().vis == magpie::screen::Model::Vis::Press && rg.app.model().rows[1][0].label == "PRESS");
    rg.send({0xB0, 16, 0}); rg.send({0xB0, 16, 60}); rg.send({0xB0, 16, 100}); rg.send(up(Button::Shift));
    { auto g = rg.e.lock(); const auto& st = rg.e.track(1).pattern.rows[0][2]; bool any = false; for (auto& x : rg.e.track(1).pattern.rows[0]) any |= x.lean > 0; (void)st; CHECK(any || !rg.e.track(1).pattern.rows[0][0].on); }
    rg.send(tap(Button::B2));  // the sound
    CHECK(rg.app.model().vis == magpie::screen::Model::Vis::Grid);
    rg.send(scenes());
    rg.send(pad(2));
    { auto g = rg.e.lock(); CHECK(rg.e.scene_stored(1) && rg.e.playing_scene() == 1); rg.e.replace(1, 0, "swarm"); }
    rg.send(join({down(Button::Shift), tap(Button::B2), up(Button::Shift)}));
    CHECK(rg.app.overlay().find("1 MORE SCENE") != std::string::npos);
    { auto g = rg.e.lock(); CHECK(rg.e.scene(0).devices[1][0].id == "swarm"); }
    rg.send(join({down(Button::Shift), tap(Button::Minus), up(Button::Shift)}));
    { auto g = rg.e.lock(); CHECK(rg.e.scene(0).devices[1][0].id == "lattice"); }
  }
}

// The pad of the scene I'm in puts its sound and mix back, so it asks first.
TEST(same_scene) {
  Rig r; r.app.start();
  { auto g = r.e.lock(); r.e.replace(0, 0, "strike"); r.e.track(0).mix.level_db = -3; r.e.store_scene(0); r.e.store_scene(1); r.e.recall_scene(0); CHECK(!r.e.scene_changed()); }
  while (r.app.view() != View::Scene) r.send(tap(Button::Seq));
  auto db = [&] { return r.e.track(0).mix.level_db; };
  r.send(pad(1)); CHECK(r.app.overlay().find("AGAIN") == std::string::npos);  // nothing to lose: it just opens
  { auto g = r.e.lock(); dynamic_cast<dsp::Strike*>(r.e.track(0).source())->select(5); CHECK(!r.e.scene_changed()); r.e.track(0).mix.level_db = -9; CHECK(r.e.scene_changed()); }
  CHECK(r.app.model().acts_wide.find("AN EMPTY PAD") != std::string::npos);
  r.send(pad(1)); CHECK(db() == -9 && r.app.overlay().find("PRESS AGAIN") == 0);
  r.send(pad(1)); CHECK(db() == -3 && r.app.overlay().find("AGAIN") == std::string::npos);
  // a new scene keeps them, and going somewhere else forgets the question
  { auto g = r.e.lock(); r.e.track(0).mix.level_db = -9; }
  r.send(pad(1)); r.send(pad(3)); CHECK(db() == -9 && r.e.scene_stored(2) && std::fabs(r.e.scene(2).mix[0].level_db + 9) < 0.01f);
  { auto g = r.e.lock(); r.e.track(0).source()->set(3, 0.9f); r.e.recall_scene(0); r.e.track(0).mix.level_db = -12; }
  r.send(pad(1)); r.send(pad(2)); CHECK(r.e.playing_scene() == 1); r.send(pad(1)); CHECK(r.e.playing_scene() == 0 && std::fabs(db() + 12) < 0.01f);
  // the song isn't a person: a part that stays on this scene keeps what I've changed
  { auto g = r.e.lock(); r.e.track(0).mix.level_db = -15; r.e.song = {{0, 1}, {0, 1}}; r.e.song_on = true; }
  r.send(tap(Button::Play)); CHECK(std::fabs(db() + 15) < 0.01f); r.send(tap(Button::Stop));
}
