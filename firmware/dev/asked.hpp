// A synth, effect or drum as the harness sends it: the file's name, any knobs to turn, an empty line, and the text.
//
//   tines.syn
//   BARK=62
//                  <- the empty line
//   name  TINES
//   ...
#pragma once
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

#include "dsp/device.hpp"

namespace magpie::dev {

struct Asked {
  std::string file, text;
  std::vector<std::pair<std::string, float>> knobs;

  explicit Asked(const std::string& all) {
    size_t at = 0;
    auto line = [&] { const size_t e = std::min(all.find('\n', at), all.size()); std::string s = all.substr(at, e - at); at = std::min(e + 1, all.size()); return s; };
    file = line();
    while (at < all.size()) {
      const std::string s = line();
      if (s.empty()) break;
      if (const auto eq = s.find('='); eq != std::string::npos) knobs.emplace_back(s.substr(0, eq), std::strtof(s.c_str() + eq + 1, nullptr));
    }
    text = all.substr(at);
  }
  void turn(dsp::Device& d) const {  // in the knob's own units, or which one for a list
    const auto& sp = d.spec();
    for (const auto& [name, v] : knobs) if (const int k = params::param_index(sp, name); k >= 0) d.set(k, params::to_norm(sp.params[k], v));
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
