# Glint

Glint is the page I use to work on MAGPIE with a real MPC Sample on the desk. It shows the unit's screen, lets me change the numbers inside any sound or effect while I listen, measures it against recordings of the real thing, and puts new builds on the unit.

It's named for the flash of something shiny that gets a magpie's attention, because most of this work is spotting small differences in a sound.

It only runs on your own computer. It isn't in a release, and it isn't on the site.

## Start it

You need what MAGPIE is built with: Python, a C++ compiler, make, and zig (`pip install ziglang`). From `firmware/`:

```sh
make glint
```

The first time takes a few minutes, because it builds a copy of MAGPIE for the page. Then your browser opens at `http://127.0.0.1:8010`. Control and C in the terminal stops it.

It works out what's in the C++ code when it starts. If you change that code by hand while it's open, press **Build, and don't push**, and reload the page.

To look around without a unit, run `make glint ARGS=--pretend`. That gives you a pretend MPC Sample with a working screen and buttons, and no sound of its own.

## Connect to the unit

1. Turn on SSH on the unit. On firmware 1.4 that's Developer Mode: MIDI Config, then Dev Enhancements. On 1.3 it's the community [root SSH](https://github.com/orrpunk-art/mpc-sample-root-ssh) package.
2. Plug the unit into your computer with a USB-C cable.
3. In a terminal, run the SSH command that reaches it, and say yes when it asks about the key. The usual one is `ssh root@192.168.155.1`.
4. In Glint, open **Not connected** at the top, type that same command, and press **Connect**.

Glint can't type a password for you, so the unit has to accept an SSH key. If something's in the way, the line under the command says what it is.

**Save your project on the unit first.** Starting a build closes whatever is running.

The two buttons at the ends of the top bar put away the list of sounds and the MPC, for when you want the room. The keys `[` and `]` do the same. When there's enough room, the graphs go two by two, so you can see all four at once.

## Change a sound

MAGPIE's names are in capitals on the MPC and in its files. The page shows them in ordinary letters because they're easier to read, so RHODES BARK is Rhodes Bark here. Abbreviations like EQ and FM keep theirs. You can type names either way, and they're saved in capitals.

Pick a sound on the left. The magnifying glass, or the `/` key, finds one by name. Everything MAGPIE makes a sound with is there: the synths and drums, and the effects.

**What makes the sound** has a dial for every number inside it, the ones a player never sees.

- Drag a dial to turn it. Hold Shift to go slowly, and double-click to put it back. The arrow keys work too, and you can type a number.
- Straight up is where the number started. The blue wedge is how far you've turned it. All the way round is four times as much one way, and a quarter the other.
- **What changes it most** is at the top. Glint finds that out by moving each number a little and listening for a difference. Numbers that do nothing right now are left out, so if LATTICE is on FM, you get the dials for FM and not the ones for PLUCK. Untick **Only what you can hear now** for the rest.

Pick a dial and the bar above shows the line of code it's from, with its number marked, and a small copy of the waveform so you can watch it change.

**The names are guesses.** Numbers in code don't have names, so they're worked out from the line around them: "swing, with BARK" is how much BARK adds to `swing`. Click a name in the bar to type a better one. Names are saved in `dev/names.json`, and that goes in git, so you only have to do it once.

**Code** shows the same numbers in their lines, and you can drag them there as well. For a sound that's a text file, **File** is the whole text to edit. A few numbers are only in the code and not on a dial, like the 100 that turns a percentage into a fraction, because there's nothing to tune in them.

**Snapshots** keep a sound's numbers under a name, so you can try something else and come back. **Reset** puts this sound back to what the code says. **Save to the code** writes your changes to the files without building.

**Knobs on the MPC** are the ones a player has. Turn them to hear your change at other settings. They don't change what gets built, unless you've picked a preset.

Your changes are counted at the top. Open that to see each one, and to put any of them back.

## Work on the presets

These are the presets that come with MAGPIE, from the files in `firmware/presets`. **Presets**, at the top of the left side, lists all of them by sound. You can narrow it to one kind, like keys or bass, and the magnifying glass finds one by name.

Pick one and you hear it. **What's in this preset** has every setting the sound has. The fainter ones aren't in the preset, so MAGPIE leaves them where the sound starts. For STRIKE, pick a drum to see its settings, and tick **Hear the whole kit** for all eight.

- Turning a knob changes the preset. The small mark outside the knob is where it was saved, and a double-click goes back there.
- You can rename it, change its kind, duplicate it or delete it. **Undo** takes back any of those.
- To make a new one, pick **None**, set the knobs how you like them, and press **New preset from these knobs**.
- **See it as text** is the preset as it is in the file. A few have a second sound or lean settings, and that's where you edit those. The page can't play them, so listen on the MPC.

Nothing is written until **Save to the code** or **Build and push**. Only the lines you changed are different afterwards, so the comments and the order stay as they are. If a line has a knob or a value the sound doesn't have, it won't save, because MAGPIE stops reading a file at the first line it doesn't understand and would lose the presets after it.

`make check` wants at least 20 presets for the main engines and 5 for each effect, so deleting too many fails the tests.

### Before and after

As soon as you change something, the scopes show how it was as the wide soft line, with how it is now on top. That works for presets and for the numbers inside a sound. If you've imported a recording as well, pick which of the two to compare with.

**Over time** is the whole sound from left to right, with low pitches at the bottom, and brighter where it's louder. The white line is the middle of the sound, so when it falls, the sound is getting duller. This is where you see what a decay or a filter setting does, because it's hard to see in the wave. A small copy stays in view above the preset's knobs while you turn them.

## Build and push

**Build and push** writes your numbers into the code, builds MAGPIE, starts it on the MPC, and puts the sound you're working on onto the track you're on. The first build takes a few minutes. After that it's about a minute.

It runs the tests first, unless you turn that off in the menu beside it. If one fails, nothing is pushed. The menu also has:

- **Build, and don't push**, **Push the last build** and **Run the tests**, for one step at a time.
- **Send this sound without building.** This works for the sounds that are text files, like the Rhodes, because MAGPIE can read those while it runs. LATTICE, STRIKE and the built-in effects are C++, so the MPC needs a build to hear a change in one.
- **Read the MPC's log**, for when something goes wrong there.

The build goes into the unit's memory, not onto its flash or your SD card, so it's gone when you switch off. It does use the `MAGPIE` folder on the card, the same as a normal MAGPIE, so your projects and presets are there.

**Back to Akai's software** is under the connection button at the top. Holding SHIFT and STOP on the unit does the same, and so does a crash. If your computer goes away, the unit goes back by itself after four hours.

Your numbers are now in the files, so `git diff` shows what changed, and `git checkout` takes it out again.

## The screen

Once a build from Glint is running, its screen shows up on the right with all of its buttons, knobs and pads. The sound comes out of the MPC. Right-click holds a button or pad down, for things like SHIFT and a pad.

Below it are some numbers from the unit. **Processor** is how much of the time it has for sound it's really using. **Clicks** goes up by one each time it runs out.

**This computer** runs MAGPIE in the page, so you can try something without the unit. Your changed numbers are in it straight away.

## Compare it with a recording

Import recordings of the real thing: WAV, AIFF, FLAC, MP3, OGG or M4A. The recording is the wide soft line, and MAGPIE is the thin bright one.

- **For a synth,** use one note in each file, with nothing else playing. Glint works out which note it is, and you can correct it. Set **How hard** and **Held for** as near as you can to how it was played.
- **For a drum,** use one hit in each file. For STRIKE, pick which drum it is.
- **For an effect,** something has to go into it first. Pick a click, a drum hit, a plucked note or a chord, or import a dry sound of your own. Then the recording has to be the real effect with that same sound going in. The easiest way is to send your own dry sound through the real one, and import both.

These are the pictures. **Over time** is explained under [Before and after](#before-and-after).

- **Waveform** is either a close-up, with the two slid to where they match best, or all of it.
- **Overtones** is how loud each multiple of the note is. The number above is how far off MAGPIE is, in dB. For drums and effects it's each third of an octave, because they don't have neat overtones.
- **How it fades** is how loud they are over time.

The buttons below pick the moment, because a sound can be right at the start and wrong a second later. You can play the two, or one after the other.

**The wave can look different and still sound the same.** Ears hardly notice where each overtone starts, but it changes the shape a lot. So the score comes from the overtones and the fade, and not from the wave.

**Fit to the recording** shows up when you pick a number. It tries about sixty values and keeps the one that comes closest to all the recordings you've ticked. It's good at finding one wrong number. It doesn't know what the numbers mean, so if the shape of the sum is wrong, it'll only find the least bad answer. For a synth, use a low note, a middle one and a high one, or it'll fix one and spoil the others.

Your recordings are kept in `dev/recordings`, and git ignores them. They're for measuring. Don't put them in MAGPIE.

## How it works

| File | What it does |
| --- | --- |
| `glint.py` | The part that runs on your computer: the files, the builds, and SSH |
| `page/` | The page. `measure.js` compares two sounds and `numbers.js` finds the numbers in a text file |
| `page/presets.js` | Reads a file of presets, and changes one line of it at a time |
| `page/names.js` | Works out a name for each number |
| `tweak.py` | Finds the numbers in the C++ engines, and writes new ones back |
| `probe.cpp` | Plays one note of a sound, for the page. It's MAGPIE's own code, compiled for the browser |
| `link.cpp` | Inside MAGPIE on the unit: sends the screen out, and takes presses and synths in |
| `pretend.cpp`, `pretend/` | The pretend MPC Sample |
| `check.js` | Checks the measuring against sounds with known answers: `node dev/check.js` |

**How a C++ number can change without a build.** A number in C++ is fixed when it's compiled. So for the page, `tweak.py` writes a second copy of the code where each number is read from a table, and the page changes the table. The MPC's builds use the real code, so nothing there is slower.

**What isn't covered.** SAMPLER, SLICER, LOOPER and the other engines that play your own samples are there for their presets. They don't have dials for the numbers inside them, because `tweak.py` doesn't read their code. A few parts that every engine shares, like the envelope and the pressure response, aren't either. You can still change those in the code and build.

**Why the link is only in dev builds.** It lets another program press buttons and load synths. So it's compiled in by `make dev-device`, and a release doesn't have it. Even then it opens nothing on the network. Glint reaches it through the SSH connection you've already made.

**Why the page has a key.** Glint can build and run programs on your computer, so another website mustn't be able to ask it to. It only answers your own computer, and only the page it opened.
