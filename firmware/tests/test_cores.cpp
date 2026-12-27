// The tracks on three cores: the same sound as on one, and the menu that chooses.
#include "rig.hpp"

// Three cores give the very same sound as one: every sample, with tracks listening to and recording each other
TEST(cores) {
  engine::Engine one, three;
  three.set_cores(3); CHECK(three.cores() == 3 && one.cores() == 1);
  auto dress = [](engine::Engine& e) {
    auto g = e.lock();
    e.replace(1, 0, "wavetable"); e.replace(2, 0, "swarm"); e.replace(3, 0, "looper");
    CHECK(e.add(0, "drive")); CHECK(e.add(0, "comp")); CHECK(e.add(1, "comp")); CHECK(e.add(1, "echo")); CHECK(e.add(2, "comp")); CHECK(e.add(2, "grains")); CHECK(e.add(3, "reverb"));
    auto listen = [&](int t, int to) { for (auto& d : e.track(t).lane) if (d->id() == "comp") { const int sc = params::param_index(d->spec(), "SIDECH"), th = params::param_index(d->spec(), "THRESH"); d->set(sc, params::to_norm(d->spec().params[static_cast<size_t>(sc)], static_cast<float>(to))); d->set(th, 0.15f); } };
    listen(0, 3);  // a track that comes later: last period's
    listen(1, 1);  // one before: this period's, so it waits
    listen(2, 2);
    e.track(3).rec_from = 2;
    e.track(1).mix.send[2] = 0.4f; e.track(2).mix.send[0] = 0.3f;
    for (int t : {1, 2}) for (int s = 0; s < 16; s += 3) { auto& x = e.track(t).pattern.rows[0][static_cast<size_t>(s)]; x.on = true; x.note = s % 7; x.vel = 0.8f; x.span = 2; }
    e.play();
  };
  dress(one); dress(three);
  std::array<float, dsp::kBlock> a{}, b{}, c{}, d{};
  int differ = 0; float peak = 0;
  for (int k = 0; k < 3000; ++k) {
    if (k == 300) for (auto* e : {&one, &three}) { auto g = e->lock(); e->track(3).source()->action(3, true, 1); }  // LOOPER starts recording track 2
    if (k == 1500) for (auto* e : {&one, &three}) { auto g = e->lock(); e->track(3).source()->action(3, true, 1); e->track(3).rec_from = 4; e->track(0).rec_from = 3; }
    one.render(a.data(), b.data(), nullptr, nullptr, dsp::kBlock); three.render(c.data(), d.data(), nullptr, nullptr, dsp::kBlock);
    for (size_t s = 0; s < a.size(); ++s) { differ += a[s] != c[s] || b[s] != d[s]; peak = std::max(peak, std::fabs(a[s])); }
    if (k == 2000) { three.set_cores(1); three.set_cores(3); }  // changed in the middle of the song
  }
  if (differ) std::printf("%d samples differ\n", differ);
  CHECK(differ == 0); CHECK(peak > 0.05f); CHECK(three.tally.periods == 3000);
  // the menu: one or three, and COMPARE only while something plays
  Rig r;
  auto pick = [&](const std::string& name) {
    r.send(join({down(Button::Shift), tap(Button::EncoderPush), up(Button::Shift)}), 400);
    for (const std::string& want : {std::string("SYSTEM"), name}) {
      const auto m = r.app.model();
      const auto at = std::find(m.items.begin(), m.items.end(), want) - m.items.begin();
      for (auto k = static_cast<std::ptrdiff_t>(m.index); k < at; ++k) r.send({0xB0, 100, 1}, 30);
      r.send(tap(Button::EncoderPush), 400);
    }
  };
  pick("SOUND CORES: 1 OR 3"); CHECK(r.e.cores() == 3); pick("SOUND CORES: 1 OR 3"); CHECK(r.e.cores() == 1);
  // the unit starts on three, unless you've chosen one
  auto starts_on = [] { engine::Engine e; surface::LoopbackPort port; App app(e, port); app.share_cores(true); app.start(); return e.cores(); };
  CHECK(starts_on() == 1);  // the menu left it on one, and that's kept
  std::remove((files::sd_root() + "/MAGPIE/settings.txt").c_str()); CHECK(starts_on() == 3);
  pick("COMPARE CORES"); CHECK(r.e.cores() == 1 && r.app.model().overlay.find("PRESS PLAY") != std::string::npos);
}
