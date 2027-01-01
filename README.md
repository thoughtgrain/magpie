# <img src="assets/magpie.svg" width="44" height="44" alt=""> MAGPIE

A sculpting synth and sampler firmware concept for the Akai MPC Sample, inspired with love for the [Torso S-4](https://torsoelectronics.com/).

**Walkthrough site:** https://thoughtgrain.github.io/magpie/ · **Docs:** https://thoughtgrain.github.io/magpie/spec/ · **Play it:** https://thoughtgrain.github.io/magpie/play/ · **Download:** [the newest release](https://github.com/thoughtgrain/magpie/releases)

![MAGPIE on an MPC Sample-style top panel: STRIKE voice page on the monochrome screen, pads lit in Track view](docs/img/magpie-device.png)

It has four tracks, each a sound with up to four effects after it, laid out by the MPC's own printed buttons.

The firmware runs on a real unit, and in the browser. On Oct 28, 2026 Akai announced it's opening the MPC Sample to custom firmware, and this repo is a working answer to what that could be.

## What's new

### Next

**A new look, shared with Magpie on the iPhone**

- **[One ink, on a dark screen or a pale one](docs/06-screen.md#one-ink-on-purpose):** Patterns of dots do what grays used to, and every letter is sharp. Pick DARK or PALE with SCREEN, in the MENU under TEXT AND TOUCH.
- **Three wide settings:** Each column is right under its knob, with room for names in full, like FEEDBACK, and for dB.
- **Lists show eleven lines** in place of five.
- **MIX** shows each track's fader with its meter beside it, and the whole mix as a fifth.
- **16 LEVELS** shows which keys the pads are on.
- **The top line** has the page's name, like VOICE 1/3, and the tempo. DSP is in MIX, under MAIN, and in PROJECT.
- **Tracks and modulators go by number,** 1 to 4, on the screen.

**Tape**

- **[LIFT asks first](docs/04-navigation.md#record-and-tape--sample-record)** when it can only take every layer off at once, like after you open a project. It used to just do it.

### v0.7.4 · December 27, 2026

It's easier to get around, and there's a lot more to play. Some shortcuts have been reworked to be more consistent.

**Getting around**

- **[Tap SHIFT for a menu](docs/04-navigation.md#this-screens-menu):** It lists the jobs that are hardest to reach on the screen you're on, with the shortcut beside each one.
- **[The buttons above the screen](docs/04-navigation.md#the-idea):** On most screens now, B1 and B2 switch between pages and B3 is an action, like MUTE or TURN OFF.
- **[SHAPE](docs/04-navigation.md#shape):** On SOUND, press B2 for TOUCH, 2ND, LEAN, ENVELOPE and EQ, one after another.
- **[The MENU is in groups](docs/04-navigation.md#help-and-the-menu):** It was one list of more than fifty things. Now you pick a group first, like SOUND, STEPS or SETTINGS.
- **[Hold MUTE or PAD FX](docs/04-navigation.md#mix--mute):** From any screen, the pads mute tracks or play effects until you let go.
- **[Hold SHIFT and ERASE to copy](docs/04-navigation.md#copy):** Tap where a step, a scene, an effect or a sound should go. Let go without tapping and there's a list instead.
- **Undo:** SHIFT and − takes back changes to scenes and songs too.

**Shortcuts that moved**

| To | In v0.7.3 | Now |
| --- | --- | --- |
| Keep what you just played, as steps | Hold SEQ, press LOOP | SHIFT and SEQ RECORD |
| Record the mix to a file | SHIFT and SEQ RECORD | MUTE, then B2 until it says RECORD, then B3 |
| TOUCH, 2ND, LEAN, ENVELOPE, EQ | SOUND, B1 | SOUND, B2 |
| LENGTH, SPEED and SWING of a pattern | STEPS, B1 twice | STEPS, B1 until it says PATTERN |
| SONG | SCENES, B1 | SCENES, B2 |
| When the next scene starts | SCENES, B2 | SCENES, B3 |
| A scene at random | SCENES, B3 | SCENES, SHIFT and B3 |
| LOOP PART in a song | B2 | SHIFT and B2 |
| Untie a modulator | B1 | SHIFT and B3 |
| Set up the modulators | KNOB FX, B2 | The same, or SHIFT and pad 15 from any screen |
| Copy and paste | SHIFT and ERASE, twice | Hold SHIFT and ERASE, and tap where it goes |
| Forget what you played | ERASE and LOOP | ERASE and SEQ RECORD |
| Clear a whole track | ERASE and SAMPLE, or PAD BANK | ERASE and PAD BANK. With SAMPLE, the steps stay |

**Settings**

- **[RECORDING](docs/04-navigation.md#settings-pages):** Everything about recording steps and stems is on its own page. It used to be mixed in with the metronome.
- **[METRONOME](docs/04-navigation.md#meter):** This page is only about the click now. It also has METER, which is new: 4/4, 3/4, 5/4, 6/8 or 7/8.
- **[FADER](docs/04-navigation.md#the-fader):** The slider now does what's most useful on the screen you're on. On SOUND it's the track's volume, and on STEPS it's how hard a step hits. The FADER page is where you pick something else for a screen.
- **[TEXT AND TOUCH](docs/04-navigation.md#settings-pages):** If holding a button down is hard, SHIFT and ERASE can stay on after a tap. STEPS FOLLOW and NEW TRACKS are on this page now too.

**Synths**

- **[Rhodes, Wurlitzer and piano](docs/08-instruments.md#tines-reeds-and-piano):** TINES, REEDS and PIANO, with 21 presets between them. They're worked out as you play, with no samples.
- **[PHASE BEND](docs/17-phase-bend.md#step-8-the-page-after):** Ring modulation, noise, two waves that take turns, all eight Casio CZ shapes, and a bend that bounces in time.
- **[A and B sounds](docs/04-navigation.md#a-and-b-a-tracks-other-sound):** Each track can hold two sounds, and you can switch between them while it plays. Hold PAD BANK and tap pad 5 for track 1, 6 for track 2, and so on.

**Presets and samples**

- **226 more presets:** There are 742 now: 437 sounds and 305 for the effects.
- **[KIND and favorites](docs/04-navigation.md#sound--sample):** In a list of presets, B2 shows one kind at a time. SHIFT and a push stars the one you're on.
- **[Hear a sample first](docs/04-navigation.md#browse--sample-select):** Stop on a file and it plays, in time with the song. Push to load it.
- **New files for the card:** Drum loops, blips, wavetables and tunings, in the second download.

**Drums**

- **[Nine more kits](docs/08-instruments.md#the-classic-kits):** Two CR-78s and a 606 are among them. The 808 and 909 are closer to recordings of the real ones.
- **[Tune drums on the pads](docs/04-navigation.md#pad-modes):** TUNE in 16 LEVELS plays one drum or slice at sixteen pitches. FILTER is new, and goes from dark to bright.

**Effects**

- **[ANALOG and SPRING](docs/04-navigation.md#effects--knob-fx):** A delay that darkens and bends like an old pedal, and the spring reverb from a guitar amp.
- **[MINTY](docs/04-navigation.md#minty):** A compressor and an EQ that listen to each other, from my patch for the Polyend Endless. Play harder and the EQ opens up. It can even things out, clamp down, or sag like a tired amp.
- **[26 more chains](docs/04-navigation.md#effects--knob-fx):** 38 in all. Ten are built round ANALOG and SPRING.
- **[Five more PAD FX sets](docs/04-navigation.md#perform--pad-fx):** FILTERS, BUILD UPS, HEAVY, WIDE and ROBOTS.
- **[The slider as a modulator](docs/04-navigation.md#modulators):** Tie several settings to the slider, then hold SHIFT and slide to move them all together.

**Steps, tape and projects**

- **[The PATTERN page](docs/04-navigation.md#the-three-tabs):** The settings for a whole pattern are in one place, like its length and swing. TIGHTEN is new: it pulls your playing closer to the beat, as much or as little as you like.
- **[Change every step at once](docs/04-navigation.md#all-of-them-or-one):** Turn a knob without holding a step, and every step changes together. Hold SHIFT and turn the ENCODER to move the pattern earlier or later.
- **[Tape](docs/04-navigation.md#record-and-tape--sample-record):** Press LOOP twice to keep what you just played and go straight back to the pads for the next layer. LIFT takes layers off one at a time.
- **[NEW PROJECT](docs/04-navigation.md#keeping-your-work):** Start again without quitting. SAVE AS NEW can pick a name at random.

**Speed**

- **[Three cores](docs/04-navigation.md#sound-cores):** The four tracks share three of the unit's cores, so a busy song has more room before it crackles. SOUND CORES in the MENU puts them back on one.
- **Less work:** STRIKE takes less than half the processing it did, and synths from files take less too.

**Bug fixes**

- **Flickering steps:** The velocity bar blinked with every step you wrote.
- **RANDOM modulators:** Set to UNIPOLAR, they stuck at the top and stopped moving.
- **Noisy WARMTH:** That preset turned up everything quiet, hiss included.
- **The metronome:** Its click could push loud music past the top. It's separate from the mix now.
- **Sound that stopped:** If the audio hits an error, it starts itself again.

### v0.7.3 · December 26, 2026

**Fixed**

- **Accented drums:** A hard hit was already at full, so accenting it had nothing left to add, and the kit's compressor flattened the rest. Pads 9–16 now add a small step on top, however hard you hit. ACCENT, on STRIKE's second page, sets how much.

**Housekeeping**

- Changed song titles.

### v0.7.2 · December 26, 2026

**New**

- **[TONEWHEEL](docs/20-blue-magpie.md#3-the-organ-that-wasnt-there), an organ:** nine bars, a pluck, and chords that lock together. **ROTARY** is the spinning speaker to go with it.
- **[UPRIGHT](docs/20-blue-magpie.md#2-a-bass-made-of-wood), a double bass:** a string, a finger and a big wooden box. It's what WOODEN BASS uses now.
- **[Drums from text files](docs/13-modules.md#one-drum):** swap any one of STRIKE's drums for your own. **SHAKER** and **SWISH**, a wire brush, are there to start from.
- **[LIMIT](docs/04-navigation.md#mix--mute):** how early the output starts to round things off, on the last page of MIX.
- **[Your own chains](docs/04-navigation.md#effects--knob-fx):** SAVE THIS CHAIN, name it, and it's there on every track and in every project.
- **[JAZZ BLUES](docs/20-blue-magpie.md):** a slow song made with all of it, press by press, and on the card to take apart.

**Changed**

- The pad of the scene you're in puts its sound and mix back, so it asks first. Press again to undo your changes, or tap an empty pad to keep them as a new scene.
- A song part that stays on the same scene keeps what you've changed.
- A track can have four effects again. v0.7 cut it to three, and that turned out to be one shy of enough: there was never room for a reverb on the end.
- Song parts can be 3, 6, 12 or 24 bars too.
- ROOM has a simpler picture.

**Fixed**

- **Rough chords:** The last step before the output rounded every sound off, however quiet. On one note you wouldn't notice, but several at once turned gritty. In a new project it now leaves the sound alone until it's nearly full.
- **Lost changes in a song:** When the next part of a song used the same scene, the scene was loaded again and undid what you'd changed. Now it carries on.
- **Captured solos:** Capture could only make patterns of certain lengths, so a twelve-bar solo came out as sixteen, with four empty bars. Now twelve stays twelve.

### v0.7 · December 25, 2026

**New**

- **[Capture](docs/04-navigation.md#steps--seq):** play something good without recording, then SEQ + LOOP turns it into steps.
- **[Steps you can read](docs/04-navigation.md#steps--seq):** the title says what's on a step, a synth's steps show the tune, and drums have their names. NOTE, SOUND and VALUES are tabs with the same sixteen steps, and long patterns have a strip along the top.
- **[Pad effects](docs/04-navigation.md#perform--pad-fx) on any track:** the PAD FX pads bring their own effects while you hold them. Five sets to choose from: CLASSIC, DUB, GLITCH, LO-FI and SPACE.
- **[Chains](docs/04-navigation.md#effects--knob-fx):** two or three effects at once, set up to work together. Twelve of them, yours to change after.
- **Scenes from anywhere:** hold SEQ and tap a pad.
- **Song:** [loop one part](docs/04-navigation.md#scenes--seq-seq), start from any part, and see how much is left.
- **Names:** for projects and your presets.

**Changed**

- New tracks start with no effects, and three is the most. Projects you've already made keep every effect they had and sound the same. NEW TRACKS in the METRONOME page brings back the old four.
- While it plays, the steps on the pads follow the music.
- In PERFORM, B3 is SETS. RESET moved to SHIFT + B3.
- PAD BANK onto an empty track goes to its sound first.

**Fixed**

- **Clicks and gaps:** Sound was made only just in time. When the unit was busy with the screen or the card, a moment of it could be late. Now a little is always ready in advance.
- **Stuck pads:** If the arp went on or off while you held a pad, as changing scene can make it do, the note lost track of your finger and kept playing. Now it always ends when you let go.
- **Long lists:** With a track's effects showing above it, a list's last line was hidden behind the settings. Now it's in view.

### v0.6 · December 25, 2026

**New**

- **Your own samples on STRIKE:** any drum can be [a sample](docs/08-instruments.md#your-own-samples), and holding, leaning, rolling and everything else about it works the same.
- **Tape to kit:** a loop [cut at its hits](docs/04-navigation.md#tape-to-kit) onto the drums, with steps that play it.
- **Sound to file:** a synth and all its effects, [as one light instrument](docs/04-navigation.md#sound-to-file).
- **Four slicers:** [SLICER](docs/08-instruments.md#slicer-shuffle-mosaic-and-crumbs) puts a loop's hits on the pads, SHUFFLE rearranges it in time, MOSAIC sorts it by sound, and CRUMBS plays it as grains. They come with 81 presets, and a loop on the tape goes straight in.
- **[BREAK TECHNO](docs/19-break-in.md):** a techno track made with them, press by press, and on the card to take apart.
- **Export:** the song [as files, without playing it](docs/04-navigation.md#exporting-without-the-sound).
- **Stems:** each track to [a file of its own](docs/04-navigation.md#recording-a-song-and-stems), with the mix's EQ, OTT and compressor or without.
- **Autosave:** if the battery runs out, [carry on where you were](docs/04-navigation.md#keeping-your-work).
- **POWER** switches the unit off, and keeps your session first.
- **DOWNTEMPO**, [the song from the docs](docs/16-a-whole-track.md), is on the card to play and take apart.

**Fixed**

- **Hiss from DRIFT:** DRIFT is meant to wander slowly in pitch. On WAVETABLE, SWARM and LATTICE it jumped far too fast, and that's heard as hiss. Now it drifts.
- **LATTICE turning to noise:** With MORPH up, a bright FM sound fed back into itself until it stopped being a note. The feedback is now held at a level that stays in tune.
- **Long recordings:** A recording that reached the eight-minute limit stopped and could be lost. Now it's saved, and the song plays on.

### v0.5 · December 6, 2026

The design became an instrument: a complete firmware that runs from the SD card, and in a browser.

**New**

- **Sequencer:** up to 8 bars a track, [locks on any setting](docs/04-navigation.md), chance, conditions, ratchets, chords and 22 scales. GEN writes parts, and every track has an arp.
- **Pressure:** TOUCH changes a held note, 2ND brings in another sound, and LEAN moves the effects.
- **Tape, scenes and SONG:** loop what a track just played, give each section its own sounds, and put the sections in order.
- **EQ and OTT:** on every sound and drum, and [on the whole mix](docs/04-navigation.md#mix--mute) with presets.
- **Presets:** 222 sounds sorted by kind, and 187 for the effects.
- **Envelopes:** eight kinds, with the sound drawn behind them.
- **Your own files:** synths and effects as [text files](docs/13-modules.md), with any number of samples in them, pictures of their own and [a tutorial for each](docs/14-tutorial-synth.md). Two are built in and explained line by line: [PHASE BEND](docs/17-phase-bend.md) and [DUCK ECHO](docs/18-duck-echo.md). Scala tunings and wavetables load from the card too.
- **Access:** the screen [read aloud over USB](https://thoughtgrain.github.io/magpie/listen/), large text, a lighter pad touch, and a MENU of every shortcut.
- **[A downtempo track](docs/16-a-whole-track.md):** a song from an empty project, press by press, with recordings.

**Changed**

- A new project starts with one drum beat and three empty tracks.
- Settings come three at a time on K1–K3, with SHIFT for the next three.
- Pads play and knobs turn settings. Getting around is on the buttons and the ENCODER.
- Red only means recording.
- It used to be called CHISEL. [Cards and projects carry over](docs/11-building.md#from-chisel).

### v0.4 · design, December 5, 2026

- **New:** reorderable lanes with up to 2 added effects from a library of 23, the WAVETABLE and SWARM synths, the STRETCH source, and HELP.
- **Changed:** COPY moved to SHIFT + ERASE, where it's printed.

### v0.3 · design, December 4, 2026

- **Changed:** plain names. Every stage and device is called what it does.

### v0.2 · design, December 3, 2026

- **New:** the STRIKE drum synth, the LATTICE microtonal synth, APX on both, and the monochrome screen.
- **Changed:** the views sit on the MPC's own printed buttons.

## What's here

| Path | What it is |
| --- | --- |
| [`docs/`](docs/README.md) | The design spec, one chapter per topic |
| [`docs/data/magpie-map.json`](docs/data/magpie-map.json) | The single source of truth: labels, screens, devices, APX. The site reads it at runtime |
| [`tools/build_map.py`](tools/build_map.py) | Generates the JSON; edit tables here |
| [`index.html`](index.html), [`assets/`](assets/) | The walkthrough site: static HTML, CSS and JS, no build step. Also on `gh-pages` |
| [`firmware/`](firmware/) | MAGPIE itself, in C++: the complete firmware. `make test`, `make sim`, `make device`, `make package`. See [`firmware/README.md`](firmware/README.md) |
| `play/` on `gh-pages` | The firmware built for the browser (`make web`), with a box for writing `.syn` and `.efx` files |
| [`site/`](site/) | The docs site: Astro + Starlight. `npm run build` copies `docs/*.md` in and builds to `site/dist`, which goes to `spec/` on `gh-pages` |

## The rules

The printed label wins. It starts with one sound. The ENCODER is the cursor, and the pads are shortcuts. Hands are part of the sound. You can get out of anything. The screen is monochrome, and red only means recording. Nothing is only visual. You can add to it yourself. [Concept](docs/01-concept.md) has the why.

## Running the site locally

The site loads `docs/data/magpie-map.json` with `fetch`, so open it through a local server rather than straight from disk:

```sh
python3 -m http.server 8000
# then open http://localhost:8000
```

## Status

Built, and not proven on hardware yet. The open questions are mostly about Akai's firmware SDK. See [docs/10-open-questions.md](docs/10-open-questions.md).

## Disclaimer

MAGPIE is an independent concept. It isn't affiliated with or endorsed by Akai Professional or Torso Electronics. MPC is a trademark of inMusic Brands; S-4 is a product of Torso Electronics.

## Licence

MIT, see [LICENSE](LICENSE). The bundled screen fonts are JetBrains Mono under the SIL Open Font License 1.1.
