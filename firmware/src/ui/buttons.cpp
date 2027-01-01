// What each button does, press by press, and the ENCODER and − + with them.
#include <algorithm>
#include <cmath>

#include "dsp/scales.hpp"
#include "dsp/slicers.hpp"
#include "dsp/sources.hpp"
#include "engine/disk.hpp"
#include "engine/files.hpp"
#include "ui/app.hpp"

namespace magpie {
using surface::Button;
using surface::Event;

/* ---------------------------------------------------------------- buttons */

void App::button(Button b, bool down, int64_t now) {
  const auto bi = static_cast<size_t>(b);
  held_[bi] = down;
  const bool sh = shift();
  if (b == Button::Shift) { shift_turned_ = false; for (auto& k : knob_) k = Pickup{}; return; }  // SHIFT changes what K1-K3 reach
  if (down && here_button(b)) return;
  if (b == Button::Erase && !down) {
    erase_ = false;
    if (copy_held_) { copy_held_ = false; if (!copy_used_ && whole(copy_at_, now) && now >= quiet_at_ && turned_at_ < copy_at_) open_copy(); }  // a knob turned meanwhile: SHIFT was for its bottom row, or the panel was shaken
    return;
  }
  if (!down) {
    if (b == Button::NoteRepeat && repeat_was_off_ && now - repeat_down_ > 500) {  // held: the arp lasts as long as the hold
      auto g = e_.lock();
      auto& a = e_.track(t_).arp;
      a.on = false; a.clear();
      for (int p = 0; p < 16; ++p) if (held_notes_[static_cast<size_t>(p)] != -9999) e_.note_off(t_, held_notes_[static_cast<size_t>(p)]);
      if (panel_ == Panel::Arp) panel_ = Panel::None;
    }
    if (b == Button::NoteRepeat) repeat_was_off_ = false;
    if (b == Button::EncoderPush && push_held_) {  // EFFECTS and STEPS act on release: a turn while held moved or locked
      push_held_ = false;
      if (view_ == View::Step && list_.mode == ListState::Mode::None && !help_) {
        step_pad(1, false, true);
        return;
      }
      if (view_ == View::Effects && list_.mode == ListState::Mode::None && !push_used_ && !help_ && whole(push_at_, now)) {
        auto g = e_.lock();
        if (erase_) { erase_lane(pos_); return; }
        if (mod_edit_) {  // its type: that's what there is to choose here
          if (mod_sel_ == engine::kLeanMod) { say("THIS ONE IS ALWAYS PRESSURE", 1000); return; }
          open_list(ListState::Mode::ModType);
          return;
        }
        if (fx_add_) { add_at_ = static_cast<int>(e_.track(t_).lane.size()); open_list(ListState::Mode::Add); return; }
        open_slot_list();
      }
      return;
    }
    if (b == Button::PadBank && !bank_used_ && !help_ && whole(bank_at_, now)) {
      if (erase_ && view_ != View::Scene) { clear_track(); return; }
      if (view_ == View::Scene) { scene_bank_ = (scene_bank_ + (sh ? 7 : 1)) % 8; say(std::string("SCENE BANK ") + "ABCDEFGH"[scene_bank_]); }
      else {
        set_track(t_ + (sh ? -1 : 1));
        bank_to_sound();
      }
      return;
    }
    if (b == Button::KnobFx && fx_down_) {  // the lit button again comes home, unless it was held to pick a slot
      fx_down_ = false;
      if (!fx_used_ && view_ == View::Effects) set_view(View::Effects);
      return;
    }
    if (b == Button::B2 && map_latch_) return;
    if (b == Button::B2 && b2_held_ && !b2_used_ && !whole(b2_down_, now)) { b2_held_ = false; return; }
    if (b == Button::B2 && b2_held_ && view_ == View::Mix) {  // MIX: solo, unless it was held to map a modulator
      b2_held_ = false;
      for (auto& k : knob_) k = Pickup{};
      if (!b2_used_ && now - b2_down_ < 600) b_button(1);
      return;
    }
    if (b == Button::B2 && b2_held_) {  // EFFECTS: B2 shows the modulators, unless it was held to map one
      b2_held_ = false;
      if (b2_used_) { mod_held_ = -1; for (auto& k : knob_) k = Pickup{}; return; }
      if (mod_edit_) { next_mod_page(); return; }
      mod_edit_ = true; mod_steps_ = false;
      for (auto& k : knob_) k = Pickup{};
      static constexpr const char* kSym[] = {"1", "2", "3", "4", "LEAN"};
      say(std::string("MODULATOR ") + kSym[mod_sel_] + " · ENCODER PICKS · HOLD B2, TURN A KNOB TO MAP", 1200);
      return;
    }
    if (b == Button::B2 && view_ == View::Perform && temp_held_) {  // TEMP toggles when you let go, so the hold can set the fade
      temp_held_ = false;
      if (!whole(temp_down_, now)) return;
      if (temp_fade_edited_) return;
      auto g = e_.lock();
      temp_ = !temp_;
      if (temp_) { e_.store_temp(); say("TEMP ON · CHANGES ARE TEMPORARY"); }
      else { e_.recall_temp(); say(e_.temp_fading() ? std::string("TEMP OFF · FADING ") + engine::kTempFadeNames[e_.temp_fade] : "TEMP OFF · REVERTED"); }
    }
    return;
  }
  if (help_ && !(b == Button::EncoderPush && sh)) { explain(std::string(surface::info(b).name), std::string(surface::info(b).name)); return; }
  switch (b) {
    case Button::Sample:
      if (erase_) { clear_sound(); break; }
      if (sh) { toggle_settings(Page::Input); break; }  // INPUT CONFIG, as on stock; the engine is B3 or a push
      if (view_ == View::Sound) { panel_ = Panel::None; list_ = ListState{}; { auto g = e_.lock(); page_.erase(page_key(dev())); } for (auto& k : knob_) k = Pickup{}; break; }  // home: back to the sound's first page
      set_view(View::Sound);
      break;
    case Button::Seq:
      if (erase_) { clear_steps(); break; }
      if (sh) {  // STEP EDIT: the knobs go from every step to one, and back
        const bool here = view_ == View::Step && !gen_page_;
        open_steps(!(here && step_edit_));
        if (step_sequenced()) say(step_edit_ ? "ONE STEP · THE KNOBS CHANGE THE ONE YOU PICK" : "ALL STEPS · THE KNOBS CHANGE EVERY ONE THAT PLAYS", 1400);
        break;
      }
      if (view_ == View::Step && gen_page_) { gen_page_ = false; open_steps(step_edit_); break; }
      if (view_ == View::Step) { set_view(View::Scene); break; }  // SEQ goes back and forth: STEPS, SCENES, STEPS. SAMPLE is home
      open_steps(step_edit_);
      break;
    case Button::PadFx:
      if (sh) {  // FLEX BEAT: repeats, reverse, half speed and stops on the main output
        if (view_ != View::Perform) set_view(View::Perform);
        flex_page_ = !flex_page_;
        if (!flex_page_) { auto g = e_.lock(); e_.flex(engine::Engine::kFlexOff); }
        say(flex_page_ ? "FLEX BEAT · HOLD PADS 1-8 · OR PUSH" : "MACROS", 1200);
        break;
      }
      if (view_ == View::Perform && flex_page_) { flex_page_ = false; auto g = e_.lock(); e_.flex(engine::Engine::kFlexOff); say("MACROS", 700); break; }
      set_view(View::Perform);
      break;
    case Button::KnobFx:
      if (erase_) { clear_effects(); break; }
      if (sh) {  // FX SELECT: what goes in the selected slot
        if (view_ != View::Effects) set_view(View::Effects);
        auto g = e_.lock();
        auto& tr = e_.track(t_);
        mod_edit_ = false;
        const int first = tr.second() ? 2 : 1;  // it's for effects: on the sound's own place it used to open the list of sounds
        if (pos_ < first && e_.has_room(t_)) { add_at_ = static_cast<int>(tr.lane.size()); open_list(ListState::Mode::Add); break; }
        if (pos_ < first) { pos_ = first; for (auto& k : knob_) k = Pickup{}; }
        open_slot_list();
        break;
      }
      fx_used_ = view_ != View::Effects;  // just opened it: letting go stays
      fx_down_ = true; fx_at_ = now - 12;
      if (view_ != View::Effects) set_view(View::Effects);
      break;
    case Button::Mute:
      if (erase_) { clear_mix(); break; }
      if (sh) { auto g = e_.lock(); for (int t = 0; t < engine::kTracks; ++t) { e_.track(t).mix.mute = false; e_.track(t).mix.solo = false; } say("UNMUTE ALL"); break; }
      set_view(View::Mix); break;
    case Button::Levels16:
      if (sh) {  // TYPE, as on stock: the pads play a scale, one note at 16 velocities, or 16 tunings of it
        static constexpr const char* kTypes[] = {"SCALE", "VELOCITY", "TUNE", "FILTER"};
        levels_type_ = (levels_type_ + 1) % 4;
        { auto g = e_.lock(); end_loop_levels(); }  // whatever the last kind moved goes back
        if (!levels_) toggle_panel(Panel::Levels);
        if (levels_) say(std::string("16 LEVELS · ") + kTypes[levels_type_] + (levels_type_ == 0 ? "" : " · OF THE LAST NOTE PLAYED"), 1400);
        break;
      }
      toggle_panel(Panel::Levels);
      break;
    case Button::Chop:
      if (sh && !shift_job_state(b)) { say("NOTE ON: FOR CHOP, ON SAMPLER AND STRETCH", 1400); break; }
      if (sh) { chop_gate_ = !chop_gate_; say(chop_gate_ ? "CHOP NOTE ON · SLICES PLAY WHILE HELD" : "CHOP NOTE ON · SLICES PLAY TO THE END"); break; }
      toggle_panel(Panel::Chop);
      break;
    case Button::NoteRepeat: {  // the focused track's arp; hold it to play it only while held. SHIFT = TRIPLET
      auto g = e_.lock();
      auto& tr = e_.track(t_);
      if (!engine::Engine::sequenced(tr.source())) { say(tr.source() && tr.source()->id() == "empty" ? "ARP: PICK A SOUND FIRST" : "ARP: NOT ON STREAM OR LOOPER"); break; }
      auto& a = tr.arp;
      if (sh) {
        static constexpr int kSwap[engine::kArpRateCount] = {1, 0, 1, 4, 3, 6, 5, 7, 8};  // straight <-> triplet
        a.rate = kSwap[a.rate];
        say(std::string("ARP RATE ") + engine::kArpRates[a.rate]);
        break;
      }
      if (!a.on) {
        a.on = true;
        if (!a.chosen) a.mode = tr.source()->id() == "strike" ? 8 : 0;  // drums repeat together; notes go one after another. One held note repeats either way
        for (int p = 0; p < 16; ++p) if (held_notes_[static_cast<size_t>(p)] != -9999) a.hold(held_notes_[static_cast<size_t>(p)], held_vel_[static_cast<size_t>(p)]);
        repeat_down_ = now; repeat_was_off_ = true;
        if (view_ == View::Sound) { panel_ = Panel::Arp; panel_page_ = 0; for (auto& k : knob_) k = Pickup{}; }
        say(std::string("ARP ON · ") + engine::kArpModes[a.mode] + " " + engine::kArpRates[a.rate], 900);
      } else if (view_ == View::Sound && panel_ != Panel::Arp) {
        panel_ = Panel::Arp; for (auto& k : knob_) k = Pickup{};  // on already: show its settings
      } else {
        a.on = false; a.clear();
        for (int p = 0; p < 16; ++p) if (held_notes_[static_cast<size_t>(p)] != -9999) e_.note_off(t_, held_notes_[static_cast<size_t>(p)]);
        if (panel_ == Panel::Arp) panel_ = Panel::None;
        say("ARP OFF", 700);
      }
      break;
    }
    case Button::PadBank:
      bank_at_ = now; bank_doubt_ = now - shook_at_ < 100;
      bank_used_ = false;  // acts when let go, unless a pad or the ENCODER picked one meanwhile
      break;
    case Button::Erase:
      if (sh) {  // hold both and tap where it goes; let go without one for the list
        copy_held_ = true; copy_used_ = copy_kept_ = false; copy_at_ = now;
        overlay_.clear();
        break;
      }
      erase_ = true;
      overlay_.clear();  // what it can clear is what I need to read now
      break;
    case Button::Loop: {
      auto g = e_.lock();
      auto* s = e_.track(t_).source();
      if (!s) break;
      if (sh && !shift_job_state(b)) { say("REVERSE: STREAM, STRETCH, LOOPER AND SLICER", 1400); break; }
      if (sh) { s->action(reverse_action(), true, 0); say("REVERSE"); break; }
      int li = params::param_index(s->spec(), "LOOP");
      if (li >= 0) { s->set(li, s->get(li) > 0.5f ? 0.0f : 1.0f); say(s->get(li) > 0.5f ? "LOOP ON" : "LOOP OFF"); }
      else {  // engines with no loop of their own: once shows the tape, again presses and goes back to SOUND to play over it
        g.unlock();
        if (view_ == View::Record) press_tape(true);
        else { set_view(View::Record); say("LOOP AGAIN PRESSES THIS TRACK ONTO ITS TAPE", 1800); }
      }
      break;
    }
    case Button::SampleSelect: {
      if (sh) {  // SAVE SAMPLE: the focused engine's buffer to the card
        auto g = e_.lock();
        auto* s = e_.track(t_).source();
        auto smp = s ? s->sample() : nullptr;
        if (!smp) { say("NO SAMPLE ON THIS TRACK"); break; }
        std::string err, path = files::samples_dir() + "/" + files::free_name(files::samples_dir(), "TRACK" + std::to_string(t_ + 1) + "-", ".wav");
        say(files::save_wav(path, smp->l, smp->r, &err) ? "SAVED " + path.substr(path.rfind('/') + 1) : "SAVE FAILED: " + err, 2500);
        break;
      }
      bool second_first;  // from the 2ND page, or its slot, the file is for the second sound
      { auto g = e_.lock(); second_first = (view_ == View::Sound || view_ == View::Effects) && (pos_ == 1 || on_second(dev())); }
      set_view(View::Browser);
      if (view_ == View::Browser) {  // pressed again from here, it went home
        auto g = e_.lock();
        auto* s = e_.track(t_).source();
        const auto* two = e_.track(t_).second();
        if (second_first) pos_ = 1;
        load_to_ = two && two->uses_sample() && second_first ? 3 : load_first(); (void)s;  // an engine that takes no samples: the tape does. An empty track gets a SAMPLER
        open_list(ListState::Mode::Browser);
      }
      break;
    }
    case Button::TapTempo: {
      if (sh) { toggle_settings(Page::Metronome); break; }
      auto g = e_.lock();
      const float was = e_.bpm();
      e_.tap_tempo(now);
      say(e_.bpm() == was ? "TAP AGAIN IN TIME · OR HOLD IT AND TURN THE ENCODER" : "TEMPO " + std::to_string(static_cast<int>(e_.bpm() + 0.5f)), 1200);
      break;
    }
    case Button::B1: b_button(0); break;
    case Button::B2:
      if (map_latch_) {  // MAP was left on: this ends it
        map_latch_ = b2_held_ = false; mod_held_ = -1;
        for (auto& k : knob_) k = Pickup{};
        say("MAP OFF", 700);
        break;
      }
      if (sh && (view_ == View::Effects || view_ == View::Mix || (view_ == View::Sound && panel_ == Panel::None && step_sequenced_or_loop())) && list_.mode == ListState::Mode::None) {  // SHIFT + B2: as if B2 were held, with both hands free
        map_latch_ = b2_held_ = b2_used_ = true;
        say("MAP STAYS ON · TURN KNOBS · B2 ENDS IT", 1500);
        break;
      }
      if ((view_ == View::Effects || view_ == View::Mix) && list_.mode == ListState::Mode::None && !help_) { b2_held_ = true; b2_used_ = false; b2_down_ = now; break; }  // acts on release
      b_button(1);
      break;
    case Button::B3: b_button(2); break;
    case Button::EncoderPush:
      if (!sh && list_.mode == ListState::Mode::None && (view_ == View::Effects || view_ == View::Step)) {  // act on release
        push_held_ = true; push_at_ = now; push_used_ = false;
        if (view_ == View::Step) {
          { auto g = e_.lock(); step_page_ = step_sel_ / engine::kPageSteps; }
          step_pad(step_sel_ % engine::kPageSteps + 1, true, true);
        }
        break;
      }
      encoder_push();
      break;
    case Button::Minus: if (sh) undo(false); else minus_plus(-1); break;
    case Button::Plus: if (sh) undo(true); else minus_plus(1); break;
    case Button::SampleRecord: {
      if (erase_) { clear_tape_here(); break; }
      auto g = e_.lock();
      auto* s = e_.track(t_).source();
      if (s && s->recording()) { looper_or_stream_rec(s, g); break; }  // a take running on this track: stop it
      g.unlock();
      if (sh) { recall_take(); break; }  // RECALL: the last 25 seconds of input
      set_view(View::Record);
      break;
    }
    case Button::SeqRecord: {
      if (sh && guard_ && now < quiet_at_) { say("IGNORED SEQ RECORD · A KNOB WAS TURNING", 1200); break; }  // it opens STEPS, so it has to be meant
      if (sh) { capture(); break; }  // RECALL: what I just played, kept as steps though nothing was recording
      auto g = e_.lock();
      if (erase_) { const int n = e_.capture_count(); e_.capture_forget(); say(n ? "FORGOT WHAT YOU PLAYED: " + std::to_string(n) + (n == 1 ? " NOTE" : " NOTES") : "NOTHING CAPTURED TO FORGET", 1200); break; }
      {  // the sequencer's record: pads write notes, knobs write locks, while playing
        e_.seq_rec = !e_.seq_rec;
        rec_last_ = -1;
        if (!e_.seq_rec) for (int t = 0; t < engine::kTracks; ++t) e_.end_take(t);
        if (!e_.seq_rec && take_open_) { take_open_ = false; say_take(t_); break; }
        if (writing() && !e_.playing()) { for (auto& k : knob_) k = Pickup{}; say("PLAY A NOTE OR A CHORD: IT GOES IN STEP " + std::to_string(step_sel_ + 1) + ", THEN ON TO THE NEXT", 2400); break; }
        if (e_.seq_rec && e_.runs_on(t_)) { say(e_.playing() ? "REC · RUNS ON UNTIL YOU PRESS REC AGAIN" : "REC ARMED · PRESS PLAY · RUNS ON UNTIL REC AGAIN", 1800); break; }
        const auto& pat = e_.track(t_).pattern;
        const double bars = static_cast<double>(pat.length) * static_cast<double>(pat.step_beats()) / e_.bar();
        char len[24];
        std::snprintf(len, sizeof len, std::fabs(bars - std::round(bars)) < 0.01 ? "%.0f" : "%.2f", bars);  // notes past the end wrap round, so say where it is
        say(e_.seq_rec ? std::string(e_.playing() ? "REC · " : "REC ARMED · PRESS PLAY · ") + len + (bars == 1 ? " BAR" : " BARS") + (e_.playing() ? " · PLAY PADS, TURN KNOBS" : "") : "REC OFF", 1400);
      }
      break;
    }
    case Button::Play: {
      step_touch_at_ = -100000;  // STEPS follow from the start
      auto g = e_.lock();
      if (sh) { e_.resume(); say("CONTINUE", 700); break; }  // CONTINUE: from where it stopped
      if (e_.playing()) break;
      e_.play(count_in_ && e_.seq_rec ? e_.bar() : 0);  // COUNT-IN counts a bar in before recording
      if (e_.count_in_left() > 0) say("COUNT-IN", 900);
      break;
    }
    case Button::Stop:
      if (!sh) { auto g = e_.lock(); if (!e_.playing()) say("ALL SOUND OFF", 700); e_.stop(); }  // stopped already: every note ends, here and on what we play
      break;
    default: break;
  }
}

// CHOP, 16 LEVELS and NOTE REPEAT light up and change how the pads play on SOUND;
// while one's settings are open, K1-K3 reach them. Press it again to turn it off.
void App::toggle_panel(Panel p) {
  auto g = e_.lock();
  auto* s = e_.track(t_).source();
  bool& on = p == Panel::Chop ? chop_ : levels_;
  list_ = ListState{};
  if (p == Panel::Levels && !levels_ && (!s || s->id() == "empty")) { say("16 LEVELS: PICK A SOUND FIRST"); return; }
  if (p == Panel::Chop && !(s && (s->id() == "sampler" || s->id() == "stretch")) && !chop_) { say(s && s->slices() ? (s->id() == "slicer" || s->id() == "crumbs" ? "IT'S CUT ALREADY: SLICES AND SENSE SAY HOW" : "IT'S CUT ALREADY") : "CHOP: SAMPLER AND STRETCH", 1600); return; }
  if (view_ != View::Sound) { g.unlock(); set_view(View::Sound); g.lock(); }
  if (on && panel_ != p) { panel_ = p; for (auto& k : knob_) k = Pickup{}; return; }  // on already: show its settings
  on = !on;
  panel_ = on ? p : Panel::None;
  panel_page_ = 0;
  for (auto& k : knob_) k = Pickup{};
  if (p == Panel::Chop) say(on ? std::to_string(chop_n_) + " SLICES ON THE PADS" : "CHOP OFF", 900);
  else if (!on) { end_loop_levels(); say("16 LEVELS OFF", 900); }
  else say(s && (s->id() == "looper" || s->id() == "stream") ? "16 LEVELS · THE PADS PLAY THE LOOP AT 16 PITCHES" : "16 LEVELS · THE PADS PLAY A SCALE", 900);
}

void App::b_button(int i) {
  auto g = e_.lock();
  if (list_.mode == ListState::Mode::Settings) {
    if (i == 0) { list_ = ListState{}; midi_.cancel_learn(); return; }
    settings_step(i == 1 ? -1 : 1);
    return;
  }
  if (list_.mode == ListState::Mode::Name) {
    if (i == 1) { name_delete(); return; }
    if (i == 2) { g.unlock(); name_done(); return; }
    list_ = ListState{};
    new_after_ = false;
    if (name_.what == Naming::What::SaveProject || name_.what == Naming::What::RenameProject) { view_ = View::Project; open_list(ListState::Mode::Project); }
    return;
  }
  if (list_.mode != ListState::Mode::None) {
    if (list_.mode == ListState::Mode::Pads && i == 0) { list_ = ListState{}; end_pads(false); say(std::string(engine::kPadSets[e_.pad_set()].name) + " IS BACK", 900); return; }
    if (i == 1 && list_.mode == ListState::Mode::Presets && !chain_locks_ && !found_.empty() && !shift()) { next_kind(); return; }
    if (i == 1 && (list_.mode == ListState::Mode::Project || list_.mode == ListState::Mode::Presets || list_.mode == ListState::Mode::Main)) { rename_selected(); return; }
    if (i == 0 && list_.mode == ListState::Mode::Menu) { menu_back(); return; }
    if (i == 0 && list_.mode == ListState::Mode::Main) end_main(false);
    if (i == 0 && list_.mode == ListState::Mode::Recover) say("IT'S IN PROJECT, AS RECOVERED", 2000);
    if (i == 0 && list_.mode == ListState::Mode::Presets && preset_was_) {  // back to the sound I had
      e_.restore(*preset_was_);
      e_.track(t_).mix.send = preset_sends_;
      preset_was_.reset();
      if (chain_locks_) { e_.track(t_).pattern.locks = chain_locks_->locks; chain_locks_.reset(); land_on_effects(); say("YOUR EFFECTS ARE BACK", 900); }
      else say("YOUR SOUND IS BACK", 900);
    }
    if (i == 0) { list_ = ListState{}; if (view_ == View::Browser || view_ == View::Project) view_ = prev_view_; }
    if (i == 1 && list_.mode == ListState::Mode::Browser) {
      const auto places = load_places();
      const auto now = std::find(places.begin(), places.end(), load_to_);
      load_to_ = now == places.end() || now + 1 == places.end() ? places.front() : *(now + 1);
      static constexpr const char* kSays[] = {"INTO THE ENGINE", "ONTO THE TAPE, FITTED TO WHOLE BARS", "DISC: PLAYED FROM THE CARD (STREAM)", "THE SECOND SOUND: COMES IN WHEN HELD"};
      say(load_to_ >= kSlot ? "INTO " + load_name(load_to_) + " · ONE OF " + std::string(e_.track(t_).lane[static_cast<size_t>((load_to_ - kSlot) / 1000)]->spec().name) + (e_.track(t_).lane[static_cast<size_t>((load_to_ - kSlot) / 1000)]->id() == "strike" ? "'S DRUMS" : "'S SAMPLES") : kSays[load_to_], 1200);
    }
    if (i == 2) { g.unlock(); list_select(); }
    return;
  }
  auto turn_page = [&](int dir) {
    auto* d = dev();
    const int n = dev_pages(d);
    if (n <= 1) return;
    page_[page_key(d)] = ((page(d) + dir) % n + n) % n;
    for (auto& k : knob_) k = Pickup{};
  };
  switch (view_) {
    case View::Sound: {
      auto& a = e_.track(t_).arp;
      if (panel_ == Panel::Arp) {
        if (i == 1) a.rate = std::max(0, a.rate - 1);
        if (i == 0) a.rate = std::min(engine::kArpRateCount - 1, a.rate + 1);
        if (i == 2) { static constexpr int kSwap[engine::kArpRateCount] = {1, 0, 1, 4, 3, 6, 5, 7, 8}; a.rate = kSwap[a.rate]; }
        say(std::string("ARP RATE ") + engine::kArpRates[a.rate], 700);
        break;
      }
      if (panel_ == Panel::Levels) {
        if (i < 2) { keys_oct_ = std::clamp(keys_oct_ + (i == 0 ? -1 : 1), -2, 4); say("OCTAVE " + std::string(keys_oct_ >= 0 ? "+" : "") + std::to_string(keys_oct_), 700); }
        else if (shift()) {  // the same key everywhere
          const auto* s = e_.track(t_).source();
          if (!s || s->id() == "strike" || s->counts_pieces() || !dsp::takes_scales(s->tuning())) { say("NO SCALE HERE TO SHARE"); break; }
          const int ri = params::param_index(s->spec(), "ROOT"), sc = e_.track(t_).scale_now();
          for (int k = 0; k < engine::kTracks; ++k) {
            e_.track(k).scale = sc;
            if (ri >= 0) e_.key_root = params::to_index(s->spec().params[ri], s->get(ri));  // and the next synth I pick
            auto* other = e_.track(k).source();
            const int to = other ? params::param_index(other->spec(), "ROOT") : -1;
            if (k != t_ && ri >= 0 && to >= 0) other->set(to, s->get(ri));
          }
          say(std::string(dsp::scale(sc).name) + (ri >= 0 ? " IN " + s->text(ri) : std::string()) + " ON EVERY TRACK", 1500);
        }
        else next_tuning();
        break;
      }
      if (panel_ == Panel::Chop) { static constexpr int kN[] = {4, 8, 16}; chop_n_ = kN[i]; say(std::to_string(chop_n_) + " SLICES", 700); break; }
      if (map_latch_) {  // MAP on: B2 ends it before this is reached
        if (i == 0) turn_page(1);
        if (i == 2) { g.unlock(); set_view(View::Effects); mod_edit_ = true; say("SET IT UP HERE · SAMPLE GOES BACK", 1400); }
        break;
      }
      if (i < 2) {  // two tabs. The lit one again is its next page. SHAPE starts from TOUCH, so counting presses always works
        auto* d = dev();
        const int n = dev_pages(d), own = own_pages(d), at = std::min(page(d), n - 1);
        if (i == 1 && own == n) { say(std::string(d->spec().name) + " HAS NO MORE PAGES", 900); break; }
        const int to = i == 0 ? (at < own ? (at + 1) % own : 0) : at < own || at == own ? n - 1 : at - 1;
        if (to != at) { page_[page_key(d)] = to; for (auto& k : knob_) k = Pickup{}; }
      }
      else if (shift()) { pos_ = 0; open_presets(); }
      else { pos_ = 0; open_list(ListState::Mode::Source); }
      break;
    }
    case View::Effects: {
      auto& tr = e_.track(t_);
      if (mod_edit_) {
        auto& m = tr.mods[static_cast<size_t>(mod_sel_)];
        if (i == 0) { mod_edit_ = mod_steps_ = false; for (auto& k : knob_) k = Pickup{}; }  // CHAIN
        else if (i == 2 && (shift() || erase_)) { for (auto& tg : m.targets) tg = engine::ModTarget{}; say("UNMAPPED"); }
        else if (i == 2) { m.bipolar = !m.bipolar; say(m.bipolar ? "BIPOLAR" : "UNIPOLAR"); }
        break;
      }
      if (i == 0) { if (!fx_add_) turn_page(1); break; }  // the CHAIN tab again: the effect's next page (B2 is MODS, on release)
      if (fx_add_ && shift()) { open_chains(); break; }
      if (fx_add_) { add_at_ = static_cast<int>(e_.track(t_).lane.size()); open_list(ListState::Mode::Add); break; }  // on + ADD, B3 adds
      if (shift()) { open_presets(); break; }
      if (pos_ == 0) { open_chains(); break; }
      const bool was = tr.bypass[static_cast<size_t>(pos_)];
      e_.toggle_bypass(t_, pos_);
      if (was == static_cast<bool>(tr.bypass[static_cast<size_t>(pos_)])) say("NOT ENOUGH DSP");
      else say(std::string(dev()->spec().name) + (was ? " IS ON" : " IS OFF"), 800);
      break;
    }
    case View::Perform:
      if (flex_page_) {  // FLEX BEAT: B1/B2 pick, B3 holds it on or lets go
        if (i < 2) { flex_sel_ = std::clamp(flex_sel_ + (i == 0 ? -1 : 1), 1, engine::Engine::kFlexCount - 1); say(std::string("FLEX ") + engine::kFlexNames[flex_sel_], 700); }
        else { const bool on = e_.flex_mode() != engine::Engine::kFlexOff; e_.flex(on ? engine::Engine::kFlexOff : flex_sel_); say(on ? "FLEX OFF" : std::string("FLEX ") + engine::kFlexNames[flex_sel_], 700); }
        break;
      }
      if (i == 0) { latch_ = !latch_; say(latch_ ? "LATCH: MACROS HOLD" : "LATCH OFF"); if (!latch_) for (auto& m : e_.macros()) m.value = 0; }
      if (i == 1) { temp_held_ = true; temp_fade_edited_ = false; temp_down_ = now_; }  // TEMP: toggles when you let go
      if (i == 2 && !shift()) { open_pads(); break; }
      if (i == 2) { for (auto& m : e_.macros()) m.value = 0; say("EVERY PAD IS OFF"); }
      break;
    case View::Scene:
      if (chain_ && i == 2 && shift()) { toggle_song_record(g); break; }
      if (chain_) { song_button(i); break; }
      if (i == 0) break;  // the tab I'm on
      if (i == 1 && shift()) { sound_everywhere(); break; }
      if (i == 1) { open_song(); break; }
      if (i == 2 && !shift()) { e_.launch_quantize = (e_.launch_quantize + 1) % 3; say(std::string("LAUNCH ") + (e_.launch_quantize == 0 ? "1 BAR" : e_.launch_quantize == 1 ? "1 BEAT" : "NOW")); }
      if (i == 2 && shift()) {
        std::vector<int> stored;
        for (int s = 0; s < engine::kScenes; ++s) if (e_.scene_stored(s) && s != e_.playing_scene()) stored.push_back(s);
        if (!stored.empty()) { int s = stored[static_cast<size_t>(now_ % static_cast<int64_t>(stored.size()))]; e_.cue_scene(s); say("RANDOM → " + std::to_string(s + 1)); }
      }
      break;
    case View::Mix: {  // two tabs: TRACKS, and MAIN, which goes on to EQ, OTT and RECORD. B3 mutes the track (SHIFT: solo), or is the mix's PRESETS
      if (i < 2) { mix_page_ = i == 0 ? 0 : mix_page_ % 4 + 1; for (auto& k : knob_) k = Pickup{}; break; }
      if (mix_page_ > 0 && (shift() || mix_page_ == 4)) { mix_page_ = 4; for (auto& k : knob_) k = Pickup{}; toggle_song_record(g); break; }  // RECORD: the page, and SHIFT + B3 from the others
      if (mix_page_ > 0) { open_main_presets(); break; }
      auto& mx = e_.track(t_).mix;
      if (!shift()) { mx.mute = !mx.mute; say("TRACK " + std::to_string(t_ + 1) + (mx.mute ? " MUTED" : " ON"), 700); }
      else { mx.solo = !mx.solo; say("TRACK " + std::to_string(t_ + 1) + (mx.solo ? " SOLO" : " SOLO OFF"), 700); }
      break;
    }
    case View::Record:
      if (i == 0) { auto& mx = e_.track(t_).mix; mx.monitor = !mx.monitor; say(std::string("MONITOR ") + (mx.monitor ? "ON" : "OFF")); }
      if (i == 1 && erase_) { if (e_.track(t_).tape.empty()) say("THE TAPE IS EMPTY"); else { e_.clear_tape(t_); say("TAPE WIPED · B2 BRINGS IT BACK", 1500); } break; }
      if (i == 1) { g.unlock(); lift_tape(); break; }
      if (i == 2) { const bool cut = shift(); g.unlock(); if (cut) tape_to_kit(); else press_tape(); break; }
      break;
    case View::Step: step_b(i); break;
    case View::Project: case View::Browser: break;
  }
}

void App::minus_plus(int dir) {
  auto g = e_.lock();
  if (list_.mode == ListState::Mode::Name) { name_move(dir); return; }
  if (list_.mode != ListState::Mode::None) { list_.index = std::clamp(list_.index + dir, 0, std::max(0, static_cast<int>(list_.items.size()) - 1)); hear_list(); return; }
  if (view_ == View::Step) { step_minus_plus(dir); return; }
  g.unlock();
  step_through(dir);
}

void App::encoder(int delta) {
  if (here_.on) { here_turn(delta); return; }
  if (help_) { explain("ENCODER", "ENCODER"); return; }
  if (held_[static_cast<size_t>(Button::TapTempo)]) { auto g = e_.lock(); e_.set_bpm(e_.bpm() + static_cast<float>(delta) * (shift() ? 0.1f : 1.0f)); say("TEMPO " + std::to_string(static_cast<int>(e_.bpm() + 0.5f))); return; }
  auto g = e_.lock();
  if (list_.mode == ListState::Mode::Name) { name_turn(delta); return; }
  if (list_.mode != ListState::Mode::None) { list_.index = std::clamp(list_.index + delta, 0, std::max(0, static_cast<int>(list_.items.size()) - 1)); hear_list(); return; }
  if ((view_ == View::Effects || view_ == View::Mix || map_latch_) && b2_held_) {  // B2 held: which modulator the knobs will map
    b2_used_ = true;
    mod_sel_ = (mod_sel_ + (delta > 0 ? 1 : -1) + engine::kMods) % engine::kMods;
    mod_steps_ = false;
    static constexpr const char* kPick[] = {"1", "2", "3", "4", "LEAN · PRESSURE"};
    say(std::string("MAP ") + kPick[mod_sel_] + " · TURN A KNOB", 1200);
    return;
  }
  if (view_ == View::Effects && push_held_ && !mod_edit_) {  // push held and turned: move the selected effect
    push_used_ = true;
    if (pos_ == 0 || (pos_ == 1 && e_.track(t_).second())) { say("THE ENGINES STAY FIRST"); return; }
    const int dir = delta > 0 ? 1 : -1, to = pos_ + dir;
    if (to >= 1 && to < static_cast<int>(e_.track(t_).lane.size()) && e_.move(t_, pos_, dir)) { pos_ = to; say(std::string(dev()->spec().name) + " → " + std::to_string(pos_ + 1), 900); }
    return;
  }
  if (shift() && view_ == View::Step && !gen_page_ && step_sequenced()) { move_steps(delta); return; }
  if (shift()) { say("SHIFT + K1-K3: THE BOTTOM ROW", 900); return; }  // SHIFT is held to reach the bottom row: brushing the ENCODER then must not take me anywhere
  if (bank_held(now_)) {  // PAD BANK held: the track, or in SCENES the bank
    const int dir = delta > 0 ? 1 : -1;
    bank_used_ = true;
    if (view_ == View::Scene) { scene_bank_ = (scene_bank_ + dir + 8) % 8; say(std::string("SCENE BANK ") + "ABCDEFGH"[scene_bank_]); return; }
    g.unlock();
    set_track(t_ + dir);
    return;
  }
  if (view_ == View::Perform && temp_held_) {  // TEMP held: how long TEMP off takes to glide back
    e_.temp_fade = std::clamp(e_.temp_fade + delta, 0, engine::kTempFadeCount - 1);
    temp_fade_edited_ = true;
    say(std::string("TEMP FADE ") + engine::kTempFadeNames[e_.temp_fade]);
    return;
  }
  if (view_ == View::Step) { step_encoder(delta); return; }
  g.unlock();
  step_through(delta);
}

// The ENCODER and −/+ step through whatever the screen is a list of.
void App::step_through(int dir) {
  auto g = e_.lock();
  auto& tr = e_.track(t_);
  switch (view_) {
    case View::Sound: {
      if (panel_ == Panel::Arp) { arp_page_ = std::clamp(arp_page_ + dir, 0, 2); for (auto& k : knob_) k = Pickup{}; break; }
      if (panel_ == Panel::Levels) { keys_oct_ = std::clamp(keys_oct_ + dir, -2, 4); say("OCTAVE " + std::string(keys_oct_ >= 0 ? "+" : "") + std::to_string(keys_oct_), 700); break; }
      if (panel_ == Panel::Chop) { chop_n_ = dir > 0 ? std::min(16, chop_n_ * 2) : std::max(4, chop_n_ / 2); say(std::to_string(chop_n_) + " SLICES", 700); break; }
      if (panel_ != Panel::None) break;
      auto* d = dev();
      const int n = dev_pages(d), was = std::min(page(d), n - 1), to = std::clamp(was + dir, 0, n - 1);  // it stops at the ends: one click back from the sound isn't TOUCH
      if (to == was) say(dir < 0 ? "THE FIRST PAGE" : "THE LAST PAGE", 600);
      else { page_[page_key(d)] = to; for (auto& k : knob_) k = Pickup{}; }
      break;
    }
    case View::Effects: {
      if (mod_edit_) { mod_sel_ = (mod_sel_ + dir + engine::kMods) % engine::kMods; mod_steps_ = false; for (auto& k : knob_) k = Pickup{}; break; }
      const int n = static_cast<int>(tr.lane.size());
      if (fx_add_) { if (dir < 0) fx_add_ = false; break; }
      if (pos_ + dir >= n && e_.has_room(t_)) { fx_add_ = true; pos_ = n - 1; say("+ ADD · PUSH TO PICK AN EFFECT", 900); break; }
      pos_ = std::clamp(pos_ + dir, 0, n - 1);
      for (auto& k : knob_) k = Pickup{};
      break;
    }
    case View::Perform:
      if (flex_page_) { flex_sel_ = std::clamp(flex_sel_ + dir, 1, engine::Engine::kFlexCount - 1); if (e_.flex_mode()) e_.flex(flex_sel_); say(std::string("FLEX ") + engine::kFlexNames[flex_sel_], 700); break; }
      macro_sel_ = ((macro_sel_ + dir) % 12 + 12) % 12; for (auto& k : knob_) k = Pickup{}; break;
    case View::Scene:  // a cursor over the cells; push cues a stored scene or stores an empty one
      if (chain_) { song_sel_ = std::clamp(song_sel_ + dir, 0, static_cast<int>(e_.song.size())); for (auto& k : knob_) k = Pickup{}; break; }
      scene_cur_ = ((scene_cur_ + dir) % engine::kScenes + engine::kScenes) % engine::kScenes;
      scene_bank_ = scene_cur_ / 16;
      break;
    case View::Mix:
      if (mix_page_ > 0) { const int p = std::clamp(mix_page_ + dir, 1, 4); if (p != mix_page_) for (auto& k : knob_) k = Pickup{}; mix_page_ = p; break; }  // the whole mix has no track to pick: its pages
      g.unlock(); set_track(t_ + dir); break;
    case View::Record: g.unlock(); set_track(t_ + dir); say("RECORD INTO TRACK " + std::to_string(t_ + 1) + " · PUSH", 700); break;
    default: break;
  }
}

// MODS again: a SEQ's steps are its second page. The others have only the one.
void App::next_mod_page() {
  auto g = e_.lock();
  const bool seq = e_.track(t_).mods[static_cast<size_t>(mod_sel_)].type == engine::Modulator::Seq;
  if (!seq) { say("ENCODER: THE NEXT MODULATOR", 900); return; }
  mod_steps_ = !mod_steps_;
  for (auto& k : knob_) k = Pickup{};
  if (mod_steps_) say("ITS STEPS · HIT PADS 1-12 TO SET THEM", 1200);
}

void App::encoder_push() {
  if (shift()) {  // SHIFT + ENCODER PUSH: the MENU (HELP first); in HELP, it leaves
    if (help_) { help_ = false; help_hit_.clear(); help_title_.clear(); help_body_.clear(); say("HELP OFF"); return; }
    if (list_.mode == ListState::Mode::Menu) { list_ = ListState{}; return; }
    { auto g = e_.lock(); if (list_.mode == ListState::Mode::Presets && !chain_locks_) { star_preset(); return; } }
    open_menu();
    return;
  }
  if (list_.mode == ListState::Mode::Settings) { auto g = e_.lock(); settings_step(1); return; }
  if (list_.mode == ListState::Mode::Name) { auto g = e_.lock(); name_move(1); return; }
  if (list_.mode != ListState::Mode::None) { list_select(); return; }
  auto g = e_.lock();
  if (view_ == View::Sound && e_.track(t_).source() && e_.track(t_).source()->id() == "empty") { pos_ = 0; open_list(ListState::Mode::Source); return; }
  if (view_ == View::Scene) {
    const int s = scene_cur_;
    if (chain_) { song_push(); return; }
    if (erase_) { erase_scene(s); return; }
    if (e_.scene_stored(s)) go_to_scene(s);
    else if (!locked_[static_cast<size_t>(s)]) { back_scene_ = -1; e_.store_scene(s); say("STORED SCENE " + std::to_string(s + 1)); }
    return;
  }
  if (view_ == View::Record) { g.unlock(); record_pad(t_ + 1, true); return; }
  if (view_ == View::Mix && mix_page_ > 0) {  // the whole mix: no one track is on show here, so none is muted
    if (mix_page_ == 4) toggle_song_record(g);
    return;
  }
  if (view_ == View::Mix) { auto& mx = e_.track(t_).mix; mx.mute = !mx.mute; say("TRACK " + std::to_string(t_ + 1) + (mx.mute ? " MUTED" : " ON"), 700); return; }
  if (view_ == View::Perform && flex_page_) { const bool on = e_.flex_mode() != engine::Engine::kFlexOff; e_.flex(on ? engine::Engine::kFlexOff : flex_sel_); say(on ? "FLEX OFF" : std::string("FLEX ") + engine::kFlexNames[flex_sel_], 700); return; }
  if (view_ == View::Perform) {  // as a tap on its pad with LATCH: full, or back to nothing
    auto& mc = e_.macros()[static_cast<size_t>(macro_sel_)];
    mc.value = mc.value > 0 ? 0.0f : 1.0f;
    for (auto& k : knob_) k = Pickup{};
    say("MACRO " + std::to_string(macro_sel_ + 1) + (mc.value > 0 ? " FULL" : " OFF"), 700);
    return;
  }
  if (view_ == View::Sound && panel_ != Panel::None) { say(panel_ == Panel::Levels ? "TURN: OCTAVE" : panel_ == Panel::Chop ? "TURN: SLICES" : "TURN: MORE SETTINGS", 900); return; }
  if (view_ == View::Effects) {  // choose what goes in the selected slot
    auto& tr = e_.track(t_);
    (void)tr;
    open_slot_list();
    return;
  }
  if (view_ == View::Sound && panel_ == Panel::None && !dev()->uses_sample()) { say("B3 PICKS THE ENGINE", 900); return; }  // only a sample has a picture to zoom; a push by accident shouldn't open the list that swaps the sound
  if (view_ == View::Sound && panel_ == Panel::None) {  // ZOOM the sample engine's picture: x1 → x2 → x4 → x8 → x16
    auto* d = dev();
    if (d->uses_sample()) {
      int& z = zoom_[std::to_string(t_) + std::string(d->id())];
      z = z >= 16 ? 1 : std::max(1, z) * 2;
      say("ZOOM x" + std::to_string(z), 700);
    }
  }
}

}  // namespace magpie
