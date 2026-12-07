#!/usr/bin/env python3
"""
Reads a chart's notes.mid and writes the data the utility strip draws, as JSON, for
`render_harness --strip`. Same schema as rpp_to_strip.py; positions in quarter notes.

    mid_to_strip.py <notes.mid> <out.json> [--part "PART DRUMS"]

What it takes from the file:
  - the tempo map, from the first track's tempo and time signature events
  - one song spanning the chart, named from the song.ini beside it (or the folder)
  - text events on EVENTS, handed to SongSections unparsed
  - every note of one part track, phrase markers included
  - one clip span from 0 to the last note's end
"""
import configparser
import json
import os
import struct
import sys


def varlen(data, i):
    value = 0
    while True:
        b = data[i]
        i += 1
        value = (value << 7) | (b & 0x7F)
        if not b & 0x80:
            return value, i


def tracks(path):
    """(ticks per quarter, [[(tick, kind, payload), ...] per track]) from a standard MIDI file."""
    with open(path, "rb") as f:
        data = f.read()
    _, _, _, count, division = struct.unpack(">4sIHHH", data[:14])
    if division & 0x8000:
        raise ValueError("SMPTE timing is not supported")
    i, out = 14, []
    for _ in range(count):
        tag, length = struct.unpack(">4sI", data[i:i + 8])
        i += 8
        end = i + length
        if tag != b"MTrk":
            i = end
            continue
        events, tick, status = [], 0, 0
        while i < end:
            delta, i = varlen(data, i)
            tick += delta
            if data[i] & 0x80:
                status = data[i]
                i += 1
            if status == 0xFF:
                kind = data[i]
                length, i = varlen(data, i + 1)
                events.append((tick, "meta", (kind, data[i:i + length])))
                i += length
            elif status in (0xF0, 0xF7):
                length, i = varlen(data, i)
                i += length
            else:
                size = 1 if status & 0xF0 in (0xC0, 0xD0) else 2
                events.append((tick, "midi", (status, *data[i:i + size])))
                i += size
        out.append(events)
        i = end
    return division, out


def track_name(events):
    for _, kind, payload in events:
        if kind == "meta" and payload[0] == 0x03:
            return payload[1].decode("latin-1")
    return ""


def tempo_events(events, tpq):
    """Tempo map entries as the plugin builds them, like rpp_to_strip's TempoMap.events."""
    points = {}
    for tick, kind, payload in events:
        if kind != "meta":
            continue
        meta, body = payload
        if meta == 0x51:
            points.setdefault(tick, {})["bpm"] = 60_000_000 / int.from_bytes(body, "big")
        elif meta == 0x58:
            points.setdefault(tick, {})["sig"] = (body[0], 2 ** body[1])
    out, bpm, num, den = [], 120.0, 4, 4
    anchor_qn, anchor_measure = 0.0, 0
    for tick in sorted(points.keys() | {0}):
        p = points.get(tick, {})
        qn = tick / tpq
        bpm = p.get("bpm", bpm)
        bar = num * 4.0 / den
        rel = qn - anchor_qn
        whole = int(rel / bar + 1e-6)
        beat = max(0.0, (rel - whole * bar) / (4.0 / den))
        measure = anchor_measure + whole
        reset = "sig" in p
        if reset:
            if beat > 1e-6:
                measure += 1
                beat = 0.0
            num, den = p["sig"]
            anchor_qn, anchor_measure = qn, measure
        out.append({"qn": qn, "bpm": bpm, "num": num, "den": den,
                    "reset": reset, "measure": measure, "beat": beat})
    return out


def song_name(mid_path):
    folder = os.path.dirname(os.path.abspath(mid_path))
    ini = configparser.ConfigParser(interpolation=None, strict=False)
    try:
        ini.read(os.path.join(folder, "song.ini"), encoding="utf-8-sig")
        for section in ini.sections():
            if ini.has_option(section, "name"):
                return ini.get(section, "name")
    except (configparser.Error, UnicodeDecodeError):
        pass
    return os.path.basename(folder)


def main():
    args = sys.argv[1:]
    part = "PART DRUMS"
    if "--part" in args:
        k = args.index("--part")
        part = args[k + 1]
        del args[k:k + 2]
    mid, out = args

    tpq, all_tracks = tracks(mid)
    events, notes = [], []
    for track in all_tracks:
        name = track_name(track)
        if name == "EVENTS":
            events = [{"qn": t / tpq, "text": p[1].decode("latin-1")}
                      for t, kind, p in track if kind == "meta" and p[0] in (0x01, 0x05)]
        elif name == part:
            held = {}
            for t, kind, p in track:
                if kind != "midi" or p[0] & 0xF0 not in (0x80, 0x90):
                    continue
                status, pitch, vel = p
                if status & 0xF0 == 0x90 and vel > 0:
                    held[pitch] = (t, vel)
                elif pitch in held:
                    on, v = held.pop(pitch)
                    notes.append([on / tpq, t / tpq, pitch, v])

    notes.sort()
    last = max((n[1] for n in notes), default=0.0)
    end = max([last] + [e["qn"] for e in events])
    with open(out, "w") as f:
        json.dump({"part": part, "tempo": tempo_events(all_tracks[0], tpq),
                   "songs": [{"start": 0.0, "end": end, "name": song_name(mid)}],
                   "events": events, "notes": notes, "clips": [[0.0, last]]}, f)

    counts = {p: sum(1 for n in notes if n[2] == p) for p in (103, 116, 120)}
    print(f"{len(events)} text events, {len(notes)} notes on {part} "
          f"(SP {counts[116]}, fills {counts[120]}, solos {counts[103]}), end {end:.1f} QN")


if __name__ == "__main__":
    main()
