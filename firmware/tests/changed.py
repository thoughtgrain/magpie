"""Which tests a change needs: `make check` runs these and nothing else.

I give it the files that changed (or it asks git, against --since), and it prints the names to
hand to magpie-tests, then after a | the engines whose random sessions are worth walking. It never
says "all of them". That's `make test`, or the button on GitHub, for when I want it.
"""
import re
import subprocess
import sys
from pathlib import Path

STEPS = "steps screens:steps gen gen_print gen_engines first_time"
MAP = [  # the first that fits, most particular first
    ("firmware/modules/", "modules phase_bend organ file_drums gen_engines presets kinds"),
    ("firmware/src/ui/song_view", "song same_scene twelve_bars"), ("firmware/src/ui/racks_view", "effects_rework"), ("firmware/src/ui/name_view", "presets"), ("firmware/src/ui/copy_view", "shortcuts"), ("firmware/src/ui/pattern_view", "shortcuts playing_more"), ("firmware/src/ui/hands", "shortcuts"), ("firmware/src/engine/engine", "engine_audio engine_lanes sequencer click meter cores"),
    ("firmware/src/engine/racks", "effects_rework"),
    ("firmware/src/ui/step_view", STEPS), ("firmware/src/ui/values_view", STEPS), ("firmware/src/ui/gen_view", STEPS),
    ("firmware/src/ui/erase_view", "erase"), ("firmware/src/ui/tape_view", "tape screens:record"),
    ("firmware/src/ui/main_view", "main_tone sound_eq ott"),
    ("firmware/src/dsp/tone", "main_tone sound_eq ott"),
    ("firmware/src/ui/preset_view", "presets kinds fx_presets hear_and_find"), ("firmware/presets/", "presets kinds fx_presets"), ("firmware/gen/presets", "presets kinds fx_presets"), ("firmware/src/ui/second_view", "second_sound screens:sound"),
    ("firmware/src/ui/lean_view", "lean screens:sound"), ("firmware/src/ui/envelope_view", "envelopes screens:sound"),
    ("firmware/src/ui/arp_view", "arp first_time"), ("firmware/src/engine/arp", "arp first_time"), ("firmware/src/ui/settings_view", "settings_work parity"),
    ("firmware/src/ui/export_view", "export"), ("firmware/src/engine/export", "export"), ("firmware/src/engine/disk", "export file_samples stems"), ("firmware/src/dsp/tone", "sound_eq export"), ("firmware/src/ui/keep_view", "autosave stems"), ("firmware/src/ui/bounce_view", "kit bounce"), ("firmware/src/engine/bounce", "kit bounce"), ("firmware/src/dsp/minty", "minty fx_presets devices_stable"), ("firmware/src/dsp/slicers", "slicers devices_stable"), ("firmware/src/dsp/sources", "slicers kit engine_audio devices_stable touch envelopes apx"), ("firmware/src/ui/speak", "words"), ("firmware/src/ui/measure", "app"), ("firmware/src/ui/pictures", "words"),
    ("firmware/src/ui/screen", "words app one_ink dark_screen"), ("firmware/src/ui/text", "words one_ink"), ("firmware/src/ui/palette", "app one_ink dark_screen"), ("firmware/src/ui/names", "words one_ink"),
    ("firmware/src/ui/views", "app flow steps screens:sound screens:effects"),
    ("firmware/src/ui/app", "app flow steps erase button_pass screens:sound screens:effects screens:steps"),
    ("firmware/src/ui/buttons", "app flow steps shortcuts button_pass here first_time"), ("firmware/src/ui/knobs", "app flow button_pass screens:sound screens:effects"),
    ("firmware/src/ui/lists", "app loading presets effects_rework hear_and_find"), ("firmware/src/ui/edits", "app erase whole_track"), ("firmware/src/ui/pads", "app flow effects_rework erase steps"),
    ("firmware/src/hal/midi", "midi_and_panel midi_router midi_sync"), ("firmware/src/hal/surface", "midi_and_panel flow"),
    ("firmware/src/hal/", "midi_and_panel"), ("firmware/src/main.cpp", ""),
    ("firmware/projects/", "whole_track"), ("firmware/src/engine/files", "files whole_track loading user_files tails_and_saving scene_sounds renamed"),
    ("firmware/src/engine/gen", "gen gen_print gen_engines"), ("firmware/src/engine/midi", "midi_router midi_sync"),
    ("firmware/src/engine/cores", "cores"),
    ("firmware/src/engine/lanes", "engine_lanes effects_rework scene_sounds second_sound"), ("firmware/src/engine/pattern", "sequencer steps"), ("firmware/src/engine/sequencer", "sequencer engine_audio meter arp touch song"),
    ("firmware/src/engine/takes", "tape sequencer meter whole_track"), ("firmware/src/engine/midi_out", "midi_router midi_sync"), ("firmware/src/engine/modulation", "engine_audio engine_lanes touch shortcuts"),
    ("firmware/src/engine/scene_sounds", "scene_sounds same_scene tails_and_saving"), ("firmware/src/engine/scenes", "scene_sounds song same_scene meter"),
    ("firmware/src/engine/", "sequencer engine_audio engine_lanes scene_sounds song same_scene tape cores"),
    ("firmware/src/dsp/scales", "scales"), ("firmware/src/dsp/tuning", "tuning apx scales"), ("firmware/src/dsp/", "engine_audio devices_stable touch envelopes apx"),
    ("firmware/src/modules/", "modules phase_bend organ file_drums"), ("firmware/src/core/", "params"), ("firmware/gen/", "params default_project"),
    ("firmware/tests/test_", "TESTS"), ("firmware/tests/rig.hpp", "app"), ("firmware/tests/main.cpp", "app"), ("firmware/tests/", ""), ("firmware/web/", ""), ("firmware/sim/", ""), ("firmware/packaging/", ""),
    ("firmware/Makefile", ""), ("firmware/", "app"),
]
WALK = ("firmware/src/ui/", "firmware/src/hal/surface")


def edited(diff: str) -> list[str]:
    """The tests that were themselves changed, from the functions the diff is in."""
    names = {n for f in Path(__file__).parent.glob("test_*.cpp") for n in re.findall(r"^TEST\((\w+)\)", f.read_text(), re.M)}
    return [n for n in dict.fromkeys(re.findall(r"^(?:@@.*@@ |\+)TEST\((\w+)\)", diff, re.M)) if n in names]


def main() -> int:
    args = sys.argv[1:]
    diff = ""
    if args == ["--songs"]:  # which of the songs in sim/ I've been working on, for `make journey`
        files = subprocess.run(["git", "status", "--porcelain", "--", str(Path(__file__).parent.parent / "sim")], capture_output=True, text=True, check=True).stdout
        songs = {"journey_script.inc": "track", "files_script.inc": "files", "kit_script.inc": "kit", "slicer_script.inc": "slicers", "techno_script.inc": "techno", "blues_script.inc": "blues"}
        print(" ".join(song for file, song in songs.items() if file in files))
        return 0
    if args and args[0] == "--since":
        root = subprocess.run(["git", "rev-parse", "--show-toplevel"], capture_output=True, text=True, check=True).stdout.strip()
        run = lambda *a: subprocess.run(["git", "-C", root, *a], capture_output=True, text=True, check=True).stdout.split("\n")
        diff = "\n".join(run("diff", "-U0", args[1], "--", "firmware/tests"))
        args = run("diff", "--name-only", args[1]) + run("ls-files", "--others", "--exclude-standard")
    want: list[str] = []
    for path in filter(None, args):
        for start, tests in MAP:
            if path.startswith(start):
                want += [t for t in tests.split() if t not in want]
                break
    if "TESTS" in want:
        want.remove("TESTS")
        want += [t for t in edited(diff) if t not in want]
        want = want or ["app"]  # something they all share: the quickest that shows it builds and runs
    print(" ".join(want), "|", "strike lattice" if any(p.startswith(WALK) for p in args) else "")
    return 0


if __name__ == "__main__":
    sys.exit(main())
