// The screens and buttons: what a press does, what the screen says, and that nothing gets stuck.
#include "rig.hpp"
#include "ui/names.hpp"

TEST(app) {
  const Classic four;
  {  // a button does what's printed on it; pressing the lit one again comes home to SOUND
    Rig r;
    r.app.start();
    CHECK(r.app.view() == View::Sound);
    r.send(tap(Button::Seq)); CHECK(r.app.view() == View::Step && r.app.model().view == "ALL STEPS");
    r.send(tap(Button::Seq)); CHECK(r.app.view() == View::Scene);
    r.send(tap(Button::Seq)); CHECK(r.app.view() == View::Step); r.send(tap(Button::Sample));
    r.send(join({down(Button::Shift), tap(Button::Seq), up(Button::Shift)})); CHECK(r.app.view() == View::Step && r.app.model().view == "STEP 1");
    r.send(join({down(Button::Shift), tap(Button::Seq), up(Button::Shift)})); CHECK(r.app.view() == View::Step && r.app.model().view == "ALL STEPS");
    r.send(tap(Button::Mute)); CHECK(r.app.view() == View::Mix);
    r.send(tap(Button::KnobFx)); CHECK(r.app.view() == View::Effects);
    r.send(tap(Button::PadFx)); CHECK(r.app.view() == View::Perform);
    r.send(tap(Button::SampleRecord)); CHECK(r.app.view() == View::Record);
    r.send(tap(Button::Sample)); CHECK(r.app.view() == View::Sound);
  }
  {  // SOUND: the pads play the focused track; PAD BANK picks the track, on every screen
    Rig r;
    r.send(pad(1));
    { auto g = r.e.lock(); CHECK(r.e.track(0).source()->id() == "strike"); }
    r.send(tap(Button::PadBank)); CHECK(r.app.track() == 1);
    r.send(tap(Button::Mute));
    r.send(tap(Button::PadBank)); CHECK(r.app.track() == 2);
    r.send(join({down(Button::PadBank), pad(4), up(Button::PadBank)})); CHECK(r.app.track() == 3);
    r.send(scenes());                                          // in SCENES, PAD BANK is the scene bank
    r.send(tap(Button::PadBank)); CHECK(r.app.track() == 3);
  }
  {  // CHOP, 16 LEVELS and NOTE REPEAT light up and show their settings; SAMPLE shows the sound again
    Rig r;
    r.send(tap(Button::Levels16)); CHECK(r.app.view() == View::Sound && r.app.panel() == Panel::Levels);
    r.send(tap(Button::Sample)); CHECK(r.app.panel() == Panel::None);
    r.send(tap(Button::Levels16)); CHECK(r.app.panel() == Panel::Levels);  // on already: shows it
    r.send(tap(Button::Levels16)); CHECK(r.app.panel() == Panel::None);    // again: off
    r.send(tap(Button::Chop)); CHECK(r.app.panel() == Panel::None);        // STRIKE has no slices
    r.send(tap(Button::NoteRepeat)); CHECK(r.app.panel() == Panel::Arp);
    { auto g = r.e.lock(); CHECK(r.e.track(0).arp.on); }
    r.send(tap(Button::NoteRepeat));
    { auto g = r.e.lock(); CHECK(!r.e.track(0).arp.on); }
    r.send(down(Button::NoteRepeat)); r.send(up(Button::NoteRepeat), 800);  // held: only while held
    { auto g = r.e.lock(); CHECK(!r.e.track(0).arp.on); }
  }
  {  // SHIFT + K1-K3 reach the next three settings; B1/B2 turn the page
    Rig r;
    auto* d = [&] { auto g = r.e.lock(); return r.e.track(0).lane[0].get(); }();
    r.send({0xB0, 16, 0}); r.send({0xB0, 16, 127});          // K1 catches and follows
    float k1 = 0;
    { auto g = r.e.lock(); k1 = d->get(0); }
    r.send(down(Button::Shift)); r.send({0xB0, 17, 0}); r.send({0xB0, 17, 127}); r.send(up(Button::Shift));
    { auto g = r.e.lock(); CHECK(d->get(0) == k1); }
    CHECK(r.app.model().rows[1][1].label.size() > 0);
    const std::string before = r.app.model().rows[0][0].label;
    r.send(tap(Button::B2));
    CHECK(r.app.model().rows[0][0].label != before);
  }
  {  // SHIFT + ENCODER PUSH opens the MENU, HELP first; in HELP controls explain instead of acting; SHIFT + PUSH leaves
    Rig r;
    r.send(join({down(Button::Shift), tap(Button::EncoderPush), up(Button::Shift)})); CHECK(!r.app.help() && r.app.model().view == "MENU");
    r.send(tap(Button::EncoderPush)); CHECK(r.app.help());
    r.send(tap(Button::Seq)); CHECK(r.app.view() == View::Sound);  // explained, not opened
    r.send(tap(Button::Shift)); CHECK(r.app.help());                // a SHIFT tap does nothing
    r.send(join({down(Button::Shift), tap(Button::EncoderPush), up(Button::Shift)})); CHECK(!r.app.help());
  }
  {  // EFFECTS: pad 1 is the engine, then the chain; the next pad adds; hold one and tap another to move; ERASE + pad removes
    Rig r;
    r.send(tap(Button::KnobFx));
    CHECK(r.app.pos() == 1);
    { auto g = r.e.lock(); two_left(r.e, 0); }
    r.send(slot_pad(4));                               // the pad after the chain: add an effect
    r.send(tap(Button::B3));                           // load the first one (DRIVE), straight after the selected GRAINS
    { auto g = r.e.lock(); CHECK(r.e.track(0).lane.size() == 4 && r.e.track(0).lane[2]->id() == "drive"); }
    r.send(down(Button::KnobFx));
    r.send({0x99, surface::kPadNotes[2], 100}, 10);    // hold DRIVE's pad (3)
    r.send(pad(4));                                    // tap slot 4: DRIVE moves there
    r.send({0x89, surface::kPadNotes[2], 0}, 10);
    { auto g = r.e.lock(); CHECK(r.e.track(0).lane[3]->id() == "drive"); }
    r.send(join({down(Button::Erase), pad(4), up(Button::Erase)}));
    r.send(up(Button::KnobFx)); CHECK(r.app.view() == View::Effects);  // it was held for pads, so letting go stays
    { auto g = r.e.lock(); CHECK(r.e.track(0).lane.size() == 3); }
    bool was;
    { auto g = r.e.lock(); was = r.e.track(0).bypass[1]; }
    r.send(slot_pad(2)); r.send(tap(Button::B3));      // B3 bypasses GRAINS
    { auto g = r.e.lock(); CHECK(r.e.track(0).bypass[1] != was); }
  }
  {  // EFFECTS: hold a modulator pad and turn a knob to map it to the selected effect's setting
    Rig r;
    r.send(tap(Button::KnobFx));
    r.send({0xB0, 16, 60});
    r.send(down(Button::KnobFx));
    r.send({0x99, surface::kPadNotes[12], 100}, 10);   // hold MOD △
    r.send({0xB0, 16, 90}, 10);
    r.send({0x89, surface::kPadNotes[12], 0}, 10);
    { auto g = r.e.lock(); CHECK(r.e.track(0).mods[0].targets[0].pos == 1 && r.e.track(0).mods[0].targets[0].amount > 0.3f); }
  }
  {  // MIX: pads 1-4 mute, 5-8 solo; a solo silences the others
    Rig r;
    r.send(tap(Button::Mute));
    r.send(pad(2)); r.send(pad(7));
    { auto g = r.e.lock(); CHECK(r.e.track(1).mix.mute && r.e.track(2).mix.solo); }
  }
  {  // RECORD: K1 picks the source, a track pad records into it (becoming a LOOPER if it isn't one)
    Rig r;
    r.send(tap(Button::SampleRecord));
    r.send({0xB0, 16, 10}, 10); r.send({0xB0, 16, 53}, 10);  // K1 catches, then source: track 2
    r.send(pad(1));
    { auto g = r.e.lock(); CHECK(r.e.track(0).source()->id() == "strike"); }  // it asks before it swaps a sound out
    r.send(pad(1));
    { auto g = r.e.lock(); CHECK(r.e.track(0).source()->id() == "looper" && r.e.track(0).rec_from == 2 && r.e.track(0).source()->recording()); }
    r.send(pad(1));
    { auto g = r.e.lock(); CHECK(!r.e.track(0).source()->recording()); }
  }
  {  // the fader keeps one job everywhere, picked with SHIFT + pad 9
    Rig r;
    r.send(join({down(Button::Shift), pad(9), up(Button::Shift)}));  // SCENE MORPH
    r.send(tap(Button::Mute));
    r.send({0xB0, 20, 64});
    { auto g = r.e.lock(); CHECK(r.e.track(0).mix.level_db == 0.0f && r.e.main_db == 0.0f); }
  }
  {  // knobs: Catch. Nothing moves until the knob reaches the value, then it follows exactly
    Rig r;
    r.app.take_knobs(App::Takeover::Catch);
    r.send(join({tap(Button::KnobFx), slot_pad(2)}));       // GRAINS
    auto g0 = r.e.lock();
    auto* d = r.e.track(0).lane[1].get();
    d->set(0, 0.5f);
    g0.unlock();
    r.send({0xB0, 16, 127});                           // far above it: no change
    r.send({0xB0, 16, 110});
    { auto g = r.e.lock(); CHECK(std::fabs(d->get(0) - 0.5f) < 0.001f); }
    CHECK(r.app.model().rows[static_cast<size_t>(r.app.model().active_row)][0].knob > 0.8f);  // the marker shows where the knob is
    r.send({0xB0, 16, 60});                            // crossed 0.5: caught
    { auto g = r.e.lock(); CHECK(std::fabs(d->get(0) - 60.0f / 127.0f) < 0.001f); }
    CHECK(r.app.model().rows[static_cast<size_t>(r.app.model().active_row)][0].knob < 0);
    r.send({0xB0, 16, 30});
    { auto g = r.e.lock(); CHECK(std::fabs(d->get(0) - 30.0f / 127.0f) < 0.001f); }
  }
  {  // Catch is the same in every view: Mix levels, and the fader
    Rig r;
    r.app.take_knobs(App::Takeover::Catch);
    r.send(tap(Button::Mute));
    r.send({0xB0, 16, 0}); r.send({0xB0, 16, 30});     // track 1 sits at 0 dB, high on the knob: no change
    { auto g = r.e.lock(); CHECK(r.e.track(0).mix.level_db == 0.0f); }
    r.send({0xB0, 16, 127});                           // crossed: follows
    { auto g = r.e.lock(); CHECK(r.e.track(0).mix.level_db > 5.9f); }
    r.send({0xB0, 20, 0});                             // the fader at the bottom; track 1 sits at 0 dB
    { auto g = r.e.lock(); CHECK(r.e.track(0).mix.level_db > 5.9f); }
    r.send({0xB0, 20, 127});
    { auto g = r.e.lock(); CHECK(r.e.track(0).mix.level_db > 5.9f); }
  }
  {  // SHIFT + STOP held one second quits; a short hold doesn't
    Rig r;
    r.send(join({down(Button::Shift), down(Button::Stop)}));
    r.send({}, 600); CHECK(!r.app.quit_requested());
    r.send({}, 500); CHECK(r.app.quit_requested());
  }
  {  // lights: holding SHIFT lights it, B buttons have none, pads use three tiers
    Rig r;
    r.app.start();
    r.port.clear_written();
    r.send(down(Button::Shift));
    bool shift_full = false;
    const auto& w = r.port.written();
    for (size_t i = 0; i + 2 < w.size(); ++i) if (w[i] == 0xB0 && w[i + 1] == 49 && w[i + 2] == 2) shift_full = true;
    CHECK(shift_full);
  }
  {  // every view renders without throwing and stays monochrome
    Rig r;
    display::Canvas c;
    for (auto b : {Button::Sample, Button::Seq, Button::PadFx, Button::KnobFx, Button::Mute, Button::Levels16, Button::SampleRecord, Button::NoteRepeat}) {
      r.send(tap(b));
      screen::render(c, r.app.model());
      int coloured = 0;
      for (int y = 0; y < display::kHeight; ++y)
        for (int x = 0; x < display::kWidth; ++x) {
          uint32_t p = c.at(x, y);
          int rr = (p >> 16) & 0xFF, gg = (p >> 8) & 0xFF, bb = p & 0xFF;
          if (std::abs(rr - bb) > 24 || std::abs(rr - gg) > 24) ++coloured;
        }
      CHECK(coloured == 0);
    }
  }
}

// SCREEN: DARK and PALE are the same picture with the two colors traded, and the choice is kept on the card.
TEST(dark_screen) {
  const Classic four;
  Rig r; r.app.start();
  auto m = r.app.model(); m.vis = screen::Model::Vis::List; m.items = {"ONE", "TWO"}; m.notes = {"A", "B"}; m.flags = {0, 0}; m.index = 1;  // nothing in dots, so it's only the swap
  display::Canvas dark, pale;
  palette::dark = true; screen::render(dark, m); palette::dark = false; screen::render(pale, m);
  int same = 0; for (int i = 0; i < display::kWidth * display::kHeight; ++i) same += (dark.data()[i] == palette::kInk) == (pale.data()[i] == palette::kBg) && dark.data()[i] != pale.data()[i];
  CHECK(same == display::kWidth * display::kHeight && dark.at(0, 0) == palette::kInk && pale.at(0, 0) == palette::kBg);
  { auto g = r.e.lock(); r.app.save_settings(); } palette::dark = true; App::load_screen(); CHECK(!palette::dark);
  palette::dark = true; { auto g = r.e.lock(); r.app.save_settings(); } palette::dark = false; App::load_screen(); CHECK(palette::dark);
}

// One ink. Whatever a screen shows, every dot is the ink or the background: no grays, and no red for recording.
TEST(one_ink) {
  const Classic four;
  Rig r;
  display::Canvas c;
  auto two = [&](const screen::Model& m) {
    screen::render(c, m);
    for (int y = 0; y < display::kHeight; ++y) for (int x = 0; x < display::kWidth; ++x) if (const uint32_t p = c.at(x, y); p != palette::kBg && p != palette::kInk) return false;
    return true;
  };
  for (auto b : {Button::Sample, Button::Seq, Button::PadFx, Button::KnobFx, Button::Mute, Button::Levels16, Button::SampleRecord, Button::NoteRepeat}) {
    r.send(tap(b));
    auto m = r.app.model();
    for (const bool dark : {true, false}) { palette::dark = dark; CHECK(two(m)); }
    palette::dark = true; m.rec = true; m.large = true; m.overlay = "A MESSAGE THAT IS LONG ENOUGH TO GO ONTO ANOTHER LINE";
    CHECK(two(m));
  }
  // the names both screens use: whole words only, and the card is still the card
  CHECK(names::drums("STEP 5 · BD 1/4") == "STEP 5 · KICK 1/4" && names::drums("SD CARD ACCESS") == "SD CARD ACCESS" && names::drums("HH C") == "HAT" && names::drums("BD-808.WAV") == "BD-808.WAV");
  CHECK(names::setting("FDBK") == "FEEDBACK" && names::setting("TUNE") == "TUNE");
}

TEST(temp_and_lists) {
  const Classic four;
  {  // TEMP FADE: turning TEMP off glides back over the set time instead of jumping
    engine::Engine e;
    four_sounds(e);
    auto g = e.lock();
    auto* d = e.track(1).lane[1].get();
    d->set(0, 0.2f);
    e.temp_fade = 3;  // 1 bar
    e.store_temp();
    d->set(0, 1.0f);
    e.recall_temp();
    CHECK(e.temp_fading());
    g.unlock();
    float l[dsp::kBlock], r[dsp::kBlock];
    const int bar = static_cast<int>(4 * 60.0 / 92.0 * dsp::kSr / dsp::kBlock);
    for (int k = 0; k < bar / 2; ++k) e.render(l, r, nullptr, nullptr, dsp::kBlock);
    g.lock();
    CHECK(d->get(0) > 0.45f && d->get(0) < 0.75f);  // about halfway
    g.unlock();
    for (int k = 0; k < bar; ++k) e.render(l, r, nullptr, nullptr, dsp::kBlock);
    g.lock();
    CHECK(!e.temp_fading() && std::fabs(d->get(0) - 0.2f) < 1e-3f);
  }
  {  // TEMP is PERFORM's B2: hold + ENCODER sets the fade and doesn't toggle; a tap toggles
    Rig r;
    r.app.start();
    r.send(tap(Button::PadFx));
    r.send(down(Button::B2), 10);
    r.send({0xB0, 100, 0x01}, 10); r.send({0xB0, 100, 0x01}, 10);
    r.send(up(Button::B2), 10);
    { auto g = r.e.lock(); CHECK(r.e.temp_fade == 2); }
    CHECK(r.app.overlay().find("TEMP FADE") != std::string::npos);
    r.send(tap(Button::B2), 10);
    CHECK(r.app.overlay().find("TEMP ON") != std::string::npos);
  }
  {  // the fader scrolls the PROJECT list
    Rig r;
    r.app.start();
    r.send(join({down(Button::Shift), pad(16), up(Button::Shift)}));
    CHECK(r.app.view() == View::Project);
    r.send({0xB0, 20, 127}, 10);
    auto m = r.app.model();
    CHECK(m.index > 0 || m.items.size() <= 1);
  }
}

TEST(zoom) {
  engine::Engine e;
  four_sounds(e);
  auto g = e.lock();
  CHECK(e.replace(2, 0, "sampler"));
  auto* d = e.track(2).source();
  d->set(params::param_index(d->spec(), "START"), 0.5f);
  dsp::Visual v;
  v.zoom = 4;
  d->visual(v);
  CHECK(std::fabs(v.view_lo - 0.375f) < 1e-3f && std::fabs(v.view_hi - 0.625f) < 1e-3f);  // a quarter, centred on START
  d->set(params::param_index(d->spec(), "START"), 0.0f);
  dsp::Visual w; w.zoom = 8; d->visual(w);
  CHECK(w.view_lo == 0.0f && std::fabs(w.view_hi - 0.125f) < 1e-3f);  // kept inside the sample
  dsp::Visual full; d->visual(full);
  CHECK(full.view_lo == 0.0f && full.view_hi == 1.0f);
}

// The stock firmware's jobs MAGPIE now matches: count-in, continue, the metronome,
// RECALL, Flex Beat, input config, rec quantize, time correct, takeover.
TEST(parity) {
  const Classic four;
  const std::string old_root = std::getenv("MAGPIE_ROOT") ? std::getenv("MAGPIE_ROOT") : "";
  const std::string root = (std::filesystem::temp_directory_path() / "magpie-settings-test").string();
  std::filesystem::remove_all(root);
  std::filesystem::create_directories(root + "/MAGPIE");
  setenv("MAGPIE_ROOT", root.c_str(), 1);
  std::vector<float> l(dsp::kBlock), rr(dsp::kBlock), il(dsp::kBlock), ir(dsp::kBlock);
  {  // count-in: a bar of clicks before the sequencer moves; CONTINUE keeps the place
    engine::Engine e;
    { auto g = e.lock(); e.play(4); CHECK(e.count_in_left() > 0); }
    for (int b = 0; b < 100; ++b) e.render(l.data(), rr.data(), nullptr, nullptr, dsp::kBlock);
    { auto g = e.lock(); CHECK(e.beat() < 0.01); e.stop(); }
    { auto g = e.lock(); e.play(); }
    for (int b = 0; b < 200; ++b) e.render(l.data(), rr.data(), nullptr, nullptr, dsp::kBlock);
    double at;
    { auto g = e.lock(); at = e.beat(); e.stop(); e.resume(); CHECK(e.playing() && std::fabs(e.beat() - at) < 1e-9); e.stop(); }
  }
  {  // the metronome is heard while playing, and not otherwise
    engine::Engine e;
    { auto g = e.lock(); for (int t = 0; t < 4; ++t) e.track(t).mix.mute = true; e.metronome = true; e.play(); }
    float peak = 0;
    for (int b = 0; b < 40; ++b) { e.render(l.data(), rr.data(), nullptr, nullptr, dsp::kBlock); for (float v : l) peak = std::max(peak, std::fabs(v)); }
    CHECK(peak > 0.01f);
  }
  {  // RECALL: what came in lands on a track, leading silence trimmed; INPUT CONFIG picks the side
    engine::Engine e;
    { auto g = e.lock(); e.input_mode = 1; }  // LEFT only
    std::fill(il.begin(), il.end(), 0.0f); std::fill(ir.begin(), ir.end(), 0.0f);
    for (int b = 0; b < 20; ++b) e.render(l.data(), rr.data(), il.data(), ir.data(), dsp::kBlock);  // silence first
    for (int b = 0; b < 50; ++b) {
      for (int i = 0; i < dsp::kBlock; ++i) { il[static_cast<size_t>(i)] = 0.5f * std::sin(static_cast<float>(i) * 0.1f); ir[static_cast<size_t>(i)] = 0.9f; }
      e.render(l.data(), rr.data(), il.data(), ir.data(), dsp::kBlock);
    }
    std::vector<float> a, b;
    auto g = e.lock();
    CHECK(e.take_recall(a, b));
    CHECK(a.size() <= static_cast<size_t>(50 * dsp::kBlock) && a.size() > static_cast<size_t>(40 * dsp::kBlock));
    float rmax = 0;
    for (float v : b) rmax = std::max(rmax, std::fabs(v));
    CHECK(rmax < 0.6f);  // LEFT: the right channel's constant 0.9 isn't in it
  }
  {  // Flex Beat changes the main output while it's on, and lets go cleanly
    engine::Engine e;
    { auto g = e.lock(); e.play(); }
    for (int b = 0; b < 200; ++b) e.render(l.data(), rr.data(), nullptr, nullptr, dsp::kBlock);
    for (int m = engine::Engine::kFlexRepeat4; m < engine::Engine::kFlexCount; ++m) {
      { auto g = e.lock(); e.flex(m); CHECK(e.flex_mode() == m); }
      for (int b = 0; b < 30; ++b) { e.render(l.data(), rr.data(), nullptr, nullptr, dsp::kBlock); { bool fin = true; for (float v : l) fin &= std::isfinite(v); CHECK(fin); } }
    }
    { auto g = e.lock(); e.flex(engine::Engine::kFlexOff); CHECK(e.flex_mode() == 0); }
  }
  {  // App: SHIFT + PLAY continues; SHIFT + PAD 14 corrects time; SHIFT + PAD 10 rec quantize
    Rig r;
    { auto g = r.e.lock(); r.e.track(0).pattern.rows[0][3].micro = 5; r.e.track(0).pattern.rows[0][3].on = true; }
    r.send(join({down(Button::Shift), pad(14), up(Button::Shift)}));
    { auto g = r.e.lock(); CHECK(r.e.track(0).pattern.rows[0][3].micro == 0); }
    r.send(join({down(Button::Shift), pad(10), up(Button::Shift)}));
    { auto g = r.e.lock(); CHECK(!r.e.rec_quantize); }
    r.send(join({down(Button::Shift), tap(Button::Play), up(Button::Shift)}));
    { auto g = r.e.lock(); CHECK(r.e.playing()); r.e.stop(); }
    // COUNT-IN with SEQ RECORD armed: PLAY counts a bar in
    r.send(join({down(Button::Shift), pad(4), up(Button::Shift), tap(Button::SeqRecord), tap(Button::Play)}));
    { auto g = r.e.lock(); CHECK(r.e.count_in_left() > 0); r.e.stop(); r.e.seq_rec = false; }
  }
  {  // MIDI CONFIG: SHIFT + pad 8; the ENCODER picks a line, push steps it, B2 back, K1 sets it
    Rig r;
    r.send(join({down(Button::Shift), pad(8), up(Button::Shift)}));
    auto m = r.app.model();
    CHECK(m.view == "MIDI CONFIG" && m.items[0] == "PORT" && m.rows[0][0].label == "PORT");
    { auto g = r.e.lock(); CHECK(r.app.midi().port == 2); }
    r.send(tap(Button::EncoderPush));
    { auto g = r.e.lock(); CHECK(r.app.midi().port == 0); }  // BOTH → TRS JACKS
    r.send(tap(Button::B2));
    { auto g = r.e.lock(); CHECK(r.app.midi().port == 2); }
    for (int i = 0; i < 6; ++i) r.send({0xB0, 100, 0x01});  // the ENCODER, clockwise
    m = r.app.model();
    CHECK(m.items[static_cast<size_t>(m.index)] == "NOTES OUT");
    r.send({0xB0, 16, 120});
    { auto g = r.e.lock(); CHECK(r.e.midi.notes_out == 2); }
    r.send(tap(Button::B1));
    CHECK(r.app.model().vis != magpie::screen::Model::Vis::List);
  }
  {  // every job reachable without a pad: the ENCODER, its push, B1-B3 and SHIFT
    Rig r;
    const std::vector<uint8_t> cw = {0xB0, 100, 0x01}, ccw = {0xB0, 100, 0x7F};
    auto shifted = [&](std::vector<uint8_t> v) { return join({down(Button::Shift), v, up(Button::Shift)}); };
    r.send(shifted(cw)); r.send(shifted(ccw)); CHECK(r.app.track() == 0);  // SHIFT + ENCODER goes nowhere: SHIFT is for the bottom row
    auto banked = [&](std::vector<uint8_t> v) { return join({down(Button::PadBank), v, up(Button::PadBank)}); };
    r.send(banked(cw)); CHECK(r.app.track() == 1);                 // PAD BANK held + ENCODER: the track, and letting go doesn't move on
    r.send(banked(ccw)); CHECK(r.app.track() == 0);
    { auto g = r.e.lock(); r.e.replace(1, 0, "empty"); }
    r.send(tap(Button::PadBank));
    r.send(tap(Button::EncoderPush));                            // an empty track: push picks a sound
    CHECK(r.app.model().vis == magpie::screen::Model::Vis::List);
    r.send(tap(Button::EncoderPush));
    { auto g = r.e.lock(); CHECK(r.e.track(1).source()->id() != "empty"); }
    // EFFECTS: turn past the chain to + ADD, push picks one; push held and turned moves it; ERASE + push removes
    r.send(tap(Button::KnobFx));
    size_t n0;
    { auto g = r.e.lock(); two_left(r.e, 1); n0 = r.e.track(1).lane.size(); }
    for (int i = 0; i < 12; ++i) r.send(cw);
    CHECK(r.app.model().device == "+ ADD");
    r.send(tap(Button::EncoderPush));
    CHECK(r.app.model().vis == magpie::screen::Model::Vis::List);
    r.send(tap(Button::EncoderPush));
    { auto g = r.e.lock(); CHECK(r.e.track(1).lane.size() == n0 + 1); }
    const int added = r.app.pos();
    r.send(join({down(Button::EncoderPush), ccw, up(Button::EncoderPush)}));
    CHECK(r.app.pos() == added - 1 && r.app.model().vis != magpie::screen::Model::Vis::List);
    r.send(join({down(Button::Erase), tap(Button::EncoderPush), up(Button::Erase)}));
    { auto g = r.e.lock(); CHECK(r.e.track(1).lane.size() == n0); }
    // B2 MODS: tap shows the modulators; hold it and turn a knob to map the selected one
    r.send(tap(Button::B2));
    CHECK(r.app.model().device.rfind("MOD", 0) == 0);
    r.send(tap(Button::B2));
    r.send(join({down(Button::B2), {0xB0, 16, 40}, {0xB0, 16, 90}, up(Button::B2)}));
    { auto g = r.e.lock(); bool mapped = false; for (auto& tg : r.e.track(1).mods[0].targets) mapped |= tg.pos >= 0; CHECK(mapped); }
    // SCENES: the ENCODER walks the cells, push stores an empty one, then cues it; ERASE + push clears
    r.send(scenes());
    r.send(cw); r.send(cw);
    CHECK(r.app.scene_cursor() == 2);
    r.send(tap(Button::EncoderPush));
    { auto g = r.e.lock(); CHECK(r.e.scene_stored(2)); }
    r.send(join({down(Button::Erase), tap(Button::EncoderPush), up(Button::Erase)}));
    { auto g = r.e.lock(); CHECK(!r.e.scene_stored(2)); }
    // MIX: B3 mutes and SHIFT + B3 solos the track the ENCODER picked
    r.send(tap(Button::Mute));
    r.send(cw);
    r.send(tap(Button::B3));
    { auto g = r.e.lock(); CHECK(r.e.track(2).mix.mute); }
    r.send(shifted(tap(Button::B3)));
    { auto g = r.e.lock(); CHECK(r.e.track(2).mix.solo); }
    // MENU: every SHIFT job by name, e.g. FLEX BEAT
    r.send(shifted(tap(Button::EncoderPush)));
    CHECK(r.app.model().view == "MENU" && r.app.model().items.size() <= 11 && r.app.model().items[1] == "UNDO");
    for (int i = 0; i < 6; ++i) r.send(cw);
    r.send(tap(Button::EncoderPush)); CHECK(r.app.model().device == "PLAYING" && r.app.model().items[1] == "FLEX BEAT");
    r.send(tap(Button::B1)); CHECK(r.app.model().items[static_cast<size_t>(r.app.model().index)] == "PLAYING");  // back to the groups, where I was
    r.send(tap(Button::EncoderPush)); r.send(cw);
    r.send(tap(Button::EncoderPush));
    CHECK(r.app.view() == View::Perform && r.app.flex_page());
    r.send(tap(Button::EncoderPush));
    { auto g = r.e.lock(); CHECK(r.e.flex_mode() != 0); }
    r.send(tap(Button::EncoderPush));
    { auto g = r.e.lock(); CHECK(r.e.flex_mode() == 0); }
    r.send({0x99, surface::kPadNotes[5], 100});                 // pad 6 held: half speed while held
    { auto g = r.e.lock(); CHECK(r.e.flex_mode() == engine::Engine::kFlexHalf); }
    r.send({0x89, surface::kPadNotes[5], 0});
    { auto g = r.e.lock(); CHECK(r.e.flex_mode() == 0); }
    // SHIFT + SAMPLE: INPUT CONFIG; SHIFT + TAP TEMPO: METRONOME
    r.send(shifted(tap(Button::Sample)));
    CHECK(r.app.model().view == "INPUT CONFIG");
    r.send(tap(Button::EncoderPush));
    { auto g = r.e.lock(); CHECK(r.e.input_mode == 1); }
    r.send(tap(Button::B1));
    r.send(shifted(tap(Button::TapTempo)));
    CHECK(r.app.model().view == "METRONOME");
    r.send(tap(Button::EncoderPush));
    { auto g = r.e.lock(); CHECK(r.e.metronome); }
    r.send(tap(Button::B1));
  }
  {  // after + ADD loads an effect, the screen shows that effect; a new step's note is this track's
    Rig r;
    r.send(join({down(Button::PadBank), pad(2), up(Button::PadBank), tap(Button::KnobFx)}));
    for (int i = 0; i < 12; ++i) r.send({0xB0, 100, 0x01});
    r.send(tap(Button::EncoderPush)); r.send(tap(Button::EncoderPush));
    CHECK(r.app.model().device != "+ ADD");
    r.send(join({down(Button::PadBank), pad(3), up(Button::PadBank), tap(Button::Sample)}));
    r.send(pad(1));                                                     // a SAMPLER note on track 3
    r.send(join({down(Button::PadBank), pad(2), up(Button::PadBank)}));  // then a step on track 2 (LATTICE)
    { auto g = r.e.lock(); r.e.track(1).pattern = engine::Pattern{}; }
    r.send(join({tap(Button::Sample), tap(Button::Seq), tap(Button::EncoderPush)}));
    { auto g = r.e.lock(); CHECK(r.e.track(1).pattern.rows[0][0].on && r.e.track(1).pattern.rows[0][0].note == 0); }
  }
  {  // 16 LEVELS TYPE: VELOCITY plays the last note at sixteen strengths
    Rig r;
    { auto g = r.e.lock(); r.e.midi.notes_out = 2; }
    r.send(join({down(Button::PadBank), pad(2), up(Button::PadBank)}));  // LATTICE
    r.send(pad(3));
    r.send(join({down(Button::Shift), tap(Button::Levels16), up(Button::Shift)}));
    CHECK(r.app.levels_type() == 1 && r.app.panel() == Panel::Levels);
    { auto g = r.e.lock(); engine::Engine::MidiOut m; while (r.e.pop_midi(m)) {} }
    r.send({0x99, surface::kPadNotes[3], 100, 0x89, surface::kPadNotes[3], 0});    // pad 4: a quarter of full
    std::vector<uint8_t> out;
    { auto g = r.e.lock(); engine::Engine::MidiOut m; while (r.e.pop_midi(m)) out.insert(out.end(), m.b, m.b + m.n); }
    CHECK(out.size() >= 3 && out[0] == 0x91 && out[2] == 32);
  }
  {  // takeover set to INSTANT: the knob jumps the value
    Rig r;
    r.send(join({down(Button::Shift), pad(8), up(Button::Shift)}));
    for (int i = 0; i < 13; ++i) r.send({0xB0, 100, 0x01});
    CHECK(r.app.model().items[static_cast<size_t>(r.app.model().index)] == "KNOB TAKEOVER");
    r.send(tap(Button::B3));  // SCALED → INSTANT
    r.send(tap(Button::B1));
    const float start = [&] { auto g = r.e.lock(); return r.e.track(0).lane[0]->get(r.e.track(0).lane[0]->spec().params[0].slot >= 0 ? 0 : 0); }();
    const int far = start > 0.5f ? 0 : 127;
    r.send({0xB0, 16, static_cast<uint8_t>(far)});
    { auto g = r.e.lock(); CHECK(std::fabs(r.e.track(0).lane[0]->get(0) - static_cast<float>(far) / 127.0f) < 0.02f); }
    // saved to the card, and a fresh start reads it back
    std::string text;
    if (FILE* f = std::fopen((root + "/MAGPIE/settings.txt").c_str(), "r")) { char b[1024]; size_t n = std::fread(b, 1, sizeof b, f); text.assign(b, n); std::fclose(f); }
    CHECK(text.find("takeover2 2 0") != std::string::npos);
    Rig r2;
    r2.app.start();
    const float s2 = [&] { auto g = r2.e.lock(); return r2.e.track(0).lane[0]->get(0); }();
    r2.send({0xB0, 16, static_cast<uint8_t>(s2 > 0.5f ? 0 : 127)});
    { auto g = r2.e.lock(); CHECK(std::fabs(r2.e.track(0).lane[0]->get(0) - s2) > 0.3f); }
  }
  {  // SCALED: a far knob moves the value toward it, without a jump
    Rig r;
    r.send(join({down(Button::Shift), pad(8), up(Button::Shift)}));
    for (int i = 0; i < 13; ++i) r.send({0xB0, 100, 0x01});
    CHECK(r.app.model().notes.empty() || r.app.model().notes[static_cast<size_t>(r.app.model().index)] == "SCALED");  // the default
    r.send(tap(Button::B1));
    auto* d = r.e.track(0).lane[0].get();
    { auto g = r.e.lock(); d->set(0, 0.5f); }
    r.send({0xB0, 16, 0}); r.send({0xB0, 16, 20});  // knob at 0 → 0.16: the value moves up a part of that
    float v;
    { auto g = r.e.lock(); v = d->get(0); }
    CHECK(v > 0.5f && v < 0.65f);
  }
  if (old_root.empty()) unsetenv("MAGPIE_ROOT"); else setenv("MAGPIE_ROOT", old_root.c_str(), 1);
  std::filesystem::remove_all(root);
  {  // takeover: INSTANT jumps, SCALED moves toward the knob, CATCH waits
    Rig r;
    auto* d = r.e.track(0).lane[0].get();
    int idx;
    { auto g = r.e.lock(); idx = d->spec().params[0].slot >= 0 ? 0 : 1; (void)idx; }
    const float start = [&] { auto g = r.e.lock(); return r.e.track(0).lane[0]->get(0); }();
    const int far = start > 0.5f ? 0 : 127;
    r.send({0xB0, 16, static_cast<uint8_t>(far)});
    { auto g = r.e.lock(); CHECK(std::fabs(r.e.track(0).lane[0]->get(0) - start) < 1e-6f); }  // no jump
    // SHIFT + K1-K3 turn the second row, and the first click counts, on a setting with four choices too
    Rig q; q.app.start();
    auto* st = static_cast<dsp::Strike*>(q.e.track(0).source());
    for (int k = 0; k < 3; ++k) q.send({0xB0, static_cast<uint8_t>(16 + k), 64});
    for (int k = 0; k < 3; ++k) {
      const auto was = q.app.model();
      q.send(down(Button::Shift));
      for (int v = 63; v >= 40; --v) q.send({0xB0, static_cast<uint8_t>(16 + k), static_cast<uint8_t>(v)});
      const auto m = q.app.model();
      CHECK(m.rows[1][static_cast<size_t>(k)].value != was.rows[1][static_cast<size_t>(k)].value && m.rows[0][static_cast<size_t>(k)].value == was.rows[0][static_cast<size_t>(k)].value);
      q.send(up(Button::Shift));
    }
    const std::string model = st->text(1);
    for (int v = 40; v <= 100; ++v) q.send({0xB0, 17, static_cast<uint8_t>(v)});
    CHECK(st->text(1) != model);
  }
}

TEST(power) {
  surface::LoopbackPort port;
  engine::Engine e;
  App app(e, port);
  app.start(); app.tick(1000);
  app.power_pressed();
  CHECK(app.model().view == "SWITCH OFF?" && !app.quit_requested());
  app.tick(1100); app.power_pressed(); CHECK(!app.quit_requested());  // the button bounced
  surface::Event ev; ev.type = surface::Event::Type::ButtonDown; ev.button = surface::Button::B1;
  app.handle(ev, 2000); ev.type = surface::Event::Type::ButtonUp; app.handle(ev, 2080);
  CHECK(app.model().view != "SWITCH OFF?" && !app.switch_off());
  app.tick(3000); app.power_pressed(); app.tick(4000); app.power_pressed();
  CHECK(app.quit_requested() && app.switch_off());
}

// The screen in words: whole when it's new, then only what I change. And the settings that make it easier to use.
TEST(words) {
  CHECK(in_words("TRACK 2 · LATTICE") == "track 2, lattice"); CHECK(in_words("PAGE −") == "page back"); CHECK(in_words("△1 → □2") == "triangle 1 to square 2"); CHECK(in_words("— ").find("none") != std::string::npos);
  for (const char* s : {"", "·", "\xE2\x96", "+ ADD A SOUND", "ÿ\x01\x7f"}) for (char c : in_words(s)) CHECK(c >= 32 && c < 127);  // it travels as 7-bit MIDI
  CHECK(in_words("BD") == "kick"); CHECK(in_words("DRUM HH C") == "drum closed hat"); CHECK(in_words("STEP 5: SD") == "step 5: snare"); CHECK(in_words("NO SD CARD") == "no S D card"); CHECK(in_words("SDX") == "sdx");
  const std::string old_root = std::getenv("MAGPIE_ROOT") ? std::getenv("MAGPIE_ROOT") : "";
  setenv("MAGPIE_ROOT", "/tmp/magpie-words", 1);
  std::filesystem::remove_all("/tmp/magpie-words"); std::filesystem::create_directories("/tmp/magpie-words/MAGPIE");
  Rig r; r.app.start();
  auto wait = [&](int ms) { std::string all; for (int i = 0; i < ms / 20; ++i) { const int n = r.app.spoken_count(); r.t += 20; r.app.tick(r.t); if (r.app.spoken_count() != n) all += "[" + r.app.spoken() + "]"; } return all; };
  auto has = [](const std::string& s, const char* w) { return s.find(w) != std::string::npos; };
  CHECK(wait(1000).empty());  // off until it's asked for
  midi::Message hello; hello.kind = midi::Kind::SysEx; hello.sysex = {0x7D, 0x43, 0x48, 0x02};
  { auto g = r.e.lock(); r.app.midi().receive(hello, 0); }
  auto s = wait(1000); CHECK(has(s, "Track 1.") && has(s, "strike") && has(s, "Knobs: drum") && has(s, "3 engine"));
  { auto g = r.e.lock(); auto& o = r.app.midi().speak_out; CHECK(o.size() > 20 && o.front() == 0xF0 && o.back() == 0xF7 && o[1] == 0x7D && o[4] == 0x01); size_t ends = 0; for (uint8_t b : o) ends += b >= 0x80; CHECK(ends == 2); o.clear(); }
  CHECK(wait(3000).empty());  // nothing changed, nothing said
  r.send(tap(Button::Play)); s = wait(1500); CHECK(has(s, "playing")); CHECK(wait(4000).empty());  // the music moving the picture isn't news
  r.send(tap(Button::Stop)); CHECK(has(wait(1500), "stopped"));
  r.send(tap(Button::B3)); s = wait(1500); CHECK(has(s, "engines") && has(s, " of "));
  r.send({0xB0, 100, 0x01}); s = wait(1000); CHECK(!has(s, "Buttons") && has(s, " of "));
  r.send(tap(Button::B1)); wait(1500);
  for (int v = 0; v < 128; v += 4) { r.send({0xB0, 17, static_cast<uint8_t>(v)}); r.t += 15; r.app.tick(r.t); }
  s = wait(1500); CHECK(has(s, "model")); CHECK(std::count(s.begin(), s.end(), '[') <= 2);  // where it stopped, not every step on the way
  {  // tapping a step says the step, and not the whole screen again
    r.send(tap(Button::Seq)); s = wait(1500); CHECK(has(s, "all steps") && has(s, "Knobs"));
    for (int p : {6, 8}) { r.send({0x99, surface::kPadNotes[static_cast<size_t>(p - 1)], 100}); s = wait(60); r.send({0x89, surface::kPadNotes[static_cast<size_t>(p - 1)], 0}); s += wait(1500); CHECK(has(s, ("step " + std::to_string(p) + ", o").c_str()) && !has(s, "Knobs") && !has(s, "drum") && std::count(s.begin(), s.end(), '[') == 1); }
    r.send(tap(Button::Sample)); wait(1500);
  }
  r.send(join({down(Button::Shift), tap(Button::EncoderPush), up(Button::Shift)})); wait(500); r.send(tap(Button::EncoderPush)); wait(1500);
  r.send(tap(Button::Loop)); CHECK(has(wait(1000), "loop"));  // HELP says what each control does
  {  // every screen has something to say, in letters MIDI can carry
    for (Button b : {Button::Sample, Button::KnobFx, Button::PadFx, Button::Seq, Button::Mute, Button::SampleRecord, Button::SampleSelect}) {
      Rig q; q.app.start(); q.send(tap(b)); const auto d = Speaker::describe(q.app.model(), "");
      CHECK(d.size() > 20); for (char c : d) CHECK(c >= 32 && c < 127);
    }
  }
  {  // TEXT AND TOUCH: kept, and drawn
    std::ofstream("/tmp/magpie-words/MAGPIE/settings.txt") << "ease 1 0\nspeak 0\n";
    Rig q; q.app.start(); CHECK(q.app.model().large);
    display::Canvas big, small; auto m = q.app.model(); screen::render(big, m); m.large = false; screen::render(small, m);
    int differ = 0; for (int i = 0; i < display::kWidth * display::kHeight; ++i) differ += big.data()[i] != small.data()[i]; CHECK(differ > 5000);
    { auto g = q.e.lock(); q.e.replace(0, 0, "lattice"); }
    q.send(tap(Button::Seq)); q.send(tap(Button::Seq)); q.send(tap(Button::PadFx)); q.send({0x99, surface::kPadNotes[0], 20}); q.send({0xA9, surface::kPadNotes[0], 32});
    CHECK(q.e.macros()[0].value > 0.4f);  // LIGHT: a quarter of the force is nearly half the value
  }
  if (old_root.empty()) unsetenv("MAGPIE_ROOT"); else setenv("MAGPIE_ROOT", old_root.c_str(), 1);
}

TEST(settings_work) {
  dsp::Ctx c; c.playing = true;
  auto put = [](dsp::Device& d, const char* label, float real) { const int i = params::param_index(d.spec(), label); CHECK(i >= 0); if (i >= 0) d.set(i, params::to_norm(d.spec().params[i], real)); };
  auto play = [&](dsp::Device& d, int periods, const std::function<float(int)>& in = {}) {
    std::vector<float> out;
    for (int k = 0; k < periods; ++k) {
      float l[128] = {}, r[128] = {};
      if (in) for (int i = 0; i < 128; ++i) l[i] = r[i] = in(k * 128 + i);
      d.process(l, r, 128, c);
      out.insert(out.end(), l, l + 128);
    }
    return out;
  };
  auto jump = [](const std::vector<float>& x, size_t from) { float m = 0; for (size_t i = std::max<size_t>(from, 1); i < x.size(); ++i) m = std::max(m, std::fabs(x[i] - x[i - 1])); return m; };
  auto sample = [](int n, const std::function<float(int)>& f) { auto s = std::make_shared<dsp::Sample>(); for (int i = 0; i < n; ++i) s->l.push_back(f(i)); s->r = s->l; return s; };
  {  // XFADE: a loop that doesn't meet itself clicks, and stops clicking; its length doesn't change
    const auto ramp = sample(20000, [](int i) { return 0.8f * std::sin(static_cast<float>(i) * 0.0101f); });
    for (const char* id : {"looper", "sampler"}) {
      float with = 0, without = 0;
      std::vector<float> a, b;
      for (int on = 0; on < 2; ++on) {
        auto d = dsp::make_device(id);
        d->set_sample(ramp);
        put(*d, "XFADE", on ? 40.0f : 0.0f);
        if (std::string(id) == "sampler") { put(*d, "LOOP", 1); put(*d, "ATTACK", 0); put(*d, "SUSTAIN", 100); d->note_on(60, 1); }
        (on ? b : a) = play(*d, 600);
        (on ? with : without) = jump(on ? b : a, 2000);
      }
      CHECK(without > 0.2f); CHECK(with < 0.05f);
      float off = 0; for (size_t i = 41000; i < 50000; ++i) off = std::max(off, std::fabs(a[i] - b[i]));  // third time round, away from the seam: the same
      CHECK(off < 1e-3f);
    }
  }
  {  // TRANSNT: stretched to twice the length, a hit keeps its edge, sounds once and is on time
    const auto hits = sample(44100, [](int i) { const int k = i % 11025; const float t = static_cast<float>(k) / 44100; return k < 200 && i < 200 ? 0.0f : 0.8f * std::exp(-t * 60) * std::sin(t * 6000); });
    std::array<double, 2> edge{};
    std::array<int, 2> late{};
    for (int smooth = 0; smooth < 2; ++smooth) {
      auto d = dsp::make_device("stretch");
      d->set_sample(hits);
      put(*d, "TEMPO", 1); put(*d, "STRETCH", 2); put(*d, "SMEAR", 0); put(*d, "RANDOM", 0); put(*d, "TRANSNT", static_cast<float>(smooth));
      const auto x = play(*d, 600);
      // the hit at 11025 comes out at 22050: how much of the sound round there is in its first 8 ms
      edge[static_cast<size_t>(smooth)] = energy(x, 22050 - 60, 22050 + 350) / (energy(x, 22050 - 5000, 22050 + 5000) + 1e-9);
      size_t top = 17000; for (size_t i = 17000; i < 27000; ++i) if (std::fabs(x[i]) > std::fabs(x[top])) top = i;
      late[static_cast<size_t>(smooth)] = static_cast<int>(top) - 22050;
    }
    CHECK(edge[0] > 0.6); CHECK(edge[0] > edge[1] * 1.5); CHECK(std::abs(late[0]) < 300);
  }
  {  // FORMANT: the tone moves and the note doesn't
    const auto vowel = sample(44100, [](int i) { float y = 0; for (int h = 1; h < 40; ++h) { const float f = 150.0f * static_cast<float>(h); y += std::exp(-(f - 900) * (f - 900) / 160000) * std::sin(6.2831853f * f * static_cast<float>(i) / 44100); } return y * 0.2f; });
    std::array<double, 3> centre{}, pitch{};
    for (int k = 0; k < 3; ++k) {
      auto d = dsp::make_device("stretch");
      d->set_sample(vowel);
      put(*d, "TEMPO", 1); put(*d, "STRETCH", 1); put(*d, "SMEAR", 0); put(*d, "RANDOM", 0); put(*d, "FORMANT", k == 0 ? 0.0f : k == 1 ? 7.0f : -7.0f);
      auto x = play(*d, 300); x.erase(x.begin(), x.begin() + 8000);
      double num = 0, den = 0;
      for (int h = 1; h < 30; ++h) { double a = 0, b = 0; for (int i = 0; i < 17640; ++i) { const double w = 6.283185307 * 150.0 * h * i / 44100; a += static_cast<double>(x[static_cast<size_t>(i)]) * std::cos(w); b += static_cast<double>(x[static_cast<size_t>(i)]) * std::sin(w); } const double m = std::sqrt(a * a + b * b); num += m * h * 150; den += m; }
      centre[static_cast<size_t>(k)] = num / den;
      double best = 0; int at = 0;
      for (int lag = 150; lag < 900; ++lag) { double s = 0; for (int i = 0; i < 8000; ++i) s += static_cast<double>(x[static_cast<size_t>(i)]) * static_cast<double>(x[static_cast<size_t>(i + lag)]); if (s > best * 1.02) { best = s; at = lag; } }
      pitch[static_cast<size_t>(k)] = 44100.0 / at;
    }
    CHECK(centre[1] > centre[0] * 1.2); CHECK(centre[2] < centre[0] * 0.85);
    CHECK(std::fabs(pitch[1] - pitch[0]) < 3); CHECK(std::fabs(pitch[2] - pitch[0]) < 3);
    if (!(centre[1] > centre[0] * 1.2) || std::fabs(pitch[1] - pitch[0]) >= 3) std::printf("formant: %.0f %.0f %.0f Hz, pitch %.1f %.1f %.1f\n", centre[0], centre[1], centre[2], pitch[0], pitch[1], pitch[2]);
  }
  {  // KEYTRK: up an octave, the filter opens an octave
    std::array<double, 2> e{};
    for (int k = 0; k < 2; ++k) {
      auto d = dsp::make_device("lowpass");
      put(*d, "CUTOFF", 500); put(*d, "RESO", 0); put(*d, "KEYTRK", 100); c.key = k ? 84.0f : 60.0f;
      const auto x = play(*d, 200, [](int i) { return 0.3f * std::sin(static_cast<float>(i) * 0.285f); });  // 2 kHz
      e[static_cast<size_t>(k)] = energy(x, 10000, 25600);
    }
    c.key = 60;
    CHECK(e[1] > e[0] * 20);
  }
  {  // WOW's TONE: left dulls it, right thins it
    std::array<std::array<double, 2>, 3> e{};
    for (int k = 0; k < 3; ++k) for (int hi = 0; hi < 2; ++hi) {
      auto d = dsp::make_device("wow");
      for (const char* l : {"WOW", "FLUTTER", "NOISE", "AGE"}) put(*d, l, 0);
      put(*d, "TONE", k == 0 ? 0.0f : k == 1 ? -100.0f : 100.0f);
      const auto x = play(*d, 200, [hi](int i) { return 0.3f * std::sin(static_cast<float>(i) * (hi ? 1.2f : 0.012f)); });
      e[static_cast<size_t>(k)][static_cast<size_t>(hi)] = energy(x, 10000, 25600);
    }
    CHECK(e[1][1] < e[0][1] * 0.3); CHECK(e[1][0] > e[0][0] * 0.8); CHECK(e[2][0] < e[0][0] * 0.3); CHECK(e[2][1] > e[0][1] * 0.8);
  }
}

// STRIKE under the hands: a drum I hit is the one the knobs edit, and the pattern never changes
// that. SEQ opens its steps, SHIFT + SEQ one of them, and no pad or knob moves me anywhere.
TEST(flow) {
  const Classic four;
  auto sh = [](std::vector<uint8_t> v) { return join({down(Button::Shift), v, up(Button::Shift)}); };
  auto turn = [](int k, int from, int to) { std::vector<uint8_t> v; for (int i = 0; i <= 10; ++i) for (int b : {0xB0, 16 + k, from + (to - from) * i / 10}) v.push_back(static_cast<uint8_t>(b)); return v; };
  {
    Rig r; r.app.start();
    auto* st = static_cast<dsp::Strike*>(r.e.track(0).source());
    const int lvl = params::param_index(st->spec(), "LEVEL"), apx = params::param_index(st->spec(), "APX");
    r.send(pad(2)); CHECK(st->selected() == 1);
    { auto g = r.e.lock(); r.e.note_on(0, 5, 1); CHECK(st->selected() == 1); }  // the pattern, or MIDI: my drum stays
    std::array<float, 8> was{};
    for (int d = 0; d < 8; ++d) { st->select(d); was[static_cast<size_t>(d)] = st->get(lvl); }
    st->select(1);
    r.send(join({down(Button::Shift), turn(1, 127, 20), turn(2, 0, 100)}));
    CHECK(std::fabs(st->get(lvl) - 20.0f / 127) < 0.02f && std::fabs(st->get(apx) - 100.0f / 127) < 0.02f);
    r.send(pad(2)); CHECK(r.app.view() == View::Sound && st->selected() == 1);  // SHIFT still held: the pad plays, no printed job
    r.send(pad(16)); CHECK(r.app.view() == View::Sound);
    r.send(up(Button::Shift));
    for (int d = 0; d < 8; ++d) if (d != 1) { st->select(d); CHECK(st->get(lvl) == was[static_cast<size_t>(d)]); }
    // another drum: its own value moves from where it is, without a jump
    st->select(1); r.send(pad(4)); r.send(join({down(Button::Shift), turn(1, 20, 24), up(Button::Shift)})); CHECK(std::fabs(st->get(lvl) - was[3]) < 0.05f);
    // SEQ: the steps of the drum I hit last
    { auto g = r.e.lock(); r.e.track(0).pattern = engine::Pattern{}; }
    r.send(pad(3)); r.send(tap(Button::Seq)); CHECK(r.app.view() == View::Step);
    r.send(pad(5));
    { auto g = r.e.lock(); CHECK(r.e.track(0).pattern.rows[2][4].on); }
    // SHIFT + SEQ: one step. Pads pick, and add where there's nothing; the push takes away
    r.send(sh(tap(Button::Seq))); CHECK(r.app.model().view == "STEP 5" && r.app.model().device == "TOM" && r.app.model().b[1] == "TOM");
    r.send(pad(5)); r.send(pad(9));
    { auto g = r.e.lock(); CHECK(r.e.track(0).pattern.rows[2][4].on && r.e.track(0).pattern.rows[2][8].on); }
    r.send(tap(Button::EncoderPush)); { auto g = r.e.lock(); CHECK(!r.e.track(0).pattern.rows[2][8].on); } r.send(tap(Button::EncoderPush)); r.send(tap(Button::B1)); r.send(turn(1, 0, 60)); r.send(turn(1, 60, 127));
    { auto g = r.e.lock(); const auto& s = r.e.track(0).pattern.rows[2][8]; CHECK(s.on && s.vel > 0.98f && r.e.track(0).pattern.rows[2][4].vel < 0.98f); }
    r.send(tap(Button::B2)); CHECK(r.app.model().view == "STEP 9" && r.app.model().device == "TOM");  // and the sound again
    r.send(turn(2, 10, 90));
    { auto g = r.e.lock(); CHECK(r.e.track(0).pattern.has_locks(8) && r.e.track(0).pattern.rows[2][8].on); }
  }
  {  // a note held while the screen changes still ends
    Rig r; r.app.start(); { auto g = r.e.lock(); r.e.replace(0, 0, "lattice"); }
    r.send({0x99, surface::kPadNotes[0], 100}); r.send(tap(Button::Seq)); r.send({0x89, surface::kPadNotes[0], 0});
    std::vector<float> l(dsp::kBlock), rr(dsp::kBlock); float peak = 0;
    { auto g = r.e.lock(); r.e.track(0).pattern = engine::Pattern{}; }
    for (int k = 0; k < 6 * 44100 / dsp::kBlock; ++k) { r.e.render(l.data(), rr.data(), nullptr, nullptr, dsp::kBlock); peak = std::fabs(l[0]); }
    CHECK(peak < 1e-3f);
  }
  {  // a drum held through the beat goes on being held: the pattern can hit it, not lift it
    auto roll = [&](bool playing) {
      Rig r; r.app.start();
      { auto g = r.e.lock(); r.e.track(0).pattern = engine::Pattern{}; for (int s = 0; s < 16; s += 4) r.e.track(0).pattern.rows[1][static_cast<size_t>(s)].on = true; if (playing) r.e.play(); }
      r.send({0x99, surface::kPadNotes[1], 100}); r.send({0xA9, surface::kPadNotes[1], 120});
      std::vector<float> l(dsp::kBlock), rr(dsp::kBlock); double late = 0;
      for (int k = 0; k < 4 * 44100 / dsp::kBlock; ++k) { r.e.render(l.data(), rr.data(), nullptr, nullptr, dsp::kBlock); if (k > 2 * 44100 / dsp::kBlock) for (float x : l) late += static_cast<double>(x) * x; }
      r.send({0x89, surface::kPadNotes[1], 0});
      CHECK(!r.e.track(0).finger[1]);
      return late;
    };
    CHECK(roll(true) > 0.7 * roll(false) && roll(false) > 1);
  }
  {  // buttons beside a turning knob, and controls beside the pads: every way I found to be moved by accident
    auto at = [](Rig& r) { const auto m = r.app.model(); return m.view + " " + m.page + " " + std::to_string(r.app.track()) + (m.vis == magpie::screen::Model::Vis::List ? " list" : ""); };
    for (const auto& go : std::vector<std::vector<uint8_t>>{{}, tap(Button::B2), tap(Button::KnobFx), tap(Button::PadFx), tap(Button::Mute), tap(Button::SampleRecord), scenes()}) {
      Rig r; r.app.guard(true); r.app.start(); r.send(go, 500);
      r.t += 1000; r.app.tick(r.t);
      const std::string was = at(r);
      for (Button b : {Button::B1, Button::B2, Button::B3, Button::PadBank}) {  // held while a knob turns: letting go does nothing
        r.send(down(b), 500); r.send(turn(0, 10, 100), 5); r.send(up(b), 500); CHECK(at(r) == was);
      }
      r.send({0x99, surface::kPadNotes[9], 127}, 1000); r.send({0xA9, surface::kPadNotes[9], 127}, 50);  // a hard hit that brushes what's beside it
      for (auto& v : std::vector<std::vector<uint8_t>>{{0xB0, 100, 1}, {0xB0, 100, 127}, tap(Button::EncoderPush), tap(Button::Plus), tap(Button::Minus)}) { r.send(v, 20); CHECK(at(r) == was); }
      r.send({0x89, surface::kPadNotes[9], 0}, 10);
    }
    Rig r; r.app.start();
    r.send(tap(Button::EncoderPush)); CHECK(r.app.model().vis != magpie::screen::Model::Vis::List);  // a push never opens the list that swaps the sound
    r.send(tap(Button::B2)); r.send(tap(Button::Sample)); CHECK(r.app.model().page == "1/6");      // SAMPLE comes home, to the first page
    r.send(tap(Button::KnobFx)); r.send(down(Button::KnobFx)); r.send({0xB0, 100, 1}); r.send(up(Button::KnobFx)); CHECK(r.app.view() == View::Effects && r.app.pos() == 2);
    r.send(sh(pad(16))); r.send(sh(pad(16))); CHECK(r.app.view() == View::Sound && r.app.model().vis != magpie::screen::Model::Vis::List);
  }
  {  // a project from when STRIKE could have a second sound opens without it, in every scene too
    const std::string old_root = std::getenv("MAGPIE_ROOT") ? std::getenv("MAGPIE_ROOT") : "";
    setenv("MAGPIE_ROOT", "/tmp/magpie-flow", 1);
    std::filesystem::remove_all("/tmp/magpie-flow"); std::filesystem::create_directories(files::projects_dir());
    std::string err;
    { HeapEngine h; auto& e = *h; { auto g = e.lock(); e.replace(0, 0, "lattice"); CHECK(e.set_second(0, "swarm")); e.track(0).mods[0].targets[0] = {3, 0, 0.5f}; e.store_scene(0); e.store_scene(2); }
      CHECK(files::save_project(e, "old", &err)); }
    const std::string at = files::projects_dir() + "/old/project.txt";
    std::stringstream b; { std::ifstream f(at); b << f.rdbuf(); }
    std::string text = b.str();
    for (size_t i = 0; (i = text.find("lattice", i)) != std::string::npos; i += 6) text.replace(i, 7, "strike");
    { std::ofstream f(at); f << text; }
    HeapEngine h; auto& e = *h; auto g = e.lock();
    CHECK(files::load_project(e, "old", &err) && e.track(0).source()->id() == "strike" && !e.track(0).second() && e.track(0).mods[0].targets[0].pos == 2);
    for (int i : {0, 2}) CHECK(e.scene(i).devices[0][0].id == "strike" && e.scene(i).devices[0][1].id == "grains" && e.scene(i).mods[0][0].targets[0].pos == 2);
    e.cue_scene(2); CHECK(!e.track(0).second());
    if (old_root.empty()) unsetenv("MAGPIE_ROOT"); else setenv("MAGPIE_ROOT", old_root.c_str(), 1);
  }
  {  // what the panel sends that nobody did: other firmwares for the MPC Sample met these too
    Rig r; r.app.guard(true); r.app.start();
    r.t = 5000;
    auto at = [&] { const auto m = r.app.model(); return m.view + m.page + std::to_string(r.app.track()) + std::to_string(static_cast<int>(m.vis)); };
    const std::string home = at();
    for (Button b : {Button::B1, Button::B2, Button::B3, Button::KnobFx, Button::PadFx, Button::Seq, Button::Mute, Button::SampleSelect, Button::SampleRecord, Button::Levels16, Button::Chop, Button::PadBank}) {
      r.send(down(b), 1000); r.send(up(b), 3); CHECK(at() == home);                                    // too short to be a finger
      r.send(up(b), 1000); CHECK(at() == home);                                                         // let go, never pressed
      r.send({0x90, surface::info(b).note, 64}, 1000); r.send(up(b), 60); CHECK(at() == home);          // not how the panel presses
      r.send(down(b), 1000); r.send(up(b), 5000); CHECK(at() == home);                                  // that release isn't this press's
      r.send(down(b), 1000); r.send(up(b), 40); if (b != Button::Chop) CHECK(at() != home);                                    // and a real one works
      r.send(down(Button::Sample), 1000); r.send(up(Button::Sample), 40);
      while (r.app.track() != 0) { r.send(down(Button::PadBank), 1000); r.send(up(Button::PadBank), 40); }
      CHECK(at() == home);
    }
    // SHIFT held, a knob turning, and a pad that shakes: no printed job runs, whichever pad and however hard
    for (int p = 1; p <= 16; ++p) for (int vel : {3, 30, 100, 127}) {
      r.send(down(Button::Shift), 1000);
      for (int k = 1; k <= 4; ++k) r.send({0xB0, 16, static_cast<uint8_t>((p % 2 ? 40 : 60) + k * 3)}, 30);
      r.send({0x99, surface::kPadNotes[static_cast<size_t>(p - 1)], static_cast<uint8_t>(vel)}, 5); r.send({0x89, surface::kPadNotes[static_cast<size_t>(p - 1)], 0}, 40);
      r.send(up(Button::Shift), 20); CHECK(at() == home);
    }
    // presses made up by a knob or a pad, never let go: the pads I hit after them still just play
    for (Button b : {Button::KnobFx, Button::PadBank}) for (int by : {0, 1}) for (int wait : {150, 800, 2500, 6000}) {
      r.t += 2000;
      if (by) { r.send({0x99, surface::kPadNotes[2], 110}, 0); r.send(down(b), 10); r.send({0x89, surface::kPadNotes[2], 0}, 60); }
      else { for (int k = 0; k < 3; ++k) r.send({0xB0, 17, static_cast<uint8_t>((wait / 50 + k * 4) % 100 + 10)}, 30); r.send(down(b), 10); }
      for (int p : {3, 4, 9}) { r.send({0x99, surface::kPadNotes[static_cast<size_t>(p - 1)], 110}, wait); r.send({0x89, surface::kPadNotes[static_cast<size_t>(p - 1)], 0}, 60); CHECK(at() == home); }
      r.send(down(b), 1000); r.send(up(b), 50); CHECK(at() != home);  // the next real press isn't lost, and doesn't stick
      r.send(down(Button::Sample), 1000); r.send(up(Button::Sample), 40);
      while (r.app.track() != 0) { r.send(down(Button::PadBank), 1000); r.send(up(Button::PadBank), 40); }
      r.send({0x99, surface::kPadNotes[2], 110}, 500); r.send({0x89, surface::kPadNotes[2], 0}, 60); CHECK(at() == home);
    }
    // one far-off reading isn't a turn; a second that agrees is, and so is a fast sweep
    auto value = [&] { auto g = r.e.lock(); return r.e.track(0).source()->get(0); };
    for (int v = 40; v <= 60; ++v) r.send({0xB0, 16, static_cast<uint8_t>(v)}, 20);
    r.t += 3000; const float v0 = value();
    r.send({0xB0, 16, 0}, 10); CHECK(value() == v0); r.send({0xB0, 16, 60}, 10); CHECK(value() == v0);
    for (int v : {90, 120, 127}) r.send({0xB0, 16, static_cast<uint8_t>(v)}, 10);
    CHECK(value() > v0);
    // pads: a brush says nothing, a hit does
    auto sounding = [&](int vel) { auto g = r.e.lock(); r.e.track(0).source()->all_off(); g.unlock(); r.send({0x99, surface::kPadNotes[0], static_cast<uint8_t>(vel)}, 3000); std::vector<float> l(dsp::kBlock), rr(dsp::kBlock); float pk = 0; for (int k = 0; k < 40; ++k) { r.e.render(l.data(), rr.data(), nullptr, nullptr, dsp::kBlock); for (float x : l) pk = std::max(pk, std::fabs(x)); } r.send({0x89, surface::kPadNotes[0], 0}, 50); return pk; };
    std::vector<float> l(dsp::kBlock), rr(dsp::kBlock); for (int k = 0; k < 4000; ++k) r.e.render(l.data(), rr.data(), nullptr, nullptr, dsp::kBlock);
    const float quiet = sounding(4), hit = sounding(60); CHECK(hit > 0.01f && quiet < hit * 0.1f);
  }
  {  // a turning knob keeps everything else out: no stray button or ENCODER click turns the page
    Rig r; r.app.guard(true); r.app.start();
    auto press = [&](Button x, int ms = 60) { r.send(down(x), 5); r.send(up(x), ms); };  // as long as a finger's
    press(Button::B1); const auto m0 = r.app.model(); CHECK(m0.page == "2/6" && m0.rows[0][0].label == "TONE");
    for (int v = 0; v < 100; v += 4) {
      r.send({0xB0, 16, static_cast<uint8_t>(v)}, 15);
      if (v > 8 && v % 8 == 0) for (auto& s : std::vector<std::vector<uint8_t>>{tap(Button::B1), tap(Button::B2), tap(Button::KnobFx), {0xB0, 100, 1}, {0xB0, 100, 127}, tap(Button::Seq)}) r.send(s, 1);
      const auto m = r.app.model(); CHECK(m.view == "SOUND" && m.page == "2/6");
    }
    CHECK(r.app.model().rows[0][0].value != m0.rows[0][0].value);
    r.t += 400; press(Button::B2); CHECK(r.app.model().page == "6/6"); press(Button::B1); CHECK(r.app.model().page == "1/6");  // and a moment later they work again
    for (int k = 0; k < 100; ++k) r.send({0xB0, 16, static_cast<uint8_t>(96 + k % 2)}, 15);  // a resting pot that flickers isn't turning
    press(Button::B1); CHECK(r.app.model().page == "2/6");
    // a scene brings another copy of the engine: still the same page
    { auto g = r.e.lock(); r.e.store_scene(1); }
    r.t += 1000; r.app.tick(r.t);
    { auto g = r.e.lock(); r.e.cue_scene(0); r.e.cue_scene(1); }
    CHECK(r.app.model().page == "2/6");
  }
  {  // recording into a STREAM whose OFFSET is below zero stays inside its memory (make test checks that)
    HeapEngine h; auto& e = *h;
    { auto g = e.lock(); e.replace(0, 0, "stream"); auto* st = e.track(0).source(); auto a = std::make_shared<dsp::Sample>(); a->l.assign(8000, 0.1f); a->r = a->l; st->set_sample(a);
      st->set(params::param_index(st->spec(), "OFFSET"), 0.0f); st->action(3, true, 1); e.play(); }
    std::vector<float> l(dsp::kBlock), rr(dsp::kBlock), in(dsp::kBlock, 0.2f);
    for (int k = 0; k < 400; ++k) e.render(l.data(), rr.data(), in.data(), in.data(), dsp::kBlock);
    auto g = e.lock(); const auto took = e.track(0).source()->sample(); float peak = 0; for (float x : took->l) peak = std::max(peak, x); CHECK(peak > 0.15f);
  }
  {  // every animation of WAVETABLE and SWARM moves, stays in range, and stays smooth
    for (const char* id : {"wavetable", "swarm"}) {
      auto highs = [&](int mode) {
        auto d = dsp::make_device(id);
        const auto& sp = d->spec();
        const int mi = params::param_index(sp, "ANIMATE");
        d->set(mi, static_cast<float>(mode) / static_cast<float>(sp.params[mi].count - 1));
        for (const char* off : {"APX", "NOISE", "DETUNE"}) if (const int q = params::param_index(sp, off); q >= 0) d->set(q, 0);
        d->note_on(0, 0.9f);
        dsp::Ctx c; c.bpm = 120;
        std::array<float, dsp::kBlock> l{}, r{};
        dsp::OnePole hp; hp.set_hz(9000); double hi = 0, all = 0; bool ok = true;
        for (int k = 0; k < 8 * 44100 / dsp::kBlock; ++k) { l.fill(0); r.fill(0); d->process(l.data(), r.data(), dsp::kBlock, c); c.beat += dsp::kBlock * 2.0 / 44100; for (float x : l) { ok &= std::isfinite(x) && std::fabs(x) < 4; const float h = hp.hp(x); hi += static_cast<double>(h) * h; all += static_cast<double>(x) * x; } }
        CHECK(ok && all > 0);
        return hi / all;
      };
      const int n = params::find(id)->params[params::param_index(*params::find(id), "ANIMATE")].count;
      CHECK(n == 12);
      for (int m = 0; m < n; ++m) CHECK(highs(m) < 0.01);  // stepping about every sample would put a tenth of it above 9 kHz
    }
  }
  {  // the panel always sends whole messages: a lost byte is dropped, never guessed at
    int got = 0;
    midi::Parser p([&](const midi::Message&) { ++got; }, false);
    p.feed(std::vector<uint8_t>{0x90, 6, 127, 36, 90, 43, 90}); CHECK(got == 1);
  }
}

// EFFECTS: the ENCODER walks the chain while a pad's held, and no pad stays held after it's let go.
TEST(encoder_with_pad) {
  const Classic four;
  auto pos = [](Rig& r) { return r.app.pos(); };
  Rig r; r.app.guard(true); r.app.start(); r.send({0xB0, 16, 60}, 3000);
  r.send(down(Button::KnobFx), 1500); r.send(up(Button::KnobFx), 120); CHECK(r.app.view() == View::Effects); const int at = pos(r);
  const uint8_t pad = surface::kPadNotes[0];
  r.send({0x99, pad, 90}, 50); r.send({0xB0, 100, 1}, 100); CHECK(pos(r) == at);     // with the hit: a brush
  r.send({0xA9, pad, 60}, 400); r.send({0xB0, 100, 1}, 100); CHECK(pos(r) == at);    // one click on its own: still a brush
  r.send({0xA9, pad, 62}, 50); r.send({0xB0, 100, 1}, 100); CHECK(pos(r) == at + 1);  // and another: I mean it
  r.send({0xB0, 100, 1}, 100); CHECK(pos(r) == at + 2);
  r.send({0x99, pad, 4}, 50); r.send({0x89, pad, 0}, 1000);                            // a flutter on a held pad, then let go
  r.send({0xB0, 100, 127}, 100); CHECK(pos(r) == at + 1);                             // the first click counts again
  r.send({0x99, pad, 90}, 1500); r.send({0xB0, 100, 127}, 1200); CHECK(pos(r) == at);   // its release never came: silent, so not a hand
}

// ERASE + the button of what should go, and SHIFT + - for all of it back.
TEST(erase) {
  const Classic four;
  auto er = [](std::vector<uint8_t> v) { return join({down(Button::Erase), v, up(Button::Erase)}); };
  const auto undo = join({down(Button::Shift), tap(Button::Minus), up(Button::Shift)});
  auto fill = [](Rig& r) {
    auto g = r.e.lock(); r.e.replace(0, 0, "lattice"); auto& tr = r.e.track(0); tr.pattern = engine::Pattern{};
    auto& a = tr.pattern.rows[0][0]; a.on = true; a.note = 0; a.chord[0] = 2; a.shape = engine::kChordRec;
    tr.pattern.rows[0][4].on = true; tr.pattern.rows[0][4].note = 2; tr.pattern.set_lock(4, 0, 1, -1, 0.7f); tr.pattern.set_lock(4, 1, 0, -1, 0.7f);
    tr.mix.level_db = -12; tr.source()->set(0, 0.9f); r.e.toggle_bypass(0, 1);
  };
  auto n = [](Rig& r) { auto g = r.e.lock(); int k = 0; for (const auto& row : r.e.track(0).pattern.rows) for (const auto& s : row) k += s.on; return k; };
  auto id = [](Rig& r) { auto g = r.e.lock(); return std::string(r.e.track(0).source()->id()); };
  for (auto b : {Button::PadBank}) for (auto from : {Button::Sample, Button::Seq, Button::KnobFx, Button::Mute}) {
    Rig r; r.app.start(); fill(r); r.send(tap(from)); const auto view = r.app.view();
    r.send(er(tap(b)), 100);
    CHECK(id(r) == "empty" && n(r) == 0 && r.app.view() == view && r.app.track() == 0);
    { auto g = r.e.lock(); CHECK(r.e.track(0).mix.level_db == 0 && r.e.track(0).bypass[1] && !r.e.track(0).pattern.has_locks(4)); }
    r.send(undo);
    CHECK(id(r) == "lattice" && n(r) == 2);
    { auto g = r.e.lock(); CHECK(r.e.track(0).mix.level_db == -12 && !r.e.track(0).bypass[1] && r.e.track(0).pattern.has_locks(4) && r.e.track(0).source()->get(0) > 0.85f); }
    r.send(tap(Button::PadBank)); CHECK(r.app.track() == 1);  // on its own it still picks the track
  }
  { Rig r; r.app.start(); fill(r); r.send(er(tap(Button::Seq))); CHECK(n(r) == 0 && id(r) == "lattice"); r.send(undo); CHECK(n(r) == 2); }
  { Rig r; r.app.start(); fill(r); r.send(er(tap(Button::KnobFx))); { auto g = r.e.lock(); const auto& tr = r.e.track(0); CHECK(tr.bypass[1] && tr.pattern.find_lock(4, 0, 1, -1) && !tr.pattern.find_lock(4, 1, 0, -1)); } CHECK(n(r) == 2 && r.app.view() == View::Sound); r.send(undo); { auto g = r.e.lock(); CHECK(!r.e.track(0).bypass[1] && r.e.track(0).pattern.find_lock(4, 1, 0, -1)); } }
  { Rig r; r.app.start(); fill(r); r.send(er(tap(Button::Mute))); { auto g = r.e.lock(); CHECK(r.e.track(0).mix.level_db == 0); } r.send(undo); { auto g = r.e.lock(); CHECK(r.e.track(0).mix.level_db == -12); } }
  {  // a pad's own note comes out, and the rest of its chord stays
    Rig r; r.app.start(); fill(r); r.send(er(pad(3))); { auto g = r.e.lock(); const auto& a = r.e.track(0).pattern.rows[0][0]; CHECK(a.on && a.note == 0 && a.chord[0] == engine::kNoNote); } CHECK(n(r) == 1);
    r.send(undo); CHECK(n(r) == 2); { auto g = r.e.lock(); CHECK(r.e.track(0).pattern.rows[0][0].chord[0] == 2); }
    r.send(down(Button::Erase)); CHECK(r.app.model().overlay.rfind("ERASE", 0) == 0 && r.app.model().overlay.find("PAD BANK") != std::string::npos); r.send(up(Button::Erase)); CHECK(r.app.model().overlay.rfind("ERASE", 0) != 0);
  }
}

// Every button does something, or says why not, wherever I am; and there's always a way out.
TEST(button_pass) {
  using V = std::function<void(Rig&)>;
  const std::string old_root = std::getenv("MAGPIE_ROOT") ? std::getenv("MAGPIE_ROOT") : "";
  setenv("MAGPIE_ROOT", "/tmp/magpie-buttons", 1);
  std::filesystem::remove_all("/tmp/magpie-buttons"); std::filesystem::create_directories(files::projects_dir()); std::filesystem::create_directories(files::samples_dir());
  auto sh = [](Button b) { return join({down(Button::Shift), tap(b), up(Button::Shift)}); };
  const std::vector<V> places = {[](Rig&) {}, [&](Rig& r) { r.send(tap(Button::KnobFx)); }, [&](Rig& r) { r.send(tap(Button::PadFx)); }, [&](Rig& r) { r.send(sh(Button::PadFx)); }, [&](Rig& r) { r.send(tap(Button::Seq)); }, [&](Rig& r) { r.send(sh(Button::Seq)); }, [&](Rig& r) { r.send(scenes()); },
    [&](Rig& r) { r.send(tap(Button::Mute)); }, [&](Rig& r) { r.send(tap(Button::SampleRecord)); }, [&](Rig& r) { r.send(tap(Button::SampleSelect)); }, [&](Rig& r) { r.send(tap(Button::B3)); }, [&](Rig& r) { r.send(sh(Button::B3)); }, [&](Rig& r) { r.send(sh(Button::EncoderPush)); }, [&](Rig& r) { r.send(sh(Button::TapTempo)); },
    [&](Rig& r) { r.send(sh(Button::EncoderPush)); r.send(tap(Button::EncoderPush)); }};  // the last is HELP
  for (size_t i = 0; i < places.size(); ++i) {
    Rig r; r.app.start(); places[i](r);
    r.send(down(Button::Shift)); r.send(down(Button::Stop), 10);
    for (int k = 0; k < 30 && !r.app.quit_requested(); ++k) { r.t += 50; r.app.tick(r.t); }
    CHECK(r.app.quit_requested());  // held, SHIFT + STOP leaves from anywhere, HELP and lists too
    Rig q; q.app.start(); places[i](q);
    q.send(sh(Button::Stop)); for (int k = 0; k < 30; ++k) { q.t += 50; q.app.tick(q.t); }
    CHECK(!q.app.quit_requested());  // a tap of it doesn't
    if (i + 1 == places.size()) continue;
    Rig s; s.app.start(); places[i](s); s.t += 5000; s.app.tick(s.t);
    s.send(tap(Button::Stop)); CHECK(s.app.overlay() == "ALL SOUND OFF");
    s.t += 5000; s.app.tick(s.t); s.send(tap(Button::TapTempo)); CHECK(!s.app.overlay().empty());
  }
  {  // SHIFT + B2 leaves mapping on, so one hand can do it; B2 ends it, and so does leaving the screen
    Rig r; r.app.start(); r.send(tap(Button::KnobFx)); r.send(sh(Button::B2));
    auto mapped = [&] { int n = 0; for (const auto& m : r.e.track(0).mods) for (const auto& tg : m.targets) n += tg.pos >= 0; return n; };
    CHECK(r.app.overlay().find("MAP STAYS ON") == 0);
    for (int v : {40, 60, 90}) r.send({0xB0, 16, static_cast<uint8_t>(v)});
    CHECK(mapped() == 1);
    r.send(tap(Button::B2)); CHECK(r.app.overlay() == "MAP OFF");
    for (int v : {90, 60, 30}) r.send({0xB0, 17, static_cast<uint8_t>(v)});
    CHECK(mapped() == 1);
    r.send(sh(Button::B2)); r.send(tap(Button::Sample)); r.send(tap(Button::KnobFx)); for (int v : {90, 60, 30}) r.send({0xB0, 18, static_cast<uint8_t>(v)});
    CHECK(mapped() == 1);
  }
  {  // BROWSE keeps its list when the track changes, and its own button closes it
    Rig r; r.app.start(); r.send(tap(Button::SampleSelect));
    r.send(tap(Button::PadBank)); CHECK(r.app.view() == View::Browser); CHECK(!r.app.model().items.empty());
    r.send(tap(Button::SampleSelect)); CHECK(r.app.view() == View::Sound); CHECK(r.app.model().vis != screen::Model::Vis::List);
  }
  {  // the button that opened a page of settings closes it
    Rig r; r.app.start(); r.send(sh(Button::TapTempo)); CHECK(r.app.model().view == "METRONOME"); r.send(sh(Button::TapTempo)); CHECK(r.app.model().view == "SOUND");
  }
  {  // 16 LEVELS moves a loop, and puts it back
    for (const char* id : {"looper", "stream"}) {
      Rig r; r.app.start(); { auto g = r.e.lock(); r.e.replace(0, 0, id); }
      auto* s = r.e.track(0).source();
      const int sp = params::param_index(s->spec(), "SPEED"), lv = params::param_index(s->spec(), "LEVEL");
      r.send(tap(Button::Levels16));
      r.send(pad(1)); CHECK(std::fabs(s->value(sp) - 0.5f) < 0.01f);
      r.send(pad(8)); CHECK(std::fabs(s->value(sp) - 1.0f) < 0.01f);
      r.send(pad(15)); CHECK(std::fabs(s->value(sp) - 2.0f) < 0.02f);
      r.send(sh(Button::Levels16)); r.send(pad(8)); CHECK(std::fabs(s->value(lv) + 6.02f) < 0.1f);
      r.send(tap(Button::Levels16));
      CHECK(std::fabs(s->value(sp) - 1.0f) < 0.01f); CHECK(std::fabs(s->value(lv)) < 0.01f);
    }
  }
  {  // leaving keeps what I was doing, and the time before that; looking around keeps nothing
    namespace fs = std::filesystem;
    const fs::path dir = files::projects_dir();
    fs::remove_all(dir / "LAST-SESSION"); fs::remove_all(dir / "LAST-SESSION-2");
    { Rig r; r.app.start(); r.send(tap(Button::Seq)); r.app.shutdown(); }
    CHECK(!fs::exists(dir / "LAST-SESSION"));
    { Rig r; r.app.start(); r.send(pad(1)); { auto g = r.e.lock(); r.e.set_bpm(99); } r.app.shutdown(); }
    CHECK(fs::exists(dir / "LAST-SESSION")); CHECK(!fs::exists(dir / "LAST-SESSION-2"));
    { Rig r; r.app.start(); r.send(pad(1)); { auto g = r.e.lock(); r.e.set_bpm(140); } r.app.shutdown(); }
    CHECK(fs::exists(dir / "LAST-SESSION-2"));
    engine::Engine e; std::string err;
    CHECK(files::load_project(e, "LAST-SESSION", &err)); CHECK(std::fabs(e.bpm() - 140) < 0.1f);
    CHECK(files::load_project(e, "LAST-SESSION-2", &err)); CHECK(std::fabs(e.bpm() - 99) < 0.1f);
    fs::remove_all(dir / "LAST-SESSION"); fs::remove_all(dir / "LAST-SESSION-2");
  }
  {  // the example files, as the browser plays them: each loads, and the synths sound
    int n = 0;
    for (const auto& f : std::filesystem::directory_iterator("modules")) {
      std::ifstream in(f.path()); std::stringstream text; text << in.rdbuf();
      Rig r; r.app.start();
      const std::string name = f.path().filename().string(), said = r.app.try_module(name, text.str());
      CHECK(said.empty()); if (!said.empty()) std::printf("%s: %s\n", name.c_str(), said.c_str());
      ++n;
      if (!name.ends_with(".syn") || text.str().find("\nfrom ") != std::string::npos || text.str().rfind("from ", 0) == 0) continue;
      auto* s = r.e.track(0).source();
      CHECK(s->id() == name);
      if (s->id() == name) { s->note_on(12, 1); CHECK(rms_of(*s, 100, dsp::Ctx{}) > 0.003f); }
    }
    CHECK(n >= 7);
    int shown = 0;  // and every whole file printed in the docs, so nobody copies one that doesn't work
    for (const char* doc : {"../docs/13-modules.md", "../docs/14-tutorial-synth.md", "../docs/15-tutorial-effect.md"}) {
      std::ifstream in(doc);
      std::string row, kind, text;
      while (std::getline(in, row)) {
        if (kind.empty() && (row == "```syn" || row == "```efx")) { kind = row.substr(3); text.clear(); continue; }
        if (kind.empty()) continue;
        if (row != "```") { text += row + "\n"; continue; }
        Rig r; r.app.start();
        const std::string said = r.app.try_module("doc." + kind, text);
        CHECK(said.empty()); if (!said.empty()) std::printf("%s: %s\n%s", doc, said.c_str(), text.c_str());
        kind.clear(); ++shown;
      }
    }
    CHECK(shown >= 14);
    Rig r; r.app.start();
    CHECK(r.app.try_module("bad.syn", "out = saw(nope)\n").rfind("1", 0) == 0);
  }
  if (old_root.empty()) unsetenv("MAGPIE_ROOT"); else setenv("MAGPIE_ROOT", old_root.c_str(), 1);
}

// Reported by people using it: clicks at a low load, pads that stick or don't play, naming, one part of a song,
// getting to a scene, PERFORM on effects that are off, and a list whose last line was hidden.
TEST(reported) {
  const Classic four;
  using V = screen::Model::Vis;
  const auto turn = [](Rig& r, int by) { for (int k = 0; k < std::abs(by); ++k) r.send({0xB0, 100, static_cast<uint8_t>(by > 0 ? 1 : 127)}, 60); };
  const auto on = [](int p, int vel) { return std::vector<uint8_t>{0x99, surface::kPadNotes[static_cast<size_t>(p - 1)], static_cast<uint8_t>(vel)}; };
  const auto off = [](int p) { return std::vector<uint8_t>{0x89, surface::kPadNotes[static_cast<size_t>(p - 1)], 0}; };
  const auto lean = [](int p, int v) { return std::vector<uint8_t>{0xA9, surface::kPadNotes[static_cast<size_t>(p - 1)], static_cast<uint8_t>(v)}; };
  const auto peak_of = [](engine::Engine& e, double s) { float pk = 0; std::array<float, dsp::kBlock> l{}, rr{}; for (int k = 0; k < static_cast<int>(s * 44100 / dsp::kBlock); ++k) { e.render(l.data(), rr.data(), nullptr, nullptr, dsp::kBlock); for (float x : l) pk = std::max(pk, std::fabs(x)); } return pk; };
  const auto run = [&](engine::Engine& e, double secs) { peak_of(e, secs); };
  std::filesystem::remove_all(files::projects_dir()); std::filesystem::remove_all(files::presets_dir());
  {  // the screen holds the lock: a short hold is waited for, and a long one fades out and in instead of cutting
    engine::Engine e; four_sounds(e);
    { auto g = e.lock(); e.replace(0, 0, "lattice"); e.note_on(0, 0, 1); }
    std::vector<float> out; std::array<float, dsp::kBlock> l{}, rr{};
    auto go = [&](int n) { for (int k = 0; k < n; ++k) { e.render(l.data(), rr.data(), nullptr, nullptr, dsp::kBlock); out.insert(out.end(), l.begin(), l.end()); } };
    go(200);
    auto hold = [&](int us) { std::atomic<bool> has{false}; std::thread th([&] { auto g = e.lock(); has = true; std::this_thread::sleep_for(std::chrono::microseconds(us)); }); while (!has) std::this_thread::yield(); go(1); th.join(); };
    hold(1500); CHECK(e.late() == 0);
    hold(25000); CHECK(e.late() == 1);
    go(20);
    float jump = 0, usual = 0; for (size_t i = 1; i < out.size(); ++i) { const float d = std::fabs(out[i] - out[i - 1]); (i < 200u * dsp::kBlock ? usual : jump) = std::max(i < 200u * dsp::kBlock ? usual : jump, d); }
    CHECK(jump < usual * 1.5f + 0.02f);
  }
  {  // a held note keeps its voice while there are others, and every one of them ends
    for (const char* id : {"lattice", "wavetable", "swarm", "sampler"}) {
      engine::Engine e; auto g = e.lock(); e.replace(0, 0, id); auto* s = e.track(0).source(); if (const int k = params::param_index(s->spec(), "RELEASE"); k >= 0) s->set(k, 0); if (const int k = params::param_index(s->spec(), "VOICES"); k >= 0) s->set(k, 1);
      const int base = std::string_view(id) == "sampler" ? 60 : 0;
      e.note_on(0, base, 1); g.unlock();
      for (int k = 1; k < 24; ++k) { { auto g2 = e.lock(); e.note_on(0, base + 1 + k % 5, 0.8f); } peak_of(e, 0.02); { auto g2 = e.lock(); e.note_off(0, base + 1 + k % 5); } peak_of(e, 0.25); }
      g.lock(); s->pressure(base, 0.7f); g.unlock(); peak_of(e, 0.5); g.lock(); float press = -1; if (std::string_view(id) != "sampler") { (void)s->touch_live(&press); CHECK(press > 0.6f); }
      e.note_off(0, base); g.unlock(); peak_of(e, 6);
      CHECK(peak_of(e, 0.2) < 1e-3f);
    }
  }
  for (const bool arp_first : {false, true}) {  // the arp comes or goes under a held pad, as a scene can make it: nothing's left sounding
    Rig r; r.app.start();
    { auto g = r.e.lock(); r.e.replace(0, 0, "lattice"); auto* s = r.e.track(0).source(); s->set(params::param_index(s->spec(), "RELEASE"), 0); r.e.track(0).arp.on = arp_first; }
    r.send(on(3, 100), 50); peak_of(r.e, 0.2);
    { auto g = r.e.lock(); r.e.track(0).arp.on = !arp_first; }
    r.send(off(3), 100);
    { auto g = r.e.lock(); CHECK(!r.e.track(0).arp.busy()); }
    peak_of(r.e, 4); CHECK(peak_of(r.e, 0.3) < 1e-3f);
  }
  {  // a soft hit just after a turn: with a finger behind it, it plays. Shaken, it doesn't
    Rig r; r.app.guard(true); r.app.start();
    { auto g = r.e.lock(); r.e.replace(0, 0, "lattice"); }
    r.send({0xB0, 16, 60}, 1000); r.send({0xB0, 16, 62}, 20);
    r.send(on(2, 20), 30); r.send(off(2), 20); CHECK(peak_of(r.e, 0.1) < 1e-4f);
    r.send(on(2, 20), 40); r.send(lean(2, 40), 15); CHECK(peak_of(r.e, 0.2) > 0.01f); r.send(off(2), 100);
    r.send({0xB0, 16, 64}, 20); r.send(on(5, 40), 450); peak_of(r.e, 3); r.send(off(5), 100);
    r.send(on(4, 90), 500); r.send(on(4, 90), 500);  // its release never came
    r.send(off(4), 200); { auto g = r.e.lock(); auto* s = r.e.track(0).source(); CHECK(s->touch_live(nullptr) < 0); }
  }
  {  // a track that's muted says so
    Rig r; r.app.start(); { auto g = r.e.lock(); r.e.track(0).mix.mute = true; } r.send(on(1, 100)); CHECK(r.app.overlay().find("TRACK 1 IS MUTED") == 0); r.send(off(1), 50);
  }
  {  // PERFORM: an effect that's off comes in while it's held, wherever the pad comes up, and then it's gone
    Rig r; r.app.start();
    { auto g = r.e.lock(); for (int t = 0; t < 4; ++t) for (size_t p = 1; p < r.e.track(t).lane.size(); ++p) r.e.track(t).bypass[p] = true; }
    peak_of(r.e, 0.05);
    r.send(tap(Button::PadFx)); r.send(tap(Button::Sample)); r.send(tap(Button::PadFx));
    auto m = r.app.model(); CHECK(m.flags.size() == 12 && m.flags[3] == 1);
    { auto g = r.e.lock(); CHECK(r.e.macro_works(3) == 1); }
    const auto play = [&](bool held) { engine::Engine& e = r.e; if (held) r.send(on(4, 120), 50); { auto g = e.lock(); e.note_on(0, 0, 1); } std::vector<float> out; std::array<float, dsp::kBlock> l{}, rr{}; for (int k = 0; k < 60; ++k) { e.render(l.data(), rr.data(), nullptr, nullptr, dsp::kBlock); out.insert(out.end(), l.begin(), l.end()); } if (held) { r.send(tap(Button::Sample), 50); r.send(off(4), 50); r.send(tap(Button::PadFx), 50); } peak_of(e, 9); return out; };
    const auto a = play(false), b = play(true), c = play(false);
    float with = 0, after = 0; for (size_t i = 0; i < a.size(); ++i) { with += std::fabs(a[i] - b[i]); after += std::fabs(a[i] - c[i]); }
    CHECK(with > 20 && after < with * 0.2f);
    { auto g = r.e.lock(); CHECK(r.e.macros()[3].value == 0); for (const auto& x : r.e.track(0).lent) CHECK(!x.d); CHECK(r.e.track(0).bypass[3]); }
    { auto g = r.e.lock(); r.e.track(0).lane.erase(r.e.track(0).lane.begin() + 1); r.e.track(0).bypass.erase(r.e.track(0).bypass.begin() + 1); CHECK(r.e.macro_works(0) == 1); }  // gone from the chain: the set's own comes in instead
    r.send(tap(Button::PadFx)); r.send(tap(Button::PadFx)); m = r.app.model(); if (m.view == "PERFORM") CHECK(r.app.pad_lights()[0].tier == 1 && r.app.pad_lights()[3].tier == 1);
  }
  {  // PAD BANK from the steps to an empty track: its sound comes first. To one with a sound: its steps
    Rig r; r.app.start(); { auto g = r.e.lock(); r.e.replace(1, 0, "empty"); }
    r.send(tap(Button::Seq)); r.send(tap(Button::PadBank)); CHECK(r.app.track() == 1 && r.app.view() == View::Sound);
    r.send(tap(Button::Seq)); r.send(tap(Button::PadBank)); CHECK(r.app.track() == 2 && r.app.view() == View::Step);
  }
  for (const Button from : {Button::Seq, Button::KnobFx, Button::PadFx, Button::Mute, Button::SampleRecord}) for (const bool with_pad : {false, true}) {  // from every screen, both ways of picking a track
    Rig r; r.app.start(); { auto g = r.e.lock(); r.e.replace(1, 0, "empty"); }
    const auto bank = with_pad ? join({down(Button::PadBank), pad(2), up(Button::PadBank)}) : tap(Button::PadBank);
    r.send(tap(from)); const View was = r.app.view(); r.send(bank);
    CHECK(r.app.track() == 1 && r.app.view() == (from == Button::SampleRecord ? View::Record : View::Sound));
    r.send(tap(Button::Sample)); { auto g = r.e.lock(); r.e.replace(1, 0, "lattice"); } r.send(join({down(Button::PadBank), pad(1), up(Button::PadBank)}));
    r.send(tap(from)); r.send(bank); CHECK(r.app.track() == 1 && r.app.view() == was);  // one with a sound: I stay where I was
  }
  {  // an engine picked from the effects, or from the steps: its sound
    Rig r; r.app.start(); { auto g = r.e.lock(); r.e.replace(0, 0, "lattice"); }
    r.send(tap(Button::KnobFx)); turn(r, -8); CHECK(r.app.pos() == 0); r.send(tap(Button::EncoderPush)); CHECK(r.app.model().vis == V::List);
    for (int k = 0; k < 60 && r.app.model().items[static_cast<size_t>(r.app.model().index)] != "SWARM"; ++k) turn(r, 1);
    r.send(tap(Button::EncoderPush)); CHECK(r.app.view() == View::Sound); { auto g = r.e.lock(); CHECK(r.e.track(0).source()->id() == "swarm"); }
    { auto g = r.e.lock(); r.e.replace(1, 0, "empty"); r.e.replace(1, 0, "empty"); } r.send(tap(Button::PadBank)); r.send(tap(Button::Seq)); r.send(tap(Button::B3)); CHECK(r.app.model().vis == V::List);
    for (int k = 0; k < 60 && r.app.model().items[static_cast<size_t>(r.app.model().index)] != "LATTICE"; ++k) turn(r, 1);
    r.send(tap(Button::EncoderPush)); CHECK(r.app.view() == View::Sound && r.app.track() == 1);
  }
  {  // a sample picked from the steps: then it's the sound I'm on
    std::filesystem::create_directories(files::samples_dir()); std::string err; std::vector<float> w(8000); for (size_t i = 0; i < w.size(); ++i) w[i] = std::sin(static_cast<float>(i) * 0.05f); files::save_wav(files::samples_dir() + "/AAA.wav", w, w, &err);
    Rig r; r.app.start(); { auto g = r.e.lock(); r.e.replace(0, 0, "sampler"); }
    for (const Button from : {Button::Seq, Button::KnobFx, Button::Mute, Button::PadFx}) { r.send(tap(Button::Sample)); r.send(tap(from)); r.send(tap(Button::SampleSelect)); CHECK(r.app.model().vis == V::List); r.send(tap(Button::EncoderPush)); CHECK(r.app.view() == View::Sound && r.app.model().vis != V::List); }
  }
  {  // SEQ held: a pad or the ENCODER goes to a scene from anywhere, and a tap is still STEPS
    Rig r; r.app.guard(true); r.app.start();
    { auto g = r.e.lock(); r.e.store_scene(1); r.e.store_scene(4); r.e.recall_scene(0); }
    r.send(down(Button::Mute), 500); r.send(up(Button::Mute), 80); r.send(down(Button::Seq), 1000); r.app.tick(r.t += 300);
    auto m = r.app.model(); CHECK(m.view == "GO TO A SCENE" && m.vis == V::Scenes && r.app.pad_lights()[1].tier == 1 && r.app.pad_lights()[2].tier == 0);
    r.send(on(5, 100), 50); { auto g = r.e.lock(); CHECK(r.e.playing_scene() == 4); } r.send(off(5), 80);
    turn(r, 1); { auto g = r.e.lock(); CHECK(r.e.playing_scene() == 0); } turn(r, -1); { auto g = r.e.lock(); CHECK(r.e.playing_scene() == 4); }
    r.send(on(3, 100), 300); { auto g = r.e.lock(); CHECK(!r.e.scene_stored(2) && r.e.playing_scene() == 4); } r.send(off(3), 80);  // empty: nothing's kept by accident
    r.send(up(Button::Seq), 100); CHECK(r.app.view() == View::Mix && r.app.model().view == "MIX");
    r.send(down(Button::Seq), 500); r.send(up(Button::Seq), 80); CHECK(r.app.view() == View::Step);
  }
  {  // SEQ + SAMPLE and SEQ + KNOB FX: the steps, with that under the knobs, from anywhere
    Rig r; r.app.guard(true); r.app.start(); { auto g = r.e.lock(); r.e.replace(0, 0, "lattice"); for (size_t p = 1; p < r.e.track(0).lane.size(); ++p) r.e.track(0).bypass[p] = p != 1 && p != 4; }
    const auto with = [&](Button b) { r.send(down(Button::Seq), 1500); r.send(down(b), 120); r.app.tick(r.t += 400); const auto held = r.app.model(); CHECK(held.view == "ALL STEPS"); r.send(up(b), 80); r.send(up(Button::Seq), 80); };
    with(Button::KnobFx); auto m = r.app.model(); CHECK(m.view == "ALL STEPS" && m.device == "GRAINS" && m.b[1] == "GRAINS" && m.b_on == 1);
    with(Button::KnobFx); CHECK(r.app.model().device == "ECHO"); with(Button::KnobFx); CHECK(r.app.model().device == "GRAINS");
    with(Button::Sample); CHECK(r.app.model().device == "LATTICE" && r.app.view() == View::Step);
    r.send(down(Button::Mute), 1500); r.send(up(Button::Mute), 80); CHECK(r.app.view() == View::Mix); with(Button::Sample); CHECK(r.app.view() == View::Step);
    r.send(down(Button::Sample), 1500); r.send(up(Button::Sample), 80); CHECK(r.app.view() == View::Sound); r.send(down(Button::KnobFx), 500); r.send(up(Button::KnobFx), 80); CHECK(r.app.view() == View::Effects);  // on their own they do what they did
  }
  {  // the song: parts to see and change, one going round, from any of them, and how long is left
    Rig r; r.app.start();
    { auto g = r.e.lock(); r.e.set_bpm(120); r.e.store_scene(0); r.e.store_scene(1); r.e.store_scene(2); }
    r.send(scenes()); r.send(tap(Button::B2)); auto m = r.app.model(); CHECK(m.view == "SONG" && m.vis == V::Song && m.b[2] == "ADD");
    r.send({0xB0, 16, 0}); r.send({0xB0, 16, 30});  // K1: two bars or so
    for (int p : {1, 2, 3}) r.send(pad(p));
    { auto g = r.e.lock(); CHECK(r.e.song.size() == 3); for (auto& x : r.e.song) x.bars = 2; CHECK(std::fabs(r.e.song_seconds(false) - 12) < 0.01f); }
    turn(r, -2); m = r.app.model(); CHECK(m.index == 1 && m.b[2] == "REMOVE");
    r.send(join({down(Button::Shift), tap(Button::B2), up(Button::Shift)}));  // LOOP PART, stopped: PLAY goes round part 2
    r.send(tap(Button::Play)); { auto g = r.e.lock(); CHECK(r.e.playing() && r.e.song_pos() == 1 && r.e.playing_scene() == 1); }
    run(r.e, 9); { auto g = r.e.lock(); CHECK(r.e.playing() && r.e.song_pos() == 1); }
    CHECK(r.app.model().visual_big.find("GOES ROUND") != std::string::npos);
    turn(r, 1); r.send(tap(Button::EncoderPush)); run(r.e, 2.2); { auto g = r.e.lock(); CHECK(r.e.song_pos() == 2); }  // another part, from the next bar
    r.send(join({down(Button::Shift), tap(Button::B2), up(Button::Shift)})); { auto g = r.e.lock(); CHECK(!r.e.song_loop); }  // on it goes, to the end
    { auto g = r.e.lock(); const float left = r.e.song_seconds(true); CHECK(left > 0 && left <= 4.01f); }
    r.send(tap(Button::Sample)); CHECK(r.app.model().right.rfind("−0:0", 0) == 0);
    run(r.e, 5); { auto g = r.e.lock(); CHECK(!r.e.playing()); }
    r.send(tap(Button::Play)); { auto g = r.e.lock(); CHECK(r.e.song_pos() == 0 && r.e.song_on); }
    r.send(scenes()); r.send(pad(3)); { auto g = r.e.lock(); CHECK(!r.e.song_on); } CHECK(r.app.overlay().find("THE SONG WAITS") != std::string::npos);  // a scene I ask for wins
    run(r.e, 14); { auto g = r.e.lock(); CHECK(r.e.playing() && r.e.playing_scene() == 2 && r.e.song.size() == 3); }
    r.send(tap(Button::Stop)); r.send(tap(Button::B2)); { auto g = r.e.lock(); CHECK(r.e.song_on); }
    turn(r, -3); r.send(tap(Button::B3)); { auto g = r.e.lock(); CHECK(r.e.song.size() == 2 && r.e.song[0].scene == 1); }
    r.send(tap(Button::EncoderPush)); { auto g = r.e.lock(); CHECK(r.e.playing() && r.e.song_pos() == 0); } r.send(tap(Button::Stop));
    r.send(join({down(Button::Erase), tap(Button::B3), up(Button::Erase)})); { auto g = r.e.lock(); CHECK(r.e.song.empty() && !r.e.song_on); }
    r.send(tap(Button::B1)); CHECK(r.app.model().view == "SCENES"); turn(r, 3); m = r.app.model(); CHECK(m.acts_wide.find("PUSH OR PAD") == 0);
  }
  {  // STEPS: three tabs that say what the knobs change, and the pads follow what's playing until I'm busy
    Rig r; r.app.start(); { auto g = r.e.lock(); r.e.replace(0, 0, "lattice"); r.e.set_bpm(120); r.e.track(0).pattern = engine::Pattern{}; r.e.track(0).pattern.length = 32; r.e.track(0).bypass[4] = false; }
    r.send(tap(Button::Seq)); auto m = r.app.model(); CHECK(m.view == "ALL STEPS" && m.device == "LATTICE" && m.b[0] == "NOTE" && m.b[1] == "SOUND" && m.b[2] == "VALUES" && m.b_on == 1);
    r.send(tap(Button::B1)); m = r.app.model(); CHECK(m.view == "ALL STEPS" && m.b_on == 0 && m.page == "1/3" && m.rows[0][0].label == "NOTE"); r.send(tap(Button::B1)); CHECK(r.app.model().page == "2/3");
    r.send(tap(Button::B3)); CHECK(r.app.model().b_on == 2); r.send(tap(Button::B2)); CHECK(r.app.model().b_on == 1);
    std::string seen; for (int k = 0; k < 12; ++k) { r.send(tap(Button::B2)); seen += r.app.model().device + " "; } CHECK(seen.find("ECHO") != std::string::npos && seen.find("DRIVE") == std::string::npos && seen.rfind("LATTICE") > seen.find("ECHO"));
    const auto play = [&](double s) { for (int k = 0; k < static_cast<int>(s * 20); ++k) { peak_of(r.e, 0.05); r.app.tick(r.t += 50); } };
    r.send(tap(Button::Play)); play(2.3); m = r.app.model(); CHECK(m.right == "17-32");  // two seconds a page at 120
    play(2.0); CHECK(r.app.model().right == "1-16");
    r.send(tap(Button::Plus)); CHECK(r.app.model().right == "17-32 STAY"); play(2.0); CHECK(r.app.model().right == "17-32 STAY");  // I went there: it waits
    r.send(pad(3)); { auto g = r.e.lock(); CHECK(r.e.track(0).pattern.rows[0][18].on); }
    play(3.9); m = r.app.model(); CHECK(m.right.find("STAY") != std::string::npos); play(4.3); CHECK(r.app.model().right.find("STAY") == std::string::npos);
    std::string was = r.app.model().right; for (int k = 0; k < 90 && r.app.model().right == was; ++k) play(0.05);  // the page has just turned
    const int before = was[1] == '7' ? 16 : 0; r.send(pad(9), 40); { auto g = r.e.lock(); CHECK(r.e.track(0).pattern.rows[0][static_cast<size_t>(before + 8)].on); }  // aimed at the one before
    const auto page = [&](Rig& q) {  // MENU, SETTINGS, TEXT AND TOUCH
      q.send(join({down(Button::Shift), tap(Button::EncoderPush), up(Button::Shift)}));
      for (int k = 0; k < 9; ++k) { const auto x = q.app.model(); if (x.items[static_cast<size_t>(x.index)] == "SETTINGS") break; turn(q, 1); }
      q.send(tap(Button::EncoderPush)); q.send(tap(Button::EncoderPush)); CHECK(q.app.model().view == "TEXT AND TOUCH"); };
    page(r); for (int k = 0; k < 12; ++k) { m = r.app.model(); if (m.items[static_cast<size_t>(m.index)] == "STEPS FOLLOW") break; turn(r, 1); }
    CHECK(m.items[static_cast<size_t>(m.index)] == "STEPS FOLLOW" && m.notes[static_cast<size_t>(m.index)] == "AFTER 4 S");
    r.send(tap(Button::B2)); r.send(tap(Button::B2)); CHECK(r.app.model().notes[static_cast<size_t>(m.index)] == "ALWAYS"); r.send(tap(Button::B1));  // ALWAYS: a touch doesn't hold it
    r.send(pad(1)); int pages = 0; was = r.app.model().right; for (int k = 0; k < 90; ++k) { play(0.05); const auto at = r.app.model().right; CHECK(at.find("STAY") == std::string::npos); pages += at != was; was = at; } CHECK(pages >= 2);
    page(r); turn(r, static_cast<int>(m.index)); r.send(tap(Button::B2)); CHECK(r.app.model().notes[static_cast<size_t>(m.index)] == "OFF"); r.send(tap(Button::B1));
    was = r.app.model().right; play(9); CHECK(r.app.model().right == was);
    { Rig again; again.app.start(); page(again); CHECK(again.app.model().notes[static_cast<size_t>(m.index)] == "OFF"); }  // and it's kept
    page(r); turn(r, static_cast<int>(m.index)); for (int k = 0; k < 3; ++k) r.send(tap(Button::B3)); r.send(tap(Button::B1));
  }
  {  // GEN has tabs too; SCENES shows where the ENCODER is and what's next; SEQ held is only the scenes
    for (const char* id : {"lattice", "strike"}) {
      Rig r; r.app.start(); { auto g = r.e.lock(); r.e.replace(0, 0, id); } const bool drums = std::string_view(id) == "strike";
      r.send(tap(Button::Seq)); r.send(join({down(Button::Shift), tap(Button::B3), up(Button::Shift)}));
      std::string seen; const auto at = [&] { const auto m = r.app.model(); return m.page.substr(0, 1) + "NFX"[m.b_on]; };
      seen = at(); for (const Button b : {Button::B1, Button::B1, Button::B2, Button::B2, Button::B2, Button::B1}) { r.send(tap(b)); seen += " " + at(); }
      CHECK(seen == (drums ? "1N 1N 1N 2F 3F 2F 1N" : "1N 2N 1N 3F 4F 3F 1N"));
      std::string turned; for (int k = 0; k < 4; ++k) { turn(r, 1); turned += at() + " "; } CHECK(turned == (drums ? "2F 3F 3F 3F " : "2N 3F 4F 4F "));
    }
    Rig r; r.app.start(); { auto g = r.e.lock(); r.e.store_scene(1); r.e.recall_scene(0); }
    r.send(scenes()); auto lit = [&](int cell) { auto c = std::make_unique<display::Canvas>(); auto m = r.app.model(); m.overlay.clear(); screen::render(*c, m); const int cw = (display::kWidth - 20 - 9) / 4; const int x = 10 + (cell % 4) * (cw + 3) + 1, y = 44 + (3 - cell / 4) * 21 + 1; const bool was = palette::dark; palette::dark = false; screen::render(*c, m); palette::dark = was; bool solid = true; for (int k = 20; k < 25; ++k) solid &= (c->data()[y * display::kWidth + x + k] & 0xFF) < 0x40; return solid; };  // solid, not dots
    CHECK(!lit(5)); { int was = -1; for (int k = 0; k < 6; ++k) { was = r.app.model().index; if (was == 5) break; turn(r, 1); } CHECK(was == 5); } CHECK(lit(5) && !lit(6) && !lit(1));
    r.send(tap(Button::Play)); r.send(pad(2)); CHECK(r.app.model().states[1] == 3);
    r.send(down(Button::Seq), 1000); r.app.tick(r.t += 300); const auto m = r.app.model(); CHECK(m.view == "GO TO A SCENE" && m.rows[0][0].label.empty()); r.send(up(Button::Seq), 500);
  }
  {  // names, on the unit: a new one, one that's taken, and changing it later
    Rig r; r.app.start();
    r.send(tap(Button::Sample)); r.send(join({down(Button::Shift), pad(16), up(Button::Shift)})); CHECK(r.app.model().vis == V::List);
    r.send(tap(Button::EncoderPush)); auto m = r.app.model(); CHECK(m.vis == V::Name && m.items[0] == "PROJECT-1");
    r.send(join({down(Button::Shift), tap(Button::EncoderPush), up(Button::Shift)})); r.send(tap(Button::B1)); CHECK(r.app.view() == View::Sound && r.app.model().view == "SOUND");  // the MENU on the way: back to a real screen
    r.send(join({down(Button::Shift), pad(16), up(Button::Shift)})); r.send(tap(Button::EncoderPush));
    turn(r, 2); r.send(tap(Button::EncoderPush)); turn(r, 1); m = r.app.model(); CHECK(m.items[0] == "BA" && m.index == 1);  // the first turn starts over
    r.send(tap(Button::EncoderPush)); turn(r, -2); r.send(tap(Button::B2)); CHECK(r.app.model().items[0] == "BA");
    r.send(tap(Button::B3)); CHECK(r.app.overlay() == "SAVED BA" && std::filesystem::exists(files::projects_dir() + "/BA/project.txt") && r.app.view() == View::Sound);
    const auto project = join({down(Button::Shift), pad(16), up(Button::Shift)});
    r.send(project); turn(r, 1); r.send(tap(Button::EncoderPush)); turn(r, 2); r.send(tap(Button::EncoderPush)); turn(r, 1); r.send(tap(Button::B3)); CHECK(r.app.overlay().find("ALREADY") != std::string::npos && r.app.model().vis == V::Name);
    r.send(tap(Button::B1)); m = r.app.model(); CHECK(m.vis == V::List && m.items[0] == "SAVE BA" && m.b[1] == "RENAME");
    r.send(tap(Button::B2)); CHECK(r.app.model().items[0] == "BA"); r.send(tap(Button::Minus)); r.send(tap(Button::Minus)); turn(r, 1); r.send(tap(Button::B3));
    CHECK(std::filesystem::exists(files::projects_dir() + "/BB/project.txt") + std::filesystem::exists(files::projects_dir() + "/CA/project.txt") == 1 && !std::filesystem::exists(files::projects_dir() + "/BA"));
    r.send(tap(Button::B1)); r.send(tap(Button::Sample));
    const auto presets = join({down(Button::Shift), tap(Button::B3), up(Button::Shift)});
    r.send(presets); r.send(tap(Button::EncoderPush)); turn(r, 3); r.send(tap(Button::B3)); CHECK(std::filesystem::exists(files::presets_dir() + "/C.preset"));
    r.send(presets); turn(r, 1); m = r.app.model(); CHECK(m.items[1] == "C" && m.b[1] == "KIND");
    r.send(join({down(Button::Shift), tap(Button::B2), up(Button::Shift)})); turn(r, 1); if (r.app.model().items[0] == "CA") r.send(tap(Button::B3)); else { r.send(tap(Button::B3)); }
    m = r.app.model(); CHECK(m.vis == V::List && m.items[1] != "C" && m.notes[1] == "YOURS" && !std::filesystem::exists(files::presets_dir() + "/C.preset"));
    turn(r, 1); CHECK(r.app.model().b[1] == "KIND" || r.app.model().notes[2] == "YOURS");
  }
  {  // the last line of a list can be seen: it ends above the bottom line, and the chain isn't drawn over it
    Rig r; r.app.start(); r.send(tap(Button::KnobFx)); r.send(join({down(Button::Shift), tap(Button::B3), up(Button::Shift)}));
    turn(r, 40); const auto m = r.app.model(); CHECK(m.vis == V::List && !m.chain.empty() && m.index == static_cast<int>(m.items.size()) - 1);
    auto c = std::make_unique<display::Canvas>(); auto shown = m; shown.overlay.clear(); palette::dark = false; screen::render(*c, shown); palette::dark = true;
    int rows = 0; for (int y = 40; y < 220; ++y) rows += (c->data()[static_cast<size_t>(y * display::kWidth + 316)] & 0xFF) < 0x40; CHECK(rows == 16);
  }
  std::filesystem::remove_all(files::projects_dir()); std::filesystem::remove_all(files::presets_dir()); std::filesystem::remove(files::samples_dir() + "/AAA.wav");
}

TEST(shortcuts) {
  const auto sh = [](std::vector<uint8_t> b) { return join({down(Button::Shift), b, up(Button::Shift)}); };
  const auto er = [](std::vector<uint8_t> b) { return join({down(Button::Erase), b, up(Button::Erase)}); };
  const auto undo = sh(tap(Button::Minus));
  const std::vector<uint8_t> cw = {0xB0, 100, 1}, ccw = {0xB0, 100, 127};
  const auto hit = [](int p) { return std::vector<uint8_t>{0x99, surface::kPadNotes[static_cast<size_t>(p - 1)], 100}; };
  const auto off = [](int p) { return std::vector<uint8_t>{0x89, surface::kPadNotes[static_cast<size_t>(p - 1)], 0}; };
  auto turn = [](Rig& r, int k, int from, int to) { for (int v = from; v != to; v += to > from ? 1 : -1) r.send({0xB0, static_cast<uint8_t>(16 + k), static_cast<uint8_t>(v)}, 4); r.send({0xB0, static_cast<uint8_t>(16 + k), static_cast<uint8_t>(to)}, 4); };
  auto fill = [](Rig& r) { r.app.start(); auto g = r.e.lock(); r.e.replace(0, 0, "lattice"); auto& p = r.e.track(0).pattern; p = engine::Pattern{}; p.length = 16; p.rows[0][0].on = p.rows[0][6].on = true; p.rows[0][0].note = 3; p.rows[0][6].micro = 8; p.set_lock(6, 0, 1, -1, 0.7f); };
  const auto pick = [&](Rig& r, const std::string& what) { for (int k = 0; k < 60; ++k) r.send(ccw); for (int k = 0; k < 60; ++k) { const auto m = r.app.model(); if (m.items[static_cast<size_t>(m.index)] == what) break; r.send(cw); } r.send(tap(Button::EncoderPush)); };
  const auto look = [](Rig& r) { auto g = r.e.lock(); return r.e.track(0).pattern; };

  for (auto from : {Button::Sample, Button::Mute}) {  // the pads' jobs do it, show it, and can be undone
    Rig r; fill(r); r.send(tap(from));
    r.send(sh(pad(3)), 2000); auto p = look(r); CHECK(p.length == 32 && p.rows[0][16].on && p.rows[0][16].note == 3 && p.rows[0][22].on && p.find_lock(22, 0, 1, -1));
    CHECK(r.app.view() == View::Step && r.app.model().view == "PATTERN" && r.app.model().device == "2 BARS" && r.app.model().rows[0][0].value == "32" && r.app.model().b[0] == "PATTERN");
    r.send(sh(pad(2)), 2000); CHECK(look(r).length == 16);
    r.send(sh(pad(6)), 2000); CHECK(look(r).speed == 1 && r.app.model().rows[0][1].value == "1/2X"); r.send(sh(pad(7)), 2000); r.send(sh(pad(7)), 2000); CHECK(look(r).speed == 5); r.send(sh(pad(7)), 2000); CHECK(look(r).speed == 5);
    r.send(sh(pad(14)), 2000); CHECK(look(r).rows[0][6].micro == 0 && r.app.model().rows[1][0].label == "TIGHTEN" && r.app.model().rows[1][0].value == "100%");
    for (int k = 0; k < 6; ++k) r.send(undo, 2000);
    p = look(r); CHECK(p.length == 16 && p.speed == 3 && p.rows[0][6].micro == 8 && p.rows[0][0].on);
  }
  {  // TIGHTEN eases back, and lets go of what it knew when somebody else moves a note. LENGTH and SWING undo too
    Rig r; fill(r); r.send(sh(pad(14)), 2000); r.send(down(Button::Shift)); turn(r, 0, 127, 64); r.send(up(Button::Shift)); CHECK(look(r).rows[0][6].micro == 4);
    r.send(down(Button::Shift)); turn(r, 0, 64, 0); r.send(up(Button::Shift)); CHECK(look(r).rows[0][6].micro == 8);
    { auto g = r.e.lock(); r.e.track(0).pattern.rows[0][6].micro = -6; } CHECK(r.app.model().rows[1][0].value == "0%");
    r.send(sh(pad(14)), 2000); CHECK(look(r).rows[0][6].micro == 0); r.send(undo, 2000); CHECK(look(r).rows[0][6].micro == -6);
    turn(r, 2, 0, 127); CHECK(look(r).swing > 74); r.send(undo, 2000); CHECK(look(r).swing < 51);
    r.send(sh(pad(10)), 2000); { auto g = r.e.lock(); CHECK(!r.e.rec_quantize); } CHECK(r.app.model().rows[1][1].value == "OFF"); r.send(sh(pad(10)), 2000);
  }
  {  // a loop has no steps: HALF SPEED is its own, and the rest say so
    Rig r; r.app.start(); { auto g = r.e.lock(); r.e.replace(0, 0, "looper"); } const int si = params::param_index(*params::find("looper"), "SPEED"); const float was = r.e.track(0).source()->get(si);
    r.send(sh(pad(6))); CHECK(r.e.track(0).source()->get(si) != was && r.app.view() == View::Sound); r.send(undo, 2000); CHECK(std::fabs(r.e.track(0).source()->get(si) - was) < 1e-4f);
    r.send(sh(pad(3))); CHECK(r.app.overlay() == "NO STEPS ON THIS TRACK" && r.app.view() == View::Sound);
  }
  {  // SHIFT + ENCODER moves steps whatever else is going on, and + waits to be asked again
    Rig r; fill(r); r.send(tap(Button::Seq)); r.send(tap(Button::SeqRecord)); r.send(sh(cw)); CHECK(look(r).rows[0][1].on && look(r).rows[0][7].on); r.send(tap(Button::SeqRecord));
    r.send(tap(Button::Plus), 100); CHECK(look(r).length == 16); r.send({}, 60000); CHECK(r.app.model().acts_wide.find("+ AGAIN") == 0); r.send(tap(Button::Plus), 100); CHECK(look(r).length == 32);
    r.send(tap(Button::Plus), 100); r.send(cw, 100); r.send(tap(Button::Plus), 100); CHECK(look(r).length == 32);
  }
  {  // copying: steps, tracks, scenes and effects, with both held
    const auto copy = [](std::vector<uint8_t> b) { return join({down(Button::Shift), down(Button::Erase), b, up(Button::Erase), up(Button::Shift)}); };
    Rig r; fill(r); r.send(tap(Button::Seq)); for (int k = 0; k < 6; ++k) r.send(cw);
    r.send(copy(join({pad(10), pad(12)}))); auto p = look(r); CHECK(p.rows[0][9].on && p.rows[0][11].on && p.rows[0][9].micro == 8 && p.find_lock(11, 0, 1, -1) && p.rows[0][6].on && r.app.model().vis != magpie::screen::Model::Vis::List);
    r.send(undo, 2000); p = look(r); CHECK(!p.rows[0][9].on && !p.rows[0][11].on);
    r.send(tap(Button::Sample)); { auto g = r.e.lock(); r.e.track(0).source()->set(0, 0.123f); r.e.track(2).pattern.rows[0][5].on = true; }
    r.send(copy(pad(3))); { auto g = r.e.lock(); CHECK(r.e.track(2).source()->id() == "lattice" && std::fabs(r.e.track(2).source()->get(0) - 0.123f) < 1e-3f && r.e.track(2).pattern.rows[0][5].on); } CHECK(r.app.track() == 0);
    r.send(undo, 2000); { auto g = r.e.lock(); CHECK(std::fabs(r.e.track(2).source()->get(0) - 0.123f) > 1e-3f || r.e.track(2).source()->id() != "lattice"); }
    r.send(scenes()); { auto g = r.e.lock(); r.e.store_scene(0); } r.send(copy(pad(5))); { auto g = r.e.lock(); CHECK(r.e.scene_stored(4) && r.e.scene(4).steps[0] != r.e.scene(0).steps[0]); }
    r.send(undo, 2000); { auto g = r.e.lock(); CHECK(!r.e.scene_stored(4) && r.e.scene_stored(0)); } r.send(sh(tap(Button::Plus)), 2000); { auto g = r.e.lock(); CHECK(r.e.scene_stored(4)); }
    r.send(tap(Button::KnobFx)); { auto g = r.e.lock(); while (r.e.track(0).lane.size() > 1) r.e.remove(0, 1); while (r.e.track(1).lane.size() > 1) r.e.remove(1, 1); r.e.add(0, "reverb"); } r.send(join({tap(Button::Sample), tap(Button::KnobFx)}));
    r.send(copy(pad(2))); { auto g = r.e.lock(); CHECK(r.e.track(1).lane.size() == 2 && r.e.track(1).lane[1]->id() == "reverb"); }
  }
  {  // the list: nothing held, no pads
    Rig r; fill(r); r.send(sh(tap(Button::Erase))); CHECK(r.app.model().view == "COPY" && r.app.model().items[0] == "COPY THIS SOUND"); pick(r, "COPY THE STEPS");
    r.send(tap(Button::PadBank)); { auto g = r.e.lock(); r.e.replace(1, 0, "swarm"); } r.send(sh(tap(Button::Erase))); CHECK(r.app.model().items[0] == "PASTE" && r.app.model().notes[0] == "16 STEPS"); pick(r, "PASTE");
    { auto g = r.e.lock(); CHECK(r.e.track(1).pattern.rows[0][6].on && r.e.track(1).source()->id() == "swarm"); }
    r.send(sh(tap(Button::EncoderPush))); pick(r, "UNDO"); { auto g = r.e.lock(); CHECK(!r.e.track(1).pattern.rows[0][6].on); } CHECK(r.app.model().view != "MENU");
  }
  {  // MUTE and PAD FX held: the pads are theirs, and I stay where I am
    Rig r; fill(r); r.send(down(Button::Mute)); r.send({}, 300); CHECK(r.app.model().view == "MUTE"); r.send(pad(2), 100); r.send(up(Button::Mute), 100); { auto g = r.e.lock(); CHECK(r.e.track(1).mix.mute); } CHECK(r.app.view() == View::Sound && r.app.model().view != "MUTE");
    r.send(down(Button::PadFx)); r.send(hit(1), 100); { auto g = r.e.lock(); CHECK(r.e.macros()[0].value > 0.5f); } r.send(up(Button::PadFx), 100); CHECK(r.app.view() == View::Sound); r.send(off(1), 100); { auto g = r.e.lock(); CHECK(r.e.macros()[0].value == 0); }
    r.send(tap(Button::Mute), 100); CHECK(r.app.view() == View::Mix); r.send(tap(Button::PadFx), 100); CHECK(r.app.view() == View::Perform);
  }
  {  // a setting's shortcut opens the setting; MODS from anywhere; TRIM is the sample's own page
    Rig r; fill(r); r.send(sh(pad(5))); CHECK(r.app.view() == View::Mix && r.app.model().device == "MAIN" && r.app.model().rows[0][1].label == "COMP");
    r.send(tap(Button::EncoderPush), 100); { auto g = r.e.lock(); CHECK(!r.e.track(0).mix.mute); }  // no track is on show, so none is muted
    r.send(sh(pad(15))); CHECK(r.app.view() == View::Effects && r.app.model().b_on == 1); r.send(tap(Button::EncoderPush), 100); CHECK(r.app.model().view == "MODULATOR TYPE"); pick(r, "ADSR"); { auto g = r.e.lock(); CHECK(r.e.track(0).mods[0].type == engine::Modulator::Adsr); }
    r.send(sh(pad(15))); CHECK(r.app.view() == View::Sound);
    r.send(sh(pad(13))); CHECK(r.app.overlay().find("TRIM: ENGINES") == 0); r.send(sh(tap(Button::Loop))); CHECK(r.app.overlay().find("REVERSE: STREAM") == 0); r.send(sh(tap(Button::Chop))); CHECK(r.app.overlay().find("NOTE ON: FOR") == 0);
    { auto g = r.e.lock(); r.e.replace(0, 0, "sampler"); } r.send(tap(Button::Seq)); r.send(sh(pad(13))); bool start = false; { const auto m = r.app.model(); for (const auto& row : m.rows) for (const auto& c : row) start |= c.label == "START"; } CHECK(start && r.app.view() == View::Sound);
    for (const char* id : {"looper", "slicer", "stretch", "stream"}) { { auto g = r.e.lock(); r.e.replace(0, 0, id); } const int at = std::string(id) == "looper" || std::string(id) == "slicer" ? 1 : 2; const bool was = r.e.track(0).source()->action_on(at); r.send(sh(tap(Button::Loop)), 100); CHECK(r.app.overlay() == "REVERSE" && r.e.track(0).source()->action_on(at) != was); }
  }
  {  // recording the song from SONG as well as MIX
    Rig r; fill(r); r.send(sh(pad(12))); r.send(down(Button::Shift)); CHECK(r.app.model().b[2] == "RECORD"); r.send(tap(Button::B3)); { auto g = r.e.lock(); CHECK(r.e.main_armed); } CHECK(r.app.model().b[2] == "STOP REC"); r.send(tap(Button::B3)); { auto g = r.e.lock(); CHECK(!r.e.main_armed); } r.send(up(Button::Shift));
    r.send(tap(Button::Mute)); for (int k = 0; k < 4; ++k) r.send(tap(Button::B2)); CHECK(r.app.model().device == "RECORD" && r.app.model().rows[0][0].label == "STEMS"); turn(r, 0, 0, 64); CHECK(r.app.model().rows[0][0].value == "FINISHED"); turn(r, 0, 64, 0);
    r.send(tap(Button::EncoderPush), 100); { auto g = r.e.lock(); CHECK(r.e.main_armed); } r.send(tap(Button::B3), 100); { auto g = r.e.lock(); CHECK(!r.e.main_armed); }
  }
  {  // ERASE: SAMPLE is the sound, scenes and the song come back
    Rig r; fill(r); r.send(er(tap(Button::Sample)), 100); { auto g = r.e.lock(); CHECK(r.e.track(0).source()->id() == "empty" && r.e.track(0).pattern.rows[0][6].on && !r.e.track(0).pattern.has_locks(6)); }
    r.send(undo, 2000); { auto g = r.e.lock(); CHECK(r.e.track(0).source()->id() == "lattice" && r.e.track(0).pattern.has_locks(6)); }
    r.send(scenes()); { auto g = r.e.lock(); r.e.store_scene(0); r.e.store_scene(3); } r.send(er(pad(4)), 100); { auto g = r.e.lock(); CHECK(!r.e.scene_stored(3)); } r.send(undo, 2000); { auto g = r.e.lock(); CHECK(r.e.scene_stored(3) && r.e.scene(3).devices[0][0].id == "lattice"); }
    r.send(tap(Button::B2)); r.send(pad(1)); r.send(pad(4)); r.send(er(tap(Button::B3)), 100); { auto g = r.e.lock(); CHECK(r.e.song.empty()); } r.send(undo, 2000); { auto g = r.e.lock(); CHECK(r.e.song.size() == 2 && r.e.song[1].scene == 3); }
  }
  {  // SHIFT AND ERASE: TAP. One hand, one thing at a time
    Rig r; fill(r); r.send(sh(tap(Button::EncoderPush))); pick(r, "SETTINGS"); pick(r, "TEXT AND TOUCH"); pick(r, "SHIFT AND ERASE"); CHECK(r.app.model().notes[static_cast<size_t>(r.app.model().index)] == "TAP"); r.send(tap(Button::Sample), 50);
    r.send(tap(Button::Shift), 200); CHECK(r.app.model().acts_wide.find("SHIFT IS ON") == 0); r.send(pad(3), 200); CHECK(look(r).length == 32 && r.app.model().acts_wide.find("SHIFT IS ON") != 0);
    r.send(pad(2), 200); CHECK(look(r).rows[0][1].on);  // only the one after it
    r.send(tap(Button::Shift), 200); r.send(tap(Button::Shift), 200); r.send(pad(2), 200); CHECK(!look(r).rows[0][1].on);  // again is off
    r.send(tap(Button::Shift), 200); r.send(tap(Button::Minus), 200); CHECK(look(r).rows[0][1].on || look(r).length == 16);
    r.send(tap(Button::Erase), 200); r.send(tap(Button::Seq), 200); CHECK(!look(r).rows[0][0].on); r.send(tap(Button::Shift), 200); r.send(tap(Button::Minus), 200); CHECK(look(r).rows[0][0].on);
    r.send(tap(Button::Shift), 200); r.send(tap(Button::Erase), 200); CHECK(r.app.model().view == "COPY"); r.send(tap(Button::B1), 200);
    r.send(tap(Button::Shift), 200); r.send(cw, 100); r.send(cw, 100); CHECK(r.app.model().acts_wide.find("SHIFT IS ON") == 0); r.send({}, 2000); CHECK(r.app.model().acts_wide.find("SHIFT IS ON") != 0);
    r.send(down(Button::Shift), 100); r.send(pad(2), 100); r.send(up(Button::Shift), 100); CHECK(r.app.model().acts_wide.find("SHIFT IS ON") != 0);  // held and used, as ever
    { auto g = r.e.lock(); r.app.save_settings(); } std::remove((files::sd_root() + "/MAGPIE/settings.txt").c_str());
  }
}

// SHIFT tapped by itself: a menu of this screen's jobs, over the picture.
TEST(here) {
  const Classic four;
  const auto turn = [](Rig& r, int by) { for (int k = 0; k < std::abs(by); ++k) r.send({0xB0, 100, static_cast<uint8_t>(by > 0 ? 1 : 127)}, 20); };
  const auto tap_shift = [](Rig& r, int held = 80) { r.send(down(Button::Shift), 600); r.send(up(Button::Shift), held); };
  const auto on = [](Rig& r) { return !r.app.model().pop.empty(); };
  const auto choose = [&](Rig& r, const std::string& what) { for (int k = 0; k < 12 && r.app.model().pop[static_cast<size_t>(r.app.model().pop_at)] != what; ++k) turn(r, 1); const bool there = r.app.model().pop[static_cast<size_t>(r.app.model().pop_at)] == what; CHECK(there); if (!there) std::fprintf(stderr, "  %s isn't in it\n", what.c_str()); r.send(tap(Button::EncoderPush), 30); };
  {  // it opens on every screen, always ends with the whole menu, and every line does something without upsetting anything
    const Button places[] = {Button::Sample, Button::Seq, Button::KnobFx, Button::PadFx, Button::Mute, Button::SampleRecord, Button::SampleSelect};
    for (const char* id : {"strike", "lattice", "sampler", "looper", "empty"}) for (const Button place : places) {
      size_t n = 1;
      for (size_t line = 0; line < n; ++line) {
        Rig r; r.app.start(); { auto g = r.e.lock(); r.e.replace(0, 0, id); r.e.add(0, "analog"); r.e.add(0, "spring"); }
        if (place != Button::Sample) r.send(tap(place), 50);
        const auto was = r.app.model(); tap_shift(r);
        auto m = r.app.model(); n = m.pop.size(); CHECK(n >= 1 && m.pop.back() == "ALL OF THE MENU" && m.pop_notes.size() == n && m.vis == was.vis && m.b[0] == "CLOSE");
        for (const auto& x : m.pop) CHECK(x.size() <= 24);
        turn(r, static_cast<int>(line)); CHECK(r.app.model().pop_at == static_cast<int>(line)); r.send(tap(Button::B3), 50); CHECK(!on(r)); r.send({}, 300);
      }
    }
  }
  {  // what opens it and what doesn't, and what closes it
    Rig r; r.app.start(); { auto g = r.e.lock(); r.e.replace(0, 0, "lattice"); }
    tap_shift(r); CHECK(on(r)); tap_shift(r); CHECK(!on(r));
    tap_shift(r, 700); CHECK(!on(r));  // held, and thought better of
    r.send(down(Button::Shift), 600); r.send({0xB0, 16, 40}, 40); r.send({0xB0, 16, 44}, 20); r.send(up(Button::Shift), 40); CHECK(!on(r));  // SHIFT and a knob
    r.send(down(Button::Shift), 600); r.send(tap(Button::Mute), 40); r.send(up(Button::Shift), 40); CHECK(!on(r));
    tap_shift(r); r.send(tap(Button::B1), 40); CHECK(!on(r) && r.app.view() == View::Sound);
    tap_shift(r); r.send(tap(Button::Mute), 40); CHECK(!on(r) && r.app.view() == View::Mix); r.send(tap(Button::Sample), 40);  // another button closes it and does its own job
    tap_shift(r); r.send({0xB0, 16, 60}, 40); r.send({0xB0, 16, 70}, 40); CHECK(!on(r));
    tap_shift(r); r.send(pad(3), 40); CHECK(on(r)); r.send(tap(Button::Plus), 40); CHECK(r.app.model().pop_at == 1); r.send(tap(Button::Minus), 40); CHECK(r.app.model().pop_at == 0);  // the pads still play
    choose(r, "ENVELOPE"); CHECK(r.app.model().view == "ENVELOPE" || r.app.model().device == "ENVELOPE" || r.app.model().page.size() > 0);
  }
  {  // EFFECTS: move one, turn them all off and on again
    Rig r; r.app.start(); { auto g = r.e.lock(); r.e.replace(0, 0, "lattice"); while (r.e.fx_count(0)) r.e.remove(0, 1); r.e.add(0, "analog"); r.e.add(0, "spring"); }
    r.send(tap(Button::KnobFx), 50); const auto ids = [&] { auto g = r.e.lock(); std::string s; for (size_t i = 1; i < r.e.track(0).lane.size(); ++i) s += std::string(r.e.track(0).lane[i]->id()) + (r.e.track(0).bypass[i] ? "- " : " "); return s; };
    CHECK(ids() == "analog spring "); tap_shift(r); choose(r, "MOVE IT LATER"); CHECK(ids() == "spring analog "); tap_shift(r); choose(r, "MOVE IT EARLIER"); CHECK(ids() == "analog spring ");
    tap_shift(r); choose(r, "TURN THEM ALL OFF"); CHECK(ids() == "analog- spring- "); tap_shift(r); choose(r, "TURN THEM ALL ON"); CHECK(ids() == "analog spring ");
    tap_shift(r); choose(r, "REMOVE IT"); CHECK(ids() == "spring ");
    tap_shift(r); choose(r, "ALL OF THE MENU"); CHECK(r.app.model().vis == screen::Model::Vis::List && r.app.model().items[0] == "HELP"); tap_shift(r); CHECK(!on(r));  // not over a menu
  }
  {  // SHIFT AND ERASE: TAP. One tap still means "stay on"; two open it
    Rig r; r.app.start(); { auto g = r.e.lock(); r.e.replace(0, 0, "lattice"); }
    r.send(join({down(Button::Shift), tap(Button::EncoderPush), up(Button::Shift)}), 50); r.send(tap(Button::B1), 50);
    r.app.tap_shift(true);
    tap_shift(r); CHECK(!on(r)); r.send(down(Button::Shift), 150); r.send(up(Button::Shift), 60); CHECK(on(r)); CHECK(r.app.model().pop_at == 0);
    r.send(tap(Button::B1), 50); CHECK(!on(r)); tap_shift(r); r.send(tap(Button::B3), 40); CHECK(!on(r) && r.app.model().device == "PRESETS");  // one tap, then B3: still SHIFT + B3
  }
  std::filesystem::remove(files::sd_root() + "/MAGPIE/settings.txt");
}

void test_screens() {
  auto turn = [](int k, int a, int b) { std::vector<uint8_t> v; for (int i = 0; i <= 12; ++i) { v.push_back(0xB0); v.push_back(static_cast<uint8_t>(16 + k)); v.push_back(static_cast<uint8_t>(a + (b - a) * i / 12)); } return v; };
  auto sh = [](std::vector<uint8_t> v) { return join({down(Button::Shift), v, up(Button::Shift)}); };
  // every pad pressed hard and every knob turned, on every engine and screen: I stay where I am
  using P = std::pair<const char*, std::vector<uint8_t>>;
  const auto seq = tap(Button::Seq), b3 = tap(Button::B3);
  const std::vector<P> all = {{"sound", {}}, {"effects", tap(Button::KnobFx)}, {"effects", join({tap(Button::KnobFx), tap(Button::B2)})}, {"perform", tap(Button::PadFx)}, {"perform", sh(tap(Button::PadFx))},
    {"steps", seq}, {"steps", sh(seq)}, {"steps", join({seq, b3})}, {"steps", join({seq, b3, tap(Button::B2)})}, {"steps", join({seq, b3, b3})}, {"steps", join({seq, sh(b3)})}, {"steps", join({tap(Button::KnobFx), seq})}, {"steps", join({seq, tap(Button::SeqRecord)})},
    {"scenes", scenes()}, {"mix", tap(Button::Mute)}, {"record", tap(Button::SampleRecord)}, {"sound", tap(Button::Levels16)}, {"sound", tap(Button::Chop)}, {"sound", tap(Button::NoteRepeat)}, {"sound", tap(Button::B1)}, {"sound", join({tap(Button::B1), tap(Button::B1)})}, {"sound", join({tap(Button::B1), tap(Button::B1), tap(Button::B1)})}};
  std::vector<std::vector<uint8_t>> places;
  for (const auto& [name, go] : all) if (g_screens.empty() || g_screens.count(name)) places.push_back(go);
  for (const char* id : kScreenEngines) {
    if (!g_screen_engines.empty() && !g_screen_engines.count(id)) continue;
    for (const auto& go : places) {
      Rig r;
      { auto g = r.e.lock(); r.e.replace(0, 0, id); auto* s = r.e.track(0).source();
        if (s->uses_sample()) { auto a = std::make_shared<dsp::Sample>(); a->l.assign(4410, 0.2f); a->r = a->l; s->set_sample(a); } }
      r.app.start(); r.send(go);
      const auto at = r.app.model();
      const int pos = r.app.pos();
      bool stayed = true;
      auto look = [&] { const auto m = r.app.model(); stayed = stayed && (m.view == at.view || (m.view.find("STEP") != std::string::npos && at.view.find("STEP") != std::string::npos)) && m.page == at.page && r.app.track() == 0 && r.app.pos() == pos; };
      for (int k = 0; k < 3; ++k) { r.send(turn(k, 0, 127)); r.send(turn(k, 127, 0)); look(); r.send(sh(turn(k, 0, 127))); look(); }
      for (uint8_t n : surface::kPadNotes) { r.send({0x99, n, 127}, 10); r.send({0xA9, n, 127}, 10); look(); r.send({0xA9, n, 40}, 900); look(); r.send({0x89, n, 0}, 10); look(); }
      if (!stayed && at.view != "RECORD") std::printf("moved: %s from %s\n", id, at.view.c_str());
      if (at.view != "RECORD") CHECK(stayed);  // there pads 1-4 pick the track, as they say
    }
    // what a knob or button says on the screen is what it does: a named one changes its own setting (or
    // says why not), and a blank one changes nothing
    for (const auto& go : places) {
      for (int k = 0; k < 6; ++k) {
        Rig r;
        { auto g = r.e.lock(); r.e.replace(0, 0, id); r.e.track(0).pattern.rows[0][0].on = true; r.e.track(0).pattern.rows[0][0].note = 0; r.e.track(0).pattern.rows[0][0].gate = 9; }
        r.app.start(); r.send(go); r.t += 9000; r.app.tick(r.t);
        if (k >= 3) r.send(down(Button::Shift));
        const auto m0 = r.app.model();
        const auto& c = m0.rows[static_cast<size_t>(k / 3)][static_cast<size_t>(k % 3)];
        bool own = false, other = false, said = false;
        for (auto [a, b] : {std::pair{0, 127}, {127, 0}, {0, 64}}) for (int i = 0; i <= 5; ++i) {
          r.send({0xB0, static_cast<uint8_t>(16 + k % 3), static_cast<uint8_t>(a + (b - a) * i / 5)});
          const auto m = r.app.model();
          for (size_t q = 0; q < 6; ++q) { const bool ch = m.rows[q / 3][q % 3].value != m0.rows[q / 3][q % 3].value; (static_cast<int>(q) == k ? own : other) |= ch; }
          said |= !m.overlay.empty() && m.overlay.find("CATCH") == std::string::npos;
        }
        const bool blank = c.label.empty() || c.label == "—", ok = blank ? !own && !other : own || said || c.value == "—";
        if (!ok) std::printf("moved: %s, %s, knob %d [%s %s]\n", id, m0.view.c_str(), k + 1, c.label.c_str(), c.value.c_str());
        CHECK(ok);
      }
      Rig r; { auto g = r.e.lock(); r.e.replace(0, 0, id); }
      r.app.start(); r.send(go);
      const auto was = r.app.model();
      r.send(sh({0xB0, 100, 0x01})); r.send(sh({0xB0, 100, 0x7F}));
      const auto m = r.app.model();
      CHECK(m.view == was.view && m.page == was.page && m.device == was.device && r.app.track() == 0);
    }
    // the same place on every engine: LEVEL is SHIFT + K2, and APX SHIFT + K3
    Rig r; { auto g = r.e.lock(); r.e.replace(0, 0, id); }
    r.app.start(); const auto m = r.app.model();
    CHECK(m.rows[1][1].label == "LEVEL");
    if (params::param_index(*params::find(id), "APX") >= 0) CHECK(m.rows[1][2].label == "APX");
  }
}
