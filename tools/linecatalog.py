#!/usr/bin/env python3
"""Fallout 4 Online: the recorded lines of a voiced mod, as a bot player's lines (bot --lines-file, common/BotLines.h).

    linecatalog.py Plugin.esp [--ba2 "X - Main.ba2" ...] [--files list.txt] [--voices-from Other.esm ...] --out DIR

Reads the plugin's TOPIC_INFO records (their responses: number and text) and its voice types, and the voice files that
exist (the name table of each .ba2, or a list of loose paths): a line is kept only where its voice file is there, under
the folder of a voice type. Writes one file per voice type, DIR/<VoiceTypeEditorId>.lines, each line

    InfoPlugin.esp|00ABCD|1|VoicePlugin.esp|000F12|Text

and prints a count per voice type as JSON. --voices-from: a plugin (a master) whose voice types this one's lines are
said in. The player's own voice folders are left out. Reads only; needs no game.
"""
import json
import os
import re
import struct
import sys
import zlib

PLAYER = {"playervoicemale01", "playervoicefemale01"}


def subrecords(data):
    at, big = 0, None
    while at + 6 <= len(data):
        kind = data[at:at + 4]
        size = struct.unpack_from("<H", data, at + 4)[0]
        at += 6
        if kind == b"XXXX":
            big = struct.unpack_from("<I", data, at)[0]
            at += size
            continue
        if big is not None:
            size, big = big, None
        yield kind, data[at:at + size]
        at += size


def records(data, start, end):
    """Every record (not group) between start and end: (type, flags, formId, body)."""
    at = start
    while at + 24 <= end:
        kind = data[at:at + 4]
        size, flags, form = struct.unpack_from("<III", data, at + 4)
        if kind == b"GRUP":
            yield from records(data, at + 24, min(end, at + size))
            at += max(size, 24)
            continue
        body = data[at + 24:at + 24 + size]
        if flags & 0x00040000 and len(body) > 4:
            try:
                body = zlib.decompress(body[4:])
            except zlib.error:
                body = b""
        yield kind, flags, form, body
        at += 24 + size


def text_of(raw):
    raw = raw.split(b"\0", 1)[0]
    try:
        return raw.decode("utf-8")
    except UnicodeDecodeError:
        return raw.decode("cp1252", "replace")


def read_plugin(path):
    data = open(path, "rb").read()
    masters, localized, light = [], False, False
    infos, voices = {}, {}
    for kind, flags, form, body in records(data, 0, len(data)):
        if kind == b"TES4":
            localized = bool(flags & 0x80)
            light = bool(flags & 0x200)
            masters = [text_of(d) for k, d in subrecords(body) if k == b"MAST"]
            continue
        own = (form >> 24) >= len(masters)
        local = form & (0xFFF if light and own else 0xFFFFFF)
        owner = os.path.basename(path) if own else masters[form >> 24]
        if kind == b"VTYP":
            for k, d in subrecords(body):
                if k == b"EDID":
                    voices[text_of(d).lower()] = (owner, local, text_of(d))
        elif kind == b"INFO":
            number, responses = None, {}
            for k, d in subrecords(body):
                if k == b"TRDA" and len(d) >= 5:
                    number = d[4]
                elif k == b"NAM1" and number is not None:
                    responses[number] = "" if localized else text_of(d)
                    number = None
            if responses:
                # A voice file is named by the form's ID with the load-order byte as 00.
                infos[form & 0xFFFFFF] = (owner, local, responses)
    return {"masters": masters, "localized": localized, "light": light, "infos": infos, "voices": voices}


def ba2_names(path):
    with open(path, "rb") as f:
        head = f.read(24)
        if head[:4] != b"BTDX":
            return []
        count = struct.unpack_from("<I", head, 12)[0]
        table = struct.unpack_from("<Q", head, 16)[0]
        f.seek(table)
        names = []
        for _ in range(count):
            raw = f.read(2)
            if len(raw) < 2:
                break
            names.append(f.read(struct.unpack("<H", raw)[0]).decode("utf-8", "replace"))
        return names


VOICE_FILE = re.compile(r"sound[\\/]voice[\\/]([^\\/]+)[\\/]([^\\/]+)[\\/]([0-9a-f]{8})_(\d+)\.(fuz|wav|xwm)$", re.I)


def main(argv):
    plugin, ba2s, lists, out, voices_from = None, [], [], None, []
    at = 1
    while at < len(argv):
        if argv[at] == "--ba2":
            ba2s.append(argv[at + 1]); at += 2
        elif argv[at] == "--files":
            lists.append(argv[at + 1]); at += 2
        elif argv[at] == "--voices-from":
            voices_from.append(argv[at + 1]); at += 2
        elif argv[at] == "--out":
            out = argv[at + 1]; at += 2
        else:
            plugin = argv[at]; at += 1
    if not plugin or not out:
        print(__doc__)
        return 2
    read = read_plugin(plugin)
    for other in voices_from:
        for key, voice in read_plugin(other)["voices"].items():
            read["voices"].setdefault(key, voice)
    names = []
    for b in ba2s:
        names += ba2_names(b)
    for l in lists:
        names += [n.strip() for n in open(l, encoding="utf-8", errors="replace") if n.strip()]
    mine = os.path.basename(plugin).lower()
    seen, by_voice = set(), {}
    report = {"plugin": os.path.basename(plugin), "masters": read["masters"], "localized": read["localized"],
              "light": read["light"], "infoRecords": len(read["infos"]), "voiceFiles": 0, "otherPluginFiles": 0,
              "noInfo": 0, "noVoiceType": {}, "player": 0, "voices": {}}
    for name in names:
        m = VOICE_FILE.search(name)
        if not m:
            continue
        report["voiceFiles"] += 1
        folder_plugin, folder, form, number = m.group(1).lower(), m.group(2), int(m.group(3), 16), int(m.group(4))
        if folder_plugin != mine:
            report["otherPluginFiles"] += 1
            continue
        if folder.lower() in PLAYER:
            report["player"] += 1
            continue
        info = read["infos"].get(form & 0xFFFFFF)
        if not info or number not in info[2]:
            report["noInfo"] += 1
            continue
        voice = read["voices"].get(folder.lower())
        if not voice:
            report["noVoiceType"][folder] = report["noVoiceType"].get(folder, 0) + 1
            continue
        key = (folder.lower(), form & 0xFFFFFF, number)  # some mods ship a file twice, 00… and 01…
        if key in seen:
            continue
        seen.add(key)
        text = " ".join(info[2][number].replace("|", "/").split())
        if not text:
            continue
        by_voice.setdefault(voice[2], []).append(
            f"{info[0]}|{info[1]:06X}|{number}|{voice[0]}|{voice[1]:06X}|{text}")
    os.makedirs(out, exist_ok=True)
    for voice, lines in by_voice.items():
        lines.sort()
        with open(os.path.join(out, voice + ".lines"), "w", encoding="utf-8", newline="\n") as f:
            f.write(f"# {report['plugin']}: the recorded lines of voice type {voice} ({len(lines)}). bot --lines-file format.\n")
            f.write("\n".join(lines) + "\n")
        report["voices"][voice] = len(lines)
    print(json.dumps(report))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
