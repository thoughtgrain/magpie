#include "engine/racks.hpp"

#include <cstdlib>
#include <string>

namespace magpie::engine {

// The pads in a set share its effects, so a pad that needs an effect on its own brings its WET up from nothing.
const PadSet kPadSets[] = {
    {"CLASSIC", "BIT OF ALL",
     {{"grains", "WET=40"}, {"resonator", "WET=15;RESO=50"}, {"drive", "DRIVE=10"}, {"echo", "DELAY=20;REVERB=12"}},
     {{"GRN", "GRAINS", {{"grains", "WET", 0.6f}}},
      {"PCH", "GRAINS UP", {{"grains", "PITCH", 0.25f}}},
      {"RES", "RESONATOR", {{"resonator", "WET", 0.6f}}},
      {"DRV", "DRIVE", {{"drive", "DRIVE", 0.6f}}},
      {"DLY", "DELAY", {{"echo", "DELAY", 0.6f}}},
      {"FBK", "FEEDBACK", {{"echo", "FEEDBACK", 0.5f}}},
      {"SPR", "GRAIN SPRAY", {{"grains", "SPRAY", 0.7f}}},
      {"RNG", "RINGING", {{"resonator", "RESO", 0.5f}}},
      {"SCA", "SCATTER", {{"grains", "SPRAY", 1.0f}}},
      {"FB+", "MORE FEEDBACK", {{"echo", "FEEDBACK", 0.6f}}},
      {"CRS", "CRUSH", {{"drive", "CRUSH", 0.8f}}},
      {"RVB", "REVERB", {{"echo", "REVERB", 0.8f}}}}},
    {"DUB", "ECHOES",
     {{"filter", "TYPE=HP;CUTOFF=30;RESO=25"}, {"lowpass", "CUTOFF=18000;RESO=15;DRIVE=0"}, {"drive", "DRIVE=5;COMPRESS=10"},
      {"tapedly", "TIME=3/16;FDBK=50;SAT=35;TONE=-20;WET=0"}, {"plate", "DECAY=1.8;WET=0"}},
     {{"DLY", "TAPE ECHO", {{"tapedly", "WET", 0.5f}}},
      {"FBK", "ECHO BUILDS", {{"tapedly", "FDBK", 0.38f}, {"tapedly", "WET", 0.45f}}},
      {"WOB", "WOBBLY ECHO", {{"tapedly", "WOW", 0.7f}, {"tapedly", "WET", 0.5f}}},
      {"RVB", "PLATE", {{"plate", "WET", 0.35f}}},
      {"LNG", "LONG PLATE", {{"plate", "DECAY", 0.5f}, {"plate", "WET", 0.35f}}},
      {"HP", "THIN OUT", {{"filter", "CUTOFF", 0.62f}}},
      {"LP", "MUFFLE", {{"lowpass", "CUTOFF", -0.6f}}},
      {"RES", "MUFFLE, SING", {{"lowpass", "CUTOFF", -0.45f}, {"lowpass", "RESO", 0.5f}}},
      {"DRV", "DRIVE", {{"drive", "DRIVE", 0.45f}}},
      {"HPE", "THIN ECHO", {{"filter", "CUTOFF", 0.5f}, {"tapedly", "WET", 0.5f}}},
      {"LPR", "FAR AWAY", {{"lowpass", "CUTOFF", -0.45f}, {"plate", "WET", 0.35f}}},
      {"ALL", "ECHO AND PLATE", {{"tapedly", "WET", 0.5f}, {"plate", "WET", 0.3f}, {"tapedly", "FDBK", 0.2f}}}}},
    {"GLITCH", "CHOPS",
     {{"grains", "WET=0;RATE=1/16;SPRAY=0;R.RATE=0;R.SIZE=0;R.AMP=0"}, {"pitch", "TUNE=0;WET=0"}, {"comb", "FREQ=180;FDBK=75;WET=0"},
      {"crush", "BITS=16;RATE=44100;WET=100"}, {"gate", "RATE=1/16;DEPTH=0;SMOOTH=5"}},
     {{"GTE", "GATE 1/16", {{"gate", "DEPTH", 1.0f}}},
      {"FST", "GATE 1/32", {{"gate", "DEPTH", 1.0f}, {"gate", "RATE", -0.17f}}},
      {"SLO", "GATE 1/8", {{"gate", "DEPTH", 1.0f}, {"gate", "RATE", 0.17f}}},
      {"BIT", "FEWER BITS", {{"crush", "BITS", -0.92f}}},
      {"RTE", "LOWER RATE", {{"crush", "RATE", -0.85f}}},
      {"DRP", "DROPOUTS", {{"crush", "DROPOUT", 0.7f}}},
      {"STT", "STUTTER", {{"grains", "WET", 1.0f}, {"grains", "PATTERN", 0.8f}, {"grains", "SIZE", 0.3f}}},
      {"REV", "BACKWARDS", {{"grains", "WET", 1.0f}, {"grains", "R.REV", 1.0f}}},
      {"SCA", "SCATTER", {{"grains", "WET", 0.9f}, {"grains", "SPRAY", 0.9f}, {"grains", "R.PITCH", 0.3f}}},
      {"UP", "OCTAVE UP", {{"pitch", "WET", 1.0f}, {"pitch", "TUNE", 0.25f}}},
      {"DWN", "OCTAVE DOWN", {{"pitch", "WET", 1.0f}, {"pitch", "TUNE", -0.25f}}},
      {"RNG", "METAL", {{"comb", "WET", 0.8f}}}}},
    {"LO-FI", "OLD TAPE",
     {{"wow", "WOW=0;FLUTTER=0;SAT=20;AGE=10;NOISE=0"}, {"shaper", "DRIVE=5;SHAPE=TANH"}, {"crush", "BITS=16;RATE=44100"},
      {"filter", "TYPE=BP;CUTOFF=1500;RESO=20;DRIVE=15;WET=0"}, {"chorus", "RATE=0.4;DELAY=3;WET=0"}, {"room", "SIZE=35;WET=0"}},
     {{"WOW", "SLOW WARP", {{"wow", "WOW", 0.75f}}},
      {"FLT", "FLUTTER", {{"wow", "FLUTTER", 0.8f}}},
      {"AGE", "WORN TAPE", {{"wow", "AGE", 0.8f}, {"wow", "WOW", 0.3f}}},
      {"DST", "HISS", {{"wow", "NOISE", 0.5f}, {"wow", "AGE", 0.3f}}},
      {"SAT", "SATURATE", {{"shaper", "DRIVE", 0.4f}}},
      {"TEL", "TELEPHONE", {{"filter", "WET", 1.0f}}},
      {"BIT", "FEWER BITS", {{"crush", "BITS", -0.85f}}},
      {"RTE", "LOWER RATE", {{"crush", "RATE", -0.75f}}},
      {"CHO", "CHORUS", {{"chorus", "WET", 0.55f}}},
      {"DRF", "SEASICK", {{"chorus", "WET", 0.6f}, {"chorus", "DEPTH", 0.55f}, {"wow", "WOW", 0.4f}}},
      {"ROM", "SMALL ROOM", {{"room", "WET", 0.5f}}},
      {"OLD", "OLD RECORD", {{"wow", "WOW", 0.35f}, {"wow", "NOISE", 0.3f}, {"filter", "WET", 0.7f}, {"crush", "RATE", -0.4f}}}}},
    {"SPACE", "REVERBS",
     {{"resonator", "WET=0;RESO=45"}, {"grains", "WET=0;SIZE=65;R.RATE=25"}, {"chorus", "RATE=0.3;DELAY=3;WET=0"},
      {"delay", "TIME=3/16;FDBK=45;WET=0"}, {"reverb", "SIZE=80;DECAY=4;WET=0"}},
     {{"RVB", "REVERB", {{"reverb", "WET", 0.5f}}},
      {"LNG", "HUGE REVERB", {{"reverb", "WET", 0.4f}, {"reverb", "DECAY", 0.4f}}},
      {"FAR", "ALL REVERB", {{"reverb", "WET", 0.75f}}},
      {"DLY", "DELAY", {{"delay", "WET", 0.45f}}},
      {"FBK", "DELAY BUILDS", {{"delay", "WET", 0.4f}, {"delay", "FDBK", 0.42f}}},
      {"DRF", "DRIFTING", {{"delay", "WET", 0.4f}, {"delay", "MOD", 0.7f}, {"reverb", "WET", 0.3f}}},
      {"CLD", "CLOUD", {{"grains", "WET", 0.7f}, {"grains", "SPRAY", 0.5f}}},
      {"SHM", "SHIMMER", {{"grains", "WET", 0.5f}, {"grains", "PITCH", 0.25f}, {"reverb", "WET", 0.4f}}},
      {"SMR", "SMEAR", {{"grains", "WET", 0.9f}, {"grains", "SIZE", 0.35f}, {"grains", "SPRAY", 0.8f}, {"reverb", "WET", 0.25f}}},
      {"CHO", "CHORUS", {{"chorus", "WET", 0.5f}}},
      {"TUN", "IN TUNE", {{"resonator", "WET", 0.5f}}},
      {"GLS", "GLASS", {{"resonator", "WET", 0.4f}, {"resonator", "PITCH", 0.25f}, {"reverb", "WET", 0.25f}}}}},
    {"FILTERS", "SWEEPS",
     {{"filter", "TYPE=HP;CUTOFF=20;RESO=20"}, {"lowpass", "CUTOFF=20000;RESO=15;DRIVE=0"}, {"phaser", "RATE=0.3;DEPTH=60;FDBK=30;WET=0"}, {"flanger", "RATE=0.2;DEPTH=60;FDBK=50;WET=0"}, {"room", "SIZE=40;WET=0"}},
     {{"LP", "CLOSE DOWN", {{"lowpass", "CUTOFF", -0.65f}}},
      {"HP", "OPEN UP", {{"filter", "CUTOFF", 0.6f}}},
      {"BND", "NARROW BAND", {{"filter", "CUTOFF", 0.45f}, {"lowpass", "CUTOFF", -0.4f}}},
      {"SNG", "CLOSE, SING", {{"lowpass", "CUTOFF", -0.55f}, {"lowpass", "RESO", 0.6f}}},
      {"WSL", "OPEN, WHISTLE", {{"filter", "CUTOFF", 0.55f}, {"filter", "RESO", 0.6f}}},
      {"DRT", "DIRTY LOW", {{"lowpass", "CUTOFF", -0.55f}, {"lowpass", "DRIVE", 0.8f}}},
      {"PHS", "PHASER", {{"phaser", "WET", 0.6f}}},
      {"PHF", "PHASER, FAST", {{"phaser", "WET", 0.6f}, {"phaser", "RATE", 0.45f}}},
      {"FLG", "FLANGER", {{"flanger", "WET", 0.55f}}},
      {"JET", "JET PLANE", {{"flanger", "WET", 0.6f}, {"flanger", "FDBK", 0.35f}, {"flanger", "DEPTH", 0.3f}}},
      {"UND", "UNDER WATER", {{"lowpass", "CUTOFF", -0.6f}, {"phaser", "WET", 0.6f}}},
      {"WAL", "THROUGH A WALL", {{"lowpass", "CUTOFF", -0.62f}, {"room", "WET", 0.4f}}}}},
    {"BUILD UPS", "AND DROPS",
     {{"filter", "TYPE=HP;CUTOFF=20;RESO=10"}, {"gate", "RATE=1/8;DEPTH=0;SMOOTH=5"}, {"delay", "TIME=1/8;FDBK=50;WET=0"}, {"reverb", "SIZE=80;DECAY=5;WET=0"}, {"transient", "ATTACK=0;SUSTAIN=0"}},
     {{"RSE", "THIN AND WET", {{"filter", "CUTOFF", 0.6f}, {"reverb", "WET", 0.45f}}},
      {"G8", "PULSE 1/8", {{"gate", "DEPTH", 1.0f}}},
      {"G16", "PULSE 1/16", {{"gate", "DEPTH", 1.0f}, {"gate", "RATE", -0.17f}}},
      {"G32", "PULSE 1/32", {{"gate", "DEPTH", 1.0f}, {"gate", "RATE", -0.33f}}},
      {"TNS", "TENSION", {{"filter", "CUTOFF", 0.5f}, {"gate", "DEPTH", 0.8f}, {"reverb", "WET", 0.3f}}},
      {"ECH", "ECHO OUT", {{"delay", "WET", 0.5f}, {"delay", "FDBK", 0.35f}}},
      {"WSH", "WASH OUT", {{"reverb", "WET", 0.7f}, {"reverb", "DECAY", 0.3f}}},
      {"LOW", "NO BASS", {{"filter", "CUTOFF", 0.35f}}},
      {"DRY", "SHORT AND DRY", {{"transient", "SUSTAIN", -0.45f}}},
      {"HIT", "HARDER HITS", {{"transient", "ATTACK", 0.35f}}},
      {"RNG", "LET IT RING", {{"transient", "SUSTAIN", 0.4f}}},
      {"LFT", "LIFT OFF", {{"filter", "CUTOFF", 0.65f}, {"delay", "WET", 0.4f}, {"reverb", "WET", 0.5f}}}}},
    {"HEAVY", "DRIVE",
     {{"drive", "DRIVE=5;COMPRESS=0"}, {"fold", "CUTOFF=20000;RESO=10;FOLD=0;WET=0"}, {"shaper", "DRIVE=0;SHAPE=CLIP;WET=100"}, {"crush", "BITS=16;RATE=44100"}, {"comp", "THRESH=-10;RATIO=4:1;MAKEUP=0;MIX=100"}, {"room", "SIZE=25;DECAY=0.6;WET=0"}},
     {{"DRV", "DRIVE", {{"drive", "DRIVE", 0.5f}}},
      {"SMH", "SMASHED", {{"drive", "COMPRESS", 0.7f}, {"drive", "DRIVE", 0.2f}}},
      {"FLD", "FOLDED", {{"fold", "WET", 0.7f}, {"fold", "FOLD", 0.6f}}},
      {"BIT", "EIGHT BITS", {{"crush", "BITS", -0.55f}}},
      {"CLP", "CLIPPED", {{"shaper", "DRIVE", 0.45f}}},
      {"PMP", "PUMPING", {{"comp", "THRESH", -0.35f}}},
      {"GRT", "GRIT", {{"drive", "DRIVE", 0.3f}, {"crush", "RATE", -0.4f}}},
      {"FUZ", "FUZZ", {{"fold", "WET", 0.8f}, {"fold", "FOLD", 0.4f}, {"fold", "DRIVE", 0.6f}}},
      {"BOX", "IN A BOX", {{"room", "WET", 0.45f}, {"drive", "DRIVE", 0.3f}}},
      {"RAW", "RAW DIGITAL", {{"crush", "BITS", -0.7f}, {"crush", "RATE", -0.6f}}},
      {"HOT", "TOO HOT", {{"drive", "DRIVE", 0.7f}, {"shaper", "DRIVE", 0.3f}}},
      {"WRK", "WRECKED", {{"crush", "BITS", -0.7f}, {"drive", "DRIVE", 0.5f}, {"room", "WET", 0.3f}}}}},
    {"WIDE", "MOVEMENT",
     {{"chorus", "RATE=0.5;DELAY=6;SPREAD=100;WET=0"}, {"phaser", "RATE=0.4;DEPTH=55;WET=0"}, {"pitch", "TUNE=0;SPREAD=60;WET=0"}, {"delay", "TIME=1/4;FDBK=35;WET=0"}, {"plate", "DECAY=2;WET=0"}},
     {{"WID", "WIDER", {{"chorus", "WET", 0.5f}}},
      {"DBL", "DOUBLED", {{"pitch", "WET", 0.5f}, {"pitch", "FINE", 0.12f}}},
      {"SWR", "SWIRL", {{"phaser", "WET", 0.55f}}},
      {"DTN", "OUT OF TUNE", {{"pitch", "WET", 0.5f}, {"pitch", "FINE", 0.4f}}},
      {"5TH", "A FIFTH OVER", {{"pitch", "WET", 0.5f}, {"pitch", "TUNE", 0.1458f}}},
      {"OCT", "OCTAVE OVER", {{"pitch", "WET", 0.5f}, {"pitch", "TUNE", 0.25f}}},
      {"SUB", "OCTAVE UNDER", {{"pitch", "WET", 0.5f}, {"pitch", "TUNE", -0.25f}}},
      {"DLY", "QUARTER DELAY", {{"delay", "WET", 0.4f}}},
      {"PLT", "PLATE", {{"plate", "WET", 0.4f}}},
      {"ENS", "ENSEMBLE", {{"chorus", "WET", 0.6f}, {"chorus", "DEPTH", 0.4f}, {"pitch", "WET", 0.3f}, {"pitch", "FINE", 0.1f}}},
      {"DRM", "DREAMY", {{"chorus", "WET", 0.5f}, {"plate", "WET", 0.4f}, {"delay", "WET", 0.25f}}},
      {"SPN", "SPINNING", {{"phaser", "WET", 0.6f}, {"phaser", "RATE", 0.6f}, {"chorus", "WET", 0.4f}}}}},
    {"ROBOTS", "PITCH, METAL",
     {{"shifter", "SHIFT=0;WET=0"}, {"comb", "FREQ=220;FDBK=70;WET=0"}, {"resonator", "RESO=60;WET=0"}, {"crush", "BITS=16;RATE=44100"}, {"delay", "TIME=1/16;FDBK=60;WET=0"}},
     {{"BOT", "ROBOT", {{"comb", "WET", 0.8f}, {"comb", "FDBK", 0.15f}}},
      {"UP", "UP AN OCTAVE", {{"shifter", "WET", 1.0f}, {"shifter", "SHIFT", 0.25f}}},
      {"DWN", "DOWN AN OCTAVE", {{"shifter", "WET", 1.0f}, {"shifter", "SHIFT", -0.25f}}},
      {"CLB", "CLIMBING", {{"shifter", "WET", 0.7f}, {"shifter", "SHIFT", 0.0417f}, {"shifter", "FDBK", 0.7f}}},
      {"FAL", "FALLING", {{"shifter", "WET", 0.7f}, {"shifter", "SHIFT", -0.0417f}, {"shifter", "FDBK", 0.7f}}},
      {"TIN", "TIN CAN", {{"comb", "WET", 0.6f}, {"comb", "FREQ", 0.25f}}},
      {"PIP", "LONG PIPE", {{"comb", "WET", 0.7f}, {"comb", "FREQ", -0.15f}, {"comb", "FDBK", 0.22f}}},
      {"BEL", "BELLS", {{"resonator", "WET", 0.6f}, {"resonator", "PITCH", 0.25f}}},
      {"GRD", "GROWLING", {{"resonator", "WET", 0.5f}, {"resonator", "PITCH", -0.25f}, {"crush", "RATE", -0.4f}}},
      {"DIG", "DIGITAL", {{"crush", "BITS", -0.75f}, {"crush", "RATE", -0.6f}}},
      {"MCH", "MACHINE GUN", {{"delay", "WET", 0.55f}, {"delay", "FDBK", 0.3f}}},
      {"BRK", "BREAKING UP", {{"crush", "DROPOUT", 0.6f}, {"shifter", "WET", 0.4f}, {"shifter", "SHIFT", -0.1f}}}}},
};
const int kPadSetCount = static_cast<int>(sizeof kPadSets / sizeof kPadSets[0]);

const Chain kChains[] = {
    {"DUB", {{"drive", "DRIVE=25;COMPRESS=30;WET=70"}, {"echo", "TIME=3/16;DELAY=40;FEEDBACK=62;REVERB=15;TONE=-25"}}},
    {"SHIMMER", {{"grains", "PITCH=12;SIZE=70;SPRAY=30;WET=35;R.REV=0"}, {"resonator", "RESO=35;WET=20"}, {"echo", "DELAY=15;REVERB=45;SIZE=90;DECAY=80"}}},
    {"CLOUDS", {{"grains", "RATE=1/8;SIZE=85;CONTOUR=80;SPRAY=60;WET=55;R.PITCH=0"}, {"reverb", "SIZE=90;DECAY=7;WET=38"}}},
    {"WIDE ROOM", {{"chorus", "DELAY=3;DEPTH=35;SPREAD=100;WET=40"}, {"room", "SIZE=45;DECAY=1.1;WET=22"}}},
    {"TAPE", {{"wow", "WOW=20;FLUTTER=12;SAT=12;AGE=45;NOISE=4"}, {"shaper", "DRIVE=8;SHAPE=TANH;WET=50"}, {"lowpass", "CUTOFF=6500;RESO=10;DRIVE=10"}}},
    {"PUNCH", {{"transient", "ATTACK=45;SUSTAIN=-15"}, {"comp", "THRESH=-20;RATIO=4:1;ATTACK=20;RELEASE=90;MAKEUP=4;MIX=80"}}},
    {"SMASH", {{"drive", "DRIVE=55;COMPRESS=40;WET=80"}, {"comp", "THRESH=-26;RATIO=8:1;ATTACK=8;RELEASE=80;MAKEUP=8"}, {"eq", "LOW=2;MID=-2;HIGH=1"}}},
    {"CRUNCH", {{"crush", "BITS=9;RATE=14000"}, {"lowpass", "CUTOFF=5200;RESO=25;DRIVE=15"}}},
    {"RADIO", {{"filter", "TYPE=BP;CUTOFF=1400;RESO=25;DRIVE=10"}, {"shaper", "DRIVE=15;SHAPE=CLIP"}, {"room", "SIZE=20;DECAY=0.5;WET=15"}}},
    {"CHOPPED", {{"gate", "RATE=1/16;PATTERN=P3;DEPTH=90"}, {"delay", "TIME=3/16;FDBK=45;WET=30"}}},
    {"SWIRL", {{"phaser", "RATE=0.2;DEPTH=60;WET=50"}, {"delay", "TIME=1/4;FDBK=40;MOD=30;WET=25"}, {"reverb", "SIZE=70;DECAY=3;WET=25"}}},
    {"IN TUNE", {{"resonator", "RESO=55;DECAY=55;WET=30"}, {"plate", "DECAY=3;WET=20"}}},
};
const int kChainCount = static_cast<int>(sizeof kChains / sizeof kChains[0]);

int pad_set_named(std::string_view name) {
  for (int i = 0; i < kPadSetCount; ++i) if (name == kPadSets[i].name) return i;
  return 0;
}

std::unique_ptr<dsp::Device> make_rack_fx(const RackFx& fx) {
  auto d = dsp::make_device(fx.id);
  std::string_view rest = fx.settings;
  while (d && !rest.empty()) {
    const auto end = rest.find(';');
    const auto one = rest.substr(0, end);
    rest = end == std::string_view::npos ? std::string_view{} : rest.substr(end + 1);
    const auto eq = one.find('=');
    const std::string label(one.substr(0, eq)), value(one.substr(eq + 1));
    const int i = params::param_index(d->spec(), label.c_str());
    if (i < 0) continue;
    const auto& p = d->spec().params[i];
    if (!p.names) { d->set(i, params::to_norm(p, std::strtof(value.c_str(), nullptr))); continue; }
    for (int k = 0; k < p.count; ++k) if (value == p.names[k]) d->set(i, p.count > 1 ? static_cast<float>(k) / static_cast<float>(p.count - 1) : 0.0f);
  }
  return d;
}

}  // namespace magpie::engine
