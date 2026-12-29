#!/usr/bin/env python3
"""The numbers inside the engines that are written in C++: LATTICE, STRIKE, the built-in effects and the rest.

    python3 dev/tweak.py build/dev/tweak build/dev/web

A number in C++ is fixed when it's compiled, so you'd have to build after every change to hear it. For the page's copy
of MAGPIE this writes the same code again with each number read from a table: 1.3f becomes DEV_NUMBER(17). The page
changes the table, and hears it at once. The unit's builds and releases use the real code, so nothing is slower there.

It writes the code and the table into the first folder, and numbers.json, which says where every number is, into the
second. glint.py uses `find` and `put` from here too, to show the numbers and to write new ones into the real code.
"""
import hashlib
import json
import re
import sys
from pathlib import Path

FIRMWARE = Path(__file__).resolve().parent.parent
SOURCES, CORE, INSERTS = "src/dsp/sources.cpp", "src/dsp/core_fx.cpp", "src/dsp/inserts.cpp"
COMMON, EFFECTS, MINTY = "src/dsp/common.hpp", "src/dsp/effects.hpp", "src/dsp/minty.hpp"
FILES = (SOURCES, CORE, INSERTS, COMMON, EFFECTS, MINTY)
# Which functions make each engine's sound. Drawing it and naming its settings aren't in here.
ENGINES = {
    "lattice": (SOURCES, ["Lattice::process", "Lattice::note_on", "Lattice::let_go", "Lattice::sustain_of"]),
    "wavetable": (SOURCES, ["Wavetable::process", "Wavetable::note_on", "Wavetable::let_go"]),
    "swarm": (SOURCES, ["Swarm::process", "Swarm::note_on", "Swarm::let_go"]),
    "strike": (SOURCES, ["Strike::voice_sample", "Strike::fix", "Strike::note_on", "Strike::process"]),
    "grains": (CORE, ["Grains::process"]), "resonator": (CORE, ["Resonator::process"]),
    "drive": (CORE, ["Drive::process"]), "echo": (CORE, ["Echo::process"]),
}
FAMILIES = {"filter": "filter lowpass comb fold", "eq": "eq paraeq", "mod": "chorus flanger phaser wow pitch shifter", "dyn": "gate transient comp", "minty": "minty",
            "dirt": "crush shaper", "delay": "delay tapedly", "analog": "analog", "spring": "spring", "reverb": "room plate reverb ambient"}
for function, ids in FAMILIES.items():
    for one in ids.split():
        ENGINES[one] = (INSERTS, [f"InsertFx::{function}"])

# Parts that aren't in the engine's own function, by the struct they're in, and what to say about them.
PARTS = {"Fdn": (COMMON, "The room itself", "ROOM, PLATE, REVERB and AMBIENT share this, so changing it changes all four"),
         "Bucket": (EFFECTS, "The delay chip", ""), "Springs": (EFFECTS, "The springs", ""),
         "Minty": (MINTY, "MINTY", "")}
USES = {"room": "Fdn", "plate": "Fdn", "reverb": "Fdn", "ambient": "Fdn", "analog": "Bucket", "spring": "Springs", "minty": "Minty"}

# 1.3f, or a whole number from 20 up. Smaller whole numbers are nearly always counts and positions, not part of the sound
NUMBER = re.compile(r"(?<![\w.\[\"])(?:(\d+\.\d*|\d*\.\d+)f\b|([2-9]\d|\d{3,5})(?![\w.\"]))")
FALLBACK = re.compile(r'\b(?:PCT|V)\("[^"]*",\s*[\d.]+f?\)')  # PCT("WET", 50): only used if there's no WET knob, and there always is
COUNTS = re.compile(r"\b(constexpr|init|resize|clamp|case|size_t|int|kDeep)\b(?!_cast)|[%\[]\s*\d\d")  # lines whose whole numbers are counts
FIXED = re.compile(r"\bconstexpr\b|\bstatic\b(?! \w+ \w+\()")  # a table that never changes. A static function is as good as any other
TITLES = {"process": "The sound", "note_on": "When a note starts", "let_go": "When a note ends", "sustain_of": "How loud it holds", "voice_sample": "The drums", "fix": "What the knobs come to"}


def _functions(text: str) -> dict[str, tuple[int, int]]:
    """Name to first and last line, for everything written as Class::name(...) { at the left edge."""
    lines, out = text.split("\n"), {}
    for i, line in enumerate(lines):
        m = re.match(r"[\w:<>,&*\s]*?(\w+::\w+)\(", line)
        if m and not line[:1].isspace() and "{" in line:
            end = i
            if not line.rstrip().endswith("}"):
                while end < len(lines) - 1 and lines[end] != "}":
                    end += 1
            out.setdefault(m[1], (i, end))
    return out


def _code(line: str) -> str:
    return line.split("//")[0]


def _about(line: str) -> str:
    return line.split("//", 1)[1].strip() if "//" in line else ""


def read(root: Path = FIRMWARE) -> dict[str, str]:
    return {f: (root / f).read_text(encoding="utf-8") for f in FILES}


def find(texts: dict[str, str] | None = None) -> dict:
    """Where every number is, as the page wants it, and `places`: for each, its file, line, column and text."""
    texts = texts or read()
    names = {m[1]: (m[2], m[3]) for m in re.finditer(r'\{"(\w+)", "([^"]+)", DeviceKind::(\w+)', (FIRMWARE / "gen/devices.inc").read_text(encoding="utf-8"))}
    places, sections_of = [], {}
    for file, function in sorted({(f, fn) for f, fns in ENGINES.values() for fn in fns}) + [(PARTS[p][0], p) for p in PARTS]:
        lines = texts[file].split("\n")
        if function in PARTS:
            first = lines.index(f"struct {function} {{")
            last = lines.index("};", first)
        else:
            first, last = _functions(texts[file])[function]
        # the effects share a function each, so theirs is named by what's being done in it
        sections = [{"title": PARTS[function][1], "about": PARTS[function][2], "rows": []}] if function in PARTS else [{"title": TITLES.get(function.split("::")[1], "The sound"), "about": "", "rows": []}]
        waiting = []
        for n in range(first, last + 1):
            line, code = lines[n], _code(lines[n])
            case = re.match(r"\s*(?:case .*|default): \{\s*//\s*(.+)", line)
            branch = re.match(r'\s*(?:\} else )?if \(id == "(\w+)"[^{]*\{', line)
            if case:
                title, _, about = case[1].partition(":")
                sections.append({"title": title if len(title) < 32 else "And then", "about": about.strip() if len(title) < 32 else case[1], "rows": []})
            elif branch:
                sections.append({"title": ", ".join(names.get(i, (i, ""))[0] for i in re.findall(r'id == "(\w+)"', line)), "about": _about(line), "rows": []})
            heading = re.match(r"\s*// ---- ([^:]+)(?:: (.+))?", line)  # a long part can say where it changes subject
            if heading and function in PARTS:
                sections.append({"title": heading[1].strip(), "about": heading[2] or "", "rows": []})
                waiting = []
                continue
            if line.strip().startswith("//"):
                waiting.append(line.strip()[2:].strip())
                continue
            numbers = [] if FIXED.search(code) else [m for m in NUMBER.finditer(FALLBACK.sub(lambda q: " " * len(q[0]), code)) if (float(m[1]) != 0 if m[1] else not COUNTS.search(code))]
            if numbers:
                indent, row = len(line) - len(line.lstrip()), []
                for m in numbers:
                    row.append({"i": len(places), "at": m.start() - indent, "text": m[1] or m[2], "long": len(m[0])})
                    places.append((file, n, m.start(), m[1] or m[2], len(m[0])))
                sections[-1]["rows"].append({"line": n + 1, "code": line.strip(), "about": " ".join(waiting), "numbers": row})
            waiting = []
        sections_of[file, function] = [s for s in sections if s["rows"]]
    shape = hashlib.sha256(repr([(f, NUMBER.sub("#", t)) for f, t in sorted(texts.items())]).encode()).hexdigest()[:16]
    engines = [{"id": i, "name": names[i][0], "kind": "synth" if names[i][1] == "Source" else "effect", "file": PARTS[USES[i]][0] if i in USES and not any(sections_of[f, fn] for fn in fns) else f, "sections": [s for fn in fns for s in sections_of[f, fn]] + (sections_of[PARTS[USES[i]][0], USES[i]] if i in USES else [])} for i, (f, fns) in ENGINES.items()]
    return {"shape": shape, "count": len(places), "engines": engines, "places": places}


def put(changes: dict[int, tuple[str, float]], texts: dict[str, str] | None = None) -> dict[str, str]:
    """The files with these numbers in them, given as {which: (what it was, what it should be)}. Raises ValueError if one has moved."""
    texts = dict(texts or read())
    places = find(texts)["places"]
    split = {f: t.split("\n") for f, t in texts.items()}
    for i in sorted(changes, reverse=True):  # from the end, so the ones before stay where they are
        was, new = changes[i]
        if not 0 <= i < len(places) or places[i][3] != was:
            raise ValueError("the code has changed since the page read it")
        file, line, at, _, long = places[i]
        s = f"{new:.6g}"
        if "e" in s:
            s = f"{new:.10f}".rstrip("0")
        if long > len(was) or "." in s:  # it had an f, or it needs one now
            s += "f" if "." in s else ".0f"
        text = split[file][line]
        split[file][line] = text[:at] + s + text[at + long:]
    return {f: "\n".join(v) for f, v in split.items() if v != texts[f].split("\n")}


def main() -> int:
    tweak, web = Path(sys.argv[1]), Path(sys.argv[2])
    texts = read()
    found = find(texts)
    (tweak / "dsp").mkdir(parents=True, exist_ok=True)
    web.mkdir(parents=True, exist_ok=True)
    split = {f: t.split("\n") for f, t in texts.items()}
    for i in reversed(range(len(found["places"]))):
        file, line, at, _, long = found["places"][i]
        text = split[file][line]
        split[file][line] = text[:at] + f"DEV_NUMBER({i})" + text[at + long:]

    def write(path: Path, text: str) -> None:  # leave it alone if it's the same, so it isn't compiled again for nothing
        if not path.exists() or path.read_text(encoding="utf-8") != text:
            path.write_text(text, encoding="utf-8")
    for file, lines in split.items():
        write(tweak / "dsp" / Path(file).name, f'#pragma once\n#include "number.hpp"\n#line 1 "{file}"\n'.replace("#pragma once\n", "" if file.endswith(".cpp") else "#pragma once\n") + "\n".join(lines))
    write(tweak / "values.inc", "".join(f"{float(p[3])!r}f,\n" for p in found["places"]))
    write(web / "numbers.json", json.dumps({"shape": found["shape"], "engines": list(ENGINES), "values": [float(p[3]) for p in found["places"]]}))
    print(f"numbers: {found['count']} in {len(found['engines'])} engines")
    return 0


if __name__ == "__main__":
    sys.exit(main())
