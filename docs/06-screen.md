# 06 · Screen

This page is for reading the screen, and for the thinking behind it. If you'd rather hear it, MAGPIE can [say what's on its screen](09-accessibility.md#hearing-the-screen).

## What's where

Every screen has the same five parts, from top to bottom. Once you've read one, you can read them all.

![SOUND for STRIKE on the 320 × 240 screen, showing the five parts from top to bottom](img/start-01-home.png)

| Part | What it says | Why it's there |
| --- | --- | --- |
| **The top line** | The track's number, the screen, the page, and the tempo | Where you are, at a glance |
| **Three button names** | What B1, B2 and B3 do now | The buttons are right above them |
| **A picture** | What the sound or effect is doing | It helps, but you never need it. Everything in it is also a number |
| **Six settings** | Two rows of three, each column under its own knob. The row the knobs turn has its names in reverse | There are three knobs in a row, so there are three across. SHIFT goes to the second row |
| **The bottom line** | What the pads do here | It changes with the screen |

## One ink, on purpose

The panel can show color. MAGPIE draws in one ink on one background, like an LCD, and leaves color to the pads. Magpie on the iPhone uses the same two colors, so the two look like they belong together.

**SCREEN: DARK or PALE** picks which way around they go. It's in the MENU, under TEXT AND TOUCH. It starts on DARK, pale ink on a dark screen, because that's less glare in a dim room. PALE is better in daylight. Your choice is saved with the other settings, and the picture at startup follows it.

With one ink, nothing on the screen can depend on color, or on telling one gray from another. Every dot is either ink or it isn't. Where I used to use a gray, there's a pattern of dots instead:

| Name | What it looks like | Used for |
| --- | --- | --- |
| Background | `#BFCAB4` | Everything |
| Ink | Solid: `#BFCAB4` on `#161F19`, or the other way around in PALE | All the text, and whatever you're on now. 9.9:1 against the background |
| Dim | Half the dots in DARK, four in five in PALE | A shape that's there but isn't the one you're on: another drum's steps, another track's fader |
| Faint | The ink, one dot in eight | The area under a curve. Never the only sign of anything |
| Rule | The ink, two dots and a gap | The edge of something empty |

All text is solid ink, at 9.9:1. The strictest level in WCAG (AAA) asks for 7:1. It's a small screen, and people use it in bad light.

**Recording is a filled circle and the word REC**, in the top right corner. The button lights up red too, so there are three signs and only one of them is a color.

The patterns are fixed to the screen, not to the shape, so a moving fader doesn't shimmer. They're in `firmware/src/ui/palette.hpp`, and a test checks that no screen ever draws a third color.

Every screen is drawn in the PALE colors, and DARK trades the two in the finished picture. I did it there so no screen has to know about it, and one can't be right in PALE and wrong in DARK. Dim is the one thing that isn't a straight swap. Light dots on a dark screen look bigger than they are, so with four in five, every fader looked as bright as the one you're on.

## Type

- **Values** are 18 pixels, bold.
- **Labels** are 11 pixels, in capitals.
- **Everything is monospaced**, so a column stays lined up with the knob under it.
- **Every dot of a letter is on or off.** There's no smoothing, which is what keeps small letters sharp on this panel.
- **Names are written out where they fit:** FEEDBACK, not FDBK. The engines keep their short names underneath, so presets and projects don't change.

If that's too small, **TEXT SIZE: LARGE** doubles it. It's in the MENU, under TEXT AND TOUCH.

## The pictures

Each sound and effect draws what it's doing, in lines.

| Device | Picture |
| --- | --- |
| STREAM, SAMPLER, STRETCH | The waveform, with marks for where it starts and ends, and where it is now |
| LOOPER | The loop, with a moving head |
| STRIKE | The drum you're changing, as the speaker moves: DECAY is how long it takes to settle, and TUNE how close its waves are |
| WAVETABLE | One wave solid and the other in dots, with a marker for how far through its table each one is |
| SWARM | The main wave, with its detuned copies around it |
| LATTICE | Its wave on VOICE. On the page with TUNING, the notes of the tuning as marks, with the ones playing raised |
| GRAINS | The last 4 seconds, with the part grains are taken from picked out |
| RESONATOR | A bar for each band |
| DRIVE | How it bends the wave |
| ECHO | Each repeat, getting quieter |
| Other effects | A small picture of what they do: a filter's slope, an EQ's curve, a gate's pattern |

**ENVELOPE draws your sound behind the line.** The darker dots are what you'll hear, and the lighter ones are what the envelope takes away.

![ENVELOPE for LATTICE: a bell shape over the engine's waveform](img/start-14-envelope.png)

Other screens use that space too: a grid of scenes, sixteen steps, a fader and a meter for each track, the keys the pads are on, or a bar for each pad effect. A list takes the whole screen and shows eleven lines.

## HELP

HELP is the first line of the MENU (hold SHIFT and push the ENCODER). It draws the panel, outlines the controls that do something here, and fills in the one you touched, with its name and job underneath.

![HELP: a drawing of the panel with K2 filled, and what K2 does](img/start-35-help.png)

## If it's hard to say, it's hard to read

Every screen can also be a sentence, for speech. Writing those turned out to be a good test. When a page was hard to put into words, it was nearly always hard to read as well, and I changed the page.

## For the curious

The screen is 320 by 240 pixels and can show about 20 full pictures a second, so MAGPIE only redraws what changed ([more](11-building.md#the-hardware-for-real)). The label lengths are checked by `tools/build_map.py`, so a name that won't fit never gets as far as the unit.
