# 23 · Finding your way around the code

This is a map. It's for when you want to change something in MAGPIE and need to know which file it's in, what else that touches, and how to tell if you broke it.

You don't need to read all of it. If you already know what you want to change, go straight to [the table](#i-want-to-change). If you only want a new sound, you don't need any of this: [a synth, a drum or an effect is a text file](13-modules.md), and nothing has to be built.

## Three questions first

**What is it?** One C++20 program with no libraries, about 27,000 lines. It takes over the MPC Sample: it reads the buttons, draws the screen and makes the sound itself.

**What do I need?** `make`, Python 3 and a C++ compiler. To build it for the unit or the browser, `pip install ziglang` as well. It's all in [`firmware/README.md`](../firmware/README.md#build).

**How do I try a change?** You don't need a unit.

```sh
cd firmware
make web                              # MAGPIE in a browser: build/web
python3 -m http.server -d build/web   # then open http://localhost:8000
make check                            # the tests for what you changed, and no others
```

The browser version isn't a copy. It's the same engine, the same screens and the same button code, compiled for a different machine. If it works there, the only thing left to find out on a unit is how fast it is.

## The folders

Everything is under `firmware/src`. There are six folders, and the arrows go one way: `dsp/` never asks `ui/` for anything.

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

| Folder | Its job | It never |
| --- | --- | --- |
| `core/` | Turns a knob's position into a real value and into text, like 0.5 into `1.0k` | Makes sound |
| `dsp/` | Makes and changes sound, 128 samples at a time | Knows what a button is |
| `modules/` | Reads `.syn`, `.efx` and `.drm` files and plays them | |
| `engine/` | Four tracks: their chains, steps, scenes, tape and mix | Draws anything |
| `ui/` | Buttons, knobs and pads in, a picture out | Touches a sound card |
| `hal/` | The unit's own hardware | Decides anything |

That separation is why the tests work. A test makes an engine and a screen, sends them the bytes a real panel would, and looks at what happened. There's no hardware to pretend about.

## One press, all the way through

Following one thing from start to finish is the quickest way in. Say you press **SEQ**.

1. **`hal/surface.cpp`** gets three bytes from the panel, `90 07 7F`. `decode()` turns them into an `Event`: button down, SEQ.
2. **`ui/app.cpp`, `App::handle()`**, is where every event arrives. First it asks whether a hand did it (`phantom()` and `stray()`, and [here's why](22-under-the-hood.md#telling-a-hand-from-an-accident)). Then it passes it on.
3. **`ui/buttons.cpp`, `App::button()`**, is one long `switch` with a `case` for each button. SEQ's case opens STEPS, or SCENES if you're there already.
4. **`ui/app.cpp`, `App::set_view()`**, changes `view_`. That one variable is which screen you're on.
5. Up to a twentieth of a second later, **`App::model()`** in `ui/views.cpp` describes the screen: the title, the three button names, the settings, the picture. It's only a description, a `screen::Model` with words and numbers in it.
6. **`ui/screen.cpp`, `render()`**, draws that description. It has no idea what STEPS is.

The step from 5 to 6 is worth remembering. Nothing in MAGPIE draws on the screen as it goes. It says what should be there, and one piece of code draws it. That's why the [spoken screen](09-accessibility.md#hearing-the-screen) could be added without touching any of the screens: it reads the same description out loud.

A pad is the same until step 3, where it goes to `ui/pads.cpp` instead, and from there to `Engine::note_on()`.

## I want to change…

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

## The rules that keep it working

These aren't style. Each one is here because breaking it makes a click, a freeze or a lost song.

### The sound can't wait

There are 2.9 milliseconds to make each block of sound. It has a thread of its own that does nothing else, and `Engine::render()` is what it runs. So nothing `render()` calls may:

- **ask for memory** (`new`, or a `vector` that grows)
- **open a file**
- **wait** for another thread

If you need a buffer, make it when the effect is made, in its constructor. Everything in `dsp/common.hpp` is safe to use.

The other work happens on other threads: the buttons and the screen on one, MIDI on another, and long files from the card on a third. [Never late](03-architecture.md#never-late) has more on how they hand things over.

### One lock, held briefly

The buttons and the sound both use the engine, so there's one lock between them. Before you touch `e_`, take it:

```cpp
auto g = e_.lock();
e_.track(t_).mix.mute = true;
```

It lets go by itself at the closing bracket. Two things catch everyone out, me included:

- **A function marked `// engine lock held` expects you to have it already.** If it takes the lock again, MAGPIE freezes, because it's waiting for itself.
- **Don't do slow work while holding it.** Read the file first, then take the lock and swap the result in.

### Say what happened

Every press answers, even if the answer is that there's nothing to do here. That's `say("NO STEPS ON THIS TRACK", 900)`, with how many milliseconds it stays up. A button that does nothing and says nothing feels broken.

### Keep it undoable

If it changes someone's music, SHIFT and − has to bring it back. Call one of these **before** the change, with the lock held:

| Before changing | Call |
| --- | --- |
| Steps | `keep_steps("NAME")` |
| A whole track | `keep_track("NAME")` |
| One setting | `begin_edit(device)` |

### Old projects still open

A project keeps a device's settings as a row of numbers, in order. So a new setting goes **after** the ones that are there, and 0 has to mean "how it sounded before you added this". An old file has nothing in that place, and nothing reads as 0.

### Not only on the pads

Anything a pad can do, the ENCODER and the buttons can do too. It's [the fourth rule of the design](04-navigation.md#the-rules), and it's also what would let MAGPIE run on something without pads.

### Don't edit what's generated

`firmware/gen/` and `docs/07-devices.md` are written by scripts, and your change would be gone the next time they run. Change what they're made from instead:

| To change | Edit | Then run |
| --- | --- | --- |
| A setting, a label, a default | `tools/build_map.py` | `python3 tools/build_map.py`, then `python3 tools/gen_params.py` |
| A preset, or a file that's built in | `firmware/presets/` or `firmware/modules/` | `python3 tools/gen_presets.py` |

## Recipes

Smallest first. Each of these has been done several times, so there's always one to copy from.

### Add a line to the menu a tap of SHIFT opens

One line in `here_items()`, in `ui/here_view.cpp`, under the screen it's for:

```cpp
job("REVERSE THE STEPS", "", [this] { auto g = e_.lock(); reverse_steps(); });
```

That's the words, the shortcut to show beside them, and what to do. 24 letters at most. The `here` test tries every line on every kind of track, so yours is tested as soon as it's there.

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

## Tests

A test is a function that presses buttons and checks what happened.

```cpp
TEST(steps_open) {
  Rig r;                                   // an engine, a screen and a panel
  r.send(tap(Button::Seq));                // press SEQ
  CHECK(r.app.view() == View::Step);       // are we on STEPS?
}
```

`TEST` adds it to the list by itself. `Rig`, `tap`, `pad` and the rest are in `tests/rig.hpp`, and the tests are sorted by what they're about: `test_steps.cpp`, `test_effects.cpp`, `test_screens.cpp` and so on.

| Command | What it runs | Roughly |
| --- | --- | --- |
| `make check` | The tests for the files you've changed | Seconds, once it's built |
| `make check ONLY="steps erase"` | The ones you name | |
| `make test` | All of them | Two or three minutes on two cores |
| `make walk` | Robots pressing things at random, for hours of play | A minute |

The first build takes a few minutes, because it's made with memory checks on. After that it only builds what changed.

**`make walk` is the one that finds what you didn't think of.** It plays long random sessions, and every time the screen moves there has to have been a reason. When it fails, it prints what was pressed.

**You can look, too.** `make sim` plays a session and saves every screen as a picture in `build/sim`, and the sound as a WAV.

GitHub runs the same checks on every push and pull request, so if your machine can't, let it.

## When it doesn't work

| What you see | Usually |
| --- | --- |
| It freezes | The lock, taken twice. Look for a call to something marked `engine lock held` without it, or a function that takes it when you have it |
| It clicks, only on the unit | Something slow in `render()`. The last lines of `autorun/last-run.log` on the card say how long the slowest block took, and where in the song |
| `undefined reference to` | A new file that isn't in `SRC` |
| The screen says something else | A later `say()`, or an overlay from another screen. Search for the words |
| A test fails that you didn't touch | Read its comment. They say what went wrong the first time, and it's often the same thing again |
| It works in the browser and not on the unit | Speed, or the real panel. MENU, SYSTEM, MEASURE DSP says what each sound costs |

## If you'd like to send it back

Open a pull request. It doesn't have to be finished, and a question is fine. What helps most is saying what you wanted it to do, because that's the part I can't get from the code. If it changes how something is used, change the page in `docs/` that describes it as well. The docs are part of the same repo for that reason.

If you're looking for a first one, a preset or a line in the SHIFT menu are both small enough to finish in an evening. [Open questions](10-open-questions.md) has the bigger ones.
