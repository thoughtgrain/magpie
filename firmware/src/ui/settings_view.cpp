// Settings pages, the MENU, RECALL and the settings file.
//
//   MIDI CONFIG   SHIFT + pad 8      ports, channels, notes out, clock, thru, program
//                                    change, MIDI LEARN, knob and fader takeover
//   INPUT CONFIG  SHIFT + SAMPLE     which inputs, gain, monitoring
//   METRONOME     SHIFT + TAP TEMPO  click, level, count-in, rec quantize
//   RECORDING     MENU, SETTINGS     how long a take is, quantize, stems
//   MENU          SHIFT + ENCODER PUSH: every SHIFT job by name, in groups, HELP first, so
//                 nothing on this panel is reachable only by a pad
//
// A settings page is a list: the ENCODER (or −/+) picks a line, K1 sets it directly,
// push or B3 steps it on, B2 steps it back, B1 closes. Every change is saved to
// MAGPIE/settings.txt on the card at once.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>

#include "dsp/sources.hpp"
#include "engine/files.hpp"
#include "ui/app.hpp"
#include "ui/palette.hpp"

namespace magpie {
using surface::Button;

namespace {
std::string settings_path() { return files::sd_root() + "/MAGPIE/settings.txt"; }

// Two levels: what it's about, then the job. All of them in one list was over fifty lines, in no order anyone could learn.
struct MenuItem { const char* label; const char* how; int code; };  // code: 1-16 a SHIFT pad, 100+ the rest
struct MenuGroup { const char* label; const char* about; std::vector<MenuItem> items; int code = 0; };  // no items: it's a job itself
const std::vector<MenuGroup>& menu() {
  static const std::vector<MenuGroup> all = {
      {"HELP", "S+PUSH", {}, 100},
      {"UNDO", "S+ −", {}, 150},
      {"REDO", "S+ +", {}, 151},
      {"PROJECT", "NEW, SAVE, SONG", {{"NEW PROJECT", "", 140}, {"SAVE OR LOAD", "S+PAD 16", 16}, {"SONG", "S+PAD 12", 12}, {"SCENES", "SEQ AGAIN", 122},
          {"EXPORT THE SONG", "", 136}, {"RECORD THE SONG", "MIX, S+B3", 133}}},
      {"SOUND", "THIS TRACK'S", {{"PRESETS", "S+B3", 114}, {"TOUCH", "SOUND, B2", 108}, {"SECOND SOUND", "SOUND, B2x2", 112}, {"THE OTHER SOUND: A, B", "BANK+PAD 5-8", 143}, {"LEAN: PRESSURE", "SOUND, B2x3", 113},
          {"ENVELOPE", "SOUND, B2x4", 117}, {"EQ: THIS SOUND", "SOUND, B2x5", 127}, {"SCALE", "16 LEVELS,K2", 126}, {"YOUR TUNINGS", "", 118}, {"YOUR WAVETABLES", "", 119},
          {"SOUND TO ALL SCENES", "SEQ,S+B2", 111}, {"SOUND TO FILE", "", 131}, {"MODULATORS", "S+PAD 15", 15}, {"COPY OR PASTE", "S+ERASE", 155}, {"CLEAR TRACK", "ERASE+BANK", 124}}},
      {"STEPS", "THE PATTERN", {{"GEN: WRITES STEPS", "STEPS, S+B3", 152}, {"PATTERN PAGE", "STEPS, B1x3", 153}, {"KEEP WHAT I PLAYED", "S+SEQ REC", 154}, {"STEP EDIT", "S+SEQ", 123}, {"MOVE STEPS LATER", "S+ENCODER", 144}, {"MOVE STEPS EARLIER", "S+ENCODER", 145}, {"TIME CORRECT", "S+PAD 14", 14}, {"PATTERN ×2", "S+PAD 3", 3}, {"PATTERN ÷2", "S+PAD 2", 2},
          {"DOUBLE SPEED", "S+PAD 7", 7}, {"HALF SPEED", "S+PAD 6", 6}, {"SLICES TO STEPS", "", 137}, {"FILL", "STEPS, S+B1", 156}, {"COPY OR PASTE", "S+ERASE", 155}, {"CLEAR STEPS", "ERASE+SEQ", 125}}},
      {"PLAYING", "PADS, FADER", {{"CONTINUE", "S+PLAY", 106}, {"FLEX BEAT", "S+PAD FX", 104}, {"ARP TRIPLETS", "S+REPEAT", 157}, {"CHOP: NOTE ON", "S+CHOP", 161}, {"FADER ON THIS SCREEN", "S+PAD 9", 9}, {"FULL LEVEL", "S+PAD 1", 1}, {"UNMUTE ALL", "S+MUTE", 107}}},
      {"SAMPLES AND TAPE", "RECORDING", {{"RECALL", "S+SMP REC", 105}, {"RESAMPLE", "S+PAD 11", 11}, {"TRIM", "S+PAD 13", 13}, {"REVERSE", "S+LOOP", 159}, {"SAVE THE SAMPLE", "S+SMP SEL", 160},
          {"PRESS TO TAPE", "LOOP x2", 109}, {"LIFT FROM TAPE", "SMP REC,B2", 110}, {"TAPE TO KIT", "RECORD,S+B3", 132}}},
      {"MIX", "THE WHOLE SONG", {{"EQ: THE WHOLE MIX", "MUTE, B2x2", 128}, {"MAIN PRESETS", "MUTE, B2, B3", 129}, {"MAIN COMPRESSOR", "S+PAD 5", 5}, {"OTT", "MUTE, B2x3", 130}}},
      {"SETTINGS", "KEPT ON THE CARD", {{"TEXT AND TOUCH", "SCREEN, PADS", 121}, {"METRONOME", "S+TAP", 103}, {"METER: 3/4, 7/8", "S+TAP", 162}, {"RECORDING", "LENGTH, STEMS", 141}, {"FADER", "EACH SCREEN", 142}, {"INPUT CONFIG", "S+SAMPLE", 102},
          {"MIDI CONFIG", "S+PAD 8", 101}}},
      {"SYSTEM", "CARD, POWER", {{"READ MODULES AGAIN", "", 115}, {"MEASURE DSP", "", 120}, {"SOUND CORES: 1 OR 3", "", 138}, {"COMPARE CORES", "", 139}, {"BACK TO AKAI'S OS", "HOLD S+STOP", 116}, {"SWITCH OFF", "POWER", 135}}},
  };
  return all;
}
}  // namespace

std::vector<App::Setting> App::settings(Page p) {  // engine lock held
  std::vector<Setting> out;
  auto choice = [&](std::string label, std::vector<std::string> names, std::function<int()> get, std::function<void(int)> set) {
    out.push_back({std::move(label), static_cast<int>(names.size()), std::move(get), std::move(set), [names](int v) { return names[static_cast<size_t>(std::clamp(v, 0, static_cast<int>(names.size()) - 1))]; }});
  };
  auto action = [&](std::string label, std::function<std::string(int)> text, std::function<void(int)> run) {
    out.push_back({std::move(label), 0, [] { return 0; }, std::move(run), std::move(text)});
  };
  const std::vector<std::string> takeover = {"CATCH", "SCALED", "INSTANT"};
  switch (p) {
    case Page::Midi: {
      {  // the three groups, then every port by its own name: which name is which jack isn't documented
        std::vector<std::string> names = {"TRS JACKS", "USB", "BOTH"};
        for (const auto& n : midi_.port_names) names.push_back(n);
        if (midi_.port == 3 && std::find(names.begin() + 3, names.end(), midi_.port_name) == names.end()) names.push_back(midi_.port_name);  // chosen, not plugged in
        choice("PORT", names,
               [this, names] { return midi_.port < 3 ? midi_.port : static_cast<int>(std::find(names.begin() + 3, names.end(), midi_.port_name) - names.begin()); },
               [this, names](int v) { midi_.port = std::min(v, 3); midi_.port_name = v >= 3 ? names[static_cast<size_t>(v)] : ""; });
      }
      choice("MIDI IN", {"PER TRACK", "ALL → FOCUS"}, [this] { return midi_.all_to_focus ? 1 : 0; }, [this](int v) { midi_.all_to_focus = v; });
      std::vector<std::string> chans;
      for (int c = 1; c <= 16; ++c) chans.push_back("CH " + std::to_string(c));
      for (int t = 0; t < engine::kTracks; ++t)
        choice("TRACK " + std::to_string(t + 1), chans, [this, t] { return e_.midi.channel[static_cast<size_t>(t)]; }, [this, t](int v) { e_.midi.channel[static_cast<size_t>(t)] = v; });
      choice("NOTES OUT", {"OFF", "PLAYED", "ALL"}, [this] { return e_.midi.notes_out; }, [this](int v) { e_.midi.notes_out = v; });
      choice("SYNC IN", {"OFF", "MIDI CLOCK", "MTC"}, [this] { return e_.midi.clock_in; }, [this](int v) { e_.midi.clock_in = v; });
      choice("SYNC OUT", {"OFF", "MIDI CLOCK", "MTC"}, [this] { return e_.midi.clock_out; }, [this](int v) { e_.midi.clock_out = v; });
      choice("MIDI THRU", {"OFF", "ON"}, [this] { return midi_.thru ? 1 : 0; }, [this](int v) { midi_.thru = v; });
      choice("PROGRAM CHANGE", {"OFF", "SCENES"}, [this] { return midi_.program_change ? 1 : 0; }, [this](int v) { midi_.program_change = v; });
      action("MIDI LEARN", [this](int) { return midi_.learning() ? std::string("TURN A KNOB") : std::to_string(midi_.bindings().size()) + " LEARNED"; },
             [this](int) {
               if (midi_.learning()) { midi_.cancel_learn(); say("LEARN OFF"); return; }
               midi_.arm_learn();
               list_ = ListState{};  // back to the screen, so a knob can be turned
               say("LEARN · TURN A KNOB, THEN MOVE A CONTROLLER", 2500);
             });
      action("FORGET LEARNED", [](int) { return std::string("DO IT"); }, [this](int) { midi_.clear_bindings(); say("FORGOT EVERY LEARNED CONTROLLER"); });
      choice("KNOB TAKEOVER", takeover, [this] { return static_cast<int>(take_knobs_); }, [this](int v) { take_knobs_ = static_cast<Takeover>(v); for (auto& k : knob_) k = Pickup{}; });
      choice("FADER TAKEOVER", takeover, [this] { return static_cast<int>(take_fader_); }, [this](int v) { take_fader_ = static_cast<Takeover>(v); fader_pick_ = Pickup{}; });
      break;
    }
    case Page::Input: {
      choice("INPUT", {"STEREO", "LEFT", "RIGHT", "L+R MONO"}, [this] { return e_.input_mode; }, [this](int v) { e_.input_mode = v; });
      std::vector<std::string> gains;
      for (int g = -12; g <= 24; ++g) gains.push_back((g > 0 ? "+" : "") + std::to_string(g) + " dB");
      choice("GAIN", gains, [this] { return static_cast<int>(std::lround(e_.input_gain_db)) + 12; }, [this](int v) { e_.input_gain_db = static_cast<float>(v - 12); });
      for (int t = 0; t < engine::kTracks; ++t)
        choice("MONITOR " + std::to_string(t + 1), {"OFF", "ON"}, [this, t] { return e_.track(t).mix.monitor ? 1 : 0; }, [this, t](int v) { e_.track(t).mix.monitor = v; });
      break;
    }
    case Page::Ease: {
      choice("TEXT SIZE", {"NORMAL", "LARGE"}, [this] { return large_ ? 1 : 0; }, [this](int v) { large_ = v; });
      choice("SCREEN", {"DARK", "PALE"}, [] { return palette::dark ? 0 : 1; }, [](int v) { palette::dark = v == 0; });
      choice("PAD TOUCH", {"LIGHT", "NORMAL", "FIRM"}, [this] { return pad_touch_; }, [this](int v) { pad_touch_ = v; });
      choice("FULL LEVEL", {"OFF", "ON"}, [this] { return full_level_ ? 1 : 0; }, [this](int v) { full_level_ = v; });
      choice("SHIFT AND ERASE", {"HOLD", "TAP"}, [this] { return tap_shift_ ? 1 : 0; }, [this](int v) { tap_shift_ = v; });
      choice("DRUM ROWS IN STEPS", {"ALL", "4", "2", "1"}, [this] { return step_rows_ == 4 ? 1 : step_rows_ == 2 ? 2 : step_rows_ == 1 ? 3 : 0; }, [this](int v) { static constexpr int kRows[] = {0, 4, 2, 1}; step_rows_ = kRows[v]; });
      choice("SCREEN READER", {"OFF", "ON"}, [this] { return midi_.speak ? 1 : 0; }, [this](int v) { midi_.speak = v; speaker_.from_the_top(); });
      choice("STEPS FOLLOW", {"OFF", "ALWAYS", "AFTER 2 S", "AFTER 4 S", "AFTER 8 S"}, [this] { return follow_; }, [this](int v) { follow_ = v; });
      choice("NEW TRACKS", {"NO EFFECTS", "CLASSIC FOUR"}, [] { return engine::Engine::classic_tracks ? 1 : 0; }, [this](int v) { engine::Engine::classic_tracks = v; e_.dress_tracks(); if (view_ == View::Effects) land_on_effects(); });
      break;
    }
    case Page::Fader: {
      static constexpr const char* kPlaces[] = {"SOUND", "STEPS", "PERFORM", "EFFECTS", "MODULATORS", "MIX", "SCENES", "RECORD"};
      const std::vector<std::string> jobs = {"LEVEL", "MORPH", "MACRO", "APX", "MAIN LEVEL", "VELOCITY", "WET", "MOD AMOUNT", "MOD RATE", "MODULATOR", "TAPE LEVEL"};
      for (size_t i = 0; i < static_cast<size_t>(kFaderPlaces); ++i)
        choice(kPlaces[i], jobs, [this, i] { return static_cast<int>(fader_jobs_[i]); }, [this, i](int v) { fader_jobs_[i] = static_cast<FaderJob>(v); fader_pick_ = Pickup{}; });
      action("THE LEVEL EVERYWHERE", [](int) { return std::string("DO IT"); }, [this](int) { fader_jobs_.fill(FaderJob::Level); fader_pick_ = Pickup{}; say("THE FADER IS THE TRACK'S LEVEL ON EVERY SCREEN"); });
      action("AS THEY CAME", [](int) { return std::string("DO IT"); }, [this](int) { fader_jobs_ = kFaderStart; fader_pick_ = Pickup{}; say("EVERY SCREEN HAS ITS OWN AGAIN"); });
      break;
    }
    case Page::Record: {
      choice("STEP WRITING SKIPS", {"NONE", "1 STEP", "2 STEPS", "3 STEPS", "RANDOM", "TO SUIT"}, [this] { return write_skip_; }, [this](int v) { write_skip_ = v; });
      choice("REC LENGTH", {"AUTO", "PATTERN", "AS PLAYED"}, [this] { return e_.rec_length; }, [this](int v) { e_.rec_length = v; });
      choice("REC QUANTIZE", {"OFF", "ON"}, [this] { return e_.rec_quantize ? 1 : 0; }, [this](int v) { e_.rec_quantize = v; });
      choice("STEMS", {"OFF", "FINISHED", "PLAIN"}, [this] { return stems_on_; }, [this](int v) { stems_on_ = v; });
      break;
    }
    case Page::Metronome: {
      choice("CLICK", {"OFF", "ON"}, [this] { return e_.metronome ? 1 : 0; }, [this](int v) { e_.metronome = v; });
      std::vector<std::string> lv;
      for (int l = 0; l <= 10; ++l) lv.push_back(std::to_string(l * 10) + "%");
      choice("LEVEL", lv, [this] { return static_cast<int>(std::lround(e_.metro_level * 10)); }, [this](int v) { e_.metro_level = static_cast<float>(v) / 10.0f; });
      choice("COUNT-IN", {"OFF", "1 BAR"}, [this] { return count_in_ ? 1 : 0; }, [this](int v) { count_in_ = v; });
      std::vector<std::string> meters;
      for (const auto& mt : engine::kMeters) meters.push_back(mt.name);
      choice("METER", meters, [this] { return e_.meter(); }, [this](int v) { e_.set_meter(v); });
      break;
    }
  }
  return out;
}

void App::open_settings(Page p) {
  auto g = e_.lock();
  page_open_ = p;
  list_ = ListState{};
  list_.mode = ListState::Mode::Settings;
  list_.title = p == Page::Midi ? "MIDI CONFIG" : p == Page::Ease ? "TEXT AND TOUCH" : p == Page::Input ? "INPUT CONFIG" : p == Page::Record ? "RECORDING" : p == Page::Fader ? "FADER" : "METRONOME";
  refresh_settings();
  for (auto& k : knob_) k = Pickup{};
}

// The button that opened a page of settings closes it too.
void App::toggle_settings(Page p) {
  if (list_.mode == ListState::Mode::Settings && page_open_ == p) { auto g = e_.lock(); list_ = ListState{}; midi_.cancel_learn(); return; }
  open_settings(p);
}

void App::refresh_settings() {  // engine lock held
  const auto ss = settings(page_open_);
  list_.items.clear(); list_.notes.clear(); list_.ids.clear(); list_.flags.clear();
  for (const auto& st : ss) {
    list_.items.push_back(st.label);
    list_.notes.push_back(st.text(st.get()));
    list_.ids.push_back(st.label);
    list_.flags.push_back(0);
  }
  list_.index = std::clamp(list_.index, 0, std::max(0, static_cast<int>(list_.items.size()) - 1));
}

void App::settings_step(int dir) {  // engine lock held
  auto ss = settings(page_open_);
  if (ss.empty()) return;
  auto& st = ss[static_cast<size_t>(list_.index)];
  if (st.count == 0) { st.set(0); if (list_.mode == ListState::Mode::Settings) refresh_settings(); save_settings(); return; }
  const int v = ((st.get() + dir) % st.count + st.count) % st.count;
  st.set(v);
  refresh_settings();
  say(st.label + " · " + st.text(v), 900);
  save_settings();
}

void App::settings_knob(float pos01) {  // engine lock held
  auto ss = settings(page_open_);
  if (ss.empty()) return;
  auto& st = ss[static_cast<size_t>(list_.index)];
  if (st.count == 0) return;
  const int v = std::clamp(static_cast<int>(pos01 * static_cast<float>(st.count)), 0, st.count - 1);
  if (v == st.get()) return;
  st.set(v);
  refresh_settings();
  save_settings();
}

void App::open_menu() {
  auto g = e_.lock();
  list_ = ListState{};
  list_.mode = ListState::Mode::Menu;
  list_.title = "S = SHIFT";
  menu_group_ = -1;
  for (const auto& m : menu()) { list_.items.push_back(m.label); list_.notes.push_back(m.about); list_.ids.push_back(m.label); list_.flags.push_back(0); }
}

// B1 in a group goes back to the groups, with the cursor where it was.
void App::menu_back() {  // engine lock held
  const int was = menu_group_;
  list_ = ListState{};
  if (was < 0) return;
  list_.mode = ListState::Mode::Menu;
  list_.title = "S = SHIFT";
  menu_group_ = -1;
  for (const auto& m : menu()) { list_.items.push_back(m.label); list_.notes.push_back(m.about); list_.ids.push_back(m.label); list_.flags.push_back(0); }
  list_.index = was;
}

void App::menu_select(int i) {
  if (menu_group_ < 0) {
    if (i < 0 || i >= static_cast<int>(menu().size())) return;
    const auto& group = menu()[static_cast<size_t>(i)];
    if (group.items.empty()) { if (group.code != 100) { auto g = e_.lock(); list_ = ListState{}; } menu_do(group.code); return; }
    auto g = e_.lock();
    list_ = ListState{};
    list_.mode = ListState::Mode::Menu;
    list_.title = group.label;
    menu_group_ = i;
    for (const auto& m : group.items) { list_.items.push_back(m.label); list_.notes.push_back(m.how); list_.ids.push_back(m.label); list_.flags.push_back(0); }
    return;
  }
  const auto& items = menu()[static_cast<size_t>(menu_group_)].items;
  if (i >= 0 && i < static_cast<int>(items.size())) menu_do(items[static_cast<size_t>(i)].code);
}

void App::menu_do(int code) {
  if (code <= 16) { shift_pad(code); return; }
  switch (code) {
    case 100: help_ = true; help_hit_.clear(); help_title_.clear(); help_body_.clear(); say("HELP ON · PRESS ANYTHING"); break;
    case 101: open_settings(Page::Midi); break;
    case 102: open_settings(Page::Input); break;
    case 103: open_settings(Page::Metronome); break;
    case 162: { open_settings(Page::Metronome); auto g = e_.lock(); list_.index = 3; break; }  // METER
    case 121: open_settings(Page::Ease); break;
    case 141: open_settings(Page::Record); break;
    case 142: open_settings(Page::Fader); break;
    case 143: swap_sound(t_); break;
    case 144: case 145: { auto g = e_.lock(); move_steps(code == 144 ? 1 : -1, true); break; }
    case 140: ask_new(); break;
    case 150: undo(false); break;
    case 151: undo(true); break;
    case 152: {
      if (view_ != View::Step) open_steps(step_edit_);
      auto g = e_.lock();
      list_ = ListState{};
      if (!step_sequenced()) { say("NO STEPS ON THIS TRACK", 900); break; }
      gen_page_ = true; step_vals_ = step_note_ = false;
      for (auto& k : knob_) k = Pickup{};
      break;
    }
    case 153: { bool steps; { auto g = e_.lock(); steps = step_sequenced(); } if (steps) show_pattern(); else say("NO STEPS ON THIS TRACK", 900); break; }
    case 154: shift_button(Button::SeqRecord); break;
    case 155: open_copy(); break;
    case 156: { auto g = e_.lock(); e_.fill = !e_.fill; say(e_.fill ? "FILL ON" : "FILL OFF"); break; }
    case 157: shift_button(Button::NoteRepeat); break;
    case 159: shift_button(Button::Loop); break;
    case 160: shift_button(Button::SampleSelect); break;
    case 161: shift_button(Button::Chop); break;
    case 122: if (view_ != View::Scene) set_view(View::Scene); break;
    case 123: open_steps(true); break;
    case 124: clear_track(); break;
    case 125: clear_steps(); break;
    case 126: { if (view_ != View::Sound) set_view(View::Sound); levels_type_ = 0; if (!levels_ || panel_ != Panel::Levels) toggle_panel(Panel::Levels); break; }
    case 104: if (view_ != View::Perform) set_view(View::Perform); flex_page_ = true; say("FLEX BEAT · HOLD PADS 1-8 · OR PUSH", 1200); break;
    case 105: recall_take(); break;
    case 106: { auto g = e_.lock(); e_.resume(); say("CONTINUE", 700); break; }
    case 107: { auto g = e_.lock(); for (int t = 0; t < engine::kTracks; ++t) { e_.track(t).mix.mute = false; e_.track(t).mix.solo = false; } say("UNMUTE ALL"); break; }
    case 108: open_touch(); break;
    case 109: press_tape(); break;
    case 131: sound_to_file(); break;
    case 132: tape_to_kit(); break;
    case 136: open_export(); break;
    case 137: slices_to_steps(); break;
    case 135: power_pressed(); break;
case 133: { auto g = e_.lock(); toggle_song_record(g); break; }
    case 134: stems_on_ = (stems_on_ + 1) % 3; save_settings(); say(stems_on_ == 1 ? "FINISHED STEMS · WITH THE MIX'S EQ, OTT AND COMPRESSOR" : stems_on_ == 2 ? "PLAIN STEMS · WITHOUT THE MIX'S EFFECTS" : "STEMS OFF", 2200); break;
    case 110: lift_tape(); break;
    case 114: if (view_ != View::Sound) set_view(View::Sound); { auto g = e_.lock(); pos_ = 0; open_presets(); } break;
    case 115: {
      if (working()) break;
      scan_modules();
      int good = 0, bad = 0;
      for (const auto& en : modules::Library::get().entries()) (en.module || en.preset ? good : bad)++;
      say(std::to_string(good) + " SYNTHS AND EFFECTS FROM FILES" + (bad ? " · " + std::to_string(bad) + " WITH A MISTAKE: SEE THE LIST" : ""), 2000);
      break;
    }
    case 116: quit_ = true; break;  // shutdown() keeps the session first
    case 117: open_envelope(); break;
    case 127: open_eq(); break;
    case 128: case 129: case 130: set_view(View::Mix); { auto g = e_.lock(); mix_page_ = code == 130 ? 3 : 2; if (code == 129) open_main_presets(); } break;
    case 118: case 119: { auto g = e_.lock(); open_list(code == 118 ? ListState::Mode::Tuning : ListState::Mode::Table); break; }
    case 138: {
      if (comparing_ >= 0) { say("COMPARING · WAIT A MOMENT", 1200); break; }
      three_cores_ = e_.cores() == 1;
      e_.set_cores(three_cores_ ? 3 : 1);
      { auto g = e_.lock(); save_settings(); }
      say(three_cores_ ? "THE TRACKS SHARE THREE CORES" : "ALL THE SOUND IS ON ONE CORE", 2400);
      break;
    }
    case 139: compare_cores(); break;
    case 120: measuring_ = 0; measured_.clear(); say("MEASURING · THIS TAKES A FEW SECONDS", 1500); break;
    case 113: open_lean(); break;
    case 112: open_second(); break;
    case 111: { auto g = e_.lock(); sound_everywhere(); break; }
    default: break;
  }
}

// RECALL, as on stock: the input is always being kept, so a take you didn't arm is
// still there. The last 25 seconds (leading silence trimmed) land on the focused
// track, saved to the card so the project can find them again. A track whose engine
// takes no sample becomes a SAMPLER.
void App::recall_take() {
  auto g = e_.lock();
  std::vector<float> l, r;
  if (!e_.take_recall(l, r)) { say("RECALL · NOTHING HEARD IN THE LAST 25 S"); return; }
  auto* s = e_.track(t_).source();
  if (s && s->slots()) {}  // a synth from a file: into one of its samples. STRIKE: onto the drum last played
  else if (!s || !s->uses_sample() || s->id() == "stream" || s->id() == "looper") {
    if (!e_.replace(t_, 0, "sampler")) { say("RECALL · NOT ENOUGH DSP FOR A SAMPLER"); return; }
  }
  const int t = t_;
  g.unlock();
  std::string err, path = files::samples_dir() + "/" + files::free_name(files::samples_dir(), "RECALL-T" + std::to_string(t + 1) + "-", ".wav");
  const bool saved = files::save_wav(path, l, r, &err);
  auto smp = std::make_shared<dsp::Sample>();
  smp->l = std::move(l); smp->r = std::move(r);
  if (saved) smp->path = path;
  const double secs = static_cast<double>(smp->frames()) / dsp::kSr;
  g.lock();
  if (auto* now = e_.track(t).source(); now && now->uses_sample()) now->set_sample(smp);
  else if (now && now->slots()) { const int p = load_first(); const int k = p >= kSlot && p < kSlot + 1000 ? p - kSlot : 0; now->put_slot(k, smp); if (auto* st = dynamic_cast<dsp::Strike*>(now); st && !st->sampled(k)) st->fit(k); }
  char b[64];
  std::snprintf(b, sizeof b, "RECALLED %.1f S → TRACK %d%s", secs, t + 1, saved ? "" : " · NOT SAVED");
  say(b, 1800);
}

void App::next_tuning() {  // engine lock held
  auto* s = e_.track(t_).source();
  const int ti = s ? params::param_index(s->spec(), "TUNING") : -1;
  if (ti < 0) { say("TUNINGS: LATTICE, WAVETABLE, SWARM"); return; }
  const int c = s->spec().params[ti].count, cur = params::to_index(s->spec().params[ti], s->get(ti));
  s->set(ti, static_cast<float>((cur + 1) % c) / static_cast<float>(c - 1));
  say(std::string("TUNING ") + params::kTuningNames[(cur + 1) % c]);
}

/* ---------------------------------------------------------------- the settings file */

void App::save_settings() {  // engine lock held
  std::ostringstream o;
  o << "# MAGPIE settings: written by MAGPIE, safe to delete\n";
  o << midi_.to_text();
  o << "takeover2 " << static_cast<int>(take_knobs_) << ' ' << static_cast<int>(take_fader_) << '\n';
  o << "metronome " << e_.metronome << ' ' << e_.metro_level << ' ' << count_in_ << ' ' << e_.rec_quantize << ' ' << e_.rec_length << ' ' << stems_on_ << ' ' << follow_ << '\n';
  o << "newtracks " << engine::Engine::classic_tracks << '\n';
  o << "ease " << large_ << ' ' << pad_touch_ << '\n';
  o << "screen " << (palette::dark ? "dark" : "pale") << '\n';
  o << "hands " << tap_shift_ << ' ' << full_level_ << ' ' << step_rows_ << '\n';
  o << "hear " << e_.preview_level << '\n';
  o << "cores " << (three_cores_ ? 3 : 1) << '\n';
  o << "speak " << midi_.speak << '\n';
  o << "fader"; for (auto j : fader_jobs_) o << ' ' << static_cast<int>(j);
  o << "\nskip " << write_skip_ << '\n';
  o << "input " << e_.input_mode << ' ' << e_.input_gain_db << '\n';
  (void)files::save_text(settings_path(), o.str());  // no card: the settings last until MAGPIE quits
}

// The bird comes up before the rest of the settings are read, and it should be in the right one.
void App::load_screen() {
  std::istringstream in(files::load_text(settings_path()));
  for (std::string key, v; in >> key;) if (key == "screen" && in >> v) { palette::dark = v != "pale"; return; }
}

void App::load_settings() {
  FILE* f = std::fopen(settings_path().c_str(), "r");
  if (!f) return;
  std::string text;
  char buf[512];
  size_t n;
  while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) text.append(buf, n);
  std::fclose(f);
  auto g = e_.lock();
  std::istringstream in(text);
  std::string line;
  midi_.clear_bindings();
  while (std::getline(in, line)) {
    std::istringstream ls(line);
    std::string key;
    ls >> key;
    if (key == "midi" || key == "port" || key == "learn") midi_.from_text(line);
    else if (key == "takeover2") { int a = 0, b = 0; if (ls >> a >> b) { take_knobs_ = static_cast<Takeover>(std::clamp(a, 0, 2)); take_fader_ = static_cast<Takeover>(std::clamp(b, 0, 2)); } }
    else if (key == "takeover") { int a = 0, b = 0; if (ls >> a >> b) { if (a > 0) take_knobs_ = static_cast<Takeover>(std::min(a, 2)); if (b > 0) take_fader_ = static_cast<Takeover>(std::min(b, 2)); } }  // before SCALED was the default, 0 only meant nobody had chosen
    else if (key == "screen") { std::string v; if (ls >> v) palette::dark = v != "pale"; }
    else if (key == "hear") { float v; if (ls >> v && std::isfinite(v)) e_.preview_level = std::clamp(v, 0.0f, 1.0f); }
    else if (key == "metronome") { int on = 0, ci = 0, rq = 1; float lv = 0.5f; if (ls >> on >> lv >> ci >> rq) { e_.metronome = on; e_.metro_level = std::clamp(lv, 0.0f, 1.0f); count_in_ = ci; e_.rec_quantize = rq; int len = 0; if (ls >> len) e_.rec_length = std::clamp(len, 0, 2); int st = 0; if (ls >> st) stems_on_ = std::clamp(st, 0, 2); int fo = 3; if (ls >> fo) follow_ = std::clamp(fo, 0, 4); } }
    else if (key == "newtracks") { int c = 0; if (ls >> c) engine::Engine::classic_tracks = c; }
    else if (key == "ease") { int big = 0, feel = 1; if (ls >> big >> feel) { large_ = big; pad_touch_ = std::clamp(feel, 0, 2); } }
    else if (key == "fader") { for (auto& j : fader_jobs_) { int v = 0; if (ls >> v && v >= 0 && v < kFaderJobs) j = static_cast<FaderJob>(v); } }
    else if (key == "skip") { int v = 0; if (ls >> v) write_skip_ = std::clamp(v, 0, kSkips - 1); }
    else if (key == "hands") { int tap = 0, full = 0, rows = 0; if (ls >> tap >> full >> rows) { tap_shift_ = tap; full_level_ = full; step_rows_ = rows == 4 || rows == 2 || rows == 1 ? rows : 0; } }
    else if (key == "cores") { int c = 0; if (ls >> c) three_cores_ = c != 1; }
    else if (key == "speak") { int on = 0; if (ls >> on) midi_.speak = on; }
    else if (key == "input") { int m = 0; float gdb = 0; if (ls >> m >> gdb) { e_.input_mode = std::clamp(m, 0, 3); e_.input_gain_db = std::clamp(gdb, -12.0f, 24.0f); } }
  }
}

}  // namespace magpie
