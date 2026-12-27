// Runs the tests: all of them, or the ones named. tests/run.py gives each its own process and its own card.
//   magpie-tests --list
//   magpie-tests steps screens:steps/strike
#include "rig.hpp"

void test_screens();  // every screen on every engine: in test_screens.cpp

int main(int argc, char** argv) {
  if (std::getenv("CLASSIC")) engine::Engine::classic_tracks = true;
  const auto& some = Test::all();
  std::vector<std::string> want(argv + 1, argv + argc);
  if (want == std::vector<std::string>{"--list"}) {  // what tests/run.py hands out. The screens are in pieces, because they take as long as the rest together
    for (const auto& [name, go] : some) std::printf("%s\n", name.c_str());
    for (const char* place : {"sound", "effects", "perform", "steps", "scenes", "mix", "record"}) for (const char* id : kScreenEngines) std::printf("screens:%s/%s\n", place, id);
    return 0;
  }
  if (want.empty()) { for (const auto& [name, go] : some) want.push_back(name); want.push_back("screens"); }  // everything, one after another
  bool screens = false;  // or only these: magpie-tests steps screens:steps screens:steps/strike
  for (const std::string& a : want) {
    if (a.rfind("screens", 0) == 0) {
      screens = true;
      if (a.size() > 8) { const std::string place = a.substr(8); const size_t cut = place.find('/'); g_screens.insert(place.substr(0, cut)); if (cut != std::string::npos) g_screen_engines.insert(place.substr(cut + 1)); }
      continue;
    }
    const auto it = some.find(a);
    if (it == some.end()) { std::printf("no test called %s\n", a.c_str()); return 2; }
    std::printf("%s\n", a.c_str());
    it->second();
  }
  if (screens) { std::printf("screens"); for (const auto& x : g_screens) std::printf(" %s", x.c_str()); std::printf("\n"); test_screens(); }
  std::printf("%d passed, %d failed\n", g_pass, g_fail);
  return g_fail ? 1 : 0;
}
