// What a setting or a drum is called where there's room to say it in full.
//
// The engines keep their short names, because presets, songs and the docs refer to them. The screen
// has three columns now, so it can write most of them out, and the speech says the same words.
#pragma once
#include <string>
#include <string_view>

namespace magpie::names {

inline std::string setting(std::string_view label) {
  static constexpr struct { const char *from, *to; } kFull[] = {
      {"FDBK", "FEEDBACK"}, {"RESO", "RESONANCE"}, {"KEYTRK", "KEY TRACK"}, {"SAT", "SATURATION"}, {"XFADE", "CROSSFADE"}, {"SOS", "OVERDUB"},
      {"ENV AMT", "ENVELOPE AMT"}, {"FLT AMT", "FILTER AMT"}, {"FLT SHP", "FILTER SHAPE"}, {"LFO AMT", "LFO AMOUNT"}, {"KIT LVL", "KIT LEVEL"},
      {"MID HZ", "MID FREQ"}, {"MID FRQ", "MID FREQ"}, {"HI CUT", "HIGH CUT"}, {"EQ LOW", "LOW"}, {"EQ MID", "MID"}, {"EQ HIGH", "HIGH"},
      {"PRE DLY", "PRE-DELAY"}, {"VEL", "VELOCITY"}, {"COND", "WHEN"}, {"PROB", "CHANCE"}, {"2ND", "SECOND"}, {"A.RATE", "MOTION RATE"}, {"PHASE M", "PHASE"},
      {"N.DECAY", "NOISE DECAY"}, {"N.TONE", "NOISE TONE"}, {"SIDECH", "SIDECHAIN"}, {"THRESH", "THRESHOLD"}, {"DIR", "DIRECTION"}, {"TRANSNT", "TRANSIENT"},
      {"R.PITCH", "PITCH LOOSE"}, {"R.RATE", "RATE LOOSE"}, {"R.SIZE", "SIZE LOOSE"}, {"R.AMP", "LEVEL LOOSE"}, {"R.REV", "BACKWARDS"},
      {"WAVES R", "WAVES LOOSE"}, {"NOISE R", "NOISE LOOSE"}, {"POS", "POSITION"}, {"POS A", "POSITION A"}, {"POS B", "POSITION B"}, {"COMP", "COMPRESSOR"}};
  for (const auto& n : kFull) if (label == n.from) return n.to;
  return std::string(label);
}

// The drums, as whole words anywhere in a line: "BD 1/4" is KICK 1/4, and "SD CARD" is still the card.
inline std::string drums(std::string s) {
  static constexpr struct { const char *from, *to; } kDrums[] = {{"HH C", "HAT"}, {"HH O", "OPEN"}, {"BD", "KICK"}, {"SD", "SNARE"}};
  const auto word = [&](size_t i) { return i < s.size() && ((s[i] >= 'A' && s[i] <= 'Z') || (s[i] >= '0' && s[i] <= '9') || s[i] == '-' || s[i] == '.'); };
  for (const auto& d : kDrums) {
    const std::string_view from = d.from;
    for (size_t at = 0; (at = s.find(from, at)) != std::string::npos;) {
      if ((at > 0 && word(at - 1)) || word(at + from.size()) || s.compare(at, 7, "SD CARD") == 0) { at += from.size(); continue; }
      s.replace(at, from.size(), d.to);
      at += std::string_view(d.to).size();
    }
  }
  return s;
}

}  // namespace magpie::names
