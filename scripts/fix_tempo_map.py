#!/usr/bin/env python3
"""Find and fix cut-short bars in a REAPER project's tempo map.

A time signature marker starts a measure where it sits. Put one in the middle of a bar and the
bar before it is cut short, which REAPER draws as a 2-beat bar and counts oddly, and a chart
exported from it gets bars lasting half as long at double the tempo.

Two cases, both fixed without moving anything in time:

  * The marker repeats the signature already in force. The signature is stripped off it; the
    marker stays, so its time and tempo are untouched.
  * The marker changes the signature. The bar it cuts is really a short bar of its own, so a
    signature of that length goes on the marker at its start (7 beats after a 10/4 is 7/4).
    Added in the unit of the bar it cuts: 2 beats of 4/4 is 2/4, 3 beats of 7/8 is 3/8.

Works on the saved .RPP and never touches it: the result is a new file beside it. Marker
times are stored in seconds there, so editing the file does not shift the markers the way
unticking the signature in REAPER's own dialog does.

    fix_tempo_map.py project.RPP            write project-tempofix.RPP
    fix_tempo_map.py project.RPP --check    report only, exit 1 if anything is cut short
"""

import argparse
import re
import sys
from pathlib import Path

EPS_QN = 0.01          # a bar this close to whole is whole
SNAP_QN = 0.005        # an existing marker this close to where a signature belongs is that marker
WHOLE_BEAT_EPS = 1e-3  # a cut-short bar this close to a whole number of beats is that many beats
POINT = re.compile(r"^(\s*)PT (\S+) (\S+) (\d+)(.*?)(\r?\n?)$")
HEADER_TEMPO = re.compile(r"^\s*TEMPO (\S+) (\d+) (\d+)")


class Point:
    def __init__(self, line_index, match):
        self.line = line_index
        self.indent = match.group(1)
        self.time_text = match.group(2)
        self.bpm_text = match.group(3)
        self.shape = int(match.group(4))
        rest = match.group(5).split()
        self.packed = int(rest[0]) if rest else None
        self.eol = match.group(6)
        self.time = float(self.time_text)
        self.bpm = float(self.bpm_text)

    @property
    def sig(self):
        if self.packed is None:
            return None
        return (self.packed & 0xFFFF, self.packed >> 16)


def bar_len(sig):
    return 4.0 * sig[0] / sig[1]


def stamp(seconds):
    return f"{int(seconds // 60)}:{seconds % 60:06.3f}"


def read_points(lines):
    points = []
    inside = False
    for i, line in enumerate(lines):
        if "<TEMPOENVEX" in line:
            inside = True
            continue
        if inside and line.strip() == ">":
            break
        match = POINT.match(line) if inside else None
        if match:
            points.append(Point(i, match))
    return points


def header_signature(lines):
    for line in lines:
        match = HEADER_TEMPO.match(line)
        if match:
            return (int(match.group(2)), int(match.group(3)))
    return (4, 4)


def beats_at_each_point(points):
    qn = [0.0]
    for i in range(1, len(points)):
        qn.append(qn[-1] + (points[i].time - points[i - 1].time) * points[i - 1].bpm / 60.0)
    return qn


def find_problems(points, start_sig):
    """Each cut-short bar, as ('strip', point) or ('stub', start_qn, (num, den), cutter)."""
    qn = beats_at_each_point(points)
    problems = []
    current, grid = start_sig, 0.0

    for i, point in enumerate(points):
        if point.sig is None:
            continue

        length = bar_len(current)
        offset = (qn[i] - grid) % length
        if offset > EPS_QN and length - offset > EPS_QN:
            if point.sig == current:
                problems.append(("strip", i))
                continue

            beats = offset * current[1] / 4.0
            if abs(beats - round(beats)) < WHOLE_BEAT_EPS and round(beats) >= 1:
                problems.append(("stub", qn[i] - offset, (round(beats), current[1]), i))
            else:
                problems.append(("unfixable", i, offset))

        current, grid = point.sig, qn[i]

    return problems, qn


def sig_text(num, den):
    # Two bits per beat, first beat the accent: what REAPER writes for every signature.
    pattern = 1 + sum(2 << (2 * b) for b in range(1, num))
    return f' {num | (den << 16)} 0 1 0 "" 0 {pattern} 0 A{"B" * (num - 1)}'


def build_output(lines, points, qn, problems):
    out = list(lines)
    inserts = []          # (after_line_index, new_line)
    report = []

    for problem in problems:
        kind = problem[0]
        if kind == "strip":
            p = points[problem[1]]
            out[p.line] = f"{p.indent}PT {p.time_text} {p.bpm_text} {p.shape}{p.eol}"
            report.append(f"  {stamp(p.time)}  repeated {p.sig[0]}/{p.sig[1]} mid-bar: signature removed, tempo kept")

        elif kind == "stub":
            _, start_qn, (num, den), cutter = problem
            anchor = next((j for j in range(len(points)) if abs(qn[j] - start_qn) < SNAP_QN), None)
            if anchor is not None:
                p = points[anchor]
                out[p.line] = (f"{p.indent}PT {p.time_text} {p.bpm_text} {p.shape}"
                               f"{sig_text(num, den)}{p.eol}")
                where = stamp(p.time)
            else:
                before = max(j for j in range(len(points)) if qn[j] <= start_qn)
                p = points[before]
                seconds = p.time + (start_qn - qn[before]) * 60.0 / p.bpm
                inserts.append((p.line, f"{p.indent}PT {seconds:.12f} {p.bpm_text} {p.shape}"
                                        f"{sig_text(num, den)}{p.eol}"))
                where = stamp(seconds) + " (new marker)"
            cut = points[cutter]
            report.append(f"  {where}  bar cut off by the {cut.sig[0]}/{cut.sig[1]} at {stamp(cut.time)}: "
                          f"given its own {num}/{den}")

        else:
            p = points[problem[1]]
            report.append(f"  {stamp(p.time)}  NOT FIXED: cuts a bar after {problem[2]:.3f} beats, "
                          f"which is not a whole number of the bar's own beats")

    for after, text in sorted(inserts, key=lambda x: -x[0]):
        out.insert(after + 1, text)

    return out, report


def verify(original_points, output_lines, start_sig):
    """The fixed file must have every original marker at the same time and tempo, and no
    cut-short bar left that was fixable."""
    fresh = read_points(output_lines)
    kept = {(p.time_text, p.bpm_text, p.shape) for p in fresh}
    lost = [p for p in original_points if (p.time_text, p.bpm_text, p.shape) not in kept]
    leftover, _ = find_problems(fresh, start_sig)
    leftover = [p for p in leftover if p[0] != "unfixable"]
    return lost, leftover, len(fresh) - len(original_points)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("project", type=Path)
    parser.add_argument("--check", action="store_true", help="report only, write nothing")
    parser.add_argument("--out", type=Path, help="where to write; default is beside the project")
    args = parser.parse_args()

    with open(args.project, newline="", encoding="utf-8", errors="surrogateescape") as f:
        lines = f.readlines()

    points = read_points(lines)
    if not points:
        sys.exit("no tempo envelope found in that file")
    if any(p.shape != 1 for p in points):
        sys.exit("this project has tempo ramps (non-square points); the beat math here assumes "
                 "instant steps, so nothing was checked")

    start_sig = header_signature(lines)
    problems, qn = find_problems(points, start_sig)
    print(f"{len(points)} tempo markers, {sum(1 for p in points if p.sig)} set a time signature")

    if not problems:
        print("no cut-short bars")
        return 0

    output, report = build_output(lines, points, qn, problems)
    print(f"{len(problems)} cut-short bar(s):")
    print("\n".join(report))

    if args.check:
        return 1

    target = args.out
    if target is None:
        target = args.project.with_name(args.project.stem + "-tempofix" + args.project.suffix)
        n = 2
        while target.exists():
            target = args.project.with_name(f"{args.project.stem}-tempofix{n}{args.project.suffix}")
            n += 1

    lost, leftover, added = verify(points, output, start_sig)
    if lost or leftover:
        print(f"\nNOT WRITTEN. Self-check failed: {len(lost)} markers moved or changed, "
              f"{len(leftover)} bars still cut short")
        return 2

    with open(target, "w", newline="", encoding="utf-8", errors="surrogateescape") as f:
        f.writelines(output)

    print(f"\nself-check: every original marker kept at the same time and tempo, "
          f"{added} marker(s) added, no fixable cut-short bar left")
    print(f"wrote {target}")
    print("open that copy in REAPER; the original was not touched")
    return 0


if __name__ == "__main__":
    sys.exit(main())
