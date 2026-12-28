# The dev harness

This is the page I use to work on MAGPIE with a real MPC Sample on the desk. It shows the unit's screen, lets me change the numbers inside a synth while I listen, measures the synth against recordings of the real instrument, and puts new builds on the unit.

It only runs on your own computer. It isn't in a release, and it isn't on the site.

## Start it

You need what MAGPIE is built with: Python, a C++ compiler, make, and zig (`pip install ziglang`). From `firmware/`:

```sh
make harness
```

The first time takes a few minutes, because it builds a copy of MAGPIE for the page. Then your browser opens at `http://127.0.0.1:8010`. Control and C in the terminal stops it.

To look around without a unit, run `make harness ARGS=--pretend`. That gives you a pretend MPC Sample with a working screen and buttons, and no sound of its own.

## Connect to the unit

1. Turn on SSH on the unit. On firmware 1.4 that's Developer Mode: MIDI Config, then Dev Enhancements. On 1.3 it's the community [root SSH](https://github.com/orrpunk-art/mpc-sample-root-ssh) package.
2. Plug the unit into your computer with a USB-C cable.
3. In a terminal, run the SSH command that reaches it, and say yes when it asks about the key. The usual one is `ssh root@192.168.155.1`.
4. Type that same command into the harness and press **Connect**.

The harness can't type a password for you, so the unit has to accept an SSH key. If something's in the way, the line beside the button says what it is.

**Save your project on the unit first.** Starting a build closes whatever is running.

## Test, build and run

- **Test** runs the tests for what you've changed since the last commit.
- **Build** builds MAGPIE for the unit, and again for the page.
- **Send the last build** copies it to the unit and starts it.
- **Test, build and run on the MPC** does all three, and stops at the first one that fails. It saves your synth first.

The build goes into the unit's memory, not onto its flash or your SD card, so it's gone when you switch off. It does use the `MAGPIE` folder on the card, the same as a normal MAGPIE, so your projects and presets are there.

**Back to Akai's software** ends it. So does holding SHIFT and STOP on the unit, and so does a crash. If your computer goes away, the unit goes back by itself after four hours.

## The screen

Once a build from the harness is running, its screen shows up on the page with all of its buttons, knobs and pads. The sound comes out of the MPC. Right-click holds a button or pad down, for things like SHIFT and a pad.

Below it are some numbers from the unit. **Processor** is how much of the time it has for sound it's really using. **Clicks** goes up by one each time it runs out.

**This computer** runs the same build in the page, so you can try something without the unit.

## Change a synth

Pick a file. You get three ways in:

- **Knobs** are the ones you'd have on the unit. Turning them here only changes what you hear.
- **Hidden numbers** are all the others: every number in the file that a player never sees. A slider goes from a third of the number to three times it, or you can type one. The comment above the line is there too, so you know what it's for.
- **The file** is the text itself.

A change is heard and measured straight away on this computer. **Send to the MPC** puts the synth on the track you're on, without building anything, and **Send every change** does it as you go. Nothing is written to the file until you press **Save**.

This works for the synths, drums and effects that are text files in `modules/`: the Rhodes, the Wurlitzer, the piano, the organ, PHASE BEND, the drum kits and so on. LATTICE, WAVETABLE and the others written in C++ don't have a file to open. You change those in the code, and build.

## Compare it with a recording

Drop in recordings of the real thing: WAV, AIFF, FLAC, MP3, OGG or M4A. Each file should be one note, or one hit of a drum, with nothing else playing. The harness works out which note it is, and you can correct it. **How hard** and **Held** tell MAGPIE how to play its version, so set them as near as you can to how the recording was played.

The recording is the wide grey line, and MAGPIE is the thin blue one:

- **Overtones** shows how loud each multiple of the note is. The number above is how far off MAGPIE is, in dB. For a drum it's each third of an octave, because drums don't have neat overtones.
- **The wave** is a few turns of each, slid to where they match best.
- **How it fades** is how loud they are over time.

The buttons above pick the moment in the note, because a synth can be right at the start and wrong a second later. You can play the two, or one after the other.

**The wave can look different and still sound the same.** Ears hardly notice where each overtone starts, but it changes the shape a lot. So the score comes from the overtones and the fade, and not from the wave.

**Fit**, beside a hidden number, tries that number at about sixty values and keeps the one that comes closest to all the recordings you've ticked. It's good at finding one wrong number. It doesn't know what the numbers mean, so if the shape of the sum is wrong, it'll only find the least bad answer. Use a low note, a middle one and a high one, or it'll fix one and spoil the others.

Your recordings are kept in `dev/recordings`, and git ignores them. They're for measuring. Don't put them in MAGPIE.

## How it works

| File | What it does |
| --- | --- |
| `harness.py` | The part that runs on your computer: the files, the builds, and SSH |
| `page/` | The page. `measure.js` compares two sounds and `numbers.js` finds the hidden numbers |
| `probe.cpp` | Plays one note of a file, for the page. It's MAGPIE's own synth code, compiled for the browser |
| `link.cpp` | Inside MAGPIE on the unit: sends the screen out, and takes presses and synths in |
| `pretend.cpp`, `pretend/` | The pretend MPC Sample |
| `check.js` | Checks the measuring against sounds with known answers: `node dev/check.js` |

**Why the link is only in dev builds.** It lets another program press buttons and load synths. So it's compiled in by `make dev-device`, and a release doesn't have it. Even then it opens nothing on the network. The harness reaches it through the SSH connection you've already made.

**Why the page has a key.** The harness can build and run programs on your computer, so another website mustn't be able to ask it to. It only answers your own computer, and only the page it opened.
