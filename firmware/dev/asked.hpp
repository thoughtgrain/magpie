// A synth, effect or drum as the harness sends it: the file's name, any knobs to turn, an empty line, and the text.
//
//   tines.syn
//   |set VOICE 40     a line of a preset, as in presets/*.preset. All of them together are one preset
//   BARK=62            a knob, after that
//                  <- the empty line
//   name  TINES
//   ...
#pragma once
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

#include "dsp/device.hpp"
#include "modules/module.hpp"
#include "ui/app.hpp"

namespace magpie::dev {

struct Asked {
  std::string file, text, preset;
  std::vector<std::pair<std::string, float>> knobs;

  explicit Asked(const std::string& all) {
    size_t at = 0;
    auto line = [&] { const size_t e = std::min(all.find('\n', at), all.size()); std::string s = all.substr(at, e - at); at = std::min(e + 1, all.size()); return s; };
    file = line();
    while (at < all.size()) {
      const std::string s = line();
      if (s.empty()) break;
      if (s[0] == '|') { preset += s.substr(1) + '\n'; continue; }
      if (const auto eq = s.find('='); eq != std::string::npos) knobs.emplace_back(s.substr(0, eq), std::strtof(s.c_str() + eq + 1, nullptr));
    }
    text = all.substr(at);
  }
  // The preset, if there is one, and then the knobs: in the knob's own units, or which one for a list. What's wrong with it, or "".
  std::string turn(dsp::Device& d) const {
    if (!preset.empty()) {
      std::vector<modules::Preset> got;
      modules::Problem wrong;
      if (!modules::parse_presets("harness", "from " + std::string(d.id()) + "\n" + preset, got, &wrong)) return wrong.text;
      if (!got.empty()) dress(d, got.back());
    }
    const auto& sp = d.spec();
    for (const auto& [name, v] : knobs) if (const int k = params::param_index(sp, name); k >= 0) d.set(k, params::to_norm(sp.params[k], v));
    return "";
  }
};

inline std::string quoted(const std::string& s) {  // for JSON
  std::string o = "\"";
  for (const char c : s) {
    if (c == '"' || c == '\\') { o += '\\'; o += c; }
    else if (static_cast<unsigned char>(c) < 32) o += ' ';
    else o += c;
  }
  return o + "\"";
}

}  // namespace magpie::dev
