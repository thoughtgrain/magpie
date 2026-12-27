# 23 · Working on the code

This is for you if you'd like to change MAGPIE itself, and you've just opened a folder with 70 `.cpp` files in it. It's about how to approach it: what to do first, what to read and in what order, the few ideas everything else hangs on, and how to make a change without breaking someone's song.

You'll be fine if you've written some code in any language. You don't need to know C++ well, and you don't need to know anything about audio.

**You might not need this page.** A new synth, drum or effect can be [a text file](13-modules.md), with nothing to build. Come here when you want to change what a button does, what a screen shows, how steps play, or something a text file can't do.

- **New here?** Go through [your first session](#your-first-session). It's about an hour, and you'll have changed something, followed it through the code and broken it on purpose.
- **Been here before?** [The rules](#the-rules-and-why), [recipes](#recipes) and [where things are](#look-it-up-where-things-are) are the parts to come back to.

## How to approach it

It's about 27,000 lines, and **nobody should read it from the top.** That includes me. What works is this:

1. **Pick one thing you can see.** A button, a word on the screen, a sound. Not "the sequencer".
2. **Find where it happens.** Search for the words on the screen. They're in the code exactly as you see them, in capitals.
3. **Follow it one step up and one step down.** Who calls this? What does it call? Then stop.
4. **Change it a little, and look.** You learn more from a wrong change than from reading.

Two things make this easier than the size suggests. Each file has one job, and most of the bigger ones say what it is in the first few lines. And you can run all of it on your own computer: you don't need an MPC Sample to work on MAGPIE.

What you'll find odd is the style. Lines are long, and there's a lot on them. Comments don't say what a line does. They say why it's there, often because of something that went wrong. When you see a strange `if` with a comment beside it, read the comment before you tidy the `if`.

## Set it up

You need `make`, Python 3 and a C++20 compiler, and `ziglang` for the browser build. [`firmware/README.md`](../firmware/README.md#build) has the details.

```sh
git clone https://github.com/thoughtgrain/magpie.git
cd magpie/firmware
pip install ziglang
make web                              # MAGPIE in a browser, in build/web
python3 -m http.server -d build/web   # then open http://localhost:8000
```

If `pip` says the environment is managed by something else, make one of your own first: `python3 -m venv ~/magpie-tools`, then `source ~/magpie-tools/bin/activate`.

The browser version isn't a copy. It's the same engine, the same screens and the same button code, built for a different machine. If it works there, what's left to find out on a unit is how fast it is, and how it feels.

## Your first session

Do these in order. Everything here gets undone at the end.

### 1. Change something you can see

Turn the big dial left on the first screen, and MAGPIE says THE FIRST PAGE. Search the project for those words. They're in `src/ui/buttons.cpp`:

```cpp
say(dir < 0 ? "THE FIRST PAGE" : "THE LAST PAGE", 600);
```

Change the words, run `make web` again, and reload the page. You now know the loop: search, change, build, look.

### 2. Watch a button press go through

Next, see the route a press takes. The tests press buttons the same way the panel does, so you can stop one halfway. Build them first, which takes a few minutes the first time and seconds after that:

```sh
make -j4 build/host/magpie-tests
ulimit -s unlimited                    # the tests need a big stack
gdb --args build/host/magpie-tests app
```

Then, in the debugger:

```text
(gdb) b magpie::App::set_view
(gdb) run
(gdb) bt 6
```

`set_view` is what changes screen. The test called `app` starts by pressing SEQ, so it stops there, and `bt` prints who called whom:

```text
#0  magpie::App::set_view ()   at src/ui/app.cpp:390
#1  magpie::App::open_steps () at src/ui/step_view.cpp:133
#2  magpie::App::button ()     at src/ui/buttons.cpp:118
#3  operator() ()              at src/ui/app.cpp:193
#4  magpie::App::deferred ()   at src/ui/app.cpp:229
#5  magpie::App::handle ()     at src/ui/app.cpp:270
```

**Read it from the bottom up, and open each file at that line.** That's the best half hour you can spend here:

- **`handle()`** is where everything from the panel arrives. All of it, always.
- **`deferred()`** is there because buttons that take you somewhere act when you let go, not when you press. That way, holding one can mean something else.
- **`button()`** is one long `switch`, with a `case` for each button.
- **`open_steps()`** gets the STEPS screen ready, and **`set_view()`** goes there.

On a Mac the debugger is `lldb`: start it with `lldb build/host/magpie-tests -- app`, and the three commands are the same. A Mac won't allow an unlimited stack, so ask for `ulimit -s 65520`. I haven't been able to try that part.

No debugger at all? Put `std::fprintf(stderr, "here\n");` where you want to know, and run `make check ONLY=app`. That's not cheating.

### 3. Break it on purpose

Now find out what happens when you get something wrong. SEQ goes back and forth between STEPS and SCENES. In `button()`, under `case Button::Seq`, change where it goes the second time:

```cpp
if (view_ == View::Step) { set_view(View::Mix); break; }   // it was View::Scene
```

Then run `make check`. It looks at which files you've changed, and runs only the tests for those:

```text
tests: app flow steps shortcuts button_pass here first_time
random sessions:  strike lattice
FAILED: app
FAIL tests/test_screens.cpp:11  r.app.view() == View::Scene
...
FAILED: shortcuts
FAIL tests/test_screens.cpp:1281  r.e.scene_stored(4) && r.e.scene(4).steps[0] != r.e.scene(0).steps[0]
```

The first failure is what you'd expect: line 11 presses SEQ twice and asks if it's on SCENES. The second is the useful one. It's about copying a scene, which you didn't touch, and it failed because it uses SEQ to get there.

**So when a test you've never heard of fails, open it at that line and read upwards.** It's telling you who else depends on what you changed.

### 4. Write a test

Make a file called `tests/test_scratch.cpp`. A new test file is picked up by itself:

```cpp
#include "rig.hpp"

TEST(my_first) {
  Rig r; r.app.start();                          // an engine, a screen and a panel, switched on
  r.send(tap(Button::Seq));                      // press SEQ
  CHECK(r.app.view() == View::Step);             // are we on STEPS?
  CHECK(r.app.model().view == "ALL STEPS");      // and is that what the screen says?

  r.send(pad(2));                                // tap pad 2
  auto g = r.e.lock();
  CHECK(r.e.track(0).pattern.rows[0][1].on);     // step 2 is on. Counting starts at 0, so it's [1]
}
```

Run it with `make check ONLY=my_first`. Then change the pad to 5 and the `[1]` to `[4]`, and it fails. That isn't a bug: a new project starts with a beat, step 5 already has a kick on it, and tapping a step that's on takes it off. I wrote it that way the first time too. It's why most tests begin by emptying the pattern.

### 5. Put it back

```sh
rm tests/test_scratch.cpp
git restore .
```

## Six ideas to hold on to

If you know these, most files make sense when you open them.

### 1. There are two clocks

The **sound** has to be ready every 2.9 milliseconds, 128 samples at a time, or there's a click. The **screen** is drawn about 20 times a second, and nobody minds if one is late.

So they're on different threads. `audio_thread()` in `main.cpp` calls `Engine::render()` for ever, and does nothing else. The loop in `main()` hands panel messages to `App::handle()` and asks for a picture. (A few smaller threads read the panel, send pictures to the screen, and look after MIDI.)

**Whenever you open a function, ask which clock it's on.** The rules are very different. `process()`, `render()` and anything they call are on the sound's. Nearly everything in `ui/` is on the other.

### 2. The folders only look one way

```mermaid
flowchart TB
  UI["ui/<br/>what a press does, and what the screen shows"] --> EN["engine/<br/>tracks, steps, scenes, the mix"]
  EN --> DSP["dsp/<br/>every sound and effect"]
  EN --> MOD["modules/<br/>sounds and effects from text files"]
  MOD --> DSP
  DSP --> CORE["core/<br/>what a setting is: its range, its unit, its name"]
  MAIN["main.cpp<br/>starts it all on the unit"] --> UI
  MAIN --> HAL["hal/<br/>the panel, the screen and the sound card"]
  UI -.->|"what a button is called"| HAL
```

The screen knows about the engine. The engine has never heard of the screen. If you find yourself wanting to call something in `ui/` from `engine/`, turn it round: let the engine keep a number, and let the screen look at it.

This is also why the tests need no hardware, and why there's a browser version at all.

### 3. Every sound and effect is a `Device`

A synth, a sampler and a reverb all have the same outside, in `dsp/device.hpp`. It has settings, and it has one function that does the work:

```cpp
virtual void process(float* l, float* r, int n, const Ctx& c) = 0;
```

`l` and `r` are the left and right sound, `n` samples each. A source **adds** to them, and an effect **changes** what's there. `c` is everything it may want to know about the song: the tempo, the beat, whether it's playing.

Settings are kept as the knob's position, from 0 to 1. `get(i)` is that position. `value(i)` is what it means, like 1,200 Hz, with modulation included. If a sound is wildly wrong, check which of the two you've used.

### 4. A track is a row of devices

`Track`, in `engine/engine.hpp`, has a `lane`. `lane[0]` is the sound and the rest are its effects, in order. It also has its `pattern` (the steps), its `mix`, its modulators and its tape. There are always four tracks.

A **scene** is a copy of how all four are set. The engine has 128 places for one.

### 5. The `App` remembers, and a few variables say where you are

`App`, in `ui/app.hpp`, is the biggest class here, spread over all the files in `ui/`. These are the ones you'll keep meeting:

| | |
| --- | --- |
| `view_` | Which screen: Sound, Step, Effects… |
| `t_` | Which track, 0 to 3 |
| `pos_` | Which device in the chain. 0 is the sound |
| `e_` | The engine |
| `list_` | The list that's open over the screen, if there is one |
| `held_` | Which buttons are down. `shift()` asks about the usual one |

A name with `_` at the end belongs to the class. A name without one is local to the function.

### 6. Nothing draws. It describes

A screen doesn't draw itself. `App::model()` fills in a `screen::Model`, which is only words and numbers: the title, three button names, six settings, what kind of picture. Then `render()` in `ui/screen.cpp` draws whatever it's given, and has no idea what STEPS is.

So **wrong words or numbers** are in the `..._model()` for that screen, and **right words in the wrong place** are in `screen.cpp`. It's also why a test can ask what's on the screen, and why the [spoken screen](09-accessibility.md#hearing-the-screen) works on every page: they read the same description.

## What to read, in order

When you want more than the hour above, this is the order I'd go in. Each one is short, or has one part that matters.

| | Read | Look for |
| --- | --- | --- |
| 1 | `main.cpp`, from `int main()` | The whole program starting, and the loop at the end |
| 2 | `App::handle()`, in `ui/app.cpp` | One event in, and the few places it can go |
| 3 | `App::view_model()`, in `ui/views.cpp` | A `case` for each screen. Read the one for SCENES |
| 4 | `struct Step` to `struct Track`, in `engine/engine.hpp` | What the music is made of. The comments explain each part |
| 5 | `Engine::render()`, in `engine/engine.cpp` | One block of sound: steps, then modulation, then each track, then the mix |
| 6 | `if (id == "crush")`, in `dsp/inserts.cpp` | A whole effect in under 20 lines |
| 7 | The top of `tests/rig.hpp` | What a test can do |

Number 6 is worth slowing down for if audio is new to you. CRUSH makes sound rougher, and this is the middle of it, tidied up a little:

```cpp
if (st_[0] >= hold && !freeze) {                     // time for a new sample?
  st_[0] = 0;
  st_[1] = std::round(l[s] * steps) / steps;         // round it to fewer levels: BITS
}
l[s] = lerp(l[s], st_[1], wet);                      // mix it with the original: WET
```

It holds each sample too long (RATE), and rounds it too much (BITS). Every effect in that file is the same shape: read the settings, then go through the block a sample at a time.

## Making a change

You've got something in mind. This is the order that's worked for me.

**1. Say what should happen, in one sentence.** "Holding ERASE and pressing SEQ clears the steps." If it takes three sentences, it's probably two changes.

**2. Find its neighbor.** There's nearly always something close already: another menu line, another effect in the same family, another setting on the page. Copy its shape. It'll have the lock, the undo and the message in the right places, and you'd forget one.

**3. Decide which folder it belongs in.** Ask what it would need if there were no screen:

- It changes **what you hear or when**, and would still make sense with no screen: `engine/`.
- It changes **one sound or effect**: `dsp/`, or a text file.
- It's about **which control does it**, or **what you see**: `ui/`.
- It's both: put the doing in the engine, and one line in `ui/` that calls it.

**4. Write the test first, if you can say what should be true.** It's three or four lines, and you've seen one. For a sound, a test can ask whether it's silent, too loud or steady, but not whether it's any good. Use your ears for that.

**5. Make the smallest version work.** Then look at it in the browser, on a synth *and* on the drums. STRIKE has eight rows of steps where everything else has one, and that's where a lot of mistakes hide.

**6. Run `make check`.** Then try to break it by hand: do it twice, do it while it's playing, do it on an empty track, undo it.

**7. Change the docs too.** If it alters how something is used, change that page in `docs/`, and what HELP says about it.

## The rules, and why

These aren't style. Each one is here because breaking it makes a click, a freeze or a lost song.

### On the sound's thread, never wait

Nothing that `render()` or `process()` calls may ask for memory, open a file, or wait for another thread. Any of those can take longer than the 2.9 milliseconds there are, and only sometimes, so it works on your desk and clicks on stage.

```cpp
void MyEffect::process(float* l, float* r, int n, const Ctx& c) {
  std::vector<float> copy(n);        // no: this asks for memory, every block
```

```cpp
class MyEffect : public Device {
  std::array<float, kBlock> copy_{}; // yes: it's there from the start
```

Make every buffer when the effect is made, in its constructor. Everything in `dsp/common.hpp` is safe to use.

### Take the lock, briefly, and once

The buttons and the sound both use the engine, so there's a lock. Take it before you touch `e_`:

```cpp
auto g = e_.lock();
e_.track(t_).mix.mute = true;
```

`g` lets go by itself at the closing bracket. If the sound can't get the lock in time, it plays one block of silence, so three things matter:

- **Don't hold it while you do something slow.** Read the file first. Then take the lock, and swap the result in.
- **Don't take it twice.** Some functions say `// engine lock held`, which means they expect you to have it already. If one of those takes it again, MAGPIE freezes, waiting for itself.
- **`say()` doesn't need it.** Anything with `e_` in it does.

### Always answer

Every press does something or says why not: `say("NO STEPS ON THIS TRACK", 900)`. The number is how long it stays up, in milliseconds. A button that does nothing and says nothing feels broken, and with the screen read aloud it's worse, because there's no other sign.

### Make it undoable

If it changes someone's music, SHIFT and − has to bring it back. Call one of these **before** the change, with the lock held:

| Before changing | Call |
| --- | --- |
| Steps | `keep_steps("NAME")` |
| A whole track | `keep_track("NAME")` |
| One setting | `begin_edit(device)` |

### Don't break old projects

A project keeps a device's settings as a row of numbers, in order. So a new setting goes **after** the ones that are there. An old file has nothing in that place, and nothing reads as 0, so 0 has to mean "how it sounded before you added this".

### Never only on the pads

Anything a pad can do, the ENCODER and the buttons can do too. Not everyone can hit a pad, and MAGPIE may run on something without them one day. It's [one of the rules of the design](04-navigation.md#the-rules).

### Don't edit what's generated

`firmware/gen/` and `docs/07-devices.md` are written by scripts, and your change would be gone the next time they run. Change what they're made from:

| To change | Edit | Then run, from the top folder |
| --- | --- | --- |
| A setting, a label, a default | `tools/build_map.py` | `python3 tools/build_map.py`, then `python3 tools/gen_params.py` |
| A preset, or a file that's built in | `firmware/presets/` or `firmware/modules/` | `python3 tools/gen_presets.py` |

## Recipes

Smallest first. If you want something to practice on, start at the top.

### Add a line to the menu a tap of SHIFT opens

One line in `here_items()`, in `ui/here_view.cpp`, under the screen it's for:

```cpp
job("REVERSE THE STEPS", "", [this] { auto g = e_.lock(); reverse_steps(); });
```

That's the words, the shortcut to show beside them, and what to do. (`reverse_steps()` is made up: it's whatever you've written.) 24 letters at most. The `here` test tries every line on every kind of track, so yours is tested as soon as it's there.

### Add a setting to a settings page

`App::settings()` in `ui/settings_view.cpp` has a list for each page. Add a `choice(...)`: its name, its options, how to read it and how to set it. Then save it and load it at the bottom of the same file, in `save_settings()` and `load_settings()`.

### Add a preset

Open the file for that engine in `firmware/presets/`, copy one that's close, and change it. Run `python3 tools/gen_presets.py`. The `presets` test plays every one, and complains if it's silent, too loud, or sets something that doesn't exist.

### Add a source file

Put it in the right folder and add it to `SRC` in the `Makefile`. If you forget, it compiles nothing and the linker says a function is missing. Then give it a line in `tests/changed.py`, so a change to it runs the right tests.

### Add an effect in C++

If it can be [a text file](15-tutorial-effect.md), make it one. It's quicker to write, and it can't crash. For the ones that can't:

1. **`tools/build_map.py`**: one `fx(...)` line, with its name, its group, what it does and its settings. Run it.
2. **`tools/gen_params.py`**: a range for any setting it can't work out. It stops and names the one it's stuck on.
3. **`dsp/effects.hpp` and `dsp/inserts.cpp`**: the sound. Effects are in families, so start from the nearest one.
4. **`ui/pictures.cpp`**: its picture, drawn from its real settings.
5. **`engine/scene_sounds.cpp`, `rings()`**: add it if it carries on after the note, like an echo.
6. **`firmware/presets/fx-yours.preset`**: five or more places to start from.

The commit called *Two effects: ANALOG, a bucket-brigade delay, and SPRING, a spring reverb* is all of these at once.

## Running the tests

| Command | What it runs | Roughly |
| --- | --- | --- |
| `make check` | The tests for the files you've changed, and short random sessions if you changed the UI | A minute or two |
| `make check ONLY="steps erase"` | The ones you name | Seconds |
| `make test` | All of them | Two or three minutes on two cores |
| `make walk` | Robots pressing things at random, for hours of play | A minute |

Add `-j4` to any of them to build on four cores. The first build takes a few minutes, because it's made with checks that catch memory mistakes. After that it only builds what changed. Changing a `.hpp` counts as changing everything that uses it.

**Which test is which?** They're sorted by what they're about: `test_steps.cpp`, `test_effects.cpp`, `test_screens.cpp` and so on. `tests/changed.py` is the list that says which ones go with which file.

**`make walk` finds what you didn't think of.** It plays long random sessions, and every time the screen moves there has to have been a reason. When it fails, it prints what was pressed.

**You can look, too.** `make sim` plays a session and saves every screen as a picture in `build/sim`, and the sound as a WAV.

If your computer can't run them, GitHub will. It does the same checks on every pull request that changes the code.

## When it doesn't work

| What you see | Usually | What to do |
| --- | --- | --- |
| It freezes | The lock, taken twice | Stop it in the debugger and type `bt`. Look for two functions that both call `lock()` |
| `stack-overflow` as soon as a test starts | You ran the test program directly | `ulimit -s unlimited` first, or use `make check ONLY=…`, which does it for you |
| `undefined reference to` | A new `.cpp` that isn't in `SRC` | Add it to the `Makefile` |
| `has no parameter` | The C++ asks for a setting by a name it doesn't have | Compare it with the line in `tools/build_map.py`, letter by letter |
| Your message never shows | Another `say()` came after it | Search for the words that do show |
| A test you didn't touch fails | It uses what you changed to get somewhere | Open it at that line, and read upwards |
| It clicks, only on the unit | Something slow in `render()` | The last lines of `autorun/last-run.log` on the card say how long the slowest block took, and where in the song |
| It works in the browser, not on the unit | Speed, or the real panel | MENU, SYSTEM, MEASURE DSP says what each sound costs |

## C++ you'll keep seeing

A few habits of this code, if C++ isn't your first language:

| You'll see | It means |
| --- | --- |
| `auto g = e_.lock();` | Take the lock. It's let go when `g` goes away, at the closing bracket |
| `auto& tr = …` | `tr` **is** the track. Without the `&` it's a copy, and changing it changes nothing. This one bites everybody |
| `[this] { … }` | A small function to run later. `[this]` lets it use the App's own variables |
| `static_cast<size_t>(t)` | "Treat this number as a place in a list." Lists count with a type that can't be negative, and the compiler complains when the two are mixed |
| `std::unique_ptr<Device>` | Whoever has this owns the device. When it goes, so does the device |
| `v ? a : b` | If `v`, then `a`, otherwise `b`. There are a lot of these, sometimes in a row. Read them from the left |

## Look it up: where things are

| What | Where |
| --- | --- |
| **What a button does** | `ui/buttons.cpp`, `App::button()`. B1 to B3 are in `b_button()` below it, one `case` for each screen |
| **What the ENCODER, − or + does** | The same file: `encoder()`, `encoder_push()`, `minus_plus()` |
| **What a knob or the fader reaches** | `ui/knobs.cpp` |
| **What a pad does** | `ui/pads.cpp`. How it plays a sound is `sound_pad()` in `ui/views.cpp` |
| **SHIFT and a pad** | `shift_pad()` in `ui/views.cpp`. The ones about the pattern are in `ui/pattern_view.cpp` |
| **The menu a tap of SHIFT opens** | `ui/here_view.cpp`, `here_items()`. A line there is a line on the screen |
| **The big MENU, and the settings pages** | `ui/settings_view.cpp` |
| **What a screen shows** | `ui/views.cpp`, `view_model()`. STEPS has its own, in `ui/step_view.cpp` |
| **How something is drawn** | `ui/screen.cpp`. The picture for one effect is in `ui/pictures.cpp` |
| **The words HELP says** | `help_text()` in `ui/views.cpp`. Some come from the `LABELS` list in `tools/build_map.py` |
| **What's in a list, and choosing from it** | `ui/lists.cpp`. Presets are in `ui/preset_view.cpp`, chains and pad sets in `ui/racks_view.cpp` |
| **Undo** | `ui/edits.cpp` |
| **Copying and erasing** | `ui/copy_view.cpp`, `ui/erase_view.cpp` |
| **When notes play, tempo, swing** | `engine/sequencer.cpp` |
| **Recording what's played** | `engine/takes.cpp` |
| **Scenes and the song** | `engine/scenes.cpp`. How each one keeps its own sounds is `engine/scene_sounds.cpp` |
| **The mix, and the end of the chain** | `Engine::render()` in `engine/engine.cpp` |
| **A track's chain and the DSP budget** | `engine/lanes.cpp` |
| **Modulators and macros** | `engine/modulation.cpp` |
| **The arp, GEN, tape** | `engine/arp.cpp`, `engine/gen.cpp`, `engine/tape.cpp` |
| **What the PAD FX pads and CHAINS are** | `engine/racks.cpp`. They're two tables |
| **What a project file holds** | `engine/files.cpp` |
| **How a sound is made** | `dsp/sources.cpp`, and `dsp/slicers.cpp` for the ones that cut samples up |
| **How an effect works** | `dsp/inserts.cpp`. GRAINS, RESONATOR, DRIVE and ECHO are in `dsp/core_fx.cpp` |
| **Which settings something has, and where they start** | `tools/build_map.py`. Not the C++ |
| **A preset** | `firmware/presets/`, one text file for each engine or effect |
| **The words the file language knows** | `modules/compile.cpp` reads them, `modules/run.cpp` plays them |

If it isn't here, search for the words on the screen. They're in the code exactly as you see them, in capitals, so searching for `16 LEVELS OFF` takes you to the line that says it.

## Sending it back

Open a pull request. It doesn't have to be finished, and a question is fine. What helps most is saying what you wanted it to do, because that's the part I can't get from the code. If it changes how something is used, change the page in `docs/` that describes it as well. The docs are part of the same repo for that reason.

If you're looking for a first one, a preset or a line in the SHIFT menu are both small enough to finish in an evening. [Open questions](10-open-questions.md) has the bigger ones.
