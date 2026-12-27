// MIDI in and out, the panel's own messages, and following a clock.
#include "rig.hpp"

TEST(midi_and_panel) {
  std::vector<midi::Message> m;
  midi::Parser p([&](const midi::Message& x) { m.push_back(x); });
  std::vector<uint8_t> a = {0xB0, 16}, b = {64, 17, 65, 0x90, 6, 0, 0xF0, 0x47, 0xF8, 0x7F, 0xF7};
  p.feed(a); p.feed(b);
  CHECK(m.size() == 5);
  CHECK(m[1].kind == midi::Kind::ControlChange && m[1].data1 == 17);
  CHECK(m[2].kind == midi::Kind::NoteOff);  // velocity 0 note-on
  CHECK(m[3].kind == midi::Kind::Clock);    // a clock byte inside the SysEx comes out at once
  CHECK(m[4].kind == midi::Kind::SysEx && m[4].sysex.size() == 2);
  m.clear();
  std::vector<uint8_t> rt = {0xFA, 0x90, 60, 0xF8, 100, 0xFC, 0xFB};  // real-time bytes inside a note keep its status
  p.feed(rt);
  CHECK(m.size() == 5 && m[0].kind == midi::Kind::Start && m[1].kind == midi::Kind::Clock && m[2].kind == midi::Kind::NoteOn && m[2].data2 == 100 && m[3].kind == midi::Kind::Stop && m[4].kind == midi::Kind::Continue);
  for (int pad = 1; pad <= 16; ++pad) CHECK(surface::pad_for_note(surface::kPadNotes[pad - 1]) == pad);
  auto e = events({0x99, 36, 50, 0x90, 36, 0x7F, 0xB0, 100, 0x7F, 0xB0, 20, 99});
  CHECK(e.size() == 4 && e[0].pad == 2 && e[1].button == Button::SampleSelect && e[2].delta == -1 && e[3].control == surface::Control::Fader);
  CHECK(surface::button_light(Button::B2, surface::Level::Full).empty());
  CHECK(surface::pad_colour(1, 255, 128, 0) == std::vector<uint8_t>({0xF0, 0x47, 0x7F, 0x5C, 0x65, 0x00, 0x04, 0, 127, 64, 0, 0xF7}));
}

// External MIDI: what comes in plays the right track and note, and what goes out says
// what was played.
TEST(midi_router) {
  using engine::MidiRouter;
  engine::Engine e;
  four_sounds(e);
  MidiRouter r(e);
  std::vector<midi::Message> got;
  midi::Parser parse([&](const midi::Message& m) { got.push_back(m); });
  auto feed = [&](std::vector<uint8_t> bytes, double at = 0) { got.clear(); parse.feed(bytes); for (auto& m : got) r.receive(m, at); };
  auto drain = [&] { std::vector<uint8_t> out; engine::Engine::MidiOut m; while (e.pop_midi(m)) out.insert(out.end(), m.b, m.b + m.n); return out; };
  auto g = e.lock();
  e.midi.notes_out = 2;  // ALL: the engine says every note it plays, so the mapping shows
  feed({0x90, 38, 100});  // channel 1 → track 1 (STRIKE): 38 is voice 3
  CHECK((drain() == std::vector<uint8_t>{0x90, 38, 100}));
  feed({0x80, 38, 0});
  CHECK((drain() == std::vector<uint8_t>{0x80, 38, 0}));
  feed({0x91, 64, 127});  // channel 2 → track 2 (LATTICE): 60 is the root, so degree 4
  CHECK((drain() == std::vector<uint8_t>{0x91, 64, 127}));
  feed({0x81, 64, 0}); drain();
  feed({0x9F, 60, 100});  // channel 16: nobody listens
  CHECK(drain().empty());
  r.all_to_focus = true; r.focus = 1;  // ALL: any channel plays the focused track
  feed({0x9F, 62, 100});
  CHECK((drain() == std::vector<uint8_t>{0x91, 62, 100}));  // it goes out on the track's own channel
  feed({0x8F, 62, 0}); drain();
  r.all_to_focus = false;
  e.midi.notes_out = 1;  // PLAYED: notes from MIDI aren't echoed, notes from the pads are
  feed({0x90, 36, 100});
  CHECK(drain().empty());
  e.note_on(0, 1, 1.0f);
  CHECK((drain() == std::vector<uint8_t>{0x90, 37, 127}));
  e.note_off(0, 1);
  drain();
  // the mod wheel rides the selected macro; program change cues a scene
  r.macro = 3;
  feed({0xB0, 1, 127});
  CHECK(e.macros()[3].value > 0.99f);
  e.store_scene(4);
  feed({0xC0, 4});
  CHECK(e.cued_scene() == 4 || e.playing_scene() == 4);
  // MIDI LEARN: the setting last turned follows the next controller
  r.arm_learn();
  r.learn_target(1, 0, 2);
  feed({0xB1, 74, 0});
  CHECK(!r.learning() && r.bindings().size() == 1 && !r.last_learned.empty());
  feed({0xB1, 74, 127});
  CHECK(e.track(1).lane[0]->get(2) > 0.99f);
  feed({0xB1, 74, 0});
  CHECK(e.track(1).lane[0]->get(2) < 0.01f);
  // the settings survive a round trip through the card's text
  r.port = 1; r.thru = true; e.midi.channel[2] = 9; e.midi.clock_in = engine::Engine::kSyncClock;
  const std::string text = r.to_text();
  engine::Engine e2;
  MidiRouter r2(e2);
  std::string line;
  for (std::istringstream in(text); std::getline(in, line);) r2.from_text(line);
  CHECK(r2.port == 1 && r2.thru && e2.midi.channel[2] == 9 && e2.midi.clock_in == engine::Engine::kSyncClock && r2.bindings().size() == 1 && r2.bindings()[0].cc == 74);
  // CLOCK IN: tempo from the ticks, and the transport follows START, STOP and CONTINUE
  feed({0xFA});
  CHECK(e.playing());
  for (int i = 0; i < 30; ++i) feed({0xF8}, 1000.0 + i * (60000.0 / 97.0 / 24.0));
  CHECK(std::fabs(e.bpm() - 97.0f) < 0.2f);
  feed({0xFC});
  CHECK(!e.playing());
  feed({0xFB});
  CHECK(e.playing());
  e.stop();
  e.midi.clock_in = 0;
  feed({0xFA});
  CHECK(!e.playing());  // CLOCK IN off: an outside START is ignored
  // CLOCK OUT: START, 24 ticks a beat, STOP
  e.midi.clock_out = engine::Engine::kSyncClock;
  drain();
  e.play();
  g.unlock();
  std::vector<float> l(dsp::kBlock), rr(dsp::kBlock);
  for (int b = 0; b < static_cast<int>(dsp::kSr / dsp::kBlock * 0.5) + 2; ++b) e.render(l.data(), rr.data(), nullptr, nullptr, dsp::kBlock);
  g.lock();
  e.stop();
  auto out = drain();
  int ticks = 0;
  for (auto b : out) ticks += b == 0xF8;
  CHECK(!out.empty() && out.front() == 0xFA && out.back() == 0xFC);
  const int want = static_cast<int>(e.bpm() / 60.0f * 0.5f * 24);  // half a second of beats
  CHECK(std::abs(ticks - want) <= 3);
}

// What the first MIDI build got wrong: notes left hanging on outside gear, the pitch
// wheel, MTC, position, and ports that come and go.
TEST(midi_sync) {
  using engine::MidiRouter;
  using E = engine::Engine;
  std::vector<float> l(dsp::kBlock), rr(dsp::kBlock);
  auto drain = [](E& e) { std::vector<uint8_t> out; E::MidiOut m; while (e.pop_midi(m)) out.insert(out.end(), m.b, m.b + m.n); return out; };
  auto hanging = [](const std::vector<uint8_t>& b, std::set<int> on = {}) {
    for (size_t i = 0; i + 2 < b.size();) {
      if ((b[i] & 0xF0) == 0x90) { on.insert((b[i] & 15) << 8 | b[i + 1]); i += 3; }
      else if ((b[i] & 0xF0) == 0x80) { on.erase((b[i] & 15) << 8 | b[i + 1]); i += 3; }
      else ++i;
    }
    return on.size();
  };
  const double ms_block = 1000.0 * dsp::kBlock / dsp::kSr;
  {  // STOP in the middle of notes: every note that went out is let go
    E e;
    { auto g = e.lock(); e.midi.notes_out = 2; e.play(); }
    size_t worst = 0;
    for (int k = 0; k < 40; ++k) {
      for (int b = 0; b < 23 + k; ++b) e.render(l.data(), rr.data(), nullptr, nullptr, dsp::kBlock);
      auto g = e.lock();
      e.stop();
      worst = std::max(worst, hanging(drain(e)));
      e.resume();
    }
    CHECK(worst == 0);
  }
  {  // changing the channel, the engine or NOTES OUT while a note is held still lets it go
    E e; auto g = e.lock();
    e.replace(1, 0, "lattice");
    e.midi.notes_out = 1;
    e.note_on(1, 0, 1); e.midi.channel[1] = 7; e.note_off(1, 0);
    e.note_on(1, 0, 1); e.midi.notes_out = 0; e.note_off(1, 0);
    e.midi.notes_out = 1; e.note_on(1, 3, 1); e.replace(1, 0, "sampler");
    CHECK(hanging(drain(e)) == 0);
  }
  {  // the pitch wheel: 2 semitones on SAMPLER, 2 degrees on a tuned engine, straight in the middle
    CHECK(std::fabs(dsp::bend_ratio(0, 0, 0) - 1) < 1e-6f);
    for (int t = 0; t < 3; ++t)
      CHECK(std::fabs(dsp::bend_ratio(t, 5, 1) - dsp::tuning(t).hz(7, 60) / dsp::tuning(t).hz(5, 60)) < 1e-4f);
    E e; auto g = e.lock();
    e.replace(1, 0, "lattice");
    MidiRouter r(e);
    midi::Parser p([&](const midi::Message& m) { r.receive(m, 0); });
    p.feed(std::vector<uint8_t>{0xE1, 0x7F, 0x7F}); CHECK(e.track(1).source()->bend == 1.0f);
    p.feed(std::vector<uint8_t>{0xE1, 0, 0}); CHECK(e.track(1).source()->bend == -1.0f);
    p.feed(std::vector<uint8_t>{0xE1, 0, 64}); CHECK(e.track(1).source()->bend == 0.0f);
    CHECK(e.track(0).source()->bend == 0.0f);
  }
  for (int sync : {E::kSyncClock, E::kSyncMtc}) {  // one MAGPIE leads, another follows, for 30 s
    E a, b;
    { auto g = a.lock(); a.midi.clock_out = sync; a.set_bpm(117.3f); }
    { auto g = b.lock(); b.midi.clock_in = sync; b.set_bpm(sync == E::kSyncMtc ? 117.3f : 92); }
    MidiRouter r(b);
    double now = 0;
    midi::Parser p([&](const midi::Message& m) { r.receive(m, now + (static_cast<int>(now * 7) % 3)); });  // up to 2 ms of jitter
    auto step = [&](int blocks) {
      for (int k = 0; k < blocks; ++k) {
        a.render(l.data(), rr.data(), nullptr, nullptr, dsp::kBlock);
        now += ms_block;
        { auto g = b.lock(); auto by = drain(a); if (!by.empty()) p.feed(by); r.tick(now); }
        b.render(l.data(), rr.data(), nullptr, nullptr, dsp::kBlock);
      }
    };
    { auto g = a.lock(); a.play(); }
    step(static_cast<int>(30000 / ms_block));
    { auto g = b.lock(); CHECK(b.playing()); CHECK(std::fabs(a.beat() - b.beat()) < 0.03); }
    { auto g = a.lock(); a.locate(16); }  // the leader jumps back
    step(1500);
    { auto g = b.lock(); CHECK(b.playing() && std::fabs(a.beat() - b.beat()) < 0.05); }
    { auto g = b.lock(); b.stop(); }      // STOP here wins while the leader keeps going
    step(300);
    { auto g = b.lock(); CHECK(!b.playing()); }
    { auto g = a.lock(); a.stop(); }
    step(200);
    { auto g = a.lock(); a.resume(); }
    step(400);
    { auto g = b.lock(); CHECK(b.playing()); }
    { auto g = a.lock(); a.stop(); }
    step(200);
    { auto g = b.lock(); CHECK(!b.playing()); }
  }
  {  // song position and an hour offset
    E e; auto g = e.lock();
    MidiRouter r(e);
    midi::Parser p([&](const midi::Message& m) { r.receive(m, 0); });
    e.midi.clock_in = E::kSyncClock;
    p.feed(std::vector<uint8_t>{0xF2, 16, 1}); CHECK(std::fabs(e.beat() - 36.0) < 1e-9);  // 144 sixteenths
    e.midi.clock_in = E::kSyncMtc; e.set_bpm(120);
    p.feed(std::vector<uint8_t>{0xF0, 0x7F, 0x7F, 1, 1, 0x61, 0, 10, 0, 0xF7}); CHECK(std::fabs(e.beat() - 20.0) < 1e-6);  // 01:00:10:00
  }
  {  // ports: found, plugged in later, unplugged, picked by name
    const std::string d = (std::filesystem::temp_directory_path() / "magpie-ports").string();
    std::filesystem::remove_all(d); std::filesystem::create_directories(d);
    const std::string x = d + "/jack", y = d + "/usb0";
    setenv("MAGPIE_MIDI", (x + "," + y).c_str(), 1);
    midi::Ports ports;
    CHECK(mkfifo(x.c_str(), 0600) == 0);
    ports.refresh(midi::find_ports(), 2, ""); CHECK(ports.size() == 1);
    const int fd = ports.fd(0);
    CHECK(mkfifo(y.c_str(), 0600) == 0);
    ports.refresh(midi::find_ports(), 2, ""); CHECK(ports.size() == 2 && ports.fd(0) == fd);  // the first stayed open
    ports.refresh(midi::find_ports(), 0, ""); CHECK(ports.size() == 1 && ports.info(0).path == x);
    ports.refresh(midi::find_ports(), 1, ""); CHECK(ports.size() == 1 && ports.info(0).path == y);
    ports.refresh(midi::find_ports(), 3, x); CHECK(ports.size() == 1 && ports.info(0).path == x);
    std::filesystem::remove(x);
    ports.refresh(midi::find_ports(), 3, x); CHECK(ports.size() == 0);
    unsetenv("MAGPIE_MIDI");
    std::filesystem::remove_all(d);
  }
}
