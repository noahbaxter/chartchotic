#!/usr/bin/env python3
"""
Reads a REAPER project and writes the data the utility strip draws, as JSON, for
`render_harness --strip`. Positions are in quarter notes, the strip's own unit.

    rpp_to_strip.py <project.RPP> <out.json> [--part "PART DRUMS"]

What it takes from the project:
  - the tempo map, from the master tempo envelope (square and linear points)
  - songs: each EVENTS item, its name and span
  - text events on EVENTS, which the harness hands to SongSections unparsed
  - the notes of one part track, from its in-project MIDI
  - clip spans: every MIDI item on a PART track, merged, as the plugin reports them

In-project MIDI is assumed to be QN-timebase with no start offset or looping, which is
how charting projects are built. Anything else lands in the wrong place rather than failing.
"""
import json
import sys


def blocks(lines):
    """Yields (tag, first line tokens, child lines) for every top-level `<TAG` block."""
    i = 0
    while i < len(lines):
        s = lines[i].strip()
        if s.startswith("<"):
            depth, j = 1, i + 1
            while j < len(lines) and depth > 0:
                t = lines[j].strip()
                if t.startswith("<"):
                    depth += 1
                elif t == ">":
                    depth -= 1
                j += 1
            yield s[1:].split()[0], s, lines[i + 1:j - 1]
            i = j
        else:
            i += 1


def value(lines, key):
    """The rest of the first `KEY ...` line at this level, unquoted."""
    for line in lines:
        s = line.strip()
        if s.startswith(key + " "):
            rest = s[len(key) + 1:]
            return rest[1:-1] if rest.startswith('"') and rest.endswith('"') else rest
    return None


def own_lines(lines):
    """The lines of a block that belong to it, not to blocks nested inside it."""
    out, depth = [], 0
    for line in lines:
        s = line.strip()
        if s.startswith("<"):
            depth += 1
        elif s == ">":
            depth -= 1
        elif depth == 0:
            out.append(line)
    return out


class TempoMap:
    def __init__(self, points):
        # (time, bpm, shape, num, den) with num/den None where the point leaves them alone.
        self.points = points

    def qn_at(self, t):
        qn = 0.0
        for k, (t0, bpm0, shape, _, _) in enumerate(self.points):
            t1 = self.points[k + 1][0] if k + 1 < len(self.points) else float("inf")
            if t <= t0:
                break
            end = min(t, t1)
            bpm1 = bpm0
            if shape == 0 and k + 1 < len(self.points) and t1 > t0:
                # Linear ramp: tempo at `end` interpolated toward the next point.
                bpm1 = bpm0 + (self.points[k + 1][1] - bpm0) * (end - t0) / (t1 - t0)
            qn += (end - t0) * (bpm0 + bpm1) / 2.0 / 60.0
            if t <= t1:
                break
        return qn

    def events(self):
        """Tempo map entries as the plugin builds them from REAPER's markers."""
        out, num, den = [], 4, 4
        anchor_qn, anchor_measure = 0.0, 0
        for (t, bpm, _, n, d) in self.points:
            qn = self.qn_at(t)
            bar = num * 4.0 / den
            rel = qn - anchor_qn
            whole = int(rel / bar + 1e-6)
            beat = max(0.0, (rel - whole * bar) / (4.0 / den))
            measure = anchor_measure + whole
            reset = n is not None
            if reset:
                # A time signature marker starts a new measure, cutting the one it lands in.
                if beat > 1e-6:
                    measure += 1
                    beat = 0.0
                num, den = n, d
                anchor_qn, anchor_measure = qn, measure
            out.append({"qn": qn, "bpm": bpm, "num": num, "den": den,
                        "reset": reset, "measure": measure, "beat": beat})
        return out


def tempo_points(root):
    points = []
    for tag, _, body in blocks(root):
        if tag != "TEMPOENVEX":
            continue
        for line in own_lines(body):
            parts = line.split()
            if not parts or parts[0] != "PT":
                continue
            t, bpm = float(parts[1]), float(parts[2])
            shape = int(parts[3]) if len(parts) > 3 else 1
            num = den = None
            if len(parts) > 4 and int(parts[4]) > 0:
                packed = int(parts[4])
                num, den = packed & 0xFFFF, (packed >> 16) & 0xFFFF
            points.append((t, bpm, shape, num, den))
    if not points:
        tempo = value(root, "TEMPO").split()
        points = [(0.0, float(tempo[0]), 1, int(tempo[1]), int(tempo[2]))]
    return sorted(points)


def midi_events(source):
    """(qn offset from item start, kind, payload) from an in-project MIDI source block."""
    ticks_per_qn = 960
    hasdata = value(source, "HASDATA")
    if hasdata:
        ticks_per_qn = int(hasdata.split()[1])

    tick = 0
    for line in source:
        s = line.strip()
        parts = s.split()
        if not parts:
            continue
        if parts[0] in ("E", "e"):
            tick += int(parts[1])
            yield tick / ticks_per_qn, "midi", [int(p, 16) for p in parts[2:5]]
        elif parts[0] == "<X":
            tick += int(parts[1])
            quote = s.find('"')
            if quote >= 0:
                yield tick / ticks_per_qn, "text", s[quote + 1:s.rfind('"')]


def items(track_body):
    for tag, _, body in blocks(track_body):
        if tag != "ITEM":
            continue
        position = float(value(body, "POSITION") or 0.0)
        length = float(value(body, "LENGTH") or 0.0)
        name = value(own_lines(body), "NAME") or ""
        source = next((b for t, first, b in blocks(body) if t == "SOURCE" and "MIDI" in first), None)
        yield position, length, name, source


def main():
    args = sys.argv[1:]
    part = "PART DRUMS"
    if "--part" in args:
        k = args.index("--part")
        part = args[k + 1]
        del args[k:k + 2]
    rpp, out = args

    with open(rpp, encoding="utf-8", errors="replace") as f:
        project = next(blocks(f.read().splitlines()))[2]

    tempo = TempoMap(tempo_points(project))
    songs, events, notes, clips = [], [], [], []

    for tag, _, body in blocks(project):
        if tag != "TRACK":
            continue
        name = value(own_lines(body), "NAME") or ""
        for position, length, item_name, source in items(body):
            start_qn = tempo.qn_at(position)
            end_qn = tempo.qn_at(position + length)
            if name == "EVENTS":
                songs.append({"start": start_qn, "end": end_qn, "name": item_name})
            if source is not None and name.startswith("PART "):
                clips.append([start_qn, end_qn])
            if source is None:
                continue

            held = {}
            for offset, kind, payload in midi_events(source):
                qn = start_qn + offset
                if qn > end_qn:
                    break
                if kind == "text" and name == "EVENTS":
                    events.append({"qn": qn, "text": payload})
                elif kind == "midi" and name == part:
                    status, pitch, vel = payload
                    if status & 0xF0 == 0x90 and vel > 0:
                        held[pitch] = (qn, vel)
                    elif status & 0xF0 in (0x80, 0x90) and pitch in held:
                        on, v = held.pop(pitch)
                        notes.append([on, qn, pitch, v])

    clips.sort()
    merged = []
    for s, e in clips:
        if merged and s <= merged[-1][1]:
            merged[-1][1] = max(merged[-1][1], e)
        else:
            merged.append([s, e])

    notes.sort()
    with open(out, "w") as f:
        json.dump({"part": part, "tempo": tempo.events(), "songs": songs, "events": events,
                   "notes": notes, "clips": merged}, f)

    print(f"{len(songs)} songs, {len(events)} text events, {len(notes)} notes on {part}, "
          f"{len(merged)} clip spans, {len(tempo.points)} tempo points")


if __name__ == "__main__":
    main()
